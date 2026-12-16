/* Sound requests and loops from scripts and the game, and the voices they get. */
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

/* A sound held in sound memory that repeats or not, as asked, or NULL. */
static const P2eSoundHeader *resident(const P2ePak *pak, uint32_t sound, int loops)
{
    const P2eSoundHeader *h;
    if (sound >= pak->header->asset_count || pak->entries[sound].type != P2E_ASSET_SOUND) return NULL;
    h = (const P2eSoundHeader *)p2e_pak_blob(pak, sound);
    return h && !h->loop == !loops && !h->stream_offset ? h : NULL;
}

uint32_t p2e_sound_steps(const P2ePak *pak, uint32_t sound)
{
    const P2eSoundHeader *h = resident(pak, sound, 0);
    uint32_t samples;
    if (!h) return 0;
    /* At most P2E_SPU_SAMPLE_BYTES of 16-byte blocks of 28 samples: 32 bits hold it. */
    samples = h->data_size / 16u * 28u;
    return (samples * 60u + h->sample_rate - 1u) / h->sample_rate;
}

/* --- Requests ------------------------------------------------------------- */

static int clamp_priority(int priority) { return priority < 0 ? 0 : priority > 255 ? 255 : priority; }

/* The gains of a volume and a pan; 0, writing nothing, if either is not a number. */
static int gains(float volume, float pan, uint16_t *left, uint16_t *right)
{
    if (not_a_number(volume) || not_a_number(pan)) return 0;
    volume = p2e_clamp(volume, 0.0f, 1.0f);
    pan = p2e_clamp(pan, -1.0f, 1.0f);
    *left = fixed_gain(volume * p2e_clamp(1.0f - pan, 0.0f, 1.0f));
    *right = fixed_gain(volume * p2e_clamp(1.0f + pan, 0.0f, 1.0f));
    return 1;
}

static void queue(P2eWorld *w, uint32_t sound, float volume, float pan, int priority)
{
    P2eSoundRequest r;
    uint32_t i, lowest = 0;
    if (!gains(volume, pan, &r.left, &r.right) || !resident(w->pak, sound, 0)) return;
    r.sound = sound;
    r.priority = (uint32_t)clamp_priority(priority);
    if (w->sound_count < P2E_MAX_SOUND_EVENTS) {
        w->sounds[w->sound_count++] = r;
        return;
    }
    /* Full: the queued request of lowest priority, the latest among equals, gives way. */
    for (i = 1; i < P2E_MAX_SOUND_EVENTS; i++)
        if (w->sounds[i].priority <= w->sounds[lowest].priority) lowest = i;
    if (r.priority > w->sounds[lowest].priority) w->sounds[lowest] = r;
}

static int valid_position(const float position[3], float range)
{
    return position && !not_a_number(position[0]) && !not_a_number(position[1]) && !not_a_number(position[2]) &&
           !not_a_number(range) && range > 0.0f;
}

/* The volume and pan of a source for the world's listener. 0 from the range on,
 * where it is silent. */
static int hear(const P2eWorld *w, const float position[3], float range, float *volume, float *pan)
{
    const P2eCamera *camera;
    P2eMat4 eye;
    const float *m = NULL;
    float x, y, z = 0.0f, distance, length;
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
    if (!(distance < range)) return 0;
    if (m) {
        length = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        /* Within one unit of the listener the pan eases to the centre. */
        *pan = length > 0.0f ? (x * m[0] + y * m[1] + z * m[2]) / length / (distance > 1.0f ? distance : 1.0f) : 0.0f;
    } else {
        *pan = x / HALF_WIDTH;
    }
    *volume = 1.0f - distance / range;
    return 1;
}

void p2e_play_sound(P2eWorld *w, uint32_t sound) { queue(w, sound, 1.0f, 0.0f, PRIORITY_DEFAULT); }

void p2e_play_sound_ex(P2eWorld *w, uint32_t sound, float volume, float pan, int priority)
{
    queue(w, sound, volume, pan, priority);
}

void p2e_play_sound_at(P2eWorld *w, uint32_t sound, const float position[3], float range, int priority)
{
    float volume, pan;
    if (!valid_position(position, range) || !hear(w, position, range, &volume, &pan)) return; /* nothing to queue */
    queue(w, sound, volume, pan, priority);
}

