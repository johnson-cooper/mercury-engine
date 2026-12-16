#include <string>
#include <vector>

#include "audio.hpp"
#include "areas.hpp"
#include "harness.hpp"
#include "p2e/mixer.h"
#include "project.hpp"
#include "../../fixtures/mixer/replay.h"

namespace {

std::vector<std::string> lines;
void keep(const char* line) { lines.emplace_back(line); }

p2e::Wave tone(std::uint32_t rate, std::uint32_t steps)
{
    p2e::Wave wave;
    wave.rate = rate;
    wave.samples.resize(static_cast<std::size_t>(steps) * (rate / 60));
    for (std::size_t i = 0; i < wave.samples.size(); i++)
        wave.samples[i] = static_cast<std::int16_t>(i % 40 < 20 ? 3000 : -3000);
    return wave;
}

// The fixture project with its generated sounds, cooked and loaded.
struct Mixing {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    P2eGame game{};
    P2eMixer mixer;
    MixIds ids{};

    bool load(const fs::path& dir)
    {
        const fs::path root = dir / "mixer";
        fs::copy(fs::path(P2E_FIXTURE_DIR) / "mixer" / "project", root, fs::copy_options::recursive);
        fs::create_directories(root / "assets");
        // The music is long enough to be streamed, so its volume is checked on that path.
        const struct { const char* name; const char* id; std::uint32_t rate, steps; bool loops; } sounds[] = {
            {"short.wav", "00000000000001a1", MIX_RATE, MIX_SHORT, false}, {"mid.wav", "00000000000001a2", MIX_RATE, MIX_MID, false},
            {"long.wav", "00000000000001a3", MIX_RATE, MIX_LONG, false}, {"music.wav", "00000000000001a4", 48000, 720, false},
            {"hum.wav", "00000000000001a5", MIX_RATE, MIX_HUM, true}, {"tune.wav", "00000000000001a6", MIX_TUNE_RATE, MIX_TUNE, false}};
        for (const auto& s : sounds) {
            p2e::writeFileAtomic(root / "assets" / s.name, p2e::writeWav(tone(s.rate, s.steps)));
            p2e::writeFileAtomic(root / "assets" / (std::string(s.name) + ".meta"),
                                 std::string("{\"id\": \"") + s.id + (s.loops ? "\", \"loops\": true}\n" : "\"}\n"));
        }
        p2e::Project project = p2e::loadProject(root / "project.p2proj");
        project.scanAssets();
        const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
        // The hum is referenced by a trigger, the one warning the fixture draws.
        CHECK(cooked.blockers.empty() && cooked.warnings.size() == 1 &&
              cooked.warnings[0] == "Hum: hum.wav has Loops on, so it will not play as the trigger sound.");
        data = aligned(cooked.pak);
        if (p2e_pak_open(&pak, data.data(), cooked.pak.size()) != P2E_OK) return false;
        arena.assign(p2e_pak_world_memory(&pak) / 16 + 1, Block{});
        ids = mix_ids(&pak);
        CHECK(cooked.streamedBytes > P2E_STREAM_SOUND_BYTES);
        p2e_mixer_init(&mixer);
        return start(pak.header->startup_scene);
    }
    bool start(std::uint32_t scene)
    {
        if (p2e_world_init(&w, &pak, scene, arena.data(), arena.size() * 16) != P2E_OK) return false;
        p2e_world_bind(&w, nullptr, 0, &game);
        return true;
    }
    void step(int count = 1)
    {
        const P2eInput input{};
        for (int i = 0; i < count; i++) p2e_world_update(&w, 1.0f / 60.0f, &input);
    }
    P2eMix mix() { return p2e_mixer_update(&mixer, &w); }
    P2eMix loaded() { return p2e_mixer_scene(&mixer, &w); }
    void fresh()
    {
        p2e_mixer_init(&mixer);
        CHECK(start(pak.header->startup_scene));
    }
};

// The effect voices that should be sounding: a loop, or a sound not at its end.
std::uint32_t mix_sounding(const P2eMixer *m)
{
    uint32_t v, mask = 0;
    for (v = 1; v < P2E_VOICES; v++)
        if (m->voice[v].loop || (m->voice[v].order && (int32_t)(m->voice[v].ends - m->step) > 0)) mask |= 1u << v;
    return mask;
}

// Runs the scripted sequence as the console does, one step a frame, and keeps
// what it prints and the registers it should leave.
void scripted(Mixing& m)
{
    lines.clear();
    m.fresh();
    std::uint16_t registers[P2E_VOICES][2], pitch[P2E_VOICES] = {}, fade = P2E_GAIN_ONE;
    for (std::uint32_t v = 0; v < P2E_VOICES; v++)
        registers[v][0] = registers[v][1] = static_cast<std::uint16_t>(v ? MIX_EFFECT_BASE : MIX_MUSIC_BASE);
    const auto apply = [&](P2eMix mix) {
        mix_report(&m.w, &m.mixer, mix, &fade, keep);
        for (std::uint32_t v = 0; v < P2E_VOICES; v++) {
            if ((mix.started | mix.pitch) & (1u << v)) pitch[v] = static_cast<std::uint16_t>(mix_pitch(&m.pak, &m.mixer, v));
            if (!(mix.levels & (1u << v))) continue;
            std::uint32_t left, right;
            p2e_mixer_gain(&m.mixer, v, &left, &right);
            const std::uint32_t base = v ? MIX_EFFECT_BASE : MIX_MUSIC_BASE;
            registers[v][0] = static_cast<std::uint16_t>(p2e_mixer_level(base, left));
            registers[v][1] = static_cast<std::uint16_t>(p2e_mixer_level(base, right));
        }
    };
    apply(m.loaded());
    for (unsigned step = 1; step <= MIX_REPLAY_STEPS; step++) {
        m.step();
        mix_script(&m.w, step);
        apply(m.mix());
        if (mix_checkpoint(step)) {
            mix_registers(step, registers, keep);
            if (step >= MIX_LOOPS_STEP) mix_voices(step, mix_sounding(&m.mixer), pitch, keep);
        }
        if (m.w.next_scene != P2E_NONE) {
            CHECK(m.start(m.w.next_scene));
            apply(m.loaded());
        }
    }
}

void queueRules(Mixing& m)
{
    m.fresh();
    m.step();
    for (int i = 0; i < 8; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, i == 3 || i == 6 ? 10 : 100 + i);
    CHECK(m.w.sound_count == 8);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 10); // equal to the lowest: dropped
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 9);
    CHECK(m.w.sounds[3].sound == m.ids.lengthy && m.w.sounds[6].sound == m.ids.lengthy);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 11); // the latest of the lowest gives way, in place
    CHECK(m.w.sounds[6].sound == m.ids.mid && m.w.sounds[6].priority == 11 && m.w.sounds[3].priority == 10);
    p2e_play_sound_ex(&m.w, m.ids.brief, 1, 0, 255);
    CHECK(m.w.sounds[3].sound == m.ids.brief && m.w.sound_count == 8);

    m.w.sound_count = 0;
    p2e_play_sound(&m.w, m.ids.mid);
    CHECK(m.w.sounds[0].left == P2E_GAIN_ONE && m.w.sounds[0].right == P2E_GAIN_ONE && m.w.sounds[0].priority == 128);
    p2e_play_sound_ex(&m.w, m.ids.mid, -1, 0, -5);
    CHECK(m.w.sounds[1].left == 0 && m.w.sounds[1].right == 0 && m.w.sounds[1].priority == 0);
    p2e_play_sound_ex(&m.w, m.ids.mid, 5, -7, 999);
    CHECK(m.w.sounds[2].left == P2E_GAIN_ONE && m.w.sounds[2].right == 0 && m.w.sounds[2].priority == 255);
    p2e_play_sound_ex(&m.w, m.ids.mid, 0.5f, 0.5f, 1);
    CHECK(m.w.sounds[3].left == P2E_GAIN_ONE / 4 && m.w.sounds[3].right == P2E_GAIN_ONE / 2);
    const float nan = std::nanf("");
    p2e_play_sound_ex(&m.w, m.ids.mid, nan, 0, 1);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, -nan, 1);
    p2e_play_sound(&m.w, m.ids.music); // looping
    p2e_play_sound(&m.w, P2E_NONE);
    p2e_play_sound(&m.w, m.pak.header->startup_scene);
    CHECK(m.w.sound_count == 4);
}

