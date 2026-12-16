/* The scripted sequence of the mixer check (contracts C16 and C17). core.audio
 * runs it on the host and tests/emulator/mixer.mjs in PCSX2; both must print
 * expected.txt. Each batch is far enough from the next, and from the end of any
 * sound, that a frame which runs two steps gets the same voices. A music fade's
 * gain depends on the step it is at alone, so such a frame only skips a line.
 * C99 and C++. */
#ifndef P2E_MIXER_REPLAY_H
#define P2E_MIXER_REPLAY_H

#include <stdio.h>
#include <string.h>
#include "p2e/game.h"
#include "p2e/mixer.h"

/* The fixture's sounds: 16,800 Hz, so 280 samples are one step. The hum loops
 * (its Loops setting); the tune is scene B's music, held in sound memory. */
enum { MIX_RATE = 16800, MIX_SHORT = 12, MIX_MID = 120, MIX_LONG = 900, MIX_HUM = 30 }; /* steps */
enum { MIX_TUNE_RATE = 22050, MIX_TUNE = 60 };
/* The loops and fades start once the last long sound has ended. */
enum { MIX_LOOPS_STEP = 1400, MIX_REPLAY_STEPS = MIX_LOOPS_STEP + 1270 };
enum { MIX_MUSIC_BASE = 0x1800, MIX_EFFECT_BASE = 0x2800 };

typedef struct MixIds {
    uint32_t brief, mid, lengthy, music, hum, tune;
    uint32_t b, c, d; /* scenes */
} MixIds;

static MixIds mix_ids(const P2ePak *pak)
{
    MixIds ids = {P2E_NONE, P2E_NONE, P2E_NONE, P2E_NONE, P2E_NONE, P2E_NONE, P2E_NONE, P2E_NONE, P2E_NONE};
    uint32_t i;
    for (i = 0; i < pak->header->asset_count; i++) {
        const P2eSoundHeader *h;
        if (pak->entries[i].type == P2E_ASSET_SCENE) {
            const P2eSceneHeader *s = (const P2eSceneHeader *)p2e_pak_blob(pak, i);
            if (s->fade_seconds == 0.5f) ids.b = i;
            if (s->fade_seconds == 2.0f) ids.c = i;
            if (s->fade_seconds == 1.0f) ids.d = i;
        }
        if (pak->entries[i].type != P2E_ASSET_SOUND) continue;
        h = (const P2eSoundHeader *)p2e_pak_blob(pak, i);
        if (h->loop && h->stream_offset) ids.music = i;
        else if (h->loop && h->sample_rate == MIX_TUNE_RATE) ids.tune = i;
        else if (h->loop) ids.hum = i;
        else if (p2e_sound_steps(pak, i) == MIX_SHORT) ids.brief = i;
        else if (p2e_sound_steps(pak, i) == MIX_MID) ids.mid = i;
        else if (p2e_sound_steps(pak, i) == MIX_LONG) ids.lengthy = i;
    }
    return ids;
}

static const char *mix_name(const MixIds *ids, uint32_t sound)
{
    return sound == ids->brief ? "short" : sound == ids->mid ? "mid" : sound == ids->lengthy ? "long" :
           sound == ids->hum ? "hum" : "?";
}

static void mix_at(P2eWorld *w, uint32_t sound, float x, float y, float z, float range, int priority)
{
    float at[3];
    at[0] = x;
    at[1] = y;
    at[2] = z;
    p2e_play_sound_at(w, sound, at, range, priority);
}

/* The loops' handles, kept from step to step. */
static uint32_t mix_loop[9];