static void set_bus(P2eWorld *w, uint32_t bus, float volume)
{
    if (not_a_number(volume)) return;
    w->bus_volume[bus] = fixed_gain(volume);
    w->bus_set |= (uint8_t)(1u << bus);
}

void p2e_set_effects_volume(P2eWorld *w, float volume) { set_bus(w, P2E_BUS_EFFECTS, volume); }
void p2e_set_music_volume(P2eWorld *w, float volume) { set_bus(w, P2E_BUS_MUSIC, volume); }

/* --- Loops ----------------------------------------------------------------- */

static const P2eLoop *find_loop(const P2eWorld *w, uint32_t handle)
{
    uint32_t i;
    for (i = 0; handle && i < P2E_MAX_LOOPS; i++)
        if (w->loops[i].handle == handle) return &w->loops[i];
    return NULL;
}

static P2eLoop *edit_loop(P2eWorld *w, uint32_t handle) { return (P2eLoop *)find_loop(w, handle); }

static uint32_t add_loop(P2eWorld *w, P2eLoop loop)
{
    uint32_t i, *serial = w->game ? &w->game->loop_serial : &w->loop_serial;
    if (!resident(w->pak, loop.sound, 1)) return 0;
    for (i = 0; i < P2E_MAX_LOOPS && w->loops[i].handle; i++) {}
    if (i == P2E_MAX_LOOPS) return 0;
    if (!++*serial) ++*serial; /* 0 is no loop */
    loop.handle = *serial;
    loop.pitch = P2E_GAIN_ONE;
    w->loops[i] = loop;
    return loop.handle;
}

uint32_t p2e_loop_sound(P2eWorld *w, uint32_t sound, float volume, float pan, int priority)
{
    P2eLoop loop;
    memset(&loop, 0, sizeof loop);
    if (!gains(volume, pan, &loop.left, &loop.right)) return 0;
    loop.sound = sound;
    loop.priority = (uint16_t)clamp_priority(priority);
    return add_loop(w, loop);
}

uint32_t p2e_loop_sound_at(P2eWorld *w, uint32_t sound, const float position[3], float range, int priority)
{
    P2eLoop loop;
    memset(&loop, 0, sizeof loop);
    if (!valid_position(position, range)) return 0;
    memcpy(loop.position, position, sizeof loop.position);
    loop.range = range;
    loop.sound = sound;
    loop.priority = (uint16_t)clamp_priority(priority);
    return add_loop(w, loop);
}

void p2e_loop_set_level(P2eWorld *w, uint32_t handle, float volume, float pan)
{
    P2eLoop *loop = edit_loop(w, handle);
    if (loop && loop->range == 0.0f) gains(volume, pan, &loop->left, &loop->right);
}

void p2e_loop_set_position(P2eWorld *w, uint32_t handle, const float position[3])
{
    P2eLoop *loop = edit_loop(w, handle);
    if (loop && loop->range > 0.0f && valid_position(position, loop->range))
        memcpy(loop->position, position, sizeof loop->position);
}

void p2e_loop_set_pitch(P2eWorld *w, uint32_t handle, float pitch)
{
    P2eLoop *loop = edit_loop(w, handle);
    if (loop && !not_a_number(pitch))
        loop->pitch = (uint16_t)(p2e_clamp(pitch, 0.5f, 2.0f) * (float)P2E_GAIN_ONE + 0.5f);
}

void p2e_loop_stop(P2eWorld *w, uint32_t handle)
{
    P2eLoop *loop = edit_loop(w, handle);
    if (loop) memset(loop, 0, sizeof *loop);
}

/* --- Voices ---------------------------------------------------------------- */

void p2e_mixer_silence(P2eMixer *m)
{
    memset(m->voice + 1, 0, P2E_EFFECT_VOICES * sizeof *m->voice);
    m->music = P2E_NONE;
    m->fade = P2E_GAIN_ONE;
    m->fade_at = m->fade_total = 0;
    m->fading_out = 0;
}

