#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>

#include "areas.hpp"
#include "harness.hpp"
#include "p2e/utf8.h"
#include "../../../editor/viewport/texture_slots.hpp"
#include "budget.hpp"

namespace {

struct DrawList {
    std::vector<P2eQuad> quads;
    std::uint32_t texture = P2E_NONE;
    float bounds[4]{};
    bool hasBounds = false;
    std::vector<std::array<std::uint8_t, 4>> colors;
};

constexpr uint8_t highlight[4] = {17, 63, 123, 210};

const P2eText* sceneText(const P2ePak& pak, std::uint32_t entry);

DrawList drawText(const P2ePak& pak, bool focus = false, bool story = false)
{
    const auto scene = pak.header->startup_scene;
    std::vector<Block> arena(p2e_world_memory(&pak, scene) / sizeof(Block) + 1);
    P2eWorld world{};
    if (p2e_world_init(&world, &pak, scene, arena.data(), arena.size() * sizeof(Block)) != P2E_OK) {
        CHECK(false);
        return {};
    }
    P2eGame game{};
    p2e_world_bind(&world, nullptr, 0, &game);
    world.collected = 2;
    world.collectibles = 3;
    game.var[1] = -42;
    if (story) {
        CHECK(p2e_item_give(&world, p2e_hash("light"), 2) == 2);
        CHECK(p2e_set_quest_stage(&world, p2e_hash("road"), 1));
        CHECK(p2e_dialogue_start(&world, 0, p2e_hash("talk")));
    }
    if (focus) {
        CHECK(p2e_menu_update(&world, p2e_hash("item"), highlight) == P2E_NONE);
        CHECK(p2e_focused(&world) == sceneText(pak, scene)->entity);
    }
    DrawList list;
    list.hasBounds = p2e_text_ink_bounds(&world, sceneText(pak, scene), list.bounds) != 0;
    P2eRenderer renderer{};
    renderer.ctx = &list;
    renderer.draw_quads = [](void* ctx, uint32_t texture, const P2eQuad* q, uint32_t n, const uint8_t* color) {
        auto& list = *static_cast<DrawList*>(ctx);
        list.texture = texture;
        list.quads.insert(list.quads.end(), q, q + n);
        list.colors.push_back({color[0], color[1], color[2], color[3]});
    };
    p2e_world_draw(&world, &renderer);
    return list;
}

void menuCases(const p2e::Project& project)
{
    p2e::Scene scene;
    const auto item = [&](float x, float y, bool enabled = true) {
        p2e::Entity e;
        e.id = p2e::newId();
        e.name = "Item " + std::to_string(scene.entities.size());
        e.tag = "item";
        e.enabled = enabled;
        e.transform2d.emplace().position = {x, y};
        scene.entities.push_back(e);
    };
    item(100, 100);
    item(100, 140);
    item(110, 60);
    item(90, 60);
    item(90, 60);
    item(60, 100);
    item(140, 100);
    item(100, 20, false);
    for (unsigned i = 8; i <= P2E_MENU_ITEMS; ++i) item(300, 200);
    item(10, 10); // enabled, but past the item bound
    const auto cooked = p2e::cook(project, scene);
    const auto data = aligned(cooked.pak);
    P2ePak pak{};
    if (p2e_pak_open(&pak, data.data(), cooked.pak.size()) != P2E_OK) {
        CHECK(false);
        return;
    }
    const auto entry = pak.header->startup_scene;
    std::vector<Block> arena(p2e_world_memory(&pak, entry) / sizeof(Block) + 1);
    P2eWorld world{};
    const auto restart = [&] {
        CHECK(p2e_world_init(&world, &pak, entry, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);
        CHECK(p2e_focused(&world) == P2E_NONE);
    };
    const auto trace = [&] {
        restart();
        std::vector<std::uint32_t> result;
        const auto step = [&](std::uint32_t pad, std::uint32_t want, std::uint32_t activation = P2E_NONE) {
            world.input.buttons = pad;
            world.event_count = 0;
            const auto selected = p2e_menu_update(&world, p2e_hash("item"), highlight);
            world.previous_buttons = pad;
            const auto focus = p2e_focused(&world);
            CHECK(focus == want && selected == activation);
            CHECK(world.event_count == (activation == P2E_NONE ? 0u : 1u));
            if (activation != P2E_NONE) {
                CHECK(world.events[0].target == activation && world.events[0].name == P2E_EVENT_ACTIVATE);
                CHECK(world.events[0].value == 0);
            }
            result.insert(result.end(), {focus, selected, world.event_count});
        };
        step(0, 3); // highest, then leftmost, then smallest index
        step(P2E_PAD_DOWN | P2E_PAD_CROSS, 0); // directional move suppresses activation
        step(P2E_PAD_DOWN, 0); // held direction has no repeat
        step(P2E_PAD_UP, 2); // equal weighted distances
        step(P2E_PAD_DOWN, 0);
        step(P2E_PAD_LEFT, 5);
        step(P2E_PAD_RIGHT, 0);
        step(P2E_PAD_DOWN, 1);
        step(0, 1);
        step(P2E_PAD_DOWN, 8);
        step(0, 8);
        step(P2E_PAD_DOWN, 2); // farthest opposite row, tied by index
        step(P2E_PAD_CROSS, 2, 2);
        step(P2E_PAD_CROSS, 2);
        p2e_activate(&world, 7);
        step(0, 2);
        step(P2E_PAD_UP, 7); // newly enabled item joins navigation
        p2e_despawn(&world, 7);
        CHECK(p2e_focused(&world) == P2E_NONE);
        step(0, 3);
        CHECK(p2e_menu_update(&world, p2e_hash("missing"), highlight) == P2E_NONE);
        CHECK(p2e_focused(&world) == P2E_NONE);
        return result;
    };
    const auto first = trace();
    CHECK(first == trace());
}

const P2eText* sceneText(const P2ePak& pak, std::uint32_t entry)
{
    const auto* scene = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, entry));
    return reinterpret_cast<const P2eText*>(reinterpret_cast<const std::uint8_t*>(scene) +
                                           scene->section[P2E_SEC_TEXT].offset);
}