/* Contract C17's part of the sequence; `at` counts from MIX_LOOPS_STEP. */
static void mix_loops(P2eWorld *w, const MixIds *ids, unsigned at)
{
    static const float right[3] = {3.0f, 0.0f, -4.0f}, left[3] = {-3.0f, 0.0f, -4.0f}; /* the camera's */
    union {
        uint32_t bits;
        float value;
    } nan;
    unsigned i;
    nan.bits = 0x7FC00000u;
    switch (at) {
    case 0: p2e_set_effects_volume(w, 1.0f); break;
    case 10: /* eight loops; the rest are refused. The one-shot ends long before the first checkpoint. */
        mix_loop[8] = p2e_loop_sound(w, ids->brief, 1.0f, 0.0f, 100);     /* does not loop */
        mix_loop[8] |= p2e_loop_sound(w, ids->music, 1.0f, 0.0f, 100);    /* streamed */
        mix_loop[8] |= p2e_loop_sound(w, ids->hum, nan.value, 0.0f, 100); /* not a number */
        mix_loop[0] = p2e_loop_sound(w, ids->hum, 1.0f, -1.0f, 100);
        mix_loop[1] = p2e_loop_sound(w, ids->hum, 0.5f, 1.0f, 200);
        mix_loop[2] = p2e_loop_sound_at(w, ids->hum, right, 10.0f, 100);
        for (i = 3; i < 8; i++) mix_loop[i] = p2e_loop_sound(w, ids->hum, (float)i / 8.0f, 0.0f, (int)(10 * i));
        mix_loop[8] |= p2e_loop_sound(w, ids->hum, 1.0f, 0.0f, 255); /* a ninth */
        p2e_play_sound(w, ids->brief);
        break;
    case 20: /* level, pitch and position of playing loops */
        p2e_loop_set_level(w, mix_loop[0], 0.25f, 0.0f);
        p2e_loop_set_pitch(w, mix_loop[1], 1.5f);
        p2e_loop_set_position(w, mix_loop[2], left);
        break;
    case 140:
    case 146: /* one-shots take loops' voices: the lowest priorities first */
        for (i = 0; i < 8; i++) p2e_play_sound_ex(w, ids->mid, (float)(i + 1) / 8.0f, 0.0f, 90);
        break;
    case 410: /* clamped and ignored values, and a handle after its stop */
        p2e_loop_set_pitch(w, mix_loop[0], 0.1f);
        p2e_loop_set_pitch(w, mix_loop[1], 3.0f);
        p2e_loop_set_pitch(w, mix_loop[3], nan.value);
        p2e_loop_set_level(w, mix_loop[3], nan.value, 0.0f);
        p2e_loop_set_level(w, mix_loop[2], 1.0f, 1.0f); /* positional: its levels follow its position */
        p2e_loop_stop(w, mix_loop[4]);
        p2e_loop_set_level(w, mix_loop[4], 1.0f, -1.0f);
        p2e_loop_set_level(w, 0, 1.0f, -1.0f);
        break;
    case 420: /* the free place gets a new handle; the old one still does nothing */
        mix_loop[8] = p2e_loop_sound(w, ids->hum, 0.75f, 0.0f, 120);
        p2e_loop_stop(w, mix_loop[4]);
        break;
    case 510:
        for (i = 2; i < 8; i++) p2e_loop_stop(w, mix_loop[i]);
        break;
    case 530: /* a restart stops every loop */
        p2e_load_scene(w, P2E_NONE);
        break;
    case 540: /* the old handles do nothing in the new scene */
        p2e_loop_set_level(w, mix_loop[0], 1.0f, 0.0f);
        p2e_loop_stop(w, mix_loop[1]);
        break;
    case 630:
        mix_loop[0] = p2e_loop_sound(w, ids->hum, 1.0f, 0.0f, 100);
        break;
    case 640: /* the main scene has no fade: at once, and B's music fades in over 0.5 s */
        p2e_load_scene(w, ids->b);
        break;
    case 650: /* a loop beside the fade, which does not touch it */
        mix_loop[1] = p2e_loop_sound(w, ids->hum, 1.0f, 0.0f, 100);
        break;
    case 770: /* other music: B's fades out over 0.5 s, C's fades in over 2 s */
        p2e_load_scene(w, ids->c);
        break;
    case 1030: /* the same music: left alone through C's fade and D's */
        p2e_load_scene(w, ids->d);
        break;
    default: break;
    }
}

