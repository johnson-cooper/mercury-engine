/* C13. Included by test_gameplay.cpp inside its namespace, for Run, Store and seal. */
using StoryJson = nlohmann::ordered_json;

static void storyCookerLimits(const p2e::Project& project, const p2e::Scene& scene, const StoryJson& original)
{
    const auto reject = [&](const StoryJson& source) {
        bool rejected = false;
        try { p2e::cook(project, scene, nullptr, {}, source.dump()); }
        catch (const std::exception& e) { rejected = std::string_view(e.what()).starts_with("data/game.p2data:"); }
        CHECK(rejected);
    };
    StoryJson source = original;
    const auto change = [&](const char* path, const StoryJson& value) {
        source = original;
        source[StoryJson::json_pointer(path)] = value;
        reject(source);
    };
    change("/items/0/id", 0);
    change("/items/0/id", original["quests"][0]["id"]);
    change("/items/0/name", original["items"][1]["name"]);
    change("/items/0/name", std::string(32, 'a'));
    change("/items/0/name", "not-identifier");
    change("/items/0/title", std::string(128, 'x'));
    change("/items/0/title", std::string("nul\0inside", 10));
    change("/items/0/max_count", 0);
    change("/items/0/max_count", 256);
    change("/items/0/slot", "head");
    change("/quests/0/stages", StoryJson::array());
    change("/quests/0/stages", std::vector<std::string>(9, "stage"));
    change("/dialogues/0/nodes", StoryJson::array());
    change("/dialogues/0/nodes", std::vector<StoryJson>(65, original["dialogues"][0]["nodes"][2]));
    change("/dialogues/0/nodes/0/effects", std::vector<StoryJson>(3, original["dialogues"][0]["nodes"][0]["effects"][0]));
    change("/dialogues/0/nodes/0/choices", std::vector<StoryJson>(5, original["dialogues"][0]["nodes"][0]["choices"][0]));
    change("/dialogues/0/nodes/0/choices/0/conditions", std::vector<StoryJson>(3, original["dialogues"][0]["nodes"][0]["choices"][0]["conditions"][0]));
    change("/dialogues/0/nodes/0/choices/1/effects", std::vector<StoryJson>(3, original["dialogues"][0]["nodes"][0]["choices"][1]["effects"][0]));
    change("/dialogues/0/nodes/0/next", -1);
    change("/dialogues/0/nodes/0/choices/1/next", 3);
    change("/dialogues/0/nodes/0/choices/1/effects/0/target", "0000000000000999");
    change("/dialogues/0/nodes/0/choices/1/effects/0/value", 9);
    change("/dialogues/0/nodes/0/choices/1/effects/1/target", "0000000000000999");
    change("/dialogues/0/nodes/0/choices/1/effects/1/value", 0);
    change("/dialogues/0/nodes/0/choices/1/conditions/1/target", P2E_VARS);
    change("/dialogues/0/nodes/0/effects/0/value", UINT64_MAX);
    change("/dialogues/0/nodes/0/effects/0/kind", "unrecognized");
    for (const auto& [field, max] : std::initializer_list<std::pair<const char*, unsigned>>{
             {"items", P2E_DATA_ITEMS}, {"quests", P2E_DATA_QUESTS}, {"dialogues", P2E_DATA_DIALOGUES}}) {
        change((std::string("/") + field).c_str(), std::vector<StoryJson>(max + 1, original[field][0]));
    }
    const auto fill = [&](unsigned dialogueCount, unsigned nodesPerDialogue, std::size_t textSize) {
        auto longNode = original["dialogues"][0]["nodes"][2];
        longNode["text"] = std::string(textSize, 'x');
        longNode["speaker"] = "";
        source["dialogues"] = StoryJson::array();
        for (unsigned i = 0; i < dialogueCount; ++i)
            source["dialogues"].push_back({{"id", i + 100u}, {"name", "talk_" + std::to_string(i)},
                {"nodes", std::vector<StoryJson>(nodesPerDialogue, longNode)}});
    };
    source = original;
    fill(9, 57, 0); // 513 short nodes
    reject(source);
    fill(5, 53, 127); // 265 strings of 128 bytes, plus other fields
    reject(source);
    bool badUtf8 = false;
    const std::string malformed = "{\"items\":[{\"title\":\"\xc0\xaf\"}]}";
    try { p2e::cook(project, scene, nullptr, {}, malformed); }
    catch (const std::exception& e) { badUtf8 = std::string_view(e.what()).starts_with("data/game.p2data:"); }
    CHECK(badUtf8);
}

