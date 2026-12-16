// The scene's sky (contract C21): what the cooker writes and refuses, the sphere
// it makes, what the loader refuses and what the runtime asks a renderer to draw.
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "areas.hpp"
#include "harness.hpp"
#include "store.hpp"

namespace sky {

// A project with a camera at (1, 2, 3) and a sky, and nothing else.
static p2e::Scene level(p2e::Project& project, const fs::path& dir)
{
    project = p2e::createProject(dir / p2e::idToString(p2e::newId()), "Sky");
    p2e::Scene scene = p2e::loadScene(project);
    scene.entities.clear();
    p2e::Entity camera;
    camera.id = p2e::newId();
    camera.name = "Camera";
    camera.transform3d = p2e::Transform3D{{1, 2, 3}};
    camera.camera = p2e::Camera{60, 0.1f, 200};
    scene.entities.push_back(camera);
    scene.sky = {p2e::kBuiltinChecker, {10, 20, 30, 40}};
    return scene;
}

static const P2eSceneHeader* sceneOf(const P2ePak& pak, std::uint32_t entry)
{
    return static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, entry));
}

static const P2eSky* recordOf(const P2ePak& pak, std::uint32_t entry)
{
    const P2eSceneHeader* s = sceneOf(pak, entry);
    return reinterpret_cast<const P2eSky*>(reinterpret_cast<const std::uint8_t*>(s) + s->section[P2E_SEC_SKY].offset);
}

