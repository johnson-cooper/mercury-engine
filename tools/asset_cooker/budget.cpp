#include "budget.hpp"
#include "p2e/save.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <unordered_set>

#include "p2e/runtime.h"
#include "telemetry.hpp"

namespace p2e {
namespace {

// Sizes fixed by runtime/ps2 (ee/main.c, staged.yaml) and the console.
constexpr std::size_t kKernelBytes = 1024 * 1024, kHeapReserve = 512 * 1024, kStackBytes = 128 * 1024;
constexpr std::size_t kLargeSound = 256 * 1024, kListedEach = 4;

std::string kib(std::size_t bytes) { return std::to_string((bytes + 1023) / 1024) + " KiB"; }

// Distinct colours, counting no further than 257.
std::size_t countColors(const std::vector<std::uint8_t>& rgba)
{
    std::unordered_set<std::uint32_t> seen;
    for (std::size_t i = 0; i < rgba.size() && seen.size() <= 256; i += 4) {
        std::uint32_t v;
        std::memcpy(&v, &rgba[i], 4);
        seen.insert(v);
    }
    return seen.size();
}

struct Recorder {
    const P2ePak* pak;
    SceneUse* use;
    std::uint32_t bound = P2E_NONE;
    double area = 0;

    void bind(std::uint32_t texture)
    {
        if (texture != P2E_NONE && texture != bound) {
            bound = texture;
            use->textureSwitches++;
        }
    }
    static void view(void*, const P2eView*) {}
    static void mesh(void* ctx, const P2eMeshDraw* m)
    {
        auto& r = *static_cast<Recorder*>(ctx);
        r.bind(m->texture);
        r.use->drawCalls++;
        r.use->visibleTriangles += static_cast<const P2eMeshHeader*>(p2e_pak_blob(r.pak, m->mesh))->vertex_count / 3;
        if (m->flags & (P2E_MAT_BLEND | P2E_MAT_ADDITIVE)) r.use->transparentDraws++;
    }
    static void quads(void* ctx, std::uint32_t texture, const P2eQuad* q, std::uint32_t n, const std::uint8_t*)
    {
        auto& r = *static_cast<Recorder*>(ctx);
        r.bind(texture);
        r.use->drawCalls++;
        r.use->quads += n;
        for (std::uint32_t i = 0; i < n; i++) r.area += std::abs((q[i].x1 - q[i].x0) * (q[i].y1 - q[i].y0));
    }
    static void sprite(void* ctx, const P2eSpriteDraw* s)
    {
        auto& r = *static_cast<Recorder*>(ctx);
        r.bind(s->texture);
        r.use->drawCalls++;
        r.use->rotatedSprites++;
        // An upper bound: the part outside the canvas is not removed.
        r.area += std::min<double>(double(s->size[0]) * s->size[1], double(P2E_CANVAS_WIDTH) * P2E_CANVAS_HEIGHT);
    }
};

} // namespace

bool BudgetReport::fits() const
{
    return std::none_of(diagnostics.begin(), diagnostics.end(), [](const Diagnostic& d) { return d.severity == Severity::Error; });
}

std::vector<Id> losslessAutoCandidates(const BudgetReport& report)
{
    std::vector<Id> out;
    for (const TextureUse& t : report.textures)
        if (t.imported && t.losslessBytes < t.gsBytes) out.push_back(t.id);
    return out;
}

BudgetReport analyzeBudget(const Project& project, const CookResult& cooked)
{
    struct alignas(16) Block { unsigned char bytes[16]; };
    std::vector<Block> data((cooked.pak.size() + 15) / 16);
    std::memcpy(data.data(), cooked.pak.data(), cooked.pak.size());
    P2ePak pak{};
    if (p2e_pak_open(&pak, data.data(), cooked.pak.size()) != P2E_OK) throw std::runtime_error("The cooked PAK does not load.");

    const BudgetProfile& profile = project.budget;
    BudgetReport report;
    report.pakBytes = cooked.pak.size();
    report.loadedBytes = cooked.residentBytes + cooked.largestGroupBytes;
    report.residentBytes = cooked.residentBytes;
    report.streamedBytes = cooked.streamedBytes;
    report.soundBytes = cooked.soundBytes;
    report.arenaBytes = p2e_pak_world_memory(&pak);

    for (std::uint32_t i = 0; i < pak.header->asset_count; i++) {
        const void* blob = p2e_pak_blob(&pak, i);
        const CookedAsset& asset = cooked.assets[i];
        const Asset* source = project.findAsset(asset.id);
        const std::string name = source ? source->name : asset.name;
        switch (pak.entries[i].type) {
        case P2E_ASSET_TEXTURE: {
            const auto* t = static_cast<const P2eTextureHeader*>(blob);
            // A texture under a model's ID is that model's atlas, whose format
            // is a setting like an imported texture's.
            const bool atlas = source && source->type == AssetType::Mesh;
            const bool imported = atlas || (source && source->type == AssetType::Texture && !source->path.empty());
            TextureUse use{asset.id, imported && !atlas ? name : asset.name, t->width, t->height, t->psm,
                           std::size_t(P2E_TEXTURE_PAGES(t->psm, t->width, t->height)) * P2E_PAGE_BYTES,
                           P2E_CLUT_BLOCKS(t->psm), 0, imported};
            use.losslessBytes = use.gsBytes + (use.clutBlocks ? P2E_CLUT_BYTES(use.clutBlocks) : 0);
            if (t->psm == P2E_PSMCT32) {
                std::vector<std::uint8_t> rgba(std::size_t(t->width) * t->height * 4);
                p2e_texture_rgba(blob, rgba.data());
                const std::size_t colors = countColors(rgba);
                const std::uint32_t psm = colors <= 16 ? P2E_PSMT4 : colors <= 256 ? P2E_PSMT8 : P2E_PSMCT32;
                // CLUTs share pages, so a texture's own cost is its CLUT's 256-byte blocks.
                const std::size_t pages = std::size_t(P2E_TEXTURE_PAGES(psm, t->width, t->height)) * P2E_PAGE_BYTES;
                if (pages < use.gsBytes) use.losslessBytes = pages + P2E_CLUT_BLOCKS(psm) * 256;
            }
            report.textures.push_back(use);
            break;
        }
        case P2E_ASSET_SOUND: {
            const auto* s = static_cast<const P2eSoundHeader*>(blob);
            report.sounds.push_back({asset.id, name, s->data_size, s->sample_rate, s->data_size / 16 * 28.0f / s->sample_rate, s->loop != 0,
                                     s->stream_offset != 0});
            break;
        }
        case P2E_ASSET_MESH:
            report.meshes.push_back({asset.id, name, pak.entries[i].size, static_cast<const P2eMeshHeader*>(blob)->vertex_count / 3});
            break;
        default: break;
        }
    }
    // Only one scene's textures are in GS memory at a time: report the largest set.
    std::string textureScene;
    Id largestTexture = 0;
    for (const CookedScene& scene : cooked.scenes) {
        std::uint8_t used[P2E_MAX_ASSETS];
        p2e_pak_scene_textures(&pak, scene.entry, used);
        std::size_t bytes = 0, blocks = 0, largest = 0;
        Id id = 0;
        for (std::uint32_t i = 0; i < pak.header->asset_count; i++) {
            if (!used[i]) continue;
            const auto* t = static_cast<const P2eTextureHeader*>(p2e_pak_blob(&pak, i));
            const std::size_t own = std::size_t(P2E_TEXTURE_PAGES(t->psm, t->width, t->height)) * P2E_PAGE_BYTES;
            bytes += own;
            blocks += P2E_CLUT_BLOCKS(t->psm);
            if (own > largest) {
                largest = own;
                id = cooked.assets[i].id;
            }
        }
        const std::size_t slots = static_cast<std::size_t>(scene.sectorSlots) * scene.slotTextureBytes();
        if (bytes + P2E_CLUT_BYTES(blocks) + slots > report.textureBytes + report.clutBytes + report.sectorTextureBytes) {
            report.sectorTextureBytes = slots;
            report.textureBytes = bytes;
            report.clutBytes = P2E_CLUT_BYTES(blocks);
            textureScene = scene.path;
            largestTexture = id;
        }
    }
    std::stable_sort(report.textures.begin(), report.textures.end(), [](const auto& a, const auto& b) { return a.gsBytes > b.gsBytes; });
    std::stable_sort(report.sounds.begin(), report.sounds.end(), [](const auto& a, const auto& b) { return a.bytes > b.bytes; });
    std::stable_sort(report.meshes.begin(), report.meshes.end(), [](const auto& a, const auto& b) { return a.triangles > b.triangles; });

    auto& out = report.diagnostics;
    const auto limit = [&](const char* what, std::size_t used, std::size_t hard, int targetKiB, Id asset) {
        const std::size_t target = std::size_t(targetKiB) * 1024;
        if (used > hard)
            out.push_back({Severity::Error, std::string(what) + " need " + kib(used) + "; the console has room for " + kib(hard) + ".", {}, 0, asset});
        else if (used > target)
            out.push_back({Severity::Warning, std::string(what) + " need " + kib(used) + ", over this project's budget of " + kib(target) + ".", {}, 0, asset});
        else if (used > hard / 10 * 9)
            out.push_back({Severity::Warning, std::string(what) + " use " + kib(used) + " of " + kib(hard) + ": nearly full.", {}, 0, asset});
    };
    const std::string textures = "Textures and palettes of " + textureScene;
    limit(textures.c_str(), report.textureBytes + report.clutBytes + report.sectorTextureBytes, P2E_GS_TEXTURE_BYTES,
          profile.textureKiB, largestTexture);
    limit("Sound samples", report.soundBytes, P2E_SPU_SAMPLE_BYTES, profile.soundKiB, report.sounds.empty() ? 0 : report.sounds.front().id);
    limit("Resident data and the largest scene", report.loadedBytes, P2E_MAX_PAK_BYTES, profile.pakKiB, 0);

    const std::vector<Id> candidates = losslessAutoCandidates(report);
    if (candidates.size() > kListedEach) { // one line for the lot
        std::size_t saving = 0;
        for (const TextureUse& t : report.textures)
            if (t.imported) saving += t.gsBytes - t.losslessBytes;
        out.push_back({Severity::Advice, std::to_string(candidates.size()) + " textures can be indexed without changing a pixel, saving about " +
                                             kib(saving) + " of GS memory.", {}, 0, 0, true});
    }
    for (const TextureUse& t : report.textures) {
        if (t.psm != P2E_PSMCT32 || !t.imported) continue;
        const std::string size = std::to_string(t.width) + "x" + std::to_string(t.height);
        if (t.losslessBytes < t.gsBytes) {
            if (candidates.size() <= kListedEach)
                out.push_back({Severity::Advice, t.name + " (" + size + ") can be indexed without changing a pixel, saving " +
                                                     kib(t.gsBytes - t.losslessBytes) + " of GS memory.", {}, 0, t.id, true});
        } else if (t.width * t.height >= 128 * 128)
            out.push_back({Severity::Advice, t.name + " (" + size + ") takes " + kib(t.gsBytes) +
                                                 " in full colour; indexed8 takes about a quarter, with fewer colours.", {}, 0, t.id});
    }
    for (const SoundUse& s : report.sounds)
        if (s.bytes > kLargeSound && !s.streamed)
            out.push_back({Severity::Advice, s.name + " takes " + kib(s.bytes) + " of SPU2 memory; a lower sample rate or a shorter loop saves it.",
                           {}, 0, s.id});

    std::vector<Block> arena(report.arenaBytes / 16 + 1);
    for (const CookedScene& cookedScene : cooked.scenes) {
        const auto* header = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, cookedScene.entry));
        SceneUse use{};
        use.path = cookedScene.path;
        use.arenaBytes = p2e_world_memory(&pak, cookedScene.entry);
        use.bytes = pak.entries[cookedScene.entry].size;
        use.entities = header->section[P2E_SEC_ENTITY].count;
        const auto* sceneBytes = reinterpret_cast<const std::uint8_t*>(header);
        const auto* entities = reinterpret_cast<const P2eEntity*>(sceneBytes + header->section[P2E_SEC_ENTITY].offset);
        const auto* tags = reinterpret_cast<const P2eTag*>(sceneBytes + header->section[P2E_SEC_TAG].offset);
        const auto tagCount = header->section[P2E_SEC_TAG].count;
        unsigned saves = 0, spawns = 0, scripts = 0;
        for (unsigned j = 0; j < use.entities; ++j) {
            if (entities[j].flags & P2E_ENTITY_SAVED) {
                bool pool = false;
                if (!(entities[j].flags & P2E_ENTITY_ENABLED))
                    for (unsigned k = 0; k < tagCount; ++k) pool |= tags[k].entity == j;
                if (pool) ++spawns;
                else ++saves;
            }
            if (entities[j].flags >> P2E_ENTITY_STATE_SHIFT) ++scripts;
        }
        std::size_t saveBytes = 32 + 4 + 4 * P2E_VARS;
        if (pak.game_data.header)
            saveBytes += 8 + 10 * pak.game_data.header->items + 9 * pak.game_data.header->quests;
        if (saves) saveBytes += 4 + saves * P2E_SAVE_ENTITY_BYTES;
        if (spawns) saveBytes += 4 + spawns * P2E_SAVE_SPAWN_BYTES;
        if (scripts) saveBytes += 4 + scripts * P2E_SAVE_SCRIPT_BYTES;
        report.saveBytes = std::max(report.saveBytes, saveBytes);
        if (saves > P2E_SAVE_ENTITIES || spawns > P2E_SAVE_SPAWNS || scripts > P2E_SAVE_SCRIPTS ||
            saveBytes > P2E_SAVE_MAX_BYTES)
            report.diagnostics.push_back({Severity::Error,
                "Save capacity exceeded (64 entities, 32 pool slots, 32 script states).", cookedScene.path});
        use.sectorSlots = cookedScene.sectorSlots;
        use.groupBytes = cookedScene.groupBytes;
        use.sceneTextureBytes = cookedScene.textureBytes;
        use.slotBytes = cookedScene.slotBytes();
        use.slotTextureBytes = cookedScene.slotTextureBytes();
        use.sectors = cookedScene.sectors;
        const auto* emitters = reinterpret_cast<const P2eEmitter*>(reinterpret_cast<const std::uint8_t*>(header) +
                                                                    header->section[P2E_SEC_EMITTER].offset);
        use.emitters = header->section[P2E_SEC_EMITTER].count;
        for (std::uint32_t i = 0; i < use.emitters; i++) use.particles += emitters[i].max;
        if (use.particles > report.particles) {
            report.particles = use.particles;
            report.emitters = use.emitters;
        }

