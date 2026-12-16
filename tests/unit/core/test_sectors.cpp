// World sectors (contract C20): what the cooker groups, what the loader refuses,
// which sectors the runtime wants, and what their being unloaded does.
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "areas.hpp"
#include "harness.hpp"
#include "store.hpp"

namespace sectors {

// --- The level ---------------------------------------------------------------

// A floor, then three sectors 20 m apart along X, each with a mesh and a texture
// of its own. A and B also share a texture, which therefore stays with the scene.
struct Level {
    p2e::Project project;
    p2e::Scene scene;
    p2e::Id camera = 0, sector[3] = {}, own[3] = {}, mesh[3] = {}, texture[3] = {}, shared = 0;
    p2e::Id inside = 0, outside = 0; // overlapping triggers: one in B, one of the scene
};

static std::string noise(int side, int seed)
{
    std::mt19937 rng(seed);
    std::string out(18, '\0');
    out[2] = 2; // true colour
    out[12] = static_cast<char>(side & 255), out[13] = static_cast<char>(side >> 8);
    out[14] = static_cast<char>(side & 255), out[15] = static_cast<char>(side >> 8);
    out[16] = 24;
    for (int i = 0; i < side * side * 3; i++) out += static_cast<char>(rng());
    return out;
}

static p2e::Entity entity(const std::string& name, float x, float y, float z, p2e::Id parent = 0)
{
    p2e::Entity e;
    e.id = p2e::newId();
    e.parent = parent;
    e.name = name;
    p2e::Transform3D t;
    t.position = {x, y, z};
    e.transform3d = t;
    return e;
}

static p2e::Id importText(p2e::Project& project, const fs::path& dir, const std::string& name, const std::string& bytes)
{
    p2e::writeFileAtomic(dir / name, bytes);
    return project.importAsset(dir / name);
}

static Level level(const fs::path& dir)
{
    Level l;
    l.project = p2e::createProject(dir, "Sectors");
    l.scene = p2e::loadScene(l.project);
    l.scene.entities.clear();
    for (int i = 0; i < 3; i++) {
        const std::string n = std::to_string(i);
        // A mesh of 3 + i triangles, so no two are alike.
        std::string obj = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\n";
        for (int k = 0; k <= 2 + i; k++) obj += k % 2 ? "f 1 2 4\n" : "f 1 2 3\n";
        l.mesh[i] = importText(l.project, dir, "own" + n + ".obj", obj);
        l.texture[i] = importText(l.project, dir, "own" + n + ".tga", noise(i == 2 ? 64 : 32, 100 + i));
    }
    l.shared = importText(l.project, dir, "shared.tga", noise(32, 7));

    p2e::Entity camera = entity("Camera", 0, 0, 0);
    camera.camera = p2e::Camera{60, 0.1f, 200};
    l.camera = camera.id;
    l.scene.entities.push_back(camera);
    p2e::Entity floor = entity("Floor", 0, -2, -5);
    floor.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, p2e::kBuiltinChecker, {255, 255, 255, 255}};
    l.scene.entities.push_back(floor);
    for (int i = 0; i < 3; i++) {
        p2e::Entity s = entity(std::string("Sector ") + char('A' + i), 20.0f * i, 0, 0);
        s.sector = p2e::Sector{{5, 5, 5}, 3};
        s.script = p2e::Script{"sector_watch"};
        l.sector[i] = s.id;
        l.scene.entities.push_back(s);
        p2e::Entity own = entity(std::string("Own ") + char('A' + i), 0, 0, -3, s.id);
        own.mesh = p2e::MeshRenderer{l.mesh[i], l.texture[i], {255, 255, 255, 255}};
        own.script = p2e::Script{"sector_content"};
        l.own[i] = own.id;
        l.scene.entities.push_back(own);
        if (i < 2) {
            p2e::Entity both = entity(std::string("Shared ") + char('A' + i), 1, 0, -3, s.id);
            both.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, l.shared, {255, 255, 255, 255}};
            l.scene.entities.push_back(both);
        }
    }
    p2e::Entity inside = entity("Zone inside", 0, 0, 0, l.sector[1]);
    inside.trigger = p2e::Trigger{p2e::TriggerKind::Script, {1, 1}};
    l.inside = inside.id;
    l.scene.entities.push_back(inside);
    p2e::Entity outside = entity("Zone outside", 20, 0, 0);
    outside.trigger = p2e::Trigger{p2e::TriggerKind::Script, {2, 2}};
    l.outside = outside.id;
    l.scene.entities.push_back(outside);
    return l;
}

// --- Scripts -----------------------------------------------------------------

