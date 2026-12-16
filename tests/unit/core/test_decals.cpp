// Decals (contract C21): the built-in Quad and the call that lays an entity on
// a surface.
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "areas.hpp"
#include "harness.hpp"
#include "store.hpp"

namespace decals {

constexpr float kStep = 1.0f / 60.0f;

static p2e::Entity entity(const std::string& name, float x, float y, float z)
{
    p2e::Entity e;
    e.id = p2e::newId();
    e.name = name;
    p2e::Transform3D t;
    t.position = {x, y, z};
    e.transform3d = t;
    return e;
}

// A wall ahead of the camera, a pool of one disabled mark, and a mark that is
// the child of a turned, moved and enlarged holder.
struct Level {
    p2e::Project project;
    p2e::Scene scene;
    p2e::Id mark = 0, holder = 0, child = 0;
};

static Level level(const fs::path& dir)
{
    Level l;
    l.project = p2e::createProject(dir / p2e::idToString(p2e::newId()), "Decals");
    l.scene = p2e::loadScene(l.project);
    l.scene.entities.clear();
    p2e::Entity camera = entity("Camera", 0, 1, 0);
    camera.camera = p2e::Camera{60, 0.1f, 200};
    l.scene.entities.push_back(camera);
    p2e::Entity wall = entity("Wall", 0, 1, -5);
    wall.transform3d->scale = {8, 4, 0.5f};
    wall.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, p2e::kBuiltinChecker, {255, 255, 255, 255}};
    wall.collider.emplace();
    l.scene.entities.push_back(wall);
    p2e::Entity mark = entity("Mark", 3, 3, 3);
    mark.enabled = false;
    mark.tag = "mark";
    mark.transform3d->scale = {0.25f, 0.5f, 1};
    mark.mesh = p2e::MeshRenderer{p2e::kBuiltinQuad, p2e::kBuiltinBadge, {255, 255, 255, 255}};
    mark.mesh->blend = p2e::Blend::Alpha;
    l.mark = mark.id;
    l.scene.entities.push_back(mark);
    p2e::Entity holder = entity("Holder", 2, 0, -1);
    holder.transform3d->rotation = {20, 90, -35};
    holder.transform3d->scale = {2, 2, 2};
    l.holder = holder.id;
    l.scene.entities.push_back(holder);
    p2e::Entity child = entity("Child", 1, 0, 0);
    child.parent = holder.id;
    child.mesh = p2e::MeshRenderer{p2e::kBuiltinQuad, p2e::kBuiltinChecker, {255, 255, 255, 255}};
    l.child = child.id;
    l.scene.entities.push_back(child);
    return l;
}

struct Run {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    P2eGame game{};
    std::uint32_t scene = 0;

    explicit Run(const p2e::CookResult& cooked) : data(aligned(cooked.pak))
    {
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        if (!pak.header) return;
        scene = cooked.scenes[0].entry;
        arena.assign(p2e_world_memory(&pak, scene) / 16 + 1, {});
        CHECK(p2e_world_init(&w, &pak, scene, arena.data(), arena.size() * 16) == P2E_OK);
        CHECK(p2e_world_bind(&w, nullptr, 0, &game) == 0);
    }
    std::uint32_t index(p2e::Id id) const { return p2e_pak_entity_index(&pak, scene, id); }
    void step()
    {
        const P2eInput input{};
        p2e_world_update(&w, kStep, &input);
    }
    // A column of an entity's world matrix, without its scale.
    std::vector<float> axis(std::uint32_t e, int column) const
    {
        const float* m = w.matrices[e].m + 4 * column;
        const float length = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        return {m[0] / length, m[1] / length, m[2] / length};
    }
};

static bool near(const std::vector<float>& a, float x, float y, float z)
{
    return std::fabs(a[0] - x) < 1e-4f && std::fabs(a[1] - y) < 1e-4f && std::fabs(a[2] - z) < 1e-4f;
}

static void quad(const fs::path& dir)
{
    const Level l = level(dir);
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.header) return;
    std::uint32_t found = P2E_NONE;
    for (std::uint32_t i = 0; i < pak.header->asset_count; i++)
        if (pak.entries[i].asset_id == p2e::kBuiltinQuad) found = i;
    CHECK(found != P2E_NONE);
    if (found == P2E_NONE) return;
    const auto* mesh = static_cast<const P2eMeshHeader*>(p2e_pak_blob(&pak, found));
    const auto* base = reinterpret_cast<const std::uint8_t*>(mesh);
    const auto* p = reinterpret_cast<const float*>(base + mesh->position_offset);
    const auto* uv = reinterpret_cast<const float*>(base + mesh->uv_offset);
    const auto* n = reinterpret_cast<const float*>(base + mesh->normal_offset);
    CHECK(mesh->vertex_count == 6);
    for (int i = 0; i < 6; i++) {
        CHECK(std::fabs(p[4 * i]) == 0.5f && std::fabs(p[4 * i + 1]) == 0.5f && p[4 * i + 2] == 0);
        CHECK(n[4 * i] == 0 && n[4 * i + 1] == 0 && n[4 * i + 2] == 1);
        CHECK(uv[4 * i] == p[4 * i] + 0.5f && uv[4 * i + 1] == 0.5f - p[4 * i + 1]); // upright from +Z
    }
    for (int i = 0; i < 6; i += 3) { // counter-clockwise seen from +Z
        const float *a = p + 4 * i, *b = a + 4, *c = b + 4;
        CHECK((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0);
    }
}

