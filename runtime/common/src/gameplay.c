/* Scripts, events, timers, pools and keyframe animation (p2e/game.h). */
#include <math.h>
#include <string.h>
#include "internal.h"

enum { SCRIPT_STARTED = 1u, SCRIPT_TOUCHING = 2u };

#define SHORTEST_TIMER (1.0f / 60.0f)

static const P2eScriptInstance *instances(const P2eWorld *w)
{
    return (const P2eScriptInstance *)p2e_section(w->scene, P2E_SEC_SCRIPT);
}

static const P2eEntity *authored(const P2eWorld *w) { return (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY); }

size_t p2e_gameplay_memory(const P2eSceneHeader *s)
{
    return P2E_ROUND_UP(s->section[P2E_SEC_ENTITY].count) +
           P2E_ROUND_UP(s->section[P2E_SEC_ENTITY].count * 2u * sizeof(uint16_t)) +
           P2E_ROUND_UP(s->section[P2E_SEC_SCRIPT].count * sizeof(P2eScript)) +
           P2E_ROUND_UP(s->section[P2E_SEC_ANIMATION].count * sizeof(P2eAnimationState));
}

static void reset_script(P2eScript *s)
{
    s->flags = 0;
    memset(&s->state, 0, sizeof s->state);
}

static void reset_animation(P2eWorld *w, uint32_t which)
{
    const P2eAnimation *a = (const P2eAnimation *)p2e_section(w->scene, P2E_SEC_ANIMATION) + which;
    w->animations[which].time = 0.0f;
    w->animations[which].playing = (a->flags & P2E_ANIMATION_AUTOPLAY) != 0;
}

void p2e_gameplay_init(P2eWorld *w, uint8_t *at)
{
    const P2eSceneHeader *s = w->scene;
    const uint32_t entities = p2e_count(s, P2E_SEC_ENTITY), scripts = p2e_count(s, P2E_SEC_SCRIPT);
    const P2eScriptInstance *records = instances(w);
    uint32_t i;
    w->clips = at;
    at += P2E_ROUND_UP(entities);
    w->health = (uint16_t *)at;
    at += P2E_ROUND_UP(entities * 2u * sizeof(uint16_t));
    w->scripts = (P2eScript *)at;
    at += P2E_ROUND_UP(scripts * sizeof(P2eScript));
    w->animations = (P2eAnimationState *)at;
    memset(w->clips, 0, entities);
    memset(w->health, 0, entities * 2u * sizeof(uint16_t));
    for (i = 0; i < scripts; i++) {
        P2eScript *script = &w->scripts[i];
        script->entity = records[i].entity;
        script->behaviour = P2E_NONE;
        script->ref = records[i].ref;
        memcpy(script->param, records[i].param, sizeof script->param);
        reset_script(script);
        w->clips[records[i].entity] |= P2E_SCRIPTED;
    }
    for (i = 0; i < p2e_count(s, P2E_SEC_ANIMATION); i++) reset_animation(w, i);
    w->pending_scene = P2E_NONE;
    w->fade = s->fade_seconds > 0.0f ? 1.0f : 0.0f;
}

uint32_t p2e_world_bind(P2eWorld *w, const P2eBehaviour *behaviours, uint32_t count, P2eGame *game)
{
    const P2eScriptInstance *records = instances(w);
    uint32_t i, k, missing = 0;
    w->game = game;
    w->behaviours = behaviours;
    w->behaviour_count = behaviours ? count : 0;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SCRIPT); i++) {
        w->scripts[i].behaviour = P2E_NONE;
        for (k = 0; k < w->behaviour_count; k++) {
            if (behaviours[k].name && p2e_hash(behaviours[k].name) == records[i].behaviour) {
                w->scripts[i].behaviour = k;
                break;
            }
        }
        if (w->scripts[i].behaviour == P2E_NONE) missing++;
    }
    return missing;
}

/* --- Entities ------------------------------------------------------------- */

uint32_t p2e_entity_count(const P2eWorld *w) { return p2e_count(w->scene, P2E_SEC_ENTITY); }

int p2e_enabled(const P2eWorld *w, uint32_t entity)
{
    int32_t at;
    if (entity >= p2e_entity_count(w)) return 0;
    for (at = (int32_t)entity; at >= 0; at = w->entities[at].parent)
        if (!(w->entities[at].flags & P2E_ENTITY_ENABLED)) return 0;
    return 1;
}