        P2eWorld world;
        if (p2e_world_init(&world, &pak, cookedScene.entry, arena.data(), arena.size() * 16) != P2E_OK)
            throw std::runtime_error("Cannot load " + cookedScene.path);
        Recorder recorder{&pak, &use};
        P2eRenderer renderer{&recorder, Recorder::view, Recorder::mesh, Recorder::quads, Recorder::sprite};
        use.culledMeshes = p2e_world_draw(&world, &renderer);
        use.overdraw = static_cast<float>(recorder.area / (double(P2E_CANVAS_WIDTH) * P2E_CANVAS_HEIGHT));

        const auto entityId = [&](std::uint32_t index) { return index < cookedScene.entities.size() ? cookedScene.entities[index] : Id{0}; };
        const auto* meshes = reinterpret_cast<const P2eMeshInstance*>(reinterpret_cast<const std::uint8_t*>(header) + header->section[P2E_SEC_MESH].offset);
        std::uint32_t heaviest = 0;
        Id heaviestEntity = 0;
        std::set<std::uint32_t> reported;
        for (std::uint32_t i = 0; i < header->section[P2E_SEC_MESH].count; i++) {
            if (!world.visible[meshes[i].entity]) continue;
            const std::uint32_t triangles = static_cast<const P2eMeshHeader*>(p2e_pak_blob(&pak, meshes[i].mesh))->vertex_count / 3;
            use.triangles += triangles;
            if (triangles > heaviest) {
                heaviest = triangles;
                heaviestEntity = entityId(meshes[i].entity);
            }
            if (triangles > std::uint32_t(profile.meshTriangles) && reported.insert(meshes[i].mesh).second)
                out.push_back({Severity::Warning, cookedScene.path + ": a mesh of " + std::to_string(triangles) + " triangles is over the target of " +
                                                      std::to_string(profile.meshTriangles) + " for one mesh.",
                               cookedScene.path, entityId(meshes[i].entity), cooked.assets[meshes[i].mesh].id});
        }
        const auto target = [&](bool over, const std::string& what, Id entity) {
            if (over) out.push_back({Severity::Warning, cookedScene.path + ": " + what, cookedScene.path, entity});
        };
        target(use.visibleTriangles > std::uint32_t(profile.sceneTriangles),
               std::to_string(use.visibleTriangles) + " triangles in view at the start, over the target of " + std::to_string(profile.sceneTriangles) +
                   ". The heaviest mesh is selected.",
               heaviestEntity);
        target(use.textureSwitches > std::uint32_t(profile.textureBinds),
               std::to_string(use.textureSwitches) + " texture switches in the first frame, over the target of " + std::to_string(profile.textureBinds) +
                   ". Sharing textures or atlases lowers it.",
               0);
        target(use.transparentDraws > std::uint32_t(profile.transparentMeshes),
               std::to_string(use.transparentDraws) + " blended meshes in view; they cost GS fill and are sorted every frame.", 0);
        if (use.overdraw > profile.overdraw) {
            const auto* sprites = reinterpret_cast<const P2eSprite*>(reinterpret_cast<const std::uint8_t*>(header) + header->section[P2E_SEC_SPRITE].offset);
            Id largest = 0;
            float area = 0;
            for (std::uint32_t i = 0; i < header->section[P2E_SEC_SPRITE].count; i++) {
                const float a = sprites[i].size[0] * sprites[i].size[1];
                if (a > area) {
                    area = a;
                    largest = entityId(sprites[i].entity);
                }
            }
            char screens[16];
            std::snprintf(screens, sizeof screens, "%.1f", use.overdraw);
            target(true, std::string("2D drawing covers about ") + screens + " screens; this may be limited by GS fill rate.", largest);
        }
        if (use.arenaBytes > P2E_ARENA_BYTES)
            out.push_back({Severity::Error, cookedScene.path + " needs " + kib(use.arenaBytes) + " of scene state; the runtime gives " +
                                                kib(P2E_ARENA_BYTES) + ".", cookedScene.path});
        report.scenes.push_back(use);
    }
    std::stable_sort(out.begin(), out.end(), [](const Diagnostic& a, const Diagnostic& b) { return a.severity > b.severity; });
    return report;
}