// The front along the normal, the top up, lifted off the point.
static void placing(const fs::path& dir)
{
    const Level l = level(dir);
    Run r(p2e::cook(l.project, l.scene));
    const std::uint32_t mark = r.index(l.mark);
    const auto place = [&](float x, float y, float z, float nx, float ny, float nz) {
        const float point[3] = {x, y, z}, normal[3] = {nx, ny, nz};
        CHECK(p2e_place_on_surface(&r.w, mark, point, normal, 0.5f) == 1);
        r.step();
    };
    p2e_activate(&r.w, mark);
    const float to[6][3] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0.6f, 0, 0.8f}, {0.36f, 0.48f, -0.8f}};
    for (const auto& n : to) {
        place(1, 2, 3, 4 * n[0], 4 * n[1], 4 * n[2]); // any length
        CHECK(near(r.axis(mark, 2), n[0], n[1], n[2]));
        const float* at = r.w.matrices[mark].m + 12;
        CHECK(std::fabs(at[0] - (1 + 0.5f * n[0])) < 1e-4f && std::fabs(at[1] - (2 + 0.5f * n[1])) < 1e-4f &&
              std::fabs(at[2] - (3 + 0.5f * n[2])) < 1e-4f);
        const std::vector<float> top = r.axis(mark, 1), right = r.axis(mark, 0);
        CHECK(top[1] > 0.5f && std::fabs(right[1]) < 1e-4f); // the top keeps to +Y
    }
    place(0, 0, 0, 0, 1, 0); // a floor: the top points to -z
    CHECK(near(r.axis(mark, 2), 0, 1, 0) && near(r.axis(mark, 1), 0, 0, -1) && near(r.axis(mark, 0), 1, 0, 0));
    place(0, 0, 0, 0, -1, 0); // a ceiling
    CHECK(near(r.axis(mark, 2), 0, -1, 0) && near(r.axis(mark, 1), 0, 0, -1));
    const float* m = r.w.matrices[mark].m; // the scale stays
    CHECK(std::fabs(std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]) - 0.25f) < 1e-4f);
    CHECK(std::fabs(std::sqrt(m[4] * m[4] + m[5] * m[5] + m[6] * m[6]) - 0.5f) < 1e-4f);

    // A child: placed in the world, whatever its parent does.
    const std::uint32_t child = r.index(l.child);
    const float point[3] = {-3, 1, 2}, normal[3] = {-0.48f, 0.6f, 0.64f};
    CHECK(p2e_place_on_surface(&r.w, child, point, normal, 0) == 1);
    r.step();
    CHECK(near(r.axis(child, 2), normal[0], normal[1], normal[2]));
    CHECK(std::fabs(r.axis(child, 0)[1]) < 1e-4f && r.axis(child, 1)[1] > 0);
    const float* at = r.w.matrices[child].m + 12;
    CHECK(std::fabs(at[0] + 3) < 1e-4f && std::fabs(at[1] - 1) < 1e-4f && std::fabs(at[2] - 2) < 1e-4f);

    // Refusals change nothing.
    const float nan = std::numeric_limits<float>::quiet_NaN(), infinity = std::numeric_limits<float>::infinity();
    const float none[3] = {0, 0, 0}, up[3] = {0, 1, 0}, broken[3] = {0, nan, 0}, far[3] = {infinity, 0, 0};
    const P2eEntity before = r.w.entities[mark];
    CHECK(p2e_place_on_surface(&r.w, p2e_entity_count(&r.w), point, up, 0) == 0);
    CHECK(p2e_place_on_surface(&r.w, P2E_NONE, point, up, 0) == 0);
    CHECK(p2e_place_on_surface(&r.w, mark, point, none, 0) == 0);
    CHECK(p2e_place_on_surface(&r.w, mark, point, broken, 0) == 0);
    CHECK(p2e_place_on_surface(&r.w, mark, point, far, 0) == 0);
    CHECK(p2e_place_on_surface(&r.w, mark, broken, up, 0) == 0);
    CHECK(p2e_place_on_surface(&r.w, mark, far, up, 0) == 0);
    for (const float bad : {-0.1f, nan, infinity}) CHECK(p2e_place_on_surface(&r.w, mark, point, up, bad) == 0);
    CHECK(std::memcmp(&before, &r.w.entities[mark], sizeof before) == 0);
}

// Marks where shots land: a hitscan, a pool of disabled entities and the call.
static void shots(const fs::path& dir)
{
    const Level l = level(dir);
    Run r(p2e::cook(l.project, l.scene));
    r.step();
    const float origin[3] = {0, 1, 0}, ahead[3] = {0.2f, 0.1f, -1};
    P2eShot shot{};
    CHECK(p2e_hitscan(&r.w, origin, ahead, 50, P2E_NONE, &shot) == P2E_QUERY_HIT);
    const std::uint32_t mark = p2e_spawn(&r.w, p2e_hash("mark"));
    CHECK(mark == r.index(l.mark));
    CHECK(p2e_place_on_surface(&r.w, mark, shot.point, shot.normal, 0.02f) == 1);
    r.step();
    CHECK(near(r.axis(mark, 2), 0, 0, 1)); // back towards the shooter
    const float* at = r.w.matrices[mark].m + 12;
    CHECK(std::fabs(at[2] - (-4.75f + 0.02f)) < 1e-3f && std::fabs(at[0] - shot.point[0]) < 1e-4f);
    CHECK(p2e_spawn(&r.w, p2e_hash("mark")) == P2E_NONE); // the pool is one
}

} // namespace decals

void decalTests(const fs::path& dir)
{
    using namespace decals;
    quad(dir);
    placing(dir);
    shots(dir);
}
