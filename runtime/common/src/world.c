#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/actors.h"

#define NO_INSTANCE 0xFFFFu

static const P2eFpsPlayer *fps_of(const P2eWorld *w)
{
    return p2e_count(w->scene, P2E_SEC_FPS_PLAYER) ? (const P2eFpsPlayer *)p2e_section(w->scene, P2E_SEC_FPS_PLAYER) : NULL;
}

/* The arena the scene's skinned instances take. */
static size_t skin_memory(const P2eSceneHeader *s)
{
#if P2E_FEATURE_SKINNING
    const size_t n = s->section[P2E_SEC_SKIN].count;
    return n ? P2E_ROUND_UP(n * sizeof(P2eSkinState)) + P2E_ROUND_UP(s->section[P2E_SEC_MESH].count) +
                   P2E_ROUND_UP(s->section[P2E_SEC_SOCKET].count * sizeof(P2eSocketState))
             : 0;
#else
    (void)s;
    return 0;
#endif
}

static size_t cache_memory(const P2eSceneHeader *s)
{
    const size_t n = s->section[P2E_SEC_ENTITY].count, m = s->section[P2E_SEC_MESH].count,
                 c = s->section[P2E_SEC_CLUSTER].count;
    return P2E_ROUND_UP(n * sizeof(P2eEntity)) + P2E_ROUND_UP(n) + P2E_ROUND_UP(n * sizeof(uint16_t)) +
           2u * P2E_ROUND_UP(m * 4u * sizeof(float)) + P2E_ROUND_UP(m * sizeof(uint16_t)) +
           P2E_ROUND_UP(c * 6u * sizeof(float));
}

size_t p2e_world_memory(const P2ePak *pak, uint32_t scene_entry)
{
    const P2eSceneHeader *s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    const size_t n = s->section[P2E_SEC_ENTITY].count;
    size_t total = P2E_ROUND_UP(n * sizeof(P2eEntity)) + P2E_ROUND_UP(n * sizeof(P2eMat4)) +
                   P2E_ROUND_UP(n * sizeof(float)) + P2E_ROUND_UP(n) + cache_memory(s) + skin_memory(s) +
                   p2e_gameplay_memory(s) + p2e_ui_memory();
#if P2E_FEATURE_SECTORS
    total += p2e_sectors_memory(s);
#endif
#if P2E_FEATURE_PARTICLES
    total += p2e_particles_memory(s);
#endif
#if P2E_FEATURE_VEHICLES
    total += p2e_vehicles_memory(s);
#endif
    return total;
}

size_t p2e_pak_world_memory(const P2ePak *pak)
{
    size_t most = 0;
    uint32_t i;
    for (i = 0; i < pak->header->asset_count; i++) {
        if (pak->entries[i].type == P2E_ASSET_SCENE) {
            const size_t need = p2e_world_memory(pak, i);
            if (need > most) most = need;
        }
    }
    return most;
}

/* Compares bit patterns: cheap, and exact. */
static int same_pose(const P2eEntity *a, const P2eEntity *b)
{
    const uint32_t *x = (const uint32_t *)a, *y = (const uint32_t *)b;
    uint32_t different = 0;
    size_t i;
    for (i = 0; i < sizeof *a / sizeof *x; i++) different |= x[i] ^ y[i];
    return !different;
}

/* Only the rotation of a root entity differs, and its sphere is centred on the
 * axis it turns about: the sphere stays where it was. */
static int sphere_stays(const P2eEntity *now, const P2eEntity *before, const float local[4])
{
    const uint32_t *p = (const uint32_t *)now->position, *q = (const uint32_t *)before->position;
    const uint32_t *s = (const uint32_t *)now->scale, *t = (const uint32_t *)before->scale;
    return now->parent < 0 && before->parent < 0 && local[0] == 0.0f && local[1] == 0.0f && local[2] == 0.0f &&
           !((p[0] ^ q[0]) | (p[1] ^ q[1]) | (p[2] ^ q[2]) | (s[0] ^ t[0]) | (s[1] ^ t[1]) | (s[2] ^ t[2]));
}

/* The instance's bounding sphere under its entity's transform. */
static void place_bounds(P2eWorld *w, uint32_t instance, uint32_t entity)
{
    const float *m = w->matrices[entity].m, *local = w->local_spheres + 4u * instance;
    float *sphere = w->spheres + 4u * instance, scale = 0.0f;
    int k;
    for (k = 0; k < 3; k++) {
        const float squared = m[k * 4] * m[k * 4] + m[k * 4 + 1] * m[k * 4 + 1] + m[k * 4 + 2] * m[k * 4 + 2];
        if (squared > scale) scale = squared;
        sphere[k] = m[k] * local[0] + m[4 + k] * local[1] + m[8 + k] * local[2] + m[12 + k];
    }
    sphere[3] = local[3] * sqrtf(scale);
    if (p2e_count(w->scene, P2E_SEC_CLUSTER)) {
        float *box = w->cluster_boxes + 6u * w->cluster_of[instance];
        for (k = 0; k < 3; k++) {
            if (sphere[k] - sphere[3] < box[k]) box[k] = sphere[k] - sphere[3];
            if (sphere[k] + sphere[3] > box[3 + k]) box[3 + k] = sphere[k] + sphere[3];
        }
    }
}