static int in_subtree(const P2eWorld *w, uint32_t entity, uint32_t root)
{
    int32_t at;
    for (at = (int32_t)entity; at >= (int32_t)root; at = w->entities[at].parent)
        if (at == (int32_t)root) return 1;
    return 0;
}

float *p2e_position(P2eWorld *w, uint32_t entity) { return entity < p2e_entity_count(w) ? w->entities[entity].position : NULL; }

void p2e_world_position(const P2eWorld *w, uint32_t entity, float out[3])
{
    int k;
    for (k = 0; k < 3; k++) out[k] = entity < p2e_entity_count(w) ? w->matrices[entity].m[12 + k] : 0.0f;
}

void p2e_rotate(P2eWorld *w, uint32_t entity, int axis, float radians)
{
    if (entity < p2e_entity_count(w) && axis >= 0 && axis < 3) p2e_rotate_quat(w->entities[entity].rotation, axis, radians);
}

int p2e_has_tag(const P2eWorld *w, uint32_t entity, uint32_t tag)
{
    const P2eTag *tags = (const P2eTag *)p2e_section(w->scene, P2E_SEC_TAG);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_TAG); i++)
        if (tags[i].entity == entity && tags[i].tag == tag) return 1;
    return 0;
}

uint32_t p2e_find(const P2eWorld *w, uint32_t tag, uint32_t after)
{
    const P2eTag *tags = (const P2eTag *)p2e_section(w->scene, P2E_SEC_TAG);
    uint32_t i, best = P2E_NONE;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_TAG); i++)
        if (tags[i].tag == tag && (after == P2E_NONE || tags[i].entity > after) && tags[i].entity < best) best = tags[i].entity;
    return best;
}

static void cancel_timers(P2eWorld *w, uint32_t root)
{
    uint32_t i;
    for (i = 0; i < P2E_MAX_TIMERS; i++)
        if (w->timers[i].name && in_subtree(w, w->timers[i].entity, root)) w->timers[i].name = 0;
}

void p2e_activate(P2eWorld *w, uint32_t entity)
{
    const P2eEntity *original = authored(w);
    const P2eAnimation *animations = (const P2eAnimation *)p2e_section(w->scene, P2E_SEC_ANIMATION);
    uint32_t i;
    if (entity >= p2e_entity_count(w)) return;
    cancel_timers(w, entity);
    for (i = entity; i < p2e_entity_count(w); i++) { /* children follow their parents */
        if (!in_subtree(w, i, entity)) continue;
        w->entities[i] = original[i];
        w->activated[i] = -1.0f;
        w->clips[i] &= P2E_SCRIPTED;
        w->health[2u * i] = w->health[2u * i + 1u];
    }
    w->entities[entity].flags |= P2E_ENTITY_ENABLED;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SCRIPT); i++)
        if (in_subtree(w, w->scripts[i].entity, entity)) reset_script(&w->scripts[i]);
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_ANIMATION); i++)
        if (in_subtree(w, animations[i].entity, entity)) reset_animation(w, i);
}

uint32_t p2e_spawn(P2eWorld *w, uint32_t tag)
{
    uint32_t entity = P2E_NONE;
    while ((entity = p2e_find(w, tag, entity)) != P2E_NONE) {
        if (w->entities[entity].flags & P2E_ENTITY_ENABLED) continue;
        p2e_activate(w, entity);
        return entity;
    }
    return P2E_NONE;
}

static const P2eBehaviour *behaviour_of(const P2eWorld *w, const P2eScript *s)
{
    return s->behaviour < w->behaviour_count ? &w->behaviours[s->behaviour] : NULL;
}

void p2e_despawn(P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    if (entity >= p2e_entity_count(w) || !(w->entities[entity].flags & P2E_ENTITY_ENABLED)) return;
    w->entities[entity].flags &= ~P2E_ENTITY_ENABLED; /* first, so destroy cannot recurse */
    cancel_timers(w, entity);
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SCRIPT); i++) {
        P2eScript *s = &w->scripts[i];
        const P2eBehaviour *b = behaviour_of(w, s);
        if (!(s->flags & SCRIPT_STARTED) || !in_subtree(w, s->entity, entity)) continue;
        s->flags = 0;
        if (b && b->destroy) b->destroy(w, s);
    }
}

