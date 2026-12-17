// What Play mode needs from the host: pad input and the PAK's sounds.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include <SDL3/SDL.h>

#include "p2e/mixer.h"

namespace p2e {

class PlayDevices {
public:
    PlayDevices() { p2e_mixer_init(&mixer_); }
    // Keyboard and the first gamepad, as a DualShock 2 would report them.
    P2eInput input(bool keyboard, bool firstPerson, bool driving);

    // When a world has been loaded: stops the last one's loops, and starts or
    // keeps the scene's music.
    void scene(const P2eWorld& world);
    // After a frame's steps: gives the world's sounds and loops the voices the
    // console would (p2e/mixer.h) and applies its volume and pitch changes.
    void update(P2eWorld& world);
    // Silences everything and sets the volumes back to full.
    void stop();
    // Forget decoded sounds; call whenever the PAK changes.
    void reset();
    void shutdown();

private:
    // Guarded by the stream's lock: the audio thread reads it.
    struct Voice {
        SDL_AudioStream* stream = nullptr;
        const std::vector<std::int16_t>* data = nullptr; // NULL: silent
        std::size_t at = 0;
        std::uint32_t left = 0, right = 0; // P2E_GAIN_ONE units
        bool loop = false;
    };
    static void SDLCALL feed(void* voice, SDL_AudioStream* stream, int needed, int total);
    bool open();
    const std::vector<std::int16_t>& samples(const P2ePak& pak, std::uint32_t entry, int& rate, std::uint64_t& id);
    void start(Voice& voice, const std::vector<std::int16_t>& data, int rate, bool loop);
    void apply(const P2eMix& mix); // stops, levels and rates of what is playing
    float ratio(std::uint32_t index) const;
    static void halt(Voice& voice);
    void level(std::uint32_t index);
    void silence();

    SDL_Gamepad* pad_ = nullptr;
    SDL_AudioDeviceID device_ = 0;
    P2eMixer mixer_{};
    std::array<Voice, P2E_VOICES> voices_; // as the mixer's: 0 is the music
    std::uint64_t musicId_ = 0;
    struct Sound {
        int rate = 0;
        std::vector<std::int16_t> data;
    };
    std::map<std::uint64_t, Sound> cache_; // by asset ID
};

} // namespace p2e