/* The calls of step `step` (counted from 1), made after its update. */
static void mix_script(P2eWorld *w, unsigned step)
{
    const MixIds ids = mix_ids(w->pak);
    union {
        uint32_t bits;
        float value;
    } nan;
    unsigned i;
    nan.bits = 0x7FC00000u;
    if (step >= MIX_LOOPS_STEP) {
        mix_loops(w, &ids, step - MIX_LOOPS_STEP);
        return;
    }
    switch (step) {
    case 30: /* defaults, volume and pan; a looping sound and two bad requests do nothing */
        p2e_play_sound(w, ids.mid);
        p2e_play_sound_ex(w, ids.lengthy, 0.5f, -1.0f, 200);
        p2e_play_sound_ex(w, ids.lengthy, 2.0f, 0.5f, 50); /* volume clamps to 1 */
        p2e_play_sound(w, ids.music);
        p2e_play_sound_ex(w, ids.brief, nan.value, 0.0f, 255);
        p2e_play_sound_ex(w, ids.brief, 1.0f, nan.value, 255);
        break;
    case 60: /* 2D positions around the screen's centre (320, 224) */
        mix_at(w, ids.lengthy, 480.0f, 224.0f, 0.0f, 320.0f, 100);
        mix_at(w, ids.lengthy, 20.0f, 624.0f, 0.0f, 1000.0f, 100);
        mix_at(w, ids.lengthy, 720.0f, 224.0f, 0.0f, 400.0f, 100); /* at the range: nothing */
        mix_at(w, ids.lengthy, 320.0f, 224.0f, 0.0f, 100.0f, 100);
        break;
    case 90: { /* a full queue: 41 replaces the later 40, the other two are dropped */
        static const int priority[] = {60, 40, 70, 40, 80, 90, 65, 75, 40, 41, 30};
        for (i = 0; i < sizeof priority / sizeof *priority; i++)
            p2e_play_sound_ex(w, ids.lengthy, (float)(i + 1) / 16.0f, 0.0f, priority[i]);
        break;
    }
    case 120:
    case 170: /* fills the voices, then takes them by priority and age */
        for (i = 0; i < 8; i++) p2e_play_sound_ex(w, ids.lengthy, (float)(i + 1) / 8.0f, 0.0f, 100);
        break;
    case 200: /* all busy: below the lowest is dropped, equal takes the oldest of it */
        p2e_play_sound_ex(w, ids.brief, 1.0f, 0.0f, 1);
        p2e_play_sound_ex(w, ids.mid, 1.0f, 0.0f, 100);
        p2e_play_sound_ex(w, ids.brief, 1.0f, 0.0f, 255);
        break;
    case 300:
        p2e_set_effects_volume(w, 0.5f);
        p2e_set_music_volume(w, 0.25f);
        break;
    case 400:
        p2e_play_sound(w, ids.brief);
        break;
    case 430: /* the volumes outlive the scene */
        p2e_load_scene(w, P2E_NONE);
        break;
    case 460:
        p2e_play_sound(w, ids.mid);
        p2e_activate(w, p2e_find(w, p2e_hash("eye"), P2E_NONE));
        break;
    case 490: /* seen through the camera at the origin, looking down -Z */
        mix_at(w, ids.lengthy, 3.0f, 0.0f, -4.0f, 10.0f, 220);
        mix_at(w, ids.lengthy, -3.0f, 0.0f, -4.0f, 10.0f, 220);
        mix_at(w, ids.lengthy, 0.0f, 0.0f, -20.0f, 10.0f, 220); /* beyond */
        mix_at(w, ids.lengthy, 0.5f, 0.0f, 0.0f, 10.0f, 220);   /* close: the pan eases */
        break;
    case 620:
        p2e_set_effects_volume(w, 0.0f);
        p2e_set_music_volume(w, 2.0f);
        p2e_set_effects_volume(w, nan.value); /* ignored */
        break;
    default: break;
    }
}

/* Steps after which the registers are compared. Each is 90 steps or more after
 * the last change, for the console samples them twice a second. */
static int mix_checkpoint(unsigned step)
{
    static const unsigned at[] = {130, 240, 400, 500, 620, 760, 1020, 1260};
    unsigned i;
    for (i = 0; i < sizeof at / sizeof *at; i++)
        if (step == MIX_LOOPS_STEP + at[i]) return 1;
    return step == 290 || step == 390 || step == 600 || step == 720;
}

/* The pitch register of a voice: its sample's rate on the SPU2's 48 kHz, times
 * the mixer's. */