void allocationRules(Mixing& m)
{
    m.fresh();
    m.step();
    CHECK(p2e_sound_steps(&m.pak, m.ids.brief) == MIX_SHORT && p2e_sound_steps(&m.pak, m.ids.lengthy) == MIX_LONG);
    CHECK(p2e_sound_steps(&m.pak, m.ids.music) == 0);
    // Voices 1..16 in order; voice 0 is never given to an effect.
    for (int batch = 0; batch < 2; batch++) {
        for (int i = 0; i < 8; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, batch * 8 + i == 5 ? 40 : 50);
        const P2eMix mix = m.mix();
        CHECK(mix.started == (batch ? 0x1FE00u : 0x1FEu) && mix.levels == mix.started);
    }
    // All busy: a lower priority is dropped, the lowest is taken first, then the oldest.
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 39);
    CHECK(m.mix().started == 0);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 50);
    CHECK(m.mix().started == 1u << 6);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 50);
    CHECK(m.mix().started == 1u << 1);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 50);
    CHECK(m.mix().started == 1u << 2);

    // A voice is busy for its sample's length in steps, then free.
    m.fresh();
    for (int i = 0; i < 8; i++) p2e_play_sound(&m.w, i ? m.ids.lengthy : m.ids.brief);
    CHECK(m.mix().started == 0x1FEu);
    for (int i = 0; i < 8; i++) p2e_play_sound(&m.w, m.ids.lengthy);
    CHECK(m.mix().started == 0x1FE00u);
    m.step(MIX_SHORT - 1);
    CHECK(m.mix().started == 0 && m.mixer.step == MIX_SHORT - 1);
    p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, 0);
    CHECK(m.mix().started == 0); // still busy, and outranked
    m.step();
    p2e_play_sound_ex(&m.w, m.ids.brief, 1, 0, 0);
    CHECK(m.mix().started == 1u << 1); // free, so priority does not matter

    // Free voices go least recently started first, not lowest number first.
    m.fresh();
    p2e_play_sound(&m.w, m.ids.lengthy);
    p2e_play_sound(&m.w, m.ids.brief);
    CHECK(m.mix().started == 0x6u);
    p2e_play_sound(&m.w, m.ids.brief);
    CHECK(m.mix().started == 1u << 3); // never started before used
    m.step(MIX_LONG);
    for (int i = 0; i < 8; i++) p2e_play_sound(&m.w, m.ids.brief);
    CHECK(m.mix().started == 0xFF0u);
    for (int i = 0; i < 5; i++) p2e_play_sound(&m.w, m.ids.brief);
    CHECK(m.mix().started == 0x1F000u);
    p2e_play_sound(&m.w, m.ids.brief);
    CHECK(m.mix().started == 0x2u); // then voice 1, started longest ago
}

