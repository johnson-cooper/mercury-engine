// Particle emitters (contract C21): what the cooker writes and refuses, what the
// loader refuses, what the runtime simulates and what it asks a renderer to draw.
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "areas.hpp"
#include "harness.hpp"
#include "store.hpp"

namespace particles {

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

static p2e::Entity flat(const std::string& name, float x, float y)
{
    p2e::Entity e;
    e.id = p2e::newId();
    e.name = name;
    p2e::Transform2D t;
    t.position = {x, y};
    e.transform2d = t;
    return e;
}

// An emitter that gives `count` particles at once and nothing after, which stay
// where they are born: what a test changes is all that happens.
static p2e::ParticleEmitter still(int count)
{
    p2e::ParticleEmitter p;
    p.maximum = count;
    p.burst = count;
    p.rate = 0;
    p.lifetime = 100;
    p.lifetimeVariation = 0;
    p.speed = 0;
    p.speedVariation = 0;
    p.spread = 0;
    p.startSize = p.endSize = 1;
    p.startColor = p.endColor = {255, 255, 255, 255};
    return p;
}

// A camera at the origin looking down -z, and one emitter five metres ahead.
struct Level {
    p2e::Project project;
    p2e::Scene scene;
    p2e::Id camera = 0, emitter = 0;
    p2e::ParticleEmitter& particles() { return *at(emitter).particles; }
    p2e::Entity& at(p2e::Id id)
    {
        for (auto& e : scene.entities)
            if (e.id == id) return e;
        throw std::runtime_error("no such entity");
    }
};

static Level level(const fs::path& dir, const p2e::ParticleEmitter& emitter)
{
    Level l;
    l.project = p2e::createProject(dir / p2e::idToString(p2e::newId()), "Particles");
    l.scene = p2e::loadScene(l.project);
    l.scene.entities.clear();
    p2e::Entity camera = entity("Camera", 0, 0, 0);
    camera.camera = p2e::Camera{60, 0.1f, 200};
    l.camera = camera.id;
    l.scene.entities.push_back(camera);
    p2e::Entity fire = entity("Fire", 0, 0, -5);
    fire.particles = emitter;
    l.emitter = fire.id;
    l.scene.entities.push_back(fire);
    return l;
}

// --- What a renderer is asked to draw ----------------------------------------

struct Cloud {
    std::uint32_t texture, flags, count;
    int canvas;
    std::vector<float> positions;
    std::vector<std::uint8_t> colors;
    std::array<float, 4> bounds;
    std::array<float, 3> centre(std::uint32_t i) const
    {
        std::array<float, 3> out{};
        for (int v = 0; v < 6; v++)
            for (int k = 0; k < 3; k++) out[k] += positions[4 * (6 * i + v) + k] / 6;
        return out;
    }
    float side(std::uint32_t i) const // of a world quad, from its top left to its bottom left
    {
        float sum = 0;
        for (int k = 0; k < 3; k++) sum += std::pow(positions[4 * (6 * i + 1) + k] - positions[4 * (6 * i) + k], 2.0f);
        return std::sqrt(sum);
    }
};

struct Seen {
    std::string order; // m mesh, q quads, p particles
    std::vector<Cloud> clouds;
};

static Seen seen(const P2eWorld& w, const P2eView* view = nullptr)
{
    Seen s;
    P2eRenderer r{};
    r.ctx = &s;
    r.set_view = [](void*, const P2eView*) {};
    r.draw_mesh = [](void* c, const P2eMeshDraw*) { static_cast<Seen*>(c)->order += 'm'; };
    r.draw_quads = [](void* c, std::uint32_t, const P2eQuad*, std::uint32_t, const std::uint8_t*) {
        static_cast<Seen*>(c)->order += 'q';
    };
    r.draw_sprite = [](void* c, const P2eSpriteDraw*) { static_cast<Seen*>(c)->order += 'q'; };
    r.draw_particles = [](void* c, const P2eParticleDraw* d) {
        auto& s = *static_cast<Seen*>(c);
        s.order += 'p';
        const std::size_t vertices = std::size_t(d->count) * (d->canvas ? 2 : 6);
        CHECK(reinterpret_cast<std::uintptr_t>(d->positions) % P2E_ALIGN == 0);
        CHECK(reinterpret_cast<std::uintptr_t>(d->colors) % P2E_ALIGN == 0);
        CHECK(d->count > 0 && (d->flags & P2E_MAT_DOUBLE_SIDED));
        s.clouds.push_back({d->texture, d->flags, d->count, d->canvas,
                            std::vector<float>(d->positions, d->positions + vertices * 4),
                            std::vector<std::uint8_t>(d->colors, d->colors + vertices * 4),
                            {d->bounds[0], d->bounds[1], d->bounds[2], d->bounds[3]}});
    };
    P2eWorld copy = w;
    if (view) copy.view_override = view;
    p2e_world_draw(&copy, &r);
    return s;
}

// --- A running copy ----------------------------------------------------------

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
    void step(int n = 1)
    {
        const P2eInput input{};
        for (int i = 0; i < n; i++) p2e_world_update(&w, kStep, &input);
    }
    std::uint32_t count(p2e::Id id) const { return p2e_particle_count(&w, index(id)); }
    Cloud cloud() const
    {
        const Seen s = seen(w);
        CHECK(s.clouds.size() == 1);
        return s.clouds.empty() ? Cloud{} : s.clouds[0];
    }
};

