/* Sound requests from scripts and the game, and the voices they get. */
#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/mixer.h"

#define PRIORITY_DEFAULT 128
/* 2D: the listener is the screen's centre, and a source at a side edge is hard left or right. */
#define HALF_WIDTH (P2E_CANVAS_WIDTH * 0.5f)
#define HALF_HEIGHT (P2E_CANVAS_HEIGHT * 0.5f)

/* By the bits: the EE's floating point unit has no NaN and compares one as a number. */
static int not_a_number(float v)
{
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    return (bits & 0x7FFFFFFFu) > 0x7F800000u;
}

static uint16_t fixed_gain(float v) { return (uint16_t)(p2e_clamp(v, 0.0f, 1.0f) * (float)P2E_GAIN_ONE + 0.5f); }

/* A resident sound that ends by itself, or NULL. */
static const P2eSoundHeader *effect_of(const P2ePak *pak, uint32_t sound)
{
    const P2eSoundHeader *h;
    if (sound >= pak->header->asset_count || pak->entries[sound].type != P2E_ASSET_SOUND) return NULL;
    h = (const P2eSoundHeader *)p2e_pak_blob(pak, sound);
    return h && !h->loop && !h->stream_offset ? h : NULL;
}

uint32_t p2e_sound_steps(const P2ePak *pak, uint32_t sound)
{
    const P2eSoundHeader *h = effect_of(pak, sound);
    uint32_t samples;
    if (!h) return 0;
    /* At most P2E_SPU_SAMPLE_BYTES of 16-byte blocks of 28 samples: 32 bits hold it. */
    samples = h->data_size / 16u * 28u;
    return (samples * 60u + h->sample_rate - 1u) / h->sample_rate;
}

/* --- Requests ------------------------------------------------------------- */

static void queue(P2eWorld *w, uint32_t sound, float volume, float pan, int priority)
{
    P2eSoundRequest r;
    uint32_t i, lowest = 0;
    if (not_a_number(volume) || not_a_number(pan) || !effect_of(w->pak, sound)) return;
    volume = p2e_clamp(volume, 0.0f, 1.0f);
    pan = p2e_clamp(pan, -1.0f, 1.0f);
    r.sound = sound;
    r.left = fixed_gain(volume * p2e_clamp(1.0f - pan, 0.0f, 1.0f));
    r.right = fixed_gain(volume * p2e_clamp(1.0f + pan, 0.0f, 1.0f));
    r.priority = (uint32_t)(priority < 0 ? 0 : priority > 255 ? 255 : priority);
    if (w->sound_count < P2E_MAX_SOUND_EVENTS) {
        w->sounds[w->sound_count++] = r;
        return;
    }
    /* Full: the queued request of lowest priority, the latest among equals, gives way. */
    for (i = 1; i < P2E_MAX_SOUND_EVENTS; i++)
        if (w->sounds[i].priority <= w->sounds[lowest].priority) lowest = i;
    if (r.priority > w->sounds[lowest].priority) w->sounds[lowest] = r;
}

void p2e_play_sound(P2eWorld *w, uint32_t sound) { queue(w, sound, 1.0f, 0.0f, PRIORITY_DEFAULT); }

void p2e_play_sound_ex(P2eWorld *w, uint32_t sound, float volume, float pan, int priority)
{
    queue(w, sound, volume, pan, priority);
}

void p2e_play_sound_at(P2eWorld *w, uint32_t sound, const float position[3], float range, int priority)
{
    const P2eCamera *camera;
    P2eMat4 eye;
    const float *m = NULL;
    float x, y, z = 0.0f, distance, side, length;
    if (!position || not_a_number(position[0]) || not_a_number(position[1]) || not_a_number(position[2]) ||
        not_a_number(range) || !(range > 0.0f))
        return;
    if (w->view_override) {
        if (p2e_mat4_inverse_affine(&eye, &w->view_override->view)) m = eye.m;
    } else if ((camera = p2e_active_camera(w)) != NULL) {
        m = w->matrices[camera->entity].m;
    }
    if (m) {
        x = position[0] - m[12];
        y = position[1] - m[13];
        z = position[2] - m[14];
    } else {
        x = position[0] - (w->camera[0] + HALF_WIDTH);
        y = position[1] - (w->camera[1] + HALF_HEIGHT);
    }
    distance = sqrtf(x * x + y * y + z * z);
    if (!(distance < range)) return; /* silent from here on: nothing to queue */
    if (m) {
        length = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        /* Within one unit of the listener the pan eases to the centre. */
        side = length > 0.0f ? (x * m[0] + y * m[1] + z * m[2]) / length / (distance > 1.0f ? distance : 1.0f) : 0.0f;
    } else {
        side = x / HALF_WIDTH;
    }
    queue(w, sound, 1.0f - distance / range, side, priority);
}

