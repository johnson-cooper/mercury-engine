/* Scripts, events, timers, pools and keyframe animation (p2e/game.h). */
#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/actors.h"

enum { SCRIPT_STARTED = 1u, SCRIPT_TOUCHING = 2u };

#define SHORTEST_TIMER (1.0f / 60.0f)

static const P2eScriptInstance *instances(const P2eWorld *w)
{
    return (const P2eScriptInstance *)p2e_section(w->scene, P2E_SEC_SCRIPT);
}

static const P2eEntity *authored(const P2eWorld *w) { return (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY); }

/* One entity's request and the last path found for it. */
typedef struct NavSlot {
    uint32_t owner; /* P2E_NONE: free */
    uint32_t order; /* place in the queue */
    uint32_t status;
    float from[3], to[3]; /* of the pending request */
    float end[2];         /* x/z of the path's last waypoint */
    float lift;           /* the owner's height above the floor, once followed */
    uint8_t cursor, count, lifted;
    uint8_t waited; /* the pending request has been through a step */
    uint16_t cell[P2E_NAV_WAYPOINTS];
} NavSlot;

struct P2eNav {
    const P2eNavGrid *grid;
    const int16_t *floor; /* per cell, centimetres, or P2E_NAV_BLOCKED */
    const uint8_t *links; /* per cell, P2E_NAV_STEP bits */
    uint32_t *cost;       /* per cell, of the search under way */
    uint8_t *state;       /* per cell: NAV_SEEN, NAV_CLOSED, direction from the parent */
    uint64_t *open;       /* binary heap: estimate, then heuristic, then cell */
    uint32_t open_count, next_order;
    uint32_t searching; /* slot, or P2E_NONE */
    uint32_t start, goal;
    NavSlot slot[P2E_NAV_REQUESTS];
};

static const P2eNavGrid *nav_grid(const P2eSceneHeader *s)
{
    return p2e_count(s, P2E_SEC_NAV) ? (const P2eNavGrid *)p2e_section(s, P2E_SEC_NAV) : NULL;
}

static size_t nav_memory(const P2eSceneHeader *s)
{
    const P2eNavGrid *g = nav_grid(s);
    size_t cells;
    if (!g) return 0;
    cells = (size_t)g->width * g->height;
    return P2E_ROUND_UP(sizeof(struct P2eNav)) + P2E_ROUND_UP(cells * sizeof(uint32_t)) + P2E_ROUND_UP(cells) +
           P2E_ROUND_UP(P2E_NAV_OPEN * sizeof(uint64_t));
}

static void nav_init(P2eWorld *w, uint8_t *at)
{
    const P2eNavGrid *g = nav_grid(w->scene);
    struct P2eNav *nav;
    size_t cells;
    uint32_t i;
    if (!g) return;
    cells = (size_t)g->width * g->height;
    w->nav_open_limit = P2E_NAV_OPEN;
    nav = w->nav = (struct P2eNav *)at;
    at += P2E_ROUND_UP(sizeof *nav);
    memset(nav, 0, sizeof *nav);
    nav->grid = g;
    nav->floor = (const int16_t *)(g + 1);
    nav->links = (const uint8_t *)(nav->floor + cells);
    nav->cost = (uint32_t *)at;
    at += P2E_ROUND_UP(cells * sizeof(uint32_t));
    nav->state = at;
    at += P2E_ROUND_UP(cells);
    nav->open = (uint64_t *)at;
    nav->searching = P2E_NONE;
    for (i = 0; i < P2E_NAV_REQUESTS; i++) nav->slot[i].owner = P2E_NONE;
}

size_t p2e_gameplay_memory(const P2eSceneHeader *s)
{
    return P2E_ROUND_UP(s->section[P2E_SEC_ENTITY].count) +
           P2E_ROUND_UP(s->section[P2E_SEC_ENTITY].count * 2u * sizeof(uint16_t)) +
           P2E_ROUND_UP(s->section[P2E_SEC_SCRIPT].count * sizeof(P2eScript)) +
           P2E_ROUND_UP(s->section[P2E_SEC_ANIMATION].count * sizeof(P2eAnimationState)) + nav_memory(s);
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
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_ANIMATION) * sizeof(P2eAnimationState));
    nav_init(w, at);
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
    p2e_save_apply(w);
    return missing;
}

/* --- Entities ------------------------------------------------------------- */

uint32_t p2e_entity_count(const P2eWorld *w) { return p2e_count(w->scene, P2E_SEC_ENTITY); }

int p2e_enabled(const P2eWorld *w, uint32_t entity)
{
    return entity < p2e_entity_count(w) && p2e_flags_enabled(w, entity) && !p2e_unloaded(w, entity);
}

/* Its scripts run: as p2e_enabled, but a sector entity's own go on while the
 * sector is not loaded, so they hear about it and can pin it. */
static int scripted_enabled(const P2eWorld *w, uint32_t entity)
{
    if (entity >= p2e_entity_count(w) || !p2e_flags_enabled(w, entity)) return 0;
#if P2E_FEATURE_SECTORS
    if (w->sectors && w->sectors->of[entity] &&
        ((const P2eSector *)p2e_section(w->scene, P2E_SEC_SECTOR))[w->sectors->of[entity] - 1u].entity == entity)
        return 1;
#endif
    return !p2e_unloaded(w, entity);
}