// --- Cooking -----------------------------------------------------------------

static const P2eSceneHeader* sceneOf(const P2ePak& pak, std::uint32_t entry)
{
    return static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, entry));
}

static const P2eEmitter* recordsOf(const P2ePak& pak, std::uint32_t entry)
{
    const P2eSceneHeader* s = sceneOf(pak, entry);
    return reinterpret_cast<const P2eEmitter*>(reinterpret_cast<const std::uint8_t*>(s) + s->section[P2E_SEC_EMITTER].offset);
}

static std::uint32_t entryOf(const P2ePak& pak, p2e::Id id)
{
    for (std::uint32_t i = 0; i < pak.header->asset_count; i++)
        if (pak.entries[i].asset_id == id) return i;
    return P2E_NONE;
}

// An emitter in the world and one on the canvas, the first textured.
static Level mixed(const fs::path& dir)
{
    p2e::ParticleEmitter p;
    p.texture = p2e::kBuiltinBadge;
    p.maximum = 200;
    p.rate = 90;
    p.burst = 7;
    p.lifetime = 2;
    p.lifetimeVariation = 0.5f;
    p.speed = 3;
    p.speedVariation = 1;
    p.spread = 180;
    p.gravity = -2;
    p.startSize = 0.5f;
    p.endSize = 0.25f;
    p.startColor = {10, 20, 30, 40};
    p.endColor = {50, 60, 70, 80};
    p.additive = true;
    Level l = level(dir, p);
    p2e::Entity sparks = flat("Sparks", 320, 224);
    sparks.particles = p2e::canvasEmitter();
    sparks.particles->emitting = false;
    l.scene.entities.push_back(sparks);
    return l;
}

static void cooking(const fs::path& dir)
{
    Level l = mixed(dir);
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    CHECK(p2e::cook(l.project, l.scene).pak == cooked.pak);
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.header) return;
    CHECK(pak.header->version == 13);
    const std::uint32_t modules = pak.header->required_modules;
    CHECK((modules & P2E_MODULE_PARTICLES) && (modules & P2E_MODULE_2D) && (modules & P2E_MODULE_3D));
    CHECK(p2e_pak_supported(&pak, P2E_MODULE_MASK));
    CHECK(!p2e_pak_supported(&pak, P2E_MODULE_MASK & ~P2E_MODULE_PARTICLES));

    const std::uint32_t scene = cooked.scenes[0].entry;
    CHECK(sceneOf(pak, scene)->section[P2E_SEC_EMITTER].count == 2);
    const P2eEmitter* r = recordsOf(pak, scene);
    CHECK(r[0].entity == 1 && r[1].entity == 2 && r[0].seed != 0 && r[1].seed != 0 && r[0].seed != r[1].seed);
    CHECK(r[0].texture == entryOf(pak, p2e::kBuiltinBadge) && r[1].texture == P2E_NONE);
    CHECK(r[0].flags == (P2E_EMITTER_ADDITIVE | P2E_EMITTER_EMITTING) && r[1].flags == P2E_EMITTER_CANVAS);
    CHECK(r[0].max == 200 && r[0].burst == 7);
    CHECK(r[0].rate == (3u << 15)); // 1.5 births a step
    CHECK(r[0].life == 120 && r[0].life_vary == 30);
    CHECK(r[0].speed == 3 && r[0].speed_vary == 1 && r[0].gravity == -2);
    CHECK(std::fabs(r[0].spread - 3.14159274f) < 1e-6f);
    CHECK(r[0].size[0] == 0.5f && r[0].size[1] == 0.25f);
    CHECK(r[0].color[0][0] == 10 && r[0].color[0][3] == 40 && r[0].color[1][0] == 50 && r[0].color[1][3] == 80);
    // The texture is uploaded with the scene, and only used ones are.
    std::uint8_t used[P2E_MAX_ASSETS];
    p2e_pak_scene_textures(&pak, scene, used);
    CHECK(used[r[0].texture]);

    // A project with no emitters cooks the sections empty and needs no particles.
    for (auto& e : l.scene.entities) e.particles.reset();
    const p2e::CookResult without = p2e::cook(l.project, l.scene);
    auto other = aligned(without.pak);
    P2ePak plain{};
    CHECK(p2e_pak_open(&plain, other.data(), without.pak.size()) == P2E_OK);
    CHECK(!(plain.header->required_modules & P2E_MODULE_PARTICLES));
    CHECK(sceneOf(plain, without.scenes[0].entry)->section[P2E_SEC_EMITTER].count == 0);
}

