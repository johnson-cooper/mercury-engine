// Drawing and tone helpers for the project templates, which generate all of
// their art and sound.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "audio.hpp"

namespace p2e {

struct Rgba { std::uint8_t r, g, b, a; };

struct Canvas {
    int width, height;
    std::vector<Rgba> px;
    Canvas(int w, int h) : width(w), height(h), px(static_cast<std::size_t>(w) * h, Rgba{0, 0, 0, 0}) {}
    void set(int x, int y, Rgba c)
    {
        if (x >= 0 && y >= 0 && x < width && y < height) px[static_cast<std::size_t>(y) * width + x] = c;
    }
    void rect(int x, int y, int w, int h, Rgba c)
    {
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) set(x + i, y + j, c);
    }
    void ellipse(float cx, float cy, float rx, float ry, Rgba c)
    {
        for (int y = static_cast<int>(cy - ry); y <= static_cast<int>(cy + ry); y++)
            for (int x = static_cast<int>(cx - rx); x <= static_cast<int>(cx + rx); x++) {
                const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
                if (dx * dx + dy * dy <= 1.0f) set(x, y, c);
            }
    }
    // 32-bit uncompressed TGA, top-left origin.
    std::string tga() const
    {
        std::string out(18, '\0');
        out[2] = 2;
        out[12] = static_cast<char>(width & 255);
        out[13] = static_cast<char>(width >> 8);
        out[14] = static_cast<char>(height & 255);
        out[15] = static_cast<char>(height >> 8);
        out[16] = 32;
        out[17] = 0x28;
        for (const Rgba& p : px) {
            out.push_back(static_cast<char>(p.b));
            out.push_back(static_cast<char>(p.g));
            out.push_back(static_cast<char>(p.r));
            out.push_back(static_cast<char>(p.a));
        }
        return out;
    }
};

// Deterministic speckle for textures.
inline int noise(int x, int y)
{
    // Unsigned: the products wrap, and signed overflow would be undefined.
    return static_cast<int>(((static_cast<std::uint32_t>(x) * 73856093u) ^ (static_cast<std::uint32_t>(y) * 19349663u)) >> 3 & 15u);
}

constexpr int kRate = 22050;

// A square-ish tone sliding from `from` to `to` Hz with a linear fade out.
inline void tone(std::vector<std::int16_t>& out, std::size_t at, float seconds, float from, float to, float volume, float duty = 0.5f)
{
    const auto count = static_cast<std::size_t>(seconds * kRate);
    if (out.size() < at + count) out.resize(at + count, 0);
    float phase = 0;
    for (std::size_t i = 0; i < count; i++) {
        const float t = static_cast<float>(i) / count;
        phase += (from + (to - from) * t) / kRate;
        phase -= std::floor(phase);
        const float envelope = std::min(1.0f, i / 80.0f) * (1.0f - t);
        const float v = (phase < duty ? 1.0f : -1.0f) * volume * envelope * 32767.0f;
        out[at + i] = static_cast<std::int16_t>(std::clamp(out[at + i] + static_cast<int>(v), -32768, 32767));
    }
}

inline std::string sound(const std::function<void(std::vector<std::int16_t>&)>& make)
{
    Wave w;
    w.rate = kRate;
    make(w.samples);
    return writeWav(w);
}

} // namespace p2e