/* --- Health --------------------------------------------------------------- */

void p2e_set_health(P2eWorld *w, uint32_t entity, uint32_t max)
{
    if (entity >= p2e_entity_count(w)) return;
    if (max > UINT16_MAX) max = UINT16_MAX;
    w->health[2u * entity] = w->health[2u * entity + 1u] = (uint16_t)max;
}

uint32_t p2e_health(const P2eWorld *w, uint32_t entity)
{
    return entity < p2e_entity_count(w) ? w->health[2u * entity] : 0u;
}

uint32_t p2e_health_max(const P2eWorld *w, uint32_t entity)
{
    return entity < p2e_entity_count(w) ? w->health[2u * entity + 1u] : 0u;
}

void p2e_heal(P2eWorld *w, uint32_t entity, uint32_t amount)
{
    uint32_t now = p2e_health(w, entity), room;
    if (!now) return;
    room = p2e_health_max(w, entity) - now;
    w->health[2u * entity] = (uint16_t)(now + (amount < room ? amount : room));
}

uint32_t p2e_damage(P2eWorld *w, uint32_t entity, uint32_t amount)
{
    const uint32_t now = p2e_health(w, entity);
    uint32_t removed;
    if (!now || !p2e_enabled(w, entity)) return now;
    removed = amount < now ? amount : now;
    w->health[2u * entity] = (uint16_t)(now - removed);
    p2e_send(w, entity, P2E_EVENT_DAMAGED, (int32_t)removed);
    if (removed == now) p2e_send(w, entity, P2E_EVENT_DIED, 0);
    return now - removed;
}

/* --- Collision ------------------------------------------------------------ */

static const P2eTrigger *trigger_of(const P2eWorld *w, uint32_t entity)
{
    const P2eTrigger *triggers = (const P2eTrigger *)p2e_section(w->scene, P2E_SEC_TRIGGER);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_TRIGGER); i++)
        if (triggers[i].entity == entity) return &triggers[i];
    return NULL;
}

static int boxes_overlap(const P2eWorld *w, const P2eTrigger *a, const P2eTrigger *b)
{
    int k;
    for (k = 0; k < 3; k++)
        if (!(fabsf(w->matrices[a->entity].m[12 + k] - w->matrices[b->entity].m[12 + k]) < a->half[k] + b->half[k])) return 0;
    return 1;
}

int p2e_overlap(const P2eWorld *w, uint32_t a, uint32_t b)
{
    const P2eTrigger *ta = trigger_of(w, a), *tb = trigger_of(w, b);
    return ta && tb && p2e_enabled(w, a) && p2e_enabled(w, b) && boxes_overlap(w, ta, tb);
}

uint32_t p2e_touching(const P2eWorld *w, uint32_t entity, uint32_t tag)
{
    const P2eTrigger *mine = trigger_of(w, entity);
    uint32_t other = P2E_NONE;
    if (!mine || !p2e_enabled(w, entity)) return P2E_NONE;
    while ((other = p2e_find(w, tag, other)) != P2E_NONE) {
        const P2eTrigger *theirs;
        if (other == entity || !p2e_enabled(w, other)) continue;
        theirs = trigger_of(w, other);
        if (theirs && boxes_overlap(w, mine, theirs)) return other;
    }
    return P2E_NONE;
}

/* --- Input, state, scenes ------------------------------------------------- */

const P2eInput *p2e_input(const P2eWorld *w) { return &w->input; }

uint32_t p2e_pressed(const P2eWorld *w) { return w->input.buttons & ~w->previous_buttons; }

uint32_t p2e_focused(const P2eWorld *w)
{
    return p2e_enabled(w, w->menu_focus) ? w->menu_focus : P2E_NONE;
}

