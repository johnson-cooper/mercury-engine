#include "atlas.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <tuple>

#include <stb_image.h>

#include "p2e/runtime.h"

namespace p2e {
namespace {

constexpr int kSide = static_cast<int>(P2E_MAX_TEXTURE_SIZE);
constexpr int kSmallest = 8; // of a cell and of the atlas
// Exporters round the corners of a full image to just past 0 and 1.
constexpr float kSlack = 1.0f / 1024.0f;

struct Size {
    int width, height;
};

std::uint64_t contentHash(const Bytes& bytes)
{
    std::uint64_t h = 14695981039346656037ull;
    for (const std::uint8_t b : bytes) h = (h ^ b) * 1099511628211ull;
    return h;
}

// Larger cells first, each at the first free place that is a multiple of its
// own size. The places taken are kept in squares of the smallest cell.
bool pack(const std::vector<Size>& sizes, const std::vector<std::size_t>& order, int width, int height, std::vector<Atlas::Cell>& out)
{
    const int columns = width / kSmallest;
    std::vector<std::uint8_t> used(static_cast<std::size_t>(columns) * (height / kSmallest));
    out.assign(sizes.size(), {});
    for (const std::size_t i : order) {
        const Size& s = sizes[i];
        bool placed = false;
        for (int y = 0; !placed && y + s.height <= height; y += s.height) {
            for (int x = 0; !placed && x + s.width <= width; x += s.width) {
                // Cells never cross one already placed, which is at least as large.
                if (used[static_cast<std::size_t>(y / kSmallest) * columns + x / kSmallest]) continue;
                bool free = true;
                for (int v = y / kSmallest; free && v < (y + s.height) / kSmallest; v++)
                    for (int u = x / kSmallest; free && u < (x + s.width) / kSmallest; u++)
                        free = !used[static_cast<std::size_t>(v) * columns + u];
                if (!free) continue;
                for (int v = y / kSmallest; v < (y + s.height) / kSmallest; v++)
                    for (int u = x / kSmallest; u < (x + s.width) / kSmallest; u++) used[static_cast<std::size_t>(v) * columns + u] = 1;
                out[i] = {x, y, s.width, s.height};
                placed = true;
            }
        }
        if (!placed) return false;
    }
    return true;
}

// The smallest atlas that holds the cells; among equals the squarest, then the
// wider one.
bool arrange(const std::vector<Size>& sizes, Atlas& out)
{
    std::size_t area = 0;
    for (const Size& s : sizes) area += static_cast<std::size_t>(s.width) * s.height;
    if (area > static_cast<std::size_t>(kSide) * kSide) return false;
    std::vector<std::size_t> order(sizes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return std::tie(sizes[a].height, sizes[a].width) > std::tie(sizes[b].height, sizes[b].width);
    });
    std::vector<Size> atlases;
    for (int w = kSmallest; w <= kSide; w *= 2)
        for (int h = kSmallest; h <= kSide; h *= 2) atlases.push_back({w, h});
    std::sort(atlases.begin(), atlases.end(), [](const Size& a, const Size& b) {
        return std::make_tuple(a.width * a.height, std::max(a.width, a.height), a.height) <
               std::make_tuple(b.width * b.height, std::max(b.width, b.height), b.height);
    });
    for (const Size& a : atlases) {
        if (static_cast<std::size_t>(a.width) * a.height < area) continue;
        if (!pack(sizes, order, a.width, a.height, out.cells)) continue;
        out.width = a.width;
        out.height = a.height;
        return true;
    }
    return false;
}

std::string named(const std::vector<Size>& sizes)
{
    std::string out;
    for (std::size_t i = 0; i < sizes.size() && i < 8; i++)
        out += (i ? ", " : "") + std::to_string(sizes[i].width) + "x" + std::to_string(sizes[i].height);
    if (sizes.size() > 8) out += " and " + std::to_string(sizes.size() - 8) + " more";
    return out;
}

} // namespace

int powerOfTwo(int size)
{
    int p = kSmallest;
    while (p < size && p < kSide) p *= 2;
    return p;
}

void boxResize(const std::uint8_t* rgba, int width, int height, std::uint8_t* out, int outWidth, int outHeight)
{
    for (int y = 0; y < outHeight; y++) {
        const int y0 = y * height / outHeight, y1 = std::max(y0 + 1, (y + 1) * height / outHeight);
        for (int x = 0; x < outWidth; x++) {
            const int x0 = x * width / outWidth, x1 = std::max(x0 + 1, (x + 1) * width / outWidth);
            unsigned sum[4] = {0, 0, 0, 0}, count = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++, count++)
                    for (int c = 0; c < 4; c++) sum[c] += rgba[(static_cast<std::size_t>(sy) * width + sx) * 4 + c];
            for (int c = 0; c < 4; c++)
                out[(static_cast<std::size_t>(y) * outWidth + x) * 4 + c] = static_cast<std::uint8_t>((sum[c] + count / 2) / count);
        }
    }
}

