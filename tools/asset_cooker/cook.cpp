#include "cook.hpp"

#include <set>
#include <tuple>
#include <optional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>

#include <nlohmann/json.hpp>
#include <stb_image.h>
#include <stb_truetype.h>

#include "atlas.hpp"
#include "audio.hpp"
#include "mesh.hpp"
#include "skin_import.hpp"
#include "palette.hpp"
#include "p2e/query.h"
#include "p2e/runtime.h"
#include "p2e/skin.h"
#include "p2e/text_token.h"
#include "p2e/utf8.h"

namespace p2e {

// The highest walkable surface under (x, top, z), no more than `reach` below.
bool navigationFloor(const P2eWorld& world, float x, float top, float z, float reach, float& y, float& up)
{
    const float origin[3] = {x, top, z}, down[3] = {0, -1, 0};
    P2eQueryHit hit;
    if (p2e_query_ray(&world, origin, down, reach, {P2E_QUERY_STATIC, P2E_GROUND_NORMAL}, &hit) != P2E_QUERY_HIT) return false;
    y = top - reach * hit.fraction;
    up = hit.normal[1];
    return true;
}

// The body moving from a to b with its feet at `feet`, and standing at b.
bool navigationClear(const P2eWorld& world, const P2eFpsPlayer& body, float ax, float az, float bx, float bz, float feet)
{
    constexpr float kSkin = 0.001f;
    const float radius = body.radius;
    // Obstacles below the step height are stepped over. A walkable slope
    // reaches radius * (1/normal - 1) into the lower sphere: allow that too.
    const float lift = std::max(body.step_height, radius * (1 / P2E_GROUND_NORMAL - 1) + kSkin);
    const float low = lift + radius, high = body.height - radius;
    const float thin = std::max(radius - kSkin, P2E_QUERY_MIN);
    for (int sphere = low < high ? 0 : 1; sphere < 2; sphere++) {
        const float y = feet + (sphere ? high : low);
        const float from[3] = {ax, y, az}, to[3] = {bx, y, bz}, move[3] = {bx - ax, 0, bz - az}, still[3] = {0, 0, 0};
        P2eQueryHit hit;
        if (p2e_query_sphere(&world, from, move, thin, P2E_QUERY_STATIC, &hit) != P2E_QUERY_MISS) return false;
        if (p2e_query_sphere(&world, to, still, thin, P2E_QUERY_STATIC, &hit) != P2E_QUERY_MISS) return false;
    }
    return true;
}

struct ModelSurfaces {
    std::vector<Vertex> vertices;
    Surfaces surfaces;
    std::vector<std::string> warnings; // of loading the mesh
};
struct ModelAtlas {
    bool several = false; // the model uses at least two images
    std::string problem;  // why it cannot be drawn from an atlas
    std::string note;     // the cells were halved
    Atlas atlas;
};

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadians = kPi / 180.0f;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

struct Image {
    int width = 0, height = 0;
    Bytes rgba; // alpha 0..255
};

Image checkerImage()
{
    Image im{64, 64, Bytes(64 * 64 * 4)};
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            const bool light = ((x / 8) + (y / 8)) % 2 == 0;
            std::uint8_t* p = &im.rgba[(y * 64 + x) * 4];
            p[0] = light ? 235 : 60;
            p[1] = light ? 190 : 90;
            p[2] = light ? 80 : 160;
            p[3] = 255;
        }
    }
    return im;
}

Image badgeImage()
{
    Image im{32, 32, Bytes(32 * 32 * 4, 0)};
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            const float dx = x - 15.5f, dy = y - 15.5f, d = std::sqrt(dx * dx + dy * dy);
            if (d > 15.5f) continue;
            std::uint8_t* p = &im.rgba[(y * 32 + x) * 4];
            const bool ring = d > 11.0f;
            const bool notch = std::abs(dx) < 2.5f && dy < 0; // shows orientation
            p[0] = ring || notch ? 250 : 40;
            p[1] = ring || notch ? 250 : 200;
            p[2] = ring || notch ? 250 : 150;
            p[3] = 255;
        }
    }
    return im;
}

// 5x7 glyphs for ASCII 32..95, one byte per row, bit 4 on the left.
constexpr std::uint8_t kGlyphs[64][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00},
    {0x0A,0x1F,0x0A,0x0A,0x0A,0x1F,0x0A}, {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, {0x18,0x19,0x02,0x04,0x08,0x13,0x03},
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, {0x04,0x04,0x00,0x00,0x00,0x00,0x00}, {0x02,0x04,0x08,0x08,0x08,0x04,0x02},
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x00,0x0C,0x04,0x08}, {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C},
    {0x00,0x01,0x02,0x04,0x08,0x10,0x00}, {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00},
    {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00},
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, {0x0E,0x11,0x01,0x0D,0x15,0x15,0x0E},
    {0x0E,0x11,0x11,0x11,0x1F,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x11,0x0A,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},
    {0x00,0x10,0x08,0x04,0x02,0x01,0x00}, {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, {0x04,0x0A,0x11,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F},
};

// 16 by 4 cells of 8x8, white glyphs with a one pixel drop shadow.
Image fontImage()
{
    Image im{128, 32, Bytes(128 * 32 * 4, 0)};
    for (int pass = 0; pass < 2; pass++) { // shadows first, so glyphs cover them
        for (int g = 0; g < 64; g++) {
            for (int y = 0; y < 7; y++) {
                for (int x = 0; x < 5; x++) {
                    if (!(kGlyphs[g][y] & (16 >> x))) continue;
                    const int px = g % 16 * 8 + x + 1 - pass, py = g / 16 * 8 + y + 1 - pass;
                    std::uint8_t* p = &im.rgba[(py * 128 + px) * 4];
                    p[0] = p[1] = p[2] = pass ? 255 : 16;
                    p[3] = 255;
                }
            }
        }
    }
    return im;
}

Image loadImage(const std::string& file, const std::string& name, std::vector<std::string>& warnings)
{
    const std::string bytes = readFile(std::filesystem::path(file));
    int w = 0, h = 0, n = 0;
    const auto* data = reinterpret_cast<const stbi_uc*>(bytes.data());
    if (!stbi_info_from_memory(data, static_cast<int>(bytes.size()), &w, &h, &n)) fail(name + ": not a supported image.");
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) fail(name + ": image must be at most 4096x4096.");
    stbi_uc* px = stbi_load_from_memory(data, static_cast<int>(bytes.size()), &w, &h, &n, 4);
    if (!px) fail(name + ": " + stbi_failure_reason());
    Image out{powerOfTwo(w), powerOfTwo(h), {}};
    out.rgba.resize(static_cast<std::size_t>(out.width) * out.height * 4);
    boxResize(px, w, h, out.rgba.data(), out.width, out.height);
    stbi_image_free(px);
    if (out.width != w || out.height != h)
        warnings.push_back(name + ": resized " + std::to_string(w) + "x" + std::to_string(h) + " to " + std::to_string(out.width) + "x" + std::to_string(out.height) + ".");
    return out;
}

Bytes textureBlob(Image im, TextureFormat format = TextureFormat::Rgba32, const std::string& name = {},
                  std::vector<std::string>* warnings = nullptr)
{
    for (std::size_t i = 3; i < im.rgba.size(); i += 4) im.rgba[i] = static_cast<std::uint8_t>((im.rgba[i] * 128 + 127) / 255);
    const std::size_t pixels = static_cast<std::size_t>(im.width) * im.height;
    P2eTextureHeader h{};
    h.magic = P2E_TEXTURE_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.width = static_cast<std::uint32_t>(im.width);
    h.height = static_cast<std::uint32_t>(im.height);
    h.psm = P2E_PSMCT32;
    Bytes b(sizeof h, 0);
    Indexed indexed;
    if (format != TextureFormat::Rgba32) {
        indexed = indexImage(im.rgba.data(), pixels, format == TextureFormat::Indexed4 ? 16 : 256);
        if (format == TextureFormat::Indexed4) h.psm = P2E_PSMT4;
        else if (format == TextureFormat::Indexed8) h.psm = P2E_PSMT8;
        else if (indexed.colors <= 16) {
            indexed = indexImage(im.rgba.data(), pixels, 16);
            h.psm = P2E_PSMT4;
        } else if (indexed.colors <= 256) h.psm = P2E_PSMT8;
    }
    if (h.psm == P2E_PSMCT32) {
        h.pixel_size = static_cast<std::uint32_t>(im.rgba.size());
        h.pixel_offset = append(b, im.rgba.data(), im.rgba.size());
    } else {
        if (!indexed.exact() && warnings)
            warnings->push_back(name + ": reduced " + std::to_string(indexed.colors) + " colours to " +
                                std::to_string(indexed.palette.size()) + ".");
        Bytes data = std::move(indexed.indices);
        if (h.psm == P2E_PSMT4) {
            for (std::size_t i = 0; i < pixels; i += 2) data[i / 2] = static_cast<std::uint8_t>(data[i] | (data[i + 1] << 4));
            data.resize(pixels / 2);
        }
        indexed.palette.resize(P2E_CLUT_ENTRIES(h.psm), 0);
        h.pixel_size = static_cast<std::uint32_t>(data.size());
        h.pixel_offset = append(b, data.data(), data.size());
        h.clut_offset = append(b, indexed.palette.data(), indexed.palette.size());
    }
    put(b, 0, h);
    return b;
}

void collectGlyphs(const std::string& text, std::set<std::uint32_t>& codes)
{
    const char* p = text.data();
    const char* end = p + text.size();
    while (p != end) {
        unsigned var = 0;
        if (const unsigned uiLength = p2e_ui_token(p, nullptr)) {
            for (std::uint32_t ch = 32u; ch <= 126u; ++ch) codes.insert(ch);
            p += uiLength;
        } else if (const unsigned varLength = p2e_text_token(p, &var)) {
            for (std::uint32_t digit = '0'; digit <= '9'; ++digit) codes.insert(digit);
            if (varLength != 3) codes.insert('-');
            p += varLength;
        } else {
            const auto code = p2e_utf8_next(&p, end);
            if (code != '\n' && code != P2E_UTF8_INVALID) codes.insert(code);
        }
    }
}

struct RasterFont {
    Bytes atlas;
    std::vector<P2eGlyph> glyphs;
};

constexpr unsigned kFontLineHeight = 32;

unsigned fontU16(const unsigned char* p) { return unsigned(p[0]) * 256u + p[1]; }
std::uint32_t fontU32(const unsigned char* p) { return fontU16(p) * 65536u + fontU16(p + 2); }

// Check common damage in trusted SFNT input before stb follows table offsets.
unsigned checkFontTables(const std::string& bytes, const std::string& name)
{
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    const auto invalid = [&name](const char* table) { fail(name + ": invalid TrueType " + table + "."); };
    if (bytes.size() < 12 || bytes.size() > INT32_MAX || fontU32(data) != 0x00010000u ||
        fontU16(data + 4) > (bytes.size() - 12) / 16)
        invalid("table directory");
    std::map<std::string_view, std::string_view> tables;
    for (unsigned i = 0; i < fontU16(data + 4); ++i) {
        const auto* record = data + 12 + i * 16;
        const std::string_view tag(reinterpret_cast<const char*>(record), 4);
        const auto offset = fontU32(record + 8), length = fontU32(record + 12);
        if (offset > bytes.size() || length > bytes.size() - offset ||
            !tables.emplace(tag, std::string_view(bytes.data() + offset, length)).second)
            fail(name + ": invalid TrueType table " + std::string(tag) + ".");
    }
    const auto table = [&](const char* tag, std::size_t minimum) {
        const auto it = tables.find(tag);
        if (it == tables.end() || it->second.size() < minimum) invalid(tag);
        return it->second;
    };
    const auto cmap = table("cmap", 4);
    const auto* cm = reinterpret_cast<const unsigned char*>(cmap.data());
    const unsigned encodings = fontU16(cm + 2);
    if (encodings > (cmap.size() - 4) / 8) invalid("cmap encoding directory");
    for (unsigned i = 0; i < encodings; ++i) {
        const auto offset = fontU32(cm + 8 + i * 8);
        if (offset < 4u + encodings * 8u || offset > cmap.size() - 2) invalid("cmap subtable offset");
        const auto format = fontU16(cm + offset);
        const std::size_t available = cmap.size() - offset;
        // Formats stb reads have at least this much fixed header data.
        if ((format == 0 && available < 6) || (format == 4 && available < 16) ||
            (format == 6 && available < 10) || ((format == 12 || format == 13) && available < 16))
            invalid("cmap subtable header");
    }

    const unsigned glyphs = fontU16(reinterpret_cast<const unsigned char*>(table("maxp", 6).data()) + 4);
    const auto* head = reinterpret_cast<const unsigned char*>(table("head", 54).data());
    const auto* hhea = reinterpret_cast<const unsigned char*>(table("hhea", 36).data());
    const unsigned metrics = fontU16(hhea + 34), locaFormat = fontU16(head + 50);
    if (!glyphs) invalid("maxp glyph count");
    if (locaFormat > 1) invalid("head loca format");
    if (!metrics || metrics > glyphs) invalid("hhea metric count");
    table("hmtx", 4u * metrics + 2u * (glyphs - metrics));

    const unsigned stride = locaFormat ? 4u : 2u;
    const auto* loca = reinterpret_cast<const unsigned char*>(table("loca", (glyphs + 1u) * stride).data());
    const auto glyf = table("glyf", 0);
    std::uint32_t previous = 0;
    for (unsigned i = 0; i <= glyphs; ++i) {
        const auto* entry = loca + i * stride;
        const auto offset = locaFormat ? fontU32(entry) : fontU16(entry) * 2u;
        if (offset > glyf.size() || offset < previous ||
            (i && offset != previous && offset - previous < 10u))
            invalid("loca glyph offsets");
        previous = offset;
    }
    return glyphs;
}

RasterFont rasterFont(const std::filesystem::path& path, const std::set<std::uint32_t>& codes)
{
    const std::string bytes = readFile(path);
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    const std::string name = path.filename().string();
    const unsigned glyphCount = checkFontTables(bytes, name);
    stbtt_fontinfo font{};
    if (!stbtt_InitFont(&font, data, 0)) fail(name + ": invalid TrueType font.");
    if (codes.size() > P2E_MAX_GLYPHS) fail(name + ": atlas does not fit (more than 512 glyphs).");
    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &gap);
    if (ascent <= descent) fail(name + ": invalid TrueType line metrics.");
    const float scale = stbtt_ScaleForPixelHeight(&font, static_cast<float>(kFontLineHeight));
    const int baseline = static_cast<int>(std::lround(static_cast<float>(ascent) * scale));
    RasterFont out;
    std::vector<int> glyphIndices;
    for (auto code : codes) {
        const int index = stbtt_FindGlyphIndex(&font, static_cast<int>(code));
        if (!index) {
            std::ostringstream message;
            message << name << ": missing glyph U+" << std::uppercase << std::hex << code << '.';
            fail(message.str());
        }
        if (index < 0 || static_cast<unsigned>(index) >= glyphCount) fail(name + ": invalid TrueType cmap glyph index.");
        int x0, y0, x1, y1, advance;
        stbtt_GetGlyphBitmapBox(&font, index, scale, scale, &x0, &y0, &x1, &y1);
        stbtt_GetGlyphHMetrics(&font, index, &advance, nullptr);
        const long pixels = std::lround(static_cast<float>(advance) * scale);
        const int w = x1 - x0, h = y1 - y0, y = y0 + baseline;
        if (w < 0 || w > 254 || h < 0 || h > 254 || x0 < -128 || x0 > 127 ||
            y < -128 || y > 127 || pixels < 0 || pixels > 255)
            fail(name + ": glyph metrics do not fit the atlas format.");
        P2eGlyph g{};
        g.codepoint = code;
        g.width = static_cast<std::uint8_t>(w);
        g.height = static_cast<std::uint8_t>(h);
        g.offset_x = static_cast<std::int8_t>(x0);
        g.offset_y = static_cast<std::int8_t>(y);
        g.advance = static_cast<std::uint8_t>(std::max(1L, pixels));
        glyphIndices.push_back(index);
        out.glyphs.push_back(g);
    }

    // Pack tallest glyphs first, with transparent gutters for texture filtering.
    std::vector<std::size_t> order(out.glyphs.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return out.glyphs[a].height > out.glyphs[b].height;
    });
    for (int side = P2E_MIN_INDEXED_SIZE; side <= static_cast<int>(P2E_MAX_ATLAS_SIDE); side *= 2) {
        int x = 1, y = 1, row = 0;
        for (const auto i : order) {
            P2eGlyph& g = out.glyphs[i];
            if (!g.width || !g.height) continue;
            if (x + g.width >= side) {
                x = 1;
                y += row;
                row = 0;
            }
            if (x + g.width >= side || y + g.height >= side) {
                y = side;
                break;
            }
            g.x = static_cast<std::uint16_t>(x);
            g.y = static_cast<std::uint16_t>(y);
            x += g.width + 2;
            row = std::max(row, g.height + 2);
        }
        if (y >= side) continue;
        const int height = std::max(static_cast<int>(P2E_MIN_INDEXED_SIZE), powerOfTwo(y + row - 1));
        Bytes alpha(static_cast<std::size_t>(side) * height);
        for (std::size_t i = 0; i < out.glyphs.size(); ++i) {
            const P2eGlyph& g = out.glyphs[i];
            if (g.width && g.height)
                stbtt_MakeGlyphBitmap(&font, alpha.data() + g.y * side + g.x, g.width, g.height, side, scale, scale, glyphIndices[i]);
        }
        Image image{side, height, Bytes(alpha.size() * 4, 255)};
        for (std::size_t i = 0; i < alpha.size(); ++i)
            image.rgba[4 * i + 3] = static_cast<std::uint8_t>(((alpha[i] + 8) / 17) * 17);
        out.atlas = textureBlob(std::move(image), TextureFormat::Indexed4);
        return out;
    }
    fail(name + ": glyph atlas does not fit in 256x256 pixels.");
}