void identical(const P2eQuad& a, const P2eQuad& b)
{
    CHECK(a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1);
    CHECK(a.u0 == b.u0 && a.v0 == b.v0 && a.u1 == b.u1 && a.v1 == b.v1);
}

void checkHighlight(const P2ePak& pak, const DrawList& plain)
{
    const auto focused = drawText(pak, true);
    const auto* text = sceneText(pak, pak.header->startup_scene);
    const std::array<uint8_t, 4> authoredColor{text->color[0], text->color[1], text->color[2], text->color[3]};
    const std::array<uint8_t, 4> focusColor{highlight[0], highlight[1], highlight[2], highlight[3]};
    CHECK(!plain.colors.empty() && !focused.colors.empty());
    for (const auto& color : plain.colors) CHECK(color == authoredColor);
    for (const auto& color : focused.colors) CHECK(color == focusColor);
    CHECK(focused.texture == plain.texture && focused.quads.size() == plain.quads.size());
    for (std::size_t i = 0; i < std::min(plain.quads.size(), focused.quads.size()); ++i)
        identical(plain.quads[i], focused.quads[i]);
}

void utf8Cases()
{
    for (const std::string bad : {"\xE0\x80\xAF", "\xF0\x80\x80\xAF", "\xED\xA0\x80",
                                  "\xE2\x41\xAC", "\xF4\x90\x80\x80"}) {
        const char* cursor = bad.data();
        CHECK(p2e_utf8_next(&cursor, bad.data() + bad.size()) == P2E_UTF8_INVALID);
        CHECK(cursor == bad.data() + 1);
    }
    const std::string valid = "\xF0\x90\x80\x80";
    const char* cursor = valid.data();
    CHECK(p2e_utf8_next(&cursor, valid.data() + valid.size() - 1) == P2E_UTF8_INVALID);
    CHECK(cursor == valid.data() + 1);
    cursor = valid.data();
    CHECK(p2e_utf8_next(&cursor, valid.data() + valid.size()) == 0x10000u);
    CHECK(cursor == valid.data() + valid.size());
}