static uint32_t menu_neighbor(const P2eWorld *w, const uint32_t *items, uint32_t count, uint32_t pressed)
{
    const float *from = w->matrices[w->menu_focus].m + 12;
    uint32_t i, nearest = P2E_NONE, wrap = P2E_NONE;
    float best = 0.0f, farthest = 0.0f, sign;
    int axis;

    /* Resolve simultaneous edges in a fixed order. */
    if (pressed & P2E_PAD_UP) axis = 1, sign = -1.0f;
    else if (pressed & P2E_PAD_DOWN) axis = 1, sign = 1.0f;
    else if (pressed & P2E_PAD_LEFT) axis = 0, sign = -1.0f;
    else if (pressed & P2E_PAD_RIGHT) axis = 0, sign = 1.0f;
    else return P2E_NONE;

    for (i = 0; i < count; ++i) {
        const float *to = w->matrices[items[i]].m + 12;
        const float along = (to[axis] - from[axis]) * sign;
        if (along > 0.0f) {
            const float distance = along + 2.0f * fabsf(to[1 - axis] - from[1 - axis]);
            if (nearest == P2E_NONE || distance < best) {
                nearest = items[i];
                best = distance;
            }
        } else if (along < farthest) {
            wrap = items[i];
            farthest = along;
        }
    }
    return nearest != P2E_NONE ? nearest : wrap;
}

uint32_t p2e_menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4])
{
    const P2eTag *tags = (const P2eTag *)p2e_section(w->scene, P2E_SEC_TAG);
    const uint32_t tag_count = p2e_count(w->scene, P2E_SEC_TAG);
    const uint32_t entity_count = p2e_entity_count(w);
    uint8_t tagged[(P2E_MAX_ENTITIES + 7u) / 8u] = {0};
    uint32_t items[P2E_MENU_ITEMS], count = 0;
    uint32_t first = P2E_NONE, i, entity, next;
    const uint32_t pressed = p2e_pressed(w);
    int focus_found = 0;

    /* One pass over the tag table, even if most matches are disabled. The
     * table can be unordered or contain more than one tag for an entity. */
    for (i = 0; i < tag_count; ++i) {
        if (tags[i].tag != tag) continue;
        entity = tags[i].entity;
        tagged[entity / 8u] |= (uint8_t)(1u << (entity % 8u));
    }
    for (entity = 0; entity < entity_count && count < P2E_MENU_ITEMS; ++entity) {
        const float *at, *top;
        if (!(tagged[entity / 8u] & (1u << (entity % 8u))) || !p2e_enabled(w, entity)) continue;
        items[count++] = entity;
        if (entity == w->menu_focus) focus_found = 1;
        at = w->matrices[entity].m + 12;
        top = first == P2E_NONE ? at : w->matrices[first].m + 12;
        if (first == P2E_NONE || at[1] < top[1] || (at[1] == top[1] && at[0] < top[0]))
            first = entity;
    }
    if (!focus_found) w->menu_focus = first;
    if (first == P2E_NONE) return P2E_NONE;
    memcpy(w->menu_highlight, highlight, sizeof w->menu_highlight);
    next = menu_neighbor(w, items, count, pressed);
    if (next != P2E_NONE) w->menu_focus = next;
    else if (pressed & P2E_PAD_CROSS) {
        p2e_send(w, w->menu_focus, P2E_EVENT_ACTIVATE, 0);
        return w->menu_focus;
    }
    return P2E_NONE;
}

int32_t p2e_var(const P2eWorld *w, uint32_t index) { return w->game && index < P2E_VARS ? w->game->var[index] : 0; }

void p2e_set_var(P2eWorld *w, uint32_t index, int32_t value)
{
    if (w->game && index < P2E_VARS) w->game->var[index] = value;
}

void p2e_request_save(P2eWorld *w, uint32_t slot)
{
    if (!w->game || slot >= P2E_SAVE_SLOTS || w->game->save_cooldown > 0.0f) return;
    w->game->request = P2E_REQUEST_SAVE;
    w->game->slot = slot;
}

void p2e_request_load(P2eWorld *w, uint32_t slot)
{
    if (!w->game || slot >= P2E_SAVE_SLOTS) return;
    w->game->request = P2E_REQUEST_LOAD;
    w->game->slot = slot;
}

uint32_t p2e_save_status(const P2eWorld *w) { return w->game ? w->game->status : (uint32_t)P2E_SAVE_IDLE; }

void p2e_load_scene(P2eWorld *w, uint32_t scene_entry)
{
    const uint32_t target = scene_entry == P2E_NONE ? w->scene_entry : scene_entry;
    if (w->next_scene != P2E_NONE || w->pending_scene != P2E_NONE) return;
    if (target >= w->pak->header->asset_count || w->pak->entries[target].type != P2E_ASSET_SCENE) return;
    if (w->scene->fade_seconds > 0.0f) w->pending_scene = target;
    else w->next_scene = target;
}