struct Log {
    std::vector<std::pair<std::uint32_t, std::int32_t>> events; // name, sector
    std::map<std::uint32_t, int> starts, updates, ticks;        // by entity
};
static Log gLog;

static const P2eBehaviour kBehaviours[] = {
    {"sector_watch", [](P2eWorld*, P2eScript* s) { gLog.starts[s->entity]++; },
     [](P2eWorld*, P2eScript* s, float) { gLog.updates[s->entity]++; }, nullptr,
     [](P2eWorld*, P2eScript* s, const P2eEvent* e) {
         if (e->target == s->entity) gLog.events.emplace_back(e->name, e->value);
     },
     nullptr},
    {"sector_content",
     [](P2eWorld* w, P2eScript* s) {
         gLog.starts[s->entity]++;
         p2e_timer(w, s->entity, p2e_hash("tick"), 0.05f, 1);
     },
     [](P2eWorld*, P2eScript* s, float) { gLog.updates[s->entity]++; }, nullptr,
     [](P2eWorld*, P2eScript* s, const P2eEvent* e) {
         if (e->name == p2e_hash("tick")) gLog.ticks[s->entity]++;
     },
     nullptr},
};

// --- A running copy ----------------------------------------------------------

struct Run {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    P2eGame game{};
    std::uint32_t scene = 0, camera = 0, sector[3] = {}, own[3] = {};

    Run(const Level& l, const p2e::CookResult& cooked) : data(aligned(cooked.pak))
    {
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        if (!pak.header) return;
        scene = cooked.scenes[0].entry;
        start(l);
    }
    // The console's way: the resident part, then the scene group; sectors come later.
    Run(const Level& l, const p2e::CookResult& cooked, std::uint32_t resident)
        : data(aligned({cooked.pak.begin(), cooked.pak.begin() + resident}))
    {
        CHECK(p2e_pak_open(&pak, data.data(), resident) == P2E_OK);
        if (!pak.header) return;
        scene = cooked.scenes[0].entry;
        std::uint32_t offset = 0, size = 0;
        p2e_pak_scene_group(&pak, scene, &offset, &size);
        group = aligned({cooked.pak.begin() + offset, cooked.pak.begin() + offset + size});
        CHECK(p2e_pak_load_group(&pak, scene, group.data()) == P2E_OK);
        start(l);
    }
    std::vector<Block> group;

    void start(const Level& l)
    {
        gLog = {};
        arena.assign(p2e_world_memory(&pak, scene) / 16 + 1, {});
        CHECK(p2e_world_init(&w, &pak, scene, arena.data(), arena.size() * 16) == P2E_OK);
        CHECK(p2e_world_bind(&w, kBehaviours, 2, &game) == 0);
        camera = index(l.camera);
        for (int i = 0; i < 3; i++) sector[i] = index(l.sector[i]), own[i] = index(l.own[i]);
    }
    std::uint32_t index(p2e::Id id) const { return p2e_pak_entity_index(&pak, scene, id); }
    void step(int n = 1)
    {
        const P2eInput input{};
        for (int i = 0; i < n; i++) p2e_world_update(&w, 1.0f / 60.0f, &input);
    }
    void look(float x) { w.entities[camera].position[0] = x; }
    void go(float x) { look(x), step(3); }
    P2eSectorState state(int i) const { return p2e_sector_state(&w, sector[i]); }
    bool states(P2eSectorState a, P2eSectorState b, P2eSectorState c) const
    {
        return state(0) == a && state(1) == b && state(2) == c;
    }
    int drawn() const
    {
        int meshes = 0;
        P2eRenderer r{};
        r.ctx = &meshes;
        r.set_view = [](void*, const P2eView*) {};
        r.draw_mesh = [](void* c, const P2eMeshDraw*) { ++*static_cast<int*>(c); };
        r.draw_quads = [](void*, std::uint32_t, const P2eQuad*, std::uint32_t, const std::uint8_t*) {};
        r.draw_sprite = [](void*, const P2eSpriteDraw*) {};
        P2eView view{};
        P2eMat4 eye;
        const float at[3] = {20, 0, 60}, straight[4] = {0, 0, 0, 1}, one[3] = {1, 1, 1};
        p2e_mat4_from_trs(&eye, at, straight, one);
        CHECK(p2e_mat4_inverse_affine(&view.view, &eye));
        view.fov_y = 1.2f;
        view.near_z = 0.1f;
        view.far_z = 200;
        view.environment = p2e_scene_environment(w.scene);
        P2eWorld copy = w;
        copy.view_override = &view;
        p2e_world_draw(&copy, &r);
        return meshes;
    }
};

