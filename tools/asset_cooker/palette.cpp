#include "palette.hpp"

#include <algorithm>
#include <cstring>
#include <map>

namespace p2e {
namespace {

struct Color {
    std::uint32_t value;
    std::size_t count;
};

int channel(std::uint32_t value, int c)
{
    std::uint8_t bytes[4];
    std::memcpy(bytes, &value, 4);
    return bytes[c];
}

struct Box {
    std::size_t first, last; // range of the colour list
    int widest = 0, spread = 0;
    std::size_t weight = 0;
};

Box measure(const std::vector<Color>& colors, std::size_t first, std::size_t last)
{
    Box box{first, last};
    for (int c = 0; c < 4; c++) {
        int lo = 255, hi = 0;
        for (std::size_t i = first; i < last; i++) {
            const int v = channel(colors[i].value, c);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        if (hi - lo > box.spread) {
            box.spread = hi - lo;
            box.widest = c;
        }
    }
    for (std::size_t i = first; i < last; i++) box.weight += colors[i].count;
    return box;
}

} // namespace

Indexed indexImage(const std::uint8_t* rgba, std::size_t pixels, std::size_t capacity)
{
    std::map<std::uint32_t, std::size_t> histogram;
    for (std::size_t i = 0; i < pixels; i++) {
        std::uint32_t v;
        std::memcpy(&v, rgba + i * 4, 4);
        histogram[v]++;
    }
    std::vector<Color> colors;
    colors.reserve(histogram.size());
    for (const auto& [value, count] : histogram) colors.push_back({value, count});

    Indexed out;
    out.colors = colors.size();
    out.indices.resize(pixels);
    std::map<std::uint32_t, std::uint8_t> index;
    if (colors.size() <= capacity) {
        for (const auto& c : colors) {
            index[c.value] = static_cast<std::uint8_t>(out.palette.size());
            out.palette.push_back(c.value);
        }
    } else {
        std::vector<Box> boxes{measure(colors, 0, colors.size())};
        while (boxes.size() < capacity) {
            // Split the box whose error matters most: wide and heavily used.
            std::size_t best = boxes.size();
            double score = 0;
            for (std::size_t i = 0; i < boxes.size(); i++) {
                const double s = static_cast<double>(boxes[i].spread) * static_cast<double>(boxes[i].weight);
                if (boxes[i].last - boxes[i].first > 1 && s > score) {
                    best = i;
                    score = s;
                }
            }
            if (best == boxes.size()) break;
            const Box box = boxes[best];
            std::sort(colors.begin() + box.first, colors.begin() + box.last, [&](const Color& a, const Color& b) {
                const int x = channel(a.value, box.widest), y = channel(b.value, box.widest);
                return x != y ? x < y : a.value < b.value;
            });
            // Cut at the weighted median, keeping both halves non-empty.
            std::size_t cut = box.first, seen = 0;
            while (cut < box.last - 1 && (seen += colors[cut].count) * 2 < box.weight) cut++;
            cut = std::max(cut, box.first + 1);
            boxes[best] = measure(colors, box.first, cut);
            boxes.push_back(measure(colors, cut, box.last));
        }
        for (const Box& box : boxes) {
            std::uint8_t mean[4];
            for (int c = 0; c < 4; c++) {
                std::size_t sum = 0;
                for (std::size_t i = box.first; i < box.last; i++) sum += static_cast<std::size_t>(channel(colors[i].value, c)) * colors[i].count;
                mean[c] = static_cast<std::uint8_t>((sum + box.weight / 2) / box.weight);
            }
            std::uint32_t v;
            std::memcpy(&v, mean, 4);
            for (std::size_t i = box.first; i < box.last; i++) index[colors[i].value] = static_cast<std::uint8_t>(out.palette.size());
            out.palette.push_back(v);
        }
    }
    for (std::size_t i = 0; i < pixels; i++) {
        std::uint32_t v;
        std::memcpy(&v, rgba + i * 4, 4);
        out.indices[i] = index[v];
    }
    return out;
}

} // namespace p2e