void levelRules(Mixing& m)
{
    m.fresh();
    std::uint32_t left, right;
    CHECK(p2e_mixer_level(MIX_EFFECT_BASE, P2E_GAIN_ONE) == MIX_EFFECT_BASE && p2e_mixer_level(0x3FFF, 0) == 0);
    p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, -0.5f, 100);
    CHECK(m.mix().started == 0x2u);
    p2e_mixer_gain(&m.mixer, 1, &left, &right);
    CHECK(left == P2E_GAIN_ONE && right == P2E_GAIN_ONE / 2);

    // A volume reaches what is playing, without starting it again.
    p2e_set_effects_volume(&m.w, 0.5f);
    P2eMix mix = m.mix();
    CHECK(mix.started == 0 && mix.levels == 0x2u && m.w.bus_set == 0);
    p2e_mixer_gain(&m.mixer, 1, &left, &right);
    CHECK(left == P2E_GAIN_ONE / 2 && right == P2E_GAIN_ONE / 4);
    p2e_set_effects_volume(&m.w, 0.5f);
    CHECK(m.mix().levels == 0); // unchanged: nothing to send
    p2e_set_music_volume(&m.w, 0.25f);
    CHECK(m.mix().levels == 0x1u);
    p2e_mixer_gain(&m.mixer, 0, &left, &right);
    CHECK(left == P2E_GAIN_ONE / 4 && right == P2E_GAIN_ONE / 4);
    p2e_set_music_volume(&m.w, std::nanf(""));
    CHECK(m.mix().levels == 0);

    // The mixer outlives the scene, and so do the volumes and the voices.
    CHECK(m.start(m.pak.header->startup_scene));
    p2e_play_sound(&m.w, m.ids.mid);
    CHECK(m.mix().started == 0x4u);
    p2e_mixer_gain(&m.mixer, 2, &left, &right);
    CHECK(left == P2E_GAIN_ONE / 2 && right == P2E_GAIN_ONE / 2);
    p2e_mixer_silence(&m.mixer);
    CHECK(m.mixer.bus[P2E_BUS_EFFECTS] == P2E_GAIN_ONE / 2 && !m.mixer.voice[2].order);
}

// Where a sound at a position ends up: the gains of the request it queues.
bool heard(Mixing& m, float x, float y, float z, float range, std::uint32_t left, std::uint32_t right)
{
    m.w.sound_count = 0;
    mix_at(&m.w, m.ids.lengthy, x, y, z, range, 1);
    return m.w.sound_count == 1 && m.w.sounds[0].left == left && m.w.sounds[0].right == right;
}

bool silent(Mixing& m, float x, float y, float z, float range)
{
    m.w.sound_count = 0;
    mix_at(&m.w, m.ids.lengthy, x, y, z, range, 1);
    return m.w.sound_count == 0;
}

void positionRules(Mixing& m)
{
    m.fresh();
    m.step();
    // 2D: from the centre of the screen.
    CHECK(heard(m, 320, 224, 0, 100, 4096, 4096));
    CHECK(heard(m, 480, 224, 0, 320, 1024, 2048));
    CHECK(heard(m, 160, 224, 0, 320, 2048, 1024));
    CHECK(heard(m, 960, 224, 0, 1280, 0, 2048)); // beyond the edge: hard over
    CHECK(heard(m, 320, 424, 0, 400, 2048, 2048)); // height only attenuates
    CHECK(silent(m, 720, 224, 0, 400) && silent(m, 9000, 224, 0, 400));
    CHECK(silent(m, 320, 224, 0, 0) && silent(m, 320, 224, 0, -1) && silent(m, 320, 224, 0, std::nanf("")));
    CHECK(silent(m, std::nanf(""), 224, 0, 100) && silent(m, 320, 224, std::nanf(""), 100));
    m.w.camera[0] = 1000; // the listener follows the view
    CHECK(heard(m, 1320, 224, 0, 100, 4096, 4096));
    m.w.camera[0] = 0;

    // 3D: from the camera, panning along its right axis.
    const std::uint32_t eye = p2e_find(&m.w, p2e_hash("eye"), P2E_NONE);
    CHECK(eye != P2E_NONE && !p2e_enabled(&m.w, eye));
    p2e_activate(&m.w, eye);
    m.step();
    CHECK(heard(m, 3, 0, -4, 10, 819, 2048));
    CHECK(heard(m, -3, 0, -4, 10, 2048, 819));
    CHECK(heard(m, 0, 0, -5, 10, 2048, 2048));
    CHECK(heard(m, 0, 5, 0, 10, 2048, 2048));
    CHECK(heard(m, 0.5f, 0, 0, 10, 1946, 3891)); // within one unit the pan eases
    CHECK(silent(m, 0, 0, -10, 10));
    // Turned to face +X, what was ahead is now on the left.
    p2e_rotate(&m.w, eye, 1, -1.5707964f);
    m.step();
    m.w.sound_count = 0;
    mix_at(&m.w, m.ids.lengthy, 0, 0, -5, 10, 1);
    CHECK(m.w.sound_count == 1 && m.w.sounds[0].left == 2048 && m.w.sounds[0].right < 8);
}

// --- Contract C17: loops, handles, their voices and the music's fade ---------

bool none(const P2eMix& mix) { return !(mix.started | mix.levels | mix.stopped | mix.pitch); }

// The voice playing a handle's loop, or 0.
std::uint32_t voiceOf(const Mixing& m, std::uint32_t handle)
{
    for (std::uint32_t v = 1; v < P2E_VOICES; v++)
        if (handle && m.mixer.voice[v].loop == handle) return v;
    return 0;
}