constexpr auto U = P2E_SECTOR_UNLOADED, G = P2E_SECTOR_LOADING, L = P2E_SECTOR_LOADED, F = P2E_SECTOR_FAILED;

// --- Cooking -----------------------------------------------------------------

static std::uint32_t entryOf(const P2ePak& pak, p2e::Id id)
{
    for (std::uint32_t i = 0; i < pak.header->asset_count; i++)
        if (pak.entries[i].asset_id == id) return i;
    return P2E_NONE;
}

static const P2eSceneHeader* sceneOf(const P2ePak& pak, std::uint32_t entry)
{
    return static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, entry));
}

static const P2eSector* recordsOf(const P2ePak& pak, std::uint32_t entry)
{
    const P2eSceneHeader* s = sceneOf(pak, entry);
    return reinterpret_cast<const P2eSector*>(reinterpret_cast<const std::uint8_t*>(s) + s->section[P2E_SEC_SECTOR].offset);
}

static void cooking(const Level& l, const p2e::CookResult& cooked)
{
    CHECK(cooked.blockers.empty() && cooked.warnings.empty() && cooked.scenes.size() == 1);
    CHECK(p2e::cook(l.project, l.scene).pak == cooked.pak);
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.header) return;
    CHECK(pak.header->version == 12 && (pak.header->required_modules & P2E_MODULE_SECTORS));
    CHECK(p2e_pak_supported(&pak, P2E_MODULE_MASK));
    CHECK(!p2e_pak_supported(&pak, P2E_MODULE_MASK & ~P2E_MODULE_SECTORS));

    const std::uint32_t scene = cooked.scenes[0].entry;
    const P2eSceneHeader* h = sceneOf(pak, scene);
    CHECK(h->section[P2E_SEC_SECTOR].count == 3 && h->sector_slots == 2);
    const P2eSector* r = recordsOf(pak, scene);
    const auto holds = [&](std::uint32_t offset, std::uint32_t size, p2e::Id asset) {
        const std::uint32_t e = entryOf(pak, asset);
        return e != P2E_NONE && pak.entries[e].offset >= offset && pak.entries[e].offset - offset < size;
    };
    std::uint32_t end = h->group_offset + h->group_size;
    for (int i = 0; i < 3; i++) {
        CHECK(r[i].group_size > 0 && r[i].group_offset % P2E_STREAM_ALIGN == 0 && r[i].group_offset >= end);
        end = r[i].group_offset + r[i].group_size;
        CHECK(holds(r[i].group_offset, r[i].group_size, l.mesh[i]));
        CHECK(holds(r[i].group_offset, r[i].group_size, l.texture[i]));
        CHECK(!holds(r[i].group_offset, r[i].group_size, l.shared));
        CHECK(!holds(r[i].group_offset, r[i].group_size, p2e::kBuiltinCube));
        const auto* t = static_cast<const P2eTextureHeader*>(p2e_pak_blob(&pak, entryOf(pak, l.texture[i])));
        CHECK(r[i].texture_pages == P2E_TEXTURE_PAGES(t->psm, t->width, t->height) && r[i].clut_blocks == P2E_CLUT_BLOCKS(t->psm));
        // What the budget window shows.
        const p2e::CookedSector& s = cooked.scenes[0].sectors[i];
        CHECK(s.entity == l.sector[i] && s.bytes == r[i].group_size);
        CHECK(s.textureBytes == r[i].texture_pages * P2E_PAGE_BYTES + P2E_CLUT_BYTES(r[i].clut_blocks));
    }
    CHECK(end <= pak.header->total_size);
    CHECK(holds(h->group_offset, h->group_size, l.shared) || pak.entries[entryOf(pak, l.shared)].offset < pak.header->resident_size);
    const p2e::CookedScene& used = cooked.scenes[0];
    CHECK(used.sectors.size() == 3 && used.sectorSlots == 2 && used.groupBytes == h->group_size);
    CHECK(used.slotBytes() == std::max({r[0].group_size, r[1].group_size, r[2].group_size}));
    CHECK(used.slotTextureBytes() == used.sectors[2].textureBytes);
    CHECK(cooked.textureBytes == used.textureBytes + 2 * used.slotTextureBytes());
    CHECK(cooked.largestGroupBytes == used.groupBytes + 2 * used.slotBytes());
    CHECK(p2e_pak_world_memory(&pak) > 0);

    // The scene's own upload list leaves out what arrives with a sector.
    std::uint8_t mine[P2E_MAX_ASSETS];
    p2e_pak_scene_textures(&pak, scene, mine);
    CHECK(mine[entryOf(pak, l.shared)] && !mine[entryOf(pak, l.texture[0])] && !mine[entryOf(pak, l.texture[2])]);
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

