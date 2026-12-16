#include <cstring>
#include <limits>
#include <stdexcept>

#include "areas.hpp"
#include "harness.hpp"

namespace {

struct DrawList {
    std::vector<P2eQuad> quads;
    std::uint32_t texture = P2E_NONE;
};

DrawList drawText(const P2ePak& pak)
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
    DrawList list;
    P2eRenderer renderer{};
    renderer.ctx = &list;
    renderer.draw_quads = [](void* ctx, uint32_t texture, const P2eQuad* q, uint32_t n, const uint8_t*) {
        auto& list = *static_cast<DrawList*>(ctx);
        list.texture = texture;
        list.quads.insert(list.quads.end(), q, q + n);
    };
    p2e_world_draw(&world, &renderer);
    return list;
}

const P2eText* sceneText(const P2ePak& pak)
{
    const auto* scene = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, pak.header->startup_scene));
    return reinterpret_cast<const P2eText*>(reinterpret_cast<const std::uint8_t*>(scene) +
                                           scene->section[P2E_SEC_TEXT].offset);
}

void identical(const P2eQuad& a, const P2eQuad& b)
{
    CHECK(a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1);
    CHECK(a.u0 == b.u0 && a.v0 == b.v0 && a.u1 == b.u1 && a.v1 == b.v1);
}

} // namespace

void textTests(const fs::path& dir)
{
    p2e::Project project{};
    project.root = dir;
    project.name = "Font tests";
    project.gameId = "font-tests";
    project.startupScene = "scenes/text.p2scene";
    project.features = p2e::kFeature2D;
    const auto fontId = project.importAsset(fs::path(P2E_FIXTURE_DIR) / "fonts/Roboto-Medium.ttf");
    p2e::Scene scene{};
    p2e::Entity label{};
    label.id = 1;
    label.name = "Label";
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
        const auto* t = sceneText(pak);
        const auto* texture = static_cast<const P2eTextureHeader*>(p2e_pak_blob(&pak, t->texture));
        const auto drawn = drawText(pak);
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

    authored.font = fontId;
    authored.text = "Wi \xC3\xA9\n{c}/{t} {v1}?";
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
    const auto* t = sceneText(pak);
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
    const auto full = drawText(pak);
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
    reject(textOffset + offsetof(P2eText, flags), 8u, false);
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
    const auto first = fontOffset + sizeof(P2eFontHeader);
    reject(first + offsetof(P2eGlyph, x), std::uint16_t{257}, true);
    reject(first + offsetof(P2eGlyph, y), std::uint16_t{257}, true);
    reject(first + offsetof(P2eGlyph, advance), std::uint8_t{0}, true);
    reject(first + offsetof(P2eGlyph, reserved), std::uint8_t{1}, true);
    reject(first + offsetof(P2eGlyph, codepoint), glyphs[1].codepoint, true);
    reject(first + offsetof(P2eGlyph, codepoint), 0xd800u, true);
    reject(first + (&*std::find_if(glyphs, glyphs + font->glyph_count,
                                 [](const auto& g) { return g.codepoint == '?'; }) - glyphs) * sizeof(P2eGlyph),
           static_cast<std::uint32_t>('@'), true); // still sorted, replacement removed

    const auto error = [&](const char* message) {
        try {
            p2e::cook(project, scene);
            CHECK(false);
        } catch (const std::runtime_error& ex) {
            CHECK(std::string(ex.what()).find(message) != std::string::npos);
        }
    };
    authored.font = fontId + 1;
    error("Missing font");
    authored.font = fontId;
    authored.text = "\xF4\x8F\xBF\xBF";
    error("missing glyph U+10FFFF");
    authored.text.assign(P2E_TEXT_CAPACITY, 'i');
    error("exceeds 127 UTF-8 bytes");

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