std::uint32_t loop(Mixing& m, int priority, float volume = 1.0f)
{
    return p2e_loop_sound(&m.w, m.ids.hum, volume, 0.0f, priority);
}

void handleRules(Mixing& m)
{
    m.fresh();
    m.step();
    const float nan = std::nanf(""), at[3] = {320, 224, 0}, nowhere[3] = {320, nan, 0};
    // Only a resident looping sound can loop, and a loop cannot be a one-shot.
    for (const std::uint32_t sound : {m.ids.brief, m.ids.music, m.pak.header->startup_scene, std::uint32_t{P2E_NONE}}) {
        CHECK(p2e_loop_sound(&m.w, sound, 1, 0, 100) == 0);
        CHECK(p2e_loop_sound_at(&m.w, sound, at, 100, 100) == 0);
    }
    p2e_play_sound(&m.w, m.ids.hum);
    CHECK(m.w.sound_count == 0 && p2e_sound_steps(&m.pak, m.ids.hum) == 0);
    // Values that are not numbers, and a range of 0 or less.
    CHECK(!p2e_loop_sound(&m.w, m.ids.hum, nan, 0, 1) && !p2e_loop_sound(&m.w, m.ids.hum, 1, nan, 1));
    CHECK(!p2e_loop_sound_at(&m.w, m.ids.hum, nowhere, 100, 1) && !p2e_loop_sound_at(&m.w, m.ids.hum, at, nan, 1));
    CHECK(!p2e_loop_sound_at(&m.w, m.ids.hum, at, 0, 1) && !p2e_loop_sound_at(&m.w, m.ids.hum, at, -1, 1));
    CHECK(!p2e_loop_sound_at(&m.w, m.ids.hum, nullptr, 100, 1));
    // Eight loops, each with its own handle; volume, pan and priority are clamped.
    std::uint32_t handle[P2E_MAX_LOOPS];
    handle[0] = p2e_loop_sound(&m.w, m.ids.hum, 5.0f, -7.0f, 999);
    CHECK(m.w.loops[0].left == P2E_GAIN_ONE && m.w.loops[0].right == 0 && m.w.loops[0].priority == 255);
    handle[1] = p2e_loop_sound(&m.w, m.ids.hum, -1.0f, 0.0f, -3);
    CHECK(m.w.loops[1].left == 0 && m.w.loops[1].priority == 0);
    for (std::uint32_t i = 2; i < P2E_MAX_LOOPS; i++) handle[i] = loop(m, 100);
    for (std::uint32_t i = 0; i < P2E_MAX_LOOPS; i++) CHECK(handle[i] && (!i || handle[i] > handle[i - 1]));
    CHECK(loop(m, 255) == 0);

    // A stopped handle does nothing, and its place gets another one.
    p2e_loop_stop(&m.w, handle[2]);
    const std::uint32_t next = loop(m, 100, 0.5f);
    CHECK(next > handle[P2E_MAX_LOOPS - 1] && m.w.loops[2].handle == next);
    for (const std::uint32_t stale : {handle[2], std::uint32_t{0}}) {
        p2e_loop_set_level(&m.w, stale, 1, 1);
        p2e_loop_set_pitch(&m.w, stale, 2);
        p2e_loop_set_position(&m.w, stale, at);
        p2e_loop_stop(&m.w, stale);
    }
    CHECK(m.w.loops[2].handle == next && m.w.loops[2].left == P2E_GAIN_ONE / 2 && m.w.loops[2].pitch == P2E_GAIN_ONE);

    // Level for a plain loop, position for a positional one; pitch is clamped.
    p2e_loop_set_level(&m.w, next, 0.25f, 0.5f);
    CHECK(m.w.loops[2].left == P2E_GAIN_ONE / 8 && m.w.loops[2].right == P2E_GAIN_ONE / 4);
    p2e_loop_set_level(&m.w, next, nan, 0);
    p2e_loop_set_level(&m.w, next, 1, nan);
    p2e_loop_set_position(&m.w, next, at);
    CHECK(m.w.loops[2].left == P2E_GAIN_ONE / 8 && m.w.loops[2].range == 0 && m.w.loops[2].position[0] == 0);
    p2e_loop_set_pitch(&m.w, next, 0.1f);
    CHECK(m.w.loops[2].pitch == P2E_PITCH_MIN);
    p2e_loop_set_pitch(&m.w, next, 9.0f);
    CHECK(m.w.loops[2].pitch == P2E_PITCH_MAX);
    p2e_loop_set_pitch(&m.w, next, 1.25f);
    p2e_loop_set_pitch(&m.w, next, nan);
    CHECK(m.w.loops[2].pitch == 5120);
    p2e_loop_stop(&m.w, handle[3]);
    const std::uint32_t placed = p2e_loop_sound_at(&m.w, m.ids.hum, at, 100, 7);
    const float moved[3] = {400, 224, 0};
    p2e_loop_set_level(&m.w, placed, 0.5f, 1.0f);
    p2e_loop_set_position(&m.w, placed, nowhere);
    CHECK(m.w.loops[3].handle == placed && m.w.loops[3].left == 0 && m.w.loops[3].position[0] == 320);
    p2e_loop_set_position(&m.w, placed, moved);
    CHECK(m.w.loops[3].position[0] == 400);

    // A scene load, a restart included, ends every loop, and no handle returns.
    CHECK(m.start(m.pak.header->startup_scene));
    for (const auto& l : m.w.loops) CHECK(!l.handle);
    const std::uint32_t after = loop(m, 100);
    CHECK(after > placed);
    p2e_loop_stop(&m.w, handle[0]);
    p2e_loop_set_pitch(&m.w, handle[0], 2);
    CHECK(m.w.loops[0].handle == after && m.w.loops[0].pitch == P2E_GAIN_ONE);
    // A world without a game counts its own.
    m.w.game = nullptr;
    const std::uint32_t own = loop(m, 100);
    CHECK(own && m.w.loops[1].handle == own);
}

