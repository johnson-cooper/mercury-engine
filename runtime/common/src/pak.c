#include <string.h>
#include "p2e/runtime.h"

const char *p2e_result_string(P2eResult r)
{
    switch (r) {
    case P2E_OK: return "ok";
    case P2E_ERR_ALIGNMENT: return "misaligned data";
    case P2E_ERR_FORMAT: return "invalid or corrupt data";
    case P2E_ERR_VERSION: return "unsupported format version";
    case P2E_ERR_LIMIT: return "runtime capacity exceeded";
    case P2E_ERR_MEMORY: return "out of runtime memory";
    }
    return "unknown error";
}

const void *p2e_pak_blob(const P2ePak *pak, uint32_t entry)
{
    return pak->data + pak->entries[entry].offset;
}

/* True if [offset, offset + count * stride) lies inside `size`, without overflow. */
static int fits(uint32_t offset, uint32_t count, uint32_t stride, uint32_t size)
{
    return offset <= size && (count == 0 || count <= (size - offset) / stride);
}

static int aligned_array(uint32_t offset, uint32_t count, uint32_t stride, uint32_t size)
{
    return (offset % 4u) == 0 && fits(offset, count, stride, size);
}

/* Tests the bit pattern: the EE FPU has no NaN or infinity to compare against. */
static int finite_floats(const float *values, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        uint32_t bits;
        memcpy(&bits, &values[i], sizeof bits);
        if ((bits & 0x7F800000u) == 0x7F800000u) return 0;
    }
    return 1;
}

static int is_pow2(uint32_t v) { return v != 0 && (v & (v - 1u)) == 0; }