// q = qz * qy * qx, so X is applied first.
void quaternion(const std::array<float, 3>& degrees, float q[4])
{
    const float x = degrees[0] * kRadians * 0.5f, y = degrees[1] * kRadians * 0.5f, z = degrees[2] * kRadians * 0.5f;
    const float cx = std::cos(x), sx = std::sin(x), cy = std::cos(y), sy = std::sin(y), cz = std::cos(z), sz = std::sin(z);
    q[0] = sx * cy * cz - cx * sy * sz;
    q[1] = cx * sy * cz + sx * cy * sz;
    q[2] = cx * cy * sz - sx * sy * cz;
    q[3] = cx * cy * cz + sx * sy * sz;
}

// Parents before children; rejects cycles and dangling parents.
std::vector<const Entity*> ordered(const Scene& scene)
{
    std::vector<const Entity*> out;
    std::map<Id, int> state; // 1 = visiting, 2 = done
    for (const Entity& e : scene.entities) {
        if (!e.id) fail(e.name + " has a zero entity ID.");
        if (!state.emplace(e.id, 0).second) fail(e.name + " has a duplicate entity ID: " + idToString(e.id));
    }
    const std::function<void(const Entity&)> visit = [&](const Entity& e) {
        if (state[e.id] == 2) return;
        if (state[e.id] == 1) fail("Entity hierarchy has a cycle at " + e.name + ".");
        state[e.id] = 1;
        if (e.parent) {
            const Entity* p = scene.find(e.parent);
            if (!p) fail(e.name + " has a missing parent.");
            visit(*p);
        }
        state[e.id] = 2;
        out.push_back(&e);
    };
    for (const auto& e : scene.entities) visit(e);
    return out;
}

template <class BytesLike> std::uint64_t fnv1a64(const BytesLike& data)
{
    std::uint64_t h = 14695981039346656037ull;
    for (const auto c : data) h = (h ^ static_cast<std::uint8_t>(c)) * 1099511628211ull;
    return h;
}

// A save names its scene by this, so it survives reordering the PAK.
Id sceneId(const std::string& path) { return fnv1a64(path); }

} // namespace

namespace {

void range(float value, float lo, float hi, const std::string& what)
{
    if (!(value >= lo && value <= hi)) {
        char text[64];
        std::snprintf(text, sizeof text, " must be %g..%g.", lo, hi);
        fail(what + text);
    }
}

// `seamless`: a sound with its Loops setting on. Other looping music cooks as it did.
Bytes soundBlob(const std::string& file, bool loop, bool seamless)
{
    const Wave wave = parseWav(readFile(std::filesystem::path(file)));
    const std::vector<std::uint8_t> data = encodeAdpcm(wave.samples, loop, seamless);
    P2eSoundHeader h{};
    h.magic = P2E_SOUND_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.sample_rate = wave.rate;
    h.loop = loop ? 1 : 0;
    h.data_size = static_cast<std::uint32_t>(data.size());
    Bytes b(sizeof h, 0);
    h.data_offset = append(b, data.data(), data.size());
    put(b, 0, h);
    return b;
}

Bytes tilemapBlob(const Tilemap& map, const std::string& name)
{
    if (map.tileSize[0] < 8 || map.tileSize[0] > 128 || map.tileSize[1] < 8 || map.tileSize[1] > 128)
        fail(name + ": tiles must be 8..128 pixels.");
    if (map.columns < 1 || map.columns > 64 || map.rows < 1 || map.rows > 64) fail(name + ": tileset grid must be 1..64.");
    std::vector<std::uint16_t> cells;
    std::uint16_t highest = 1;
    for (int y = 0; y < map.height; y++) {
        for (int x = 0; x < map.width; x++) {
            cells.push_back(map.cell(x, y));
            highest = std::max(highest, cells.back());
        }
    }
    if (highest > map.columns * map.rows || highest > P2E_MAX_TILES) fail(name + ": a cell uses a tile the tileset does not have.");
    std::vector<std::uint8_t> flags = map.flags;
    flags.resize(highest, 0);
    P2eTilemapHeader h{};
    h.magic = P2E_TILEMAP_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.width = static_cast<std::uint32_t>(map.width);
    h.height = static_cast<std::uint32_t>(map.height);
    h.tile_width = static_cast<std::uint32_t>(map.tileSize[0]);
    h.tile_height = static_cast<std::uint32_t>(map.tileSize[1]);
    h.columns = static_cast<std::uint32_t>(map.columns);
    h.rows = static_cast<std::uint32_t>(map.rows);
    h.tile_count = highest;
    Bytes b(sizeof h, 0);
    h.cell_offset = append(b, cells.data(), cells.size());
    h.flag_offset = append(b, flags.data(), flags.size());
    put(b, 0, h);
    return b;
}

// Collects the assets and scenes reachable from the start scene into one PAK.
// The navigation grid (contract C12). It asks the runtime's own queries about
// the cooked static collision, so it and the movement code agree about what is
// solid: the two body spheres of fps.c, the step height and the slope limit.
class NavProbe {
public:
    NavProbe(const Bytes& collision, const P2eFpsPlayer& player) : body(player), data((collision.size() + 15) / 16)
    {
        std::memcpy(data.data(), collision.data(), collision.size());
        entry.size = static_cast<std::uint32_t>(collision.size());
        pak.data = reinterpret_cast<const std::uint8_t*>(data.data());
        pak.size = collision.size();
        pak.entries = &entry;
        world.pak = &pak;
        world.scene = &scene; // collision is entry 0, and there are no moving boxes
    }
    NavProbe(const NavProbe&) = delete;
    bool floor(float x, float top, float z, float reach, float& y, float& up) const
    {
        return navigationFloor(world, x, top, z, reach, y, up);
    }


    // Can the walker go straight from a to b? `height` is the floor at a, and
    // on success the floor it arrives on at b.
    bool walk(float ax, float az, float bx, float bz, float& height) const
    {
        constexpr float kSpacing = 0.125f, kMargin = 0.002f;
        const float steepest = std::sqrt(1 - P2E_GROUND_NORMAL * P2E_GROUND_NORMAL) / P2E_GROUND_NORMAL;
        const float dx = bx - ax, dz = bz - az, length = std::sqrt(dx * dx + dz * dz);
        const int samples = std::max(1, static_cast<int>(std::ceil(length / kSpacing)));
        // A sample may rise or fall by a step, or by what the steepest slope does.
        const float window = std::max(body.step_height, length / samples * steepest) + kMargin;
        float h = height, px = ax, pz = az;
        for (int i = 1; i <= samples; i++) {
            const float x = ax + dx * i / samples, z = az + dz * i / samples;
            float next, up;
            if (!navigationFloor(world, x, h + window, z, 2 * window, next, up)) return false;
            // More than a step is only ground on a slope.
            if (up > 0.999f && std::fabs(next - h) > body.step_height + kMargin) return false;
            if (!navigationClear(world, body, px, pz, x, z, std::max(h, next))) return false;
            h = next;
            px = x;
            pz = z;
        }
        height = h;
        return true;
    }

private:
    struct alignas(16) Block { unsigned char bytes[16]; };
    P2eFpsPlayer body;
    std::vector<Block> data;
    P2ePakEntry entry{};
    P2ePak pak{};
    P2eSceneHeader scene{};
    P2eWorld world{};
};

struct NavGrid {
    Bytes bytes;        // P2eNavGrid and its cells; empty if none could be made
    std::string problem; // why not
    std::size_t stacked = 0; // edges that led to another floor over or under a cell
};

// Floods out from the player start. `feet` is where the player stands there.
NavGrid navGrid(const Bytes& collision, const P2eFpsPlayer& player, const float feet[3])
{
    NavGrid out;
    P2eCollisionHeader level;
    std::memcpy(&level, collision.data(), sizeof level);
    const auto* corners = reinterpret_cast<const float*>(collision.data() + level.triangle_offset);
    float lo[2] = {feet[0], feet[2]}, hi[2] = {feet[0], feet[2]};
    for (std::size_t i = 0; i < std::size_t(level.triangle_count) * 3; i++) {
        for (int k = 0; k < 2; k++) {
            lo[k] = std::min(lo[k], corners[i * 3 + 2 * k]);
            hi[k] = std::max(hi[k], corners[i * 3 + 2 * k]);
        }
    }
    P2eNavGrid grid{};
    int width = 0, depth = 0;
    for (float cell = P2E_NAV_MIN_CELL; cell <= P2E_NAV_MAX_CELL; cell *= 2) {
        for (int k = 0; k < 2; k++) grid.origin[k] = std::floor(lo[k] / cell) * cell;
        grid.cell_size = cell;
        width = std::max(1, static_cast<int>(std::ceil((hi[0] - grid.origin[0]) / cell)));
        depth = std::max(1, static_cast<int>(std::ceil((hi[1] - grid.origin[1]) / cell)));
        if (width <= int(P2E_NAV_MAX_SIDE) && depth <= int(P2E_NAV_MAX_SIDE)) break;
    }
    if (width > int(P2E_NAV_MAX_SIDE) || depth > int(P2E_NAV_MAX_SIDE)) {
        out.problem = "the level is too large for the navigation grid (at most " +
                      std::to_string(int(P2E_NAV_MAX_SIDE * P2E_NAV_MAX_CELL)) + " units across)";
        return out;
    }
    grid.width = static_cast<std::uint16_t>(width);
    grid.height = static_cast<std::uint16_t>(depth);

    const NavProbe probe(collision, player);
    float start, up;
    if (!probe.floor(feet[0], feet[1] + player.step_height + 0.002f, feet[2], 100, start, up)) {
        out.problem = "the player does not start above a walkable floor";
        return out;
    }
    const std::size_t cells = std::size_t(width) * depth;
    std::vector<float> floors(cells);
    std::vector<std::uint8_t> reached(cells, 0), done(cells, 0), links(cells, 0);
    std::vector<std::uint32_t> queue;
    const auto centre = [&](int x, int z, float& cx, float& cz) {
        cx = grid.origin[0] + (static_cast<float>(x) + 0.5f) * grid.cell_size;
        cz = grid.origin[1] + (static_cast<float>(z) + 0.5f) * grid.cell_size;
    };
    // Seed with the cells around the start that it can walk to.
    const int sx = static_cast<int>(std::floor((feet[0] - grid.origin[0]) / grid.cell_size));
    const int sz = static_cast<int>(std::floor((feet[2] - grid.origin[1]) / grid.cell_size));
    for (int z = std::max(0, sz - 1); z <= std::min(depth - 1, sz + 1); z++) {
        for (int x = std::max(0, sx - 1); x <= std::min(width - 1, sx + 1); x++) {
            float cx, cz, h = start;
            centre(x, z, cx, cz);
            if (!probe.walk(feet[0], feet[2], cx, cz, h)) continue;
            const std::size_t at = std::size_t(z) * width + x;
            floors[at] = h;
            reached[at] = 1;
            queue.push_back(static_cast<std::uint32_t>(at));
        }
    }
    if (queue.empty()) {
        out.problem = "the player starts where the navigation grid has no room for it";
        return out;
    }
    static const int step[8][2] = P2E_NAV_STEP;
    for (std::size_t next = 0; next < queue.size(); next++) {
        const std::uint32_t at = queue[next];
        const int x = static_cast<int>(at) % width, z = static_cast<int>(at) / width;
        float ax, az;
        centre(x, z, ax, az);
        done[at] = 1;
        for (int d = 0; d < 8; d++) {
            const int nx = x + step[d][0], nz = z + step[d][1];
            if (nx < 0 || nz < 0 || nx >= width || nz >= depth) continue;
            const std::size_t to = std::size_t(nz) * width + nx;
            // Tried from that side, unless the two are on different floors: a
            // way down may lead over or under a floor reached first.
            if (done[to] && std::fabs(floors[to] - floors[at]) <= player.step_height) continue;
            float bx, bz, h = floors[at];
            centre(nx, nz, bx, bz);
            if (!probe.walk(ax, az, bx, bz, h)) continue;
            if (!reached[to]) {
                floors[to] = h;
                reached[to] = 1;
                queue.push_back(static_cast<std::uint32_t>(to));
            } else if (std::fabs(floors[to] - h) > player.step_height + 0.01f) {
                out.stacked++;
                continue;
            }
            links[at] |= static_cast<std::uint8_t>(1u << d);
            links[to] |= static_cast<std::uint8_t>(1u << ((d + 4) % 8));
        }
    }
    std::vector<std::int16_t> heights(cells, P2E_NAV_BLOCKED);
    for (std::size_t i = 0; i < cells; i++) {
        if (!reached[i]) continue;
        const float cm = std::round(floors[i] * 100);
        if (!(cm > -32767 && cm < 32767)) {
            out.problem = "navigation floors must be within 327 units of height zero";
            return out;
        }
        heights[i] = static_cast<std::int16_t>(cm);
    }
    out.bytes.resize(sizeof grid + cells * 3);
    put(out.bytes, 0, grid);
    std::memcpy(out.bytes.data() + sizeof grid, heights.data(), cells * 2);
    std::memcpy(out.bytes.data() + sizeof grid + cells * 2, links.data(), cells);
    return out;
}

using DataJson = nlohmann::ordered_json;

struct GameDataSource {
    P2eDataHeader header{};
    std::vector<P2eDataItem> items;
    std::vector<P2eDataQuest> quests;
    std::vector<P2eDataDialogue> dialogues;
    std::vector<P2eDataNode> nodes;
    std::string strings;
    std::set<std::uint32_t> glyphs;

    static const DataJson& list(const DataJson& value, std::size_t min, std::size_t max)
    {
        if (!value.is_array()) fail("Expected an array.");
        if (value.size() < min || value.size() > max)
            fail("Expected " + std::to_string(min) + ".." + std::to_string(max) + " records.");
        return value;
    }

    static std::int32_t integer(const DataJson& value, std::int32_t min, std::int32_t max)
    {
        if (value.is_number_unsigned()) {
            const auto n = value.get<std::uint64_t>();
            if (n <= static_cast<std::uint64_t>(max) && (min <= 0 || n >= static_cast<std::uint64_t>(min)))
                return static_cast<std::int32_t>(n);
        } else if (value.is_number_integer()) {
            const auto n = value.get<std::int64_t>();
            if (n >= min && n <= max) return static_cast<std::int32_t>(n);
        }
        fail("Expected an integer in " + std::to_string(min) + ".." + std::to_string(max) + ".");
    }