void sceneGroups(const p2e::Project& project, const p2e::Scene& first)
{
    auto linked = first, second = first;
    linked.entities.front().trigger.emplace().kind = p2e::TriggerKind::Goal;
    linked.entities.front().trigger->scene = "scenes/second.p2scene";
    second.entities.front().text->text = "Q";
    p2e::saveScene(project, second, linked.entities.front().trigger->scene);
    const auto cooked = p2e::cook(project, linked);
    const auto data = aligned(cooked.pak);
    P2ePak pak{};
    if (p2e_pak_open(&pak, data.data(), cooked.pak.size()) != P2E_OK || cooked.scenes.size() != 2) {
        CHECK(false);
        return;
    }
    const auto a = cooked.scenes[0].entry, b = cooked.scenes[1].entry;
    const auto* at = sceneText(pak, a);
    const auto af = at->texture, bf = sceneText(pak, b)->texture;
    const auto aa = static_cast<const P2eFontHeader*>(p2e_pak_blob(&pak, af))->atlas;
    const auto ba = static_cast<const P2eFontHeader*>(p2e_pak_blob(&pak, bf))->atlas;
    CHECK(af != bf && aa != ba && pak.entries[aa].asset_id == pak.entries[ba].asset_id);
    CHECK(pak.entries[aa].size != pak.entries[ba].size);
    p2e::TextureSlots cache;
    cache.slots.resize(pak.header->asset_count);
    cache.slots[aa] = {pak.entries[aa].asset_id, 99, 13};
    cache.slots[ba] = {pak.entries[ba].asset_id, 98, 17};
    CHECK(cache.forEntry(aa) == 13 && cache.forEntry(ba) == 17);
    cache.slots[ba].handle = 23;
    CHECK(cache.forEntry(aa) == 13 && cache.forEntry(ba) == 23);
    CHECK(cache.forEntry(P2E_NONE) == 0);
    const auto budget = p2e::analyzeBudget(project, cooked);
    CHECK(budget.textures.size() == 2);
    for (const auto& atlas : budget.textures) CHECK(!atlas.imported);

    const auto sceneOffset = pak.entries[a].offset;
    const auto* scene = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, a));
    const auto reject = [&](const auto& mutate, bool residentRejected) {
        auto copy = aligned(cooked.pak);
        auto* bytes = reinterpret_cast<std::uint8_t*>(copy.data());
        auto* entries = reinterpret_cast<P2ePakEntry*>(bytes + pak.header->entry_offset);
        mutate(bytes, entries);
        P2ePak bad{};
        CHECK(p2e_pak_open(&bad, bytes, cooked.pak.size()) == P2E_ERR_FORMAT);
        const auto result = p2e_pak_open(&bad, bytes, pak.header->resident_size);
        CHECK(result == (residentRejected ? P2E_ERR_FORMAT : P2E_OK));
        if (!residentRejected && result == P2E_OK)
            CHECK(p2e_pak_load_group(&bad, a, bytes + scene->group_offset) == P2E_ERR_FORMAT);
    };
    reject([&](auto* bytes, auto*) {
        auto* text = reinterpret_cast<P2eText*>(bytes + sceneOffset + scene->section[P2E_SEC_TEXT].offset);
        text->texture = bf;
    }, true);
    reject([&](auto* bytes, auto* entries) {
        // The glyph records fit the target atlas. Only group ownership is wrong.
        std::memcpy(bytes + entries[af].offset, bytes + entries[bf].offset, entries[bf].size);
        entries[af].size = entries[bf].size;
    }, false);
    {
        // Move a valid indexed atlas into extra resident space without changing
        // the grouping or the glyph rectangles of its referencing font.
        const auto resident = pak.header->resident_size;
        const auto added = (pak.entries[ba].size + P2E_STREAM_ALIGN - 1u) & ~(P2E_STREAM_ALIGN - 1u);
        auto altered = cooked.pak;
        altered.insert(altered.begin() + resident, added, 0);
        auto copy = aligned(altered);
        auto* bytes = reinterpret_cast<std::uint8_t*>(copy.data());
        auto* header = reinterpret_cast<P2ePakHeader*>(bytes);
        auto* entries = reinterpret_cast<P2ePakEntry*>(bytes + header->entry_offset);
        header->resident_size += added;
        header->total_size += added;
        for (std::uint32_t n = 0; n < header->asset_count; ++n) {
            if (entries[n].type == P2E_ASSET_SCENE)
                reinterpret_cast<P2eSceneHeader*>(bytes + entries[n].offset)->group_offset += added;
            if (entries[n].offset >= resident) entries[n].offset += added;
        }
        std::memcpy(bytes + resident, bytes + entries[ba].offset, entries[ba].size);
        entries[aa].offset = resident;
        entries[aa].size = entries[ba].size;
        std::memcpy(bytes + entries[af].offset, bytes + entries[bf].offset, entries[bf].size);
        entries[af].size = entries[bf].size;
        reinterpret_cast<P2eFontHeader*>(bytes + entries[af].offset)->atlas = aa;
        P2ePak bad{};
        CHECK(p2e_pak_open(&bad, bytes, altered.size()) == P2E_ERR_FORMAT);
        CHECK(p2e_pak_open(&bad, bytes, header->resident_size) == P2E_OK);
        CHECK(p2e_pak_load_group(&bad, a, bytes + scene->group_offset + added) == P2E_ERR_FORMAT);
    }
    {
        auto copy = aligned(cooked.pak);
        auto* bytes = reinterpret_cast<std::uint8_t*>(copy.data());
        auto* changed = reinterpret_cast<P2eSceneHeader*>(bytes + sceneOffset);
        changed->section[P2E_SEC_TEXT].count = 0;
        changed->section[P2E_SEC_DRAW].count = 0;
        changed->group_size = 0;
        P2ePak bad{};
        CHECK(p2e_pak_open(&bad, bytes, pak.header->resident_size) == P2E_OK);
        CHECK(p2e_pak_open(&bad, bytes, cooked.pak.size()) == P2E_ERR_FORMAT);
    }
}

std::uint32_t be(const std::string& bytes, std::size_t offset, std::size_t length)
{
    std::uint32_t result = 0;
    for (std::size_t i = 0; i < length; ++i) result = result * 256 + static_cast<unsigned char>(bytes[offset + i]);
    return result;
}