static void rules(const Level& l)
{
    const auto refused = [&](const std::function<void(p2e::Project&, p2e::Scene&)>& change, const char* because) {
        p2e::Project project = l.project;
        p2e::Scene scene = l.scene;
        change(project, scene);
        const std::string why = refusal(project, scene);
        if (why.find(because) == std::string::npos) std::printf("expected \"%s\", got \"%s\"\n", because, why.c_str());
        return why.find(because) != std::string::npos;
    };
    const auto at = [](p2e::Scene& s, p2e::Id id) -> p2e::Entity& {
        for (auto& e : s.entities)
            if (e.id == id) return e;
        throw std::runtime_error("no such entity");
    };
    CHECK(refused([](p2e::Project& p, p2e::Scene&) { p.features &= ~p2e::kFeatureSectors; }, "World sectors"));
    CHECK(refused([&](p2e::Project&, p2e::Scene& s) { at(s, l.own[0]).sector = p2e::Sector{}; }, "cannot nest"));
    CHECK(refused([](p2e::Project&, p2e::Scene& s) {
        for (int i = 0; i < 14; i++) {
            p2e::Entity e = entity("More", 100.0f + 20 * i, 0, 0);
            e.sector = p2e::Sector{};
            s.entities.push_back(e);
        }
    }, "at most 16 sectors"));
    CHECK(refused([&](p2e::Project&, p2e::Scene& s) { at(s, l.camera).parent = l.sector[0]; }, "Camera"));
    CHECK(refused([&](p2e::Project&, p2e::Scene& s) { at(s, l.own[0]).fpsPlayer = p2e::FpsPlayer{}; }, "Own A"));
    CHECK(refused([&](p2e::Project&, p2e::Scene& s) { s.entities.erase(s.entities.begin()); }, "need a camera"));
    CHECK(refused([](p2e::Project&, p2e::Scene& s) { s.residentSectors = 0; }, "resident sectors"));
    CHECK(refused([](p2e::Project&, p2e::Scene& s) { s.residentSectors = 5; }, "resident sectors"));
    CHECK(refused([&](p2e::Project&, p2e::Scene& s) { at(s, l.sector[0]).sector->half[1] = 0; }, "half size"));
    CHECK(refused([&](p2e::Project&, p2e::Scene& s) { at(s, l.sector[0]).sector->margin = -1; }, "margin"));
    CHECK(refused([&](p2e::Project&, p2e::Scene& s) {
        at(s, l.sector[0]).transform3d.reset();
        at(s, l.sector[0]).transform2d = p2e::Transform2D{};
    }, "3D transform"));

    // Without a sector the setting is kept and ignored.
    p2e::Scene plain = l.scene;
    for (auto& e : plain.entities) e.sector.reset();
    plain.residentSectors = 4;
    const p2e::CookResult cooked = p2e::cook(l.project, plain);
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(cooked.blockers.empty() && p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    CHECK(!(pak.header->required_modules & P2E_MODULE_SECTORS));
    CHECK(sceneOf(pak, cooked.scenes[0].entry)->sector_slots == 0);
}

// Scenes too large for the slots are blocked, with each part named.
static void budgets(const Level& l, const fs::path& dir)
{
    const auto filled = [&](int textures, int side) {
        p2e::Project project = l.project;
        p2e::Scene scene = l.scene;
        for (int i = 0; i < textures; i++) {
            const p2e::Id t = importText(project, dir, "big" + std::to_string(i) + "-" + std::to_string(side) + ".tga",
                                         noise(side, 1000 + i));
            p2e::Entity e = entity("Big", 0, 0, -4, l.sector[0]);
            e.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, t, {255, 255, 255, 255}};
            scene.entities.push_back(e);
        }
        return p2e::cook(project, scene);
    };
    const auto says = [](const p2e::CookResult& r, const char* text) {
        for (const auto& b : r.blockers)
            if (b.find(text) != std::string::npos) return true;
        return false;
    };
    const p2e::CookResult gs = filled(6, 256);
    CHECK(says(gs, "2 sector slots of") && says(gs, "GS memory"));
    const p2e::CookResult ram = filled(20, 256);
    CHECK(says(ram, "sector slots of") && says(ram, "the PS2 runtime has for them"));
}

// --- The loader --------------------------------------------------------------