    static Id identifier(const DataJson& value)
    {
        if (value.is_string()) return idFromString(value.get<std::string>());
        if (value.is_number_unsigned()) return value.get<Id>();
        fail("Expected an unsigned ID or a 16-digit hexadecimal string.");
    }

    std::uint16_t string(const DataJson& value)
    {
        const auto& text = value.get_ref<const std::string&>();
        if (text.size() > P2E_DATA_STRING) fail("A string exceeds 127 UTF-8 bytes.");
        if (text.find('\0') != std::string::npos) fail("A string contains an embedded NUL.");
        const char* p = text.data();
        const char* end = p + text.size();
        while (p != end) {
            const auto code = p2e_utf8_next(&p, end);
            if (code == P2E_UTF8_INVALID) fail("Invalid UTF-8.");
            if (code != '\n') glyphs.insert(code);
        }
        if (strings.size() + text.size() + 1 > P2E_DATA_STRINGS) fail("Game strings exceed 32 KiB.");
        const auto offset = static_cast<std::uint16_t>(strings.size());
        strings += text;
        strings.push_back('\0');
        return offset;
    }

    template <class Function>
    static void records(const DataJson& parent, const char* field, std::size_t min, std::size_t max,
                        Function function)
    {
        const auto it = parent.find(field);
        try {
            if (!parent.is_object()) fail("Expected an object.");
            if (it == parent.end() && min == 0) return;
            list(parent.at(field), min, max);
        } catch (const std::exception& e) {
            fail(std::string(field) + ": " + e.what());
        }
        for (std::size_t i = 0; i < it->size(); ++i) {
            try {
                function((*it)[i], i);
            } catch (const std::exception& e) {
                fail(std::string(field) + "[" + std::to_string(i) + "]: " + e.what());
            }
        }
    }

    static P2eDataKey key(const DataJson& value, std::set<Id>& ids, std::set<std::uint32_t>& names)
    {
        const auto id = identifier(value.at("id"));
        if (!id || !ids.insert(id).second) fail("Zero or duplicate ID.");
        const auto& name = value.at("name").get_ref<const std::string&>();
        const auto letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
        if (name.empty() || name.size() > 31 || !letter(name.front()) ||
            !std::all_of(name.begin(), name.end(), [&](char c) { return letter(c) || (c >= '0' && c <= '9'); }))
            fail("Name must be an identifier of 1..31 bytes.");
        const auto hash = p2e_hash(name.c_str());
        if (!names.insert(hash).second) fail("Duplicate name or name hash for " + name + ".");
        return {id, hash, {}};
    }

    template<class T>
    static std::uint16_t target(const std::vector<T>& table, const DataJson& value)
    {
        const Id id = identifier(value);
        const auto found = std::find_if(table.begin(), table.end(), [=](const T& record) { return record.key.id == id; });
        if (found == table.end()) fail("Missing target " + idToString(id) + ".");
        return static_cast<std::uint16_t>(found - table.begin());
    }

    std::uint8_t operations(const DataJson& parent, const char* field, P2eDataOperation* output, bool condition)
    {
        static constexpr const char* conditions[] = {"item_at_least", "stage_equal", "stage_at_least",
                                                      "var_equal", "var_at_least"};
        static constexpr const char* effects[] = {"give", "take", "set_stage", "set_var", "add_var"};
        const auto* kinds = condition ? conditions : effects;
        std::uint8_t count = 0;
        records(parent, field, 0, P2E_DATA_OPERATIONS, [&](const DataJson& value, std::size_t i) {
            auto& op = output[i];
            const auto kind = value.at("kind").get<std::string>();
            for (unsigned j = 0; j < 5; ++j)
                if (kind == kinds[j]) op.kind = static_cast<std::uint8_t>(j + 1);
            if (!op.kind) fail("Unknown operation " + kind + ".");
            const auto& ref = value.at("target");
            const auto& amount = value.at("value");
            if (op.kind <= (condition ? int(P2E_ITEM_AT_LEAST) : int(P2E_TAKE_ITEM))) {
                op.target = target(items, ref);
                op.value = integer(amount, 1, 255);
            } else if (op.kind <= P2E_SET_STAGE) {
                op.target = target(quests, ref);
                op.value = integer(amount, 0, 255);
                if (op.value != 255 && op.value > quests[op.target].stages) fail("Missing quest stage.");
            } else {
                op.target = static_cast<std::uint16_t>(integer(ref, 0, P2E_VARS - 1));
                op.value = integer(amount, INT32_MIN, INT32_MAX);
            }
            ++count;
        });
        return count;
    }

    static std::uint16_t next(const DataJson& record, std::size_t nodes)
    {
        const auto value = record.find("next");
        if (value == record.end() || value->is_null()) return P2E_DATA_END;
        return static_cast<std::uint16_t>(integer(*value, 0, static_cast<std::int32_t>(nodes - 1)));
    }

    explicit GameDataSource(std::string_view source)
    {
        if (source.empty()) return;
        try {
            const DataJson root = DataJson::parse(source);
            std::set<Id> ids;
            std::set<std::uint32_t> names;
            records(root, "items", 0, P2E_DATA_ITEMS, [&](const DataJson& value, std::size_t) {
                P2eDataItem item{};
                item.key = key(value, ids, names);
                item.title = string(value.at("title"));
                item.description = string(value.at("description"));
                item.maximum = static_cast<std::uint8_t>(integer(value.at("max_count"), 1, 255));
                const auto slot = value.at("slot").get<std::string>();
                if (slot == "weapon") item.slot = P2E_SLOT_WEAPON;
                else if (slot == "armor") item.slot = P2E_SLOT_ARMOR;
                else if (slot == "accessory") item.slot = P2E_SLOT_ACCESSORY;
                else if (slot != "none") fail("Unknown equipment slot " + slot + ".");
                items.push_back(item);
            });
            names.clear();
            records(root, "quests", 0, P2E_DATA_QUESTS, [&](const DataJson& value, std::size_t) {
                P2eDataQuest quest{};
                quest.key = key(value, ids, names);
                quest.title = string(value.at("title"));
                records(value, "stages", 1, P2E_DATA_STAGES, [&](const DataJson& journal, std::size_t i) {
                    quest.journal[i] = string(journal);
                    ++quest.stages;
                });
                quests.push_back(quest);
            });
            names.clear();
            records(root, "dialogues", 0, P2E_DATA_DIALOGUES, [&](const DataJson& value, std::size_t) {
                P2eDataDialogue dialogue{};
                dialogue.key = key(value, ids, names);
                dialogue.first_node = static_cast<std::uint16_t>(nodes.size());
                const std::size_t total = value.at("nodes").size();
                records(value, "nodes", 1, P2E_DATA_LOCAL_NODES, [&](const DataJson& entry, std::size_t) {
                    if (nodes.size() == P2E_DATA_NODES) fail("More than 512 nodes in the project.");
                    P2eDataNode node{};
                    node.speaker = string(entry.at("speaker"));
                    node.text = string(entry.at("text"));
                    node.next = next(entry, total);
                    node.effect_count = operations(entry, "effects", node.effects, false);
                    records(entry, "choices", 0, P2E_DATA_CHOICES, [&](const DataJson& option, std::size_t i) {
                        auto& choice = node.choices[i];
                        choice.text = string(option.at("text"));
                        choice.next = next(option, total);
                        choice.condition_count = operations(option, "conditions", choice.conditions, true);
                        choice.effect_count = operations(option, "effects", choice.effects, false);
                        ++node.choice_count;
                    });
                    nodes.push_back(node);
                    ++dialogue.nodes;
                });
                dialogues.push_back(dialogue);
            });
        } catch (const std::exception& e) {
            fail(std::string("data/game.p2data: ") + e.what());
        }
        header = {P2E_DATA_MAGIC, static_cast<std::uint16_t>(items.size()),
                  static_cast<std::uint16_t>(quests.size()), static_cast<std::uint16_t>(dialogues.size()),
                  static_cast<std::uint16_t>(nodes.size()), static_cast<std::uint16_t>(strings.size()), 0};
    }

    Bytes blob() const
    {
        Bytes result;
        const auto copy = [&](const void* data, std::size_t size) {
            if (!size) return;
            const auto* start = static_cast<const std::uint8_t*>(data);
            result.insert(result.end(), start, start + size);
        };
        copy(&header, sizeof header);
        copy(items.data(), items.size() * sizeof(P2eDataItem));
        copy(quests.data(), quests.size() * sizeof(P2eDataQuest));
        copy(dialogues.data(), dialogues.size() * sizeof(P2eDataDialogue));
        copy(nodes.data(), nodes.size() * sizeof(P2eDataNode));
        copy(strings.data(), strings.size());
        return result;
    }
};

std::size_t meshVertexCount(const Bytes& blob)
{
    P2eMeshHeader h;
    std::memcpy(&h, blob.data(), sizeof h);
    return h.vertex_count;
}

struct Cooker {
    static bool flat2d(const Entity& e) { return e.is2D(); }
    const Project& project;
    CookCache* cache;
    const GameDataSource& gameData;
    CookResult result;
    std::vector<Bytes> blobs;
    std::vector<std::uint32_t> types;
    std::map<Id, std::uint32_t> entryOf;            // assets, keyed like the cache
    std::map<std::string, std::uint32_t> sceneOf;   // scene path to entry
    std::vector<std::pair<std::string, std::uint32_t>> pending;
    // Per entry, where it is used: the scene's entry and the sector of the
    // entity that uses it (0: none), as place() packs them.
    std::vector<std::set<std::uint32_t>> users;
    std::uint32_t current = 0; // entry of the scene being cooked
    std::uint32_t sector = 0;  // 1 + the sector of the entity being cooked, or 0
    static constexpr std::uint32_t kPlaces = P2E_MAX_SECTORS + 1u;
    std::uint32_t place() const { return current * kPlaces + sector; }
    std::uint32_t requiredModules = 0;
    CookCache* models = nullptr;                // never null while cooking
    std::vector<CookedSector> sectorsCooked;    // of the scene just cooked
    const std::set<Id>* withoutAtlas = nullptr; // models whose atlas does not fit

    std::uint32_t add(std::uint32_t type, Id id, const std::string& name, Bytes blob)
    {
        const auto index = static_cast<std::uint32_t>(blobs.size());
        users.push_back({place()});
        blobs.push_back(std::move(blob));
        types.push_back(type);
        result.assets.push_back({id, name, 0});
        return index;
    }

    void require(Feature feature, const std::string& what)
    {
        static_assert(kFeature2D == P2E_MODULE_2D && kFeature3D == P2E_MODULE_3D &&
                      kFeatureAudio == P2E_MODULE_AUDIO && kFeatureMusicStream == P2E_MODULE_MUSIC_STREAM &&
                      kFeatureSkinning == P2E_MODULE_SKINNING && kFeatureSectors == P2E_MODULE_SECTORS &&
                      kFeatureParticles == P2E_MODULE_PARTICLES && kFeatureVehicles == P2E_MODULE_VEHICLES);
        requiredModules |= feature;
        if (project.features & feature) return;
        for (const FeatureInfo& f : kFeatures)
            if (f.bit == feature) fail(what + ", but the project has the " + f.title + " feature turned off.");
    }

    std::uint32_t asset(Id id, AssetType type, const std::string& user, bool loop = false)
    {
        if (id == 0 && type != AssetType::Mesh) return P2E_NONE;
        if (type == AssetType::Sound) require(kFeatureAudio, user + " uses a sound");
        const Asset* a = project.findAsset(id);
        const char* kind = type == AssetType::Mesh ? "mesh " : type == AssetType::Sound ? "sound " : "texture ";
        if (!a || a->type != type) fail(user + " references a missing " + kind + idToString(id) + ".");
        // An effect that loops is the looping copy, and it stays in sound memory.
        if (type == AssetType::Sound && !loop && a->loops) {
            const std::uint32_t entry = asset(id, type, user, true);
            const std::size_t bytes = reinterpret_cast<const P2eSoundHeader*>(blobs[entry].data())->data_size;
            if (bytes > P2E_STREAM_SOUND_BYTES)
                fail(user + ": " + a->name + " has Loops on, so it stays in sound memory and may be at most " +
                     std::to_string(P2E_STREAM_SOUND_BYTES / 1024) + " KiB cooked. It is " +
                     std::to_string((bytes + 1023) / 1024) + " KiB.");
            return entry;
        }
        const Id key = loop ? ~id : id; // a sound used as music needs its own, looping copy
        if (const auto it = entryOf.find(key); it != entryOf.end()) {
            users[it->second].insert(place());
            return it->second;
        }
        const std::string file = a->path.empty() ? std::string() : (project.root / a->path).string();
        Bytes blob;
        if (cache && cache->blobs.count(key)) blob = cache->blobs.at(key);
        else if (type == AssetType::Mesh) blob = meshBlob(id == kBuiltinCube   ? cubeVertices()
                                                        : id == kBuiltinQuad ? quadVertices()
                                                                             : loadMesh(file, a->name, result.warnings),
                                                        false);
        else if (type == AssetType::Sound) blob = soundBlob(file, loop, a->loops);
        else if (id == kBuiltinChecker) blob = textureBlob(checkerImage());
        else if (id == kBuiltinBadge) blob = textureBlob(badgeImage());
        else if (id == kBuiltinFont) blob = textureBlob(fontImage());
        else blob = textureBlob(loadImage(file, a->name, result.warnings), a->format, a->name, &result.warnings);
        if (cache) cache->blobs.emplace(key, blob);
        const std::uint32_t index = add(type == AssetType::Mesh ? P2E_ASSET_MESH : type == AssetType::Sound ? P2E_ASSET_SOUND : P2E_ASSET_TEXTURE,
                                        id, a->name, std::move(blob));
        entryOf[key] = index;
        return index;
    }

    void warnOnce(const std::string& message)
    {
        if (std::find(result.warnings.begin(), result.warnings.end(), message) == result.warnings.end())
            result.warnings.push_back(message);
    }

    const ModelSurfaces& surfacesOf(const Asset& a)
    {
        auto& slot = models->models[a.id];
        if (!slot) {
            auto out = std::make_shared<ModelSurfaces>();
            out->vertices = a.id == kBuiltinCube   ? cubeVertices()
                            : a.id == kBuiltinQuad ? quadVertices()
                                                   : loadMesh(project.root / a.path, a.name, out->warnings, &out->surfaces);
            slot = std::move(out);
        }
        return *slot;
    }

    // The atlas of a model, built once. `several` is false for one that is
    // cooked as it always was.
    const ModelAtlas& atlasOf(const Asset& a)
    {
        auto& slot = models->atlases[a.id];
        if (!slot) {
            auto out = std::make_shared<ModelAtlas>();
            if (isGltf(a.path) && gltfImageCount(project.root / a.path) >= 2) {
                out->several = true;
                const ModelSurfaces& model = surfacesOf(a);
                if (buildAtlas(model.surfaces, out->atlas, out->note, out->problem)) {
                    std::vector<Vertex> moved = model.vertices;
                    mapToAtlas(out->atlas, model.surfaces, moved, out->problem);
                }
            }
            slot = std::move(out);
        }
        return *slot;
    }

    static Id derived(const char* what, Id a, Id b)
    {
        return fnv1a64(std::string(what) + idToString(a) + idToString(b));
    }

    // Why this renderer cannot draw its model's atlas, or nothing.
    std::string atlasProblem(const MeshRenderer& v, const ModelAtlas& atlas, bool baked)
    {
        if (!atlas.problem.empty()) return atlas.problem;
        if (baked && v.tiling > 0) return "the renderer is Baked with Tiling (m)";
        for (std::size_t level = 0; level < v.lods.size() && v.lods[level].mesh; level++) {
            const Asset* a = project.findAsset(v.lods[level].mesh);
            if (!a || a->type != AssetType::Mesh) return {}; // the cook fails on it
            const ModelSurfaces& model = surfacesOf(*a);
            std::vector<Vertex> moved = model.vertices;
            std::string why;
            if (!mapToAtlas(atlas.atlas, model.surfaces, moved, why))
                return "the level of detail " + a->name + " " + why;
        }
        return {};
    }

    struct AtlasDraw {
        const Asset* model;
        const ModelAtlas* atlas;
        std::uint32_t texture;
    };

