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
        const struct { const char* name; const char* id; std::uint32_t rate, steps; } sounds[] = {
            {"short.wav", "00000000000001a1", MIX_RATE, MIX_SHORT}, {"mid.wav", "00000000000001a2", MIX_RATE, MIX_MID},
            {"long.wav", "00000000000001a3", MIX_RATE, MIX_LONG}, {"music.wav", "00000000000001a4", 48000, 720}};
        for (const auto& s : sounds) {
            p2e::writeFileAtomic(root / "assets" / s.name, p2e::writeWav(tone(s.rate, s.steps)));
            p2e::writeFileAtomic(root / "assets" / (std::string(s.name) + ".meta"), std::string("{\"id\": \"") + s.id + "\"}\n");
        }
        p2e::Project project = p2e::loadProject(root / "project.p2proj");
        project.scanAssets();
        const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
        CHECK(cooked.blockers.empty() && cooked.warnings.empty());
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
    void fresh()
    {
        p2e_mixer_init(&mixer);
        CHECK(start(pak.header->startup_scene));
    }
};

// Runs the scripted sequence as the console does, one step a frame, and keeps
// what it prints and the registers it should leave.
void scripted(Mixing& m)
{
    lines.clear();
    m.fresh();
    std::uint16_t registers[P2E_VOICES][2];
    for (std::uint32_t v = 0; v < P2E_VOICES; v++)
        registers[v][0] = registers[v][1] = static_cast<std::uint16_t>(v ? MIX_EFFECT_BASE : MIX_MUSIC_BASE);
    for (unsigned step = 1; step <= MIX_REPLAY_STEPS; step++) {
        m.step();
        mix_script(&m.w, step);
        const P2eMix mix = m.mix();
        mix_report(&m.w, &m.mixer, mix, keep);
        for (std::uint32_t v = 0; v < P2E_VOICES; v++) {
            if (!(mix.levels & (1u << v))) continue;
            std::uint32_t left, right;
            p2e_mixer_gain(&m.mixer, v, &left, &right);
            const std::uint32_t base = v ? MIX_EFFECT_BASE : MIX_MUSIC_BASE;
            registers[v][0] = static_cast<std::uint16_t>(p2e_mixer_level(base, left));
            registers[v][1] = static_cast<std::uint16_t>(p2e_mixer_level(base, right));
        }
        if (mix_checkpoint(step)) mix_registers(step, registers, keep);
        if (m.w.next_scene != P2E_NONE) CHECK(m.start(m.w.next_scene));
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