/* --- Events and timers ---------------------------------------------------- */

void p2e_send(P2eWorld *w, uint32_t target, uint32_t name, int32_t value)
{
    P2eEvent *e;
    if (w->event_count >= P2E_MAX_EVENTS) {
        w->dropped_events++;
        return;
    }
    e = &w->events[w->event_count++];
    e->name = name;
    e->target = target;
    e->value = value;
}

static P2eTimer *timer_of(P2eWorld *w, uint32_t entity, uint32_t name)
{
    uint32_t i;
    for (i = 0; i < P2E_MAX_TIMERS; i++)
        if (w->timers[i].name == name && w->timers[i].entity == entity) return &w->timers[i];
    return NULL;
}

void p2e_timer(P2eWorld *w, uint32_t entity, uint32_t name, float seconds, int repeat)
{
    P2eTimer *t = timer_of(w, entity, name);
    uint32_t i;
    if (!name || entity >= p2e_entity_count(w) || !(seconds >= 0.0f)) return;
    for (i = 0; !t && i < P2E_MAX_TIMERS; i++)
        if (!w->timers[i].name) t = &w->timers[i];
    if (!t) {
        w->dropped_events++;
        return;
    }
    if (seconds < SHORTEST_TIMER) seconds = SHORTEST_TIMER;
    t->name = name;
    t->entity = entity;
    t->remaining = seconds;
    t->period = repeat ? seconds : 0.0f;
}

void p2e_cancel_timer(P2eWorld *w, uint32_t entity, uint32_t name)
{
    P2eTimer *t = timer_of(w, entity, name);
    if (name && t) t->name = 0;
}

/* --- Presentation --------------------------------------------------------- */

void p2e_play_sound(P2eWorld *w, uint32_t sound)
{
    if (sound < w->pak->header->asset_count && w->pak->entries[sound].type == P2E_ASSET_SOUND &&
        w->sound_count < P2E_MAX_SOUND_EVENTS)
        w->sounds[w->sound_count++] = sound;
}

static void set_playing(P2eWorld *w, uint32_t entity, int playing)
{
    const P2eAnimation *a = (const P2eAnimation *)p2e_section(w->scene, P2E_SEC_ANIMATION);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_ANIMATION); i++) {
        if (a[i].entity != entity) continue;
        if (playing) w->animations[i].time = 0.0f;
        w->animations[i].playing = (uint32_t)playing;
    }
}

void p2e_play(P2eWorld *w, uint32_t entity) { set_playing(w, entity, 1); }
void p2e_stop(P2eWorld *w, uint32_t entity) { set_playing(w, entity, 0); }

int p2e_playing(const P2eWorld *w, uint32_t entity)
{
    const P2eAnimation *a = (const P2eAnimation *)p2e_section(w->scene, P2E_SEC_ANIMATION);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_ANIMATION); i++)
        if (a[i].entity == entity && w->animations[i].playing) return 1;
    return 0;
}

void p2e_set_clip(P2eWorld *w, uint32_t entity, uint32_t clip)
{
    if (entity >= p2e_entity_count(w) || (clip != P2E_NONE && clip >= P2E_CLIP_COUNT)) return;
    w->clips[entity] = (uint8_t)((w->clips[entity] & P2E_SCRIPTED) | (clip == P2E_NONE ? 0u : clip + 1u));
}

/* Writes the pose at `time`, relative to the authored transform. */
static void pose(P2eWorld *w, const P2eAnimation *a, float time)
{
    const P2eKey *keys = (const P2eKey *)p2e_section(w->scene, P2E_SEC_KEY) + a->first_key, *from, *to;
    const P2eEntity *base = authored(w) + a->entity;
    P2eEntity *e = &w->entities[a->entity];
    float k = 0.0f, q[4], dot, length;
    uint32_t i = 0;
    int c;
    while (i + 1u < a->key_count && keys[i + 1u].time <= time) i++;
    from = &keys[i];
    to = i + 1u < a->key_count ? &keys[i + 1u] : from;
    if (to->time > from->time) k = p2e_clamp((time - from->time) / (to->time - from->time), 0.0f, 1.0f);
    dot = from->rotation[0] * to->rotation[0] + from->rotation[1] * to->rotation[1] + from->rotation[2] * to->rotation[2] +
          from->rotation[3] * to->rotation[3];
    for (c = 0; c < 4; c++) q[c] = from->rotation[c] + ((dot < 0.0f ? -to->rotation[c] : to->rotation[c]) - from->rotation[c]) * k;
    length = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(length > 1e-6f)) return;
    for (c = 0; c < 4; c++) q[c] /= length;
    for (c = 0; c < 3; c++) {
        e->position[c] = base->position[c] + from->offset[c] + (to->offset[c] - from->offset[c]) * k;
        e->scale[c] = base->scale[c] * (from->scale[c] + (to->scale[c] - from->scale[c]) * k);
    }
    p2e_quat_mul(e->rotation, q, base->rotation);
}