// An emitter in a sector keeps its texture with the scene, though a mesh of the
// sector shows the same one.
static void sectored(const fs::path& dir)
{
    Level l = level(dir, still(4));
    std::string tga(18, '\0');
    tga[2] = 2;
    tga[12] = tga[14] = 32;
    tga[16] = 24;
    tga.append(32 * 32 * 3, '\x55');
    p2e::writeFileAtomic(dir / "own.tga", tga);
    const p2e::Id texture = l.project.importAsset(dir / "own.tga");
    p2e::Entity sector = entity("Sector", 0, 0, -3); // the camera is inside its box
    sector.sector = p2e::Sector{{4, 4, 4}, 2};
    l.scene.entities.push_back(sector);
    p2e::Entity wall = entity("Wall", 0, 0, 0);
    wall.parent = sector.id;
    wall.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, texture, {255, 255, 255, 255}};
    l.scene.entities.push_back(wall);
    l.at(l.emitter).parent = sector.id;
    l.at(l.emitter).transform3d->position = {0, 0, -2};
    l.particles().texture = texture;
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    CHECK(cooked.blockers.empty());
    Run run(cooked);
    if (!run.pak.header) return;
    const std::uint32_t entry = entryOf(run.pak, texture);
    std::uint8_t used[P2E_MAX_ASSETS];
    p2e_pak_scene_textures(&run.pak, run.scene, used);
    CHECK(used[entry]);

    // Unloaded, the emitter has no particles; loaded again, it starts over.
    run.step(2);
    CHECK(run.count(l.emitter) == 4);
    const std::uint32_t camera = run.index(l.camera);
    run.w.entities[camera].position[0] = 100;
    run.step(3);
    CHECK(p2e_sector_state(&run.w, run.index(sector.id)) == P2E_SECTOR_UNLOADED);
    CHECK(run.count(l.emitter) == 0 && seen(run.w).clouds.empty());
    CHECK(p2e_emit(&run.w, run.index(l.emitter), 1) == 0);
    run.w.entities[camera].position[0] = 0;
    run.step(3);
    CHECK(run.count(l.emitter) == 4);
}

// --- What the cooker refuses -------------------------------------------------

