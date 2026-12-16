// Collision fixtures: rays, sphere push-out, slopes, corners and fast movement
// through thin walls. NOTE marks intentional legacy behaviour.
#include <array>
#include <cstring>
#include <memory>
#include <string>

#include "areas.hpp"
#include "harness.hpp"
#include "mesh.hpp"
#include "p2e/query.h"
#include <limits>

namespace {

using V = std::array<float, 3>;

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }
bool near(const float* a, V b, float tolerance = 1e-3f)
{
    return near(a[0], b[0], tolerance) && near(a[1], b[1], tolerance) && near(a[2], b[2], tolerance);
}

// A level of boxes, built with the cooker like any project's.
struct Level {
    p2e::Project project;
    p2e::Scene scene;
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    int walker = -1;

    Level(const fs::path& dir, const char* name) : project(p2e::createProject(dir / name, name)) { scene.name = name; }

    p2e::Entity& add(const char* name, V at, V size, V rotation = {0, 0, 0})
    {
        p2e::Entity e;
        e.id = p2e::newId();
        e.name = name;
        e.transform3d = p2e::Transform3D{at, rotation, size};
        scene.entities.push_back(e);
        return scene.entities.back();
    }
    // Static geometry: triangles in the grid.
    p2e::Entity& solid(V at, V size, p2e::Id mesh = p2e::kBuiltinCube, V rotation = {0, 0, 0})
    {
        p2e::Entity& e = add("solid", at, size, rotation);
        e.mesh = p2e::MeshRenderer{mesh};
        e.collider = p2e::Collider{};
        return e;
    }
    // A collider that may move: an axis-aligned box.
    p2e::Entity& box(V at, V size, V rotation = {0, 0, 0})
    {
        p2e::Entity& e = add("box", at, size, rotation);
        e.collider = p2e::Collider{true};
        e.mover = p2e::Mover{{0, 0, 0}, 1};
        return e;
    }
    // A floor whose top is y = 0.
    void floor(float side = 40) { solid({0, -0.1f, 0}, {side, 0.2f, side}); }
    void player(V feet, p2e::FpsPlayer p = {})
    {
        walker = static_cast<int>(scene.entities.size());
        add("walker", {feet[0], feet[1] + p.eyeHeight, feet[2]}, {1, 1, 1}).fpsPlayer = p;
    }
    void build()
    {
        const p2e::CookResult cooked = p2e::cook(project, scene);
        CHECK(cooked.blockers.empty());
        data = aligned(cooked.pak);
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        arena.assign(p2e_pak_world_memory(&pak) / 16 + 1, Block{});
        CHECK(p2e_world_init(&w, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16) == P2E_OK);
    }

    // Distance along the direction (normalised here), or negative.
    float ray(V from, V toward, float reach, float* normal = nullptr)
    {
        const float length = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1] + toward[2] * toward[2]);
        const float d[3] = {toward[0] / length, toward[1] / length, toward[2] / length};
        return p2e_world_raycast(&w, from.data(), d, reach, normal);
    }
    bool push(V& center, float radius) { return p2e_world_collide_sphere(&w, center.data(), radius) != 0; }

    float* position() { return w.entities[walker].position; }
    float feet(const p2e::FpsPlayer& p = {}) { return position()[1] - p.eyeHeight; }
    // Stick input: x is to the right, z is backwards (the walker starts facing -z).
    void walk(int frames, float x, float z, float dt = 1.0f / 60.0f)
    {
        const P2eInput input{0, x, z, 0, 0};
        for (int i = 0; i < frames; i++) p2e_world_update(&w, dt, &input);
    }
};