static uint32_t mix_pitch(const P2ePak *pak, const P2eMixer *m, uint32_t voice)
{
    const P2eSoundHeader *h = (const P2eSoundHeader *)p2e_pak_blob(pak, m->voice[voice].sound);
    const uint32_t pitch = (h->sample_rate * 4096u + 24000u) / 48000u;
    return (pitch * m->voice[voice].pitch + P2E_GAIN_ONE / 2u) / P2E_GAIN_ONE;
}

/* The effect voices that are sounding: a loop, or a sound not yet at its end. */
static uint32_t mix_sounding(const P2eMixer *m)
{
    uint32_t v, mask = 0;
    for (v = 1; v < P2E_VOICES; v++)
        if (m->voice[v].loop || (m->voice[v].order && (int32_t)(m->voice[v].ends - m->step) > 0)) mask |= 1u << v;
    return mask;
}

/* One line per voice of an update or scene load, with the volume registers it
 * should have. A change of the music's fade has a line of its own; `fade` keeps
 * the last one printed. */
static void mix_report(const P2eWorld *w, const P2eMixer *m, P2eMix mix, uint16_t *fade, void (*line)(const char *))
{
    const MixIds ids = mix_ids(w->pak);
    char text[128];
    size_t used;
    uint32_t v;
    if (m->fade != *fade) {
        *fade = m->fade;
        snprintf(text, sizeof text, "fade %u", (unsigned)m->fade);
        line(text);
        mix.levels &= ~1u;
    }
    if (!(mix.levels | mix.stopped | mix.pitch)) return;
    used = (size_t)snprintf(text, sizeof text, "update started=%05x levels=%05x", (unsigned)mix.started,
                            (unsigned)mix.levels);
    if (mix.stopped | mix.pitch)
        snprintf(text + used, sizeof text - used, " stopped=%05x pitch=%05x", (unsigned)mix.stopped, (unsigned)mix.pitch);
    line(text);
    for (v = 0; v < P2E_VOICES; v++) {
        uint32_t left, right, base = v ? MIX_EFFECT_BASE : MIX_MUSIC_BASE;
        if (!((mix.levels | mix.pitch) & (1u << v))) continue;
        p2e_mixer_gain(m, v, &left, &right);
        used = (size_t)snprintf(text, sizeof text, "voice %u %s priority=%u left=%04x right=%04x", (unsigned)v,
                                v ? mix_name(&ids, m->voice[v].sound) : "music", (unsigned)m->voice[v].priority,
                                (unsigned)p2e_mixer_level(base, left), (unsigned)p2e_mixer_level(base, right));
        if (v && (m->voice[v].loop || (mix.pitch & (1u << v))))
            snprintf(text + used, sizeof text - used, " loop pitch=%04x", (unsigned)mix_pitch(w->pak, m, v));
        line(text);
    }
}

/* The envelope and pitch registers from the loops on: which effect voices sound,
 * and the pitch of each that does. */
static void mix_voices(unsigned step, uint32_t sounding, const uint16_t *pitch, void (*line)(const char *))
{
    char text[128];
    uint32_t v;
    size_t used = 0;
    unsigned listed = 0;
    snprintf(text, sizeof text, "sounding %u %05x", step, (unsigned)sounding);
    line(text);
    for (v = 1; v < P2E_VOICES; v++) {
        if (!(sounding & (1u << v))) continue;
        if (!(listed % 6)) used = (size_t)snprintf(text, sizeof text, "pitches %u", step);
        used += (size_t)snprintf(text + used, sizeof text - used, " %u=%04x", (unsigned)v, pitch[v]);
        if (++listed % 6 == 0) line(text);
    }
    if (listed % 6) line(text);
}

/* The registers of all voices, four to a line. */
static void mix_registers(unsigned step, const uint16_t (*volume)[2], void (*line)(const char *))
{
    char text[128];
    uint32_t v;
    size_t used = 0;
    for (v = 0; v < P2E_VOICES; v++) {
        if (!(v % 4)) used = (size_t)snprintf(text, sizeof text, "registers %u", step);
        used += (size_t)snprintf(text + used, sizeof text - used, " %u=%04x/%04x", (unsigned)v, volume[v][0], volume[v][1]);
        if (v % 4 == 3 || v == P2E_VOICES - 1) line(text);
    }
}

#endif