static void rules(const fs::path& dir)
{
    const Level base = level(dir, p2e::ParticleEmitter{});
    const auto refused = [&](const std::function<void(Level&)>& change, const char* because) {
        Level l = base;
        change(l);
        std::string why;
        try {
            p2e::cook(l.project, l.scene);
        } catch (const std::exception& e) {
            why = e.what();
        }
        if (why.find(because) == std::string::npos) std::printf("expected \"%s\", got \"%s\"\n", because, why.c_str());
        return why.find(because) != std::string::npos;
    };
    CHECK(refused([](Level& l) { l.project.features &= ~p2e::kFeatureParticles; }, "Particles feature"));
    CHECK(refused([](Level& l) { l.project.features &= ~p2e::kFeature3D; }, "3D feature"));
    CHECK(refused(
        [](Level& l) {
            p2e::Entity e = flat("Flat", 0, 0);
            e.particles = p2e::canvasEmitter();
            l.scene.entities.push_back(e);
            l.project.features &= ~p2e::kFeature2D;
        },
        "2D feature"));
    CHECK(refused([](Level& l) { l.particles().maximum = 0; }, "1 to 256"));
    CHECK(refused([](Level& l) { l.particles().maximum = 257; }, "1 to 256"));
    CHECK(refused([](Level& l) { l.particles().burst = -1; }, "burst"));
    CHECK(refused([](Level& l) { l.particles().burst = l.particles().maximum + 1; }, "burst"));
    CHECK(refused([](Level& l) { l.particles().rate = -1; }, "rate"));
    CHECK(refused([](Level& l) { l.particles().rate = 12001; }, "rate"));
    CHECK(refused([](Level& l) { l.particles().lifetime = 0; }, "lifetime"));
    CHECK(refused([](Level& l) { l.particles().lifetime = 601; }, "lifetime"));
    CHECK(refused([](Level& l) { l.particles().lifetimeVariation = 1.5f; }, "lifetime variation"));
    CHECK(refused([](Level& l) { l.particles().lifetime = 400, l.particles().lifetimeVariation = 300; }, "with its variation"));
    CHECK(refused([](Level& l) { l.particles().speed = -1; }, "speed"));
    CHECK(refused([](Level& l) { l.particles().speedVariation = std::numeric_limits<float>::infinity(); }, "speed variation"));
    CHECK(refused([](Level& l) { l.particles().spread = 181; }, "spread"));
    CHECK(refused([](Level& l) { l.particles().gravity = std::numeric_limits<float>::quiet_NaN(); }, "gravity"));
    CHECK(refused([](Level& l) { l.particles().startSize = -1; }, "start size"));
    CHECK(refused([](Level& l) { l.particles().endSize = -1; }, "end size"));
    CHECK(refused([](Level& l) { l.particles().texture = 0x1234; }, "missing texture"));
    CHECK(refused(
        [](Level& l) {
            for (int i = 0; i < 16; i++) {
                p2e::Entity e = entity("More", 0, 0, -5);
                e.particles = p2e::ParticleEmitter{};
                e.particles->maximum = 1;
                l.scene.entities.push_back(e);
            }
        },
        "at most 16 particle emitters"));
    CHECK(refused(
        [](Level& l) {
            l.particles().maximum = 256;
            for (const int more : {256, 1}) {
                p2e::Entity e = entity("More", 0, 0, -5);
                e.particles = p2e::ParticleEmitter{};
                e.particles->maximum = more;
                l.scene.entities.push_back(e);
            }
        },
        "more than 512 particles"));
}

// --- The loader --------------------------------------------------------------