void rays(const fs::path& dir)
{
    float n[3];
    {
        Level l(dir, "rays");
        l.floor();
        l.solid({0, 1, -5}, {2, 2, 2});   // a static cube, faces at x +-1, y 0..2, z -6..-4
        l.box({8, 1, 0}, {2, 2, 2});      // a box collider, x 7..9
        l.build();

        CHECK(near(l.ray({3, 5, 3}, {0, -1, 0}, 10, n), 5) && near(n, {0, 1, 0}));
        CHECK(near(l.ray({0, 1, 0}, {0, 0, -1}, 10, n), 4) && near(n, {0, 0, 1}));
        CHECK(near(l.ray({0, 1, 0}, {1, 0, 0}, 20, n), 7) && near(n, {-1, 0, 0}));
        // Both faces of a triangle count, and the normal turns to meet the ray.
        CHECK(near(l.ray({0, 1, -5}, {0, 0, -1}, 10, n), 1) && near(n, {0, 0, 1}));
        // The reach is inclusive.
        CHECK(near(l.ray({0, 1, 0}, {0, 0, -1}, 4, nullptr), 4));
        CHECK(l.ray({0, 1, 0}, {0, 0, -1}, 3.99f) < 0);
        CHECK(l.ray({0, 1, 0}, {0, 1, 0}, 100) < 0);
        CHECK(l.ray({100, 5, 100}, {0, -1, 0}, 10) < 0); // beyond the grid

        // NOTE: from inside a box collider the hit is at 0 with no normal.
        CHECK(l.ray({8, 1, 0}, {1, 0, 0}, 10, n) == 0 && near(n, {0, 0, 0}, 0));

        // Grazing. A ray along a face's edge hits; a millimetre outside misses.
        CHECK(near(l.ray({1, 1, 0}, {0, 0, -1}, 10), 4));
        CHECK(l.ray({1.001f, 1, 0}, {0, 0, -1}, 10) < 0);
        CHECK(near(l.ray({0, 2, 0}, {0, 0, -1}, 10), 4));
        CHECK(l.ray({0, 2.001f, 0}, {0, 0, -1}, 10) < 0);
        // NOTE: a ray that lies in a plane does not hit that plane.
        CHECK(l.ray({-10, 0, 10}, {1, 0, 0}, 29) < 0);
        CHECK(near(l.ray({-10, 0, 10}, {1, 0, 0}, 31), 30)); // it stops at the floor's far side, edge on
        // A shallow ray meets the floor far off.
        CHECK(near(l.ray({-18, 0.1f, 10}, {1, -0.005f, 0}, 40), 20.0f, 0.02f));
        // Through the diagonal shared by a face's two triangles: no gap.
        for (int i = 0; i <= 20; i++) {
            const float a = -0.9f + 0.09f * static_cast<float>(i);
            CHECK(near(l.ray({a, 1 + a, 0}, {0, 0, -1}, 10), 4));
            CHECK(near(l.ray({a, 1 - a, 0}, {0, 0, -1}, 10), 4));
        }
    }
    for (const float half : {100.0f, 500.0f}) { // cells of 2 units, and stretched ones
        Level l(dir, half == 100.0f ? "long" : "longer");
        l.solid({-half, 1, -half}, {2, 2, 2});
        l.solid({half, 1, half}, {2, 2, 2});
        l.solid({0, 1, 0}, {2, 2, 2});
        l.solid({half, 1, -half}, {2, 2, 2});
        l.build();
        const float corner = std::sqrt(2.0f);
        // Long diagonals: the nearest of everything in between wins.
        CHECK(near(l.ray({-half + 5, 1, -half + 5}, {1, 0, 1}, 3 * half, n), (half - 6) * corner, 0.01f));
        CHECK(near(l.ray({5, 1, 5}, {1, 0, 1}, 3 * half), (half - 6) * corner, 0.01f));
        CHECK(near(l.ray({half - 5, 1, -half + 5}, {-1, 0, 1}, 3 * half), (half - 6) * corner, 0.01f));
        CHECK(near(l.ray({-half + 5, 1, half - 5}, {1, 0, -1}, 3 * half), (half - 6) * corner, 0.01f));
        CHECK(l.ray({-half + 5, 1, -half + 5}, {1, 0, 1}, (half - 7) * corner) < 0);
        // Along an edge of the grid.
        CHECK(near(l.ray({-half + 5, 1, -half}, {1, 0, 0}, 3 * half), 2 * half - 6, 0.01f));
    }
}

constexpr P2eQueryFilter all{P2E_QUERY_ALL, -1}, triangles{P2E_QUERY_STATIC, -1}, boxes{P2E_QUERY_BOX, -1};

// M-023 uses exact face order and planes, including degenerate inputs.
// Use the real grid cooker without mesh import or vertex reordering.
struct Geometry {
    struct Scene {
        P2eSceneHeader header{};
        P2eCollider boxes[2]{};
    } scene;
    P2eMat4 matrices[3]{};
    uint8_t visible[3]{1, 1, 1};
    P2ePakEntry entry{};
    P2ePak pak{};
    p2e::Bytes blob;
    P2eWorld w{};
    P2eQueryHit h{};

    Geometry()
    {
        scene.header.collision = P2E_NONE;
        scene.header.section[P2E_SEC_COLLIDER].offset = offsetof(Scene, boxes);
        for (auto& m : matrices) p2e_mat4_identity(&m);
        w.scene = &scene.header;
        w.matrices = matrices;
        w.visible = visible;
        w.pak = &pak;
    }
    void grid(const std::vector<p2e::Triangle>& faces)
    {
        blob = p2e::collisionBlob(faces);
        scene.header.collision = 0;
        pak.entries = &entry;
        pak.data = blob.data();
        pak.size = blob.size();
        entry.size = static_cast<uint32_t>(blob.size());
    }
    P2eQueryResult sweep(V start, V delta, float radius)
    {
        return p2e_query_sphere(&w, start.data(), delta.data(), radius, P2E_QUERY_ALL, &h);
    }
    P2eQueryResult segment(V a, V b, P2eQueryFilter filter = all)
    {
        return p2e_query_segment(&w, a.data(), b.data(), filter, &h);
    }
};