static void storyPakMutations(const p2e::CookResult& cooked)
{
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.game_data.header) return;
    const auto* base = pak.data;
    const auto& d = pak.game_data;
    const auto reject = [&](const auto* field, auto value) {
        auto bytes = cooked.pak;
        const auto offset = reinterpret_cast<const std::uint8_t*>(field) - base;
        std::memcpy(bytes.data() + offset, &value, sizeof *field);
        const auto modified = aligned(bytes);
        P2ePak out{};
        CHECK(p2e_pak_open(&out, modified.data(), bytes.size()) != P2E_OK);
    };
    reject(&d.header->magic, std::uint32_t{0});
    reject(&d.header->items, std::uint16_t{P2E_DATA_ITEMS + 1});
    reject(&d.header->quests, std::uint16_t{P2E_DATA_QUESTS + 1});
    reject(&d.header->dialogues, std::uint16_t{P2E_DATA_DIALOGUES + 1});
    reject(&d.header->nodes, std::uint16_t{P2E_DATA_NODES + 1});
    reject(&d.header->string_bytes, std::uint16_t{P2E_DATA_STRINGS + 1});
    reject(&d.items[0].maximum, std::uint8_t{0});
    reject(&d.items[0].slot, std::uint8_t{4});
    reject(&d.items[0].title, std::uint16_t{1}); // inside a string
    reject(&d.items[0].description, d.header->string_bytes);
    reject(&d.items[1].key.hash, d.items[0].key.hash);
    reject(&d.quests[0].key.id, d.items[0].key.id);
    reject(&d.quests[0].stages, std::uint16_t{0});
    reject(&d.quests[0].stages, std::uint16_t{P2E_DATA_STAGES + 1});
    reject(&d.dialogues[0].nodes, std::uint16_t{0});
    reject(&d.dialogues[0].nodes, std::uint16_t{P2E_DATA_LOCAL_NODES + 1});
    reject(&d.dialogues[0].first_node, std::uint16_t{1});
    reject(&d.nodes[0].effect_count, std::uint8_t{3});
    reject(&d.nodes[0].choice_count, std::uint8_t{5});
    reject(&d.nodes[0].effects[0].target, std::uint16_t{P2E_VARS});
    reject(&d.nodes[0].next, std::uint16_t{3});
    reject(&d.nodes[0].choices[1].next, std::uint16_t{3});
    reject(&d.nodes[0].choices[1].condition_count, std::uint8_t{3});
    reject(&d.nodes[0].choices[1].effect_count, std::uint8_t{3});
    reject(&d.nodes[0].choices[1].effects[0].target, d.header->quests);
    reject(&d.nodes[0].choices[1].effects[1].target, d.header->items);
    reject(d.strings, std::uint8_t{0xff});
    reject(d.strings + d.header->string_bytes - 1, 'x');

    for (unsigned i = 0; i < pak.header->asset_count; ++i) {
        const auto& entry = pak.entries[i];
        if (entry.type == P2E_ASSET_DATA) {
            reject(&entry.size, entry.size - 1);
            reject(&entry.offset, pak.header->resident_size);
        }
        if (entry.type == P2E_ASSET_SCENE && i != pak.header->startup_scene)
            reject(&entry.type, std::uint32_t{P2E_ASSET_DATA});
    }
}