#if P2E_FEATURE_SKINNING
/* Brings socket `n`'s joint pose up to its skin's state; nonzero if it changed. */
static int update_socket(P2eWorld *w, uint32_t n)
{
    const P2eSocket *record = (const P2eSocket *)p2e_section(w->scene, P2E_SEC_SOCKET) + n;
    P2eSocketState *socket = &w->sockets[n];
    const P2eSkinState *state = &w->skins[socket->record];
    const P2eSkinInstance *skin = (const P2eSkinInstance *)p2e_section(w->scene, P2E_SEC_SKIN) + socket->record;
    if (socket->bind == w->bind_pose && !memcmp(&socket->seen, state, sizeof *state)) return 0;
    socket->seen = *state;
    socket->bind = w->bind_pose;
    p2e_skin_joint(p2e_pak_blob(w->pak, skin->skin), w->bind_pose ? NULL : state, record->joint, socket->pose);
    return 1;
}
#endif

void p2e_update_transforms(P2eWorld *w)
{
    uint32_t i;
#if P2E_FEATURE_SKINNING
    const P2eSocket *sockets = (const P2eSocket *)p2e_section(w->scene, P2E_SEC_SOCKET);
    const uint32_t attached = w->sockets ? p2e_count(w->scene, P2E_SEC_SOCKET) : 0;
    uint32_t next = 0;
#endif
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_ENTITY); i++) { /* parents precede children */
        const P2eEntity *e = &w->entities[i];
        const float *joint = NULL;
        int place, turned = 0;
#if P2E_FEATURE_SKINNING
        if (next < attached && sockets[next].entity == i) { /* sorted by entity */
            turned = update_socket(w, next);
            joint = w->sockets[next++].pose;
        }
#endif
        w->moved[i] = (uint8_t)(turned || !same_pose(e, &w->posed[i]) || (e->parent >= 0 && w->moved[e->parent]));
        if (!w->moved[i]) continue;
        place = w->instance_of[i] != NO_INSTANCE && !p2e_unloaded(w, i) &&
                          !sphere_stays(e, &w->posed[i], w->local_spheres + 4u * w->instance_of[i]);
        w->posed[i] = *e;
        p2e_mat4_from_trs(&w->matrices[i], e->position, e->rotation, e->scale);
        if (joint) { /* the joint's pose goes between the parent and the entity */
            P2eMat4 pose;
            int column;
            p2e_mat4_identity(&pose);
            for (column = 0; column < 4; column++) memcpy(&pose.m[4 * column], &joint[3 * column], 3 * sizeof(float));
            p2e_mat4_mul(&w->matrices[i], &pose, &w->matrices[i]);
        }
        w->visible[i] = (uint8_t)((e->flags & P2E_ENTITY_ENABLED) != 0 && !p2e_unloaded(w, i));
        if (e->parent >= 0) {
            p2e_mat4_mul(&w->matrices[i], &w->matrices[e->parent], &w->matrices[i]);
            w->visible[i] &= w->visible[e->parent];
        }
        if (place) place_bounds(w, w->instance_of[i], i);
    }
}

#if P2E_FEATURE_SKINNING
/* After the instances are indexed: a skinned one is bounded by every pose of
 * its skin. */
static void init_skins(P2eWorld *w, uint8_t *at)
{
    const P2eSkinInstance *records = (const P2eSkinInstance *)p2e_section(w->scene, P2E_SEC_SKIN);
    const uint32_t n = p2e_count(w->scene, P2E_SEC_SKIN);
    uint32_t i;
    if (!n) return;
    w->skins = (struct P2eSkinState *)at;
    w->skin_of = at + P2E_ROUND_UP(n * sizeof(P2eSkinState));
    memset(w->skin_of, 0, p2e_count(w->scene, P2E_SEC_MESH));
    for (i = 0; i < n; i++) {
        const P2eSkinHeader *h = (const P2eSkinHeader *)p2e_pak_blob(w->pak, records[i].skin);
        const uint32_t m = w->instance_of[records[i].entity];
        p2e_skin_start(&w->skins[i], &records[i]);
        w->skin_of[m] = (uint8_t)(i + 1u);
        memcpy(w->local_spheres + 4u * m, h->center, 3 * sizeof(float));
        w->local_spheres[4u * m + 3u] = h->radius;
    }
    if (p2e_count(w->scene, P2E_SEC_SOCKET)) {
        const P2eSocket *sockets = (const P2eSocket *)p2e_section(w->scene, P2E_SEC_SOCKET);
        const P2eEntity *authored = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY);
        uint32_t k;
        w->sockets = (P2eSocketState *)(w->skin_of + P2E_ROUND_UP(p2e_count(w->scene, P2E_SEC_MESH)));
        for (k = 0; k < p2e_count(w->scene, P2E_SEC_SOCKET); k++) {
            memset(&w->sockets[k], 0xFF, sizeof w->sockets[k]); /* nothing seen yet */
            for (i = 0; i < n; i++)
                if (records[i].entity == (uint32_t)authored[sockets[k].entity].parent) w->sockets[k].record = i;
        }
    }
}
#endif