void queryBoundaries()
{
    Geometry g;
    auto& count = g.scene.header.section[P2E_SEC_COLLIDER].count;
    count = 1;
    g.scene.boxes[0] = {1, {4098, 0, 0}, {2, 2, 2}};
    for (const float radius : {0.05f, 0.3f}) {
        const float x = 4096 - radius;
        CHECK(g.sweep({x, 0, 0}, {1, 0, 0}, radius) == P2E_QUERY_HIT);
        CHECK(near(g.h.fraction, (4096 - x) - radius, 1e-8f) && near(g.h.normal, {-1, 0, 0}));
        CHECK(g.sweep({x, 0, 0}, {}, radius) == P2E_QUERY_MISS);
    }
    g.scene.boxes[0] = {1, {0.5f, 0, 0}, {0.5f, 1, 200}};
    CHECK(g.segment({-1e-7f, 0, 0}, {1e-7f, 0, 100}) == P2E_QUERY_HIT && near(g.h.fraction, 0.5f));
    CHECK(g.sweep({std::nextafter(-0.5f, -1.0f), 0, 0}, {2.38418579e-7f, 0, 100}, 0.5f) == P2E_QUERY_HIT);
    CHECK(near(g.h.fraction, 0.25f) && near(g.h.normal, {-1, 0, 0}));
    CHECK(g.segment({0, 1, 0}, {0, 0, 0}) == P2E_QUERY_HIT && g.h.fraction == 0 && near(g.h.normal, {0, 1, 0}));
    CHECK(g.segment({0.5f, 0, 0}, {0.5f, -2, 0}) == P2E_QUERY_HIT && near(g.h.normal, {}));

    const V tiny{1e-24f, 0, 0}, start{-2, 0, 0};
    CHECK(g.segment({}, {0, 1e-24f, 0}) == P2E_QUERY_INVALID);
    CHECK(p2e_query_ray(&g.w, start.data(), tiny.data(), 3, boxes, &g.h) == P2E_QUERY_INVALID);
    CHECK(g.sweep({-0.25f, 0, 0}, {-1e-24f, 0, 0}, 0.5f) == P2E_QUERY_INVALID);
    CHECK(g.sweep({0.25f, 0, 0}, {}, 1e-24f) == P2E_QUERY_INVALID);
    CHECK(g.sweep({0.25f, 0, 0}, {}, 1e-9f) == P2E_QUERY_HIT);
    g.scene.boxes[0].center[0] = 1e12f;
    CHECK(g.segment({}, {1, 0, 0}) == P2E_QUERY_INVALID);
    count = 0;
    g.grid({{0, 0, 0, 10000, 0, 0, 0, 0, 10000}});
    CHECK(g.sweep({5000.04f, 1, 5000.04f}, {0, -2, 0}, 0.05f) == P2E_QUERY_MISS);
    CHECK(g.sweep({5000.02f, 1, 5000.02f}, {0, -2, 0}, 0.05f) == P2E_QUERY_HIT);
    CHECK(g.h.fraction > 0.475f && g.h.fraction < 0.5f && g.h.normal[0] > 0.3f);
    CHECK(g.segment({3, 0.2f, 4}, {1, 0, 1}) == P2E_QUERY_HIT && g.h.fraction == 1);
    for (const float sign : {-1.0f, 1.0f}) {
        const V above{1, sign * 5e-7f, 1};
        CHECK(g.sweep(above, {0, sign, 0}, 0.5f) == P2E_QUERY_MISS);
        CHECK(g.sweep(above, {0, -sign, 0}, 0.5f) == P2E_QUERY_HIT && near(g.h.normal, {0, sign, 0}));
        CHECK(g.sweep({1, 0, 1}, {0, sign, 0}, 0.5f) == P2E_QUERY_HIT && near(g.h.normal, {0, -sign, 0}));
    }
    g.grid({{0, 0, 0, 1, 0, 0, 2, 0, 0}});
    CHECK(g.sweep({1, 1, 0}, {0, -2, 0}, 0.5f) == P2E_QUERY_MISS);
    CHECK(g.sweep({1, 0, 0}, {}, 0.5f) == P2E_QUERY_MISS);
    g.grid({{0, -1e12f, 0, 0, 1e12f, 0, 0, 0, 20}});
    CHECK(g.sweep({-0.25f, 0, 2}, {1, 0, 0}, 0.5f) == P2E_QUERY_INVALID);
    CHECK(g.sweep({-0.25f, 0, 2}, {}, 0.5f) == P2E_QUERY_INVALID);
    g.grid({{-125, 3, -119, 129, 3, -119, -125, 3, 135}, {-0.4f, 0, -0.4f, 0.4f, 0, -0.4f, 0, 0, 0.4f}});
    CHECK(g.segment({-2.6e9f, 2.6e5f, -2.88e9f}, {2.6e9f, -2.6e5f, 2.88e9f}) == P2E_QUERY_INVALID);
    CHECK(g.segment({-65000, 6.5f, -65536}, {65000, -6.5f, 65536}) == P2E_QUERY_HIT && near(g.h.fraction, 0.5f));
    g.grid({{1e6f, 0, 0, 1e6f, 0, 1, 1e6f, 1, 0}});
    CHECK(g.segment({}, {1, 0, 0}) == P2E_QUERY_INVALID);
}

void tieNormals()
{
    Geometry g;
    const V a{-1, 1, 0}, b{1, -1, 0}, d{0.70710677f, -0.70710677f, 0};
    float n[3];
    g.grid({{0, -2, -2, 0, 2, -2, 0, 0, 2}, {-2, 0, -2, 2, 0, -2, 0, 0, 2}});
    CHECK(near(p2e_world_raycast(&g.w, a.data(), d.data(), 3, n), std::sqrt(2.0f)) && near(n, {0, 1, 0}));
    CHECK(g.segment(a, b) == P2E_QUERY_HIT && g.h.index == 0 && near(g.h.normal, {-1, 0, 0}));
    g.scene.header.section[P2E_SEC_COLLIDER].count = 2;
    g.scene.boxes[0] = {1, {1, 0, 0}, {1, 2, 2}};
    g.scene.boxes[1] = {2, {0, -1, 0}, {2, 1, 2}};
    CHECK(g.segment(a, b) == P2E_QUERY_HIT && g.h.type == P2E_QUERY_BOX && g.h.index == 1);
    g.scene.header.collision = P2E_NONE;
    CHECK(near(p2e_world_raycast(&g.w, a.data(), d.data(), 3, n), std::sqrt(2.0f)) && near(n, {0, 1, 0}));
    CHECK(g.segment(a, b) == P2E_QUERY_HIT && g.h.index == 1 && near(g.h.normal, {-1, 0, 0}));
}

