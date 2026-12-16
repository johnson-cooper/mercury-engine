#include "play.hpp"

#include <algorithm>
#include <cmath>

#include "audio.hpp"

namespace p2e {
namespace {

// The console backend's dead zone: 12 of 128 steps.
float axis(SDL_Gamepad* pad, SDL_GamepadAxis which)
{
    const float v = SDL_GetGamepadAxis(pad, which) / 32767.0f;
    const float dead = 12.0f / 128.0f;
    if (std::fabs(v) <= dead) return 0.0f;
    return std::clamp((std::fabs(v) - dead) / (1.0f - dead), 0.0f, 1.0f) * (v < 0 ? -1.0f : 1.0f);
}

} // namespace

P2eInput PlayDevices::input(bool keyboard, bool firstPerson)
{
    P2eInput in{};
    if (keyboard) {
        struct Key { SDL_Scancode key; std::uint32_t button; };
        static constexpr Key keys[] = {
            {SDL_SCANCODE_UP, P2E_PAD_UP},         {SDL_SCANCODE_W, P2E_PAD_UP},
            {SDL_SCANCODE_DOWN, P2E_PAD_DOWN},     {SDL_SCANCODE_S, P2E_PAD_DOWN},
            {SDL_SCANCODE_LEFT, P2E_PAD_LEFT},     {SDL_SCANCODE_A, P2E_PAD_LEFT},
            {SDL_SCANCODE_RIGHT, P2E_PAD_RIGHT},   {SDL_SCANCODE_D, P2E_PAD_RIGHT},
            {SDL_SCANCODE_SPACE, P2E_PAD_CROSS},   {SDL_SCANCODE_Z, P2E_PAD_CROSS},
            {SDL_SCANCODE_X, P2E_PAD_CIRCLE},      {SDL_SCANCODE_C, P2E_PAD_SQUARE},
            {SDL_SCANCODE_V, P2E_PAD_TRIANGLE},    {SDL_SCANCODE_RETURN, P2E_PAD_START},
            {SDL_SCANCODE_BACKSPACE, P2E_PAD_SELECT},
        };
        const bool* state = SDL_GetKeyboardState(nullptr);
        for (const auto& k : keys)
            if (state[k.key]) in.buttons |= k.button;
        if (firstPerson) { // WASD walks; the arrows are the right stick
            in.buttons &= ~(P2E_PAD_UP | P2E_PAD_DOWN | P2E_PAD_LEFT | P2E_PAD_RIGHT);
            if (state[SDL_SCANCODE_E]) in.buttons |= P2E_PAD_SQUARE;
            if (state[SDL_SCANCODE_F]) in.buttons |= P2E_PAD_R1;
            in.left_x = static_cast<float>(state[SDL_SCANCODE_D]) - static_cast<float>(state[SDL_SCANCODE_A]);
            in.left_y = static_cast<float>(state[SDL_SCANCODE_S]) - static_cast<float>(state[SDL_SCANCODE_W]);
            in.right_x = static_cast<float>(state[SDL_SCANCODE_RIGHT]) - static_cast<float>(state[SDL_SCANCODE_LEFT]);
            in.right_y = static_cast<float>(state[SDL_SCANCODE_DOWN]) - static_cast<float>(state[SDL_SCANCODE_UP]);
        }
    }

    if (pad_ && !SDL_GamepadConnected(pad_)) {
        SDL_CloseGamepad(pad_);
        pad_ = nullptr;
    }
    if (!pad_) {
        int count = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
            if (count) pad_ = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }
    }
    if (pad_) {
        struct Button { SDL_GamepadButton from; std::uint32_t to; };
        static constexpr Button buttons[] = {
            {SDL_GAMEPAD_BUTTON_DPAD_UP, P2E_PAD_UP},       {SDL_GAMEPAD_BUTTON_DPAD_DOWN, P2E_PAD_DOWN},
            {SDL_GAMEPAD_BUTTON_DPAD_LEFT, P2E_PAD_LEFT},   {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, P2E_PAD_RIGHT},
            {SDL_GAMEPAD_BUTTON_SOUTH, P2E_PAD_CROSS},      {SDL_GAMEPAD_BUTTON_EAST, P2E_PAD_CIRCLE},
            {SDL_GAMEPAD_BUTTON_WEST, P2E_PAD_SQUARE},      {SDL_GAMEPAD_BUTTON_NORTH, P2E_PAD_TRIANGLE},
            {SDL_GAMEPAD_BUTTON_START, P2E_PAD_START},      {SDL_GAMEPAD_BUTTON_BACK, P2E_PAD_SELECT},
            {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, P2E_PAD_L1},  {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, P2E_PAD_R1},
        };
        for (const auto& b : buttons)
            if (SDL_GetGamepadButton(pad_, b.from)) in.buttons |= b.to;
        // A stick at rest leaves what the keyboard set.
        const auto stick = [this](float& value, SDL_GamepadAxis which) {
            if (const float v = axis(pad_, which); v != 0.0f) value = v;
        };
        stick(in.left_x, SDL_GAMEPAD_AXIS_LEFTX);
        stick(in.left_y, SDL_GAMEPAD_AXIS_LEFTY);
        stick(in.right_x, SDL_GAMEPAD_AXIS_RIGHTX);
        stick(in.right_y, SDL_GAMEPAD_AXIS_RIGHTY);
    }
    return in;
}