/* A sphere that holds the instance's mesh and every coarser level of it. */
static void local_bounds(const P2eWorld *w, const P2eMeshInstance *mesh, float out[4])
{
    const P2eMeshHeader *h = (const P2eMeshHeader *)p2e_pak_blob(w->pak, mesh->mesh);
    const P2eLod *lod = mesh->lod == P2E_NONE ? NULL : (const P2eLod *)p2e_section(w->scene, P2E_SEC_LOD) + mesh->lod;
    uint32_t i;
    memcpy(out, h->bounds_center, 3 * sizeof(float));
    out[3] = h->bounds_radius;
    for (i = 0; lod && i < P2E_LOD_LEVELS; i++) {
        const P2eMeshHeader *other;
        float d[3], reach;
        int k;
        if (lod->mesh[i] == P2E_NONE) continue;
        other = (const P2eMeshHeader *)p2e_pak_blob(w->pak, lod->mesh[i]);
        for (k = 0; k < 3; k++) d[k] = other->bounds_center[k] - out[k];
        reach = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + other->bounds_radius;
        if (reach > out[3]) out[3] = reach;
    }
    { /* a centre off by rounding only goes into the radius */
        const float off = out[0] * out[0] + out[1] * out[1] + out[2] * out[2];
        if (off <= 1e-8f * out[3] * out[3]) {
            out[3] += sqrtf(off);
            out[0] = out[1] = out[2] = 0.0f;
        }
    }
}

static void init_bounds(P2eWorld *w)
{
    const P2eSceneHeader *s = w->scene;
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)p2e_section(s, P2E_SEC_MESH);
    const P2eCluster *clusters = (const P2eCluster *)p2e_section(s, P2E_SEC_CLUSTER);
    uint32_t c, i;
    memset(w->instance_of, 0xFF, p2e_count(s, P2E_SEC_ENTITY) * sizeof(uint16_t));
    for (c = 0; c < p2e_count(s, P2E_SEC_CLUSTER); c++) {
        float *box = w->cluster_boxes + 6u * c;
        for (i = 0; i < 3; i++) box[i] = 3.0e38f, box[3 + i] = -3.0e38f;
        for (i = clusters[c].first; i < clusters[c].first + clusters[c].count; i++) w->cluster_of[i] = (uint16_t)c;
    }
    for (i = 0; i < p2e_count(s, P2E_SEC_MESH); i++) {
        w->instance_of[meshes[i].entity] = (uint16_t)i;
        if (p2e_unloaded(w, meshes[i].entity)) /* its mesh may not be in memory */
            memset(w->local_spheres + 4u * i, 0, 4u * sizeof(float));
        else
            local_bounds(w, &meshes[i], w->local_spheres + 4u * i);
    }
}

#if P2E_FEATURE_SECTORS
void p2e_sector_bounds(P2eWorld *w, uint32_t sector)
{
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)p2e_section(w->scene, P2E_SEC_MESH);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_MESH); i++) {
        if (w->sectors->of[meshes[i].entity] != sector + 1u) continue;
        if (w->skin_of && w->skin_of[i]) continue; /* bounded by its skin already */
        local_bounds(w, &meshes[i], w->local_spheres + 4u * i);
    }
}
#endif

static void update_camera(P2eWorld *w)
{
    static const float view[2] = {P2E_CANVAS_WIDTH, P2E_CANVAS_HEIGHT};
    const P2eSceneHeader *s = w->scene;
    const int32_t follow = w->follow ? (int32_t)w->follow - 1 : s->camera_follow;
    int k;
    w->camera[0] = w->camera[1] = 0.0f;
    if (follow < 0) return;
    for (k = 0; k < 2; k++) {
        float at = w->matrices[follow].m[12 + k] - view[k] * 0.5f;
        const float lo = s->camera_bounds[k], hi = s->camera_bounds[k + 2];
        if (hi > lo) at = hi - lo <= view[k] ? lo : p2e_clamp(at, lo, hi - view[k]);
        w->camera[k] = floorf(at + 0.5f); /* whole pixels, so tiles do not shimmer */
    }
}