void repeatedTriangles()
{
    Geometry g;
    // Large overlapping triangles appear in all four cells at the centre.
    // Indices 0 and 32 must still be tested independently, including ties
    // after a closer hit shortens the cast.
    const p2e::Triangle floor{-8, 0, -8, 8, 0, -8, 0, 0, 8};
    const p2e::Triangle upper{-8, 1, -8, 8, 1, -8, 0, 1, 8};
    std::vector<p2e::Triangle> faces(34, floor);
    faces[32] = faces[33] = upper;
    g.grid(faces);
    CHECK(g.segment({0, 2, 0}, {0, -1, 0}) == P2E_QUERY_HIT);
    CHECK(g.h.index == 32 && near(g.h.fraction, 1.0f / 3) && near(g.h.normal, {0, 1, 0}));
    CHECK(g.h.cells == 4 && g.h.candidates == 4 * faces.size());
    CHECK(g.sweep({0, 2, 0}, {0, -3, 0}, 0.25f) == P2E_QUERY_HIT);
    CHECK(g.h.index == 32 && near(g.h.fraction, 0.25f));
    CHECK(g.sweep({0, -1, 0}, {0, 3, 0}, 0.25f) == P2E_QUERY_HIT);
    CHECK(g.h.index == 0 && near(g.h.fraction, 0.25f));
}

void casts(const fs::path& dir)
{
    Level l(dir, "casts");
    l.floor();
    l.solid({1, 1, 1}, {2, 2, 2});
    l.box({-4, 1, 1}, {2, 2, 2});
    l.box({1, 1, 1}, {2, 2, 2});
    l.box({-8, 1, 1}, {2, 2, 2}).enabled = false;
    l.build();
    P2eQueryHit h{};
    const auto segment = [&](V a, V b, P2eQueryFilter f) {
        return p2e_query_segment(&l.w, a.data(), b.data(), f, &h);
    };
    const V a{-30, 1, 1}, b{30, 1, 1}, d{2, 0, 0}, zero{};
    CHECK(segment(a, b, all) == P2E_QUERY_HIT && h.type == P2E_QUERY_BOX && h.index == 2);
    CHECK(near(h.fraction, 25.0f / 60) && near(h.normal, {-1, 0, 0}));
    CHECK(p2e_query_ray(&l.w, a.data(), d.data(), 25, boxes, &h) == P2E_QUERY_HIT);
    CHECK(h.cells == 0 && h.candidates == 2 && near(h.fraction, 1));
    CHECK(segment(a, b, triangles) == P2E_QUERY_HIT && h.type == P2E_QUERY_STATIC && h.index >= 12 && h.index < 24);
    const auto triangle = h.index;
    CHECK(near(h.fraction, 0.5f) && near(h.normal, {-1, 0, 0}));
    CHECK(segment(a, {0, 1, 1}, triangles) == P2E_QUERY_HIT && h.index == triangle && near(h.fraction, 1));
    CHECK(segment(b, a, all) == P2E_QUERY_HIT && h.type == P2E_QUERY_BOX && h.index == 3);
    CHECK(near(h.normal, {1, 0, 0}));
    CHECK(segment({1, 1, 1}, b, triangles) == P2E_QUERY_HIT && near(h.fraction, 1.0f / 29));
    CHECK(segment({1, 1, 1}, b, boxes) == P2E_QUERY_HIT && h.fraction == 0 && near(h.normal, zero));
    CHECK(segment(a, b, {0, -1}) == P2E_QUERY_MISS && !h.cells && !h.candidates);
    CHECK(segment(a, b, {8, -1}) == P2E_QUERY_INVALID);
    CHECK(segment(a, a, all) == P2E_QUERY_INVALID);
    CHECK(segment(a, b, {P2E_QUERY_ALL, 1.01f}) == P2E_QUERY_INVALID);
    CHECK(segment(a, {0, std::numeric_limits<float>::infinity(), 0}, all) == P2E_QUERY_INVALID);
    CHECK(p2e_query_ray(&l.w, a.data(), d.data(), -1, all, &h) == P2E_QUERY_INVALID);
    CHECK(p2e_query_ray(&l.w, a.data(), zero.data(), 1, all, &h) == P2E_QUERY_INVALID);
    CHECK(p2e_query_ray(&l.w, zero.data(), d.data(), 0, triangles, &h) == P2E_QUERY_HIT && h.fraction == 0);
    CHECK(segment({-0.0001f, 1, 1}, {0.0001f, 1, 1}, triangles) == P2E_QUERY_HIT && near(h.fraction, 0.5f));

    // Grid starts at (-20,-20), size 2. A vertical cast on a corner visits
    // all four cells. A cast along a grid line visits both adjacent columns.
    CHECK(segment({0, 4, 0}, {0, -1, 0}, triangles) == P2E_QUERY_HIT && h.cells == 4 && near(h.fraction, 0.4f));
    CHECK(segment({0, 1, -30}, {0, 1, 30}, triangles) == P2E_QUERY_HIT && h.cells == 42 && near(h.fraction, 0.5f));
    CHECK(segment({-20, 1, -20}, {-20, -1, -20}, triangles) == P2E_QUERY_HIT && h.cells == 1);
    CHECK(segment({-21, 1, -20}, {-21, 1, 20}, triangles) == P2E_QUERY_MISS && !h.cells);
    CHECK(segment({-30, 1, -30}, {30, 1, 30}, triangles) == P2E_QUERY_HIT && near(h.fraction, 0.5f));
    CHECK(h.cells == 61); // 21 diagonal cells and two neighbours at each of 20 corners
    CHECK(segment({30, 1, 30}, {-30, 1, -30}, triangles) == P2E_QUERY_HIT && h.cells == 61);
}