void storeBe(std::string& bytes, std::size_t offset, std::size_t length, std::uint32_t value)
{
    for (std::size_t i = length; i != 0; --i, value >>= 8) bytes[offset + i - 1] = static_cast<char>(value & 255);
}

void damagedFonts(const fs::path& path, const auto& error)
{
    const std::string original = p2e::readFile(path);
    const auto directory = [&](const char* tag) {
        for (unsigned i = 0; i < be(original, 4, 2); ++i) {
            const std::size_t record = 12u + i * 16u;
            if (original.compare(record, 4, tag) == 0) return record;
        }
        throw std::runtime_error("Fixture is missing a required font table");
    };
    const auto offset = [&](const char* tag) { return be(original, directory(tag) + 8, 4); };
    const auto tryFont = [&](const auto& change, const char* reason) {
        std::string damaged = original;
        change(damaged);
        p2e::writeFileAtomic(path, damaged);
        error(reason);
    };
    tryFont([&](auto& bytes) { storeBe(bytes, directory("glyf") + 8, 4, UINT32_MAX); }, "table glyf");
    tryFont([&](auto& bytes) { storeBe(bytes, offset("cmap") + 8, 4, 0x40000000); }, "cmap subtable offset");
    const std::size_t step = be(original, offset("head") + 50, 2) ? 4u : 2u;
    const auto loca = offset("loca");
    tryFont([&](auto& bytes) { storeBe(bytes, loca + step, step, UINT32_MAX); }, "loca glyph offsets");
    tryFont([&](auto& bytes) {
        const auto first = be(original, loca + step, step);
        CHECK(first > 0);
        storeBe(bytes, loca + step * 2, step, first - 1);
    }, "loca glyph offsets");
    const auto hmtx = directory("hmtx");
    tryFont([&](auto& bytes) { storeBe(bytes, hmtx + 12, 4, 4); }, "TrueType hmtx");
    tryFont([&](auto& bytes) {
        const auto metrics = be(original, offset("hhea") + 34, 2);
        for (std::uint32_t n = 0; n < metrics; ++n) storeBe(bytes, offset("hmtx") + n * 4, 2, 32767);
    }, "glyph metrics");
    p2e::writeFileAtomic(path, original);
}

} // namespace