// Every count, offset and index PAK 12 adds is checked before it is used.
static void loader(const Level& l, const p2e::CookResult& cooked)
{
    const auto original = aligned(cooked.pak);
    P2ePak good{};
    CHECK(p2e_pak_open(&good, original.data(), cooked.pak.size()) == P2E_OK);
    if (!good.header) return;
    const std::uint32_t scene = cooked.scenes[0].entry;
    const auto offsetOf = [&](const void* p) {
        return static_cast<std::size_t>(static_cast<const std::uint8_t*>(p) - reinterpret_cast<const std::uint8_t*>(original.data()));
    };
    const std::size_t header = offsetOf(sceneOf(good, scene)), records = offsetOf(recordsOf(good, scene));
    const P2eSector r0 = recordsOf(good, scene)[0], r1 = recordsOf(good, scene)[1];
    const P2eSceneHeader* s = sceneOf(good, scene);
    const auto opens = [&](const std::function<void(std::uint8_t*)>& change) {
        auto copy = original;
        change(reinterpret_cast<std::uint8_t*>(copy.data()));
        P2ePak pak{};
        return p2e_pak_open(&pak, copy.data(), cooked.pak.size());
    };
    const auto set = [&](std::size_t at, auto value) {
        return opens([=](std::uint8_t* d) { std::memcpy(d + at, &value, sizeof value); });
    };
    const auto field = [&](int k, std::size_t member) { return records + k * sizeof(P2eSector) + member; };
    const std::size_t count = header + offsetof(P2eSceneHeader, section) + P2E_SEC_SECTOR * sizeof(P2eSection) +
                              offsetof(P2eSection, count);
    CHECK(opens([](std::uint8_t*) {}) == P2E_OK);
    CHECK(set(offsetof(P2ePakHeader, required_modules), good.header->required_modules & ~P2E_MODULE_SECTORS) != P2E_OK);
    CHECK(set(header + offsetof(P2eSceneHeader, sector_slots), std::uint32_t{0}) != P2E_OK);
    CHECK(set(header + offsetof(P2eSceneHeader, sector_slots), std::uint32_t{5}) != P2E_OK);
    CHECK(set(count, std::uint32_t{0}) != P2E_OK); // slots without sectors
    CHECK(set(count, std::uint32_t{17}) != P2E_OK);
    CHECK(set(count, std::uint32_t{0x10000000}) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eSector, entity)), s->section[P2E_SEC_ENTITY].count) != P2E_OK);
    CHECK(set(field(1, offsetof(P2eSector, entity)), r0.entity) != P2E_OK);             // twice
    CHECK(set(field(1, offsetof(P2eSector, entity)), r0.entity + 1u) != P2E_OK);        // inside another
    CHECK(set(field(0, offsetof(P2eSector, entity)), std::uint32_t{0}) != P2E_OK);      // holds the camera
    for (int k = 0; k < 3; k++)
        for (const float bad : {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), 1e30f})
            CHECK(set(field(0, offsetof(P2eSector, half) + k * sizeof(float)), bad) != P2E_OK);
    for (const float bad : {-1.0f, std::numeric_limits<float>::infinity(), 1e30f})
        CHECK(set(field(0, offsetof(P2eSector, margin)), bad) != P2E_OK);
    const std::size_t offset = field(0, offsetof(P2eSector, group_offset)), size = field(0, offsetof(P2eSector, group_size));
    CHECK(set(offset, r0.group_offset + 16u) != P2E_OK); // not on a sector boundary
    CHECK(set(offset, std::uint32_t{0}) != P2E_OK);      // in the resident part
    CHECK(set(offset, good.header->total_size) != P2E_OK);
    CHECK(set(offset, 0xFFFFF800u) != P2E_OK);
    CHECK(set(offset, r1.group_offset) != P2E_OK); // another sector's
    CHECK(set(offset, s->group_offset) != P2E_OK); // the scene's
    CHECK(set(size, good.header->total_size) != P2E_OK);
    CHECK(set(size, std::uint32_t{0}) != P2E_OK); // nothing, yet with textures
    CHECK(set(size, std::uint32_t{16}) != P2E_OK); // cuts an asset
    CHECK(set(field(0, offsetof(P2eSector, texture_pages)), std::uint16_t(r0.texture_pages + 1)) != P2E_OK);
    CHECK(set(field(0, offsetof(P2eSector, clut_blocks)), std::uint16_t(r0.clut_blocks + 1)) != P2E_OK);

    // An instance may name the scene's assets and its own sector's, nothing else.
    const auto* meshes = reinterpret_cast<const P2eMeshInstance*>(reinterpret_cast<const std::uint8_t*>(s) +
                                                                 s->section[P2E_SEC_MESH].offset);
    const std::uint32_t meshA = entryOf(good, l.mesh[0]), textureA = entryOf(good, l.texture[0]);
    int tried = 0;
    const auto* entities = reinterpret_cast<const P2eEntity*>(reinterpret_cast<const std::uint8_t*>(s) +
                                                              s->section[P2E_SEC_ENTITY].offset);
    for (std::uint32_t i = 0; i < s->section[P2E_SEC_MESH].count; i++) {
        if (entities[meshes[i].entity].parent == static_cast<int>(r0.entity)) continue; // A's own
        const std::size_t at = offsetOf(&meshes[i]);
        CHECK(set(at + offsetof(P2eMeshInstance, mesh), meshA) != P2E_OK);
        CHECK(set(at + offsetof(P2eMeshInstance, texture), textureA) != P2E_OK);
        tried++;
    }
    CHECK(tried == 4); // the floor, B's two and C's
    // A camera in a sector would unload itself.
    const std::size_t cameras = offsetOf(s) + s->section[P2E_SEC_CAMERA].offset;
    CHECK(set(cameras + offsetof(P2eCamera, entity), r0.entity) != P2E_OK);

    // A sector's bytes, as the console checks them when they arrive.
    const std::uint32_t resident = good.header->resident_size;
    Run run(l, cooked, resident);
    CHECK(p2e_pak_check_sector(&run.pak, run.scene, 3, original.data(), nullptr, nullptr) != P2E_OK);
    CHECK(p2e_pak_check_sector(&run.pak, run.scene, 0, nullptr, nullptr, nullptr) != P2E_OK);
    for (int k = 0; k < 3; k++) {
        const P2eSector r = recordsOf(good, scene)[k];
        const std::vector<std::uint8_t> bytes(cooked.pak.begin() + r.group_offset, cooked.pak.begin() + r.group_offset + r.group_size);
        auto buffer = aligned(bytes);
        int paced = 0;
        CHECK(p2e_pak_check_sector(&run.pak, run.scene, k, buffer.data(), [](void* c, std::uint32_t) { ++*static_cast<int*>(c); },
                                   &paced) == P2E_OK);
        CHECK(p2e_pak_check_sector(&run.pak, run.scene, k, reinterpret_cast<std::uint8_t*>(buffer.data()) + 1, nullptr, nullptr) !=
              P2E_OK);
        // Each asset's header in turn is wrecked.
        for (std::uint32_t e = 0; e < good.header->asset_count; e++) {
            if (good.entries[e].offset < r.group_offset || good.entries[e].offset - r.group_offset >= r.group_size) continue;
            auto broken = buffer;
            std::memset(reinterpret_cast<std::uint8_t*>(broken.data()) + (good.entries[e].offset - r.group_offset), 0xFF, 32);
            CHECK(p2e_pak_check_sector(&run.pak, run.scene, k, broken.data(), nullptr, nullptr) != P2E_OK);
            CHECK(opens([&](std::uint8_t* d) { std::memset(d + good.entries[e].offset, 0xFF, 32); }) != P2E_OK);
        }
        // Damage anywhere is refused or harmless (run with P2E_ASAN).
        std::mt19937 rng(k);
        for (int round = 0; round < 300; round++) {
            auto broken = buffer;
            auto* d = reinterpret_cast<std::uint8_t*>(broken.data());
            for (unsigned n = 0; n < 1 + rng() % 4; n++) d[rng() % r.group_size] = static_cast<std::uint8_t>(rng());
            p2e_pak_check_sector(&run.pak, run.scene, k, broken.data(), nullptr, nullptr);
        }
    }
    fuzz(cooked.pak, 1500, kBehaviours, 2);
}