bool PlayDevices::open()
{
    if (!device_) device_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    return device_ != 0;
}

const std::vector<std::int16_t>& PlayDevices::samples(const P2ePak& pak, std::uint32_t entry, int& rate, std::uint64_t& id)
{
    id = pak.entries[entry].asset_id;
    const auto* blob = static_cast<const std::uint8_t*>(p2e_pak_blob(&pak, entry));
    const auto* h = reinterpret_cast<const P2eSoundHeader*>(blob);
    // A looping copy of a sound is a separate entry under the same asset.
    Sound& s = cache_[h->loop ? ~id : id];
    if (s.data.empty()) {
        s.rate = static_cast<int>(h->sample_rate);
        s.data = decodeAdpcm(blob + h->data_offset, h->data_size);
    }
    rate = s.rate;
    return s.data;
}

bool PlayDevices::start(Voice& voice, const std::vector<std::int16_t>& data, int rate)
{
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, rate};
    if (!voice.stream) {
        voice.stream = SDL_CreateAudioStream(&spec, &spec);
        if (!voice.stream) return false;
        if (!SDL_BindAudioStream(device_, voice.stream)) return false;
    }
    SDL_ClearAudioStream(voice.stream);
    SDL_SetAudioStreamFormat(voice.stream, &spec, nullptr);
    return SDL_PutAudioStreamData(voice.stream, data.data(), static_cast<int>(data.size() * sizeof(std::int16_t)));
}

void PlayDevices::scene(const P2eWorld& world)
{
    const std::uint32_t music = world.scene->music;
    if (music == P2E_NONE || !open()) {
        if (music_.stream) SDL_ClearAudioStream(music_.stream);
        musicId_ = 0;
        return;
    }
    int rate = 0;
    std::uint64_t id = 0;
    const auto& data = samples(*world.pak, music, rate, id);
    if (id == musicId_) return;
    musicId_ = id;
    musicSamples_ = data;
    start(music_, musicSamples_, rate);
}

void PlayDevices::update(P2eWorld& world)
{
    for (std::uint32_t i = 0; i < world.sound_count && open(); i++) {
        int rate = 0;
        std::uint64_t id = 0;
        const auto& data = samples(*world.pak, world.sounds[i], rate, id);
        Voice& voice = voices_[next_++ % voices_.size()]; // oldest is replaced
        if (start(voice, data, rate)) SDL_FlushAudioStream(voice.stream);
    }
    world.sound_count = 0;
    // Queue another pass before the music runs out.
    if (musicId_ && music_.stream) {
        const int bytes = static_cast<int>(musicSamples_.size() * sizeof(std::int16_t));
        if (SDL_GetAudioStreamQueued(music_.stream) < bytes / 2) SDL_PutAudioStreamData(music_.stream, musicSamples_.data(), bytes);
    }
}

void PlayDevices::stop()
{
    for (auto& v : voices_)
        if (v.stream) SDL_ClearAudioStream(v.stream);
    if (music_.stream) SDL_ClearAudioStream(music_.stream);
    musicId_ = 0;
}

void PlayDevices::reset()
{
    stop();
    cache_.clear();
}

void PlayDevices::shutdown()
{
    for (auto& v : voices_) {
        SDL_DestroyAudioStream(v.stream);
        v.stream = nullptr;
    }
    SDL_DestroyAudioStream(music_.stream);
    music_.stream = nullptr;
    if (device_) SDL_CloseAudioDevice(device_);
    device_ = 0;
    if (pad_) SDL_CloseGamepad(pad_);
    pad_ = nullptr;
}

} // namespace p2e