std::optional<ElfFootprint> elfFootprint(const std::string& bytes)
{
    const auto read = [&](std::size_t at, unsigned width) {
        std::uint32_t v = 0;
        for (unsigned i = 0; i < width; i++) v |= std::uint32_t(static_cast<unsigned char>(bytes[at + i])) << (8 * i);
        return v;
    };
    // 32-bit, little endian, MIPS.
    if (bytes.size() < 52 || bytes.compare(0, 6, "\x7f" "ELF\x01\x01", 6) != 0 || read(18, 2) != 8) return std::nullopt;
    const std::size_t offset = read(32, 4), stride = read(46, 2), count = read(48, 2);
    if (stride < 40 || !count || offset > bytes.size() || count > (bytes.size() - offset) / stride) return std::nullopt;
    ElfFootprint out;
    for (std::size_t i = 0; i < count; i++) {
        const std::size_t at = offset + i * stride;
        const std::uint32_t type = read(at + 4, 4), flags = read(at + 8, 4), size = read(at + 20, 4);
        if (!(flags & 2)) continue;          // not loaded
        if (type == 8) out.bss += size;      // NOBITS
        else if (flags & 4) out.text += size; // executable
        else out.data += size;
    }
    return out;
}

std::vector<EeEntry> eeLayout(const std::optional<ElfFootprint>& elf)
{
    std::vector<EeEntry> out{{"Kernel", kKernelBytes, "fixed by the console"}};
    if (elf) {
        out.push_back({"Program code", elf->text, "read from the built ELF"});
        out.push_back({"Initialised data", elf->data, "read from the built ELF"});
        out.push_back({"Static buffers (PAK 9 MiB, scene arena 512 KiB, DMA)", elf->bss, "read from the built ELF"});
    } else {
        out.push_back({"GAME.PAK buffer", P2E_MAX_PAK_BYTES, "fixed capacity"});
        out.push_back({"Scene arena", P2E_ARENA_BYTES, "fixed capacity"});
    }
    out.push_back({"Heap reserve", kHeapReserve, "fixed capacity"});
    out.push_back({"Main stack", kStackBytes, "fixed capacity"});
    std::size_t used = 0;
    for (const auto& e : out) used += e.bytes;
    out.push_back({elf ? "Free" : "Code, DMA buffers and free (build to separate)", used < kEeBytes ? kEeBytes - used : 0, "remainder"});
    return out;
}