P2eResult p2e_world_init(P2eWorld *w, const P2ePak *pak, uint32_t scene_entry, void *arena, size_t arena_size)
{
    uint8_t *at = (uint8_t *)arena;
    const P2eSceneHeader *s;
    const P2eTrigger *triggers;
    const P2ePlayer *player;
    size_t n;
    uint32_t i;
    if (scene_entry >= pak->header->asset_count || pak->entries[scene_entry].type != P2E_ASSET_SCENE) return P2E_ERR_FORMAT;
    if (!arena || (uintptr_t)arena % P2E_ALIGN) return P2E_ERR_ALIGNMENT;
    {
        uint32_t offset, size;
        p2e_pak_scene_group(pak, scene_entry, &offset, &size);
        if (size && pak->size < (size_t)offset + size && (!pak->group || pak->group_offset != offset)) return P2E_ERR_NOT_LOADED;
    }
    if (arena_size < p2e_world_memory(pak, scene_entry)) return P2E_ERR_MEMORY;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    n = s->section[P2E_SEC_ENTITY].count;
    memset(w, 0, sizeof *w);
    w->pak = pak;
    w->scene = s;
    w->scene_entry = scene_entry;
    w->next_scene = P2E_NONE;
    w->menu_focus = P2E_NONE;
    w->view_camera = P2E_NONE;
    w->player_control = 1u;
    w->previous_buttons = ~0u; /* a button held through a scene change is not a new press */
    w->entities = (P2eEntity *)at;
    at += P2E_ROUND_UP(n * sizeof(P2eEntity));
    w->matrices = (P2eMat4 *)at;
    at += P2E_ROUND_UP(n * sizeof(P2eMat4));
    w->activated = (float *)at;
    at += P2E_ROUND_UP(n * sizeof(float));
    w->visible = at;
    at += P2E_ROUND_UP(n);
    w->posed = (P2eEntity *)at;
    at += P2E_ROUND_UP(n * sizeof(P2eEntity));
    w->moved = at;
    at += P2E_ROUND_UP(n);
    w->instance_of = (uint16_t *)at;
    at += P2E_ROUND_UP(n * sizeof(uint16_t));
    w->local_spheres = (float *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_MESH) * 4u * sizeof(float));
    w->spheres = (float *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_MESH) * 4u * sizeof(float));
    w->cluster_of = (uint16_t *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_MESH) * sizeof(uint16_t));
    w->cluster_boxes = (float *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_CLUSTER) * 6u * sizeof(float));
    p2e_gameplay_init(w, at + skin_memory(s));
    p2e_ui_init(w, at + skin_memory(s) + p2e_gameplay_memory(s));
    memset(w->posed, 0xFF, n * sizeof(P2eEntity)); /* everything is computed once */
#if P2E_FEATURE_SECTORS
    p2e_sectors_init(w, at + skin_memory(s) + p2e_gameplay_memory(s) + p2e_ui_memory()); /* all unloaded */
#endif
#if P2E_FEATURE_PARTICLES
    p2e_particles_init(w, at + skin_memory(s) + p2e_gameplay_memory(s) + p2e_ui_memory()
#if P2E_FEATURE_SECTORS
                              + p2e_sectors_memory(s)
#endif
    );
#endif
#if P2E_FEATURE_VEHICLES
    { /* last in the arena; filled once the transforms are known */
        uint8_t *end = at + skin_memory(s) + p2e_gameplay_memory(s) + p2e_ui_memory();
#if P2E_FEATURE_SECTORS
        end += p2e_sectors_memory(s);
#endif
#if P2E_FEATURE_PARTICLES
        end += p2e_particles_memory(s);
#endif
        w->vehicles = p2e_vehicles_memory(s) ? (struct P2eVehicles *)end : NULL;
    }
#endif
    init_bounds(w);
#if P2E_FEATURE_SKINNING
    init_skins(w, at);
#endif
    for (i = 0; i < n; i++) w->activated[i] = -1.0f;
    w->view_size[0] = P2E_CANVAS_WIDTH;
    w->view_size[1] = P2E_CANVAS_HEIGHT;
    memcpy(w->entities, p2e_section(s, P2E_SEC_ENTITY), n * sizeof(P2eEntity));
    triggers = (const P2eTrigger *)p2e_section(s, P2E_SEC_TRIGGER);
    for (i = 0; i < p2e_count(s, P2E_SEC_TRIGGER); i++)
        if (triggers[i].kind == P2E_TRIGGER_COLLECT) w->collectibles++;
    player = player_of(w);
    if (player) {
        w->player.spawn[0] = w->entities[player->entity].position[0];
        w->player.spawn[1] = w->entities[player->entity].position[1];
    }
    p2e_update_transforms(w);
    if (fps_of(w)) p2e_fps_init(w, fps_of(w), &w->player);
#if P2E_FEATURE_VEHICLES
    if (w->vehicles) p2e_vehicles_init(w, (uint8_t *)w->vehicles);
    if (p2e_count(s, P2E_SEC_CHASE_CAMERA)) {
        p2e_chase_update(w, 1.0f); /* starts where it belongs */
        p2e_update_transforms(w);
    }
#endif
    update_camera(w);
#if P2E_FEATURE_SECTORS
    if (w->sectors) {
        p2e_update_transforms(w); /* the camera where the player was put */
        p2e_sectors_start(w);
    }
#endif
    return P2E_OK;
}