    // The atlas a mesh renderer without a texture draws, if its model has one
    // and it can be shown; otherwise the instance is cooked as before.
    std::optional<AtlasDraw> atlasFor(const Entity& e, const MeshRenderer& v, bool baked)
    {
        if (v.texture) return std::nullopt;
        const Asset* a = project.findAsset(v.mesh);
        if (!a || a->type != AssetType::Mesh || (withoutAtlas && withoutAtlas->count(a->id))) return std::nullopt;
        const ModelAtlas& atlas = atlasOf(*a);
        if (!atlas.several) return std::nullopt;
        const std::string why = atlasProblem(v, atlas, baked);
        if (!why.empty()) {
            const std::string what = a->name + " has several textures, but ";
            const std::string subject = why.rfind("has ", 0) == 0 || why.rfind("uses ", 0) == 0 ? "it " : "";
            warnOnce(e.name + ": " + what + subject + why + ". It is drawn without a texture.");
            return std::nullopt;
        }
        const Id key = derived("atlas", a->id, a->id);
        const std::string name = a->name + " (atlas)";
        if (!atlas.note.empty()) warnOnce(a->name + ": " + atlas.note);
        if (surfacesOf(*a).surfaces.mixedModes)
            warnOnce(a->name + ": its materials differ in alpha mode or double-sidedness; the mesh renderer's settings apply to all of them.");
        if (const auto it = entryOf.find(key); it != entryOf.end()) {
            users[it->second].insert(place());
            return AtlasDraw{a, &atlas, it->second};
        }
        Bytes blob;
        if (models->blobs.count(key)) blob = models->blobs.at(key);
        else {
            blob = textureBlob({atlas.atlas.width, atlas.atlas.height, atlas.atlas.rgba}, a->format, name, &result.warnings);
            models->blobs.emplace(key, blob);
        }
        // The model's ID, as a font atlas has its font's: the budget window
        // then offers the format setting that applies.
        const std::uint32_t index = add(P2E_ASSET_TEXTURE, a->id, name, std::move(blob));
        entryOf[key] = index;
        return AtlasDraw{a, &atlas, index};
    }

    // A copy of a mesh with its UVs in `draw`'s atlas.
    std::uint32_t atlasMesh(const AtlasDraw& draw, Id mesh)
    {
        const Asset* a = project.findAsset(mesh);
        if (!a || a->type != AssetType::Mesh) return asset(mesh, AssetType::Mesh, draw.model->name); // fails
        const Id key = derived("atlas-mesh", mesh, draw.model->id);
        const ModelSurfaces& model = surfacesOf(*a);
        for (const auto& warning : model.warnings) warnOnce(warning);
        if (const auto it = entryOf.find(key); it != entryOf.end()) {
            users[it->second].insert(place());
            return it->second;
        }
        Bytes blob;
        if (models->blobs.count(key)) blob = models->blobs.at(key);
        else {
            std::vector<Vertex> moved = model.vertices;
            std::string why;
            if (!mapToAtlas(draw.atlas->atlas, model.surfaces, moved, why)) fail(a->name + " " + why + "."); // checked before
            blob = meshBlob(std::move(moved), false);
            models->blobs.emplace(key, blob);
        }
        const std::uint32_t index = add(P2E_ASSET_MESH, key, a->name + " (atlas UVs)", std::move(blob));
        entryOf[key] = index;
        return index;
    }

    // The sound of a Player or Trigger field, which is played once.
    std::uint32_t oneShot(Id id, const std::string& user, const char* field)
    {
        const std::uint32_t entry = asset(id, AssetType::Sound, user);
        if (const Asset* a = id ? project.findAsset(id) : nullptr; a && a->loops)
            result.warnings.push_back(user + ": " + a->name + " has Loops on, so it will not play as the " + field + ".");
        return entry;
    }

    // The skin of a mesh asset, cooked once: its entry, or P2E_NONE with the
    // reason it cannot be animated.
    struct CookedSkin {
        std::uint32_t entry = P2E_NONE;
        std::string problem;
        std::vector<std::string> clips;
        std::vector<std::uint32_t> frames; // per clip
        std::vector<std::string> joints;   // names, in the cooked order
        std::size_t roots = 0;
    };
    std::map<Id, CookedSkin> skinOf;

    const CookedSkin& skinAsset(Id id)
    {
        if (const auto it = skinOf.find(id); it != skinOf.end()) {
            if (it->second.entry != P2E_NONE) users[it->second.entry].insert(place());
            return it->second;
        }
        CookedSkin& out = skinOf[id];
        const Asset* a = project.findAsset(id); // asset() has checked that it is a mesh
        if (a->path.empty()) {
            out.problem = "has no skin";
            return out;
        }
        const auto file = project.root / a->path;
        const SkinImport source = loadSkin(file, a->name);
        out.problem = source.problem;
        out.clips = source.clips;
        out.frames = source.frames;
        out.joints = source.jointNames;
        out.roots = source.roots;
        if (!out.problem.empty()) return out;
        std::vector<std::string> ignored; // asset() has reported them
        std::vector<Vertex> order;
        meshBlob(loadMesh(file, a->name, ignored), false, &order);
        if (order.size() > P2E_MAX_SKINNED_VERTICES) {
            out.problem = "has " + std::to_string(order.size()) + " vertices; skinned meshes have at most " +
                          std::to_string(P2E_MAX_SKINNED_VERTICES);
            return out;
        }
        out.entry = add(P2E_ASSET_SKIN, id, a->name + " (skin)", skinBlob(source, order));
        return out;
    }

    // A Skin component's events as cooked: sorted by clip, then time, the time a
    // whole number of the runtime's clip ticks. Empty for a mesh that cannot be
    // animated, which is reported elsewhere.
    static std::vector<P2eSkinEvent> skinEventsOf(const Skin& skin, const CookedSkin& cooked, const std::string& entity)
    {
        std::vector<P2eSkinEvent> out;
        if (skin.events.size() > P2E_MAX_SKIN_EVENTS)
            fail(entity + " has " + std::to_string(skin.events.size()) + " animation events; a Skin has at most " +
                 std::to_string(P2E_MAX_SKIN_EVENTS) + ".");
        if (!cooked.problem.empty()) return out;
        for (const SkinEvent& event : skin.events) {
            const std::string what = entity + ": the event " + event.name;
            if (event.name.empty() || event.name.size() > 31 || event.name.find('\0') != std::string::npos)
                fail(entity + ": an animation event needs a name of 1 to 31 bytes.");
            auto at = cooked.clips.begin();
            if (!event.clip.empty()) at = std::find(cooked.clips.begin(), cooked.clips.end(), event.clip);
            if (at == cooked.clips.end())
                fail(what + (event.clip.empty() ? " needs a clip, and the mesh has none." : " names no clip of the mesh: " + event.clip + "."));
            const auto clip = static_cast<std::uint32_t>(at - cooked.clips.begin());
            const float length = static_cast<float>(cooked.frames[clip] - 1) / P2E_SKIN_RATE;
            if (!(event.time >= 0 && event.time <= length + 0.0001f)) {
                char text[96];
                std::snprintf(text, sizeof text, " is at %.3f s, outside the clip %.31s of %.3f s.", event.time, at->c_str(), length);
                fail(what + text);
            }
            const auto ticks = std::lround(std::min(event.time, length) * static_cast<float>(P2E_SKIN_TICKS));
            out.push_back({clip, static_cast<float>(ticks) / static_cast<float>(P2E_SKIN_TICKS), p2e_hash(event.name.c_str())});
        }
        std::stable_sort(out.begin(), out.end(), [](const P2eSkinEvent& a, const P2eSkinEvent& b) {
            return a.clip != b.clip ? a.clip < b.clip : a.time < b.time;
        });
        return out;
    }

    std::uint32_t fontAsset(Id id, const std::set<std::uint32_t>& codes)
    {
        const Asset* asset = project.findAsset(id);
        if (!asset || asset->type != AssetType::Font || !std::filesystem::is_regular_file(project.root / asset->path))
            fail("Missing font " + idToString(id) + ".");
        RasterFont font = rasterFont(project.root / asset->path, codes);
        P2eFontHeader header{};
        header.magic = P2E_FONT_MAGIC;
        header.glyph_count = static_cast<std::uint32_t>(font.glyphs.size());
        header.atlas = add(P2E_ASSET_TEXTURE, id, asset->name + " (atlas)", std::move(font.atlas));
        header.line_height = kFontLineHeight;
        Bytes blob(sizeof header, 0);
        put(blob, 0, header);
        append(blob, font.glyphs.data(), font.glyphs.size());
        return add(P2E_ASSET_FONT, id, asset->name, std::move(blob));
    }

    std::uint32_t sceneEntry(const std::string& path, const std::string& user)
    {
        if (const auto it = sceneOf.find(path); it != sceneOf.end()) return it->second;
        if (!std::filesystem::exists(project.root / path)) fail(user + " leads to a missing scene: " + path);
        const std::uint32_t index = add(P2E_ASSET_SCENE, sceneId(path), path, {});
        sceneOf[path] = index;
        pending.emplace_back(path, index);
        return index;
    }

    // Orders instances so that neighbours are culled together and, among them,
    // equal materials are drawn in a row. Ones that travel get clusters of their
    // own: they would stretch the boxes of the rest. So does each sector, whose
    // instances come and go together.
    static void arrange(std::vector<P2eMeshInstance>& meshes, std::vector<P2eCluster>& clusters, const std::vector<P2eMat4>& world,
                        const std::vector<std::uint8_t>& travels, const std::vector<std::uint32_t>& sectorOf)
    {
        constexpr std::size_t kLeaf = 16;
        const auto material = [&](const P2eMeshInstance& a, const P2eMeshInstance& b) {
            return std::tie(a.flags, a.texture, a.mesh, a.entity) < std::tie(b.flags, b.texture, b.mesh, b.entity);
        };
        if (meshes.size() <= kLeaf) {
            std::sort(meshes.begin(), meshes.end(), material);
            return;
        }
        std::vector<P2eMeshInstance> out;
        const std::function<void(std::vector<P2eMeshInstance>&, std::size_t, std::size_t)> split =
            [&](std::vector<P2eMeshInstance>& list, std::size_t first, std::size_t end) {
                const auto begin = list.begin() + static_cast<std::ptrdiff_t>(first), stop = list.begin() + static_cast<std::ptrdiff_t>(end);
                if (end - first <= kLeaf) {
                    std::sort(begin, stop, material);
                    clusters.push_back({static_cast<std::uint32_t>(out.size()), static_cast<std::uint32_t>(end - first)});
                    out.insert(out.end(), begin, stop);
                    return;
                }
                float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
                for (auto it = begin; it != stop; ++it)
                    for (int k = 0; k < 3; k++) {
                        lo[k] = std::min(lo[k], world[it->entity].m[12 + k]);
                        hi[k] = std::max(hi[k], world[it->entity].m[12 + k]);
                    }
                int axis = 0;
                for (int k = 1; k < 3; k++)
                    if (hi[k] - lo[k] > hi[axis] - lo[axis]) axis = k;
                std::sort(begin, stop, [&](const P2eMeshInstance& a, const P2eMeshInstance& b) {
                    const float x = world[a.entity].m[12 + axis], y = world[b.entity].m[12 + axis];
                    return x != y ? x < y : a.entity < b.entity;
                });
                // Halves in whole leaves, so few clusters are left partly empty.
                const std::size_t middle = first + (end - first + kLeaf - 1) / kLeaf / 2 * kLeaf;
                split(list, first, middle);
                split(list, middle, end);
            };
        for (std::uint32_t part = 0; part <= P2E_MAX_SECTORS; part++) {
            std::vector<P2eMeshInstance> still, moving;
            for (const auto& m : meshes)
                if (sectorOf[m.entity] == part) (travels[m.entity] ? moving : still).push_back(m);
            if (!still.empty()) split(still, 0, still.size());
            if (!moving.empty()) split(moving, 0, moving.size());
        }
        meshes = std::move(out);
    }

