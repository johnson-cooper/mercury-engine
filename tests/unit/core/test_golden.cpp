// The golden project (tests/fixtures): it must keep loading, keep everything it
// says through a load and save, and cook to what the golden PAK holds.
#include <cstring>
#include <set>
#include <string>

#include <nlohmann/json.hpp>

#include "areas.hpp"
#include "harness.hpp"

namespace {

using json = nlohmann::json;

// Is every key and value of `was` still in `now`? Later versions may add keys.
bool kept(const json& was, const json& now, const std::string& at)
{
    const auto lost = [&](const std::string& where) {
        std::printf("  lost or changed: %s\n", where.c_str());
        return false;
    };
    if (was.is_object()) {
        if (!now.is_object()) return lost(at);
        bool all = true;
        for (const auto& [key, value] : was.items())
            all &= now.contains(key) ? kept(value, now.at(key), at + "/" + key) : lost(at + "/" + key);
        return all;
    }
    if (was.is_array()) {
        if (!now.is_array() || now.size() != was.size()) return lost(at);
        bool all = true;
        for (std::size_t i = 0; i < was.size(); i++) all &= kept(was[i], now[i], at + "/" + std::to_string(i));
        return all;
    }
    if (was.is_number() && now.is_number()) // the engine holds floats
        return static_cast<float>(was.get<double>()) == static_cast<float>(now.get<double>()) || lost(at);
    return was == now || lost(at);
}

void malformed(const std::vector<std::uint8_t>& bytes, const P2ePak& good)
{
    const auto scene = good.header->startup_scene;
    const auto* s = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&good, scene));
    const auto base = good.entries[scene].offset;
    const auto ids = s->section[P2E_SEC_ENTITY_ID], order = s->section[P2E_SEC_ENTITY_ORDER];
    const auto descriptor = [&](int section) {
        return base + offsetof(P2eSceneHeader, section) + section * sizeof(P2eSection);
    };
    const auto reject = [&](std::size_t offset, const auto& replacement) {
        auto data = aligned(bytes);
        std::memcpy(reinterpret_cast<std::uint8_t*>(data.data()) + offset, &replacement, sizeof replacement);
        P2ePak bad{};
        CHECK(p2e_pak_open(&bad, data.data(), good.header->resident_size) == P2E_ERR_FORMAT);
        CHECK(p2e_pak_open(&bad, data.data(), bytes.size()) == P2E_ERR_FORMAT);
    };
    for (std::uint32_t i = 0; i < good.header->asset_count; ++i)
        reject(good.header->entry_offset + i * sizeof(P2ePakEntry) + offsetof(P2ePakEntry, size), 0u);
    reject(offsetof(P2ePakHeader, reserved), 1u);
    reject(offsetof(P2ePakHeader, required_modules), 1u << 4); // save is not a content requirement
    reject(offsetof(P2ePakHeader, required_modules), 1u << 31);
    reject(offsetof(P2ePakHeader, required_modules), P2E_MODULE_MUSIC_STREAM);
    for (auto omitted : {P2E_MODULE_2D, P2E_MODULE_3D, P2E_MODULE_AUDIO})
        reject(offsetof(P2ePakHeader, required_modules), good.header->required_modules & ~omitted);
    reject(descriptor(P2E_SEC_ENTITY_ID), ids.count - 1);
    reject(descriptor(P2E_SEC_ENTITY_ORDER), order.count - 1);
    reject(descriptor(P2E_SEC_ENTITY_ID), P2eSection{ids.count, ids.offset + 4}); // misaligned uint64_t
    reject(descriptor(P2E_SEC_ENTITY_ORDER), P2eSection{order.count, order.offset + 4}); // past the blob
    reject(base + order.offset, static_cast<std::uint16_t>(ids.count));
    std::uint16_t first[2];
    std::memcpy(first, bytes.data() + base + order.offset, sizeof first);
    reject(base + order.offset, first[1]); // duplicate dense index
    std::swap(first[0], first[1]);
    reject(base + order.offset, first); // complete permutation, wrong order
    reject(base + ids.offset + first[1] * sizeof(std::uint64_t), std::uint64_t{0}); // lowest ID
    reject(base + ids.offset, p2e_pak_entity_id(&good, scene, 1)); // duplicate ID
}

} // namespace