// Every count, offset and index of the emitters is checked before it is used.
static void loader(const fs::path& dir)
{
    const Level l = mixed(dir);
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    const auto original = aligned(cooked.pak);
    P2ePak good{};
    CHECK(p2e_pak_open(&good, original.data(), cooked.pak.size()) == P2E_OK);
    if (!good.header) return;
    const std::uint32_t scene = cooked.scenes[0].entry;
    const auto offsetOf = [&](const void* p) {
        return static_cast<std::size_t>(static_cast<const std::uint8_t*>(p) - reinterpret_cast<const std::uint8_t*>(original.data()));
    };
    const std::size_t header = offsetOf(sceneOf(good, scene)), records = offsetOf(recordsOf(good, scene));
    const auto opens = [&](const std::function<void(std::uint8_t*)>& change) {
        auto copy = original;
        change(reinterpret_cast<std::uint8_t*>(copy.data()));
        P2ePak pak{};
        return p2e_pak_open(&pak, copy.data(), cooked.pak.size());
    };
    const auto set = [&](std::size_t at, auto value) {
        return opens([=](std::uint8_t* d) { std::memcpy(d + at, &value, sizeof value); });
    };
    const auto field = [&](int k, std::size_t member) { return records + k * sizeof(P2eEmitter) + member; };
    const std::size_t section = header + offsetof(P2eSceneHeader, section) + P2E_SEC_EMITTER * sizeof(P2eSection);
    const std::size_t count = section + offsetof(P2eSection, count), offset = section + offsetof(P2eSection, offset);
    CHECK(opens([](std::uint8_t*) {}) == P2E_OK);
    CHECK(set(offsetof(P2ePakHeader, required_modules), good.header->required_modules & ~P2E_MODULE_PARTICLES) != P2E_OK);
    CHECK(set(offsetof(P2ePakHeader, required_modules), good.header->required_modules & ~P2E_MODULE_2D) != P2E_OK);
    CHECK(set(count, std::uint32_t{17}) != P2E_OK);
    CHECK(set(count, std::uint32_t{0x10000000}) != P2E_OK);
    CHECK(set(offset, std::uint32_t{0xFFFFFFF0}) != P2E_OK);
    CHECK(set(offset, static_cast<std::uint32_t>(sceneOf(good, scene)->section[P2E_SEC_EMITTER].offset + 2)) != P2E_OK);
    const std::uint32_t entities = sceneOf(good, scene)->section[P2E_SEC_ENTITY].count;
    CHECK(set(field(0, offsetof(P2eEmitter, entity)), entities) != P2E_OK);
    CHECK(set(field(1, offsetof(P2eEmitter, entity)), std::uint32_t{1}) != P2E_OK); // the first one's
    CHECK(set(field(0, offsetof(P2eEmitter, entity)), std::uint32_t{2}) != P2E_OK); // not ascending
    CHECK(set(field(0, offsetof(P2eEmitter, texture)), good.header->asset_count) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, texture)), scene) != P2E_OK); // not a texture
    CHECK(set(field(0, offsetof(P2eEmitter, flags)), std::uint32_t{8}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, seed)), std::uint32_t{0}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, max)), std::uint16_t{0}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, max)), std::uint16_t{257}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, burst)), std::uint16_t{201}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, rate)), P2E_MAX_PARTICLE_RATE + 1u) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, life)), std::uint16_t{0}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, life_vary)), std::uint16_t{120}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eEmitter, life)), std::uint16_t{35990}) != P2E_OK);
    const float nan = std::numeric_limits<float>::quiet_NaN(), infinity = std::numeric_limits<float>::infinity();
    for (const std::size_t member : {offsetof(P2eEmitter, speed), offsetof(P2eEmitter, speed_vary), offsetof(P2eEmitter, spread),
                                     offsetof(P2eEmitter, size), offsetof(P2eEmitter, size) + sizeof(float)})
        for (const float bad : {-1.0f, nan, infinity, 1e9f}) CHECK(set(field(0, member), bad) != P2E_OK);
    for (const float bad : {nan, infinity, -infinity, 1e9f}) CHECK(set(field(0, offsetof(P2eEmitter, gravity)), bad) != P2E_OK);
    // Maxima that together pass the limit.
    CHECK(opens([&](std::uint8_t* d) {
        const std::uint16_t most = 256;
        std::memcpy(d + field(0, offsetof(P2eEmitter, max)), &most, 2);
        std::memcpy(d + field(1, offsetof(P2eEmitter, max)), &most, 2);
    }) == P2E_OK);
    // Seventeen records that do fit in the scene are still too many.
    Level crowded = level(dir, still(1));
    for (int i = 0; i < 40; i++) crowded.scene.entities.push_back(entity("Filler", 0, 0, 0));
    const p2e::CookResult large = p2e::cook(crowded.project, crowded.scene);
    auto padded = aligned(large.pak);
    P2ePak big{};
    CHECK(p2e_pak_open(&big, padded.data(), large.pak.size()) == P2E_OK);
    auto* raw = reinterpret_cast<std::uint8_t*>(const_cast<P2eSceneHeader*>(sceneOf(big, large.scenes[0].entry)));
    const P2eSection seventeen{17, 0};
    std::memcpy(raw + offsetof(P2eSceneHeader, section) + P2E_SEC_EMITTER * sizeof seventeen, &seventeen, sizeof seventeen);
    P2ePak crowd{};
    CHECK(p2e_pak_open(&crowd, padded.data(), large.pak.size()) == P2E_ERR_LIMIT);

    Level three = level(dir, still(200));
    for (int i = 0; i < 2; i++) {
        p2e::Entity e = entity("More", 0, 0, -5);
        e.particles = still(100);
        three.scene.entities.push_back(e);
    }
    const p2e::CookResult many = p2e::cook(three.project, three.scene);
    auto copy = aligned(many.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, copy.data(), many.pak.size()) == P2E_OK);
    auto* bytes = reinterpret_cast<std::uint8_t*>(copy.data());
    const std::size_t first = reinterpret_cast<const std::uint8_t*>(recordsOf(pak, many.scenes[0].entry)) - bytes;
    const std::uint16_t most = 256;
    for (int i = 0; i < 3; i++) std::memcpy(bytes + first + i * sizeof(P2eEmitter) + offsetof(P2eEmitter, max), &most, 2);
    P2ePak over{};
    CHECK(p2e_pak_open(&over, copy.data(), many.pak.size()) == P2E_ERR_LIMIT);
}

// --- The simulation ----------------------------------------------------------