    Bytes scene(const Scene& source, std::vector<Id>& entityIds)
    {
        if (source.entities.size() > P2E_MAX_ENTITIES) fail("Too many entities.");
        std::map<Id, std::set<std::uint32_t>> fontGlyphs;
        std::map<Id, std::uint32_t> fonts;
        for (const Entity& entity : source.entities) {
            if (!entity.text) continue;
            const Text& text = *entity.text;
            if (text.font && text.text.size() >= P2E_TEXT_CAPACITY)
                fail(entity.name + ": text exceeds 127 UTF-8 bytes.");
            if (text.text.find('\0') != std::string::npos)
                fail(entity.name + ": text contains an embedded NUL.");
            if (text.font) {
                auto& codes = fontGlyphs[text.font];
                codes.insert('?');
                collectGlyphs(text.text, codes);
                for (const char* p = text.text.c_str(); *p; ++p) {
                    if (!p2e_data_token(p)) continue;
                    codes.insert(gameData.glyphs.begin(), gameData.glyphs.end());
                    if (p[1] == 'n') {
                        codes.insert(' ');
                        for (std::uint32_t digit = '0'; digit <= '9'; ++digit) codes.insert(digit);
                    }
                    p += 3;
                }
            }
        }
        std::vector<P2eEntity> entities;
        std::vector<P2eCamera> cameras;
        std::vector<P2eMeshInstance> meshes;
        std::vector<P2eLod> lods;
        std::vector<P2eSkinInstance> skins;
        std::vector<P2eSkinEvent> skinEvents;
        std::vector<P2eSocket> sockets;
        std::vector<std::uint8_t> attached; // per entity: it or an ancestor follows a joint
        std::size_t skinnedVertices = 0;
        std::vector<std::uint8_t> travels; // per entity: may leave where it is cooked
        std::vector<P2eSprite> sprites;
        std::vector<P2eSpin> spins;
        std::vector<P2eTilemap> maps;
        std::vector<P2eAnimator> animators;
        std::vector<P2ePlayer> players;
        std::vector<P2eTrigger> triggers;
        std::vector<P2eMover> movers;
        std::vector<P2eText> texts;
        std::vector<std::pair<int, std::uint32_t>> draw; // layer, item
        std::vector<P2eFpsPlayer> walkers;
        std::vector<P2eCollider> colliders;
        std::vector<P2eScriptInstance> scripts;
        std::vector<P2eTag> tags;
        std::vector<P2eAnimation> tracks;
        std::vector<P2eKey> keys;
        std::vector<Triangle> solid;
        std::vector<const Entity*> sources; // document entity of each cooked one
        std::vector<std::uint8_t> moves;    // it or an ancestor changes place
        std::vector<P2eSector> sectors;
        std::vector<std::uint32_t> sectorOf; // per entity: 1 + its sector, or 0
        std::vector<P2eEmitter> emitters;    // by ascending entity, as they are cooked
        std::size_t particles = 0;           // their maxima
        bool worldEmitters = false;
        std::vector<P2eSky> skies;
        std::vector<P2eVehicle> vehicles;
        std::vector<P2eChaseCamera> chases;                              // by ascending camera entity
        std::vector<std::pair<const Entity*, std::uint32_t>> trackPoints; // with its cooked index
        if (source.sky.texture) {
            require(kFeature3D, source.name + " has a sky");
            sector = 0;
            P2eSky record{};
            if (const auto it = entryOf.find(kBuiltinSkySphere); it != entryOf.end()) {
                record.mesh = it->second;
                users[it->second].insert(place());
            } else {
                record.mesh = add(P2E_ASSET_MESH, kBuiltinSkySphere, "Sky sphere (built-in)", meshBlob(skySphereVertices(), false));
                entryOf[kBuiltinSkySphere] = record.mesh;
            }
            record.texture = asset(source.sky.texture, AssetType::Texture, source.name + " sky");
            std::copy(source.sky.tint.begin(), source.sky.tint.begin() + 3, record.color);
            record.color[3] = 255;
            skies.push_back(record);
        }
        sectorsCooked.clear();
        std::vector<P2eMat4> world;
        std::map<Id, std::uint32_t> indexOf;
        P2eSceneHeader h{};
        h.magic = P2E_SCENE_MAGIC;
        h.version = P2E_FORMAT_VERSION;
        h.camera_follow = -1;
        std::copy(source.clearColor.begin(), source.clearColor.end(), h.clear_color);
        range(source.fade, 0, 10, source.name + ": fade time");
        h.fade_seconds = source.fade;

        for (const Entity* e : ordered(source)) {
            const auto index = static_cast<std::uint32_t>(entities.size());
            const std::string& name = e->name;
            const bool flat = flat2d(*e);
            indexOf[e->id] = index;
            entityIds.push_back(e->id);

            const Entity* parent = e->parent ? source.find(e->parent) : nullptr;
            std::uint32_t inside = parent ? sectorOf[indexOf.at(e->parent)] : 0;
            if (const auto& v = e->sector) {
                require(kFeatureSectors, name + " has a Sector");
                if (flat) fail(name + ": a sector needs a 3D transform.");
                if (inside) fail(name + " is a sector inside the sector " + sectorsCooked[inside - 1].name + "; sectors cannot nest.");
                if (sectors.size() >= P2E_MAX_SECTORS) fail(source.name + ": a scene has at most 16 sectors.");
                for (int k = 0; k < 3; k++) range(v->half[k], 0.01f, P2E_MAX_SECTOR_EXTENT, name + " sector half size");
                range(v->margin, 0, P2E_MAX_SECTOR_EXTENT, name + " sector margin");
                P2eSector s{};
                s.entity = index;
                std::copy(v->half.begin(), v->half.end(), s.half);
                s.margin = v->margin;
                sectors.push_back(s);
                sectorsCooked.push_back({e->id, name, 0, 0});
                inside = static_cast<std::uint32_t>(sectors.size());
            }
            sectorOf.push_back(inside);
            sector = inside;
            if (inside && (e->camera || e->player || e->fpsPlayer))
                fail(name + " is in the sector " + sectorsCooked[inside - 1].name +
                     ": a camera or a player cannot be, as it would be unloaded with it.");
            if (flat && (e->mesh || e->camera)) fail(name + " mixes 2D components with a mesh or 3D camera.");
            if (e->transform2d || e->sprite || e->tilemap || e->animation || e->player || e->text || e->cameraFollow)
                require(kFeature2D, name + " is 2D");
            if (e->mesh || e->camera || e->light || e->fpsPlayer || e->collider) require(kFeature3D, name + " is 3D");
            if (parent && flat2d(*parent) != flat && (flat ? parent->transform3d.has_value() : e->transform3d.has_value()))
                fail(name + " cannot be a child of " + parent->name + ": one is 2D and the other 3D.");

            P2eEntity out{};
            if (flat) {
                const Transform2D t = e->transform2d.value_or(Transform2D{});
                out.position[0] = t.position[0];
                out.position[1] = t.position[1];
                out.scale[0] = t.scale[0];
                out.scale[1] = t.scale[1];
                out.scale[2] = 1;
                quaternion({0, 0, t.rotation}, out.rotation);
            } else {
                const Transform3D t = e->transform3d.value_or(Transform3D{});
                std::copy(t.position.begin(), t.position.end(), out.position);
                std::copy(t.scale.begin(), t.scale.end(), out.scale);
                quaternion(t.rotation, out.rotation);
            }
            if (e->savedStateVersion > P2E_ENTITY_STATE_MAX || (e->savedStateVersion && !e->script))
                fail(name + ": Saved state needs a script and a version from 1 to 16777215.");
            out.flags = (e->enabled ? P2E_ENTITY_ENABLED : 0u) | (e->saved ? P2E_ENTITY_SAVED : 0u) |
                        (e->savedStateVersion << P2E_ENTITY_STATE_SHIFT);
            out.parent = e->parent ? static_cast<std::int32_t>(indexOf.at(e->parent)) : -1;
            entities.push_back(out);
            P2eMat4 matrix;
            p2e_mat4_from_trs(&matrix, out.position, out.rotation, out.scale);
            if (out.parent >= 0) p2e_mat4_mul(&matrix, &world[out.parent], &matrix);
            world.push_back(matrix);

            sources.push_back(e);
            attached.push_back(!e->joint.empty() || (out.parent >= 0 && attached[static_cast<std::size_t>(out.parent)]));
            travels.push_back(attached.back() || e->mover || e->keyframes || e->script || e->player || e->fpsPlayer ||
                              e->vehicle || (out.parent >= 0 && travels[static_cast<std::size_t>(out.parent)]));
            // A script can move a box collider; a mesh collider stays where it is cooked.
            moves.push_back(attached.back() || e->mover || e->spin || e->keyframes || e->vehicle ||
                            (e->script && e->collider && e->collider->box) ||
                            (out.parent >= 0 && moves[out.parent]));
            if (!e->tag.empty()) tags.push_back({index, p2e_hash(e->tag.c_str())});
            if (const auto& v = e->keyframes) {
                if (e->player || e->fpsPlayer || e->mover || e->spin)
                    fail(name + ": keyframes cannot be combined with a player, mover or spin.");
                if (v->keys.empty() || v->keys.front().time != 0) fail(name + ": the first keyframe must be at time 0.");
                if (tracks.size() >= P2E_MAX_ANIMATIONS) fail("Too many keyframe animations in one scene.");
                if (keys.size() + v->keys.size() > P2E_MAX_KEYS) fail("Too many keyframes in one scene.");
                tracks.push_back({index, static_cast<std::uint32_t>(keys.size()), static_cast<std::uint32_t>(v->keys.size()),
                                  (v->loop ? P2E_ANIMATION_LOOP : 0u) | (v->autoplay ? P2E_ANIMATION_AUTOPLAY : 0u)});
                float previous = 0;
                for (const auto& k : v->keys) {
                    range(k.time, previous, 3600, name + " keyframe time (keys must be in order)");
                    previous = k.time;
                    P2eKey key{};
                    key.time = k.time;
                    for (int i = 0; i < 3; i++) {
                        range(k.offset[i], -100000, 100000, name + " keyframe offset");
                        range(k.scale[i], -1000, 1000, name + " keyframe scale");
                        range(k.rotation[i], -100000, 100000, name + " keyframe rotation");
                        key.offset[i] = k.offset[i];
                        key.scale[i] = k.scale[i];
                    }
                    quaternion({k.rotation[0], k.rotation[1], k.rotation[2]}, key.rotation);
                    keys.push_back(key);
                }
            }
            if (const auto& v = e->script) {
                if (v->behaviour.empty()) fail(name + ": choose a behaviour for the script.");
                if ((v->target != 0) + !v->scene.empty() + (v->sound != 0) > 1)
                    fail(name + ": a script takes one reference: an entity, a scene or a sound.");
                if (scripts.size() >= P2E_MAX_SCRIPTS) fail("Too many scripted entities in one scene.");
                P2eScriptInstance s{};
                s.entity = index;
                s.behaviour = p2e_hash(v->behaviour.c_str());
                s.ref = P2E_NONE;
                for (int i = 0; i < 4; i++) {
                    range(v->params[i], -1e9f, 1e9f, name + " script parameter");
                    s.param[i] = v->params[i];
                }
                if (v->target) s.ref_kind = P2E_REF_ENTITY; // resolved below
                if (!v->scene.empty()) {
                    s.ref_kind = P2E_REF_SCENE;
                    s.ref = sceneEntry(v->scene, name);
                }
                if (v->sound) {
                    s.ref_kind = P2E_REF_SOUND;
                    s.ref = asset(v->sound, AssetType::Sound, name);
                }
                scripts.push_back(s);
                result.behaviours.insert(v->behaviour);
            }
            if (e->camera) cameras.push_back({index, e->camera->fovY * kRadians, e->camera->nearZ, e->camera->farZ});
            if (const auto& v = e->fpsPlayer) {
                if (flat) fail(name + ": a first-person player needs a 3D transform.");
                if (!walkers.empty()) fail("A scene can have only one player.");
                if (e->parent) fail(name + ": the player cannot have a parent.");
                range(v->radius, 0.05f, 10, name + " radius");
                range(v->height, v->radius * 2, 20, name + " height");
                range(v->eyeHeight, 0.05f, v->height, name + " eye height");
                range(v->stepHeight, 0, v->height * 0.5f, name + " step height");
                range(v->moveSpeed, 0, 100, name + " move speed");
                range(v->turnSpeed, 0, 20, name + " turn speed");
                range(v->jumpSpeed, 0, 100, name + " jump speed");
                range(v->gravity, 0, 200, name + " gravity");
                range(v->maxFall, 0, 100, name + " fall speed");
                walkers.push_back({index, v->radius, v->height, v->eyeHeight, v->stepHeight, v->moveSpeed, v->turnSpeed, v->jumpSpeed,
                                   v->gravity, v->maxFall, oneShot(v->jumpSound, name, "jump sound"),
                                   oneShot(v->hurtSound, name, "hurt sound")});
            }
            if (e->animation && !e->sprite) fail(name + ": a sprite animation needs a sprite.");
            if (e->sprite) {
                P2eSprite s{};
                s.entity = index;
                s.texture = asset(e->sprite->texture, AssetType::Texture, name);
                range(e->sprite->size[0], 0, 4096, name + " sprite width");
                range(e->sprite->size[1], 0, 4096, name + " sprite height");
                s.size[0] = e->sprite->size[0];
                s.size[1] = e->sprite->size[1];
                s.uv[2] = s.uv[3] = 1;
                std::copy(e->sprite->color.begin(), e->sprite->color.end(), s.color);
                s.flags = e->sprite->screen ? P2E_SCREEN_SPACE : 0;
                s.animator = P2E_NONE;
                if (const auto& a = e->animation) {
                    P2eAnimator out2{};
                    range(static_cast<float>(a->columns), 1, 64, name + " animation columns");
                    range(static_cast<float>(a->rows), 1, 64, name + " animation rows");
                    range(a->fps, 0, 120, name + " animation fps");
                    out2.columns = static_cast<std::uint16_t>(a->columns);
                    out2.rows = static_cast<std::uint16_t>(a->rows);
                    out2.fps = a->fps;
                    for (int c = 0; c < P2E_CLIP_COUNT; c++) {
                        const int first = a->clips[c][0], count = a->clips[c][1];
                        if (first < 0 || count < 0 || first + count > a->columns * a->rows || (c == 0 && count < 1))
                            fail(name + ": animation clip frames fall outside the sheet, or the idle clip is empty.");
                        out2.first[c] = static_cast<std::uint16_t>(first);
                        out2.count[c] = static_cast<std::uint16_t>(count);
                    }
                    s.animator = static_cast<std::uint32_t>(animators.size());
                    animators.push_back(out2);
                }
                draw.emplace_back(e->sprite->layer, P2E_DRAW_ITEM(P2E_DRAW_SPRITE, sprites.size()));
                sprites.push_back(s);
            }
            if (e->spin) {
                P2eSpin s{};
                s.entity = index;
                for (int i = 0; i < 3; i++) s.radians_per_second[i] = e->spin->degreesPerSecond[i] * kRadians;
                spins.push_back(s);
            }
            if (const auto& m = e->tilemap) {
                if (maps.size() >= P2E_MAX_TILEMAPS) fail("A scene can hold at most 8 tilemaps.");
                P2eTilemap t{};
                t.entity = index;
                t.tilemap = add(P2E_ASSET_TILEMAP, e->id, name + " (tilemap)", tilemapBlob(*m, name));
                t.texture = asset(m->tileset, AssetType::Texture, name);
                if (t.texture == P2E_NONE) fail(name + ": a tilemap needs a tileset texture.");
                std::copy(m->color.begin(), m->color.end(), t.color);
                draw.emplace_back(m->layer, P2E_DRAW_ITEM(P2E_DRAW_TILEMAP, maps.size()));
                maps.push_back(t);
            }
            if (const auto& v = e->text) {
                P2eText t{};
                t.entity = index;
                t.flags = v->world ? 0 : P2E_SCREEN_SPACE;
                if (v->font) {
                    auto [it, inserted] = fonts.try_emplace(v->font, P2E_NONE);
                    if (inserted) {
                        sector = 0; // a font stays with the scene, atlas and all
                        it->second = fontAsset(v->font, fontGlyphs.at(v->font));
                        sector = sectorOf[index];
                    }
                    t.texture = it->second;
                    t.flags |= P2E_TEXT_FONT;
                } else t.texture = asset(kBuiltinFont, AssetType::Texture, name);
                if (v->multiline) t.flags |= P2E_TEXT_MULTILINE;
                if (!std::isfinite(v->wrapWidth) || v->wrapWidth < 0) fail(name + ": invalid text wrap width.");
                if (v->alignment < 0 || v->alignment > 2) fail(name + ": invalid text alignment.");
                t.wrap_width = v->wrapWidth;
                t.alignment = static_cast<std::uint8_t>(v->alignment);
                range(v->size, 1, 128, name + " text size");
                t.glyph_size = v->size;
                std::copy(v->color.begin(), v->color.end(), t.color);
                const auto capacity = (v->font || v->multiline) ? P2E_TEXT_CAPACITY : P2E_BITMAP_TEXT_CAPACITY;
                if (!v->font && !v->multiline && v->text.size() >= capacity)
                    result.warnings.push_back(name + ": bitmap text cut to 31 bytes.");
                else if (v->multiline && !v->font && v->text.size() >= capacity)
                    result.warnings.push_back(name + ": paragraph text cut to 127 bytes.");
                v->text.copy(t.text, capacity - 1);
                draw.emplace_back(v->layer, P2E_DRAW_ITEM(P2E_DRAW_TEXT, texts.size()));
                texts.push_back(t);
            }
            if (const auto& v = e->particles) {
                require(kFeatureParticles, name + " has a Particle emitter");
                require(flat ? kFeature2D : kFeature3D, name + (flat ? " is 2D" : " is 3D"));
                if (emitters.size() >= P2E_MAX_EMITTERS)
                    fail(source.name + ": a scene has at most " + std::to_string(P2E_MAX_EMITTERS) + " particle emitters.");
                if (v->maximum < 1 || v->maximum > int(P2E_MAX_EMITTER_PARTICLES))
                    fail(name + ": the most particles of an emitter is 1 to " + std::to_string(P2E_MAX_EMITTER_PARTICLES) + ".");
                if (v->burst < 0 || v->burst > v->maximum) fail(name + ": the burst is at most the emitter's maximum.");
                particles += static_cast<std::size_t>(v->maximum);
                if (particles > P2E_MAX_PARTICLES)
                    fail(source.name + ": the emitters' maxima add up to more than " + std::to_string(P2E_MAX_PARTICLES) +
                         " particles (at " + name + ").");
                range(v->rate, 0, float(P2E_MAX_PARTICLE_RATE >> 16) * 60, name + " particle rate");
                range(v->lifetime, 1.0f / 60, float(P2E_MAX_PARTICLE_LIFE) / 60, name + " particle lifetime");
                range(v->lifetimeVariation, 0, v->lifetime, name + " particle lifetime variation");
                range(v->lifetime + v->lifetimeVariation, 0, float(P2E_MAX_PARTICLE_LIFE) / 60,
                      name + " particle lifetime with its variation");
                range(v->speed, 0, P2E_MAX_PARTICLE_VALUE, name + " particle speed");
                range(v->speedVariation, 0, P2E_MAX_PARTICLE_VALUE, name + " particle speed variation");
                range(v->spread, 0, 180, name + " particle spread angle");
                range(v->gravity, -P2E_MAX_PARTICLE_VALUE, P2E_MAX_PARTICLE_VALUE, name + " particle gravity");
                range(v->startSize, 0, P2E_MAX_PARTICLE_VALUE, name + " particle start size");
                range(v->endSize, 0, P2E_MAX_PARTICLE_VALUE, name + " particle end size");
                P2eEmitter record{};
                record.entity = index;
                sector = 0; // its texture stays with the scene, also inside a sector
                record.texture = asset(v->texture, AssetType::Texture, name);
                sector = inside;
                record.flags = (v->additive ? P2E_EMITTER_ADDITIVE : 0u) | (v->emitting ? P2E_EMITTER_EMITTING : 0u) |
                            (flat ? P2E_EMITTER_CANVAS : 0u);
                record.seed = static_cast<std::uint32_t>(fnv1a64(idToString(e->id))) | 1u;
                record.max = static_cast<std::uint16_t>(v->maximum);
                record.burst = static_cast<std::uint16_t>(v->burst);
                record.rate = static_cast<std::uint32_t>(std::lround(double(v->rate) * 65536 / 60));
                const long life = std::max(1L, std::lround(v->lifetime * 60));
                record.life = static_cast<std::uint16_t>(life);
                record.life_vary = static_cast<std::uint16_t>(std::min(life - 1, std::lround(v->lifetimeVariation * 60)));
                record.speed = v->speed;
                record.speed_vary = v->speedVariation;
                record.spread = std::min(v->spread * kRadians, 3.14159274f);
                record.gravity = v->gravity;
                record.size[0] = v->startSize;
                record.size[1] = v->endSize;
                std::copy(v->startColor.begin(), v->startColor.end(), record.color[0]);
                std::copy(v->endColor.begin(), v->endColor.end(), record.color[1]);
                emitters.push_back(record);
                worldEmitters |= !flat;
            }
            if (e->vehicle || e->trackPoint || e->chaseCamera) {
                const char* what = e->vehicle ? " has a Vehicle" : e->trackPoint ? " has a Track point" : " has a Chase camera";
                require(kFeatureVehicles, name + what);
                require(kFeature3D, name + " is 3D");
                if (flat) fail(name + what + ", which needs a 3D transform.");
            }
            if (const auto& v = e->vehicle) {
                if (e->player || e->fpsPlayer || e->mover || e->spin || e->keyframes || e->camera || !e->joint.empty())
                    fail(name + ": a vehicle cannot also be a player, mover, spin, keyframe animation, camera or socket.");
                if (vehicles.size() >= P2E_MAX_VEHICLES)
                    fail(source.name + ": a scene has at most " + std::to_string(P2E_MAX_VEHICLES) + " vehicles.");
                for (const Entity* up = parent; up; up = up->parent ? source.find(up->parent) : nullptr) {
                    const Transform3D t = up->transform3d.value_or(Transform3D{});
                    const bool turned = std::any_of(t.rotation.begin(), t.rotation.end(), [](float a) { return a != 0; });
                    const bool scaled = std::any_of(t.scale.begin(), t.scale.end(), [](float a) { return a != 1; });
                    if (turned || scaled || up->mover || up->spin || up->keyframes || up->vehicle || up->player ||
                        up->fpsPlayer || up->script || !up->joint.empty())
                        fail(name + ": what holds a vehicle cannot be rotated, scaled or moving, and " + up->name + " is.");
                }
                const float maxSteering = 600;
                range(v->topSpeed, 1, P2E_MAX_VEHICLE_SPEED, name + " top speed");
                range(v->reverseSpeed, 0, P2E_MAX_VEHICLE_SPEED, name + " reverse speed");
                range(v->acceleration, 0.1f, 200, name + " acceleration");
                range(v->braking, 0.1f, 200, name + " braking");
                range(v->drag, 0, 200, name + " coasting drag");
                range(v->steering, 0, maxSteering, name + " steering rate");
                range(v->steeringAtSpeed, 0, 1, name + " steering left at top speed");
                range(v->grip, 0, 60, name + " grip");
                range(v->handbrakeGrip, 0, 60, name + " handbrake grip");
                range(v->radius, P2E_MIN_VEHICLE_RADIUS, P2E_MAX_VEHICLE_RADIUS, name + " collision radius");
                range(v->rideHeight, 0, 10, name + " ride height");
                range(v->skill, 0.1f, 1, name + " driver skill");
                if (v->driver == Driver::Pad &&
                    std::any_of(vehicles.begin(), vehicles.end(), [](const P2eVehicle& o) { return o.driver == P2E_DRIVER_PAD; }))
                    fail(source.name + ": only one vehicle can be driven by the pad.");
                vehicles.push_back({index, static_cast<std::uint32_t>(v->driver), v->topSpeed, v->reverseSpeed, v->acceleration,
                                    v->braking, v->drag, v->steering * kRadians, v->steeringAtSpeed, v->grip, v->handbrakeGrip,
                                    v->radius, v->rideHeight, v->skill});
            }
            if (const auto& v = e->trackPoint) {
                range(v->halfWidth, 0.5f, 200, name + " track half width");
                trackPoints.emplace_back(e, index);
            }
            if (const auto& v = e->chaseCamera) {
                if (!e->camera) fail(name + ": a chase camera needs a Camera.");
                if (e->parent || e->mover || e->spin || e->keyframes || e->fpsPlayer || e->vehicle)
                    fail(name + ": a chase camera cannot have a parent, mover, spin, keyframes, player or vehicle.");
                if (chases.size() >= P2E_MAX_CHASE_CAMERAS)
                    fail(source.name + ": a scene has at most " + std::to_string(P2E_MAX_CHASE_CAMERAS) + " chase cameras.");
                range(v->distance, 0.5f, 100, name + " chase distance");
                range(v->height, -10, 50, name + " chase height");
                range(v->stiffness, 0.5f, 60, name + " chase stiffness");
                chases.push_back({index, 0, v->distance, v->height, v->stiffness}); // the target is resolved below
            }
            if (const auto& v = e->player) {
                if (!players.empty() || !walkers.empty()) fail("A scene can have only one player.");
                if (e->parent) fail(name + ": the player cannot have a parent.");
                range(v->halfSize[0], 1, 256, name + " player half width");
                range(v->halfSize[1], 1, 256, name + " player half height");
                range(v->moveSpeed, 0, 2000, name + " move speed");
                range(v->jumpSpeed, 0, 2000, name + " jump speed");
                range(v->gravity, 0, 20000, name + " gravity");
                range(v->maxFall, 0, 2000, name + " fall speed");
                P2ePlayer p{};
                p.entity = index;
                p.flags = v->topDown ? P2E_PLAYER_TOPDOWN : 0;
                p.half_width = v->halfSize[0];
                p.half_height = v->halfSize[1];
                p.move_speed = v->moveSpeed;
                p.jump_speed = v->jumpSpeed;
                p.gravity = v->gravity;
                p.max_fall = v->maxFall;
                p.jump_sound = oneShot(v->jumpSound, name, "jump sound");
                p.hurt_sound = oneShot(v->hurtSound, name, "hurt sound");
                players.push_back(p);
            }
            if (const auto& v = e->trigger) {
                range(v->halfSize[0], 0, 4096, name + " trigger half width");
                range(v->halfSize[1], 0, 4096, name + " trigger half height");
                range(v->halfDepth, 0, 4096, name + " trigger half depth");
                P2eTrigger t{};
                t.entity = index;
                t.kind = static_cast<std::uint32_t>(v->kind);
                t.flags = (v->use ? P2E_TRIGGER_USE : 0u) | (v->needsAll ? P2E_TRIGGER_NEEDS_ALL : 0u);
                t.half[0] = v->halfSize[0];
                t.half[1] = v->halfSize[1];
                t.half[2] = v->halfDepth;
                t.target = v->kind == TriggerKind::Goal && !v->scene.empty() ? sceneEntry(v->scene, name) : P2E_NONE;
                t.sound = oneShot(v->sound, name, "trigger sound");
                triggers.push_back(t);
            }
            if (const auto& v = e->mover) {
                if (e->player || e->fpsPlayer) fail(name + ": a player cannot also be a mover.");
                range(v->period, 0.1f, 3600, name + " mover period");
                movers.push_back({index, {v->offset[0], v->offset[1], flat ? 0.0f : v->offset[2]}, v->period,
                                  v->triggered ? P2E_MOVER_TRIGGERED : 0u});
            }
            if (e->cameraFollow) {
                if (h.camera_follow >= 0) fail("Only one entity can be followed by the camera.");
                h.camera_follow = static_cast<std::int32_t>(index);
            }
        }

        sector = 0;
        if (!sectors.empty()) {
            if (cameras.empty()) fail(source.name + ": sectors need a camera.");
            if (!players.empty()) fail(source.name + ": sectors are for 3D scenes, and this one has a 2D player.");
            if (source.residentSectors < 1 || source.residentSectors > int(P2E_MAX_SECTOR_SLOTS))
                fail(source.name + ": the number of resident sectors must be 1 to " + std::to_string(P2E_MAX_SECTOR_SLOTS) + ".");
            h.sector_slots = static_cast<std::uint32_t>(source.residentSectors);
        }

        for (auto& t : triggers) { // a switch may point at an entity that comes later
            if (t.kind != P2E_TRIGGER_SWITCH) continue;
            const Entity& by = *sources[t.entity];
            const auto it = indexOf.find(by.trigger->target);
            if (it == indexOf.end() || !sources[it->second]->mover || !sources[it->second]->mover->triggered)
                fail(by.name + ": a switch needs a target with a triggered mover.");
            t.target = it->second;
        }

        for (auto& c : chases) {
            const Entity& by = *sources[c.entity];
            const auto it = indexOf.find(by.chaseCamera->target);
            if (it == indexOf.end()) fail(by.name + ": choose what the chase camera follows.");
            if (it->second == c.entity) fail(by.name + ": a chase camera cannot follow itself.");
            c.target = it->second;
        }
        if (!vehicles.empty()) {
            for (const Entity* e : sources) {
                if (!e->collider) continue;
                for (const Entity* up = e; up; up = up->parent ? source.find(up->parent) : nullptr)
                    if (up->vehicle)
                        fail(e->name + ": a vehicle and what it carries have no colliders; the vehicle has its collision radius.");
            }
            if (!walkers.empty() && std::any_of(vehicles.begin(), vehicles.end(),
                                                [](const P2eVehicle& v) { return v.driver == P2E_DRIVER_PAD; }))
                result.warnings.push_back(source.name + ": the pad drives a vehicle and the first-person player at once.");
        }

        // The track, by number along the lap. One that is not finished yet is
        // left out, so that the scene can still be looked at while it is built.
        std::vector<P2eTrackPoint> track;
        if (!trackPoints.empty()) {
            const std::string what = source.name + ": track: ";
            std::stable_sort(trackPoints.begin(), trackPoints.end(), [](const auto& a, const auto& b) {
                return a.first->trackPoint->number < b.first->trackPoint->number;
            });
            std::string problem;
            std::size_t checkpoints = 0;
            for (std::size_t i = 0; i < trackPoints.size() && problem.empty(); i++) {
                const Entity& e = *trackPoints[i].first;
                const int number = e.trackPoint->number;
                if (number != static_cast<int>(i))
                    problem = i && number == trackPoints[i - 1].first->trackPoint->number
                                  ? "two points have the number " + std::to_string(number) + "."
                                  : "there is no point number " + std::to_string(i) + ".";
                checkpoints += i == 0 || e.trackPoint->checkpoint;
            }
            if (problem.empty() && trackPoints.size() > P2E_MAX_TRACK_POINTS)
                problem = "a scene has at most " + std::to_string(P2E_MAX_TRACK_POINTS) + " track points.";
            if (problem.empty() && checkpoints > P2E_MAX_CHECKPOINTS)
                problem = "a scene has at most " + std::to_string(P2E_MAX_CHECKPOINTS) + " checkpoints.";
            if (problem.empty() && trackPoints.size() < P2E_MIN_TRACK_POINTS)
                problem = "it needs at least " + std::to_string(P2E_MIN_TRACK_POINTS) + " points.";
            if (problem.empty() && checkpoints < P2E_MIN_CHECKPOINTS)
                problem = "it needs a checkpoint besides point 0, the start and finish line.";
            if (source.laps < 1 || source.laps > int(P2E_MAX_LAPS))
                fail(source.name + ": the number of laps must be 1 to " + std::to_string(P2E_MAX_LAPS) + ".");
            if (!problem.empty()) {
                result.blockers.push_back(what + problem);
            } else {
                for (const auto& [e, index] : trackPoints)
                    track.push_back({index, e->trackPoint->halfWidth,
                                     track.empty() || e->trackPoint->checkpoint ? P2E_TRACK_CHECKPOINT : 0u});
                h.laps = static_cast<std::uint32_t>(source.laps);
            }
        }
        if (track.empty() &&
            std::any_of(vehicles.begin(), vehicles.end(), [](const P2eVehicle& v) { return v.driver == P2E_DRIVER_COMPUTER; }))
            result.warnings.push_back(source.name + ": no track, so computer-driven vehicles will stand still.");

        for (auto& s : scripts) {
            if (s.ref_kind != P2E_REF_ENTITY) continue;
            const Entity& by = *sources[s.entity];
            const auto it = indexOf.find(by.script->target);
            if (it == indexOf.end()) fail(by.name + ": the script's target entity is missing.");
            s.ref = it->second;
        }

        const Environment& sky = source.environment;
        P2eEnvironment environment{};
        {
            float length = 0;
            for (float v : sky.sunDirection) length += v * v;
            length = std::sqrt(length);
            if (!(length > 1e-4f && length < 1e6f)) fail(source.name + ": the sun needs a direction.");
            for (int i = 0; i < 3; i++) {
                environment.ambient[i] = sky.ambient[i] / 255.0f;
                environment.sun_color[i] = sky.sunColor[i] / 255.0f;
                environment.sun_direction[i] = sky.sunDirection[i] / length;
            }
            range(sky.fogStart, 0, 100000, "Fog start");
            range(sky.fogEnd, 0, 100000, "Fog end");
            environment.fog_start = sky.fogStart;
            environment.fog_end = sky.fogEnd;
            std::copy(sky.fogColor.begin(), sky.fogColor.end(), environment.fog_color);
        }
        BakeSettings baking;
        baking.environment = environment;
        for (std::size_t i = 0; i < sources.size(); i++) {
            const auto& l = sources[i]->light;
            if (!l || !sources[i]->enabled) continue;
            range(l->intensity, 0, 16, sources[i]->name + " light intensity");
            range(l->range, 0.1f, 1000, sources[i]->name + " light range");
            const float* at = world[i].m + 12;
            baking.lights.push_back({{at[0], at[1], at[2]},
                                     {l->color[0] * l->intensity / 255.0f, l->color[1] * l->intensity / 255.0f,
                                      l->color[2] * l->intensity / 255.0f},
                                     l->range});
        }

        for (std::size_t i = 0; i < sources.size(); i++) {
            const Entity& e = *sources[i];
            const auto index = static_cast<std::uint32_t>(i);
            const P2eMat4& matrix = world[i];
            const float* m = matrix.m;
            const bool mirrored = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) +
                                      m[8] * (m[1] * m[6] - m[2] * m[5]) <
                                  0;
            std::uint32_t mesh = P2E_NONE;
            sector = sectorOf[i];
            if (const auto& v = e.mesh) {
                P2eMeshInstance out{};
                out.entity = index;
                // A baked instance gets its own copy of each mesh, lit where it stands.
                const bool baked = v->lighting == Lighting::Baked && !e.skin;
                const std::optional<AtlasDraw> atlas = atlasFor(e, *v, baked);
                mesh = atlas ? atlasMesh(*atlas, v->mesh) : asset(v->mesh, AssetType::Mesh, e.name);
                out.mesh = mesh;
                out.lod = P2E_NONE;
                out.texture = atlas ? atlas->texture : asset(v->texture, AssetType::Texture, e.name);
                std::copy(v->color.begin(), v->color.end(), out.color);
                // A skin the engine cannot animate is a blocker: the mesh is
                // still cooked, so the preview shows it in its bind pose.
                bool skinned = false;
                if (const auto& k = e.skin) {
                    require(kFeatureSkinning, e.name + " has a skinned mesh");
                    range(k->speed, 0, P2E_MAX_SKIN_SPEED, e.name + " animation speed");
                    const Asset* model = project.findAsset(v->mesh);
                    const CookedSkin& cooked = skinAsset(v->mesh);
                    const std::string what = e.name + ": " + model->name + " ";
                    std::uint32_t clip = 0;
                    if (!k->clip.empty()) {
                        const auto at = std::find(cooked.clips.begin(), cooked.clips.end(), k->clip);
                        if (at != cooked.clips.end()) clip = static_cast<std::uint32_t>(at - cooked.clips.begin());
                        else if (cooked.problem.empty()) fail(what + "has no clip named " + k->clip + ".");
                    }
                    const std::vector<P2eSkinEvent> events = skinEventsOf(*k, cooked, e.name);
                    if (k->rootMotion && cooked.problem.empty() && cooked.roots > 1)
                        fail(what + "has " + std::to_string(cooked.roots) + " root joints; root motion needs one.");
                    const std::size_t count = cooked.entry == P2E_NONE ? 0 : meshVertexCount(blobs[mesh]);
                    if (!cooked.problem.empty()) result.blockers.push_back(what + cooked.problem + ".");
                    else if (v->lods[0].mesh) result.blockers.push_back(e.name + ": a skinned mesh cannot have levels of detail.");
                    else if (v->lighting == Lighting::Baked)
                        result.blockers.push_back(e.name + ": a skinned mesh cannot use baked light; choose lit or unlit.");
                    else if (skins.size() >= P2E_MAX_SKINNED)
                        result.blockers.push_back(e.name + ": a scene has at most " + std::to_string(P2E_MAX_SKINNED) + " skinned meshes.");
                    else if (skinnedVertices + count > P2E_MAX_SKINNED_VERTICES)
                        result.blockers.push_back(e.name + ": the scene's skinned meshes exceed " + std::to_string(P2E_MAX_SKINNED_VERTICES) +
                                                  " vertices together.");
                    else {
                        skinned = true;
                        skinnedVertices += count;
                        skins.push_back({index, cooked.entry, clip,
                                         (k->autoplay ? P2E_SKIN_AUTOPLAY : 0u) | (k->loop ? P2E_SKIN_LOOP : 0u) |
                                             (k->rootMotion ? P2E_SKIN_ROOT_MOTION : 0u),
                                         k->speed, static_cast<std::uint32_t>(skinEvents.size()),
                                         static_cast<std::uint32_t>(events.size())});
                        skinEvents.insert(skinEvents.end(), events.begin(), events.end());
                    }
                }
                out.flags = (v->lighting == Lighting::Lit ? P2E_MAT_LIT : 0u) | (v->blend == Blend::Cutout ? P2E_MAT_ALPHA_TEST : 0u) |
                            (v->blend == Blend::Alpha ? P2E_MAT_BLEND : 0u) | (v->blend == Blend::Additive ? P2E_MAT_ADDITIVE : 0u) |
                            (v->doubleSided || mirrored ? P2E_MAT_DOUBLE_SIDED : 0u) | (v->fog ? 0u : P2E_MAT_NO_FOG);
                const auto lit = [&](std::uint32_t plain, const std::string& what) {
                    if (!baked) return plain;
                    return add(P2E_ASSET_MESH, e.id, e.name + what, meshBlob(bake(meshVertices(blobs[plain]), matrix, baking), true));
                };
                if (baked) {
                    if (moves[i]) result.warnings.push_back(e.name + ": baked light stays as it was at the start position.");
                    baking.tiling = v->tiling;
                }
                out.mesh = lit(mesh, " (baked)");
                range(v->cullDistance, 0, 1000000, e.name + " cull distance");
                P2eLod lod{{P2E_NONE, P2E_NONE}, {0, 0}, v->cullDistance};
                float previous = 0;
                for (std::size_t level = 0; !skinned && level < v->lods.size() && v->lods[level].mesh; level++) {
                    range(v->lods[level].distance, previous, 1000000, e.name + " level of detail distance (ascending)");
                    previous = v->lods[level].distance;
                    const Id coarser = v->lods[level].mesh;
                    lod.mesh[level] = lit(atlas ? atlasMesh(*atlas, coarser) : asset(coarser, AssetType::Mesh, e.name),
                                          " (baked, level " + std::to_string(level + 1) + ")");
                    lod.distance[level] = previous;
                }
                for (std::size_t level = 0; level < P2E_LOD_LEVELS; level++)
                    if (lod.mesh[level] == P2E_NONE) lod.distance[level] = previous;
                if (lod.mesh[0] != P2E_NONE || lod.cull_distance > 0) {
                    out.lod = static_cast<std::uint32_t>(lods.size());
                    lods.push_back(lod);
                }
                meshes.push_back(out);
            }
            if (attached[i] && e.collider) fail(e.name + " is attached to a joint, or below one, and cannot collide.");
            if (!e.joint.empty()) {
                const Entity* parent = e.parent ? source.find(e.parent) : nullptr;
                if (!parent || !parent->skin || !parent->mesh)
                    fail(e.name + " is attached to the joint " + e.joint + ", but its parent has no Skin.");
                require(kFeatureSkinning, e.name + " is attached to a joint");
                const CookedSkin& cooked = skinAsset(parent->mesh->mesh);
                // A parent whose skin was refused is already a blocker.
                const auto at = static_cast<std::uint32_t>(entities[i].parent);
                const bool posed = std::any_of(skins.begin(), skins.end(), [&](const P2eSkinInstance& s) { return s.entity == at; });
                if (cooked.problem.empty()) {
                    const auto named = std::count(cooked.joints.begin(), cooked.joints.end(), e.joint);
                    const Asset* model = project.findAsset(parent->mesh->mesh);
                    if (!named) fail(e.name + ": " + model->name + " has no joint named " + e.joint + ".");
                    if (named > 1) fail(e.name + ": " + model->name + " has more than one joint named " + e.joint + ".");
                    const auto joint = std::find(cooked.joints.begin(), cooked.joints.end(), e.joint) - cooked.joints.begin();
                    if (posed && sockets.size() >= P2E_MAX_SOCKETS)
                        result.blockers.push_back(e.name + ": a scene has at most " + std::to_string(P2E_MAX_SOCKETS) +
                                                  " entities attached to joints.");
                    else if (posed)
                        sockets.push_back({index, static_cast<std::uint32_t>(joint)});
                }
            }
            if (const auto& v = e.collider) {
                if (flat2d(e)) fail(e.name + ": colliders are for 3D entities.");
                if (!v->box && !e.mesh) fail(e.name + ": a mesh collider needs a mesh.");
                std::array<float, 3> center = v->center, half = v->half;
                std::vector<Vertex> shape;
                if (v->box) {
                    for (int k = 0; k < 3; k++) range(half[k], 0, 10000, e.name + " collider half size");
                    shape = cubeVertices();
                    for (auto& s : shape)
                        for (int k = 0; k < 3; k++) s.position[k] = center[k] + s.position[k] * 2 * half[k];
                } else {
                    shape = meshVertices(blobs[mesh]);
                }
                if (e.skin && !v->box && !moves[i]) {
                    result.warnings.push_back(e.name + ": a skinned mesh adds nothing to static collision.");
                } else if (moves[i]) { // moving colliders are boxes
                    if (!v->box) {
                        std::array<float, 3> lo = shape[0].position, hi = lo;
                        for (const auto& s : shape) {
                            for (int k = 0; k < 3; k++) {
                                lo[k] = std::min(lo[k], s.position[k]);
                                hi[k] = std::max(hi[k], s.position[k]);
                            }
                        }
                        for (int k = 0; k < 3; k++) {
                            center[k] = (lo[k] + hi[k]) * 0.5f;
                            half[k] = (hi[k] - lo[k]) * 0.5f;
                        }
                    }
                    if (colliders.size() >= P2E_MAX_COLLIDERS) fail("Too many moving colliders.");
                    colliders.push_back({index, {center[0], center[1], center[2]}, {half[0], half[1], half[2]}});
                } else if (e.enabled) {
                    for (std::size_t t = 0; t + 2 < shape.size(); t += 3) {
                        Triangle triangle{};
                        for (int corner = 0; corner < 3; corner++) {
                            const auto& p = shape[t + corner].position;
                            for (int k = 0; k < 3; k++)
                                triangle[corner * 3 + k] = m[k] * p[0] + m[4 + k] * p[1] + m[8 + k] * p[2] + m[12 + k];
                        }
                        solid.push_back(triangle);
                    }
                    if (solid.size() > P2E_MAX_COLLISION_TRIANGLES) break; // collisionBlob reports it
                }
            }
        }
        sector = 0;
        std::vector<P2eCluster> clusters;
        arrange(meshes, clusters, world, travels, sectorOf);
        h.collision = solid.empty() ? P2E_NONE : add(P2E_ASSET_COLLISION, 0, source.name + " (collision)", collisionBlob(solid));
        std::vector<P2eEnvironment> environments;
        if (!meshes.empty() || worldEmitters || !skies.empty()) environments.push_back(environment);

