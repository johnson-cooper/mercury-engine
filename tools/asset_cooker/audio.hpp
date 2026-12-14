// WAV import and SPU2 ADPCM conversion. Host only.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace p2e {

struct Wave {
    std::uint32_t rate = 0;
    std::vector<std::int16_t> samples; // mono
};

// PCM 8 or 16 bit, mono or stereo (mixed down). Throws std::runtime_error.
Wave parseWav(const std::string& bytes);
std::string writeWav(const Wave& wave);

// 16-byte blocks of 28 samples, with end (and, if looping, loop) flags set.
// The last block is padded with silence.
std::vector<std::uint8_t> encodeAdpcm(const std::vector<std::int16_t>& samples, bool loop);
std::vector<std::int16_t> decodeAdpcm(const std::uint8_t* blocks, std::size_t bytes);

} // namespace p2e