static void lives(const fs::path& dir)
{
    p2e::ParticleEmitter p = still(10);
    p.lifetime = 1; // 60 steps
    const Level burst = level(dir, p);
    const p2e::CookResult cooked = p2e::cook(burst.project, burst.scene);
    Run run(cooked);
    CHECK(run.count(burst.emitter) == 10); // what its first step will bring
    CHECK(seen(run.w).clouds.empty());
    run.step();
    CHECK(run.count(burst.emitter) == 10 && run.cloud().count == 10);
    run.step(59);
    CHECK(run.count(burst.emitter) == 10);
    run.step();
    CHECK(run.count(burst.emitter) == 0 && seen(run.w).clouds.empty());
    run.step(100);
    CHECK(run.count(burst.emitter) == 0);

    // A rate is counted exactly, whatever the fraction of a step.
    p = still(256);
    p.burst = 0;
    p.rate = 30;
    const Level steady = level(dir, p);
    const p2e::CookResult second = p2e::cook(steady.project, steady.scene);
    Run rate(second);
    rate.step(60);
    CHECK(rate.count(steady.emitter) == 30);
    rate.step(60);
    CHECK(rate.count(steady.emitter) == 60);
    // Off keeps the living; on again goes on.
    const std::uint32_t at = rate.index(steady.emitter);
    p2e_emission(&rate.w, at, 0);
    rate.step(60);
    CHECK(rate.count(steady.emitter) == 60);
    p2e_emission(&rate.w, at, 1);
    rate.step(60);
    CHECK(rate.count(steady.emitter) == 90);
    // Asked for by a script: born at the end of the step, and counted at once.
    CHECK(p2e_emit(&rate.w, at, 5) == 5 && rate.count(steady.emitter) == 95);
    CHECK(rate.cloud().count == 90);
    p2e_emission(&rate.w, at, 0);
    rate.step();
    CHECK(rate.cloud().count == 95);
    CHECK(p2e_emit(&rate.w, at, 1000) == 161 && p2e_emit(&rate.w, at, 1) == 0 && rate.count(steady.emitter) == 256);
    rate.step();
    CHECK(rate.cloud().count == 256);
    CHECK(p2e_emit(&rate.w, 9999, 1) == 0 && p2e_emit(&rate.w, rate.index(steady.camera), 1) == 0);
    CHECK(p2e_particle_count(&rate.w, 9999) == 0);

    // A full emitter gives no birth.
    p = still(5);
    p.burst = 3;
    p.rate = 600;
    const Level small = level(dir, p);
    const p2e::CookResult third = p2e::cook(small.project, small.scene);
    Run full(third);
    for (int i = 0; i < 20; i++) {
        full.step();
        CHECK(full.count(small.emitter) == 5);
    }

    // Lifetimes spread over the variation and no further.
    p = still(200);
    p.lifetime = 1;
    p.lifetimeVariation = 0.5f;
    const Level spread = level(dir, p);
    const p2e::CookResult fourth = p2e::cook(spread.project, spread.scene);
    Run dying(fourth);
    dying.step(30);
    CHECK(dying.count(spread.emitter) == 200);
    dying.step(30);
    CHECK(dying.count(spread.emitter) > 50 && dying.count(spread.emitter) < 150);
    dying.step(31);
    CHECK(dying.count(spread.emitter) == 0);
}

static void looks(const fs::path& dir)
{
    p2e::ParticleEmitter p = still(1);
    p.lifetime = 1;
    p.startColor = {200, 100, 0, 255};
    p.endColor = {0, 100, 200, 0};
    p.startSize = 1;
    p.endSize = 0.5f;
    const Level l = level(dir, p);
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    Run run(cooked);
    run.step();
    Cloud c = run.cloud();
    CHECK(c.count == 1 && c.texture == P2E_NONE && (c.flags & P2E_MAT_BLEND) && !(c.flags & P2E_MAT_ADDITIVE));
    for (int v = 0; v < 6; v++)
        CHECK(c.colors[4 * v] == 200 && c.colors[4 * v + 1] == 100 && c.colors[4 * v + 2] == 0 && c.colors[4 * v + 3] == 255);
    CHECK(std::fabs(c.side(0) - 1.0f) < 1e-4f);
    run.step(30);
    c = run.cloud();
    CHECK(c.colors[0] == 100 && c.colors[1] == 100 && c.colors[2] == 100 && c.colors[3] == 128);
    CHECK(std::fabs(c.side(0) - 0.75f) < 1e-4f);
}

static std::vector<std::array<float, 3>> centres(const Cloud& c)
{
    std::vector<std::array<float, 3>> out;
    for (std::uint32_t i = 0; i < c.count; i++) out.push_back(c.centre(i));
    return out;
}