std::optional<Diagnostic> checkEeReserve(const BudgetProfile& profile, const ElfFootprint& elf)
{
    const std::size_t free = eeLayout(elf).back().bytes, wanted = std::size_t(profile.eeReserveKiB) * 1024;
    if (free >= wanted) return std::nullopt;
    return Diagnostic{Severity::Warning, "The built program leaves " + kib(free) + " of EE memory free, under the reserve of " + kib(wanted) + "."};
}

std::vector<Diagnostic> checkMeasured(const BudgetProfile& profile, const Capture& capture, const CookResult& cooked)
{
    struct Worst {
        std::uint64_t late = 0, work = 0, seconds = 0;
    };
    std::map<std::uint64_t, Worst> scenes;
    for (const Fields& s : capture.perf) {
        Worst& w = scenes[s.get("scene").value_or(0)];
        w.late += s.get("late").value_or(0);
        w.work = std::max(w.work, s.get("work_p95_us").value_or(0));
        w.seconds++;
    }
    const std::uint64_t frame = 1000000 / profile.targetFps;
    std::vector<Diagnostic> out;
    for (const auto& [entry, w] : scenes) {
        std::string path;
        for (const CookedScene& c : cooked.scenes)
            if (c.entry == entry) path = c.path;
        const std::string name = path.empty() ? "Scene " + std::to_string(entry) : path;
        const auto ms = [](std::uint64_t us) { return std::to_string(us / 1000) + "." + std::to_string(us / 100 % 10) + " ms"; };
        if (w.work > frame)
            out.push_back({Severity::Warning, "Measured, " + name + ": one frame in twenty needs " + ms(w.work) + " of EE work or more; " +
                                                  std::to_string(profile.targetFps) + " FPS allows " + ms(frame) + ".",
                           path});
        else if (w.late)
            out.push_back({Severity::Warning, "Measured, " + name + ": " + std::to_string(w.late) + " late frames in " +
                                                  std::to_string(w.seconds) + " seconds.",
                           path});
    }
    return out;
}

} // namespace p2e