        NavGrid navigation;
        if (source.navigation) {
            require(kFeature3D, source.name + " has navigation");
            const std::string what = source.name + ": navigation: ";
            if (walkers.empty()) navigation.problem = "it needs a first-person player";
            else if (h.collision == P2E_NONE) navigation.problem = "the scene has no static collision to walk on";
            else {
                const P2eFpsPlayer& player = walkers.front();
                const float* at = world[player.entity].m + 12;
                const float feet[3] = {at[0], at[1] - player.eye_height, at[2]};
                navigation = navGrid(blobs[h.collision], player, feet);
            }
            if (!navigation.problem.empty()) result.blockers.push_back(what + navigation.problem + ".");
            if (navigation.stacked)
                result.warnings.push_back(what + "stacked floors are not supported; only the floor reached first has paths.");
        }

        // The level edges are those of its tilemaps: they bound the camera and the player.
        bool bounded = false;
        for (const auto& m : maps) {
            const auto* t = reinterpret_cast<const P2eTilemapHeader*>(blobs[m.tilemap].data());
            const float left = world[m.entity].m[12], top = world[m.entity].m[13];
            const float right = left + static_cast<float>(t->width * t->tile_width);
            const float bottom = top + static_cast<float>(t->height * t->tile_height);
            h.camera_bounds[0] = bounded ? std::min(h.camera_bounds[0], left) : left;
            h.camera_bounds[1] = bounded ? std::min(h.camera_bounds[1], top) : top;
            h.camera_bounds[2] = bounded ? std::max(h.camera_bounds[2], right) : right;
            h.camera_bounds[3] = bounded ? std::max(h.camera_bounds[3], bottom) : bottom;
            bounded = true;
        }
        h.music = asset(source.music, AssetType::Sound, source.name + " music", true);
        unsigned savedEntities = 0, savedSpawns = 0, savedScripts = 0;
        for (const Entity* entity : sources) {
            if (entity->saved) {
                if (!entity->enabled && !entity->tag.empty()) ++savedSpawns;
                else ++savedEntities;
            }
            if (entity->savedStateVersion) ++savedScripts;
        }
        if (savedEntities > P2E_SAVE_ENTITIES || savedSpawns > P2E_SAVE_SPAWNS || savedScripts > P2E_SAVE_SCRIPTS)
            result.warnings.push_back(source.name + ": save capacity exceeded (64 entities, 32 pool slots, 32 script states).");
        if (!meshes.empty() && cameras.empty()) result.warnings.push_back(source.name + ": no camera, so meshes will not be drawn.");
        if (worldEmitters && cameras.empty())
            result.warnings.push_back(source.name + ": no camera, so particles in the world will not be drawn.");
        if (!skies.empty() && cameras.empty()) result.warnings.push_back(source.name + ": no camera, so the sky will not be drawn.");
        // The limit bounds memory, not time: skinning takes about 1 ms of EE
        // time per 1,000 vertices in view (docs/BENCHMARKS.md, emulator).
        constexpr std::size_t kSkinnedAdvice = P2E_MAX_SKINNED_VERTICES / 2;
        if (skinnedVertices > kSkinnedAdvice)
            result.warnings.push_back(source.name + ": " + std::to_string(skinnedVertices) + " skinned vertices; above " +
                                      std::to_string(kSkinnedAdvice) + " the scene may not hold 60 Hz with all of them in view.");