static int in_subtree(const P2eWorld *w, uint32_t entity, uint32_t root)
{
    int32_t at;
    for (at = (int32_t)entity; at >= (int32_t)root; at = w->entities[at].parent)
        if (at == (int32_t)root) return 1;
    return 0;
}

float *p2e_position(P2eWorld *w, uint32_t entity) { return entity < p2e_entity_count(w) ? w->entities[entity].position : NULL; }
float *p2e_scale(P2eWorld *w, uint32_t entity) { return entity < p2e_entity_count(w) ? w->entities[entity].scale : NULL; }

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

static void nav_free(struct P2eNav *nav, uint32_t slot)
{
    nav->slot[slot].owner = P2E_NONE;
    if (nav->searching == slot) nav->searching = P2E_NONE;
}

static void cancel_paths(P2eWorld *w, uint32_t root)
{
    uint32_t i;
    if (!w->nav) return;
    for (i = 0; i < P2E_NAV_REQUESTS; i++)
        if (w->nav->slot[i].owner != P2E_NONE && in_subtree(w, w->nav->slot[i].owner, root)) nav_free(w->nav, i);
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
    cancel_paths(w, entity);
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
#if P2E_FEATURE_SKINNING
    for (i = entity; i < p2e_entity_count(w); i++)
        if (in_subtree(w, i, entity)) p2e_skins_reset(w, i);
#endif
#if P2E_FEATURE_PARTICLES
    p2e_particles_reset(w, entity);
#endif
#if P2E_FEATURE_VEHICLES
    p2e_vehicles_reset(w, entity);
#endif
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

/* The unit quaternion of the rotation that takes x, y and z to the three unit
 * columns, which are at right angles and right handed. */
void p2e_quat_from_axes(float q[4], const float x[3], const float y[3], const float z[3])
{
    const float trace = x[0] + y[1] + z[2];
    float s;
    if (trace > 0.0f) {
        s = sqrtf(trace + 1.0f) * 2.0f;
        q[0] = (y[2] - z[1]) / s;
        q[1] = (z[0] - x[2]) / s;
        q[2] = (x[1] - y[0]) / s;
        q[3] = s * 0.25f;
    } else if (x[0] > y[1] && x[0] > z[2]) {
        s = sqrtf(1.0f + x[0] - y[1] - z[2]) * 2.0f;
        q[0] = s * 0.25f;
        q[1] = (y[0] + x[1]) / s;
        q[2] = (z[0] + x[2]) / s;
        q[3] = (y[2] - z[1]) / s;
    } else if (y[1] > z[2]) {
        s = sqrtf(1.0f + y[1] - x[0] - z[2]) * 2.0f;
        q[0] = (y[0] + x[1]) / s;
        q[1] = s * 0.25f;
        q[2] = (z[1] + y[2]) / s;
        q[3] = (z[0] - x[2]) / s;
    } else {
        s = sqrtf(1.0f + z[2] - x[0] - y[1]) * 2.0f;
        q[0] = (z[0] + x[2]) / s;
        q[1] = (z[1] + y[2]) / s;
        q[2] = s * 0.25f;
        q[3] = (x[1] - y[0]) / s;
    }
}

static int unit(float v[3])
{
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    int i;
    if (!(length > 1e-6f) || !isfinite(length)) return 0;
    for (i = 0; i < 3; i++) v[i] /= length;
    return 1;
}

static void cross(float out[3], const float a[3], const float b[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

int p2e_place_on_surface(P2eWorld *w, uint32_t entity, const float point[3], const float normal[3], float lift)
{
    float x[3], y[3], z[3], at[3], up[3] = {0.0f, 1.0f, 0.0f};
    P2eEntity *e;
    int i;
    if (entity >= p2e_entity_count(w) || !(lift >= 0.0f) || !isfinite(lift)) return 0;
    for (i = 0; i < 3; i++) z[i] = normal[i];
    if (!unit(z)) return 0;
    for (i = 0; i < 3; i++) {
        at[i] = point[i] + z[i] * lift;
        if (!isfinite(at[i])) return 0;
    }
    if (fabsf(z[1]) > 0.999f) { /* a floor or a ceiling: the top points to -z */
        up[1] = 0.0f;
        up[2] = -1.0f;
    }
    cross(x, up, z);
    unit(x);
    cross(y, z, x);
    e = &w->entities[entity];
    if (e->parent >= 0) { /* into the parent's space */
        const float *m = w->matrices[e->parent].m;
        float axis[3][3], world[3];
        P2eMat4 inverse;
        float *rotated[3];
        int column, row;
        if (!p2e_mat4_inverse_affine(&inverse, &w->matrices[e->parent])) return 0;
        for (column = 0; column < 3; column++) {
            for (row = 0; row < 3; row++) axis[column][row] = m[4 * column + row];
            if (!unit(axis[column])) return 0;
        }
        memcpy(world, at, sizeof world);
        for (row = 0; row < 3; row++)
            at[row] = inverse.m[row] * world[0] + inverse.m[4 + row] * world[1] + inverse.m[8 + row] * world[2] +
                      inverse.m[12 + row];
        rotated[0] = x;
        rotated[1] = y;
        rotated[2] = z;
        for (i = 0; i < 3; i++) {
            memcpy(world, rotated[i], sizeof world);
            for (column = 0; column < 3; column++)
                rotated[i][column] =
                    axis[column][0] * world[0] + axis[column][1] * world[1] + axis[column][2] * world[2];
        }
    }
    memcpy(e->position, at, sizeof at);
    p2e_quat_from_axes(e->rotation, x, y, z);
    return 1;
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
    cancel_paths(w, entity);
#if P2E_FEATURE_PARTICLES
    p2e_particles_reset(w, entity);
#endif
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

P2eQueryResult p2e_actor_hitscan(const P2eWorld *w, uint32_t slot, const float origin[3],
                                 const float direction[3], float reach, uint32_t ignore, P2eShot *shot)
{
    if (w && w->shot_judge)
        return (P2eQueryResult)w->shot_judge(w->shot_context, w, slot, origin, direction, reach, ignore, shot);
    return p2e_hitscan(w, origin, direction, reach, ignore, shot);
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

void p2e_set_focus(P2eWorld *w, uint32_t entity)
{
    if (!w) return;
    if (entity == P2E_NONE || p2e_enabled(w, entity)) w->menu_focus = entity;
}

void p2e_set_player_control(P2eWorld *w, int enabled)
{
    if (w) w->player_control = (uint8_t)(enabled ? 1u : 0u);
}

int p2e_player_control(const P2eWorld *w)
{
    return w ? (int)w->player_control : 0;
}

static uint32_t menu_neighbor(const P2eWorld *w, const uint32_t *items, uint32_t count, uint32_t pressed)
{
    const float *from = w->matrices[w->menu_focus].m + 12;
    uint32_t i, nearest = P2E_NONE, wrap = P2E_NONE;
    float best = 0.0f, farthest = 0.0f, wrap_cross = 0.0f, sign;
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
        const float cross = fabsf(to[1 - axis] - from[1 - axis]);
        if (along > 0.0f) {
            const float distance = along + 2.0f * cross;
            if (nearest == P2E_NONE || distance < best) {
                nearest = items[i];
                best = distance;
            }
        } else if (along < farthest - 0.5f ||
                   (wrap != P2E_NONE && fabsf(along - farthest) <= 0.5f && cross < wrap_cross)) {
            wrap = items[i];
            farthest = along;
            wrap_cross = cross;
        }
    }
    return nearest != P2E_NONE ? nearest : wrap;
}

static uint32_t menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4], uint32_t pressed)
{
    const P2eTag *tags = (const P2eTag *)p2e_section(w->scene, P2E_SEC_TAG);
    const uint32_t tag_count = p2e_count(w->scene, P2E_SEC_TAG);
    const uint32_t entity_count = p2e_entity_count(w);
    uint8_t tagged[(P2E_MAX_ENTITIES + 7u) / 8u] = {0};
    uint32_t items[P2E_MENU_ITEMS], count = 0;
    uint32_t first = P2E_NONE, i, entity, next;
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

uint32_t p2e_menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4])
{
    return menu_update(w, tag, highlight, p2e_pressed(w));
}

uint32_t p2e_actor_menu_update(P2eWorld *w, uint32_t slot, uint32_t tag, const uint8_t highlight[4])
{
    return menu_update(w, tag, highlight, p2e_actor_pressed(w, slot));
}

/* --- Actors and views ------------------------------------------------------ */

uint32_t p2e_actor_count(const P2eWorld *w) { return w->actors ? w->actors->count : 1u; }

uint32_t p2e_actor_entity(const P2eWorld *w, uint32_t slot)
{
    if (slot == 0) return p2e_player(w);
    return slot < p2e_actor_count(w) ? w->actors->slots[slot].entity : P2E_NONE;
}

const P2eInput *p2e_actor_input(const P2eWorld *w, uint32_t slot)
{
    static const P2eInput neutral = {0, 0.0f, 0.0f, 0.0f, 0.0f};
    if (slot == 0) return &w->input;
    return slot < p2e_actor_count(w) ? &w->actors->slots[slot].input : &neutral;
}

uint32_t p2e_actor_pressed(const P2eWorld *w, uint32_t slot)
{
    if (slot == 0) return p2e_pressed(w);
    return slot < p2e_actor_count(w) ? w->actors->slots[slot].pressed : 0u;
}

uint32_t p2e_view_slot(const P2eWorld *w) { return w->view_slot; }

void p2e_set_camera(P2eWorld *w, uint32_t entity) { w->view_camera = entity; }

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

/* --- Navigation ----------------------------------------------------------- */

enum { NAV_SEEN = 0x40, NAV_CLOSED = 0x80, NAV_FROM = 7, NAV_STRAIGHT = 10, NAV_DIAGONAL = 14 };

static const int nav_step[8][2] = P2E_NAV_STEP;

/* Cell (x, z) if it is in the grid and walkable, else P2E_NONE. */
static uint32_t nav_open_cell(const struct P2eNav *nav, int x, int z)
{
    uint32_t cell;
    if (x < 0 || z < 0 || x >= nav->grid->width || z >= nav->grid->height) return P2E_NONE;
    cell = (uint32_t)z * nav->grid->width + (uint32_t)x;
    return nav->floor[cell] == P2E_NAV_BLOCKED ? P2E_NONE : cell;
}

/* The walkable cell the point is in, P2E_NONE if it is in none. With `near`,
 * a point in a blocked cell takes the closest walkable one beside it. */
static uint32_t nav_cell_at(const struct P2eNav *nav, const float point[3], int near)
{
    const P2eNavGrid *g = nav->grid;
    const float u = (point[0] - g->origin[0]) / g->cell_size, v = (point[2] - g->origin[1]) / g->cell_size;
    uint32_t cell, best = P2E_NONE;
    float closest = 0.0f;
    int x, z, dx, dz;
    if (!(u >= -1.0f && v >= -1.0f && u < (float)g->width + 1.0f && v < (float)g->height + 1.0f)) return P2E_NONE;
    x = (int)(u + 1.0f) - 1; /* floor, for u from -1 up */
    z = (int)(v + 1.0f) - 1;
    cell = nav_open_cell(nav, x, z);
    if (cell != P2E_NONE) return cell;
    for (dz = -1; near && dz <= 1; dz++) {
        for (dx = -1; dx <= 1; dx++) {
            const float a = u - ((float)(x + dx) + 0.5f), b = v - ((float)(z + dz) + 0.5f);
            const float far = a * a + b * b;
            cell = nav_open_cell(nav, x + dx, z + dz);
            if (cell == P2E_NONE || (best != P2E_NONE && far >= closest)) continue;
            best = cell;
            closest = far;
        }
    }
    return best;
}

static uint32_t nav_estimate(const struct P2eNav *nav, uint32_t cell)
{
    const int w = nav->grid->width;
    int dx = (int)cell % w - (int)nav->goal % w, dz = (int)cell / w - (int)nav->goal / w;
    if (dx < 0) dx = -dx;
    if (dz < 0) dz = -dz;
    return (uint32_t)(dx > dz ? dx * NAV_STRAIGHT + dz * (NAV_DIAGONAL - NAV_STRAIGHT)
                              : dz * NAV_STRAIGHT + dx * (NAV_DIAGONAL - NAV_STRAIGHT));
}

static int nav_push(struct P2eNav *nav, uint32_t limit, uint32_t cell, uint32_t cost)
{
    const uint32_t h = nav_estimate(nav, cell);
    const uint64_t key = (uint64_t)(cost + h) << 32 | (uint64_t)h << 16 | cell;
    uint32_t at = nav->open_count;
    if (at >= limit) return 0;
    nav->open_count++;
    while (at && nav->open[(at - 1u) / 2u] > key) {
        nav->open[at] = nav->open[(at - 1u) / 2u];
        at = (at - 1u) / 2u;
    }
    nav->open[at] = key;
    return 1;
}

static uint32_t nav_pop(struct P2eNav *nav)
{
    const uint32_t cell = (uint32_t)(nav->open[0] & 0xFFFFu);
    const uint64_t last = nav->open[--nav->open_count];
    uint32_t at = 0, child;
    while ((child = 2u * at + 1u) < nav->open_count) {
        if (child + 1u < nav->open_count && nav->open[child + 1u] < nav->open[child]) child++;
        if (nav->open[child] >= last) break;
        nav->open[at] = nav->open[child];
        at = child;
    }
    if (nav->open_count) nav->open[at] = last;
    return cell;
}

static void nav_finish(struct P2eNav *nav, uint32_t status)
{
    NavSlot *s = &nav->slot[nav->searching];
    s->status = status;
    if (status != P2E_PATH_READY) s->count = 0;
    s->cursor = 0;
    nav->searching = P2E_NONE;
}

/* Walks the parents back from the goal, keeping the cells where the way turns. */
static void nav_trace(struct P2eNav *nav)
{
    NavSlot *s = &nav->slot[nav->searching];
    const int width = nav->grid->width;
    uint16_t turns[P2E_NAV_WAYPOINTS];
    uint32_t cell = nav->goal, count = 0, i;
    int heading = -1;
    while (count == 0 || cell != nav->start) {
        const int from = nav->state[cell] & NAV_FROM;
        if (cell == nav->start) { /* start and goal are one cell */
            turns[count++] = (uint16_t)cell;
            break;
        }
        if (from != heading) {
            if (count == P2E_NAV_WAYPOINTS) {
                nav_finish(nav, P2E_PATH_LENGTH_LIMIT);
                return;
            }
            turns[count++] = (uint16_t)cell;
            heading = from;
        }
        cell = (uint32_t)((int)cell - nav_step[from][1] * width - nav_step[from][0]);
    }
    for (i = 0; i < count; i++) s->cell[i] = turns[count - 1u - i];
    s->count = (uint8_t)count;
    s->end[0] = nav->grid->origin[0] + ((float)((int)nav->goal % width) + 0.5f) * nav->grid->cell_size;
    s->end[1] = nav->grid->origin[1] + ((float)((int)nav->goal / width) + 0.5f) * nav->grid->cell_size;
    if (nav_cell_at(nav, s->to, 0) == nav->goal) {
        s->end[0] = s->to[0];
        s->end[1] = s->to[2];
    }
    nav_finish(nav, P2E_PATH_READY);
}

/* One search, P2E_NAV_EXPANSIONS nodes of it, in each step. */
void p2e_nav_update(P2eWorld *w)
{
    struct P2eNav *nav = w->nav;
    uint32_t i, limit, expanded = 0;
    w->nav_expanded = 0;
    if (!nav) return;
    for (i = 0; i < P2E_NAV_REQUESTS; i++)
        if (nav->slot[i].owner != P2E_NONE && !p2e_enabled(w, nav->slot[i].owner)) nav_free(nav, i);
    for (i = 0; i < P2E_NAV_REQUESTS; i++) nav->slot[i].waited = 1;
    if (nav->searching == P2E_NONE) {
        for (i = 0; i < P2E_NAV_REQUESTS; i++) {
            const NavSlot *s = &nav->slot[i];
            if (s->owner != P2E_NONE && s->status == P2E_PATH_PENDING &&
                (nav->searching == P2E_NONE || (int32_t)(s->order - nav->slot[nav->searching].order) < 0))
                nav->searching = i;
        }
        if (nav->searching == P2E_NONE) return;
        nav->start = nav_cell_at(nav, nav->slot[nav->searching].from, 1);
        nav->goal = nav_cell_at(nav, nav->slot[nav->searching].to, 1);
        if (nav->start == P2E_NONE || nav->goal == P2E_NONE) {
            nav_finish(nav, P2E_PATH_NONE);
            return;
        }
        memset(nav->state, 0, (size_t)nav->grid->width * nav->grid->height);
        nav->open_count = 0;
        nav->cost[nav->start] = 0;
        nav->state[nav->start] = NAV_SEEN;
        nav_push(nav, P2E_NAV_OPEN, nav->start, 0);
    }
    limit = w->nav_open_limit < P2E_NAV_OPEN ? w->nav_open_limit : P2E_NAV_OPEN;
    while (expanded < P2E_NAV_EXPANSIONS) {
        uint32_t cell;
        int d;
        if (!nav->open_count) {
            nav_finish(nav, P2E_PATH_NONE);
            break;
        }
        cell = nav_pop(nav);
        expanded++;
        if (nav->state[cell] & NAV_CLOSED) continue; /* an entry a cheaper one replaced */
        nav->state[cell] |= NAV_CLOSED;
        if (cell == nav->goal) {
            nav_trace(nav);
            break;
        }
        for (d = 0; d < 8; d++) {
            uint32_t next, cost;
            if (!(nav->links[cell] & (1u << d))) continue;
            next = (uint32_t)((int)cell + nav_step[d][1] * (int)nav->grid->width + nav_step[d][0]);
            cost = nav->cost[cell] + (d & 1 ? NAV_DIAGONAL : NAV_STRAIGHT);
            if ((nav->state[next] & NAV_CLOSED) || ((nav->state[next] & NAV_SEEN) && cost >= nav->cost[next])) continue;
            nav->cost[next] = cost;
            nav->state[next] = (uint8_t)(NAV_SEEN | d);
            if (!nav_push(nav, limit, next, cost)) {
                nav_finish(nav, P2E_PATH_OPEN_LIMIT);
                w->nav_expanded = expanded;
                return;
            }
        }
    }
    w->nav_expanded = expanded;
}

static NavSlot *nav_slot_of(const P2eWorld *w, uint32_t owner)
{
    uint32_t i;
    if (!w->nav || owner == P2E_NONE) return NULL;
    for (i = 0; i < P2E_NAV_REQUESTS; i++)
        if (w->nav->slot[i].owner == owner) return &w->nav->slot[i];
    return NULL;
}

static int nav_point(const float *p)
{
    int k;
    for (k = 0; p && k < 3; k++) {
        uint32_t bits;
        memcpy(&bits, &p[k], sizeof bits);
        if ((bits & 0x7F800000u) == 0x7F800000u || fabsf(p[k]) > P2E_QUERY_MAX) return 0;
    }
    return p != NULL;
}

P2ePathStatus p2e_path_request(P2eWorld *w, uint32_t owner, const float from[3], const float to[3])
{
    NavSlot *s;
    uint32_t i;
    if (!w->nav || !p2e_enabled(w, owner) || !nav_point(from) || !nav_point(to)) return P2E_PATH_UNAVAILABLE;
    s = nav_slot_of(w, owner);
    if (s && s->status == P2E_PATH_PENDING) return P2E_PATH_BUSY;
    for (i = 0; !s && i < P2E_NAV_REQUESTS; i++) {
        if (w->nav->slot[i].owner != P2E_NONE) continue;
        s = &w->nav->slot[i];
        memset(s, 0, sizeof *s);
        s->owner = owner;
    }
    if (!s) return P2E_PATH_FULL;
    s->status = P2E_PATH_PENDING;
    s->waited = 0;
    s->order = w->nav->next_order++;
    memcpy(s->from, from, sizeof s->from);
    memcpy(s->to, to, sizeof s->to);
    return P2E_PATH_PENDING;
}

P2ePathStatus p2e_path_status(const P2eWorld *w, uint32_t owner)
{
    const NavSlot *s = nav_slot_of(w, owner);
    return s ? (P2ePathStatus)s->status : P2E_PATH_IDLE;
}

uint32_t p2e_path_count(const P2eWorld *w, uint32_t owner)
{
    const NavSlot *s = nav_slot_of(w, owner);
    return s ? s->count : 0u;
}

int p2e_path_waypoint(const P2eWorld *w, uint32_t owner, uint32_t index, float out[3])
{
    const NavSlot *s = nav_slot_of(w, owner);
    const struct P2eNav *nav = w->nav;
    uint32_t cell;
    if (!s || index >= s->count || !out) return 0;
    cell = s->cell[index];
    out[0] = s->end[0];
    out[2] = s->end[1];
    if (index + 1u < s->count) {
        out[0] = nav->grid->origin[0] + ((float)(cell % nav->grid->width) + 0.5f) * nav->grid->cell_size;
        out[2] = nav->grid->origin[1] + ((float)(cell / nav->grid->width) + 0.5f) * nav->grid->cell_size;
    }
    out[1] = (float)nav->floor[cell] * 0.01f;
    return 1;
}

void p2e_path_cancel(P2eWorld *w, uint32_t owner)
{
    const NavSlot *s = nav_slot_of(w, owner);
    if (s) nav_free(w->nav, (uint32_t)(s - w->nav->slot));
}

int p2e_path_follow(P2eWorld *w, uint32_t owner, float speed, float dt)
{
    NavSlot *s = nav_slot_of(w, owner);
    float *position, travel = speed * dt, at[3];
    uint32_t cell;
    if (!s || !s->count || !p2e_enabled(w, owner) || w->entities[owner].parent >= 0) return 0;
    /* A new path starts where it was asked from: do not stray from there. */
    if (s->status == P2E_PATH_PENDING && s->waited) return 0;
    position = w->entities[owner].position;
    if (!s->lifted) {
        cell = nav_cell_at(w->nav, position, 1);
        s->lift = cell == P2E_NONE ? 0.0f : position[1] - (float)w->nav->floor[cell] * 0.01f;
        s->lifted = 1;
    }
    while (s->cursor < s->count && travel >= 0.0f) {
        float dx, dz, length;
        p2e_path_waypoint(w, owner, s->cursor, at);
        dx = at[0] - position[0];
        dz = at[2] - position[2];
        length = sqrtf(dx * dx + dz * dz);
        if (length <= travel) {
            position[0] = at[0];
            position[2] = at[2];
            travel -= length;
            s->cursor++;
            continue;
        }
        position[0] += dx / length * travel;
        position[2] += dz / length * travel;
        break;
    }
    cell = nav_cell_at(w->nav, position, 0);
    if (cell != P2E_NONE) position[1] = (float)w->nav->floor[cell] * 0.01f + s->lift;
    return s->cursor >= s->count;
}

/* --- Presentation --------------------------------------------------------- */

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

/* Whether this world runs the behaviour: everything, only the rules or only
 * the views. */
static int in_role(const P2eWorld *w, const P2eBehaviour *b)
{
    return w->script_roles == P2E_SCRIPTS_ALL || (w->script_roles == P2E_SCRIPTS_VIEW) == (b->view != 0);
}

void p2e_scripts_start(P2eWorld *w)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SCRIPT); i++) {
        P2eScript *s = &w->scripts[i];
        const P2eBehaviour *b = behaviour_of(w, s);
        if (!b || !in_role(w, b) || (s->flags & SCRIPT_STARTED) || !scripted_enabled(w, s->entity)) continue;
        s->flags |= SCRIPT_STARTED;
        if (s->flags & (P2E_SCRIPT_RESTORED | P2E_SCRIPT_RESTORED_HEALTH)) {
            uint8_t state[P2E_SCRIPT_STATE_BYTES];
            uint16_t health[2];
            const uint32_t restored = s->flags;
            memcpy(state, s->state.bytes, sizeof state);
            memcpy(health, w->health + 2u * s->entity, sizeof health);
            memset(s->state.bytes, 0, sizeof state);
            s->flags &= ~(P2E_SCRIPT_RESTORED | P2E_SCRIPT_RESTORED_HEALTH);
            if (b->start) b->start(w, s);
            if (!(s->flags & SCRIPT_STARTED)) continue;
            if (restored & P2E_SCRIPT_RESTORED) memcpy(s->state.bytes, state, sizeof state);
            if (restored & P2E_SCRIPT_RESTORED_HEALTH) memcpy(w->health + 2u * s->entity, health, sizeof health);
        } else if (b->start) b->start(w, s);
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

static int runs(const P2eWorld *w, const P2eScript *s) { return (s->flags & SCRIPT_STARTED) && scripted_enabled(w, s->entity); }

void p2e_scripts_update(P2eWorld *w, float dt)
{
    const uint32_t scripts = p2e_count(w->scene, P2E_SEC_SCRIPT);
    P2eEvent due[P2E_MAX_EVENTS];
    uint32_t i, k, count;
    p2e_scripts_start(w); /* spawned by the player or a trigger */
    for (i = 0; i < P2E_MAX_TIMERS; i++) {
        P2eTimer *t = &w->timers[i];
        if (!t->name) continue;
        /* The timers of unloaded content wait for it: its state stays as it was. */
        if (t->entity < p2e_entity_count(w) && p2e_unloaded(w, t->entity) && !scripted_enabled(w, t->entity)) continue;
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

/* Game data is a resident view over the PAK. Only the counts, slots and stages
 * survive a scene change. Dialogue operations already hold checked indices. */
static uint32_t data_lookup(const void *table, size_t stride, uint32_t count, uint32_t name)
{
    const uint8_t *entry = (const uint8_t *)table;
    uint32_t i;
    for (i = 0; i < count; ++i, entry += stride)
        if (((const P2eDataKey *)entry)->hash == name) return i;
    return P2E_NONE;
}

uint32_t p2e_item_lookup(const P2eWorld *w, uint32_t name)
{
    const P2eData *d = &w->pak->game_data;
    return d->header ? data_lookup(d->items, sizeof *d->items, d->header->items, name) : P2E_NONE;
}

uint32_t p2e_item_count(const P2eWorld *w, uint32_t name)
{
    uint32_t i = p2e_item_lookup(w, name);
    return w->game && i != P2E_NONE ? w->game->inventory[i] : 0;
}

static uint32_t give_item(P2eWorld *w, uint32_t i, uint32_t count)
{
    uint8_t *held = &w->game->inventory[i];
    uint32_t room = (uint32_t)w->pak->game_data.items[i].maximum - *held;
    if (count > room) count = room;
    *held = (uint8_t)(*held + count);
    return count;
}

uint32_t p2e_item_give(P2eWorld *w, uint32_t name, uint32_t count)
{
    uint32_t i = p2e_item_lookup(w, name);
    return w->game && i != P2E_NONE ? give_item(w, i, count) : 0;
}

static uint32_t take_item(P2eWorld *w, uint32_t i, uint32_t count)
{
    uint8_t *held = &w->game->inventory[i];
    uint32_t slot = w->pak->game_data.items[i].slot;
    if (count > *held) count = *held;
    *held = (uint8_t)(*held - count);
    if (!*held && slot && w->game->equipped[slot - 1] == i + 1)
        w->game->equipped[slot - 1] = 0;
    return count;
}

uint32_t p2e_item_take(P2eWorld *w, uint32_t name, uint32_t count)
{
    uint32_t i = p2e_item_lookup(w, name);
    return w->game && i != P2E_NONE ? take_item(w, i, count) : 0;
}

int p2e_equip(P2eWorld *w, uint32_t name)
{
    uint32_t slot, i = p2e_item_lookup(w, name);
    if (!w->game || i == P2E_NONE || !w->game->inventory[i]) return 0;
    slot = w->pak->game_data.items[i].slot;
    if (!slot) return 0;
    w->game->equipped[slot - 1] = (uint8_t)(i + 1);
    return 1;
}

int p2e_equipped(const P2eWorld *w, uint32_t slot, uint32_t *name)
{
    unsigned item;
    if (!w->game || !w->pak->game_data.header || !name || !slot || slot > P2E_SLOT_ACCESSORY) return 0;
    item = w->game->equipped[slot - 1];
    if (!item) return 0;
    *name = w->pak->game_data.items[item - 1].key.hash;
    return 1;
}

/* The index-th held item in authored order, or P2E_NONE. */
static uint32_t held_item(const P2eWorld *w, uint32_t index)
{
    const P2eData *d = &w->pak->game_data;
    uint32_t i;
    if (!d->header || !w->game) return P2E_NONE;
    for (i = 0; i < d->header->items; ++i)
        if (w->game->inventory[i] && index-- == 0) return i;
    return P2E_NONE;
}

int p2e_item_held(const P2eWorld *w, uint32_t index, uint32_t *name)
{
    const uint32_t i = held_item(w, index);
    if (i == P2E_NONE || !name) return 0;
    *name = w->pak->game_data.items[i].key.hash;
    return 1;
}

static uint32_t quest_lookup(const P2eWorld *w, uint32_t name)
{
    const P2eData *d = &w->pak->game_data;
    return d->header ? data_lookup(d->quests, sizeof *d->quests, d->header->quests, name) : P2E_NONE;
}

uint32_t p2e_quest_stage(const P2eWorld *w, uint32_t name)
{
    uint32_t i = quest_lookup(w, name);
    return w->game && i != P2E_NONE ? w->game->stages[i] : P2E_NONE;
}

int p2e_set_quest_stage(P2eWorld *w, uint32_t name, uint32_t stage)
{
    uint32_t i = quest_lookup(w, name);
    if (!w->game || i == P2E_NONE || (stage > w->pak->game_data.quests[i].stages && stage != 255)) return 0;
    w->game->stages[i] = (uint8_t)stage;
    return 1;
}

int p2e_dialogue_open(const P2eWorld *w)
{
    return w->dialogue != 0;
}

static const P2eDataNode *current_node(const P2eWorld *w)
{
    const P2eData *d = &w->pak->game_data;
    return w->dialogue ? &d->nodes[d->dialogues[w->dialogue - 1].first_node + w->dialogue_node] : NULL;
}

static void apply_effects(P2eWorld *w, const P2eDataOperation *effects, unsigned count)
{
    unsigned i;
    for (i = 0; i < count; ++i) {
        const P2eDataOperation *op = &effects[i];
        switch (op->kind) {
        case P2E_GIVE_ITEM: give_item(w, op->target, (uint32_t)op->value); break;
        case P2E_TAKE_ITEM: take_item(w, op->target, (uint32_t)op->value); break;
        case P2E_SET_STAGE: w->game->stages[op->target] = (uint8_t)op->value; break;
        case P2E_SET_VAR: p2e_set_var(w, op->target, op->value); break;
        case P2E_ADD_VAR: {
            int64_t sum = (int64_t)p2e_var(w, op->target) + op->value;
            if (sum > INT32_MAX) sum = INT32_MAX;
            if (sum < INT32_MIN) sum = INT32_MIN;
            p2e_set_var(w, op->target, (int32_t)sum);
            break;
        }
        }
    }
}

int p2e_dialogue_close(P2eWorld *w)
{
    if (!w->dialogue) return 0;
    w->dialogue = 0;
    p2e_send(w, w->dialogue_owner, P2E_EVENT_DIALOGUE_END, 0);
    return 1;
}

static void enter_node(P2eWorld *w, uint16_t next)
{
    const P2eDataNode *node;
    if (next == P2E_DATA_END) {
        p2e_dialogue_close(w);
        return;
    }
    w->dialogue_node = next;
    node = current_node(w);
    apply_effects(w, node->effects, node->effect_count);
}

int p2e_dialogue_start(P2eWorld *w, uint32_t entity, uint32_t name)
{
    const P2eData *d = &w->pak->game_data;
    uint32_t i;
    if (!w->game || w->dialogue || !d->header || !p2e_enabled(w, entity)) return 0;
    i = data_lookup(d->dialogues, sizeof *d->dialogues, d->header->dialogues, name);
    if (i == P2E_NONE) return 0;
    w->dialogue = (uint16_t)(i + 1);
    w->dialogue_owner = entity;
    enter_node(w, 0);
    return 1;
}

static int choice_available(const P2eWorld *w, const P2eDataChoice *choice)
{
    unsigned i;
    for (i = 0; i < choice->condition_count; ++i) {
        const P2eDataOperation *op = &choice->conditions[i];
        int32_t value;
        if (op->kind == P2E_ITEM_AT_LEAST) value = w->game->inventory[op->target];
        else if (op->kind <= P2E_STAGE_AT_LEAST) value = w->game->stages[op->target];
        else value = p2e_var(w, op->target);
        if (op->kind == P2E_STAGE_EQUAL || op->kind == P2E_VAR_EQUAL) {
            if (value != op->value) return 0;
        } else if (value < op->value) {
            return 0;
        }
    }
    return 1;
}

static const P2eDataChoice *available_choice(const P2eWorld *w, const P2eDataNode *node, unsigned index)
{
    unsigned i;
    for (i = 0; i < node->choice_count; ++i) {
        const P2eDataChoice *choice = &node->choices[i];
        if (choice_available(w, choice) && index-- == 0) return choice;
    }
    return NULL;
}

uint32_t p2e_dialogue_choices(const P2eWorld *w)
{
    const P2eDataNode *node = current_node(w);
    uint32_t i, count = 0;
    if (node)
        for (i = 0; i < node->choice_count; ++i)
            count += (uint32_t)choice_available(w, &node->choices[i]);
    return count;
}

int p2e_dialogue_choose(P2eWorld *w, uint32_t index)
{
    const P2eDataNode *node = current_node(w);
    const P2eDataChoice *choice = node ? available_choice(w, node, index) : NULL;
    if (!choice) return 0;
    apply_effects(w, choice->effects, choice->effect_count);
    enter_node(w, choice->next);
    return 1;
}

int p2e_dialogue_advance(P2eWorld *w)
{
    const P2eDataNode *node = current_node(w);
    if (!node || node->choice_count) return 0;
    enter_node(w, node->next);
    return 1;
}

/* Internal text expansion. The held item's count is returned separately so the
 * renderer can use its existing decimal formatter. */
const char *p2e_data_token_string(const P2eWorld *w, char kind, char key, unsigned *count)
{
    const P2eData *d = &w->pak->game_data;
    const P2eDataNode *node;
    unsigned i, index = (unsigned)(key - '1');
    *count = 0;
    if (!d->header || !w->game) return "";
    switch (kind) {
    case 'd':
        node = current_node(w);
        if (!node) return "";
        if (key == 's') return d->strings + node->speaker;
        if (key == 't') return d->strings + node->text;
        {
            const P2eDataChoice *choice = available_choice(w, node, index);
            return choice ? d->strings + choice->text : "";
        }
    case 'j':
        for (i = 0; i < d->header->quests; ++i) {
            unsigned stage = w->game->stages[i];
            if (stage && stage <= d->quests[i].stages && index-- == 0)
                return d->strings + d->quests[i].journal[stage - 1];
        }
        break;
    case 'n':
        i = held_item(w, index);
        if (i != P2E_NONE) {
            *count = w->game->inventory[i];
            return d->strings + d->items[i].title;
        }
        break;
    }
    return "";
}