void traversalCost(const fs::path& dir)
{
    for (const int side : {40, 254}) {
        Level l(dir, side == 40 ? "room" : "field");
        l.floor(static_cast<float>(side));
        l.solid({0, 1, 0}, {2, 2, 2});
        l.build();
        const auto* grid = static_cast<const P2eCollisionHeader*>(p2e_pak_blob(l.w.pak, l.w.scene->collision));
        // Endpoints outside opposite corners. The old clipped rectangle
        // visited the entire grid and tested exactly every index in the blob.
        const V a{-150, 1, -150}, b{150, 1, 150};
        P2eQueryHit hit{};
        CHECK(p2e_query_segment(&l.w, a.data(), b.data(), triangles, &hit) == P2E_QUERY_HIT);
        CHECK(near(hit.fraction, 149.0f / 300));
        CHECK(hit.cells <= 2 * (grid->columns + grid->rows));
        CHECK(hit.candidates < grid->index_count);
        std::printf("  %ux%u diagonal: cells %u -> %u, candidates %u -> %u\n", grid->columns, grid->rows,
                    grid->columns * grid->rows, hit.cells, grid->index_count, hit.candidates);
    }
}

void sweeps(const fs::path& dir)
{
    Level l(dir, "sweeps");
    l.solid({0, 0, 0}, {2, 2, 2});
    l.box({0, 0, 0}, {2, 2, 2});
    l.build();
    P2eQueryHit hit{};
    for (const auto mask : {P2E_QUERY_BOX, P2E_QUERY_STATIC}) {
        const auto sweep = [&](V start, V delta, float radius = 0.5f) {
            return p2e_query_sphere(&l.w, start.data(), delta.data(), radius, mask, &hit);
        };
        for (const float side : {-1.0f, 1.0f}) {
            const V inward{-side, 0, 0}, outward{side, 0, 0}, touch{1.5f * side, 0, 0};
            CHECK(sweep({side * 100, 0, 0}, {-side * 200, 0, 0}) == P2E_QUERY_HIT);
            CHECK(hit.type == mask && near(hit.fraction, 98.5f / 200) && near(hit.normal, outward));
            CHECK(sweep({side * 2.5f, 0, 0}, inward) == P2E_QUERY_HIT && near(hit.fraction, 1));
            CHECK(sweep(touch, inward) == P2E_QUERY_HIT && hit.fraction == 0 && near(hit.normal, outward));
            CHECK(sweep(touch, outward) == P2E_QUERY_MISS);
            CHECK(sweep(touch, {0, 0, 1}) == P2E_QUERY_MISS);
            CHECK(sweep(touch, {}) == P2E_QUERY_HIT && hit.fraction == 0);
            CHECK(sweep({1.25f * side, 0, 0}, inward) == P2E_QUERY_HIT && hit.fraction == 0);
            CHECK(sweep({1.25f * side, 0, 0}, outward) == P2E_QUERY_MISS);
        }
        // Outside the face: rounded edge, vertex, and a near miss inside
        // the expanded AABB. The centre line never enters the static grid.
        CHECK(sweep({-3, 0, -1.3f}, {6, 0, 0}) == P2E_QUERY_HIT);
        CHECK(near(hit.fraction, 1.6f / 6) && near(hit.normal, {-0.8f, 0, -0.6f}));
        CHECK(sweep({-3, 1.3f, -1.3f}, {6, 0, 0}) == P2E_QUERY_HIT);
        CHECK(near(hit.fraction, (2 - std::sqrt(0.07f)) / 6) && near(hit.normal, {-std::sqrt(0.28f), 0.6f, -0.6f}));
        CHECK(sweep({-3, 1.4f, -1.4f}, {6, 0, 0}) == P2E_QUERY_MISS);
        CHECK(sweep({}, {}) == (mask == P2E_QUERY_BOX ? P2E_QUERY_HIT : P2E_QUERY_MISS));
        CHECK(sweep({}, {}, 0) == P2E_QUERY_INVALID);
    }
}

void spheres(const fs::path& dir)
{
    Level l(dir, "spheres");
    l.floor();
    l.solid({-5.5f, 1, 0}, {1, 2, 10});      // a wall whose face is x = -5
    l.solid({0, 1, -5.5f}, {10, 2, 1});      // and one at z = -5
    l.solid({5, 2, 5}, {4, 4, 4});           // a static cube, x 3..7
    l.box({10, 1, 0}, {2, 2, 2});            // a box collider, x 9..11
    l.box({0, 1, 10}, {2, 2, 2}, {0, 45, 0}); // one turned by 45 degrees
    l.box({-10, 1, 10}, {2, 2, 2});
    l.scene.entities.back().enabled = false;
    l.build();

    V c = {0, 0.2f, 0};
    CHECK(l.push(c, 0.5f) && near(c.data(), {0, 0.5f, 0}));
    c = {0, 0.6f, 0};
    CHECK(!l.push(c, 0.5f) && c == (V{0, 0.6f, 0}));
    c = {0, 0.5f, 0}; // touching is not overlapping
    CHECK(!l.push(c, 0.5f));
    c = {-4.8f, 1, 0};
    CHECK(l.push(c, 0.5f) && near(c.data(), {-4.5f, 1, 0}));
    // An inner corner where the walls overlap or abut, and the floor with them.
    // NOTE: these two walls abut, so the end face of one is a surface inside the
    // corner: the result is clear of all three but not the exact corner point.
    c = {-4.8f, 0.3f, -4.8f};
    CHECK(l.push(c, 0.5f) && near(c.data(), {-4.5055f, 0.5476f, -4.5f}, 0.002f));
    CHECK(c[0] >= -4.51f && c[1] >= 0.5f && c[2] >= -4.51f);
    // On the surface itself: out along the face's front.
    c = {0, 0, 0};
    CHECK(l.push(c, 0.5f) && near(c.data(), {0, 0.5f, 0}));
    // Against an outer edge: pushed straight away from it.
    c = {2.8f, 2, 2.8f};
    const float out = 3 - 0.5f / std::sqrt(2.0f);
    CHECK(l.push(c, 0.5f) && near(c.data(), {out, 2, out}));
    // NOTE: static geometry is surfaces. A sphere wholly inside stays there.
    c = {5, 2, 5};
    CHECK(!l.push(c, 0.5f) && c == (V{5, 2, 5}));
    // A box collider is solid: its centre leaves by the nearest face.
    c = {10.8f, 1, 0.1f};
    CHECK(l.push(c, 0.5f) && near(c.data(), {11.5f, 1, 0.1f}));
    c = {10, 1.9f, 0};
    CHECK(l.push(c, 0.5f) && near(c.data(), {10, 2.5f, 0}));
    // NOTE: a turned box collides as the axis-aligned box around it (half 1.414).
    c = {1.5f, 1, 11.5f};
    CHECK(l.push(c, 0.2f));
    CHECK(near(l.ray({1.3f, 1, 0}, {0, 0, 1}, 20), 10 - std::sqrt(2.0f)));
    c = {-10, 1, 10}; // disabled
    CHECK(!l.push(c, 0.5f) && l.ray({-10, 5, 10}, {0, -1, 0}, 3.5f) < 0);
}