void p2e_animate(P2eWorld *w, float dt)
{
    const P2eAnimation *a = (const P2eAnimation *)p2e_section(w->scene, P2E_SEC_ANIMATION);
    const P2eKey *keys = (const P2eKey *)p2e_section(w->scene, P2E_SEC_KEY);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_ANIMATION); i++) {
        P2eAnimationState *s = &w->animations[i];
        const float length = keys[a[i].first_key + a[i].key_count - 1u].time;
        if (!s->playing || !p2e_enabled(w, a[i].entity)) continue;
        s->time += dt;
        if (s->time >= length) {
            if ((a[i].flags & P2E_ANIMATION_LOOP) && length > 0.0f) {
                s->time = fmodf(s->time, length);
            } else {
                s->time = length;
                s->playing = 0;
            }
        }
        pose(w, &a[i], s->time);
    }
}

/* --- Scripts -------------------------------------------------------------- */

void p2e_scripts_start(P2eWorld *w)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SCRIPT); i++) {
        P2eScript *s = &w->scripts[i];
        const P2eBehaviour *b = behaviour_of(w, s);
        if (!b || (s->flags & SCRIPT_STARTED) || !p2e_enabled(w, s->entity)) continue;
        s->flags |= SCRIPT_STARTED;
        if (b->start) b->start(w, s);
    }
}

void p2e_scripts_contact(P2eWorld *w, uint32_t entity, int inside)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SCRIPT); i++) {
        P2eScript *s = &w->scripts[i];
        const P2eBehaviour *b = behaviour_of(w, s);
        if (s->entity != entity || !b || !(s->flags & SCRIPT_STARTED) || !!(s->flags & SCRIPT_TOUCHING) == inside) continue;
        s->flags ^= SCRIPT_TOUCHING;
        if (b->contact) b->contact(w, s, inside);
    }
}

static int runs(const P2eWorld *w, const P2eScript *s) { return (s->flags & SCRIPT_STARTED) && p2e_enabled(w, s->entity); }

void p2e_scripts_update(P2eWorld *w, float dt)
{
    const uint32_t scripts = p2e_count(w->scene, P2E_SEC_SCRIPT);
    P2eEvent due[P2E_MAX_EVENTS];
    uint32_t i, k, count;
    p2e_scripts_start(w); /* spawned by the player or a trigger */
    for (i = 0; i < P2E_MAX_TIMERS; i++) {
        P2eTimer *t = &w->timers[i];
        if (!t->name) continue;
        t->remaining -= dt;
        /* A full queue delays a timer; it never loses it. */
        if (t->remaining > 0.0001f || w->event_count >= P2E_MAX_EVENTS) continue;
        p2e_send(w, t->entity, t->name, 0);
        if (t->period > 0.0f) t->remaining += t->period;
        else t->name = 0;
    }
    for (i = 0; i < scripts; i++) {
        P2eScript *s = &w->scripts[i];
        const P2eBehaviour *b = behaviour_of(w, s);
        if (b && b->update && runs(w, s)) b->update(w, s, dt);
    }
    /* What a handler sends now is delivered in the next step, so two scripts
     * answering each other cannot loop forever. */
    count = w->event_count;
    memcpy(due, w->events, count * sizeof due[0]);
    w->event_count = 0;
    for (k = 0; k < count; k++) {
        for (i = 0; i < scripts; i++) {
            P2eScript *s = &w->scripts[i];
            const P2eBehaviour *b = behaviour_of(w, s);
            if (due[k].target != P2E_NONE && due[k].target != s->entity) continue;
            if (b && b->event && runs(w, s)) b->event(w, s, &due[k]);
        }
    }
}