void loopVoiceRules(Mixing& m)
{
    // A loop holds its voice for as long as it lasts.
    m.fresh();
    const std::uint32_t first = loop(m, 100);
    P2eMix mix = m.mix();
    CHECK(mix.started == 0x2u && mix.levels == 0x2u && !mix.stopped && voiceOf(m, first) == 1);
    CHECK(m.mixer.voice[1].sound == m.ids.hum && m.mixer.voice[1].pitch == P2E_GAIN_ONE);
    m.step(MIX_HUM * 10);
    CHECK(none(m.mix()));
    // A change of level or pitch restarts nothing.
    p2e_loop_set_level(&m.w, first, 0.5f, -1.0f);
    mix = m.mix();
    CHECK(!mix.started && mix.levels == 0x2u && !mix.pitch);
    p2e_loop_set_pitch(&m.w, first, 1.5f);
    mix = m.mix();
    CHECK(!mix.started && !mix.levels && mix.pitch == 0x2u && m.mixer.voice[1].pitch == 6144);
    // The effects volume applies to it.
    p2e_set_effects_volume(&m.w, 0.5f);
    CHECK(m.mix().levels == 0x2u);
    std::uint32_t left, right;
    p2e_mixer_gain(&m.mixer, 1, &left, &right);
    CHECK(left == P2E_GAIN_ONE / 4 && right == 0);
    // Stopping it frees the voice.
    p2e_loop_stop(&m.w, first);
    mix = m.mix();
    CHECK(mix.stopped == 0x2u && !mix.started && !m.mixer.voice[1].loop);
    CHECK(none(m.mix()));

    // With every voice busy, a loop needs one of strictly lower priority.
    m.fresh();
    for (int i = 0; i < 8; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, 100);
    m.mix();
    for (int i = 0; i < 8; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, 100);
    m.mix();
    const std::uint32_t equal = loop(m, 100), below = loop(m, 99);
    CHECK(none(m.mix()) && !voiceOf(m, equal) && !voiceOf(m, below));
    const std::uint32_t above = loop(m, 101);
    mix = m.mix();
    CHECK(mix.started == 0x2u && voiceOf(m, above) == 1); // the oldest of the lowest
    // A one-shot takes a loop's voice by the one-shots' rule: not from below, and
    // an equal does.
    m.fresh();
    for (int i = 0; i < 8; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, 200);
    m.mix();
    for (int i = 0; i < 7; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, 200);
    m.mix();
    const std::uint32_t held = loop(m, 50);
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, held) == 16);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 49);
    CHECK(none(m.mix()) && voiceOf(m, held) == 16);
    p2e_play_sound_ex(&m.w, m.ids.mid, 1, 0, 50);
    mix = m.mix();
    CHECK(mix.started == 1u << 16 && !mix.stopped && !voiceOf(m, held) && m.mixer.voice[16].sound == m.ids.mid);
    // It kept its handle, and starts again when there is a voice.
    m.step(MIX_MID - 1);
    CHECK(none(m.mix()));
    m.step();
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, held) == 16);

    // Loops of equal priority do not take turns.
    m.fresh();
    for (int i = 0; i < 8; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, 200);
    m.mix();
    for (int i = 0; i < 7; i++) p2e_play_sound_ex(&m.w, m.ids.lengthy, 1, 0, 200);
    m.mix();
    const std::uint32_t keeps = loop(m, 80), waits = loop(m, 80);
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, keeps) == 16);
    for (int i = 0; i < 20; i++) {
        m.step();
        CHECK(none(m.mix()));
    }
    CHECK(!voiceOf(m, waits));
    // Waiting loops are served by priority, then by age.
    const std::uint32_t low = loop(m, 60), high = loop(m, 90), older = loop(m, 70), newer = loop(m, 70);
    mix = m.mix(); // high takes the voice from keeps, the only lower one
    CHECK(mix.started == 1u << 16 && voiceOf(m, high) == 16);
    p2e_loop_stop(&m.w, high);
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, keeps) == 16);
    p2e_loop_stop(&m.w, keeps);
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, waits) == 16);
    p2e_loop_stop(&m.w, waits);
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, older) == 16);
    p2e_loop_stop(&m.w, older);
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, newer) == 16);
    p2e_loop_stop(&m.w, newer);
    CHECK(m.mix().started == 1u << 16 && voiceOf(m, low) == 16);
    p2e_loop_stop(&m.w, low);
    mix = m.mix();
    CHECK(mix.stopped == 1u << 16 && !mix.started);

    // A voice that changes hands within one update is keyed on, not off.
    m.fresh();
    const std::uint32_t gone = loop(m, 10);
    m.mix();
    p2e_loop_stop(&m.w, gone);
    for (int i = 0; i < 8; i++) p2e_play_sound(&m.w, m.ids.brief);
    m.mix();
    for (int i = 0; i < 8; i++) p2e_play_sound(&m.w, m.ids.brief);
    mix = m.mix();
    CHECK((mix.started & 0x2u) && !(mix.stopped & mix.started));

    // A pending switch stops the loops in the update that decides it, and a
    // loop started then gets no voice.
    m.fresh();
    loop(m, 100);
    m.mix();
    p2e_load_scene(&m.w, P2E_NONE);
    CHECK(m.w.next_scene != P2E_NONE);
    loop(m, 100);
    mix = m.mix();
    CHECK(mix.stopped == 0x2u && !mix.started);
    CHECK(m.start(m.pak.header->startup_scene));
    CHECK(none(m.loaded()));
    // And a platform that only loads stops them there.
    loop(m, 100);
    m.mix();
    CHECK(m.start(m.pak.header->startup_scene));
    CHECK(m.loaded().stopped != 0);
    // Silencing frees them too.
    loop(m, 100);
    m.mix();
    p2e_mixer_silence(&m.mixer);
    CHECK(m.mix().started == 0x2u);
}