static P2eResult check_mesh(const uint8_t *blob, uint32_t size)
{
    const P2eMeshHeader *m = (const P2eMeshHeader *)blob;
    uint32_t offsets[3];
    int i;
    if (size < sizeof *m || m->magic != P2E_MESH_MAGIC) return P2E_ERR_FORMAT;
    if (m->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (m->vertex_count > P2E_MAX_MESH_VERTICES || m->batch_vertex_count > P2E_MAX_BATCH_VERTICES) return P2E_ERR_LIMIT;
    if (m->vertex_count % 3u || !m->batch_vertex_count || m->batch_vertex_count % 3u) return P2E_ERR_FORMAT;
    if (!finite_floats(m->bounds_center, 3) || !finite_floats(&m->bounds_radius, 1)) return P2E_ERR_FORMAT;
    offsets[0] = m->position_offset;
    offsets[1] = m->uv_offset;
    offsets[2] = m->normal_offset;
    for (i = 0; i < 3; i++) {
        if (offsets[i] % P2E_ALIGN || !fits(offsets[i], m->vertex_count, 16u, size)) return P2E_ERR_FORMAT;
        if (!finite_floats((const float *)(blob + offsets[i]), (size_t)m->vertex_count * 4u)) return P2E_ERR_FORMAT;
    }
    return P2E_OK;
}

static P2eResult check_texture(const uint8_t *blob, uint32_t size)
{
    const P2eTextureHeader *t = (const P2eTextureHeader *)blob;
    if (size < sizeof *t || t->magic != P2E_TEXTURE_MAGIC) return P2E_ERR_FORMAT;
    if (t->version != P2E_FORMAT_VERSION || t->psm != P2E_PSMCT32) return P2E_ERR_VERSION;
    if (!is_pow2(t->width) || !is_pow2(t->height)) return P2E_ERR_FORMAT;
    if (t->width > P2E_MAX_TEXTURE_SIZE || t->height > P2E_MAX_TEXTURE_SIZE) return P2E_ERR_LIMIT;
    if (t->pixel_size != t->width * t->height * 4u) return P2E_ERR_FORMAT;
    if (t->pixel_offset % P2E_ALIGN || !fits(t->pixel_offset, t->pixel_size, 1u, size)) return P2E_ERR_FORMAT;
    return P2E_OK;
}

static int is_asset(const P2ePak *pak, uint32_t entry, uint32_t type)
{
    return entry < pak->header->asset_count && pak->entries[entry].type == type;
}

static P2eResult check_scene(const P2ePak *pak, const uint8_t *blob, uint32_t size)
{
    const P2eSceneHeader *s = (const P2eSceneHeader *)blob;
    const P2eEntity *entities;
    const P2eCamera *cameras;
    const P2eMeshInstance *meshes;
    const P2eSprite *sprites;
    const P2eSpin *spins;
    uint32_t i;
    if (size < sizeof *s || s->magic != P2E_SCENE_MAGIC) return P2E_ERR_FORMAT;
    if (s->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (s->entity_count > P2E_MAX_ENTITIES || s->camera_count > P2E_MAX_ENTITIES || s->mesh_count > P2E_MAX_ENTITIES ||
        s->sprite_count > P2E_MAX_ENTITIES || s->spin_count > P2E_MAX_ENTITIES)
        return P2E_ERR_LIMIT;
    if (!aligned_array(s->entity_offset, s->entity_count, sizeof *entities, size) ||
        !aligned_array(s->camera_offset, s->camera_count, sizeof *cameras, size) ||
        !aligned_array(s->mesh_offset, s->mesh_count, sizeof *meshes, size) ||
        !aligned_array(s->sprite_offset, s->sprite_count, sizeof *sprites, size) ||
        !aligned_array(s->spin_offset, s->spin_count, sizeof *spins, size))
        return P2E_ERR_FORMAT;

    entities = (const P2eEntity *)(blob + s->entity_offset);
    for (i = 0; i < s->entity_count; i++) {
        const P2eEntity *e = &entities[i];
        float length;
        if (e->parent < -1 || e->parent >= (int32_t)i) return P2E_ERR_FORMAT;
        if (!finite_floats(e->position, 3) || !finite_floats(e->rotation, 4) || !finite_floats(e->scale, 3)) return P2E_ERR_FORMAT;
        length = e->rotation[0] * e->rotation[0] + e->rotation[1] * e->rotation[1] + e->rotation[2] * e->rotation[2] +
                 e->rotation[3] * e->rotation[3];
        if (!(length > 0.9f && length < 1.1f)) return P2E_ERR_FORMAT; /* not a unit quaternion */
    }
    cameras = (const P2eCamera *)(blob + s->camera_offset);
    for (i = 0; i < s->camera_count; i++) {
        if (!finite_floats(&cameras[i].fov_y, 3)) return P2E_ERR_FORMAT;
        if (cameras[i].entity >= s->entity_count || !(cameras[i].near_z > 0.0f) || !(cameras[i].far_z > cameras[i].near_z) ||
            !(cameras[i].fov_y > 0.0f && cameras[i].fov_y < 3.14f))
            return P2E_ERR_FORMAT;
    }
    meshes = (const P2eMeshInstance *)(blob + s->mesh_offset);
    for (i = 0; i < s->mesh_count; i++) {
        if (meshes[i].entity >= s->entity_count || !is_asset(pak, meshes[i].mesh, P2E_ASSET_MESH) ||
            (meshes[i].texture != P2E_NONE && !is_asset(pak, meshes[i].texture, P2E_ASSET_TEXTURE)))
            return P2E_ERR_FORMAT;
    }
    sprites = (const P2eSprite *)(blob + s->sprite_offset);
    for (i = 0; i < s->sprite_count; i++) {
        if (!finite_floats(sprites[i].center, 2) || !finite_floats(sprites[i].size, 2) || !finite_floats(&sprites[i].rotation, 1) ||
            !finite_floats(sprites[i].uv, 4))
            return P2E_ERR_FORMAT;
        if (sprites[i].entity >= s->entity_count ||
            (sprites[i].texture != P2E_NONE && !is_asset(pak, sprites[i].texture, P2E_ASSET_TEXTURE)))
            return P2E_ERR_FORMAT;
    }
    spins = (const P2eSpin *)(blob + s->spin_offset);
    for (i = 0; i < s->spin_count; i++) {
        if (spins[i].entity >= s->entity_count || !finite_floats(spins[i].radians_per_second, 3)) return P2E_ERR_FORMAT;
    }
    return P2E_OK;
}

P2eResult p2e_pak_open(P2ePak *pak, const void *data, size_t size)
{
    const P2ePakHeader *h = (const P2ePakHeader *)data;
    uint32_t i, total;
    if (!data || (uintptr_t)data % P2E_ALIGN) return P2E_ERR_ALIGNMENT;
    if (size < sizeof *h || h->magic != P2E_PAK_MAGIC) return P2E_ERR_FORMAT;
    if (h->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    total = h->total_size;
    if (total > size || h->asset_count > P2E_MAX_ASSETS) return total > size ? P2E_ERR_FORMAT : P2E_ERR_LIMIT;
    if (h->entry_offset % P2E_ALIGN || !fits(h->entry_offset, h->asset_count, sizeof(P2ePakEntry), total)) return P2E_ERR_FORMAT;

    pak->data = (const uint8_t *)data;
    pak->header = h;
    pak->entries = (const P2ePakEntry *)(pak->data + h->entry_offset);

    for (i = 0; i < h->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        if (e->offset % P2E_ALIGN || !fits(e->offset, e->size, 1u, total)) return P2E_ERR_FORMAT;
    }
    /* Assets before scenes, so scene references point at validated blobs. */
    for (i = 0; i < h->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        P2eResult r = P2E_OK;
        if (e->type == P2E_ASSET_MESH) r = check_mesh(pak->data + e->offset, e->size);
        else if (e->type == P2E_ASSET_TEXTURE) r = check_texture(pak->data + e->offset, e->size);
        else if (e->type != P2E_ASSET_SCENE) r = P2E_ERR_FORMAT;
        if (r != P2E_OK) return r;
    }
    for (i = 0; i < h->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        if (e->type == P2E_ASSET_SCENE) {
            P2eResult r = check_scene(pak, pak->data + e->offset, e->size);
            if (r != P2E_OK) return r;
        }
    }
    if (!is_asset(pak, h->startup_scene, P2E_ASSET_SCENE)) return P2E_ERR_FORMAT;
    return P2E_OK;
}