void p2e_quat_mul(float out[4], const float a[4], const float b[4])
{
    float r[4], len;
    int i;
    r[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    r[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    r[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    r[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    len = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    for (i = 0; i < 4; i++) out[i] = r[i] / len;
}

static void rotate_by(float q[4], int axis, float sine, float cosine)
{
    float d[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    d[axis] = sine;
    d[3] = cosine;
    p2e_quat_mul(q, q, d);
}

void p2e_rotate_quat(float q[4], int axis, float angle)
{
    rotate_by(q, axis, sinf(angle * 0.5f), cosf(angle * 0.5f));
}

uint32_t p2e_player(const P2eWorld *w)
{
    const P2ePlayer *p = player_of(w);
    const P2eFpsPlayer *f = fps_of(w);
    return p ? p->entity : f ? f->entity : P2E_NONE;
}

void p2e_hurt_player(P2eWorld *w)
{
    if (player_of(w)) p2e_player2d_respawn(w, player_of(w), &w->player);
    else if (fps_of(w)) p2e_fps_respawn(w, fps_of(w), &w->player);
}

void p2e_checkpoint(P2eWorld *w)
{
    const uint32_t entity = p2e_player(w);
    const float *position;
    if (entity == P2E_NONE) return;
    position = w->entities[entity].position;
    w->player.spawn[0] = position[0];
    w->player.spawn[1] = position[1];
    memcpy(w->player.spawn3, position, sizeof w->player.spawn3);
    w->player.spawn_yaw = w->player.yaw;
}

/* The box of `body`, of the player's size, against the trigger's. */
static int inside_trigger(const P2eWorld *w, const P2eTrigger *t, uint32_t body)
{
    const P2ePlayer *p = player_of(w);
    const P2eFpsPlayer *f = fps_of(w);
    const float *at = w->matrices[t->entity].m + 12;
    if (p) {
        const float *position = w->entities[body].position;
        return fabsf(position[0] - at[0]) < p->half_width + t->half[0] && fabsf(position[1] - at[1]) < p->half_height + t->half[1];
    } else {
        const float *position = w->entities[body].position;
        const float feet = position[1] - f->eye_height;
        return fabsf(position[0] - at[0]) < f->radius + t->half[0] && fabsf(position[2] - at[2]) < f->radius + t->half[2] &&
               feet < at[1] + t->half[1] && feet + f->height > at[1] - t->half[1];
    }
}

int p2e_actor_inside(const P2eWorld *w, uint32_t slot, uint32_t entity)
{
    const P2eTrigger *triggers = (const P2eTrigger *)p2e_section(w->scene, P2E_SEC_TRIGGER);
    const uint32_t body = p2e_actor_entity(w, slot);
    uint32_t i;
    if (body == P2E_NONE || (!player_of(w) && !fps_of(w)) || !p2e_enabled(w, body) || !p2e_enabled(w, entity)) return 0;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_TRIGGER); i++)
        if (triggers[i].entity == entity) return inside_trigger(w, &triggers[i], body);
    return 0;
}

static void update_triggers(P2eWorld *w, uint32_t pressed)
{
    const P2eTrigger *triggers = (const P2eTrigger *)p2e_section(w->scene, P2E_SEC_TRIGGER);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_TRIGGER) && w->next_scene == P2E_NONE && w->pending_scene == P2E_NONE; i++) {
        const P2eTrigger *t = &triggers[i];
        int inside;
        if (!w->visible[t->entity]) continue;
        inside = inside_trigger(w, t, p2e_player(w));
        if (w->clips[t->entity] & P2E_SCRIPTED) p2e_scripts_contact(w, t->entity, inside);
        if (!inside || t->kind == P2E_TRIGGER_SCRIPT || !p2e_enabled(w, t->entity)) continue;
        if ((t->flags & P2E_TRIGGER_USE) && !(pressed & P2E_PAD_SQUARE)) continue;
        if ((t->flags & P2E_TRIGGER_NEEDS_ALL) && w->collected < w->collectibles) continue;
        if (t->kind == P2E_TRIGGER_COLLECT) {
            w->entities[t->entity].flags &= ~P2E_ENTITY_ENABLED;
            w->visible[t->entity] = 0;
            w->collected++;
            p2e_play_sound(w, t->sound);
        } else if (t->kind == P2E_TRIGGER_HAZARD) {
            p2e_play_sound(w, t->sound);
            p2e_hurt_player(w);
        } else if (t->kind == P2E_TRIGGER_SWITCH) {
            if (w->activated[t->target] >= 0.0f) continue; /* once */
            w->activated[t->target] = w->time;
            p2e_play_sound(w, t->sound);
        } else {
            p2e_play_sound(w, t->sound);
            p2e_load_scene(w, t->target);
        }
    }
}

static void update_world(P2eWorld *w, float dt, const P2eInput *input, P2eActorSet *actors)
{
    const P2eSpin *spins = (const P2eSpin *)p2e_section(w->scene, P2E_SEC_SPIN);
    const P2eMover *movers = (const P2eMover *)p2e_section(w->scene, P2E_SEC_MOVER);
    const P2eEntity *authored = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY);
    const P2ePlayer *player = player_of(w);
    const P2eFpsPlayer *fps = fps_of(w);
    const uint32_t pressed = input->buttons & ~w->previous_buttons;
    uint32_t i;
    int axis, active;
    float last[3] = {0.0f, 0.0f, 0.0f}, sine[3] = {0.0f, 0.0f, 0.0f}, cosine[3] = {1.0f, 1.0f, 1.0f};
    w->input = *input;
    ++w->sound_steps; /* sounds are timed in steps, so that no platform reads its device */
    if (w->game && w->game->save_cooldown > 0.0f) w->game->save_cooldown -= dt;
    if (w->next_scene != P2E_NONE) return; /* waiting for the platform to switch */
    if (w->pending_scene != P2E_NONE) { /* fading out: gameplay is frozen */
        w->fade = p2e_clamp(w->fade + dt / w->scene->fade_seconds, 0.0f, 1.0f);
        ++w->switch_steps;
        if (w->fade >= 1.0f) w->next_scene = w->pending_scene;
        w->previous_buttons = input->buttons;
        return;
    }
    if (w->fade > 0.0f) w->fade = p2e_clamp(w->fade - dt / w->scene->fade_seconds, 0.0f, 1.0f);
    w->time += dt;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SPIN); i++) {
        for (axis = 0; axis < 3; axis++) {
            const float speed = spins[i].radians_per_second[axis];
            if (speed == 0.0f) continue;
            if (speed != last[axis]) { /* runs of equal spins share the trigonometry */
                last[axis] = speed;
                sine[axis] = sinf(speed * dt * 0.5f);
                cosine[axis] = cosf(speed * dt * 0.5f);
            }
            rotate_by(w->entities[spins[i].entity].rotation, axis, sine[axis], cosine[axis]);
        }
    }
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_MOVER); i++) {
        const uint32_t e = movers[i].entity;
        float k;
        if (movers[i].flags & P2E_MOVER_TRIGGERED) {
            k = w->activated[e] < 0.0f ? 0.0f : p2e_clamp((w->time - w->activated[e]) / movers[i].period, 0.0f, 1.0f);
        } else {
            float phase = w->time / movers[i].period;
            phase -= floorf(phase);
            k = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;
        }
        for (axis = 0; axis < 3; axis++) w->entities[e].position[axis] = authored[e].position[axis] + movers[i].offset[axis] * k;
    }
    p2e_animate(w, dt);