static void motion(const fs::path& dir)
{
    // Within the spread of the entity's up, at about the speed asked for.
    p2e::ParticleEmitter p = still(200);
    p.speed = 2;
    p.speedVariation = 0.5f;
    p.spread = 30;
    Level l = level(dir, p);
    l.at(l.emitter).transform3d->rotation = {0, 0, 90}; // up is -x
    p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    Run run(cooked);
    run.step(61); // born, then a second of flight
    float lowest = 1, slowest = 1e9f, fastest = 0;
    for (const auto& c : centres(run.cloud())) {
        const float d[3] = {c[0], c[1], c[2] + 5};
        const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        lowest = std::min(lowest, -d[0] / length);
        slowest = std::min(slowest, length), fastest = std::max(fastest, length);
    }
    CHECK(lowest > std::cos(0.5236f) - 1e-3f && lowest < 0.93f); // and spread over the cone
    CHECK(slowest > 1.499f && slowest < 1.7f && fastest > 2.3f && fastest < 2.501f);

    // Gravity pulls towards -y; particles keep their places when the emitter moves.
    p = still(1);
    p.gravity = 6;
    l = level(dir, p);
    cooked = p2e::cook(l.project, l.scene);
    Run falling(cooked);
    falling.step();
    CHECK(std::fabs(falling.cloud().centre(0)[1]) < 1e-5f);
    falling.step(60);
    const float fallen = falling.cloud().centre(0)[1];
    CHECK(fallen < -2.9f && fallen > -3.2f);
    falling.w.entities[falling.index(l.emitter)].position[0] = 3;
    falling.step();
    CHECK(std::fabs(falling.cloud().centre(0)[0]) < 1e-5f && std::fabs(falling.cloud().centre(0)[2] + 5) < 1e-5f);

    // The same inputs give the same particles, and a restart the same again.
    p = still(64);
    p.rate = 40;
    p.burst = 8;
    p.lifetime = 0.8f;
    p.lifetimeVariation = 0.3f;
    p.speed = 1.5f;
    p.speedVariation = 1;
    p.spread = 120;
    p.gravity = 3;
    l = level(dir, p);
    cooked = p2e::cook(l.project, l.scene);
    Run a(cooked), b(cooked);
    a.step(90), b.step(90);
    const Cloud first = a.cloud();
    CHECK(first.count > 8 && first.positions == b.cloud().positions && first.colors == b.cloud().colors);
    const std::uint32_t at = a.index(l.emitter);
    p2e_despawn(&a.w, at);
    CHECK(a.count(l.emitter) == 0 && seen(a.w).clouds.empty());
    CHECK(p2e_emit(&a.w, at, 3) == 0);
    a.step(5);
    CHECK(a.count(l.emitter) == 0);
    p2e_activate(&a.w, at);
    a.step(90);
    CHECK(a.cloud().positions == first.positions);
    // Despawned and activated within one step: it still starts over.
    p2e_despawn(&a.w, at);
    p2e_activate(&a.w, at);
    CHECK(a.count(l.emitter) == 8);
    a.step(90);
    CHECK(a.cloud().positions == first.positions);

    // A client that only moves its view runs them too.
    Run client(cooked);
    for (int i = 0; i < 90; i++) p2e_view_update(&client.w, kStep);
    CHECK(client.cloud().positions == first.positions);
}

// --- Drawing -----------------------------------------------------------------

static void facing(const fs::path& dir)
{
    p2e::ParticleEmitter p = still(1);
    p.additive = true;
    Level l = level(dir, p);
    l.at(l.camera).transform3d->position = {5, 0, -5}; // looking along -x at the emitter
    l.at(l.camera).transform3d->rotation = {0, 90, 0};
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    Run run(cooked);
    run.step();
    const Cloud c = run.cloud();
    CHECK((c.flags & P2E_MAT_ADDITIVE) && !(c.flags & P2E_MAT_BLEND) && !(c.flags & P2E_MAT_LIT));
    // Two triangles of a square at the particle, counter-clockwise from the camera.
    for (int t = 0; t < 2; t++) {
        const float* a = &c.positions[12 * t];
        const float u[3] = {a[4] - a[0], a[5] - a[1], a[6] - a[2]}, v[3] = {a[8] - a[0], a[9] - a[1], a[10] - a[2]};
        CHECK(u[1] * v[2] - u[2] * v[1] > 0.9f); // the normal points back along +x
    }
    for (int v = 0; v < 6; v++) CHECK(std::fabs(c.positions[4 * v]) < 1e-5f && c.positions[4 * v + 3] == 1.0f);
    CHECK(std::fabs(c.bounds[2] + 5) < 1e-5f && c.bounds[3] > 0.7f && c.bounds[3] < 0.72f);

    // Behind the camera it is not drawn.
    run.w.entities[run.index(l.camera)].position[0] = -5;
    run.step();
    CHECK(seen(run.w).clouds.empty());
    // A renderer without the call draws the rest.
    P2eRenderer r{};
    r.set_view = [](void*, const P2eView*) {};
    r.draw_mesh = [](void*, const P2eMeshDraw*) {};
    r.draw_quads = [](void*, std::uint32_t, const P2eQuad*, std::uint32_t, const std::uint8_t*) {};
    r.draw_sprite = [](void*, const P2eSpriteDraw*) {};
    p2e_world_draw(&run.w, &r);
}