struct Walked {
    float x, feet;
    bool grounded;
    float lowest; // of the feet, after any step
};

// Walks +x from x = -3 onto a ramp that starts at x = 0 and rises at `degrees`.
Walked slope(const fs::path& dir, float degrees, int frames, bool drop = false)
{
    const std::string name = "slope" + std::to_string(static_cast<int>(degrees)) + "_" + std::to_string(frames);
    Level l(dir, name.c_str());
    const float rise = 6 * std::tan(degrees * 3.14159265f / 180);
    const std::string obj = "v 0 0 -3\nv 0 0 3\nv 6 " + std::to_string(rise) + " 3\nv 6 " + std::to_string(rise) +
                            " -3\nvt 0 0\nf 1/1 2/1 3/1 4/1\n";
    p2e::writeFileAtomic(dir / (name + ".obj"), obj);
    l.floor();
    l.solid({0, 0, 0}, {1, 1, 1}, l.project.importAsset(dir / (name + ".obj")));
    l.player(drop ? V{2, 5, 0} : V{-3, 0, 0});
    l.build();
    float lowest = 0;
    for (int i = 0; i < frames; i++) {
        l.walk(1, drop ? 0.0f : 1.0f, 0);
        lowest = std::min(lowest, l.feet());
    }
    return {l.position()[0], l.feet(), l.w.player.grounded != 0, lowest};
}

void slopes(const fs::path& dir)
{
    // 90 frames is 6 units: three on the flat, three on the ramp.
    for (const float degrees : {15.0f, 30.0f, 45.0f, 50.0f}) {
        const Walked at = slope(dir, degrees, 90);
        const float height = at.x * std::tan(degrees * 3.14159265f / 180);
        CHECK(near(at.x, 3, 0.05f) && at.grounded && near(at.feet, height, 0.05f));
    }
    // A normal below 0.6 (steeper than about 53 degrees) is not ground: the walker
    // does not get past the foot of such a slope.
    // The steep ramp must not hide the supporting floor behind it.
    for (const float degrees : {55.0f, 60.0f, 70.0f}) {
        const Walked at = slope(dir, degrees, 600);
        CHECK(std::fabs(at.x) < 0.1f);
        CHECK(at.grounded && near(at.lowest, 0) && near(at.feet, 0));
    }
    // A fall onto a steep face must slide downhill instead of hanging in midair.
    const Walked landed = slope(dir, 60, 120, true);
    CHECK(landed.x < 0.1f && landed.grounded && near(landed.feet, 0) && near(landed.lowest, 0));
}

void corners(const fs::path& dir)
{
    Level l(dir, "corners");
    l.floor();
    l.solid({-5.5f, 1.5f, 0}, {1, 3, 12}); // face x = -5
    l.solid({0, 1.5f, -5.5f}, {12, 3, 1}); // face z = -5
    l.solid({3, 1.5f, 0}, {1, 3, 1});      // a pillar, x 2.5..3.5, z -0.5..0.5
    l.player({-3, 0, -3});
    l.build();

    // Into the inner corner: a radius from both walls, and no jitter there.
    l.walk(120, -1, -1);
    CHECK(near(l.position()[0], -4.7f, 0.01f) && near(l.position()[2], -4.7f, 0.01f));
    const V rest = {l.position()[0], l.position()[1], l.position()[2]};
    for (int i = 0; i < 120; i++) {
        l.walk(1, -1, -1);
        CHECK(near(l.position(), rest, 1e-4f));
    }
    CHECK(l.w.player.grounded);

    // Straight at the pillar's corner, off centre: the body slides past it.
    l.position()[0] = 0;
    l.position()[2] = 0.65f;
    l.walk(90, 1, 0);
    CHECK(l.position()[0] > 5 && l.position()[2] > 0.79f && l.position()[2] < 1.0f && near(l.feet(), 0));
    // Dead on its face: stopped.
    l.position()[0] = 0;
    l.position()[2] = 0;
    l.walk(90, 1, 0);
    CHECK(near(l.position()[0], 2.2f, 0.01f) && near(l.position()[2], 0, 1e-4f));
}

