#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "art.hpp"
#include "budget.hpp"
#include "areas.hpp"
#include "harness.hpp"

// Milestone 8: culling, cached transforms, levels of detail and streaming.
namespace scale {

struct Drawn {
    std::vector<std::pair<std::uint32_t, const P2eMat4*>> meshes; // mesh entry, world matrix
};

static Drawn drawAll(const P2eWorld& world)
{
    Drawn out;
    P2eRenderer r{};
    r.ctx = &out;
    r.set_view = [](void*, const P2eView*) {};
    r.draw_mesh = [](void* c, const P2eMeshDraw* m) { static_cast<Drawn*>(c)->meshes.emplace_back(m->mesh, m->world); };
    r.draw_quads = [](void*, std::uint32_t, const P2eQuad*, std::uint32_t, const std::uint8_t*) {};
    r.draw_sprite = [](void*, const P2eSpriteDraw*) {};
    p2e_world_draw(&world, &r);
    std::sort(out.meshes.begin(), out.meshes.end());
    return out;
}

static const P2eMeshInstance* instances(const P2eWorld& w)
{
    return reinterpret_cast<const P2eMeshInstance*>(reinterpret_cast<const std::uint8_t*>(w.scene) + w.scene->section[P2E_SEC_MESH].offset);
}

// What the draw should produce: every instance tested on its own.
static Drawn reference(const P2eWorld& w, const P2eView& view)
{
    Drawn out;
    const float* v = view.view.m;
    const float tanY = std::tan(view.fov_y * 0.5f), tanX = tanY * (4.0f / 3.0f);
    const auto* lods = reinterpret_cast<const P2eLod*>(reinterpret_cast<const std::uint8_t*>(w.scene) + w.scene->section[P2E_SEC_LOD].offset);
    for (std::uint32_t i = 0; i < w.scene->section[P2E_SEC_MESH].count; i++) {
        const P2eMeshInstance& m = instances(w)[i];
        if (!w.visible[m.entity]) continue;
        const float* s = w.spheres + 4u * i;
        float in[3], d2 = 0;
        for (int k = 0; k < 3; k++) {
            in[k] = v[k] * s[0] + v[4 + k] * s[1] + v[8 + k] * s[2] + v[12 + k];
            d2 += in[k] * in[k];
        }
        const float depth = -in[2], radius = s[3];
        if (depth + radius < view.near_z || depth - radius > view.far_z) continue;
        if (std::fabs(in[0]) - depth * tanX > radius * std::sqrt(1 + tanX * tanX)) continue;
        if (std::fabs(in[1]) - depth * tanY > radius * std::sqrt(1 + tanY * tanY)) continue;
        std::uint32_t mesh = m.mesh;
        if (m.lod != P2E_NONE) {
            const P2eLod& l = lods[m.lod];
            if (l.cull_distance > 0 && d2 > l.cull_distance * l.cull_distance) continue;
            for (std::uint32_t k = 0; k < P2E_LOD_LEVELS; k++)
                if (l.mesh[k] != P2E_NONE && d2 >= l.distance[k] * l.distance[k]) mesh = l.mesh[k];
        }
        out.meshes.emplace_back(mesh, &w.matrices[m.entity]);
    }
    std::sort(out.meshes.begin(), out.meshes.end());
    return out;
}

// Cached matrices equal ones computed from nothing.
static bool transformsCurrent(const P2eWorld& w)
{
    const std::uint32_t n = w.scene->section[P2E_SEC_ENTITY].count;
    std::vector<P2eMat4> expected(n);
    std::vector<std::uint8_t> visible(n);
    for (std::uint32_t i = 0; i < n; i++) {
        const P2eEntity& e = w.entities[i];
        p2e_mat4_from_trs(&expected[i], e.position, e.rotation, e.scale);
        visible[i] = (e.flags & P2E_ENTITY_ENABLED) != 0;
        if (e.parent >= 0) {
            p2e_mat4_mul(&expected[i], &expected[e.parent], &expected[i]);
            visible[i] &= visible[e.parent];
        }
        if (std::memcmp(&expected[i], &w.matrices[i], sizeof expected[i]) != 0 || visible[i] != w.visible[i]) return false;
    }
    return true;
}

// Every vertex of every level lies in its cached sphere, and every sphere in its cluster's box.
static bool boundsHold(const P2eWorld& w)
{
    const auto* base = reinterpret_cast<const std::uint8_t*>(w.scene);
    const auto* lods = reinterpret_cast<const P2eLod*>(base + w.scene->section[P2E_SEC_LOD].offset);
    const auto* clusters = reinterpret_cast<const P2eCluster*>(base + w.scene->section[P2E_SEC_CLUSTER].offset);
    for (std::uint32_t c = 0; c < w.scene->section[P2E_SEC_CLUSTER].count; c++) {
        const float* box = w.cluster_boxes + 6u * c;
        for (std::uint32_t i = clusters[c].first; i < clusters[c].first + clusters[c].count; i++) {
            const float* s = w.spheres + 4u * i;
            for (int k = 0; k < 3; k++)
                if (s[k] - s[3] < box[k] - 1e-3f || s[k] + s[3] > box[3 + k] + 1e-3f) return false;
            const P2eMeshInstance& m = instances(w)[i];
            std::uint32_t meshes[1 + P2E_LOD_LEVELS] = {m.mesh, P2E_NONE, P2E_NONE};
            if (m.lod != P2E_NONE)
                for (std::uint32_t l = 0; l < P2E_LOD_LEVELS; l++) meshes[1 + l] = lods[m.lod].mesh[l];
            const float* matrix = w.matrices[m.entity].m;
            for (const std::uint32_t mesh : meshes) {
                if (mesh == P2E_NONE) continue;
                const auto* h = static_cast<const P2eMeshHeader*>(p2e_pak_blob(w.pak, mesh));
                const auto* v = reinterpret_cast<const float*>(reinterpret_cast<const std::uint8_t*>(h) + h->position_offset);
                for (std::uint32_t n = 0; n < h->vertex_count; n++, v += 4) {
                    float d2 = 0;
                    for (int k = 0; k < 3; k++) {
                        const float at = matrix[k] * v[0] + matrix[4 + k] * v[1] + matrix[8 + k] * v[2] + matrix[12 + k];
                        d2 += (at - s[k]) * (at - s[k]);
                    }
                    if (std::sqrt(d2) > s[3] * 1.001f + 1e-3f) return false;
                }
            }
        }
    }
    return true;
}

static void run(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Scale");
    p2e::Scene scene = p2e::loadScene(project);
    const p2e::Id cube = p2e::kBuiltinCube;
    p2e::writeFileAtomic(dir / "tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    p2e::writeFileAtomic(dir / "quad.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
    const p2e::Id tri = project.importAsset(dir / "tri.obj"), quad = project.importAsset(dir / "quad.obj");

    std::mt19937 rng(7);
    std::uniform_real_distribution<float> place(-40, 40), size(0.2f, 1.5f);
    std::vector<p2e::Id> movable;
    for (int i = 0; i < 600; i++) {
        p2e::Entity e;
        e.id = p2e::newId();
        e.name = "Prop " + std::to_string(i);
        p2e::Transform3D t;
        t.position = {place(rng), place(rng) * 0.25f, place(rng)};
        const float k = size(rng);
        t.scale = {k, k, k};
        e.transform3d = t;
        p2e::MeshRenderer m{cube, p2e::kBuiltinChecker, {255, 255, 255, 255}};
        if (i % 3 == 0) {
            m.lods = {{{quad, 12}, {tri, 25}}};
            m.cullDistance = i % 6 == 0 ? 45.0f : 0.0f;
        }
        if (i % 11 == 0) m.blend = p2e::Blend::Alpha;
        e.mesh = m;
        if (i % 7 == 0) e.spin = p2e::Spin{};
        if (i % 13 == 0) e.mover = p2e::Mover{{20, 0, 0}, 1.0f, false};
        e.enabled = i % 17 != 0;
        if (i % 29 == 1 && !movable.empty()) e.parent = movable.back();
        movable.push_back(e.id);
        scene.entities.push_back(e);
    }
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(scene))) == p2e::sceneToJson(scene));
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    std::vector<Block> arena(p2e_world_memory(&pak, 0) / 16 + 1);
    P2eWorld w;
    CHECK(p2e_world_init(&w, &pak, 0, arena.data(), arena.size() * 16) == P2E_OK);
    CHECK(w.scene->section[P2E_SEC_CLUSTER].count > 8 && w.scene->section[P2E_SEC_LOD].count >= 200);

    // Any view, while things move: clusters and caches change nothing that is seen.
    std::uniform_real_distribution<float> look(-3.14f, 3.14f), tilt(-0.6f, 0.6f);
    int drawn = 0, coarse = 0;
    for (int step = 0; step < 200; step++) {
        const P2eInput input{};
        p2e_world_update(&w, 1.0f / 60.0f, &input);
        if (step % 5 == 0) { // as a script would: move, disable and enable behind the runtime's back
            const std::uint32_t n = w.scene->section[P2E_SEC_ENTITY].count;
            for (int k = 0; k < 8; k++) {
                P2eEntity& e = w.entities[rng() % n];
                if (k < 6) e.position[k % 3] += place(rng) * 0.3f;
                else e.flags ^= P2E_ENTITY_ENABLED;
            }
            p2e_world_update(&w, 1.0f / 60.0f, &input);
        }
        CHECK(transformsCurrent(w));
        if (step % 20 == 0) CHECK(boundsHold(w));
        P2eMat4 eye;
        const float at[3] = {place(rng), place(rng) * 0.2f, place(rng)}, one[3] = {1, 1, 1};
        float q[4] = {0, std::sin(look(rng) * 0.5f), 0, 0};
        q[3] = std::sqrt(std::max(0.0f, 1.0f - q[1] * q[1]));
        p2e_mat4_from_trs(&eye, at, q, one);
        P2eView view{};
        CHECK(p2e_mat4_inverse_affine(&view.view, &eye));
        view.fov_y = 1.0f + tilt(rng) * 0.3f;
        view.near_z = 0.2f;
        view.far_z = 60;
        view.environment = p2e_scene_environment(w.scene);
        w.view_override = &view;
        const Drawn got = drawAll(w), want = reference(w, view);
        CHECK(got.meshes == want.meshes);
        drawn += static_cast<int>(got.meshes.size());
        for (const auto& m : got.meshes)
            if (pak.entries[m.first].size < 400) coarse++; // the triangle or quad
    }
    CHECK(drawn > 2000 && coarse > 200);
}