// --- At run time -------------------------------------------------------------

static void policy(const Level& l, const p2e::CookResult& cooked)
{
    Run r(l, cooked);
    CHECK(p2e_sector_count(&r.w) == 3 && p2e_sector_slots(&r.w) == 2);
    // The start view is loaded before the first step.
    CHECK(r.states(L, U, U));
    CHECK(r.drawn() == 3); // the floor and A's two
    r.step(2);
    CHECK(gLog.events.size() == 1 && gLog.events[0].first == P2E_EVENT_SECTOR_LOADED && gLog.events[0].second == 0);
    // Sector entities' scripts run; unloaded content does nothing.
    for (int i = 0; i < 3; i++) CHECK(gLog.starts[r.sector[i]] == 1 && gLog.updates[r.sector[i]] == 2);
    CHECK(gLog.updates[r.own[0]] == 2 && !gLog.starts[r.own[1]] && !gLog.updates[r.own[2]]);
    CHECK(p2e_enabled(&r.w, r.own[0]) && !p2e_enabled(&r.w, r.own[1]) && !r.w.visible[r.own[1]]);
    CHECK(!p2e_overlap(&r.w, r.index(l.inside), r.index(l.outside)));

    // Into B: A is left behind its margin. Loading takes until the next step.
    r.look(20);
    r.step();
    CHECK(r.states(U, G, U));
    CHECK(!p2e_enabled(&r.w, r.own[0]) && !p2e_enabled(&r.w, r.own[1]));
    r.step();
    CHECK(r.states(U, L, U));
    CHECK(p2e_enabled(&r.w, r.own[1]) && r.w.visible[r.own[1]]);
    CHECK(p2e_overlap(&r.w, r.index(l.inside), r.index(l.outside)));
    r.step();
    CHECK(gLog.events.size() == 3 && gLog.events[1].first == P2E_EVENT_SECTOR_RELEASED && gLog.events[1].second == 0);
    CHECK(gLog.events[2].first == P2E_EVENT_SECTOR_LOADED && gLog.events[2].second == 1);
    CHECK(gLog.starts[r.own[1]] == 1);

    // State stays and returns: position, script start and timers.
    r.step(10);
    const int ticks = gLog.ticks[r.own[1]], updates = gLog.updates[r.own[1]];
    CHECK(ticks >= 2);
    r.w.entities[r.own[1]].position[1] = 2.5f;
    r.go(0);
    CHECK(r.states(L, U, U));
    const int held = gLog.ticks[r.own[1]];
    r.step(30);
    CHECK(gLog.ticks[r.own[1]] == held && gLog.updates[r.own[1]] <= updates + 1);
    r.go(20);
    r.step(10);
    CHECK(r.state(1) == L && r.w.entities[r.own[1]].position[1] == 2.5f && r.w.matrices[r.own[1]].m[13] == 2.5f);
    CHECK(gLog.starts[r.own[1]] == 1 && gLog.ticks[r.own[1]] > held);

    // The margin keeps what the camera has been in, and does not fetch.
    r.go(27);
    CHECK(r.state(1) == L);
    r.go(29);
    CHECK(r.state(1) == U);
    r.go(27);
    CHECK(r.state(1) == U);

    // More wanted than slots: the nearest centres win.
    r.go(100);
    CHECK(r.states(U, U, U));
    for (int i = 0; i < 3; i++) CHECK(p2e_sector_pin(&r.w, r.sector[i], 1));
    CHECK(!p2e_sector_pin(&r.w, r.own[0], 1) && p2e_sector_state(&r.w, r.own[0]) == P2E_SECTOR_NONE);
    r.go(100);
    CHECK(r.states(U, L, L));
    r.go(-10);
    CHECK(r.states(L, L, U));
    r.go(20); // A and C equally far: the first wins
    CHECK(r.states(L, L, U));
    r.go(31);
    CHECK(r.states(U, L, L));
    for (int i = 0; i < 3; i++) p2e_sector_pin(&r.w, r.sector[i], 0);
    r.go(100);
    CHECK(r.states(U, U, U));

    // A disabled sector entity holds no slot.
    r.go(0);
    CHECK(r.state(0) == L);
    r.w.entities[r.sector[0]].flags &= ~P2E_ENTITY_ENABLED;
    r.step(3);
    CHECK(r.state(0) == U);
    r.w.entities[r.sector[0]].flags |= P2E_ENTITY_ENABLED;
    r.step(3);
    CHECK(r.state(0) == L);

    // The editor shows everything, without telling the scripts.
    r.step(2);
    const std::size_t events = gLog.events.size();
    p2e_sector_show_all(&r.w, 1);
    CHECK(r.states(L, L, L) && r.drawn() == 6);
    p2e_sector_show_all(&r.w, 0);
    CHECK(r.states(L, U, U) && r.drawn() == 3 && gLog.events.size() == events);
}