static std::string refusal(const p2e::Project& project, const p2e::Scene& scene)
{
    try {
        p2e::cook(project, scene);
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}

static void refused(const p2e::Project& project, const p2e::Scene& scene, const char* because)
{
    const std::string why = refusal(project, scene);
    if (why.find(because) == std::string::npos) std::printf("expected \"%s\", got \"%s\"\n", because, why.c_str());
    CHECK(why.find(because) != std::string::npos);
}

// The sphere: radius 1, seen from inside, the image once around with its middle
// towards -z and its top straight up.
static void sphere(const P2ePak& pak, std::uint32_t entry)
{
    const auto* mesh = static_cast<const P2eMeshHeader*>(p2e_pak_blob(&pak, entry));
    const auto* base = reinterpret_cast<const std::uint8_t*>(mesh);
    const auto* position = reinterpret_cast<const float*>(base + mesh->position_offset);
    const auto* uv = reinterpret_cast<const float*>(base + mesh->uv_offset);
    CHECK(mesh->vertex_count == 24 * (12 * 2 - 2) * 3);
    CHECK(mesh->color_offset == 0 && std::fabs(mesh->bounds_radius - 1) < 1e-3f);
    bool middle = false, top = false, inward = true, mapped = true;
    for (std::uint32_t i = 0; i < mesh->vertex_count; i++) {
        const float* p = position + 4 * i;
        const float u = uv[4 * i], v = uv[4 * i + 1];
        CHECK(std::fabs(p[0] * p[0] + p[1] * p[1] + p[2] * p[2] - 1) < 1e-4f);
        CHECK(u >= 0 && u <= 1 && v >= 0 && v <= 1);
        middle |= std::fabs(u - 0.5f) < 1e-4f && std::fabs(v - 0.5f) < 1e-4f && p[2] < -0.999f;
        top |= v == 0 && p[1] > 0.999f;
        // Height follows the angle from straight up, and width the angle from -z,
        // towards +x. A pole has no angle of its own.
        mapped = mapped && std::fabs(std::cos(v * 3.14159265f) - p[1]) < 1e-4f;
        if (std::fabs(p[1]) < 0.999f) {
            const float around = std::atan2(p[0], -p[2]) / 6.2831853f + 0.5f;
            mapped = mapped && (std::fabs(around - u) < 1e-4f || std::fabs(std::fabs(around - u) - 1) < 1e-4f);
        }
    }
    for (std::uint32_t i = 0; i + 2 < mesh->vertex_count; i += 3) {
        const float *a = position + 4 * i, *b = a + 4, *c = b + 4;
        const float e[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, f[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const float n[3] = {e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]};
        inward = inward && n[0] * a[0] + n[1] * a[1] + n[2] * a[2] < -1e-4f;
    }
    CHECK(middle && top && inward && mapped);
}

static void cooking(const fs::path& dir)
{
    p2e::Project project;
    p2e::Scene scene = level(project, dir);
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    CHECK(p2e::cook(project, scene).pak == cooked.pak);
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.header) return;
    CHECK((pak.header->required_modules & P2E_MODULE_3D) && !(pak.header->required_modules & P2E_MODULE_PARTICLES));
    const std::uint32_t entry = cooked.scenes[0].entry;
    CHECK(sceneOf(pak, entry)->section[P2E_SEC_SKY].count == 1);
    CHECK(sceneOf(pak, entry)->section[P2E_SEC_ENVIRONMENT].count == 1);
    const P2eSky* r = recordOf(pak, entry);
    CHECK(pak.entries[r->texture].asset_id == p2e::kBuiltinChecker);
    CHECK(pak.entries[r->mesh].asset_id == p2e::kBuiltinSkySphere);
    CHECK(r->color[0] == 10 && r->color[1] == 20 && r->color[2] == 30 && r->color[3] == 255);
    std::uint8_t used[P2E_MAX_ASSETS];
    p2e_pak_scene_textures(&pak, entry, used);
    CHECK(used[r->texture]);
    sphere(pak, r->mesh);

    // No sky: no record, no sphere.
    p2e::Scene plain = scene;
    plain.sky.texture = 0;
    const p2e::CookResult without = p2e::cook(project, plain);
    auto other = aligned(without.pak);
    P2ePak bare{};
    CHECK(p2e_pak_open(&bare, other.data(), without.pak.size()) == P2E_OK);
    if (!bare.header) return;
    CHECK(sceneOf(bare, without.scenes[0].entry)->section[P2E_SEC_SKY].count == 0);
    for (std::uint32_t i = 0; i < bare.header->asset_count; i++) CHECK(bare.entries[i].asset_id != p2e::kBuiltinSkySphere);

    // Refusals.
    p2e::Project flat = project;
    flat.features &= ~p2e::kFeature3D;
    refused(flat, scene, "has the 3D feature turned off");
    p2e::Scene missing = scene;
    missing.sky.texture = 0x1234;
    refused(project, missing, "references a missing texture");
    missing.sky.texture = p2e::kBuiltinCube;
    refused(project, missing, "references a missing texture");

    p2e::Scene blind = scene;
    blind.entities[0].camera.reset();
    const p2e::CookResult unseen = p2e::cook(project, blind);
    CHECK(unseen.warnings.size() == 1 && unseen.warnings[0].find("sky will not be drawn") != std::string::npos);
}

static void loader(const fs::path& dir)
{
    p2e::Project project;
    const p2e::Scene scene = level(project, dir);
    const p2e::CookResult cooked = p2e::cook(project, scene);
    const auto original = aligned(cooked.pak);
    P2ePak good{};
    CHECK(p2e_pak_open(&good, original.data(), cooked.pak.size()) == P2E_OK);
    if (!good.header) return;
    const std::uint32_t entry = cooked.scenes[0].entry;
    const auto offsetOf = [&](const void* p) {
        return static_cast<std::size_t>(static_cast<const std::uint8_t*>(p) - reinterpret_cast<const std::uint8_t*>(original.data()));
    };
    const std::size_t header = offsetOf(sceneOf(good, entry)), record = offsetOf(recordOf(good, entry));
    const auto set = [&](std::size_t at, auto value) {
        auto copy = original;
        std::memcpy(reinterpret_cast<std::uint8_t*>(copy.data()) + at, &value, sizeof value);
        P2ePak pak{};
        return p2e_pak_open(&pak, copy.data(), cooked.pak.size());
    };
    const std::size_t section = header + offsetof(P2eSceneHeader, section) + P2E_SEC_SKY * sizeof(P2eSection);
    const std::uint32_t texture = recordOf(good, entry)->texture, mesh = recordOf(good, entry)->mesh;
    CHECK(set(section + offsetof(P2eSection, count), std::uint32_t{1}) == P2E_OK);
    CHECK(set(section + offsetof(P2eSection, count), std::uint32_t{2}) != P2E_OK);
    CHECK(set(section + offsetof(P2eSection, count), std::uint32_t{0x20000000}) != P2E_OK);
    CHECK(set(section + offsetof(P2eSection, offset), std::uint32_t{0xFFFFFFF0}) != P2E_OK);
    CHECK(set(offsetof(P2ePakHeader, required_modules), good.header->required_modules & ~P2E_MODULE_3D) != P2E_OK);
    CHECK(set(record + offsetof(P2eSky, mesh), good.header->asset_count) != P2E_OK);
    CHECK(set(record + offsetof(P2eSky, mesh), texture) != P2E_OK); // not a mesh
    CHECK(set(record + offsetof(P2eSky, texture), good.header->asset_count) != P2E_OK);
    CHECK(set(record + offsetof(P2eSky, texture), mesh) != P2E_OK); // not a texture
    CHECK(set(record + offsetof(P2eSky, texture), P2E_NONE) != P2E_OK);
}

struct Drawn {
    std::uint32_t mesh, texture, flags;
    P2eMat4 world;
    std::uint8_t color[4];
};

static std::vector<Drawn> drawn(const P2eWorld& w, const P2eView* view = nullptr)
{
    std::vector<Drawn> out;
    P2eRenderer r{};
    r.ctx = &out;
    r.set_view = [](void*, const P2eView*) {};
    r.draw_mesh = [](void* c, const P2eMeshDraw* d) {
        Drawn x{d->mesh, d->texture, d->flags, *d->world, {}};
        std::memcpy(x.color, d->color, 4);
        static_cast<std::vector<Drawn>*>(c)->push_back(x);
    };
    r.draw_quads = [](void*, std::uint32_t, const P2eQuad*, std::uint32_t, const std::uint8_t*) {};
    r.draw_sprite = [](void*, const P2eSpriteDraw*) {};
    P2eWorld copy = w;
    if (view) copy.view_override = view;
    p2e_world_draw(&copy, &r);
    return out;
}

// Before everything else, around the camera however it turns.
static void drawing(const fs::path& dir)
{
    p2e::Project project;
    p2e::Scene scene = level(project, dir);
    p2e::Entity cube;
    cube.id = p2e::newId();
    cube.name = "Cube";
    cube.transform3d = p2e::Transform3D{{1, 2, -4}};
    cube.mesh.emplace();
    scene.entities.push_back(cube);
    const p2e::CookResult cooked = p2e::cook(project, scene);
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.header) return;
    const std::uint32_t entry = cooked.scenes[0].entry;
    std::vector<Block> arena(p2e_world_memory(&pak, entry) / 16 + 1);
    P2eWorld w{};
    CHECK(p2e_world_init(&w, &pak, entry, arena.data(), arena.size() * 16) == P2E_OK);

    std::vector<Drawn> list = drawn(w);
    CHECK(list.size() == 2);
    if (list.size() != 2) return;
    const Drawn& s = list[0];
    CHECK(s.flags == (P2E_MAT_SKY | P2E_MAT_NO_FOG) && !(list[1].flags & P2E_MAT_SKY));
    CHECK(s.mesh == recordOf(pak, entry)->mesh && s.texture == recordOf(pak, entry)->texture);
    CHECK(s.color[0] == 10 && s.color[2] == 30 && s.color[3] == 255);
    CHECK(s.world.m[12] == 1 && s.world.m[13] == 2 && s.world.m[14] == 3);
    CHECK(s.world.m[0] == 100 && s.world.m[5] == 100 && s.world.m[10] == 100 && s.world.m[1] == 0); // half of far

    // Turned a quarter around +y and moved: the sphere follows the place and
    // keeps its own directions.
    P2eMat4 camera, inverse;
    p2e_mat4_identity(&camera);
    camera.m[0] = 0;
    camera.m[2] = -1;
    camera.m[8] = 1;
    camera.m[10] = 0;
    camera.m[12] = -7;
    camera.m[14] = 9;
    CHECK(p2e_mat4_inverse_affine(&inverse, &camera));
    P2eView view{inverse, 1.0f, 10.0f, 30.0f, p2e_scene_environment(sceneOf(pak, entry))};
    list = drawn(w, &view);
    CHECK(!list.empty() && (list[0].flags & P2E_MAT_SKY));
    if (list.empty()) return;
    const float* m = list[0].world.m;
    CHECK(std::fabs(m[12] + 7) < 1e-4f && std::fabs(m[13]) < 1e-4f && std::fabs(m[14] - 9) < 1e-4f);
    CHECK(m[1] == 0 && m[2] == 0 && m[4] == 0 && m[0] == m[5] && m[5] == m[10]);
    CHECK(m[0] > view.near_z && m[0] < view.far_z); // four times near would pass the far plane
}

} // namespace sky

void skyTests(const fs::path& dir)
{
    using namespace sky;
    cooking(dir);
    loader(dir);
    drawing(dir);
}