// A wall 2 cm thick at x = 0; the walker starts 3 units to one side and pushes at it.
float rush(const fs::path& dir, const char* name, float radius, float dt, int frames, float from = -3, bool box = false)
{
    Level l(dir, name);
    l.floor();
    if (box) l.box({0, 1.5f, 0}, {0.02f, 3, 6});
    else l.solid({0, 1.5f, 0}, {0.02f, 3, 6});
    p2e::FpsPlayer p;
    p.moveSpeed = 100; // the most the cooker allows
    p.radius = radius;
    l.player({from, 0, 0}, p);
    l.build();
    const float side = from < 0 ? -1.0f : 1.0f;
    const V touching{side * (radius + 0.01f), 1, 0}, inward{-side, 0, 0};
    P2eQueryHit hit{};
    CHECK(p2e_query_sphere(&l.w, touching.data(), inward.data(), radius, P2E_QUERY_ALL, &hit) == P2E_QUERY_HIT);
    CHECK(near(hit.fraction, 0) && near(hit.normal, {side, 0, 0}));
    l.walk(frames, -side, 0, dt);
    return l.position()[0];
}

void support(const fs::path& dir)
{
    p2e::FpsPlayer p;
    p.radius = 0.05f;
    p.height = 1.8f;
    p.eyeHeight = 1.65f;
    p.stepHeight = 0.3f;
    p.moveSpeed = 100;
    p.gravity = 0;
    for (const float dt : {1.0f / 60, 0.2f}) {
        Level l(dir, dt < 0.1f ? "translated" : "translated-capped");
        l.box({4096.01f, 1, 0}, {0.02f, 2, 4});
        l.player({4096 - p.radius, 0, 0}, p);
        l.build();
        l.walk(1, 1, 0, dt);
        // 4096.01f - 0.01f rounds one float below 4096.
        const float face = 4096.01f - 0.01f;
        CHECK(l.position()[0] <= 4096 - p.radius && near(l.position()[0], face - p.radius, 0.00025f));
    }
    p.gravity = 200;
    p.maxFall = 100;
    for (int i = 0; i < 6; i++) {
        Level l(dir, ("support" + std::to_string(i)).c_str());
        if (i % 2) l.box({0, -0.5f, 0}, {20, 1, 20});
        else l.floor(64);
        p.stepHeight = i < 4 ? 0.3f : 0.0f;
        l.player({0, i < 4 ? 2.0f : 0.0f, 0}, p);
        l.build();
        if (i < 2) l.w.player.rise = -60;
        for (int frame = 0; frame < (i < 2 ? 2 : 120); frame++) {
            l.walk(1, 0, 0, i < 2 ? 0.2f : 1.0f / 60);
            CHECK(l.feet(p) >= -0.001f);
            if (i < 2 || i >= 4 || frame == 119)
                CHECK(l.w.player.grounded && l.w.player.rise == 0 && near(l.feet(p), 0));
        }
    }
    Level l(dir, "low-ceiling");
    l.box({0, -0.5f, 0}, {20, 1, 20});
    l.box({1, 0.1f, 0}, {2, 0.2f, 4});
    l.box({0, 2.3f, 0}, {20, 1, 20});
    p = {};
    p.gravity = 0;
    l.player({-0.1f, 0, 0}, p);
    l.build();
    l.w.player.grounded = 1;
    for (int i = 0; i < 4; i++) {
        l.walk(1, 1, 0);
        CHECK(l.position()[0] < 0 && l.w.player.grounded && near(l.feet(p), 0));
        CHECK(l.feet(p) + p.height <= 1.8f);
    }
}

