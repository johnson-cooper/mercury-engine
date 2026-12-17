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

P2eInput PlayDevices::input(bool keyboard, bool firstPerson, bool driving)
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
        if (driving) { // up accelerates, down brakes, space is the handbrake
            if (in.buttons & P2E_PAD_UP) in.buttons |= P2E_PAD_CROSS;
            if (in.buttons & P2E_PAD_DOWN) in.buttons |= P2E_PAD_SQUARE;
            if (state[SDL_SCANCODE_SPACE]) {
                if (!state[SDL_SCANCODE_Z] && !(in.buttons & P2E_PAD_UP)) in.buttons &= ~P2E_PAD_CROSS;
                in.buttons |= P2E_PAD_CIRCLE;
            }
        }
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
        // Streamed music is elsewhere in the file; the preview's PAK is whole.
        const std::uint8_t* data = h->stream_offset ? pak.data + h->stream_offset : blob + h->data_offset;
        if (!h->stream_offset || h->stream_offset + static_cast<std::size_t>(h->data_size) <= pak.size)
            s.data = decodeAdpcm(data, h->data_size);
    }
    rate = s.rate;
    return s.data;
}

// The audio thread, with the stream locked: the next part of the sound, in stereo.
void SDLCALL PlayDevices::feed(void* userdata, SDL_AudioStream* stream, int needed, int)
{
    Voice& voice = *static_cast<Voice*>(userdata);
    std::int16_t out[2 * 512];
    while (needed > 0 && voice.data) {
        const std::size_t size = voice.data->size();
        const std::size_t frames = std::min({std::size_t{512}, size - voice.at, static_cast<std::size_t>(needed + 3) / 4});
        for (std::size_t i = 0; i < frames; i++) {
            const std::int32_t sample = (*voice.data)[voice.at + i];
            out[2 * i] = static_cast<std::int16_t>(sample * static_cast<std::int32_t>(voice.left) / static_cast<std::int32_t>(P2E_GAIN_ONE));
            out[2 * i + 1] = static_cast<std::int16_t>(sample * static_cast<std::int32_t>(voice.right) / static_cast<std::int32_t>(P2E_GAIN_ONE));
        }
        const int bytes = static_cast<int>(frames * 4);
        SDL_PutAudioStreamData(stream, out, bytes);
        needed -= bytes;
        voice.at += frames;
        if (voice.at == size) {
            voice.at = 0;
            if (!voice.loop) {
                voice.data = nullptr;
                SDL_FlushAudioStream(stream);
            }
        }
    }
}

void PlayDevices::halt(Voice& voice)
{
    if (!voice.stream) return;
    SDL_LockAudioStream(voice.stream);
    voice.data = nullptr;
    SDL_ClearAudioStream(voice.stream);
    SDL_UnlockAudioStream(voice.stream);
}

void PlayDevices::level(std::uint32_t index)
{
    Voice& voice = voices_[index];
    if (!voice.stream) return;
    SDL_LockAudioStream(voice.stream);
    p2e_mixer_gain(&mixer_, index, &voice.left, &voice.right);
    SDL_UnlockAudioStream(voice.stream);
}

void PlayDevices::start(Voice& voice, const std::vector<std::int16_t>& data, int rate, bool loop)
{
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, rate};
    if (!voice.stream) {
        voice.stream = SDL_CreateAudioStream(&spec, &spec);
        if (!voice.stream) return;
        SDL_SetAudioStreamGetCallback(voice.stream, feed, &voice);
        if (!SDL_BindAudioStream(device_, voice.stream)) {
            SDL_DestroyAudioStream(voice.stream);
            voice.stream = nullptr;
            return;
        }
    }
    SDL_LockAudioStream(voice.stream);
    SDL_ClearAudioStream(voice.stream);
    SDL_SetAudioStreamFormat(voice.stream, &spec, nullptr);
    voice.data = data.empty() ? nullptr : &data;
    voice.at = 0;
    voice.loop = loop;
    const auto index = static_cast<std::uint32_t>(&voice - voices_.data());
    p2e_mixer_gain(&mixer_, index, &voice.left, &voice.right);
    SDL_SetAudioStreamFrequencyRatio(voice.stream, ratio(index));
    SDL_UnlockAudioStream(voice.stream);
}

float PlayDevices::ratio(std::uint32_t index) const
{
    return static_cast<float>(mixer_.voice[index].pitch) / static_cast<float>(P2E_GAIN_ONE);
}

void PlayDevices::apply(const P2eMix& mix)
{
    for (std::uint32_t v = 0; v < P2E_VOICES; v++) {
        const std::uint32_t bit = 1u << v;
        if (mix.stopped & bit) halt(voices_[v]);
        if (mix.started & bit) continue; // start() sets its level and rate
        if (mix.levels & bit) level(v);
        if ((mix.pitch & bit) && voices_[v].stream) SDL_SetAudioStreamFrequencyRatio(voices_[v].stream, ratio(v));
    }
}

void PlayDevices::scene(const P2eWorld& world)
{
    apply(p2e_mixer_scene(&mixer_, &world));
    const std::uint32_t music = world.scene->music;
    if (music == P2E_NONE || !open()) {
        halt(voices_[0]);
        musicId_ = 0;
        return;
    }
    int rate = 0;
    std::uint64_t id = 0;
    const auto& data = samples(*world.pak, music, rate, id);
    if (id == musicId_) return;
    musicId_ = id;
    start(voices_[0], data, rate, true);
}

void PlayDevices::update(P2eWorld& world)
{
    const P2eMix mix = p2e_mixer_update(&mixer_, &world);
    apply(mix);
    for (std::uint32_t v = 0; v < P2E_VOICES; v++) {
        if (!(mix.started & (1u << v)) || !open()) continue;
        int rate = 0;
        std::uint64_t id = 0;
        const auto& data = samples(*world.pak, mixer_.voice[v].sound, rate, id);
        start(voices_[v], data, rate, mixer_.voice[v].loop != 0);
    }
}

void PlayDevices::silence()
{
    for (auto& v : voices_) halt(v);
    p2e_mixer_silence(&mixer_);
    musicId_ = 0;
}

void PlayDevices::stop()
{
    silence();
    p2e_mixer_init(&mixer_);
}

void PlayDevices::reset()
{
    silence(); // no voice may still read the cache
    cache_.clear();
}

void PlayDevices::shutdown()
{
    for (auto& v : voices_) {
        SDL_DestroyAudioStream(v.stream);
        v = {};
    }
    if (device_) SDL_CloseAudioDevice(device_);
    device_ = 0;
    if (pad_) SDL_CloseGamepad(pad_);
    pad_ = nullptr;
}

} // namespace p2e