void positionalLoops(Mixing& m)
{
    m.fresh();
    m.step();
    const float at[3] = {480, 224, 0}, far[3] = {9000, 224, 0};
    const std::uint32_t source = p2e_loop_sound_at(&m.w, m.ids.hum, at, 320, 100);
    CHECK(m.mix().started == 0x2u && m.mixer.voice[1].left == 1024 && m.mixer.voice[1].right == 2048);
    m.w.camera[0] = 160; // the listener moves to under it
    CHECK(m.mix().levels == 0x2u && m.mixer.voice[1].left == 4096 && m.mixer.voice[1].right == 4096);
    CHECK(none(m.mix()));
    p2e_loop_set_position(&m.w, source, far); // beyond the range: silent, and it keeps its voice
    P2eMix mix = m.mix();
    CHECK(mix.levels == 0x2u && !mix.stopped && voiceOf(m, source) == 1);
    CHECK(m.mixer.voice[1].left == 0 && m.mixer.voice[1].right == 0);
    p2e_loop_set_position(&m.w, source, at);
    CHECK(m.mix().levels == 0x2u && m.mixer.voice[1].right == 4096);
    // One started out of range is heard when the listener comes.
    const std::uint32_t distant = p2e_loop_sound_at(&m.w, m.ids.hum, far, 100, 100);
    CHECK(distant && m.mix().started == 0x4u && m.mixer.voice[2].left == 0);
    m.w.camera[0] = 9000 - 320;
    mix = m.mix();
    CHECK((mix.levels & 0x4u) && m.mixer.voice[2].left == 4096);
}

// The music's gain, stepping and mixing one step at a time.
std::vector<std::uint32_t> fades(Mixing& m, int steps)
{
    std::vector<std::uint32_t> out;
    for (int i = 0; i < steps; i++) {
        m.step();
        const P2eMix mix = m.mix();
        CHECK(!(mix.started | mix.stopped | mix.pitch) && !(mix.levels & ~1u));
        out.push_back(m.mixer.fade);
        if (m.w.next_scene != P2E_NONE) {
            CHECK(m.start(m.w.next_scene));
            m.loaded();
            out.push_back(m.mixer.fade);
        }
    }
    return out;
}

std::uint32_t part(std::uint32_t whole, std::uint32_t at, std::uint32_t of) { return (whole * at + of / 2) / of; }

void fadeRules(Mixing& m)
{
    const float nan = std::nanf("");
    CHECK(p2e_fade_steps(0) == 0 && p2e_fade_steps(-1) == 0 && p2e_fade_steps(nan) == 0);
    CHECK(p2e_fade_steps(0.5f) == 30 && p2e_fade_steps(2) == 120 && p2e_fade_steps(0.001f) == 1);
    CHECK(m.ids.b != P2E_NONE && m.ids.c != P2E_NONE && m.ids.d != P2E_NONE);

    // A scene without a fade starts its music at full.
    m.fresh();
    CHECK(none(m.loaded()) && m.mixer.fade == P2E_GAIN_ONE);
    // Leaving it switches at once; B's music fades in over its 30 steps.
    p2e_load_scene(&m.w, m.ids.b);
    CHECK(m.w.next_scene == m.ids.b);
    m.mix();
    CHECK(m.start(m.ids.b));
    CHECK(m.loaded().levels == 0x1u && m.mixer.fade == 0);
    std::uint32_t left, right;
    p2e_mixer_gain(&m.mixer, 0, &left, &right);
    CHECK(left == 0 && right == 0);
    auto seen = fades(m, 35);
    for (std::uint32_t i = 0; i < 35; i++) CHECK(seen[i] == part(P2E_GAIN_ONE, std::min(i + 1, 30u), 30));

    // The fade multiplies the music volume.
    p2e_set_music_volume(&m.w, 0.5f);
    m.mix();
    p2e_mixer_gain(&m.mixer, 0, &left, &right);
    CHECK(left == P2E_GAIN_ONE / 2);

    // Other music: out over B's 30 steps, then in over C's 120.
    p2e_load_scene(&m.w, m.ids.c);
    CHECK(m.w.pending_scene == m.ids.c && m.w.switch_steps == 0);
    CHECK(none(m.mix()));
    seen = fades(m, 30);
    CHECK(seen.size() == 31); // switched at the thirtieth
    for (std::uint32_t i = 0; i < 30; i++) CHECK(seen[i] == part(P2E_GAIN_ONE, 29 - i, 30));
    CHECK(seen[30] == 0 && m.w.scene_entry == m.ids.c);
    seen = fades(m, 125);
    for (std::uint32_t i = 0; i < 125; i++) CHECK(seen[i] == part(P2E_GAIN_ONE, std::min(i + 1, 120u), 120));

    // The same music is left alone, through both scenes' fades.
    p2e_load_scene(&m.w, m.ids.d);
    seen = fades(m, 200);
    CHECK(m.w.scene_entry == m.ids.d);
    for (const std::uint32_t gain : seen) CHECK(gain == P2E_GAIN_ONE);

    // A switch asked for during a fade-in goes down from where that had got.
    p2e_load_scene(&m.w, m.ids.b);
    // D's second out, then B: the screen's fade may take a step more than 60.
    for (int i = 0; i < 62 && m.w.scene_entry != m.ids.b; i++) fades(m, 1);
    CHECK(m.w.scene_entry == m.ids.b && m.mixer.fade == 0);
    seen = fades(m, 15);
    CHECK(seen.back() == P2E_GAIN_ONE / 2);
    p2e_load_scene(&m.w, m.ids.c);
    CHECK(none(m.mix()));
    seen = fades(m, 40);
    CHECK(seen.front() < P2E_GAIN_ONE / 2);
    std::size_t loaded = 0;
    while (loaded + 1 < seen.size() && seen[loaded + 1] < seen[loaded]) loaded++;
    CHECK(loaded >= 14 && loaded <= 16 && seen[loaded] == 0);

    // Steps that come several to a frame give the same gain for the same step.
    m.fresh();
    m.loaded();
    CHECK(m.start(m.ids.b));
    m.loaded();
    m.step(7);
    m.mix();
    CHECK(m.mixer.fade == part(P2E_GAIN_ONE, 7, 30));
    m.step(40);
    m.mix();
    CHECK(m.mixer.fade == P2E_GAIN_ONE);
    p2e_load_scene(&m.w, m.ids.c);
    m.mix();
    m.step(4);
    m.mix();
    CHECK(m.mixer.fade == part(P2E_GAIN_ONE, 26, 30));
    m.step(3);
    m.mix();
    CHECK(m.mixer.fade == part(P2E_GAIN_ONE, 23, 30));

    // A switch that replaces a pending one with the same music brings it back.
    m.w.pending_scene = P2E_NONE; // as loading a save does
    m.w.next_scene = m.ids.b;
    m.mix();
    CHECK(m.start(m.ids.b));
    m.loaded();
    CHECK(m.mixer.fade >= part(P2E_GAIN_ONE, 22, 30) && m.mixer.fade <= part(P2E_GAIN_ONE, 23, 30));
    fades(m, 30);
    CHECK(m.mixer.fade == P2E_GAIN_ONE);
}

