/* A listening check of the audio mixer (p2e/game.h, "Sound"). It plays by
 * itself and names each part on screen; README.md says what should be heard.
 * Each of the three "listening-*" entities lends its `ref` sound to the
 * timeline through a variable. */
#include "p2e/game.h"

enum { PART = 180, PARTS = 11 }; /* 3 s of steps each */

enum { VAR_BEEP, VAR_ALARM, VAR_HUM };

static void beep_start(P2eWorld *w, P2eScript *self) { p2e_set_var(w, VAR_BEEP, (int32_t)self->ref); }
static void alarm_start(P2eWorld *w, P2eScript *self) { p2e_set_var(w, VAR_ALARM, (int32_t)self->ref); }
static void hum_start(P2eWorld *w, P2eScript *self) { p2e_set_var(w, VAR_HUM, (int32_t)self->ref); }

static void caption(P2eWorld *w, int part, int shown)
{
    static const char *const tags[PARTS] = {"p0", "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8", "p9", "p10"};
    const uint32_t text = p2e_find(w, p2e_hash(tags[part]), P2E_NONE);
    if (text == P2E_NONE) return;
    if (shown) p2e_activate(w, text);
    else p2e_despawn(w, text);
}

/* Soft hums, eight a frame: enough calls take every voice. */
static void crowd(P2eWorld *w, int at, int from)
{
    int i;
    if (at != from && at != from + 2) return;
    for (i = 0; i < 8; i++) p2e_play_sound_ex(w, (uint32_t)p2e_var(w, VAR_HUM), 0.04f, 0.0f, 100);
}

static void timeline(P2eWorld *w, P2eScript *self, float dt)
{
    const int step = self->state.i[0]++;
    const int part = step / PART % PARTS, at = step % PART;
    const uint32_t beep = (uint32_t)p2e_var(w, VAR_BEEP), alarm = (uint32_t)p2e_var(w, VAR_ALARM);
    const int beat = at == 0 || at == 60 || at == 120;
    (void)dt;
    if (at == 0) {
        caption(w, (part + PARTS - 1) % PARTS, 0);
        caption(w, part, 1);
        if (part == 0) {
            p2e_set_effects_volume(w, 1.0f);
            p2e_set_music_volume(w, 0.6f);
        }
    }
    switch (part) {
    case 0: if (beat) p2e_play_sound(w, beep); break;
    case 1: if (beat) p2e_play_sound_ex(w, beep, 1.0f, -1.0f, 128); break;
    case 2: if (beat) p2e_play_sound_ex(w, beep, 1.0f, 1.0f, 128); break;
    case 3: if (beat) p2e_play_sound_ex(w, beep, 0.25f, 0.0f, 128); break;
    case 4: /* from the left edge of the screen to the right edge */
    case 5: /* from the centre of the screen away, straight down */
        if (at % 30 == 0) {
            float position[3] = {320.0f, 224.0f, 0.0f};
            if (part == 4) position[0] = 128.0f * (float)(at / 30);
            else position[1] += 100.0f * (float)(at / 30);
            p2e_play_sound_at(w, beep, position, part == 4 ? 700.0f : 500.0f, 128);
        }
        break;
    case 6:
        if (at == 0) p2e_set_effects_volume(w, 0.25f);
        if (beat) p2e_play_sound(w, beep);
        break;
    case 7:
        if (at == 0) {
            p2e_set_effects_volume(w, 1.0f);
            p2e_set_music_volume(w, 0.1f);
        }
        if (beat) p2e_play_sound(w, beep);
        break;
    case 8: /* the long tone is already playing when the volume changes */
        if (at == 0) {
            p2e_set_music_volume(w, 0.6f);
            p2e_play_sound(w, alarm);
        }
        if (at == 60) p2e_set_effects_volume(w, 0.15f);
        if (at == 120) p2e_set_effects_volume(w, 1.0f);
        break;
    case 9:  /* the crowd takes 15 free voices and then one of its own: the tone stays */
    case 10: /* at priority 0 the tone is the one the 16th hum takes */
        if (at == 30) p2e_play_sound_ex(w, alarm, 1.0f, 0.0f, part == 9 ? 200 : 0);
        crowd(w, at, 90);
        break;
    default: break;
    }
}

P2E_REGISTER({"listening-beep", beep_start},
             {"listening-alarm", alarm_start},
             {"listening-hum", hum_start},
             {"listening", NULL, timeline});