// The body check on upward ground correction must stop a step that does not
// fit without holding a walker that is already squeezed, or merely touching.
void clearance(const fs::path& dir)
{
    p2e::FpsPlayer p; // 1.7 tall
    const auto room = [&](const char* name, float ceiling) {
        auto l = std::make_unique<Level>(dir, name);
        l->box({0, -0.5f, 0}, {20, 1, 20});
        l->box({0, ceiling + 0.5f, 0}, {20, 1, 20});
        return l;
    };
    {
        // Each rise is under a millimetre, but after repeated substeps the
        // same ramp would put the head through the static ceiling.
        Level l(dir, "shallow-ramp-ceiling");
        const auto ramp = dir / "shallow-ramp.obj";
        p2e::writeFileAtomic(ramp, "v 0 0 -3\nv 0 0 3\nv 6 0.048 3\nv 6 0.048 -3\nvt 0 0\nf 1/1 2/1 3/1 4/1\n");
        l.floor();
        l.solid({0, 0, 0}, {1, 1, 1}, l.project.importAsset(ramp));
        const float ceiling = p.height + 0.022f;
        l.solid({3, ceiling + 0.5f, 0}, {12, 1, 8});
        l.player({-0.1f, 0, 0}, p);
        l.build();
        for (int i = 0; i < 120; i++) {
            l.walk(1, 1, 0);
            CHECK(l.feet(p) + p.height <= ceiling + 0.0011f);
        }
        CHECK(l.position()[0] > 2 && l.position()[0] < 3.1f && l.w.player.grounded);
    }
    {
        // A ceiling exactly as high as the walker.
        auto l = room("exact-fit", p.height);
        l->player({0, 0, 0}, p);
        l->build();
        l->walk(60, 1, 0);
        CHECK(l->position()[0] > 3 && l->w.player.grounded && near(l->feet(p), 0));
    }
    {
        // A box lowered into the walker's head, as by a closing door.
        auto l = room("crushed", 1.6f);
        l->player({0, 0, 0}, p);
        l->build();
        l->walk(60, 1, 0);
        CHECK(l->position()[0] > 3 && l->feet(p) > -0.11f);
        l->walk(60, -1, 0);
        CHECK(std::fabs(l->position()[0]) < 0.5f);
    }
    {
        // The floor raised under a walker, as by a lift, so that the head
        // never presses on anything but the walker cannot be lifted clear.
        auto l = room("lifted", 1.61f);
        l->player({0, -0.1f, 0}, p);
        l->build();
        l->w.player.grounded = 1;
        l->walk(60, 1, 0);
        CHECK(l->position()[0] > 3 && l->w.player.grounded && l->feet(p) > -0.11f);
    }
    {
        // Pushing diagonally into a step under a low ceiling slides along it.
        auto l = room("step-slide", 1.8f);
        l->box({1, 0.1f, 0}, {2, 0.2f, 18});
        l->player({-0.1f, 0, 0}, p);
        l->build();
        l->walk(60, 0.7f, 0.7f);
        CHECK(l->position()[0] < 0 && l->position()[2] > 2 && l->w.player.grounded && near(l->feet(p), 0));
    }
    {
        // Falling onto a step with no room to stand must not pin the walker.
        auto l = room("step-fall", 1.8f);
        l->box({1, 0.1f, 0}, {2, 0.2f, 18});
        l->player({0.5f, 0.05f, 0}, p);
        l->build();
        l->walk(30, 0, 0);
        l->walk(60, -1, 0);
        CHECK(l->position()[0] < -2 && l->w.player.grounded && near(l->feet(p), 0));
    }
    // Walls turned off the grid axes, under a ceiling that just fits.
    for (const float turn : {17.0f, 30.0f, 61.0f}) {
        auto l = room(("turned" + std::to_string(static_cast<int>(turn))).c_str(), p.height);
        l->solid({0, 0.8f, -2}, {12, 1.6f, 0.5f}, p2e::kBuiltinCube, {0, turn, 0});
        l->player({0, 0, 0}, p);
        l->build();
        l->walk(60, 0, -1); // into it
        const float x = l->position()[0];
        l->walk(60, 0, -1);
        CHECK(std::fabs(l->position()[0] - x) > 0.5f && l->w.player.grounded && near(l->feet(p), 0));
    }
}

void thinWalls(const fs::path& dir)
{
    // The fastest walker is held, from either side, at the platforms' 1/60 s step.
    CHECK(near(rush(dir, "fast", 0.3f, 1.0f / 60, 20), -0.31f, 0.01f));
    CHECK(near(rush(dir, "fast-back", 0.3f, 1.0f / 60, 20, 3), 0.31f, 0.01f));
    // Even when the 32 substeps exceed the radius, sweep the whole motion.
    CHECK(near(rush(dir, "long-step", 0.3f, 0.1f, 3), -0.31f, 0.01f));
    CHECK(near(rush(dir, "longer-step", 0.3f, 0.2f, 20), -0.31f, 0.01f));
    CHECK(near(rush(dir, "longer-step-back", 0.3f, 0.2f, 20, 3), 0.31f, 0.01f));
    // Minimum radius against both geometry classes.
    CHECK(near(rush(dir, "needle", 0.05f, 1.0f / 60, 20), -0.06f, 0.01f));
    CHECK(near(rush(dir, "needle-back", 0.05f, 1.0f / 60, 20, 3), 0.06f, 0.01f));
    CHECK(near(rush(dir, "box", 0.05f, 1.0f / 60, 20, -3, true), -0.06f, 0.01f));
    CHECK(near(rush(dir, "box-back", 0.05f, 1.0f / 60, 20, 3, true), 0.06f, 0.01f));

    // 2D: tiles 8 px wide against the fastest player the cooker allows.
    Level l(dir, "tiles");
    p2e::Entity ground;
    ground.id = p2e::newId();
    ground.name = "Ground";
    ground.transform2d = p2e::Transform2D{};
    p2e::Tilemap map;
    map.tileSize = {8, 8};
    map.width = 200;
    map.height = 4;
    map.flags = {P2E_TILE_SOLID};
    for (int y = 0; y < 4; y++) map.setCell(50, y, 1); // a wall at x 400..408
    ground.tilemap = map;
    p2e::Entity runner;
    runner.id = p2e::newId();
    runner.name = "Runner";
    runner.transform2d = p2e::Transform2D{{40, 16}};
    p2e::Player p;
    p.halfSize = {4, 4};
    p.moveSpeed = 2000;
    p.topDown = true;
    runner.player = p;
    l.scene.entities = {ground, runner};
    l.build();
    const P2eInput right{P2E_PAD_RIGHT, 0, 0, 0, 0};
    for (int i = 0; i < 30; i++) p2e_world_update(&l.w, 1.0f / 60, &right);
    CHECK(near(l.w.entities[1].position[0], 396));
    l.w.entities[1].position[0] = 40;
    // NOTE: 2D has the same 32-step limit. 1000 px in one update is 32 steps of
    // 31 px, which skips the wall. A platform's 1/60 s step moves 33 px at most.
    p2e_world_update(&l.w, 0.5f, &right);
    CHECK(near(l.w.entities[1].position[0], 1040));
}

} // namespace

void collisionTests(const fs::path& dir)
{
    rays(dir);
    casts(dir);
    queryBoundaries();
    tieNormals();
    repeatedTriangles();
    traversalCost(dir);
    sweeps(dir);
    spheres(dir);
    slopes(dir);
    corners(dir);
    thinWalls(dir);
    support(dir);
    clearance(dir);
}