#if P2E_FEATURE_SKINNING
    p2e_skins_advance(w, dt); /* before the scripts, which may start a clip */
#endif
    p2e_update_transforms(w); /* tile, collider and trigger tests read world positions */
    p2e_scripts_start(w);
    active = w->player_control && ((player && w->visible[player->entity]) || (fps && w->visible[fps->entity]));
    if (active) {
        if (player) p2e_player2d_update(w, player, &w->player, dt, input, pressed);
        else p2e_fps_update(w, fps, &w->player, dt, input, pressed);
    }
    for (i = 1; actors && i < actors->count; i++) {
        const P2eActorSlot *slot = &actors->slots[i];
        if (!p2e_enabled(w, slot->entity)) continue;
        if (player) {
            P2ePlayer other = *player;
            other.entity = slot->entity;
            other.jump_sound = other.hurt_sound = P2E_NONE;
            p2e_player2d_update(w, &other, &actors->others[i - 1u], dt, &slot->input, slot->pressed);
        } else {
            P2eFpsPlayer other = *fps;
            other.entity = slot->entity;
            other.jump_sound = other.hurt_sound = P2E_NONE;
            p2e_fps_update(w, &other, &actors->others[i - 1u], dt, &slot->input, slot->pressed);
        }
    }
    if (active || actors) p2e_update_transforms(w);
    if (active) {
        update_triggers(w, pressed);
        p2e_update_transforms(w); /* a trigger may have moved the player */
    }
    p2e_nav_update(w); /* what scripts asked for in the last step */
    if (p2e_count(w->scene, P2E_SEC_SCRIPT)) {
        p2e_scripts_update(w, dt);
        p2e_update_transforms(w);
    }
#if P2E_FEATURE_VEHICLES
    if (w->vehicles) { /* after the scripts, which may drive */
        p2e_vehicles_update(w, dt);
        p2e_update_transforms(w);
    }
    if (p2e_count(w->scene, P2E_SEC_CHASE_CAMERA)) { /* after what it follows has moved */
        p2e_chase_update(w, dt);
        p2e_update_transforms(w);
    }
#endif
    update_camera(w);
#if P2E_FEATURE_SECTORS
    if (w->sectors) {
        p2e_sectors_update(w);
        p2e_update_transforms(w);
    }
#endif
#if P2E_FEATURE_PARTICLES
    p2e_particles_update(w); /* born where the emitters now are */
#endif
    w->previous_buttons = input->buttons;
}

void p2e_world_update(P2eWorld *w, float dt, const P2eInput *input)
{
    update_world(w, dt, input, NULL);
}

void p2e_world_transforms(P2eWorld *w) { p2e_update_transforms(w); }

