/* The scripted sequence of the mixer check (contract C16). core.audio runs it on
 * the host and tests/emulator/mixer.mjs in PCSX2; both must print expected.txt.
 * Each batch is far enough from the next, and from the end of any sound, that a
 * frame which runs two steps gets the same voices. C99 and C++. */
#ifndef P2E_MIXER_REPLAY_H
#define P2E_MIXER_REPLAY_H

#include <stdio.h>
#include <string.h>
#include "p2e/game.h"
#include "p2e/mixer.h"

/* The fixture's sounds: 16,800 Hz, so 280 samples are one step. */
enum { MIX_RATE = 16800, MIX_SHORT = 12, MIX_MID = 120, MIX_LONG = 900 }; /* steps */
enum { MIX_REPLAY_STEPS = 730, MIX_MUSIC_BASE = 0x1800, MIX_EFFECT_BASE = 0x2800 };

typedef struct MixIds {
    uint32_t brief, mid, lengthy, music;
} MixIds;

static MixIds mix_ids(const P2ePak *pak)
{
    MixIds ids = {P2E_NONE, P2E_NONE, P2E_NONE, P2E_NONE};
    uint32_t i;
    for (i = 0; i < pak->header->asset_count; i++) {
        const P2eSoundHeader *h;
        if (pak->entries[i].type != P2E_ASSET_SOUND) continue;
        h = (const P2eSoundHeader *)p2e_pak_blob(pak, i);
        if (h->loop) ids.music = i;
        else if (p2e_sound_steps(pak, i) == MIX_SHORT) ids.brief = i;
        else if (p2e_sound_steps(pak, i) == MIX_MID) ids.mid = i;
        else if (p2e_sound_steps(pak, i) == MIX_LONG) ids.lengthy = i;
    }
    return ids;
}

static const char *mix_name(const MixIds *ids, uint32_t sound)
{
    return sound == ids->brief ? "short" : sound == ids->mid ? "mid" : sound == ids->lengthy ? "long" : "?";
}

static void mix_at(P2eWorld *w, uint32_t sound, float x, float y, float z, float range, int priority)
{
    float at[3];
    at[0] = x;
    at[1] = y;
    at[2] = z;
    p2e_play_sound_at(w, sound, at, range, priority);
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

/* Steps after which the volume registers are compared. */
static int mix_checkpoint(unsigned step) { return step == 290 || step == 390 || step == 600 || step == 720; }

/* One line per voice of an update, with the volume registers it should have. */
static void mix_report(const P2eWorld *w, const P2eMixer *m, P2eMix mix, void (*line)(const char *))
{
    const MixIds ids = mix_ids(w->pak);
    char text[128];
    uint32_t v;
    if (!mix.levels) return;
    snprintf(text, sizeof text, "update started=%05x levels=%05x", (unsigned)mix.started, (unsigned)mix.levels);
    line(text);
    for (v = 0; v < P2E_VOICES; v++) {
        uint32_t left, right, base = v ? MIX_EFFECT_BASE : MIX_MUSIC_BASE;
        if (!(mix.levels & (1u << v))) continue;
        p2e_mixer_gain(m, v, &left, &right);
        snprintf(text, sizeof text, "voice %u %s priority=%u left=%04x right=%04x", (unsigned)v,
                 v ? mix_name(&ids, m->voice[v].sound) : "music", (unsigned)m->voice[v].priority,
                 (unsigned)p2e_mixer_level(base, left), (unsigned)p2e_mixer_level(base, right));
        line(text);
    }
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