// Reading is the platform's: here the test stands in for the console.
static void platform(const Level& l, const p2e::CookResult& cooked)
{
    const auto* h = reinterpret_cast<const P2ePakHeader*>(cooked.pak.data());
    Run r(l, cooked, h->resident_size);
    // Nothing is at hand, the start view included: the console loads it before the first frame.
    CHECK(r.states(G, U, U));
    std::uint32_t ticket = 0, other = 0;
    CHECK(p2e_sector_in_slot(&r.w, 0, &ticket) == 0 && ticket == 1 && p2e_sector_waiting(&r.w, 0));
    CHECK(p2e_sector_in_slot(&r.w, 1, &other) == P2E_NONE && other == 0 && !p2e_sector_waiting(&r.w, 1));
    CHECK(p2e_sector_in_slot(&r.w, 9, nullptr) == P2E_NONE && !p2e_sector_record(&r.w, 3));
    r.step(5);
    CHECK(r.state(0) == G); // waits, however long
    const std::uint32_t meshA = entryOf(r.pak, l.mesh[0]);
    CHECK(!p2e_pak_blob(&r.pak, meshA));
    const P2eSector* record = p2e_sector_record(&r.w, 0);
    auto bytes = aligned({cooked.pak.begin() + record->group_offset,
                          cooked.pak.begin() + record->group_offset + record->group_size});
    p2e_pak_place_sector(&r.pak, r.scene, 0, 0, bytes.data());
    CHECK(p2e_pak_blob(&r.pak, meshA));
    p2e_sector_loaded(&r.w, 2); // not loading: nothing happens
    p2e_sector_loaded(&r.w, 99);
    p2e_sector_loaded(&r.w, 0);
    CHECK(r.states(L, U, U) && r.drawn() == 3 && !p2e_sector_waiting(&r.w, 0));
    p2e_pak_clear_sector(&r.pak, 0);
    CHECK(!p2e_pak_blob(&r.pak, meshA));
    p2e_pak_place_sector(&r.pak, r.scene, 0, 0, bytes.data());

    // A failed load leaves the sector unloaded until it has stopped being wanted.
    r.go(20);
    CHECK(r.state(1) == G);
    const std::uint32_t slot = p2e_sector_in_slot(&r.w, 0, nullptr) == 1 ? 0 : 1;
    CHECK(p2e_sector_in_slot(&r.w, slot, &ticket) == 1);
    p2e_sector_failed(&r.w, 1);
    p2e_sector_failed(&r.w, 99);
    CHECK(r.state(1) == F && p2e_sector_in_slot(&r.w, slot, nullptr) == P2E_NONE);
    r.step(5);
    CHECK(r.state(1) == F && !p2e_enabled(&r.w, r.own[1]));
    r.go(100);
    CHECK(r.state(1) == U);
    r.go(20);
    CHECK(r.state(1) == G && p2e_sector_in_slot(&r.w, slot, &other) == 1 && other != ticket);
    // Leaving before it arrives frees the slot.
    r.go(100);
    CHECK(r.state(1) == U && p2e_sector_in_slot(&r.w, slot, nullptr) == P2E_NONE);
}