void p2e_view_update(P2eWorld *w, float dt)
{
    w->time += dt;
    ++w->sound_steps;
#if P2E_FEATURE_SKINNING
    p2e_skins_advance(w, dt); /* clips are presentation: no snapshot carries them */
#endif
    p2e_update_transforms(w);
    if (p2e_count(w->scene, P2E_SEC_SCRIPT)) {
        p2e_scripts_update(w, dt);
        p2e_update_transforms(w);
    }
#if P2E_FEATURE_VEHICLES
    if (p2e_count(w->scene, P2E_SEC_CHASE_CAMERA)) {
        p2e_chase_update(w, dt); /* presentation: it follows what the snapshot placed */
        p2e_update_transforms(w);
    }
#endif
    update_camera(w);
#if P2E_FEATURE_SECTORS
    if (w->sectors) {
        p2e_sectors_update(w);
        p2e_update_transforms(w);
    }
#endif
#if P2E_FEATURE_PARTICLES
    p2e_particles_update(w); /* presentation: no snapshot carries them */
#endif
}

/* A second controller must not move the level, a trigger, the camera or
 * another scripted/animated object. Check component ownership only at bind. */
static int eligible_secondary(const P2eWorld *w, uint32_t entity)
{
    const P2eSceneHeader *s = w->scene;
    const P2eEntity *e = &w->entities[entity];
    const P2eSprite *sprites = (const P2eSprite *)p2e_section(s, P2E_SEC_SPRITE);
    uint32_t i;
    /* PAK 6 stores one common transform. Only accept canvas-plane poses. */
    if (e->position[2] != 0.0f || e->scale[2] != 1.0f || e->rotation[0] != 0.0f || e->rotation[1] != 0.0f) return 0;
    if (s->camera_follow == (int32_t)entity || (w->clips[entity] & P2E_SCRIPTED)) return 0;
    for (i = entity + 1u; i < p2e_count(s, P2E_SEC_ENTITY); i++)
        if (w->entities[i].parent == (int32_t)entity) return 0;
    for (i = 0; i < p2e_count(s, P2E_SEC_SPRITE); i++)
        if (sprites[i].entity == entity && (sprites[i].flags & P2E_SCREEN_SPACE)) return 0;
#define REJECT_COMPONENT(section, type) \
    for (i = 0; i < p2e_count(s, section); i++) \
        if (((const type *)p2e_section(s, section))[i].entity == entity) return 0
    REJECT_COMPONENT(P2E_SEC_CAMERA, P2eCamera);
    REJECT_COMPONENT(P2E_SEC_MESH, P2eMeshInstance);
    REJECT_COMPONENT(P2E_SEC_COLLIDER, P2eCollider);
    REJECT_COMPONENT(P2E_SEC_MOVER, P2eMover);
    REJECT_COMPONENT(P2E_SEC_ANIMATION, P2eAnimation);
    REJECT_COMPONENT(P2E_SEC_SPIN, P2eSpin);
    REJECT_COMPONENT(P2E_SEC_TILEMAP, P2eTilemap);
    REJECT_COMPONENT(P2E_SEC_TRIGGER, P2eTrigger);
    REJECT_COMPONENT(P2E_SEC_TEXT, P2eText);
#undef REJECT_COMPONENT
    return 1;
}

/* A first-person second actor: a root entity of its own with a trigger box,
 * by which it can be hit, and nothing that would move it or script it. */
static int eligible_first_person(const P2eWorld *w, uint32_t entity)
{
    const P2eSceneHeader *s = w->scene;
    const P2eTrigger *triggers = (const P2eTrigger *)p2e_section(s, P2E_SEC_TRIGGER);
    uint32_t i;
    int boxed = 0;
    if (w->clips[entity] & P2E_SCRIPTED) return 0;
    for (i = 0; i < p2e_count(s, P2E_SEC_TRIGGER); i++) {
        if (triggers[i].entity != entity) continue;
        if (triggers[i].kind != P2E_TRIGGER_SCRIPT) return 0;
        boxed = 1;
    }
#define REJECT_COMPONENT(section, type) \
    for (i = 0; i < p2e_count(s, section); i++) \
        if (((const type *)p2e_section(s, section))[i].entity == entity) return 0
    REJECT_COMPONENT(P2E_SEC_COLLIDER, P2eCollider);
    REJECT_COMPONENT(P2E_SEC_MOVER, P2eMover);
    REJECT_COMPONENT(P2E_SEC_ANIMATION, P2eAnimation);
    REJECT_COMPONENT(P2E_SEC_SPIN, P2eSpin);
#undef REJECT_COMPONENT
    return boxed;
}