void textTests(const fs::path& dir)
{
    utf8Cases();
    p2e::Project project{};
    project.root = dir;
    project.name = "Font tests";
    project.gameId = "font-tests";
    project.startupScene = "scenes/text.p2scene";
    project.features = p2e::kFeature2D;
    menuCases(project);
    const auto fontId = project.importAsset(fs::path(P2E_FIXTURE_DIR) / "fonts/Roboto-Medium.ttf");
    p2e::Scene scene{};
    p2e::Entity label{};
    label.id = 1;
    label.name = "Label";
    label.tag = "item";
    label.transform2d.emplace().position = {100, 50};
    auto& text = label.text.emplace();
    text.text = "a z {c}/{t} {v1}";
    text.size = 32;
    scene.entities.push_back(label);
    auto& authored = *scene.entities.front().text;

    // Frozen legacy bitmap vertices, including old uppercasing and substitutions.
    {
        const auto legacy = p2e::cook(project, scene);
        const auto data = aligned(legacy.pak);
        P2ePak pak{};
        CHECK(p2e_pak_open(&pak, data.data(), legacy.pak.size()) == P2E_OK);
        const auto* t = sceneText(pak, pak.header->startup_scene);
        const auto* texture = static_cast<const P2eTextureHeader*>(p2e_pak_blob(&pak, t->texture));
        const auto drawn = drawText(pak);
        checkHighlight(pak, drawn);
        const std::string legacyLine = "A Z 2/3 -42";
        CHECK(drawn.quads.size() == 8 && drawn.texture == t->texture);
        std::size_t n = 0;
        for (std::size_t i = 0; i < legacyLine.size() && n < drawn.quads.size(); ++i) {
            if (legacyLine[i] == ' ') continue;
            const int c = legacyLine[i] - 32;
            const float u = static_cast<float>(c % 16) / 16, v = static_cast<float>(c / 16) / 4;
            const float x = 100 + static_cast<float>(i) * 32;
            const float iu = 0.5f / texture->width, iv = 0.5f / texture->height;
            identical(drawn.quads[n++], {x, 50, x + 32, 82, u + iu, v + iv, u + 1.0f / 16 - iu, v + 0.25f - iv});
        }
    }

    {
        authored.size = 1;
        authored.text = std::string(30, ' ') + "{c}Q";
        const auto cooked = p2e::cook(project, scene);
        CHECK(cooked.warnings.size() == 1 && cooked.warnings[0].find("bitmap text cut to 31 bytes") != std::string::npos);
        auto data = aligned(cooked.pak);
        P2ePak pak{};
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        const auto* shortText = sceneText(pak, pak.header->startup_scene);
        CHECK(std::strlen(shortText->text) == 31 && shortText->text[30] == '{');
        const auto truncated = drawText(pak);
        // Independently exercise runtime truncation and a token straddling byte 31.
        std::strcpy(const_cast<P2eText*>(shortText)->text, authored.text.c_str());
        const auto runtime = drawText(pak);
        CHECK(truncated.quads.size() == 1 && runtime.quads.size() == 1);
        if (truncated.quads.size() == 1 && runtime.quads.size() == 1) {
            CHECK(truncated.quads.front().x0 == 130);
            identical(truncated.quads.front(), runtime.quads.front());
        }
        authored.size = 32;
    }

    authored.font = fontId;
    authored.text = "Wi \xC3\xA9\n{c}/{t} {v1}?";
    sceneGroups(project, scene);
    const auto cooked = p2e::cook(project, scene);
    CHECK(cooked.pak == p2e::cook(project, scene).pak);
    CHECK(cooked.blockers.empty());
    const auto data = aligned(cooked.pak);
    P2ePak pak{};
    if (p2e_pak_open(&pak, data.data(), cooked.pak.size()) != P2E_OK) {
        CHECK(false);
        return;
    }
    const auto startup = pak.header->startup_scene;
    const auto* t = sceneText(pak, pak.header->startup_scene);
    const auto* font = static_cast<const P2eFontHeader*>(p2e_pak_blob(&pak, t->texture));
    const auto* atlas = static_cast<const P2eTextureHeader*>(p2e_pak_blob(&pak, font->atlas));
    const auto* glyphs = reinterpret_cast<const P2eGlyph*>(font + 1);
    const auto glyph = [&](std::uint32_t code) {
        const auto* end = glyphs + font->glyph_count;
        const auto* found = std::find_if(glyphs, end, [code](const auto& g) { return g.codepoint == code; });
        CHECK(found != end);
        return found != end ? *found : P2eGlyph{};
    };
    const auto w = glyph('W'), i = glyph('i'), e = glyph(0xe9), question = glyph('?');
    CHECK(w.advance > i.advance);
    CHECK(atlas->psm == P2E_PSMT4 && atlas->width <= 256 && atlas->height <= 256);
    CHECK(cooked.textureBytes == P2E_TEXTURE_PAGES(atlas->psm, atlas->width, atlas->height) * P2E_PAGE_BYTES +
                                    P2E_CLUT_BYTES(P2E_CLUT_BLOCKS(atlas->psm)));
    std::printf("Font fixture atlas: %u x %u, %u GS pages plus palette\n", atlas->width, atlas->height,
                P2E_TEXTURE_PAGES(atlas->psm, atlas->width, atlas->height));
    std::uint8_t used[P2E_MAX_ASSETS]{};
    p2e_pak_scene_textures(&pak, startup, used);
    CHECK(used[font->atlas] && !used[t->texture]);
    const auto full = drawText(pak);
    checkHighlight(pak, full);
    CHECK(full.texture == font->atlas && full.quads.size() == 10);
    if (full.quads.size() != 10) return;
    CHECK(full.quads[0].x0 == 100 + w.offset_x && full.quads[1].x0 == 100 + w.advance + i.offset_x);
    CHECK(full.quads[2].x0 == 100 + w.advance + i.advance + glyph(' ').advance + e.offset_x);
    CHECK(full.quads[2].u0 == (e.x + 0.5f) / atlas->width);
    CHECK(full.quads[3].y0 == 82 + glyph('2').offset_y);
    CHECK(full.quads[6].u0 == (glyph('-').x + 0.5f) / atlas->width);

    const auto base = reinterpret_cast<const std::uint8_t*>(data.data());
    const auto textOffset = reinterpret_cast<const std::uint8_t*>(t) - base;
    const auto fontOffset = pak.entries[t->texture].offset;
    const auto atlasOffset = pak.entries[font->atlas].offset;
    const auto group = [&](P2ePak& target, const std::uint8_t* bytes) {
        std::uint32_t offset, size;
        p2e_pak_scene_group(&target, startup, &offset, &size);
        CHECK(size > 0);
        return p2e_pak_load_group(&target, startup, bytes + offset);
    };
    {
        P2ePak streamed{};
        CHECK(p2e_pak_open(&streamed, data.data(), pak.header->resident_size) == P2E_OK);
        CHECK(group(streamed, base) == P2E_OK);
        p2e_pak_scene_textures(&streamed, startup, used);
        CHECK(used[font->atlas] && !used[t->texture]);
        const auto same = drawText(streamed);
        CHECK(same.quads.size() == full.quads.size());
        for (std::size_t n = 0; n < same.quads.size() && n < full.quads.size(); ++n)
            identical(same.quads[n], full.quads[n]);
    }

    for (std::uint8_t align = 0; align <= 2; ++align) {
        auto copy = aligned(cooked.pak);
        auto* changed = reinterpret_cast<P2eText*>(reinterpret_cast<std::uint8_t*>(copy.data()) + textOffset);
        std::strcpy(changed->text, "Wi \xC3\xA9\xff\n\xF0\x90\x80\x80");
        changed->wrap_width = w.advance + i.advance + 2.0f;
        changed->alignment = align;
        P2ePak wrapped{};
        CHECK(p2e_pak_open(&wrapped, copy.data(), cooked.pak.size()) == P2E_OK);
        const auto list = drawText(wrapped);
        CHECK(list.quads.size() == 5);
        if (list.quads.size() != 5) continue;
        CHECK(list.quads[0].x0 == 100 + align + w.offset_x);
        CHECK(list.quads[2].y0 == 82 + e.offset_y);
        CHECK(list.quads[3].u0 == (question.x + 0.5f) / atlas->width);
        CHECK(list.quads[4].u0 == list.quads[3].u0);
        CHECK(list.quads[4].y0 == 114 + question.offset_y);
        CHECK(list.hasBounds);
        for (const auto& q : list.quads) {
            CHECK(q.x0 >= 100 + list.bounds[0] && q.x1 <= 100 + list.bounds[2]);
            CHECK(q.y0 >= 50 + list.bounds[1] && q.y1 <= 50 + list.bounds[3]);
        }
    }

    {
        auto copy = aligned(cooked.pak);
        auto* changed = reinterpret_cast<P2eText*>(reinterpret_cast<std::uint8_t*>(copy.data()) + textOffset);
        std::strcpy(changed->text, "W \ni");
        changed->wrap_width = 1;
        P2ePak narrow{};
        CHECK(p2e_pak_open(&narrow, copy.data(), cooked.pak.size()) == P2E_OK);
        const auto list = drawText(narrow);
        CHECK(list.quads.size() == 2);
        if (list.quads.size() == 2) {
            CHECK(list.quads[0].y0 == 50 + w.offset_y);
            CHECK(list.quads[1].y0 == 82 + i.offset_y);
        }
        std::strcpy(changed->text, "Wi\nW");
        changed->wrap_width = 0;
        changed->alignment = 2;
        CHECK(p2e_pak_open(&narrow, copy.data(), cooked.pak.size()) == P2E_OK);
        const auto anchored = drawText(narrow);
        CHECK(anchored.hasBounds && anchored.bounds[0] < 0 && anchored.bounds[3] > 32);
        CHECK(anchored.quads.size() == 3);
        if (anchored.quads.size() == 3)
            CHECK(anchored.quads[0].x0 == 100 - w.advance - i.advance + w.offset_x);
    }
    const auto reject = [&](std::size_t offset, const auto& replacement, bool grouped) {
        auto copy = aligned(cooked.pak);
        auto* bytes = reinterpret_cast<std::uint8_t*>(copy.data());
        std::memcpy(bytes + offset, &replacement, sizeof replacement);
        P2ePak bad{};
        CHECK(p2e_pak_open(&bad, copy.data(), cooked.pak.size()) == P2E_ERR_FORMAT);
        if (grouped) {
            CHECK(p2e_pak_open(&bad, copy.data(), pak.header->resident_size) == P2E_OK);
            CHECK(group(bad, bytes) == P2E_ERR_FORMAT);
            CHECK(!bad.group);
        } else CHECK(p2e_pak_open(&bad, copy.data(), pak.header->resident_size) == P2E_ERR_FORMAT);
    };
    reject(textOffset + offsetof(P2eText, texture), font->atlas, false);
    reject(textOffset + offsetof(P2eText, flags), t->flags | 8u, false);
    reject(textOffset + offsetof(P2eText, alignment), std::uint8_t{3}, false);
    reject(textOffset + offsetof(P2eText, reserved), std::uint8_t{1}, false);
    reject(textOffset + offsetof(P2eText, wrap_width), -1.0f, false);
    reject(textOffset + offsetof(P2eText, wrap_width), std::numeric_limits<float>::quiet_NaN(), false);
    char noNul[P2E_TEXT_CAPACITY];
    std::memset(noNul, 'a', sizeof noNul);
    reject(textOffset + offsetof(P2eText, text), noNul, false);
    reject(fontOffset + offsetof(P2eFontHeader, magic), 0u, true);
    reject(fontOffset + offsetof(P2eFontHeader, glyph_count), P2E_MAX_GLYPHS + 1, true);
    reject(fontOffset + offsetof(P2eFontHeader, glyph_count), font->glyph_count - 1, true);
    reject(fontOffset + offsetof(P2eFontHeader, line_height), std::uint16_t{0}, true);
    reject(fontOffset + offsetof(P2eFontHeader, reserved), std::uint16_t{1}, true);
    reject(fontOffset + offsetof(P2eFontHeader, atlas), startup, true);
    reject(fontOffset + offsetof(P2eFontHeader, atlas), pak.header->asset_count, true);
    reject(atlasOffset + offsetof(P2eTextureHeader, width), 512u, true);
    // Ordinary valid textures that violate only the font atlas restrictions.
    for (const auto psm : {P2E_PSMCT32, P2E_PSMT4}) {
        P2eTextureHeader replacement{};
        replacement.magic = P2E_TEXTURE_MAGIC;
        replacement.version = P2E_FORMAT_VERSION;
        replacement.width = psm == P2E_PSMCT32 ? 128u : 512u;
        replacement.height = 64;
        replacement.psm = psm;
        replacement.pixel_offset = sizeof replacement;
        replacement.pixel_size = replacement.width * replacement.height;
        replacement.pixel_size = psm == P2E_PSMCT32 ? replacement.pixel_size * 4u : replacement.pixel_size / 2u;
        if (psm != P2E_PSMCT32) replacement.clut_offset = replacement.pixel_offset + replacement.pixel_size;
        const auto oldSize = static_cast<std::uint32_t>(cooked.pak.size());
        const auto blobSize = replacement.pixel_offset + replacement.pixel_size + P2E_CLUT_ENTRIES(psm) * 4u;
        auto withAtlas = cooked.pak;
        withAtlas.resize(oldSize + blobSize, 0);
        std::memcpy(withAtlas.data() + oldSize, &replacement, sizeof replacement);
        auto copy = aligned(withAtlas);
        auto* bytes = reinterpret_cast<std::uint8_t*>(copy.data());
        auto* header = reinterpret_cast<P2ePakHeader*>(bytes);
        header->total_size = oldSize + blobSize;
        auto* entries = reinterpret_cast<P2ePakEntry*>(bytes + header->entry_offset);
        auto* sceneHeader = reinterpret_cast<P2eSceneHeader*>(bytes + entries[startup].offset);
        sceneHeader->group_size = header->total_size - sceneHeader->group_offset;
        entries[font->atlas].offset = oldSize;
        entries[font->atlas].size = blobSize;
        P2ePak bad{};
        CHECK(p2e_pak_open(&bad, bytes, withAtlas.size()) == P2E_ERR_FORMAT);
        CHECK(p2e_pak_open(&bad, bytes, header->resident_size) == P2E_OK);
        CHECK(group(bad, bytes) == P2E_ERR_FORMAT);
    }
    const auto first = fontOffset + sizeof(P2eFontHeader);
    reject(first + offsetof(P2eGlyph, x), std::uint16_t{257}, true);
    reject(first + offsetof(P2eGlyph, y), std::uint16_t{257}, true);
    reject(first + offsetof(P2eGlyph, advance), std::uint8_t{0}, true);
    reject(first + offsetof(P2eGlyph, reserved), std::uint8_t{1}, true);
    reject(first + offsetof(P2eGlyph, codepoint), glyphs[1].codepoint, true);
    const auto last = first + (font->glyph_count - 1u) * sizeof(P2eGlyph);
    reject(last + offsetof(P2eGlyph, codepoint), 0xd800u, true); // still sorted
    reject(last + offsetof(P2eGlyph, codepoint), 0x110000u, true);
    {
        std::uint32_t offset, size;
        p2e_pak_scene_group(&pak, startup, &offset, &size);
        const auto entryBase = pak.header->entry_offset;
        for (std::uint32_t index = 0; index < pak.header->asset_count; ++index) {
            auto entry = pak.entries[index];
            entry.size = 0;
            if (entry.type != P2E_ASSET_SCENE) entry.offset = offset + size;
            reject(entryBase + index * sizeof(P2ePakEntry), entry, false);
        }
    }
    reject(first + (&*std::find_if(glyphs, glyphs + font->glyph_count,
                                 [](const auto& g) { return g.codepoint == '?'; }) - glyphs) * sizeof(P2eGlyph),
           static_cast<std::uint32_t>('@'), true); // still sorted, replacement removed

    const auto error = [&](const char* message) {
        try {
            p2e::cook(project, scene);
            std::printf("Expected cooker error containing %s\n", message);
            CHECK(false);
        } catch (const std::runtime_error& ex) {
            if (std::string(ex.what()).find(message) == std::string::npos) {
                std::printf("Expected %s, got %s\n", message, ex.what());
                CHECK(false);
            }
        }
    };
    fuzz(cooked.pak, 128);
    authored.text = "W";
    damagedFonts(project.root / project.findAsset(fontId)->path, error);
    authored.wrapWidth = -1;
    error("invalid text wrap width");
    authored.wrapWidth = 0;
    authored.alignment = 3;
    error("invalid text alignment");
    authored.alignment = 0;
    authored.text = std::string("W\0i", 3);
    error("embedded NUL");
    authored.text = "W";
    authored.font = fontId + 1;
    error("Missing font");
    authored.font = fontId;
    authored.text = "\xF4\x8F\xBF\xBF";
    error("missing glyph U+10FFFF");
    authored.text.assign(P2E_TEXT_CAPACITY, 'i');
    error("exceeds 127 UTF-8 bytes");

    {
        const std::string source = R"({
            "items":[{"id":1,"name":"light","title":"\u00c9toile","description":"","max_count":2,"slot":"none"}],
            "quests":[{"id":2,"name":"road","title":"Road","stages":["Follow it"]}],
            "dialogues":[{"id":3,"name":"talk","nodes":[{"speaker":"Guide","text":"Long line for wrap",
              "choices":[{"text":"Secrets","conditions":[{"kind":"var_equal","target":0,"value":1}]},{"text":"Go"}]}]}]
        })";
        authored.alignment = 0;
        authored.wrapWidth = 80;
        authored.size = 16;
        const auto render = [&](const char* text) {
            authored.text = text;
            const auto cooked = p2e::cook(project, scene, nullptr, {}, source);
            const auto data = aligned(cooked.pak);
            P2ePak pak{};
            CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
            return drawText(pak, false, true);
        };
        const auto tokens = render("{ds} {dt} {d1}{d2}{d3}{d4} {j1}{j2}{j3}{j4} {n1}{n2}{n3}{n4}{n5}{n6}{n7}{n8}");
        const auto literal = render("Guide Long line for wrap Go Follow it \xc3\x89toile 2{j4}{d4}{n8}");
        CHECK(tokens.hasBounds && literal.hasBounds && tokens.bounds[3] > authored.size);
        CHECK(tokens.quads.size() == literal.quads.size());
        for (std::size_t q = 0; q < std::min(tokens.quads.size(), literal.quads.size()); ++q)
            identical(tokens.quads[q], literal.quads[q]);
        for (unsigned side = 0; side < 4; ++side) CHECK(tokens.bounds[side] == literal.bounds[side]);
    }

    {
        // Multi-line paragraph mode on the built-in bitmap font: >31 bytes,
        // explicit newlines, word wrap, alignment and ink bounds.
        p2e::Scene paraScene;
        p2e::Entity p;
        p.id = 1;
        p.name = "Para";
        p.transform2d = p2e::Transform2D{{100, 50}, 0, {1, 1}};
        p.text = p2e::Text{"FIRST LINE\nSECOND LINE WRAPS CLEANLY OVER FORTY CHARACTERS {v1}", 10,
                           {255, 255, 255, 255}, 10, false, 0, 120.0f, 1, true};
        paraScene.entities.push_back(p);
        const auto pCooked = p2e::cook(project, paraScene);
        CHECK(pCooked.blockers.empty() && pCooked.warnings.empty());
        auto pData = aligned(pCooked.pak);
        P2ePak pPak{};
        CHECK(p2e_pak_open(&pPak, pData.data(), pCooked.pak.size()) == P2E_OK);
        const auto* pt = sceneText(pPak, pPak.header->startup_scene);
        CHECK((pt->flags & P2E_TEXT_MULTILINE) != 0 && std::strlen(pt->text) > 31);
        const auto drawnPara = drawText(pPak);
        CHECK(drawnPara.hasBounds && drawnPara.bounds[3] >= 30.0f); // at least 3 wrapped lines at 10px each
        CHECK(drawnPara.quads.size() > 40);
        // Centered first line ("FIRST LINE", 10 chars = 100px in 120px box) starts at 100 + 10 = 110.
        CHECK(std::fabs(drawnPara.quads.front().x0 - 110.0f) < 0.01f);
        CHECK(std::fabs(drawnPara.quads.front().y0 - 50.0f) < 0.01f);
        // Last glyph sits on a lower wrapped line than the first line.
        CHECK(drawnPara.quads.back().y0 >= 70.0f);
    }

    // Everything in these ranges is drawn by this pinned Roboto. Together the
    // distinct glyphs exceed one atlas when rasterized at 32 pixels per line.
    authored.text.clear();
    for (unsigned code = 33; code <= 126; ++code) authored.text += static_cast<char>(code);
    for (unsigned firstCode : {0xc0u, 0x100u, 0x140u, 0x400u, 0x440u}) {
        auto extra = label;
        extra.id = scene.entities.size() + 1;
        extra.text->font = fontId;
        extra.text->text.clear();
        for (unsigned code = firstCode; code < firstCode + 63; ++code) {
            extra.text->text += static_cast<char>(0xc0u | (code >> 6));
            extra.text->text += static_cast<char>(0x80u | (code & 63));
        }
        scene.entities.push_back(std::move(extra));
    }
    error("atlas does not fit");
}