void goldenTests(const fs::path& dir)
{
    const fs::path golden = fs::path(P2E_FIXTURE_DIR) / "golden";
    // A copy, so that nothing can write into the source tree.
    fs::copy(golden / "project", dir / "project", fs::copy_options::recursive);
    const fs::path root = dir / "project";

    const p2e::Project project = p2e::loadProject(root / "project.p2proj");
    CHECK(project.formatVersion == 2 && project.name == "Golden Fixture" && project.gameId == "golden-fixture-v2");
    CHECK(project.startupScene == "scenes/yard.p2scene" && project.sceneFiles().size() == 2);
    CHECK(project.budget.name == "custom" && project.budget.targetFps == 30 && project.budget.eeReserveKiB == 3072);
    CHECK(project.assets.size() == 5 + 8);
    CHECK(project.findAssetByName("tiles.tga") && project.findAssetByName("tiles.tga")->format == p2e::TextureFormat::Indexed4);
    CHECK(project.findAssetByName("hero.png") && project.findAssetByName("hero.png")->format == p2e::TextureFormat::Auto);

    std::set<std::string> components;
    for (const char* file : {"scenes/yard.p2scene", "scenes/hall.p2scene", "prefabs/pickup.p2prefab"}) {
        const json was = json::parse(p2e::readFile(root / file));
        const p2e::Scene scene = std::strstr(file, "prefabs/") ? p2e::loadPrefab(project, file) : p2e::loadScene(project, file);
        CHECK(kept(was, json::parse(p2e::sceneToJson(scene)), file));
        for (const auto& e : was.at("entities"))
            for (const auto& [key, value] : e.at("components").items()) components.insert(key);
    }
    CHECK(components.size() == 18); // every component type appears
    p2e::saveProject(project);      // the copy
    {
        // A format-2 project is saved as the current one, with every feature it had:
        // all but the network, which is chosen.
        json was = json::parse(p2e::readFile(golden / "project" / "project.p2proj"));
        const json now = json::parse(p2e::readFile(root / "project.p2proj"));
        was.erase("version");
        CHECK(kept(was, now, "project.p2proj"));
        CHECK(now.at("version") == p2e::kProjectVersion && now.at("features").size() == std::size(p2e::kFeatures) - 1);
        for (const auto& name : now.at("features")) CHECK(name != "network");
    }

    p2e::Scene yard = p2e::loadScene(project);
    CHECK(p2e::updateInstances(yard, p2e::loadPrefab(project, "prefabs/pickup.p2prefab"), "prefabs/pickup.p2prefab") == 1);

    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
    CHECK(cooked.blockers.empty() && cooked.warnings.empty() && cooked.scenes.size() == 2);
    CHECK(cooked.behaviours ==
          (std::set<std::string>{"golden_bob", "golden_counter", "golden_gun", "golden_shot", "golden_zone"}));

    // Not byte for byte: baked light and bounds are floating point. The shape must match.
    const std::string bytes = p2e::readFile(golden / "GAME14.PAK");
    const std::vector<std::uint8_t> pakBytes(bytes.begin(), bytes.end());
    const auto held = aligned(pakBytes), fresh = aligned(cooked.pak);
    P2ePak a{}, b{};
    CHECK(p2e_pak_open(&a, held.data(), pakBytes.size()) == P2E_OK);
    CHECK(p2e_pak_open(&b, fresh.data(), cooked.pak.size()) == P2E_OK);
    if (!a.header || !b.header) return;
    malformed(pakBytes, a);
    CHECK(a.header->required_modules == (P2E_MODULE_2D | P2E_MODULE_3D | P2E_MODULE_AUDIO));
    CHECK(b.header->required_modules == a.header->required_modules);
    CHECK(p2e_pak_supported(&b, P2E_MODULE_MASK));
    CHECK(p2e_pak_supported(&b, P2E_MODULE_MASK & ~P2E_MODULE_MUSIC_STREAM));
    for (auto missing : {P2E_MODULE_2D, P2E_MODULE_3D, P2E_MODULE_AUDIO})
        CHECK(!p2e_pak_supported(&b, P2E_MODULE_MASK & ~missing));
    for (auto invalid : {P2E_NONE, a.header->asset_count, a.header->startup_scene + 1u}) {
        CHECK(p2e_pak_entity_id(&a, invalid, 0) == 0);
        CHECK(p2e_pak_entity_index(&a, invalid, 1) == P2E_NONE);
    }
    CHECK(a.header->game_id == b.header->game_id && !std::strcmp(a.header->title, b.header->title));
    CHECK(a.header->startup_scene == b.header->startup_scene && a.header->asset_count == b.header->asset_count);
    if (a.header->asset_count != b.header->asset_count) return;
    for (std::uint32_t i = 0; i < a.header->asset_count; i++) {
        CHECK(a.entries[i].type == b.entries[i].type && a.entries[i].asset_id == b.entries[i].asset_id);
        if (a.entries[i].type != P2E_ASSET_SCENE) continue;
        const auto* x = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&a, i));
        const auto* y = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&b, i));
        for (int s = 0; s < P2E_SEC_COUNT; s++) CHECK(x->section[s].count == y->section[s].count);
        const auto count = x->section[P2E_SEC_ENTITY].count;
        CHECK(!p2e_pak_entity_id(&a, i, count) && !p2e_pak_entity_id(&a, i, P2E_NONE));
        CHECK(p2e_pak_entity_index(&a, i, 0) == P2E_NONE);
        CHECK(p2e_pak_entity_index(&a, i, 1) == P2E_NONE);
        CHECK(p2e_pak_entity_index(&a, i, UINT64_MAX) == P2E_NONE);
        for (std::uint32_t j = 0; j < count; ++j) {
            const auto id = p2e_pak_entity_id(&a, i, j);
            CHECK(id && p2e_pak_entity_id(&b, i, j) == id);
            CHECK(p2e_pak_entity_index(&a, i, id) == j && p2e_pak_entity_index(&b, i, id) == j);
        }
    }
}