bool buildAtlas(const Surfaces& surfaces, Atlas& out, std::string& note, std::string& why)
{
    out = Atlas{};
    const bool bare = std::find(surfaces.corner.begin(), surfaces.corner.end(), -1) != surfaces.corner.end();
    const std::size_t count = surfaces.images.size() + (bare ? 1 : 0);
    const std::string tooMany = "it has more images than a " + std::to_string(kSide) + "x" + std::to_string(kSide) + " atlas holds";
    if (count > static_cast<std::size_t>(kSide / kSmallest) * (kSide / kSmallest)) {
        why = tooMany;
        return false;
    }
    std::vector<Size> sizes;
    for (const Surfaces::Image& image : surfaces.images) {
        int w = 0, h = 0, n = 0;
        if (!image.problem.empty()) {
            why = image.label + " " + image.problem;
            return false;
        }
        if (!stbi_info_from_memory(image.bytes.data(), static_cast<int>(image.bytes.size()), &w, &h, &n)) {
            why = image.label + " is not a supported image";
            return false;
        }
        if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
            why = image.label + " is larger than 4096x4096";
            return false;
        }
        sizes.push_back({powerOfTwo(w), powerOfTwo(h)});
    }
    if (bare) sizes.push_back({kSmallest, kSmallest});

    const std::vector<Size> wanted = sizes;
    while (!arrange(sizes, out)) {
        bool smaller = false;
        for (Size& s : sizes) {
            if (s.width > kSmallest) s.width /= 2, smaller = true;
            if (s.height > kSmallest) s.height /= 2, smaller = true;
        }
        if (!smaller) {
            why = tooMany;
            return false;
        }
    }
    if (sizes[0].width != wanted[0].width || sizes[0].height != wanted[0].height ||
        !std::equal(sizes.begin(), sizes.end(), wanted.begin(),
                    [](const Size& a, const Size& b) { return a.width == b.width && a.height == b.height; }))
        note = "its textures (" + named(wanted) + ") do not fit a " + std::to_string(kSide) + "x" + std::to_string(kSide) +
               " atlas; they are cooked at " + named(sizes) + ".";

    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height * 4, 255);
    std::vector<std::uint8_t> covered(static_cast<std::size_t>(out.width) * out.height);
    for (std::size_t i = 0; i < out.cells.size(); i++) {
        const Atlas::Cell& cell = out.cells[i];
        const int width = cell.width - 2 * kAtlasBorder, height = cell.height - 2 * kAtlasBorder;
        Bytes content(static_cast<std::size_t>(width) * height * 4, 255);
        if (i < surfaces.images.size()) {
            const Surfaces::Image& image = surfaces.images[i];
            int w = 0, h = 0, n = 0;
            stbi_uc* pixels = stbi_load_from_memory(image.bytes.data(), static_cast<int>(image.bytes.size()), &w, &h, &n, 4);
            if (!pixels) {
                why = image.label + " is damaged";
                return false;
            }
            boxResize(pixels, w, h, content.data(), width, height);
            stbi_image_free(pixels);
            out.images.push_back(contentHash(image.bytes));
        } else {
            out.white = static_cast<int>(i);
        }
        for (int y = 0; y < cell.height; y++) {
            const int from = std::clamp(y - kAtlasBorder, 0, height - 1);
            for (int x = 0; x < cell.width; x++) {
                const std::size_t at = static_cast<std::size_t>(cell.y + y) * out.width + cell.x + x;
                std::memcpy(&out.rgba[at * 4], &content[(static_cast<std::size_t>(from) * width + std::clamp(x - kAtlasBorder, 0, width - 1)) * 4], 4);
                covered[at] = 1;
            }
        }
    }
    // Unused room repeats a colour already there, so it costs no palette entry.
    const std::size_t corner = static_cast<std::size_t>(out.cells[0].y) * out.width + out.cells[0].x;
    for (std::size_t i = 0; i < covered.size(); i++)
        if (!covered[i]) std::memcpy(&out.rgba[i * 4], &out.rgba[corner * 4], 4);
    return true;
}

bool mapToAtlas(const Atlas& atlas, const Surfaces& surfaces, std::vector<Vertex>& vertices, std::string& why)
{
    std::vector<int> cellOf;
    for (const Surfaces::Image& image : surfaces.images) {
        const auto at = std::find(atlas.images.begin(), atlas.images.end(), contentHash(image.bytes));
        cellOf.push_back(image.problem.empty() && at != atlas.images.end() ? static_cast<int>(at - atlas.images.begin()) : -1);
    }
    for (std::size_t i = 0; i < vertices.size(); i++) {
        const int image = i < surfaces.corner.size() ? surfaces.corner[i] : -1;
        const int index = image < 0 ? atlas.white : cellOf[image];
        if (index < 0) {
            why = image < 0 ? "has parts without a texture, and the atlas has no white cell"
                            : "uses " + surfaces.images[image].label + ", which the atlas does not hold";
            return false;
        }
        const Atlas::Cell& cell = atlas.cells[index];
        float u = 0.5f, v = 0.5f; // the middle of the white cell
        float width = static_cast<float>(cell.width), height = static_cast<float>(cell.height), inset = 0;
        if (image >= 0) {
            u = vertices[i].uv[0];
            v = vertices[i].uv[1];
            if (!(u >= -kSlack && u <= 1 + kSlack && v >= -kSlack && v <= 1 + kSlack)) {
                why = "has UVs outside 0..1 (a tiled texture)";
                return false;
            }
            u = std::clamp(u, 0.0f, 1.0f);
            v = std::clamp(v, 0.0f, 1.0f);
            width -= 2 * kAtlasBorder;
            height -= 2 * kAtlasBorder;
            inset = kAtlasBorder;
        }
        vertices[i].uv = {(static_cast<float>(cell.x) + inset + u * width) / static_cast<float>(atlas.width),
                          (static_cast<float>(cell.y) + inset + v * height) / static_cast<float>(atlas.height)};
    }
    return true;
}

} // namespace p2e
