#include "audio.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace p2e {
namespace {

[[noreturn]] void fail(const char* message) { throw std::runtime_error(message); }

std::uint32_t little(const std::string& b, std::size_t at, int bytes)
{
    std::uint32_t v = 0;
    for (int i = 0; i < bytes; i++) v |= static_cast<std::uint32_t>(static_cast<unsigned char>(b[at + i])) << (8 * i);
    return v;
}

// SPU prediction filters, in 64ths.
constexpr int kFilter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};

int predict(int filter, int s1, int s2) { return (s1 * kFilter[filter][0] + s2 * kFilter[filter][1] + 32) >> 6; }

int clamp16(int v) { return std::clamp(v, -32768, 32767); }

} // namespace

Wave parseWav(const std::string& b)
{
    if (b.size() < 12 || b.compare(0, 4, "RIFF") != 0 || b.compare(8, 4, "WAVE") != 0) fail("Not a WAV file.");
    std::uint32_t channels = 0, bits = 0, rate = 0;
    std::size_t data = 0, length = 0;
    for (std::size_t at = 12; at + 8 <= b.size();) {
        const std::uint32_t size = little(b, at + 4, 4);
        if (size > b.size() - at - 8) fail("Truncated WAV chunk.");
        if (b.compare(at, 4, "fmt ") == 0) {
            if (size < 16 || little(b, at + 8, 2) != 1) fail("Only uncompressed PCM WAV is supported.");
            channels = little(b, at + 10, 2);
            rate = little(b, at + 12, 4);
            bits = little(b, at + 22, 2);
        } else if (b.compare(at, 4, "data") == 0) {
            data = at + 8;
            length = size;
        }
        at += 8 + size + (size & 1);
    }
    if (!data || (channels != 1 && channels != 2) || (bits != 8 && bits != 16)) fail("WAV must be 8 or 16 bit, mono or stereo.");
    if (rate < 4000 || rate > 48000) fail("WAV sample rate must be 4000..48000 Hz.");
    const std::size_t frame = channels * bits / 8;
    Wave wave;
    wave.rate = rate;
    wave.samples.resize(length / frame);
    for (std::size_t i = 0; i < wave.samples.size(); i++) {
        int sum = 0;
        for (std::uint32_t c = 0; c < channels; c++) {
            const std::size_t at = data + i * frame + c * bits / 8;
            sum += bits == 16 ? static_cast<std::int16_t>(little(b, at, 2)) : (static_cast<int>(little(b, at, 1)) - 128) * 256;
        }
        wave.samples[i] = static_cast<std::int16_t>(sum / static_cast<int>(channels));
    }
    if (wave.samples.empty()) fail("WAV has no samples.");
    return wave;
}

std::string writeWav(const Wave& wave)
{
    std::string out = "RIFF";
    const auto put = [&out](std::uint32_t v, int bytes) {
        for (int i = 0; i < bytes; i++) out.push_back(static_cast<char>((v >> (8 * i)) & 255));
    };
    const std::uint32_t length = static_cast<std::uint32_t>(wave.samples.size() * 2);
    put(36 + length, 4);
    out += "WAVEfmt ";
    put(16, 4);
    put(1, 2); // PCM
    put(1, 2); // mono
    put(wave.rate, 4);
    put(wave.rate * 2, 4);
    put(2, 2);
    put(16, 2);
    out += "data";
    put(length, 4);
    for (const auto s : wave.samples) put(static_cast<std::uint16_t>(s), 2);
    return out;
}

std::vector<std::uint8_t> encodeAdpcm(const std::vector<std::int16_t>& samples, bool loop, bool freshStart)
{
    const std::size_t blocks = (samples.size() + 27) / 28;
    std::vector<std::uint8_t> out(blocks * 16, 0);
    int h1 = 0, h2 = 0; // decoder history
    for (std::size_t n = 0; n < blocks; n++) {
        int in[28] = {};
        for (int i = 0; i < 28 && n * 28 + i < samples.size(); i++) in[i] = samples[n * 28 + i];
        double best = std::numeric_limits<double>::max();
        std::uint8_t bytes[14] = {}, header = 0;
        int next1 = 0, next2 = 0;
        // Try every filter and shift, decoding as the SPU will.
        const int filters = freshStart && n == 0 ? 1 : 5;
        for (int filter = 0; filter < filters; filter++) {
            for (int shift = 0; shift <= 12; shift++) {
                std::uint8_t trial[14] = {};
                int s1 = h1, s2 = h2;
                double error = 0;
                for (int i = 0; i < 28 && error < best; i++) {
                    const int predicted = predict(filter, s1, s2), step = 1 << (12 - shift);
                    const int want = in[i] - predicted;
                    const int nibble = std::clamp((want >= 0 ? want + step / 2 : want - step / 2) / step, -8, 7);
                    const int decoded = clamp16(predicted + nibble * step);
                    trial[i / 2] |= static_cast<std::uint8_t>((nibble & 15) << (i % 2 * 4));
                    error += static_cast<double>(in[i] - decoded) * (in[i] - decoded);
                    s2 = s1;
                    s1 = decoded;
                }
                if (error < best) {
                    best = error;
                    header = static_cast<std::uint8_t>(filter << 4 | shift);
                    std::memcpy(bytes, trial, sizeof bytes);
                    next1 = s1;
                    next2 = s2;
                }
            }
        }
        h1 = next1;
        h2 = next2;
        std::uint8_t* block = &out[n * 16];
        block[0] = header;
        block[1] = static_cast<std::uint8_t>((loop ? 2 | (n == 0 ? 4 : 0) : 0) | (n + 1 == blocks ? 1 : 0));
        std::memcpy(block + 2, bytes, sizeof bytes);
    }
    return out;
}

std::vector<std::int16_t> decodeAdpcm(const std::uint8_t* data, std::size_t size)
{
    std::vector<std::int16_t> out;
    out.reserve(size / 16 * 28);
    int s1 = 0, s2 = 0;
    for (std::size_t at = 0; at + 16 <= size; at += 16) {
        const int shift = std::min<int>(data[at] & 15, 12), filter = std::min<int>(data[at] >> 4, 4);
        for (int i = 0; i < 28; i++) {
            const int raw = (data[at + 2 + i / 2] >> (i % 2 * 4)) & 15;
            const int nibble = raw >= 8 ? raw - 16 : raw;
            const int decoded = clamp16(predict(filter, s1, s2) + nibble * (1 << (12 - shift)));
            out.push_back(static_cast<std::int16_t>(decoded));
            s2 = s1;
            s1 = decoded;
        }
    }
    return out;
}

} // namespace p2e