        std::stable_sort(draw.begin(), draw.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<std::uint32_t> items;
        for (const auto& d : draw) items.push_back(d.second);

        Bytes b(sizeof h, 0);
        const auto section = [&](int which, const auto& records) {
            h.section[which].count = static_cast<std::uint32_t>(records.size());
            h.section[which].offset = append(b, records.data(), records.size());
        };
        section(P2E_SEC_ENTITY, entities);
        section(P2E_SEC_CAMERA, cameras);
        section(P2E_SEC_MESH, meshes);
        section(P2E_SEC_SPRITE, sprites);
        section(P2E_SEC_SPIN, spins);
        section(P2E_SEC_TILEMAP, maps);
        section(P2E_SEC_ANIMATOR, animators);
        section(P2E_SEC_PLAYER, players);
        section(P2E_SEC_TRIGGER, triggers);
        section(P2E_SEC_MOVER, movers);
        section(P2E_SEC_TEXT, texts);
        section(P2E_SEC_DRAW, items);
        section(P2E_SEC_ENVIRONMENT, environments);
        section(P2E_SEC_FPS_PLAYER, walkers);
        section(P2E_SEC_COLLIDER, colliders);
        section(P2E_SEC_SCRIPT, scripts);
        section(P2E_SEC_TAG, tags);
        section(P2E_SEC_ANIMATION, tracks);
        section(P2E_SEC_KEY, keys);
        section(P2E_SEC_LOD, lods);
        section(P2E_SEC_CLUSTER, clusters);
        section(P2E_SEC_ENTITY_ID, entityIds);
        std::vector<std::uint16_t> order;
        order.reserve(indexOf.size());
        for (const auto& entry : indexOf) order.push_back(static_cast<std::uint16_t>(entry.second));
        section(P2E_SEC_ENTITY_ORDER, order);
        h.section[P2E_SEC_NAV].count = navigation.bytes.empty() ? 0u : 1u;
        h.section[P2E_SEC_NAV].offset = append(b, navigation.bytes.data(), navigation.bytes.size());
        section(P2E_SEC_SKIN, skins);
        section(P2E_SEC_SKIN_EVENT, skinEvents);
        section(P2E_SEC_SOCKET, sockets);
        section(P2E_SEC_SECTOR, sectors);
        section(P2E_SEC_EMITTER, emitters);
        section(P2E_SEC_SKY, skies);
        section(P2E_SEC_VEHICLE, vehicles);
        section(P2E_SEC_TRACK_POINT, track);
        section(P2E_SEC_CHASE_CAMERA, chases);
        put(b, 0, h);
        return b;
    }
};

} // namespace

void validateGameData(std::string_view source)
{
    if (source.empty()) fail("data/game.p2data: Expected a JSON object.");
    (void)GameDataSource(source);
}

