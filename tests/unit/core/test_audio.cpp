#include "audio.hpp"
#include "areas.hpp"
#include "harness.hpp"

void audioTests(const std::filesystem::path&)
{
    p2e::Wave wave;
    wave.rate = 22050;
    for (int i = 0; i < 2000; i++) wave.samples.push_back(static_cast<std::int16_t>(12000 * std::sin(i * 0.13)));
    const p2e::Wave back = p2e::parseWav(p2e::writeWav(wave));
    CHECK(back.rate == wave.rate && back.samples == wave.samples);
    const auto blocks = p2e::encodeAdpcm(wave.samples, true);
    CHECK(blocks.size() == (2000 + 27) / 28 * 16);
    CHECK(blocks[1] == 6 && blocks[17] == 2 && blocks[blocks.size() - 15] == 3); // loop start, loop, loop end
    CHECK(p2e::encodeAdpcm(wave.samples, false)[1] == 0);
    const auto decoded = p2e::decodeAdpcm(blocks.data(), blocks.size());
    double signal = 0, noise = 0;
    for (std::size_t i = 0; i < wave.samples.size(); i++) {
        signal += double(wave.samples[i]) * wave.samples[i];
        noise += double(wave.samples[i] - decoded[i]) * (wave.samples[i] - decoded[i]);
    }
    CHECK(noise < signal / 1000); // better than 30 dB
}