static void streaming(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Stream");
    p2e::Scene first = p2e::loadScene(project);
    p2e::writeFileAtomic(dir / "quad.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
    p2e::writeFileAtomic(dir / "tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    const p2e::Id quad = project.importAsset(dir / "quad.obj"), tri = project.importAsset(dir / "tri.obj");
    // Twelve seconds of 44.1 kHz mono: about 300 KiB of ADPCM.
    const std::uint32_t samples = 44100 * 12, bytes = samples * 2;
    std::string wav = "RIFF....WAVEfmt ";
    const auto u32 = [&](std::uint32_t v) { wav.append(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&](std::uint16_t v) { wav.append(reinterpret_cast<const char*>(&v), 2); };
    u32(16); u16(1); u16(1); u32(44100); u32(88200); u16(2); u16(16);
    wav += "data";
    u32(bytes);
    for (std::uint32_t i = 0; i < samples; i++) u16(static_cast<std::uint16_t>((i % 100) * 200));
    const std::uint32_t riff = static_cast<std::uint32_t>(wav.size() - 8);
    std::memcpy(wav.data() + 4, &riff, 4);
    p2e::writeFileAtomic(dir / "long.wav", wav);
    const p2e::Id music = project.importAsset(dir / "long.wav");

    const auto add = [&](p2e::Scene& s, p2e::Id mesh) {
        p2e::Entity e;
        e.id = p2e::newId();
        e.name = "Own";
        e.transform3d = p2e::Transform3D{};
        e.mesh = p2e::MeshRenderer{mesh, p2e::kBuiltinChecker, {255, 255, 255, 255}};
        s.entities.push_back(e);
    };
    p2e::Scene second = first;
    second.name = "Second";
    add(first, quad);
    add(second, tri);
    second.music = music;
    p2e::Entity door;
    door.id = p2e::newId();
    door.name = "Door";
    door.transform3d = p2e::Transform3D{};
    door.trigger = p2e::Trigger{p2e::TriggerKind::Goal};
    door.trigger->scene = "scenes/second.p2scene";
    first.entities.push_back(door);
    p2e::saveScene(project, second, "scenes/second.p2scene");

    const p2e::CookResult cooked = p2e::cook(project, first);
    CHECK(cooked.blockers.empty() && cooked.scenes.size() == 2);
    CHECK(cooked.streamedBytes > P2E_STREAM_SOUND_BYTES && cooked.soundBytes == 0);
    // Long music needs the streamed music feature.
    project.features = p2e::kAllFeatures & ~p2e::kFeatureMusicStream;
    bool streamRefused = false;
    try {
        p2e::cook(project, first);
    } catch (const std::exception& e) {
        streamRefused = std::string(e.what()).find("Streamed music feature turned off") != std::string::npos;
    }
    CHECK(streamRefused);
    project.features = p2e::kAllFeatures;
    CHECK(cooked.largestGroupBytes > 0 && cooked.residentBytes < cooked.pak.size() - cooked.streamedBytes);
    const auto* header = reinterpret_cast<const P2ePakHeader*>(cooked.pak.data());
    CHECK(header->resident_size == cooked.residentBytes && header->resident_size % P2E_STREAM_ALIGN == 0);
    CHECK(header->required_modules == (P2E_MODULE_MASK & ~(P2E_MODULE_SKINNING | P2E_MODULE_SECTORS | P2E_MODULE_PARTICLES |
                                                    P2E_MODULE_VEHICLES)) && header->total_size == cooked.pak.size());
    CHECK(p2e::cook(project, first).pak == cooked.pak);
    const auto contentHash = [](const auto& data) {
        std::uint64_t hash = 0xcbf29ce484222325ull;
        for (std::size_t i = 0; i < data.size(); ++i)
            hash = (hash ^ (i >= 72 && i < 80 ? 0 : data[i])) * 0x100000001b3ull;
        return hash;
    };
    CHECK(header->content_hash == contentHash(cooked.pak));

    // The console's way: the resident part first, then one group at a time.
    auto resident = aligned({cooked.pak.begin(), cooked.pak.begin() + header->resident_size});
    P2ePak pak{};
    {
        auto understated = resident;
        auto* h = reinterpret_cast<P2ePakHeader*>(understated.data());
        h->required_modules &= ~P2E_MODULE_MUSIC_STREAM;
        CHECK(p2e_pak_open(&pak, understated.data(), header->resident_size) == P2E_ERR_FORMAT);
    }
    CHECK(p2e_pak_open(&pak, resident.data(), header->resident_size) == P2E_OK);
    CHECK(!p2e_pak_supported(&pak, P2E_MODULE_MASK & ~P2E_MODULE_MUSIC_STREAM));
    CHECK(pak.header->content_hash == header->content_hash);
    std::vector<Block> arena(p2e_pak_world_memory(&pak) / 16 + 1);
    const std::uint32_t entries[2] = {cooked.scenes[0].entry, cooked.scenes[1].entry};
    std::vector<Block> group[2];
    std::uint32_t offset[2], size[2];
    for (int i = 0; i < 2; i++) {
        const auto& ids = cooked.scenes[i].entities;
        for (std::uint32_t j = 0; j < ids.size(); ++j) {
            CHECK(p2e_pak_entity_id(&pak, entries[i], j) == ids[j]);
            CHECK(p2e_pak_entity_index(&pak, entries[i], ids[j]) == j);
        }
        CHECK(p2e_pak_entity_index(&pak, entries[i], door.id) == (i ? P2E_NONE : ids.size() - 1));
        p2e_pak_scene_group(&pak, entries[i], &offset[i], &size[i]);
        CHECK(size[i] > 0 && offset[i] >= header->resident_size && offset[i] % P2E_STREAM_ALIGN == 0);
        group[i] = aligned({cooked.pak.begin() + offset[i], cooked.pak.begin() + offset[i] + size[i]});
    }
    CHECK(offset[0] != offset[1]);
    P2eWorld w;
    CHECK(p2e_world_init(&w, &pak, entries[0], arena.data(), arena.size() * 16) == P2E_ERR_NOT_LOADED);
    for (int i : {0, 1, 0}) {
        CHECK(p2e_pak_load_group(&pak, entries[i], group[i].data()) == P2E_OK);
        CHECK(p2e_world_init(&w, &pak, entries[i], arena.data(), arena.size() * 16) == P2E_OK);
        const Drawn drawn = drawAll(w);
        CHECK(drawn.meshes.size() == 2); // the shared cube and the scene's own
        std::uint8_t used[P2E_MAX_ASSETS];
        p2e_pak_scene_textures(&pak, entries[i], used);
        const P2eMeshInstance* mesh = instances(w);
        for (std::uint32_t m = 0; m < w.scene->section[P2E_SEC_MESH].count; m++) CHECK(mesh[m].texture == P2E_NONE || used[mesh[m].texture]);
        std::size_t textures = 0;
        for (std::uint32_t e = 0; e < header->asset_count; e++) {
            if (!used[e]) continue;
            textures++;
            CHECK(pak.entries[e].type == P2E_ASSET_TEXTURE && p2e_pak_blob(&pak, e));
        }
        CHECK(textures > 0);
        CHECK(p2e_world_init(&w, &pak, entries[1 - i], arena.data(), arena.size() * 16) == P2E_ERR_NOT_LOADED);
    }
    // A damaged group is refused and leaves nothing loaded.
    auto broken = group[1];
    std::memset(broken.data(), 0xFF, 64);
    CHECK(p2e_pak_load_group(&pak, entries[1], broken.data()) != P2E_OK && !pak.group);

    int streamed = 0;
    for (std::uint32_t i = 0; i < header->asset_count; i++) {
        if (pak.entries[i].type != P2E_ASSET_SOUND) continue;
        const auto* sound = static_cast<const P2eSoundHeader*>(p2e_pak_blob(&pak, i));
        if (!sound->stream_offset) continue;
        streamed++;
        CHECK(sound->loop == 1 && sound->stream_offset >= header->resident_size &&
              sound->stream_offset + sound->data_size <= cooked.pak.size());
        // Keep every asset and offset fixed. Only the streamed ADPCM payload changes.
        const auto file = project.root / project.findAsset(music)->path;
        p2e::writeFileAtomic(file, wav.substr(0, 44) + std::string(bytes, '\0'));
        const auto changed = p2e::cook(project, first);
        p2e::writeFileAtomic(file, wav);
        CHECK(changed.pak.size() == cooked.pak.size());
        if (changed.pak.size() != cooked.pak.size()) return;
        CHECK(std::equal(cooked.pak.begin(), cooked.pak.begin() + 72, changed.pak.begin()));
        CHECK(std::equal(cooked.pak.begin() + 80, cooked.pak.begin() + sound->stream_offset, changed.pak.begin() + 80));
        const auto* after = reinterpret_cast<const P2ePakHeader*>(changed.pak.data());
        CHECK(after->content_hash != header->content_hash && after->content_hash == contentHash(changed.pak));
    }
    CHECK(streamed == 1);
    const p2e::BudgetReport report = p2e::analyzeBudget(project, cooked);
    CHECK(report.fits() && report.streamedBytes == cooked.streamedBytes && report.loadedBytes < cooked.pak.size());

    // Damage anywhere never gets past validation into a crash.
    fuzz(cooked.pak, 5000);

    // GS memory holds one scene's textures: two that would not fit together do.
    const auto big = [&](const char* name, std::uint8_t shade) {
        p2e::Canvas canvas(512, 512);
        canvas.rect(0, 0, 512, 512, {shade, shade, shade, 255});
        p2e::writeFileAtomic(dir / name, canvas.tga());
        return project.importAsset(dir / name);
    };
    const p2e::Id textures[2] = {big("one.tga", 80), big("two.tga", 160)};
    const auto use = [](p2e::Scene& s, p2e::Id texture) {
        for (auto& e : s.entities)
            if (e.name == "Own") e.mesh->texture = texture;
    };
    use(first, textures[0]);
    use(second, textures[1]);
    p2e::saveScene(project, second, "scenes/second.p2scene");
    const p2e::CookResult large = p2e::cook(project, first);
    CHECK(large.blockers.empty() && large.textureBytes > 1024 * 1024 && large.textureBytes <= P2E_GS_TEXTURE_BYTES);
    const p2e::BudgetReport two = p2e::analyzeBudget(project, large);
    CHECK(two.fits() && two.textureBytes + two.clutBytes == large.textureBytes);
}

} // namespace scale

void scaleTests(const fs::path& dir) { scale::run(dir); }
void streamingTests(const fs::path& dir) { scale::streaming(dir); }
