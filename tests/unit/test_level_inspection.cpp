#include "level_inspection.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

#include "cook.hpp"

extern "C" {
#include "../../runtime/common/src/internal.h"
}

namespace {

using namespace p2e;
namespace fs = std::filesystem;

void require(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

struct OpenLevel {
    struct alignas(16) Block { std::byte data[16]; };
    std::vector<Block> pakData, memory;
    P2ePak pak{};
    P2eWorld world{};

    OpenLevel(const Project& project, const Scene& scene)
    {
        const auto cooked = cook(project, scene);
        require(cooked.pak == cook(project, scene).pak, "level cook must be deterministic");
        pakData.resize((cooked.pak.size() + 15) / 16);
        std::memcpy(pakData.data(), cooked.pak.data(), cooked.pak.size());
        require(p2e_pak_open(&pak, pakData.data(), cooked.pak.size()) == P2E_OK, "open level PAK");
        memory.resize(p2e_pak_world_memory(&pak) / sizeof(Block) + 1);
        require(p2e_world_init(&world, &pak, pak.header->startup_scene, memory.data(), memory.size() * sizeof(Block)) == P2E_OK,
                "initialize level world");
    }
};

void box(Scene& scene, Id id, const std::array<float, 3>& at, const std::array<float, 3>& half)
{
    Entity entity;
    entity.id = id;
    entity.name = "Box";
    entity.transform3d.emplace();
    entity.transform3d->position = at;
    entity.collider = Collider{true, {}, half};
    scene.entities.push_back(entity);
}

Scene level()
{
    auto scene = starterScene();
    scene.entities.resize(1);
    scene.navigation = true;
    scene.entities.front().name = "Spawn";
    scene.entities.front().fpsPlayer.emplace();
    scene.entities.front().transform3d->position = {0.0f, 1.5f, 0.0f};
    box(scene, 0x100, {0.0f, -0.25f, 0.0f}, {3.0f, 0.25f, 3.0f});
    return scene;
}

Scene room()
{
    Scene scene = level();
    box(scene, 0x101, {3.1f, 1.0f, 0.0f}, {0.1f, 1.0f, 3.0f});
    box(scene, 0x102, {-3.1f, 1.0f, 0.0f}, {0.1f, 1.0f, 3.0f});
    box(scene, 0x103, {0.0f, 1.0f, 3.1f}, {3.2f, 1.0f, 0.1f});
    box(scene, 0x104, {0.0f, 1.0f, -3.1f}, {3.2f, 1.0f, 0.1f});
    return scene;
}

bool has(const LevelInspection& inspection, LevelIssueKind issue, Id entity = 0)
{
    return std::any_of(inspection.issues.begin(), inspection.issues.end(), [&](const auto& found) {
        return found.kind == issue && (!entity || entity == found.entity);
    });
}

void run(const Project& project)
{
    const Scene clean = level();
    OpenLevel open(project, clean);
    require(inspectLevel(open.world, clean).issues.empty(), "clean floor has no issues");
    require(levelGrid(open.world).header && levelCollision(open.world).header, "inspection uses cooked data");

    const Scene sealed = room();
    OpenLevel closed(project, sealed);
    require(inspectLevel(closed.world, sealed).issues.empty(), "sealed room is walkable inside");
    const std::array<float, 3> from{0, 0, 0}, to{1.5f, 0, 1.5f}, outside{10, 0, 0};
    const auto path = probeLevelPath(closed.world, from, to);
    const auto spawn = p2e_pak_entity_index(&closed.pak, closed.world.scene_entry, sealed.entities.front().id);
    require(path.status == P2E_PATH_READY && path.count > 0, "probe runs a path in the sealed room");
    require(p2e_path_request(&closed.world, spawn, from.data(), to.data()) == P2E_PATH_PENDING, "runtime accepts same endpoints");
    for (unsigned i = 0; i < 130 && p2e_path_status(&closed.world, spawn) == P2E_PATH_PENDING; ++i)
        p2e_nav_update(&closed.world);
    require(path.status == p2e_path_status(&closed.world, spawn) && path.count == p2e_path_count(&closed.world, spawn),
            "probe matches runtime status and waypoint count");
    for (std::size_t i = 0; i < path.count; ++i) {
        std::array<float, 3> point{};
        p2e_path_waypoint(&closed.world, spawn, static_cast<std::uint32_t>(i), point.data());
        require(point == path.points[i], "probe waypoint matches runtime");
    }
    require(probeLevelPath(closed.world, from, outside).status == P2E_PATH_NONE, "probe reports no path outside the sealed room");

    Scene island = sealed;
    box(island, 0x105, {8.0f, -0.25f, 0.0f}, {1.0f, 0.25f, 1.0f});
    OpenLevel isolated(project, island);
    require(has(inspectLevel(isolated.world, island), LevelIssueKind::Unreachable), "unreachable walkable island reported");

    Scene inWall = sealed;
    Entity trapped;
    trapped.name = "Trapped";
    trapped.id = 0x106;
    trapped.transform3d.emplace();
    trapped.transform3d->position = {0, 1, 3.1f};
    inWall.entities.push_back(trapped);
    OpenLevel obstructed(project, inWall);
    require(has(inspectLevel(obstructed.world, inWall), LevelIssueKind::Wall, trapped.id), "embedded entity reported by id");

    Scene noFloor = clean;
    noFloor.entities.front().transform3d->position[0] = 8.0f;
    OpenLevel suspended(project, noFloor);
    require(has(inspectLevel(suspended.world, noFloor), LevelIssueKind::NoFloor, noFloor.entities.front().id), "spawn without floor reported");

    Scene oversized = clean;
    oversized.entities.back().collider->half[0] = 10001;
    try {
        (void)cook(project, oversized);
        throw std::logic_error("oversized collider unexpectedly cooked");
    } catch (const std::runtime_error& error) {
        require(has(inspectFailedLevel(error.what()), LevelIssueKind::Limit), "shape bound reported from the cooker");
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    try {
        const fs::path root = argv[1];
        const auto project = fs::exists(root / "project.p2proj")
            ? loadProject(root / "project.p2proj") : createProject(root, "Level inspection");
        run(project);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