static void storySaveBounds(const p2e::Project& project, const p2e::Scene& scene, const StoryJson& original, Store& store)
{
    StoryJson source;
    for (unsigned i = 0; i < P2E_DATA_ITEMS; ++i) {
        auto item = original["items"][0];
        item["name"] = "item_" + std::to_string(i);
        item["id"] = i + 1;
        source["items"].push_back(std::move(item));
    }
    for (unsigned i = 0; i < P2E_DATA_QUESTS; ++i) {
        auto quest = original["quests"][0];
        quest["name"] = "quest_" + std::to_string(i);
        quest["id"] = i + 1000;
        source["quests"].push_back(std::move(quest));
    }
    auto run = Run(p2e::cook(project, scene, nullptr, {}, source.dump()));
    for (auto& held : run.game.inventory) held = 2;
    for (auto& stage : run.game.stages) stage = 255;
    run.game.equipped[2] = P2E_DATA_ITEMS;
    auto storage = store.storage();
    CHECK(p2e_save_slot(&storage, &run.world, 2) == P2E_SAVE_OK);
    auto& bytes = store.files["slot2a.sav"];
    CHECK(bytes.size() == 1868);
    bytes[4] = 2; // schema 2 accepts optional records
    const unsigned payload = 2048u - static_cast<unsigned>(bytes.size()) - 4;
    bytes.insert(bytes.end(), {7, 0, static_cast<std::uint8_t>(payload), static_cast<std::uint8_t>(payload >> 8)});
    bytes.resize(2048);
    bytes[24] = 224;
    bytes[25] = 7;
    seal(bytes);
    P2eGame restored{};
    std::uint32_t entry;
    CHECK(p2e_load_slot(&storage, &run.pak, 2, &restored, &entry) == P2E_SAVE_OK);
    CHECK(!std::memcmp(restored.inventory, run.game.inventory, sizeof restored.inventory));
    CHECK(!std::memcmp(restored.stages, run.game.stages, sizeof restored.stages));
    CHECK(restored.equipped[2] == P2E_DATA_ITEMS);
    bytes.push_back(0);
    CHECK(p2e_load_slot(&storage, &run.pak, 2, &restored, &entry) == P2E_SAVE_CORRUPT);
}

// The effects the fixture does not use, and a conversation without choices.
static void storyEffects(const p2e::Project& project, const p2e::Scene& scene, const StoryJson& original)
{
    auto source = original;
    const auto token = original["items"][1]["id"];
    source["dialogues"][0]["nodes"] = StoryJson::array({
        {{"speaker", ""}, {"text", "First"},
         {"effects", {{{"kind", "take"}, {"target", token}, {"value", 5}},
                      {{"kind", "add_var"}, {"target", 2}, {"value", INT32_MAX}}}},
         {"next", 1}},
        {{"speaker", ""}, {"text", "Second"},
         {"effects", {{{"kind", "give"}, {"target", token}, {"value", 255}},
                      {{"kind", "add_var"}, {"target", 3}, {"value", INT32_MIN}}}}},
    });
    auto run = Run(p2e::cook(project, scene, nullptr, {}, source.dump()));
    run.start(0);
    CHECK(p2e_world_bind(&run.world, dialogue_behaviours, dialogue_behaviour_count, &run.game) == 0);
    const auto keeper = p2e_hash("keeper"), held = p2e_hash("token");
    CHECK(!p2e_dialogue_close(&run.world) && !p2e_dialogue_advance(&run.world) && !p2e_dialogue_choose(&run.world, 0));
    CHECK(!p2e_dialogue_start(&run.world, 0, p2e_hash("nobody")) && !p2e_dialogue_start(&run.world, P2E_NONE, keeper));
    CHECK(p2e_item_give(&run.world, held, 3) == 3);
    p2e_set_var(&run.world, 2, 10);
    p2e_set_var(&run.world, 3, -10);
    CHECK(p2e_dialogue_start(&run.world, 0, keeper) && !p2e_dialogue_start(&run.world, 0, keeper));
    CHECK(p2e_item_count(&run.world, held) == 0 && p2e_var(&run.world, 2) == INT32_MAX);
    CHECK(p2e_dialogue_advance(&run.world));
    CHECK(p2e_item_count(&run.world, held) == 255 && p2e_var(&run.world, 3) == INT32_MIN);
    CHECK(p2e_dialogue_advance(&run.world) && !p2e_dialogue_open(&run.world));
    const P2eInput none{};
    p2e_world_update(&run.world, 1.0f / 60.0f, &none);
    CHECK(p2e_var(&run.world, 1) == 1); // the script counts p2e.dialogue_end
}