void p2e_mixer_init(P2eMixer *m)
{
    memset(m, 0, sizeof *m);
    m->bus[P2E_BUS_EFFECTS] = m->bus[P2E_BUS_MUSIC] = P2E_GAIN_ONE;
    m->voice[0].left = m->voice[0].right = m->voice[0].pitch = P2E_GAIN_ONE;
    p2e_mixer_silence(m);
}

static int busy(const P2eMixer *m, const P2eMixerVoice *v)
{
    return v->loop || (v->order && (int32_t)(v->ends - m->step) > 0);
}

/* The free voice started longest ago; with none free, the one of lowest
 * priority, the oldest among equals. 0 if that one outranks the request, or is
 * its equal and the request must be higher. */
static uint32_t allocate(const P2eMixer *m, uint32_t priority, int higher)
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
    return m->voice[taken].priority > priority || (higher && m->voice[taken].priority == priority) ? 0 : taken;
}

static void start(P2eMixer *m, uint32_t voice, uint32_t sound, uint32_t priority, P2eMix *mix)
{
    P2eMixerVoice *v = &m->voice[voice];
    v->sound = sound;
    v->order = ++m->starts;
    v->ends = m->step;
    v->priority = priority;
    v->loop = 0;
    v->pitch = P2E_GAIN_ONE;
    mix->started |= 1u << voice;
    mix->levels |= 1u << voice;
}

/* A loop's gains, for where the listener is now. */
static void loop_gains(const P2eWorld *w, const P2eLoop *loop, uint16_t *left, uint16_t *right)
{
    float volume, pan;
    if (loop->range == 0.0f) {
        *left = loop->left;
        *right = loop->right;
    } else if (!hear(w, loop->position, loop->range, &volume, &pan) || !gains(volume, pan, left, right)) {
        *left = *right = 0;
    }
}

/* Gives waiting loops voices, by priority and then by age: the oldest handle.
 * A loop that loses its voice here has the lowest priority of all, so none is
 * left for it; and when one finds none, neither do those after it. */
static void serve_loops(P2eMixer *m, const P2eWorld *w, P2eMix *mix)
{
    uint32_t served = 0, i, v;
    for (v = 1; v < P2E_VOICES; v++) {
        const P2eLoop *loop = find_loop(w, m->voice[v].loop);
        if (loop) served |= 1u << (uint32_t)(loop - w->loops);
    }
    for (;;) {
        const P2eLoop *best = NULL;
        for (i = 0; i < P2E_MAX_LOOPS; i++) {
            const P2eLoop *loop = &w->loops[i];
            if (!loop->handle || (served & (1u << i))) continue;
            if (!best || loop->priority > best->priority ||
                (loop->priority == best->priority && loop->handle < best->handle))
                best = loop;
        }
        if (!best || !(v = allocate(m, best->priority, 1))) return;
        served |= 1u << (uint32_t)(best - w->loops);
        start(m, v, best->sound, best->priority, mix);
        m->voice[v].loop = best->handle;
    }
}

/* Frees the voices of loops that are no more: stopped, or of a scene that is
 * being left. */
static void release_loops(P2eMixer *m, const P2eWorld *w, P2eMix *mix)
{
    uint32_t v;
    for (v = 1; v < P2E_VOICES; v++) {
        P2eMixerVoice *voice = &m->voice[v];
        if (!voice->loop || (w->next_scene == P2E_NONE && find_loop(w, voice->loop))) continue;
        voice->loop = 0;
        voice->ends = m->step;
        mix->stopped |= 1u << v;
    }
}

/* --- Music ----------------------------------------------------------------- */

uint32_t p2e_fade_steps(float seconds)
{
    uint32_t steps;
    if (not_a_number(seconds) || !(seconds > 0.0f)) return 0;
    steps = (uint32_t)(p2e_clamp(seconds, 0.0f, 3600.0f) * 60.0f + 0.5f);
    return steps ? steps : 1u;
}

/* `part` of `whole` as a gain, rounded. */
static uint16_t share(uint32_t gain, uint32_t part, uint32_t whole)
{
    return (uint16_t)(((uint64_t)gain * part + whole / 2u) / whole);
}