namespace {

Scene mergeGlobalHud(const Project& project, const Scene& source, const std::string& thisScenePath, std::optional<Scene>& cachedHud)
{
    if (project.hudScene.empty() || !source.showHud || thisScenePath == project.hudScene) return source;
    if (!cachedHud) {
        Scene loaded = loadScene(project, project.hudScene);
        for (const Entity& e : loaded.entities) {
            if (e.camera || e.mesh || e.skin || e.light || e.fpsPlayer || e.collider || e.player || e.tilemap ||
                e.sector || e.vehicle || e.trackPoint || e.chaseCamera)
                fail("Global HUD scene \"" + project.hudScene + "\" (" + e.name +
                     ") may contain only 2D overlay items (sprites, text, scripts, particles), not world/camera/player entities.");
        }
        cachedHud = std::move(loaded);
    }
    if (cachedHud->entities.empty()) return source;

    Scene out = source;
    std::set<Id> used;
    bool hasWorldLayer = false;
    int maxWorldLayer = 0;
    for (const Entity& e : out.entities) {
        used.insert(e.id);
        if (e.sprite) {
            maxWorldLayer = hasWorldLayer ? std::max(maxWorldLayer, e.sprite->layer) : e.sprite->layer;
            hasWorldLayer = true;
        }
        if (e.tilemap) {
            maxWorldLayer = hasWorldLayer ? std::max(maxWorldLayer, e.tilemap->layer) : e.tilemap->layer;
            hasWorldLayer = true;
        }
        if (e.text) {
            maxWorldLayer = hasWorldLayer ? std::max(maxWorldLayer, e.text->layer) : e.text->layer;
            hasWorldLayer = true;
        }
    }

    bool hasHudLayer = false;
    int minHudLayer = 0;
    for (const Entity& e : cachedHud->entities) {
        if (e.sprite) {
            minHudLayer = hasHudLayer ? std::min(minHudLayer, e.sprite->layer) : e.sprite->layer;
            hasHudLayer = true;
        }
        if (e.text) {
            minHudLayer = hasHudLayer ? std::min(minHudLayer, e.text->layer) : e.text->layer;
            hasHudLayer = true;
        }
    }
    const int layerShift = (hasWorldLayer && hasHudLayer) ? std::max(0, maxWorldLayer - minHudLayer + 10) : 0;

    std::map<Id, Id> remap;
    std::vector<Entity> hudEntities = cachedHud->entities;
    for (Entity& e : hudEntities) {
        if (used.count(e.id)) {
            Id next = Cooker::derived("hud", e.id, used.size() + 1);
            while (next < 256 || used.count(next)) next = Cooker::derived("hud2", next, used.size() + 1);
            remap[e.id] = next;
            e.id = next;
        }
        used.insert(e.id);
    }
    const auto fixId = [&](Id& target) {
        if (const auto it = remap.find(target); it != remap.end()) target = it->second;
    };
    for (Entity& e : hudEntities) {
        fixId(e.parent);
        e.folder = 0;
        if (e.transform3d && !e.transform2d) {
            e.transform2d = Transform2D{{e.transform3d->position[0], e.transform3d->position[1]}, 0, {1, 1}};
            e.transform3d.reset();
        }
        if (e.sprite) {
            e.sprite->screen = true;
            e.sprite->layer += layerShift;
        }
        if (e.text) {
            e.text->world = false;
            e.text->layer += layerShift;
        }
        if (e.trigger) fixId(e.trigger->target);
        if (e.script) fixId(e.script->target);
    }
    out.entities.insert(out.entities.end(), std::make_move_iterator(hudEntities.begin()),
                        std::make_move_iterator(hudEntities.end()));
    return out;
}

CookResult cookPass(const Project& project, const Scene& scene, CookCache* cache, const std::string& scenePath,
                    const GameDataSource& gameData, bool present, CookCache& models, const std::set<Id>& withoutAtlas)
{
    Cooker c{project, cache, gameData};
    c.models = &models;
    c.withoutAtlas = &withoutAtlas;
    std::optional<Scene> cachedHud;
    const std::string startPath = scenePath.empty() ? project.startupScene : scenePath;
    const Scene mergedStart = mergeGlobalHud(project, scene, startPath, cachedHud);
    c.add(P2E_ASSET_SCENE, sceneId(startPath), mergedStart.name, {});
    c.sceneOf[startPath] = 0;
    c.blobs[0] = c.scene(mergedStart, c.result.entities);
    c.result.scenes.push_back({0, startPath, c.result.entities});
    c.result.scenes.back().sectors = c.sectorsCooked;
    // Scenes reached from triggers, each cooked once.
    for (std::size_t i = 0; i < c.pending.size(); i++) {
        const auto [path, index] = c.pending[i];
        std::vector<Id> entities;
        c.current = index;
        const Scene merged = mergeGlobalHud(project, loadScene(project, path), path, cachedHud);
        Bytes blob = c.scene(merged, entities);
        c.blobs[index] = std::move(blob);
        c.result.scenes.push_back({static_cast<std::uint32_t>(index), path, std::move(entities)});
        c.result.scenes.back().sectors = c.sectorsCooked;
    }

    if (present) c.add(P2E_ASSET_DATA, fnv1a64(std::string_view("data/game.p2data")), "Game data", gameData.blob());
    CookResult& result = c.result;
    if (c.blobs.size() > P2E_MAX_ASSETS) fail("Too many assets in one PAK.");
    const std::size_t count = c.blobs.size();
    const auto streamed = [&](std::size_t i) {
        if (c.types[i] != P2E_ASSET_SOUND) return false;
        const auto* h = reinterpret_cast<const P2eSoundHeader*>(c.blobs[i].data());
        return h->loop != 0 && h->data_size > P2E_STREAM_SOUND_BYTES;
    };
    // The scene whose group an entry belongs to, and 1 + the sector's when only
    // one sector's entities use it; none: the entry is resident.
    struct Owner {
        std::uint32_t scene, sector;
    };
    const auto owner = [&](std::size_t i) -> std::optional<Owner> {
        const std::uint32_t type = c.types[i];
        if (type == P2E_ASSET_SCENE || type == P2E_ASSET_SOUND || type == P2E_ASSET_DATA || c.users[i].empty()) return std::nullopt;
        const std::uint32_t first = *c.users[i].begin();
        Owner own{first / Cooker::kPlaces, first % Cooker::kPlaces};
        for (const std::uint32_t place : c.users[i]) {
            if (place / Cooker::kPlaces != own.scene) return std::nullopt;
            if (place % Cooker::kPlaces != own.sector) own.sector = 0;
        }
        if (type != P2E_ASSET_MESH && type != P2E_ASSET_TEXTURE) own.sector = 0; // only those stream
        return own;
    };
    const auto usedBy = [&](std::size_t i, std::uint32_t scene) {
        const auto at = c.users[i].lower_bound(scene * Cooker::kPlaces);
        return at != c.users[i].end() && *at < (scene + 1) * Cooker::kPlaces;
    };

    std::size_t soundBytes = 0;
    for (std::size_t i = 0; i < count; i++)
        if (c.types[i] == P2E_ASSET_SOUND && !streamed(i))
            soundBytes += reinterpret_cast<const P2eSoundHeader*>(c.blobs[i].data())->data_size;
    result.soundBytes = soundBytes;
    // The console keeps only the current scene's textures in GS memory.
    // What each sector's textures take, for its record.
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::pair<std::size_t, std::size_t>> sectorPages; // pages, CLUT blocks
    for (CookedScene& used : result.scenes) {
        std::size_t bytes = 0, clutBlocks = 0;
        for (std::size_t i = 0; i < count; i++) {
            if (c.types[i] != P2E_ASSET_TEXTURE || !usedBy(i, used.entry)) continue;
            const auto* t = reinterpret_cast<const P2eTextureHeader*>(c.blobs[i].data());
            const std::size_t own = P2E_TEXTURE_PAGES(t->psm, t->width, t->height) * P2E_PAGE_BYTES;
            const auto where = owner(i);
            if (where && where->sector) {
                auto& [pages, blocks] = sectorPages[{used.entry, where->sector}];
                pages += own / P2E_PAGE_BYTES;
                blocks += P2E_CLUT_BLOCKS(t->psm);
            } else {
                bytes += own;
                clutBlocks += P2E_CLUT_BLOCKS(t->psm);
            }
            const Id id = result.assets[i].id;
            if (const auto it = c.entryOf.find(Cooker::derived("atlas", id, id)); it != c.entryOf.end() && it->second == i)
                result.atlases[id] = own;
        }
        bytes += P2E_CLUT_BYTES(clutBlocks);
        used.textureBytes = bytes;
        for (std::size_t k = 0; k < used.sectors.size(); k++) {
            const auto [pages, blocks] = sectorPages[{used.entry, static_cast<std::uint32_t>(k + 1)}];
            used.sectors[k].textureBytes = pages * P2E_PAGE_BYTES + P2E_CLUT_BYTES(blocks);
        }
        if (!used.sectors.empty()) {
            used.sectorSlots = static_cast<int>(reinterpret_cast<const P2eSceneHeader*>(c.blobs[used.entry].data())->sector_slots);
            bytes += static_cast<std::size_t>(used.sectorSlots) * used.slotTextureBytes();
        }
        result.textureBytes = std::max(result.textureBytes, bytes);
        if (bytes > P2E_GS_TEXTURE_BYTES)
            result.blockers.push_back(
                "The textures of " + used.path + " need " + std::to_string(bytes / 1024) + " KiB" +
                (used.sectors.empty() ? std::string()
                                      : " (" + std::to_string(used.textureBytes / 1024) + " KiB of the scene and " +
                                            std::to_string(used.sectorSlots) + " sector slots of " +
                                            std::to_string(used.slotTextureBytes() / 1024) + " KiB)") +
                ", more than the " + std::to_string(P2E_GS_TEXTURE_BYTES / 1024) +
                " KiB of GS memory left beside the frame buffers.");
    }
    if (soundBytes > P2E_SPU_SAMPLE_BYTES)
        result.blockers.push_back("Sounds need " + std::to_string(soundBytes / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_SPU_SAMPLE_BYTES / 1024) + " KiB of SPU2 memory available.");

    std::vector<P2ePakEntry> entries(count);
    Bytes pak(sizeof(P2ePakHeader), 0);
    const std::uint32_t entryOffset = append(pak, entries.data(), entries.size());
    const auto place = [&](std::size_t i, const std::uint8_t* bytes, std::size_t size) {
        entries[i].asset_id = result.assets[i].id;
        entries[i].type = c.types[i];
        entries[i].offset = append(pak, bytes, size);
        entries[i].size = static_cast<std::uint32_t>(size);
        result.assets[i].bytes = size;
    };
    const auto pad = [&] { pak.resize((pak.size() + P2E_STREAM_ALIGN - 1) / P2E_STREAM_ALIGN * P2E_STREAM_ALIGN, 0); };
    bool later = false; // anything behind the resident part
    for (std::size_t i = 0; i < count; i++) {
        later |= owner(i).has_value() || streamed(i);
        if (owner(i)) continue;
        place(i, c.blobs[i].data(), streamed(i) ? sizeof(P2eSoundHeader) : c.blobs[i].size());
    }
    align(pak);
    if (later) pad();
    const std::size_t resident = pak.size();

    for (CookedScene& cooked : result.scenes) {
        // The scene's group, then each sector's.
        for (std::uint32_t sector = 0; sector <= cooked.sectors.size(); sector++) {
            const std::size_t start = pak.size();
            for (std::size_t i = 0; i < count; i++) {
                const auto where = owner(i);
                if (where && where->scene == cooked.entry && where->sector == sector)
                    place(i, c.blobs[i].data(), c.blobs[i].size());
            }
            if (pak.size() != start) pad();
            const std::size_t size = pak.size() - start, at = entries[cooked.entry].offset;
            P2eSceneHeader h;
            std::memcpy(&h, pak.data() + at, sizeof h);
            if (!sector) {
                cooked.groupBytes = size;
                if (!size) continue;
                h.group_offset = static_cast<std::uint32_t>(start);
                h.group_size = static_cast<std::uint32_t>(size);
                put(pak, at, h);
            } else {
                cooked.sectors[sector - 1].bytes = size;
                if (!size) continue;
                const std::size_t record = at + h.section[P2E_SEC_SECTOR].offset + (sector - 1) * sizeof(P2eSector);
                P2eSector s;
                std::memcpy(&s, pak.data() + record, sizeof s);
                const auto [pages, blocks] = sectorPages[{cooked.entry, sector}];
                s.group_offset = static_cast<std::uint32_t>(start);
                s.group_size = static_cast<std::uint32_t>(size);
                s.texture_pages = static_cast<std::uint16_t>(pages);
                s.clut_blocks = static_cast<std::uint16_t>(blocks);
                put(pak, record, s);
            }
        }
        const std::size_t need = cooked.groupBytes + static_cast<std::size_t>(cooked.sectorSlots) * cooked.slotBytes();
        result.largestGroupBytes = std::max(result.largestGroupBytes, need);
    }
    for (std::size_t i = 0; i < count; i++) {
        if (!streamed(i)) continue;
        c.require(kFeatureMusicStream, result.assets[i].name + " is long enough to stream");
        Bytes& blob = c.blobs[i];
        P2eSoundHeader sound;
        std::memcpy(&sound, blob.data(), sizeof sound);
        const std::size_t at = pak.size();
        pak.insert(pak.end(), blob.begin() + sound.data_offset, blob.begin() + sound.data_offset + sound.data_size);
        pad();
        sound.stream_offset = static_cast<std::uint32_t>(at);
        sound.data_offset = 0;
        std::memcpy(pak.data() + entries[i].offset, &sound, sizeof sound);
        result.streamedBytes += sound.data_size;
    }

    std::memcpy(pak.data() + entryOffset, entries.data(), entries.size() * sizeof(P2ePakEntry));
    P2ePakHeader ph{};
    ph.magic = P2E_PAK_MAGIC;
    ph.version = P2E_FORMAT_VERSION;
    ph.asset_count = static_cast<std::uint32_t>(count);
    ph.total_size = static_cast<std::uint32_t>(pak.size());
    ph.entry_offset = entryOffset;
    ph.startup_scene = 0;
    ph.game_id = p2e_hash((project.gameId.empty() ? project.name : project.gameId).c_str());
    ph.resident_size = static_cast<std::uint32_t>(resident);
    ph.required_modules = c.requiredModules;
    project.name.copy(ph.title, sizeof ph.title - 1);
    put(pak, 0, ph); // Finalized bytes, including groups, streams and padding, with the hash still zero.
    put(pak, offsetof(P2ePakHeader, content_hash), fnv1a64(pak));
    result.residentBytes = resident;
    bool sectorsOver = false;
    for (const CookedScene& used : result.scenes) {
        const std::size_t slots = static_cast<std::size_t>(used.sectorSlots) * used.slotBytes();
        if (used.sectors.empty() || resident + used.groupBytes + slots <= P2E_MAX_PAK_BYTES) continue;
        sectorsOver = true;
        result.blockers.push_back(used.path + " needs " + std::to_string((resident + used.groupBytes + slots + 1023) / 1024) +
                                  " KiB: " + std::to_string((resident + 1023) / 1024) + " KiB resident, " +
                                  std::to_string((used.groupBytes + 1023) / 1024) + " KiB of the scene and " +
                                  std::to_string(used.sectorSlots) + " sector slots of " +
                                  std::to_string((used.slotBytes() + 1023) / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_MAX_PAK_BYTES / 1024) + " KiB the PS2 runtime has for them.");
    }
    if (!sectorsOver && resident + result.largestGroupBytes > P2E_MAX_PAK_BYTES)
        result.blockers.push_back("The resident data and the largest scene need " +
                                  std::to_string((resident + result.largestGroupBytes + 1023) / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_MAX_PAK_BYTES / 1024) + " KiB the PS2 runtime has for them.");
    if (pak.size() > P2E_MAX_FILE_BYTES) result.blockers.push_back("GAME.PAK is over the 256 MiB limit.");
    result.pak = std::move(pak);
    {
        // The runtime would refuse a scene that needs more than its arena.
        struct alignas(16) Block { unsigned char bytes[16]; };
        std::vector<Block> data((result.pak.size() + 15) / 16);
        std::memcpy(data.data(), result.pak.data(), result.pak.size());
        P2ePak view{};
        const P2eResult opened = p2e_pak_open(&view, data.data(), result.pak.size());
        if (opened == P2E_OK && p2e_pak_world_memory(&view) > P2E_ARENA_BYTES)
            result.blockers.push_back("A scene needs " + std::to_string(p2e_pak_world_memory(&view) / 1024) + " KiB of state, more than the " +
                                      std::to_string(P2E_ARENA_BYTES / 1024) + " KiB the PS2 runtime gives it.");
    }
    return std::move(result);
}

} // namespace

CookResult cook(const Project& project, const Scene& scene, CookCache* cache, const std::string& scenePath,
                std::optional<std::string_view> gameDataSource)
{
    const auto dataPath = project.root / "data/game.p2data";
    const bool present = gameDataSource.has_value() || std::filesystem::exists(dataPath);
    const auto original = !gameDataSource && present ? readFile(dataPath) : std::string();
    const auto source = gameDataSource.value_or(original);
    if (present && source.empty()) fail("data/game.p2data: Expected a JSON object.");
    const GameDataSource gameData(source);
    CookCache local;
    CookCache& models = cache ? *cache : local;
    std::set<Id> without;
    CookResult result = cookPass(project, scene, cache, scenePath, gameData, present, models, without);
    if (result.blockers.empty() || result.atlases.empty()) return result;
    // No project that builds stops building over an atlas (C19): if leaving
    // some out is enough, their instances are cooked as before.
    CookResult next = result;
    std::map<Id, std::size_t> left;
    while (!next.blockers.empty() && !next.atlases.empty()) {
        const auto largest = std::max_element(next.atlases.begin(), next.atlases.end(),
                                              [](const auto& a, const auto& b) { return a.second < b.second; });
        without.insert(largest->first);
        left.insert(*largest);
        next = cookPass(project, scene, cache, scenePath, gameData, present, models, without);
    }
    if (!next.blockers.empty()) return result;
    for (const auto& [id, bytes] : left)
        next.warnings.push_back(project.findAsset(id)->name + ": its atlas (" + std::to_string(bytes / 1024) +
                                " KiB of GS memory) does not fit beside the rest, so it is drawn without a texture. "
                                "Choose an indexed format for the model in the asset list.");
    return next;
}

} // namespace p2e