static void set_bus(P2eWorld *w, uint32_t bus, float volume)
{
    if (not_a_number(volume)) return;
    w->bus_volume[bus] = fixed_gain(volume);
    w->bus_set |= (uint8_t)(1u << bus);
}

void p2e_set_effects_volume(P2eWorld *w, float volume) { set_bus(w, P2E_BUS_EFFECTS, volume); }
void p2e_set_music_volume(P2eWorld *w, float volume) { set_bus(w, P2E_BUS_MUSIC, volume); }

/* --- Voices ---------------------------------------------------------------- */

void p2e_mixer_silence(P2eMixer *m) { memset(m->voice + 1, 0, P2E_EFFECT_VOICES * sizeof *m->voice); }

void p2e_mixer_init(P2eMixer *m)
{
    memset(m, 0, sizeof *m);
    m->bus[P2E_BUS_EFFECTS] = m->bus[P2E_BUS_MUSIC] = P2E_GAIN_ONE;
    m->voice[0].left = m->voice[0].right = P2E_GAIN_ONE;
}

static int busy(const P2eMixer *m, const P2eMixerVoice *v) { return v->order && (int32_t)(v->ends - m->step) > 0; }

/* The free voice started longest ago; with none free, the one of lowest
 * priority, the oldest among equals, unless it outranks the request. */
static uint32_t allocate(const P2eMixer *m, uint32_t priority)
{
    uint32_t i, free_voice = 0, taken = 0;
    for (i = 1; i < P2E_VOICES; i++) {
        const P2eMixerVoice *v = &m->voice[i];
        if (!busy(m, v)) {
            if (!free_voice || v->order < m->voice[free_voice].order) free_voice = i;
        } else if (!taken || v->priority < m->voice[taken].priority ||
                   (v->priority == m->voice[taken].priority && v->order < m->voice[taken].order)) {
            taken = i;
        }
    }
    if (free_voice) return free_voice;
    return m->voice[taken].priority > priority ? 0 : taken;
}

P2eMix p2e_mixer_update(P2eMixer *m, P2eWorld *w)
{
    P2eMix mix = {0, 0};
    uint32_t i, v, bus;
    for (bus = 0; bus < 2; bus++) {
        if (!(w->bus_set & (1u << bus)) || m->bus[bus] == w->bus_volume[bus]) continue;
        m->bus[bus] = w->bus_volume[bus];
        if (bus == P2E_BUS_MUSIC) {
            mix.levels |= 1u;
        } else {
            /* Also the finished ones: a voice may still be releasing its last samples. */
            for (v = 1; v < P2E_VOICES; v++)
                if (m->voice[v].order) mix.levels |= 1u << v;
        }
    }
    m->step += w->sound_steps;
    for (i = 0; i < w->sound_count; i++) {
        const P2eSoundRequest *r = &w->sounds[i];
        const uint32_t length = p2e_sound_steps(w->pak, r->sound);
        P2eMixerVoice *voice;
        if (!length || !(v = allocate(m, r->priority))) continue;
        voice = &m->voice[v];
        voice->sound = r->sound;
        voice->order = ++m->starts;
        voice->ends = m->step + length;
        voice->left = r->left;
        voice->right = r->right;
        voice->priority = r->priority;
        mix.started |= 1u << v;
        mix.levels |= 1u << v;
    }
    w->sound_count = 0;
    w->sound_steps = 0;
    w->bus_set = 0;
    return mix;
}

void p2e_mixer_gain(const P2eMixer *m, uint32_t voice, uint32_t *left, uint32_t *right)
{
    const P2eMixerVoice *v = &m->voice[voice];
    const uint32_t bus = m->bus[voice ? P2E_BUS_EFFECTS : P2E_BUS_MUSIC];
    *left = p2e_mixer_level(v->left, bus);
    *right = p2e_mixer_level(v->right, bus);
}

uint32_t p2e_mixer_level(uint32_t base, uint32_t gain)
{
    return (base * gain + P2E_GAIN_ONE / 2u) / P2E_GAIN_ONE;
}