// Older saves, saves from before data changed, and damaged records.
static void storySaveRecords(const p2e::Project& project, const p2e::Scene& scene, const StoryJson& original)
{
    Store store;
    auto storage = store.storage();
    auto run = Run(p2e::cook(project, scene));
    run.start(0);
    const auto lantern = p2e_hash("lantern"), quest = p2e_hash("find_road");
    P2eGame loaded{};
    std::uint32_t at = 0;
    const auto full = [&] {
        std::memset(loaded.inventory, 1, sizeof loaded.inventory);
        std::memset(loaded.stages, 1, sizeof loaded.stages);
        std::memset(loaded.equipped, 1, sizeof loaded.equipped);
    };
    const auto empty = [&] {
        const P2eGame none{};
        return !std::memcmp(loaded.inventory, none.inventory, sizeof none.inventory) &&
               !std::memcmp(loaded.stages, none.stages, sizeof none.stages) &&
               !std::memcmp(loaded.equipped, none.equipped, sizeof none.equipped);
    };

    // Schema 2 from before game data holds the variables only.
    auto bare = run.pak;
    bare.game_data = {};
    run.world.pak = &bare;
    run.game.var[4] = 44;
    CHECK(p2e_save_slot(&storage, &run.world, 0) == P2E_SAVE_OK && store.files["slot0a.sav"].size() == 292);
    run.world.pak = &run.pak;
    full();
    CHECK(p2e_load_slot(&storage, &run.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[4] == 44 && empty());

    P2eSaveFile legacy{};
    legacy.magic = P2E_SAVE_MAGIC;
    legacy.version = P2E_SAVE_VERSION;
    legacy.game_id = run.pak.header->game_id;
    legacy.sequence = 1;
    legacy.var_count = P2E_SAVE_V1_VARS;
    legacy.var[4] = 45;
    legacy.checksum = p2e_save_checksum(&legacy);
    auto& old = store.files["slot1a.sav"];
    old.resize(sizeof legacy);
    std::memcpy(old.data(), &legacy, sizeof legacy);
    full();
    CHECK(p2e_load_slot(&storage, &run.pak, 1, &loaded, &at) == P2E_SAVE_OK && loaded.var[4] == 45 && empty());

    CHECK(p2e_item_give(&run.world, lantern, 2) == 2 && p2e_item_give(&run.world, p2e_hash("token"), 1) == 1);
    CHECK(p2e_set_quest_stage(&run.world, quest, 2));
    CHECK(p2e_save_slot(&storage, &run.world, 2) == P2E_SAVE_OK);
    const auto saved = store.files["slot2a.sav"];

    // A smaller maximum clamps the count; a removed stage drops the quest.
    auto smaller = original;
    smaller["items"][0]["max_count"] = 1;
    smaller["quests"][0]["stages"] = {"Only one"};
    smaller["dialogues"] = StoryJson::array();
    auto changed = Run(p2e::cook(project, scene, nullptr, {}, smaller.dump()));
    CHECK(p2e_load_slot(&storage, &changed.pak, 2, &loaded, &at) == P2E_SAVE_OK);
    CHECK(loaded.inventory[0] == 1 && loaded.inventory[1] == 1 && loaded.stages[0] == 0);

    // Header 32, variables 260, then items (4 + 2 * 10) and quests (4 + 9).
    CHECK(saved.size() == 329);
    const auto damaged = [&](std::size_t offset, std::uint8_t value) {
        auto bytes = saved;
        bytes[offset] = value;
        seal(bytes);
        store.files["slot2a.sav"] = bytes;
        return p2e_load_slot(&storage, &run.pak, 2, &loaded, &at) == P2E_SAVE_CORRUPT;
    };
    CHECK(damaged(304, 0));                                 // item count zero
    CHECK(damaged(305, 2));                                 // equipped flag
    CHECK(damaged(306, saved[296]));                        // the same item twice
    CHECK(damaged(328, 9));                                 // quest stage
    CHECK(damaged(294, static_cast<std::uint8_t>(saved[294] - 1))); // record length
}

static void storyTests()
{
    const fs::path fixture = fs::path(P2E_FIXTURE_DIR) / "dialogue";
    const auto project = p2e::loadProject(fixture / "project/project.p2proj");
    const auto scene = p2e::loadScene(project);
    const auto source = StoryJson::parse(p2e::readFile(project.root / "data/game.p2data"));
    const auto gamePak = p2e::cook(project, scene);
    const auto golden = p2e::readFile(fixture / "GAME14.PAK");
    CHECK(golden.size() == gamePak.pak.size() && !std::memcmp(golden.data(), gamePak.pak.data(), golden.size()));
    storyCookerLimits(project, scene, source);
    storyPakMutations(gamePak);
    Store store;
    auto storage = store.storage();
    auto run = Run(gamePak);
    const auto start = [&](std::uint32_t entry) {
        run.start(entry);
        CHECK(p2e_world_bind(&run.world, dialogue_behaviours, dialogue_behaviour_count, &run.game) == 0);
    };

    start(0);
    const auto lantern = p2e_hash("lantern"), token = p2e_hash("token"), quest = p2e_hash("find_road");
    std::uint32_t equipped = 0;
    CHECK(p2e_item_lookup(&run.world, token) != P2E_NONE && p2e_item_lookup(&run.world, 0) == P2E_NONE);
    CHECK(p2e_item_give(&run.world, lantern, UINT32_MAX) == 2 && p2e_item_give(&run.world, lantern, 1) == 0);
    CHECK(p2e_equip(&run.world, lantern) && p2e_equipped(&run.world, P2E_SLOT_ACCESSORY, &equipped) && equipped == lantern);
    CHECK(p2e_item_take(&run.world, lantern, 1) == 1 && p2e_equipped(&run.world, P2E_SLOT_ACCESSORY, &equipped));
    CHECK(p2e_item_take(&run.world, lantern, UINT32_MAX) == 1 && !p2e_equipped(&run.world, P2E_SLOT_ACCESSORY, &equipped));
    CHECK(p2e_item_give(&run.world, 0, 5) == 0 && p2e_item_take(&run.world, 0, 1) == 0);
    CHECK(!p2e_set_quest_stage(&run.world, quest, 3) && p2e_set_quest_stage(&run.world, quest, 2));
    CHECK(p2e_quest_stage(&run.world, quest) == 2 && p2e_quest_stage(&run.world, 0) == P2E_NONE);
    CHECK(p2e_item_give(&run.world, token, 255) == 255);
    CHECK(p2e_dialogue_start(&run.world, 0, p2e_hash("keeper")) && p2e_dialogue_choices(&run.world) == 2);
    CHECK(!p2e_dialogue_choose(&run.world, 2) && !p2e_dialogue_advance(&run.world));
    CHECK(gamePak.scenes.size() == 2);
    run.start(gamePak.scenes.back().entry);
    CHECK(!p2e_dialogue_open(&run.world) && p2e_item_count(&run.world, token) == 255 && p2e_quest_stage(&run.world, quest) == 2);
    run.game = {};
    start(0);
    unsigned restarts = 0;
    for (unsigned step = 0; step < DIALOGUE_REPLAY_STEPS; ++step) {
        const auto input = dialogue_input(step);
        p2e_world_update(&run.world, 1.0f / 60.0f, &input);
        p2e_save_service(&run.world, &storage);
        if (run.world.next_scene != P2E_NONE) {
            start(run.world.next_scene);
            ++restarts;
        }
        if (step == 4) CHECK(p2e_dialogue_open(&run.world) && p2e_dialogue_choices(&run.world) == 2);
        if (step == 65) CHECK(p2e_dialogue_choices(&run.world) == 1 && p2e_item_count(&run.world, lantern) == 1);
        if (step == 85) CHECK(!p2e_item_count(&run.world, lantern) && p2e_quest_stage(&run.world, quest) == 0);
    }
    char result[160];
    CHECK(restarts == 2 && dialogue_result(&run.world, result, sizeof result));
    CHECK(std::string(result) == p2e::readFile(fixture / "expected.txt").substr(0, std::strlen(result)));
    std::printf("P2E dialogue result %s\n", result);

    // Reordering preserves ID-based equipment and removing definitions drops them.
    auto revised = source;
    std::swap(revised["items"][0], revised["items"][1]);
    auto changed = Run(p2e::cook(project, scene, nullptr, {}, revised.dump()));
    std::uint32_t at = P2E_NONE;
    CHECK(p2e_load_slot(&storage, &changed.pak, 0, &changed.game, &at) == P2E_SAVE_OK);
    CHECK(p2e_item_count(&changed.world, lantern) == 1 && p2e_equipped(&changed.world, P2E_SLOT_ACCESSORY, &equipped) && equipped == lantern);
    revised["items"].erase(1);
    revised["quests"].clear();
    revised["dialogues"].clear();
    auto removed = Run(p2e::cook(project, scene, nullptr, {}, revised.dump()));
    CHECK(p2e_load_slot(&storage, &removed.pak, 0, &removed.game, &at) == P2E_SAVE_OK);
    CHECK(!p2e_item_count(&removed.world, lantern) && p2e_quest_stage(&removed.world, quest) == P2E_NONE && removed.game.var[0] == 11);
    storySaveBounds(project, scene, source, store);
    storyEffects(project, scene, source);
    storySaveRecords(project, scene, source);
}