static void set_fade(P2eMixer *m, uint16_t fade, P2eMix *mix)
{
    if (m->fade == fade) return;
    m->fade = fade;
    mix->levels |= 1u;
}

static void fade_in(P2eMixer *m, uint32_t steps, P2eMix *mix)
{
    if (m->fade_at >= m->fade_total) return;
    m->fade_at = steps < m->fade_total - m->fade_at ? m->fade_at + steps : m->fade_total;
    set_fade(m, share(P2E_GAIN_ONE, m->fade_at, m->fade_total), mix);
}

/* While a switch is pending to a scene with other music it fades out; else it
 * goes on fading in. */
static void follow_fade(P2eMixer *m, const P2eWorld *w, P2eMix *mix)
{
    const P2eSceneHeader *next =
        w->pending_scene == P2E_NONE ? NULL : (const P2eSceneHeader *)p2e_pak_blob(w->pak, w->pending_scene);
    uint32_t steps, left;
    if (!next || next->music == w->scene->music) {
        fade_in(m, w->sound_steps, mix);
        return;
    }
    if (!m->fading_out) {
        m->fading_out = 1;
        m->fade_from = m->fade;
    }
    /* The steps still to go, from the screen's fade: rounding to a whole step
     * removes what the EE's floating point does differently. */
    steps = p2e_fade_steps(w->scene->fade_seconds);
    left = (uint32_t)(p2e_clamp(1.0f - w->fade, 0.0f, 1.0f) * (float)steps + 0.5f);
    set_fade(m, left ? share(m->fade_from, left, left + w->switch_steps) : 0, mix);
}

P2eMix p2e_mixer_scene(P2eMixer *m, const P2eWorld *w)
{
    P2eMix mix = {0, 0, 0, 0};
    const uint32_t music = w->scene->music, steps = p2e_fade_steps(w->scene->fade_seconds);
    /* Other music starts from silence; the same goes on from where it is. */
    const uint32_t from = music == m->music ? m->fade : 0;
    release_loops(m, w, &mix);
    m->music = music;
    m->fading_out = 0;
    m->fade_total = steps;
    m->fade_at = steps ? (from * steps + P2E_GAIN_ONE / 2u) / P2E_GAIN_ONE : 0;
    set_fade(m, steps ? share(P2E_GAIN_ONE, m->fade_at, steps) : (uint16_t)P2E_GAIN_ONE, &mix);
    return mix;
}

P2eMix p2e_mixer_update(P2eMixer *m, P2eWorld *w)
{
    P2eMix mix = {0, 0, 0, 0};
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
    follow_fade(m, w, &mix);
    release_loops(m, w, &mix);
    /* The one-shots first: one is lost if it is not heard now, and a loop comes back. */
    for (i = 0; i < w->sound_count; i++) {
        const P2eSoundRequest *r = &w->sounds[i];
        const uint32_t length = p2e_sound_steps(w->pak, r->sound);
        if (!length || !(v = allocate(m, r->priority, 0))) continue;
        start(m, v, r->sound, r->priority, &mix);
        m->voice[v].ends = m->step + length;
        m->voice[v].left = r->left;
        m->voice[v].right = r->right;
    }
    if (w->next_scene == P2E_NONE) serve_loops(m, w, &mix);
    for (v = 1; v < P2E_VOICES; v++) {
        P2eMixerVoice *voice = &m->voice[v];
        const P2eLoop *loop = find_loop(w, voice->loop);
        uint16_t left, right;
        if (!loop) continue;
        loop_gains(w, loop, &left, &right);
        if (voice->left != left || voice->right != right) mix.levels |= 1u << v;
        if (voice->pitch != loop->pitch) mix.pitch |= 1u << v;
        voice->left = left;
        voice->right = right;
        voice->pitch = loop->pitch;
    }
    mix.stopped &= ~mix.started;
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
    if (!voice) {
        *left = p2e_mixer_level(*left, m->fade);
        *right = p2e_mixer_level(*right, m->fade);
    }
}

uint32_t p2e_mixer_level(uint32_t base, uint32_t gain)
{
    return (base * gain + P2E_GAIN_ONE / 2u) / P2E_GAIN_ONE;
}