// Nothing but the sectors' own content: the scene group is empty, and so is a
// sector without any, which the world loads itself.
static void bare(const Level& l)
{
    p2e::Scene scene = l.scene;
    std::erase_if(scene.entities, [&](const p2e::Entity& e) {
        const bool sectorOwn = e.id == l.own[0] || e.id == l.own[1];
        return !e.camera && !e.sector && !sectorOwn;
    });
    Level only = l;
    only.own[2] = l.sector[2];
    const p2e::CookResult cooked = p2e::cook(l.project, scene);
    CHECK(cooked.blockers.empty() && cooked.scenes.size() == 1);
    const auto* h = reinterpret_cast<const P2ePakHeader*>(cooked.pak.data());
    Run r(only, cooked, h->resident_size);
    if (!r.pak.header) return;
    CHECK(sceneOf(r.pak, r.scene)->group_size == 0);
    const P2eSector* empty = p2e_sector_record(&r.w, 2);
    CHECK(empty && !empty->group_size && !empty->group_offset && !empty->texture_pages);
    CHECK(p2e_pak_check_sector(&r.pak, r.scene, 2, nullptr, nullptr, nullptr) == P2E_OK);
    r.go(40);
    CHECK(r.state(2) == L && !p2e_sector_waiting(&r.w, 0) && !p2e_sector_waiting(&r.w, 1));
}

static void saving(const Level& l, const p2e::CookResult& cooked)
{
    Run r(l, cooked);
    play::Store store;
    auto storage = store.storage();
    r.step(2);
    r.game.var[3] = 77;
    p2e_sector_pin(&r.w, r.sector[2], 1);
    r.go(20);
    CHECK(r.state(2) == L);
    CHECK(p2e_save_slot(&storage, &r.w, 0) == P2E_SAVE_OK);
    P2eGame loaded{};
    std::uint32_t entry = 0;
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &entry) == P2E_SAVE_OK && loaded.var[3] == 77 && entry == r.scene);
    r.start(l); // a pin is not saved
    r.go(20);
    CHECK(r.states(U, L, U));
}

} // namespace sectors

void sectorTests(const fs::path& dir)
{
    const sectors::Level l = sectors::level(dir);
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    sectors::cooking(l, cooked);
    if (cooked.scenes.empty() || !cooked.blockers.empty()) return;
    sectors::rules(l);
    sectors::loader(l, cooked);
    sectors::policy(l, cooked);
    sectors::platform(l, cooked);
    sectors::bare(l);
    sectors::saving(l, cooked);
    sectors::budgets(l, dir);
}