// The Loops setting: kept in the sidecar, cooked into a looping copy in sound memory.
void loopSettings(const fs::path& dir)
{
    const fs::path root = dir / "loops";
    fs::create_directories(root / "assets");
    fs::create_directories(root / "scenes");
    p2e::writeFileAtomic(root / "project.p2proj",
                         "{\"format\": \"p2proj\", \"version\": 3, \"name\": \"Loops\", \"startupScene\": \"scenes/main.p2scene\"}");
    const auto sound = [&](const char* name, const char* id, std::size_t samples) {
        p2e::Wave wave;
        wave.rate = 48000;
        wave.samples.assign(samples, 0);
        p2e::writeFileAtomic(root / "assets" / name, p2e::writeWav(wave));
        p2e::writeFileAtomic(root / "assets" / (std::string(name) + ".meta"), std::string("{\"id\": \"") + id + "\"}\n");
    };
    constexpr std::size_t kMost = P2E_STREAM_SOUND_BYTES / 16 * 28; // samples that cook to the limit
    sound("engine.wav", "00000000000001b1", kMost);
    sound("siren.wav", "00000000000001b2", kMost + 1);
    const auto scene = [&](const char* music, const char* entities) {
        p2e::writeFileAtomic(root / "scenes" / "main.p2scene",
                             std::string("{\"format\": \"p2scene\", \"version\": 1, \"name\": \"Main\", \"music\": \"") + music +
                                 "\", \"entities\": [" + entities + "]}");
    };
    const auto trigger = [](const char* sound) {
        return std::string("{\"id\": \"0000000000000001\", \"name\": \"Pad\", \"components\": {\"transform2d\": "
                           "{\"position\": [0, 0]}, \"trigger\": {\"kind\": \"collect\", \"halfSize\": [1, 1], \"sound\": \"") +
               sound + "\"}}}";
    };
    p2e::Project project = p2e::loadProject(root / "project.p2proj");
    project.scanAssets();
    const p2e::Id engine = 0x1b1, siren = 0x1b2;
    CHECK(project.findAsset(engine) && !project.findAsset(engine)->loops);
    const std::string before = p2e::readFile(root / "assets" / "engine.wav.meta");
    project.setSoundLoops(engine, true);
    CHECK(project.findAsset(engine)->loops);
    project.scanAssets();
    CHECK(project.findAsset(engine)->loops && !project.findAsset(siren)->loops);
    CHECK(p2e::readFile(root / "assets" / "engine.wav.meta").find("\"loops\": true") != std::string::npos);
    project.setSoundLoops(engine, false);
    CHECK(p2e::readFile(root / "assets" / "engine.wav.meta").find("loops") == std::string::npos);
    project.scanAssets();
    CHECK(!project.findAsset(engine)->loops);
    for (const p2e::Id none : {p2e::kBuiltinCube, p2e::Id{0x9999}}) {
        bool refused = false;
        try {
            project.setSoundLoops(none, true);
        } catch (const std::exception&) {
            refused = true;
        }
        CHECK(refused);
    }

    // The sound entries of the cooked scene's assets: the resident looping flag of each.
    const auto cookScene = [&] { return p2e::cook(project, p2e::loadScene(project)); };
    const auto flags = [](const p2e::CookResult& cooked) {
        const auto data = aligned(cooked.pak);
        P2ePak pak{};
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        std::vector<int> out;
        for (std::uint32_t i = 0; i < pak.header->asset_count; i++) {
            if (pak.entries[i].type != P2E_ASSET_SOUND) continue;
            const auto* h = static_cast<const P2eSoundHeader*>(p2e_pak_blob(&pak, i));
            out.push_back(h->stream_offset ? 2 : h->loop ? 1 : 0);
        }
        return out;
    };
    // Off: an effect ends by itself, as before.
    scene("0000000000000000", trigger("00000000000001b1").c_str());
    CHECK(flags(cookScene()) == std::vector<int>{0});
    // On: a looping copy that stays in sound memory, at the limit too. A Trigger
    // field warns that it will not play.
    project.setSoundLoops(engine, true);
    auto cooked = cookScene();
    CHECK(flags(cooked) == std::vector<int>{1} && cooked.soundBytes == P2E_STREAM_SOUND_BYTES);
    CHECK(cooked.warnings == std::vector<std::string>{"Pad: engine.wav has Loops on, so it will not play as the trigger sound."});
    // The same sound as music: one copy.
    scene("00000000000001b1", trigger("00000000000001b1").c_str());
    CHECK(flags(cookScene()) == std::vector<int>{1});
    // Player fields warn too.
    scene("0000000000000000",
          "{\"id\": \"0000000000000002\", \"name\": \"Hero\", \"components\": {\"transform2d\": {\"position\": [0, 0]}, "
          "\"player\": {\"jumpSound\": \"00000000000001b1\", \"hurtSound\": \"00000000000001b1\"}}}");
    cooked = cookScene();
    CHECK(cooked.warnings == (std::vector<std::string>{"Hero: engine.wav has Loops on, so it will not play as the jump sound.",
                                                       "Hero: engine.wav has Loops on, so it will not play as the hurt sound."}));
    // One byte block over the limit fails and names the asset, whether or not it
    // is music as well; as music alone it streams whatever the setting says.
    project.setSoundLoops(siren, true);
    scene("00000000000001b2", "");
    CHECK(flags(cookScene()) == std::vector<int>{2});
    for (const char* music : {"0000000000000000", "00000000000001b2"}) {
        scene(music, trigger("00000000000001b2").c_str());
        std::string error;
        try {
            cookScene();
        } catch (const std::exception& problem) {
            error = problem.what();
        }
        CHECK(error.find("siren.wav") != std::string::npos && error.find("256 KiB") != std::string::npos);
    }
}