// An emitter takes its place among the blended meshes by depth.
static void ordering(const fs::path& dir)
{
    Level l = level(dir, still(3));
    const auto pane = [&](float z) {
        p2e::Entity e = entity("Pane", 0, 0, z);
        e.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, p2e::kBuiltinChecker, {255, 255, 255, 128}};
        e.mesh->blend = p2e::Blend::Alpha;
        l.scene.entities.push_back(e);
    };
    pane(-3);
    p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    Run nearer(cooked);
    nearer.step();
    CHECK(seen(nearer.w).order == "pm");
    pane(-9);
    cooked = p2e::cook(l.project, l.scene);
    Run between(cooked);
    between.step();
    CHECK(seen(between.w).order == "mpm");
}

// Canvas particles lie over the world's items and under the HUD, clipped to the
// view and following the camera.
static void canvas(const fs::path& dir)
{
    Level l = level(dir, still(1));
    l.scene.entities.clear();
    p2e::Entity ground = flat("Ground", 100, 100);
    ground.sprite = p2e::SpriteRenderer{};
    l.scene.entities.push_back(ground);
    p2e::Entity sparks = flat("Sparks", 2, 40);
    p2e::ParticleEmitter p = still(1);
    p.startSize = p.endSize = 8;
    sparks.particles = p;
    l.emitter = sparks.id;
    l.scene.entities.push_back(sparks);
    p2e::Entity label = flat("Score", 10, 10);
    label.text = p2e::Text{};
    l.scene.entities.push_back(label);
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    Run run(cooked);
    run.step();
    const Seen s = seen(run.w);
    CHECK(s.order == "qpq" && s.clouds.size() == 1);
    if (s.clouds.size() != 1) return;
    const Cloud& c = s.clouds[0];
    CHECK(c.canvas && c.count == 1);
    const float expected[8] = {0, 36, 0.25f, 0, 6, 44, 1, 1}; // two pixels left of the canvas
    for (int i = 0; i < 8; i++) CHECK(std::fabs(c.positions[i] - expected[i]) < 1e-5f);

    run.w.camera[0] = -10;
    run.w.camera[1] = 30;
    const Seen moved = seen(run.w);
    CHECK(moved.clouds.size() == 1 && std::fabs(moved.clouds[0].positions[0] - 8) < 1e-5f &&
          std::fabs(moved.clouds[0].positions[1] - 6) < 1e-5f);
    run.w.camera[0] = 100;
    CHECK(seen(run.w).clouds.empty());

    // On the canvas up is -y and gravity pulls towards +y.
    l.at(l.emitter).particles->speed = 60;
    l.at(l.emitter).transform2d->position = {300, 200};
    p2e::CookResult moving = p2e::cook(l.project, l.scene);
    Run up(moving);
    up.step(61);
    const Cloud rising = up.cloud();
    CHECK(std::fabs(rising.positions[0] - 296) < 1e-3f && std::fabs(rising.positions[1] - 136) < 1e-2f);
    l.at(l.emitter).particles->speed = 0;
    l.at(l.emitter).particles->gravity = 60;
    moving = p2e::cook(l.project, l.scene);
    Run down(moving);
    down.step(61);
    CHECK(down.cloud().positions[1] > 196 + 29 && down.cloud().positions[1] < 196 + 32);
}

// Memory is set aside at load, for the emitters of the scene alone.
static void memory(const fs::path& dir)
{
    Level l = level(dir, still(100));
    const p2e::CookResult with = p2e::cook(l.project, l.scene);
    l.at(l.emitter).particles.reset();
    const p2e::CookResult without = p2e::cook(l.project, l.scene);
    Run a(with), b(without);
    CHECK(a.w.particles != nullptr && b.w.particles == nullptr);
    const std::size_t extra = p2e_world_memory(&a.pak, a.scene) - p2e_world_memory(&b.pak, b.scene);
    CHECK(extra > 100 * (6 * 20 + 28) && extra < 100 * (6 * 20 + 28) + 1024);
    b.step(2);
    CHECK(p2e_emit(&b.w, 1, 1) == 0 && p2e_particle_count(&b.w, 1) == 0);
    p2e_emission(&b.w, 1, 1);
}

} // namespace particles

void particleTests(const fs::path& dir)
{
    using namespace particles;
    cooking(dir);
    sectored(dir);
    rules(dir);
    loader(dir);
    lives(dir);
    looks(dir);
    motion(dir);
    facing(dir);
    ordering(dir);
    canvas(dir);
    memory(dir);
}
