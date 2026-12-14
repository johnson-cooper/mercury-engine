// What Play mode needs from the host: pad input and the PAK's sounds.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include <SDL3/SDL.h>

#include "p2e/runtime.h"

namespace p2e {

class PlayDevices {
public:
    // Keyboard and the first gamepad, as a DualShock 2 would report them.
    P2eInput input(bool keyboard, bool firstPerson);

    // Starts or keeps the scene's music.
    void scene(const P2eWorld& world);
    // Plays the world's queued sounds, clears them and keeps the music looping.
    void update(P2eWorld& world);
    void stop();
    // Forget decoded sounds; call whenever the PAK changes.
    void reset();
    void shutdown();

private:
    struct Voice {
        SDL_AudioStream* stream = nullptr;
    };
    bool open();
    const std::vector<std::int16_t>& samples(const P2ePak& pak, std::uint32_t entry, int& rate, std::uint64_t& id);
    bool start(Voice& voice, const std::vector<std::int16_t>& data, int rate);

    SDL_Gamepad* pad_ = nullptr;
    SDL_AudioDeviceID device_ = 0;
    std::array<Voice, 8> voices_;
    std::size_t next_ = 0;
    Voice music_;
    std::uint64_t musicId_ = 0;
    std::vector<std::int16_t> musicSamples_;
    struct Sound {
        int rate = 0;
        std::vector<std::int16_t> data;
    };
    std::map<std::uint64_t, Sound> cache_; // by asset ID
};

} // namespace p2e