void mixerTests(const fs::path& dir)
{
    Mixing m;
    const bool loaded = m.load(dir);
    CHECK(loaded);
    if (!loaded) return;
    CHECK(m.ids.brief != P2E_NONE && m.ids.mid != P2E_NONE && m.ids.lengthy != P2E_NONE && m.ids.music != P2E_NONE);
    queueRules(m);
    allocationRules(m);
    levelRules(m);
    positionRules(m);
    handleRules(m);
    loopVoiceRules(m);
    positionalLoops(m);
    fadeRules(m);
    scripted(m);
    std::string out;
    for (const auto& line : lines) out += line + "\n";
    std::string expected;
    try {
        expected = p2e::readFile(fs::path(P2E_FIXTURE_DIR) / "mixer" / "expected.txt");
    } catch (const std::exception&) {
    }
    std::erase(expected, '\r');
    CHECK(out == expected);
    if (out != expected) {
        const fs::path got = fs::temp_directory_path() / "p2e-mixer-got.txt";
        p2e::writeFileAtomic(got, out);
        std::printf("the sequence printed %s\n", got.string().c_str());
    }
}

} // namespace

void audioTests(const std::filesystem::path& dir)
{
    mixerTests(dir);
    loopSettings(dir);
    p2e::Wave wave;
    wave.rate = 22050;
    for (int i = 0; i < 2000; i++) wave.samples.push_back(static_cast<std::int16_t>(12000 * std::sin(i * 0.13)));
    const p2e::Wave back = p2e::parseWav(p2e::writeWav(wave));
    CHECK(back.rate == wave.rate && back.samples == wave.samples);
    const auto blocks = p2e::encodeAdpcm(wave.samples, true);
    CHECK(blocks.size() == (2000 + 27) / 28 * 16);
    CHECK(blocks[1] == 6 && blocks[17] == 2 && blocks[blocks.size() - 15] == 3); // loop start, loop, loop end
    CHECK(p2e::encodeAdpcm(wave.samples, false)[1] == 0);
    // A loop that starts fresh decodes the same every time round, though the
    // decoder keeps its history: here it is given the blocks twice over.
    const std::vector<std::int16_t> tail(wave.samples.begin() + 500, wave.samples.begin() + 500 + 28 * 20);
    auto fresh = p2e::encodeAdpcm(tail, true, true);
    CHECK((fresh[0] >> 4) == 0);
    fresh.insert(fresh.end(), fresh.begin(), fresh.end());
    const auto twice = p2e::decodeAdpcm(fresh.data(), fresh.size());
    CHECK(std::equal(twice.begin(), twice.begin() + 28 * 20, twice.begin() + 28 * 20));
    const auto decoded = p2e::decodeAdpcm(blocks.data(), blocks.size());
    double signal = 0, noise = 0;
    for (std::size_t i = 0; i < wave.samples.size(); i++) {
        signal += double(wave.samples[i]) * wave.samples[i];
        noise += double(wave.samples[i] - decoded[i]) * (wave.samples[i] - decoded[i]);
    }
    CHECK(noise < signal / 1000); // better than 30 dB
}