P2eResult p2e_actors_bind(P2eActorSet *actors, P2eWorld *w, uint64_t second_id)
{
    const P2ePlayer *player;
    const P2eFpsPlayer *fps;
    uint32_t first, second;
    if (!actors || !w || !w->scene || !w->pak || w->next_scene != P2E_NONE) return P2E_ERR_FORMAT;
    player = player_of(w);
    fps = fps_of(w);
    if (!player && !fps) return P2E_ERR_FORMAT;
    first = p2e_player(w);
    second = p2e_pak_entity_index(w->pak, w->scene_entry, second_id);
    if (second == P2E_NONE || second == first || w->entities[second].parent >= 0 ||
        w->entities[first].parent >= 0 || !p2e_enabled(w, first)) return P2E_ERR_FORMAT;
    if (player ? !p2e_enabled(w, second) || !eligible_secondary(w, second) : !eligible_first_person(w, second))
        return P2E_ERR_FORMAT;

    memset(actors, 0, sizeof *actors);
    actors->world = w;
    actors->scene_id = w->pak->entries[w->scene_entry].asset_id;
    actors->slots[0].entity = first;
    actors->slots[0].entity_id = p2e_pak_entity_id(w->pak, w->scene_entry, first);
    actors->slots[1].entity = second;
    actors->slots[1].entity_id = second_id;
    actors->count = 2;
    if (player) {
        memcpy(actors->others[0].spawn, w->entities[second].position, sizeof actors->others[0].spawn);
    } else {
        P2eFpsPlayer other = *fps;
        other.entity = second;
        w->entities[second].flags |= P2E_ENTITY_ENABLED;
        p2e_update_transforms(w);
        p2e_fps_init(w, &other, &actors->others[0]);
    }
    w->actors = actors;
    /* Normalize the world_init sentinel (~0u) to the logical 16-bit pad.
     * No accepted command can equal the sentinel, so even an immediate
     * restart in the same arena requires a fresh bind. */
    w->previous_buttons &= UINT16_MAX;
    actors->slots[0].input.buttons = w->previous_buttons;
    actors->slots[1].input.buttons = UINT16_MAX;
    return P2E_OK;
}

P2eResult p2e_actors_add(P2eActorSet *actors, P2eWorld *w, uint64_t id)
{
    const P2eFpsPlayer *fps;
    P2eFpsPlayer other;
    uint32_t entity, i;
    if (!actors || !w || actors->world != w || w->actors != actors || !w->scene || !w->pak ||
        w->next_scene != P2E_NONE || actors->tick) return P2E_ERR_FORMAT;
    fps = fps_of(w);
    if (!fps) return P2E_ERR_FORMAT;
    if (actors->count >= P2E_ACTOR_SLOTS) return P2E_ERR_LIMIT;
    entity = p2e_pak_entity_index(w->pak, w->scene_entry, id);
    if (entity == P2E_NONE || w->entities[entity].parent >= 0 || !eligible_first_person(w, entity))
        return P2E_ERR_FORMAT;
    for (i = 0; i < actors->count; i++)
        if (actors->slots[i].entity == entity) return P2E_ERR_FORMAT;
    other = *fps;
    other.entity = entity;
    w->entities[entity].flags |= P2E_ENTITY_ENABLED;
    p2e_update_transforms(w);
    p2e_fps_init(w, &other, &actors->others[actors->count - 1u]);
    actors->slots[actors->count].entity = entity;
    actors->slots[actors->count].entity_id = id;
    actors->slots[actors->count].input.buttons = UINT16_MAX;
    ++actors->count;
    return P2E_OK;
}

static int valid_input(const P2eInput *input)
{
    return input->buttons <= UINT16_MAX &&
           input->left_x >= -1.0f && input->left_x <= 1.0f && input->left_y >= -1.0f && input->left_y <= 1.0f &&
           input->right_x >= -1.0f && input->right_x <= 1.0f && input->right_y >= -1.0f && input->right_y <= 1.0f;
}

P2eResult p2e_actors_step(P2eActorSet *actors, P2eWorld *w, const P2eActorCommand *commands, uint32_t count)
{
    const P2eInput neutral = {0};
    const P2eInput *inputs[P2E_ACTOR_SLOTS] = {NULL};
    uint32_t i;
    if (count > (actors && actors->count ? actors->count : P2E_ACTOR_SLOTS)) return P2E_ERR_LIMIT;
    if (!actors || !w || actors->world != w || !w->scene || !w->pak || (!player_of(w) && !fps_of(w)) ||
        w->next_scene != P2E_NONE || w->previous_buttons != actors->slots[0].input.buttons ||
        actors->scene_id != w->pak->entries[w->scene_entry].asset_id || (count && !commands) ||
        actors->slots[0].entity != p2e_player(w) || actors->count < 2 || actors->count > P2E_ACTOR_SLOTS)
        return P2E_ERR_FORMAT;
    for (i = 1; i < actors->count; i++)
        if (actors->slots[i].entity == p2e_player(w) || actors->slots[i].entity >= p2e_entity_count(w))
            return P2E_ERR_FORMAT;
    for (i = 0; i < count; i++) {
        const P2eActorCommand *cmd = &commands[i];
        if (cmd->tick != actors->tick || cmd->slot >= actors->count || inputs[cmd->slot] ||
            !valid_input(&cmd->input)) return P2E_ERR_FORMAT;
        inputs[cmd->slot] = &cmd->input;
    }
    for (i = 0; i < actors->count; i++) {
        P2eActorSlot *slot = &actors->slots[i];
        const P2eInput *input = inputs[i] ? inputs[i] : &neutral;
        slot->pressed = input->buttons & ~slot->input.buttons;
        slot->input = *input;
    }
    update_world(w, 1.0f / 60.0f, &actors->slots[0].input, actors);
    actors->tick++;
    return P2E_OK;
}
