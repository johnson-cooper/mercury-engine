#include <string.h>
#include "internal.h"
#include "p2e/query.h"
#include "p2e/utf8.h"

const char *p2e_result_string(P2eResult r)
{
    switch (r) {
    case P2E_OK: return "ok";
    case P2E_ERR_ALIGNMENT: return "misaligned data";
    case P2E_ERR_FORMAT: return "invalid or corrupt data";
    case P2E_ERR_VERSION: return "unsupported format version";
    case P2E_ERR_LIMIT: return "runtime capacity exceeded";
    case P2E_ERR_MEMORY: return "out of runtime memory";
    case P2E_ERR_NOT_LOADED: return "scene data is not loaded";
    }
    return "unknown error";
}

const void *p2e_pak_blob(const P2ePak *pak, uint32_t entry)
{
    const P2ePakEntry *e = &pak->entries[entry];
    if (e->offset <= pak->size && e->size <= pak->size - e->offset) return pak->data + e->offset;
    if (e->offset >= pak->group_offset && e->offset - pak->group_offset < pak->group_size &&
        e->size <= pak->group_size - (e->offset - pak->group_offset))
        return pak->group + (e->offset - pak->group_offset);
#if P2E_FEATURE_SECTORS
    {
        uint32_t k;
        for (k = 0; k < P2E_MAX_SECTOR_SLOTS; k++)
            if (pak->sector[k].data && e->offset >= pak->sector[k].offset &&
                e->offset - pak->sector[k].offset < pak->sector[k].size &&
                e->size <= pak->sector[k].size - (e->offset - pak->sector[k].offset))
                return pak->sector[k].data + (e->offset - pak->sector[k].offset);
    }
#endif
    return NULL;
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

/* Finite and inside [lo, hi]. */
static int in_range(float value, float lo, float hi)
{
    return finite_floats(&value, 1) && value >= lo && value <= hi;
}

static int is_pow2(uint32_t v) { return v != 0 && (v & (v - 1u)) == 0; }

static P2eResult check_mesh_layout(const uint8_t *blob, uint32_t size)
{
    const P2eMeshHeader *m = (const P2eMeshHeader *)blob;
    uint32_t offsets[3], batches;
    int i;
    if (size < sizeof *m || m->magic != P2E_MESH_MAGIC) return P2E_ERR_FORMAT;
    if (m->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (m->vertex_count > P2E_MAX_MESH_VERTICES || m->batch_vertex_count > P2E_MAX_BATCH_VERTICES) return P2E_ERR_LIMIT;
    /* Whole triangles, and every batch of every stream (colours too) starts on a quadword. */
    if (m->vertex_count % 3u || !m->batch_vertex_count || m->batch_vertex_count % 12u) return P2E_ERR_FORMAT;
    if (!finite_floats(m->bounds_center, 3) || !finite_floats(&m->bounds_radius, 1)) return P2E_ERR_FORMAT;
    offsets[0] = m->position_offset;
    offsets[1] = m->uv_offset;
    offsets[2] = m->normal_offset;
    for (i = 0; i < 3; i++) {
        if (offsets[i] % P2E_ALIGN || !fits(offsets[i], m->vertex_count, 16u, size)) return P2E_ERR_FORMAT;
    }
    if (m->color_offset && (m->color_offset % P2E_ALIGN || !fits(m->color_offset, m->vertex_count, 4u, size))) return P2E_ERR_FORMAT;
    batches = (m->vertex_count + m->batch_vertex_count - 1u) / m->batch_vertex_count;
    if (m->batch_bounds_offset % P2E_ALIGN || !fits(m->batch_bounds_offset, batches, 16u, size) ||
        !finite_floats((const float *)(blob + m->batch_bounds_offset), (size_t)batches * 4u))
        return P2E_ERR_FORMAT;
    return P2E_OK;
}

/* Vertices [first, first + count) of a mesh whose layout has passed. */
static int finite_vertices(const uint8_t *blob, uint32_t first, uint32_t count)
{
    const P2eMeshHeader *m = (const P2eMeshHeader *)blob;
    const uint32_t offsets[3] = {m->position_offset, m->uv_offset, m->normal_offset};
    int i;
    for (i = 0; i < 3; i++)
        if (!finite_floats((const float *)(blob + offsets[i]) + 4u * first, (size_t)count * 4u)) return 0;
    return 1;
}

static P2eResult check_mesh(const uint8_t *blob, uint32_t size)
{
    const P2eResult r = check_mesh_layout(blob, size);
    if (r != P2E_OK) return r;
    return finite_vertices(blob, 0, ((const P2eMeshHeader *)blob)->vertex_count) ? P2E_OK : P2E_ERR_FORMAT;
}

static P2eResult check_collision(const uint8_t *blob, uint32_t size)
{
    const P2eCollisionHeader *c = (const P2eCollisionHeader *)blob;
    const uint32_t *cells;
    const uint16_t *indices;
    uint32_t i, n;
    if (size < sizeof *c || c->magic != P2E_COLLISION_MAGIC) return P2E_ERR_FORMAT;
    if (c->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (c->triangle_count > P2E_MAX_COLLISION_TRIANGLES || !c->columns || !c->rows || c->columns > P2E_MAX_COLLISION_GRID ||
        c->rows > P2E_MAX_COLLISION_GRID || c->index_count > P2E_MAX_COLLISION_INDICES)
        return P2E_ERR_LIMIT;
    n = c->columns * c->rows;
    if (!in_range(c->cell_size, 0.25f, 1000.0f) || !finite_floats(c->origin, 2)) return P2E_ERR_FORMAT;
    if (!aligned_array(c->triangle_offset, c->triangle_count, 36u, size) || !aligned_array(c->cell_offset, n + 1u, 4u, size) ||
        !aligned_array(c->index_offset, c->index_count, 2u, size))
        return P2E_ERR_FORMAT;
    if (!finite_floats((const float *)(blob + c->triangle_offset), (size_t)c->triangle_count * 9u)) return P2E_ERR_FORMAT;
    cells = (const uint32_t *)(blob + c->cell_offset);
    if (cells[0] != 0 || cells[n] != c->index_count) return P2E_ERR_FORMAT;
    for (i = 0; i < n; i++)
        if (cells[i] > cells[i + 1u]) return P2E_ERR_FORMAT;
    indices = (const uint16_t *)(blob + c->index_offset);
    for (i = 0; i < c->index_count; i++)
        if (indices[i] >= c->triangle_count) return P2E_ERR_FORMAT;
    return P2E_OK;
}

static P2eResult check_texture(const uint8_t *blob, uint32_t size)
{
    const P2eTextureHeader *t = (const P2eTextureHeader *)blob;
    if (size < sizeof *t || t->magic != P2E_TEXTURE_MAGIC) return P2E_ERR_FORMAT;
    if (t->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (t->psm != P2E_PSMCT32 && t->psm != P2E_PSMT8 && t->psm != P2E_PSMT4) return P2E_ERR_VERSION;
    if (!is_pow2(t->width) || !is_pow2(t->height)) return P2E_ERR_FORMAT;
    if (t->width > P2E_MAX_TEXTURE_SIZE || t->height > P2E_MAX_TEXTURE_SIZE) return P2E_ERR_LIMIT;
    if (t->psm == P2E_PSMCT32) {
        if (t->pixel_size != t->width * t->height * 4u || t->clut_offset) return P2E_ERR_FORMAT;
    } else {
        if (t->width < P2E_MIN_INDEXED_SIZE || t->height < P2E_MIN_INDEXED_SIZE) return P2E_ERR_FORMAT;
        if (t->pixel_size != t->width * t->height / (t->psm == P2E_PSMT8 ? 1u : 2u)) return P2E_ERR_FORMAT;
        if (t->clut_offset % P2E_ALIGN || !fits(t->clut_offset, P2E_CLUT_ENTRIES(t->psm), 4u, size)) return P2E_ERR_FORMAT;
    }
    if (t->pixel_offset % P2E_ALIGN || !fits(t->pixel_offset, t->pixel_size, 1u, size)) return P2E_ERR_FORMAT;
    return P2E_OK;
}

void p2e_texture_rgba(const void *blob, uint8_t *rgba)
{
    const P2eTextureHeader *t = (const P2eTextureHeader *)blob;
    const uint8_t *pixels = (const uint8_t *)blob + t->pixel_offset;
    const uint8_t *clut = (const uint8_t *)blob + t->clut_offset;
    uint32_t i, count = t->width * t->height;
    if (t->psm == P2E_PSMCT32) {
        memcpy(rgba, pixels, (size_t)count * 4u);
        return;
    }
    for (i = 0; i < count; i++) {
        const uint32_t index = t->psm == P2E_PSMT8 ? pixels[i] : (pixels[i / 2u] >> (i % 2u * 4u)) & 15u;
        memcpy(rgba + i * 4u, clut + index * 4u, 4u);
    }
}

static P2eResult check_tilemap(const uint8_t *blob, uint32_t size)
{
    const P2eTilemapHeader *t = (const P2eTilemapHeader *)blob;
    const uint16_t *cells;
    uint32_t i, count;
    if (size < sizeof *t || t->magic != P2E_TILEMAP_MAGIC) return P2E_ERR_FORMAT;
    if (t->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (!t->width || !t->height || t->width > P2E_MAX_TILEMAP_SIDE || t->height > P2E_MAX_TILEMAP_SIDE) return P2E_ERR_LIMIT;
    if (t->tile_width < 8u || t->tile_width > 128u || t->tile_height < 8u || t->tile_height > 128u) return P2E_ERR_FORMAT;
    if (!t->columns || !t->rows || t->columns > 64u || t->rows > 64u) return P2E_ERR_FORMAT;
    if (!t->tile_count || t->tile_count > P2E_MAX_TILES || t->tile_count > t->columns * t->rows) return P2E_ERR_FORMAT;
    count = t->width * t->height;
    if (t->cell_offset % 2u || !fits(t->cell_offset, count, 2u, size) || !fits(t->flag_offset, t->tile_count, 1u, size))
        return P2E_ERR_FORMAT;
    cells = (const uint16_t *)(blob + t->cell_offset);
    for (i = 0; i < count; i++)
        if (cells[i] > t->tile_count) return P2E_ERR_FORMAT;
    return P2E_OK;
}

static P2eResult check_sound(const uint8_t *blob, uint32_t size, const P2ePakHeader *pak)
{
    const P2eSoundHeader *s = (const P2eSoundHeader *)blob;
    if (size < sizeof *s || s->magic != P2E_SOUND_MAGIC) return P2E_ERR_FORMAT;
    if (s->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (s->sample_rate < 4000u || s->sample_rate > 48000u || s->loop > 1u) return P2E_ERR_FORMAT;
    if (!s->data_size || s->data_size % 16u) return P2E_ERR_FORMAT;
    if (s->stream_offset) {
        if (!(pak->required_modules & P2E_MODULE_MUSIC_STREAM) || size != sizeof *s ||
            s->data_offset || s->stream_offset % P2E_STREAM_ALIGN || s->stream_offset < pak->resident_size ||
            !fits(s->stream_offset, s->data_size, 1u, pak->total_size))
            return P2E_ERR_FORMAT;
        return P2E_OK;
    }
    if (s->data_offset % P2E_ALIGN || !fits(s->data_offset, s->data_size, 1u, size)) return P2E_ERR_FORMAT;
    if (s->data_size > P2E_SPU_SAMPLE_BYTES) return P2E_ERR_LIMIT;
    return P2E_OK;
}

static int is_asset(const P2ePak *pak, uint32_t entry, uint32_t type)
{
    return entry < pak->header->asset_count && pak->entries[entry].type == type;
}

uint64_t p2e_pak_entity_id(const P2ePak *pak, uint32_t scene_entry, uint32_t index)
{
    const P2eSceneHeader *s;
    if (!is_asset(pak, scene_entry, P2E_ASSET_SCENE)) return 0;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    if (index >= p2e_count(s, P2E_SEC_ENTITY_ID)) return 0;
    return ((const uint64_t *)p2e_section(s, P2E_SEC_ENTITY_ID))[index];
}

uint32_t p2e_pak_entity_index(const P2ePak *pak, uint32_t scene_entry, uint64_t id)
{
    const P2eSceneHeader *s;
    const uint64_t *ids;
    const uint16_t *order;
    uint32_t lo = 0, hi;
    if (!id || !is_asset(pak, scene_entry, P2E_ASSET_SCENE)) return P2E_NONE;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    ids = (const uint64_t *)p2e_section(s, P2E_SEC_ENTITY_ID);
    order = (const uint16_t *)p2e_section(s, P2E_SEC_ENTITY_ORDER);
    hi = p2e_count(s, P2E_SEC_ENTITY_ORDER);
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u, index = order[mid];
        if (ids[index] == id) return index;
        if (ids[index] < id) lo = mid + 1u;
        else hi = mid;
    }
    return P2E_NONE;
}

static int optional_asset(const P2ePak *pak, uint32_t entry, uint32_t type)
{
    return entry == P2E_NONE || is_asset(pak, entry, type);
}

/* A scene may use what is resident and what is in its own group. */
static int available(const P2ePak *pak, const P2eSceneHeader *s, uint32_t entry)
{
    const P2ePakEntry *e = &pak->entries[entry];
    if (e->offset + e->size <= pak->header->resident_size) return 1;
    return e->offset >= s->group_offset && e->offset - s->group_offset <= s->group_size &&
           e->size <= s->group_size - (e->offset - s->group_offset);
}

static int scene_asset(const P2ePak *pak, const P2eSceneHeader *s, uint32_t entry, uint32_t type)
{
    return is_asset(pak, entry, type) && available(pak, s, entry);
}

/* True if the asset is in the group of sector `sector` (from 1) of the scene. */
static int in_sector(const P2ePak *pak, const P2eSceneHeader *s, uint32_t sector, uint32_t entry)
{
#if P2E_FEATURE_SECTORS
    if (sector) {
        const P2eSector *r = (const P2eSector *)p2e_section(s, P2E_SEC_SECTOR) + sector - 1u;
        const P2ePakEntry *e = &pak->entries[entry];
        return e->offset >= r->group_offset && e->offset - r->group_offset < r->group_size &&
               e->size <= r->group_size - (e->offset - r->group_offset);
    }
#endif
    (void)pak, (void)s, (void)sector, (void)entry;
    return 0;
}

/* What an entity of sector `sector` (0: none) may draw with: what the scene
 * has, or its own sector's. */
static int owned_asset(const P2ePak *pak, const P2eSceneHeader *s, uint32_t entry, uint32_t type, uint32_t sector)
{
    return is_asset(pak, entry, type) && (available(pak, s, entry) || in_sector(pak, s, sector, entry));
}

static int optional_owned_asset(const P2ePak *pak, const P2eSceneHeader *s, uint32_t entry, uint32_t type,
                                uint32_t sector)
{
    return entry == P2E_NONE || owned_asset(pak, s, entry, type, sector);
}

static int optional_scene_asset(const P2ePak *pak, const P2eSceneHeader *s, uint32_t entry, uint32_t type)
{
    return entry == P2E_NONE || scene_asset(pak, s, entry, type);
}

/* The font and atlas travel together. If the group is not loaded yet,
 * its contents are checked by p2e_pak_load_group before world setup. */
static P2eResult check_font(const P2ePak *pak, const P2ePakEntry *entry, const uint8_t *blob,
                            const P2eSceneHeader *scene)
{
    const P2eFontHeader *font = (const P2eFontHeader *)blob;
    const P2eTextureHeader *atlas;
    const P2eGlyph *glyphs;
    uint32_t i;
    int replacement = 0;
    if (entry->size < sizeof *font || font->magic != P2E_FONT_MAGIC || !font->glyph_count ||
        font->glyph_count > P2E_MAX_GLYPHS || !font->line_height || font->reserved ||
        entry->size != sizeof *font + font->glyph_count * sizeof(P2eGlyph) ||
        !is_asset(pak, font->atlas, P2E_ASSET_TEXTURE))
        return P2E_ERR_FORMAT;
    if ((entry->offset < pak->header->resident_size) !=
        (pak->entries[font->atlas].offset < pak->header->resident_size) ||
        (scene && !available(pak, scene, font->atlas)))
        return P2E_ERR_FORMAT;
    atlas = (const P2eTextureHeader *)p2e_pak_blob(pak, font->atlas);
    if (!atlas || check_texture((const uint8_t *)atlas, pak->entries[font->atlas].size) != P2E_OK ||
        atlas->psm == P2E_PSMCT32 || atlas->width > P2E_MAX_ATLAS_SIDE || atlas->height > P2E_MAX_ATLAS_SIDE)
        return P2E_ERR_FORMAT;
    glyphs = (const P2eGlyph *)(font + 1);
    for (i = 0; i < font->glyph_count; ++i) {
        const P2eGlyph *g = &glyphs[i];
        if (!p2e_unicode_scalar(g->codepoint) || (i && glyphs[i - 1].codepoint >= g->codepoint) ||
            !g->advance || g->reserved[0] || g->reserved[1] || g->reserved[2] ||
            g->x + (uint32_t)g->width > atlas->width || g->y + (uint32_t)g->height > atlas->height)
            return P2E_ERR_FORMAT;
        replacement |= g->codepoint == '?';
    }
    return replacement ? P2E_OK : P2E_ERR_FORMAT;
}

/* The grid at `offset` in a scene blob, its header already known to fit. */
static P2eResult check_nav(const uint8_t *blob, uint32_t size, uint32_t offset)
{
    static const int step[8][2] = P2E_NAV_STEP;
    const P2eNavGrid *g = (const P2eNavGrid *)(blob + offset);
    const int16_t *heights;
    const uint8_t *masks;
    uint32_t cells, i;
    int d;
    if (!g->width || !g->height || g->width > P2E_NAV_MAX_SIDE || g->height > P2E_NAV_MAX_SIDE) return P2E_ERR_LIMIT;
    if (!in_range(g->cell_size, P2E_NAV_MIN_CELL, P2E_NAV_MAX_CELL) ||
        !in_range(g->origin[0], -P2E_QUERY_MAX, P2E_QUERY_MAX) || !in_range(g->origin[1], -P2E_QUERY_MAX, P2E_QUERY_MAX))
        return P2E_ERR_FORMAT;
    cells = (uint32_t)g->width * g->height;
    if (!fits(offset + (uint32_t)sizeof *g, cells, 3u, size)) return P2E_ERR_FORMAT;
    heights = (const int16_t *)(g + 1);
    masks = (const uint8_t *)(heights + cells);
    for (i = 0; i < cells; i++) {
        const int x = (int)(i % g->width), z = (int)(i / g->width);
        if (heights[i] == P2E_NAV_BLOCKED) {
            if (masks[i]) return P2E_ERR_FORMAT;
            continue;
        }
        for (d = 0; d < 8; d++) {
            const int nx = x + step[d][0], nz = z + step[d][1];
            if (!(masks[i] & (1u << d))) continue;
            if (nx < 0 || nz < 0 || nx >= g->width || nz >= g->height ||
                heights[(uint32_t)nz * g->width + (uint32_t)nx] == P2E_NAV_BLOCKED)
                return P2E_ERR_FORMAT;
        }
    }
    return P2E_OK;
}

#if P2E_FEATURE_SKINNING
static P2eResult check_skin(const uint8_t *blob, uint32_t size)
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)blob;
    const P2eSkinJoint *joints;
    const P2eSkinVertex *vertices;
    const P2eSkinClip *clips;
    const int16_t *rotations;
    uint32_t offsets[5], strides[5], counts[5], i, k, frames = 0, poses;
    if (size < sizeof *h || h->magic != P2E_SKIN_MAGIC) return P2E_ERR_FORMAT;
    if (h->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (h->joint_count > P2E_MAX_JOINTS || h->vertex_count > P2E_MAX_SKINNED_VERTICES || h->clip_count > P2E_MAX_SKIN_CLIPS ||
        h->frame_count > P2E_MAX_SKIN_FRAMES)
        return P2E_ERR_LIMIT;
    if (!h->joint_count || !h->vertex_count || h->vertex_count % 3u || h->reserved || !finite_floats(h->center, 4) ||
        h->radius < 0.0f)
        return P2E_ERR_FORMAT;
    poses = h->frame_count * h->joint_count;
    offsets[0] = h->joint_offset, counts[0] = h->joint_count, strides[0] = sizeof(P2eSkinJoint);
    offsets[1] = h->vertex_offset, counts[1] = h->vertex_count, strides[1] = sizeof(P2eSkinVertex);
    offsets[2] = h->clip_offset, counts[2] = h->clip_count, strides[2] = sizeof(P2eSkinClip);
    offsets[3] = h->rotation_offset, counts[3] = poses, strides[3] = 4u * sizeof(int16_t);
    offsets[4] = h->translation_offset, counts[4] = poses, strides[4] = 3u * sizeof(float);
    for (i = 0; i < 5; i++)
        if (offsets[i] % P2E_ALIGN || !fits(offsets[i], counts[i], strides[i], size)) return P2E_ERR_FORMAT;
    joints = (const P2eSkinJoint *)(blob + h->joint_offset);
    for (i = 0; i < h->joint_count; i++) { /* parents come first */
        if (joints[i].parent < -1 || joints[i].parent >= (int32_t)i || joints[i].reserved[0] || joints[i].reserved[1] ||
            joints[i].reserved[2] || !finite_floats(joints[i].inverse_bind, 12))
            return P2E_ERR_FORMAT;
    }
    vertices = (const P2eSkinVertex *)(blob + h->vertex_offset);
    for (i = 0; i < h->vertex_count; i++) {
        if (vertices[i].joint[0] >= h->joint_count || vertices[i].joint[1] >= h->joint_count ||
            (uint32_t)vertices[i].weight[0] + vertices[i].weight[1] != 255u)
            return P2E_ERR_FORMAT;
    }
    clips = (const P2eSkinClip *)(blob + h->clip_offset);
    for (i = 0; i < h->clip_count; i++) {
        if (!clips[i].frame_count || clips[i].reserved || clips[i].first_frame != frames ||
            clips[i].frame_count > h->frame_count - frames)
            return P2E_ERR_FORMAT;
        frames += clips[i].frame_count;
        for (k = 0; k < i; k++)
            if (clips[k].name == clips[i].name) return P2E_ERR_FORMAT;
    }
    if (frames != h->frame_count) return P2E_ERR_FORMAT;
    rotations = (const int16_t *)(blob + h->rotation_offset);
    for (i = 0; i < poses; i++) {
        float squared = 0.0f;
        for (k = 0; k < 4; k++) {
            const float v = (float)rotations[4u * i + k] * (1.0f / 32767.0f);
            squared += v * v;
        }
        if (!(squared > 0.9f && squared < 1.1f)) return P2E_ERR_FORMAT; /* not a unit quaternion */
    }
    return finite_floats((const float *)(blob + h->translation_offset), (size_t)poses * 3u) ? P2E_OK : P2E_ERR_FORMAT;
}
#endif

#if P2E_FEATURE_SKINNING
/* What ties a scene's skinned entities to their skins and meshes. A blob of a
 * group that is not loaded yet is checked when it is. */
static P2eResult check_skinned(const P2ePak *pak, const uint8_t *blob)
{
    const P2eSceneHeader *s = (const P2eSceneHeader *)blob;
    const P2eSkinInstance *skins = (const P2eSkinInstance *)p2e_section(s, P2E_SEC_SKIN);
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)p2e_section(s, P2E_SEC_MESH);
    uint32_t i, k, vertices = 0;
    for (i = 0; i < p2e_count(s, P2E_SEC_SKIN); i++) {
        const P2eSkinHeader *skin = (const P2eSkinHeader *)p2e_pak_blob(pak, skins[i].skin);
        const P2eMeshHeader *mesh;
        for (k = 0; k < p2e_count(s, P2E_SEC_MESH); k++)
            if (meshes[k].entity == skins[i].entity) break;
        if (k == p2e_count(s, P2E_SEC_MESH)) return P2E_ERR_FORMAT;
        if (meshes[k].lod != P2E_NONE) { /* a cull distance, but no other levels */
            const P2eLod *lod = (const P2eLod *)p2e_section(s, P2E_SEC_LOD) + meshes[k].lod;
            if (lod->mesh[0] != P2E_NONE) return P2E_ERR_FORMAT;
        }
        mesh = (const P2eMeshHeader *)p2e_pak_blob(pak, meshes[k].mesh);
        if (!skin) continue;
        /* Every skin counts: a mesh that is not in memory yet still will be. */
        vertices += skin->vertex_count;
        if (vertices > P2E_MAX_SKINNED_VERTICES) return P2E_ERR_LIMIT;
        if ((mesh && mesh->vertex_count != skin->vertex_count) || (skins[i].clip && skins[i].clip >= skin->clip_count))
            return P2E_ERR_FORMAT;
        {
            const P2eSkinEvent *events = (const P2eSkinEvent *)p2e_section(s, P2E_SEC_SKIN_EVENT) + skins[i].first_event;
            const P2eSkinClip *clips = (const P2eSkinClip *)((const uint8_t *)skin + skin->clip_offset);
            const P2eSocket *sockets = (const P2eSocket *)p2e_section(s, P2E_SEC_SOCKET);
            const P2eEntity *placed = (const P2eEntity *)p2e_section(s, P2E_SEC_ENTITY);
            for (k = 0; k < skins[i].event_count; k++)
                if (events[k].clip >= skin->clip_count ||
                    events[k].time > (float)(clips[events[k].clip].frame_count - 1u) / P2E_SKIN_RATE + 0.0001f)
                    return P2E_ERR_FORMAT;
            for (k = 0; k < p2e_count(s, P2E_SEC_SOCKET); k++)
                if ((uint32_t)placed[sockets[k].entity].parent == skins[i].entity && sockets[k].joint >= skin->joint_count)
                    return P2E_ERR_FORMAT;
        }
    }
    return P2E_OK;
}
#endif

#if P2E_FEATURE_SECTORS
/* The sector records of a scene whose entities have been checked. `of` gets
 * 1 + the sector each entity belongs to, or 0. Whether the slots fit the
 * console's memory is for the platform to say: a PAK too large for it still
 * opens on a computer, as with scene groups. */
static P2eResult check_sectors(const P2ePak *pak, const P2eSceneHeader *s, uint8_t *of)
{
    const P2eEntity *entities = (const P2eEntity *)p2e_section(s, P2E_SEC_ENTITY);
    const P2eSector *sectors = (const P2eSector *)p2e_section(s, P2E_SEC_SECTOR);
    const uint32_t n = p2e_count(s, P2E_SEC_SECTOR), count = p2e_count(s, P2E_SEC_ENTITY);
    const uint32_t resident = pak->header->resident_size, total = pak->header->total_size;
    uint32_t i, k;
    if (!n) return s->sector_slots ? P2E_ERR_FORMAT : P2E_OK;
    if (n > P2E_MAX_SECTORS) return P2E_ERR_LIMIT;
    if (!(pak->header->required_modules & P2E_MODULE_SECTORS) || !s->sector_slots ||
        s->sector_slots > P2E_MAX_SECTOR_SLOTS || !p2e_count(s, P2E_SEC_CAMERA) || p2e_count(s, P2E_SEC_PLAYER))
        return P2E_ERR_FORMAT;
    for (k = 0; k < n; k++) {
        const P2eSector *r = &sectors[k];
        if (r->entity >= count || of[r->entity] || !in_range(r->margin, 0.0f, P2E_MAX_SECTOR_EXTENT))
            return P2E_ERR_FORMAT;
        of[r->entity] = (uint8_t)(k + 1u);
        for (i = 0; i < 3; i++)
            if (!in_range(r->half[i], 0.0f, P2E_MAX_SECTOR_EXTENT) || r->half[i] == 0.0f) return P2E_ERR_FORMAT;
        if (!r->group_size) {
            if (r->group_offset || r->texture_pages || r->clut_blocks) return P2E_ERR_FORMAT;
            continue;
        }
        if (r->group_offset % P2E_STREAM_ALIGN || r->group_offset < resident ||
            !fits(r->group_offset, r->group_size, 1u, total))
            return P2E_ERR_FORMAT;
        /* Its own part of the file. */
        if (s->group_size && r->group_offset < s->group_offset + s->group_size &&
            s->group_offset < r->group_offset + r->group_size)
            return P2E_ERR_FORMAT;
        for (i = 0; i < k; i++)
            if (sectors[i].group_size && r->group_offset < sectors[i].group_offset + sectors[i].group_size &&
                sectors[i].group_offset < r->group_offset + r->group_size)
                return P2E_ERR_FORMAT;
        for (i = 0; i < pak->header->asset_count; i++) {
            const P2ePakEntry *e = &pak->entries[i];
            if (e->offset < r->group_offset || e->offset - r->group_offset >= r->group_size) continue;
            if ((e->type != P2E_ASSET_MESH && e->type != P2E_ASSET_TEXTURE) ||
                e->size > r->group_size - (e->offset - r->group_offset))
                return P2E_ERR_FORMAT;
        }
    }
    for (i = 0; i < count; i++) { /* parents come first */
        const int32_t parent = entities[i].parent;
        if (parent < 0 || !of[parent]) continue;
        if (of[i]) return P2E_ERR_FORMAT; /* a sector inside a sector */
        of[i] = of[parent];
    }
    return P2E_OK;
}
#endif

#if P2E_FEATURE_VEHICLES
/* The vehicles, track and chase cameras of a scene whose entities and cameras
 * have been checked. */
static P2eResult check_vehicles(const P2eSceneHeader *s)
{
    const P2eEntity *entities = (const P2eEntity *)p2e_section(s, P2E_SEC_ENTITY);
    const P2eCamera *cameras = (const P2eCamera *)p2e_section(s, P2E_SEC_CAMERA);
    const P2eVehicle *vehicles = (const P2eVehicle *)p2e_section(s, P2E_SEC_VEHICLE);
    const P2eTrackPoint *track = (const P2eTrackPoint *)p2e_section(s, P2E_SEC_TRACK_POINT);
    const P2eChaseCamera *chase = (const P2eChaseCamera *)p2e_section(s, P2E_SEC_CHASE_CAMERA);
    const uint32_t count = p2e_count(s, P2E_SEC_ENTITY), points = p2e_count(s, P2E_SEC_TRACK_POINT);
    uint32_t i, k, pads = 0, checkpoints = 0;
    uint8_t taken[(P2E_MAX_ENTITIES + 7u) / 8u];
    for (i = 0; i < p2e_count(s, P2E_SEC_VEHICLE); i++) {
        const P2eVehicle *v = &vehicles[i];
        int32_t at;
        if (v->entity >= count || (i && v->entity <= vehicles[i - 1u].entity) || v->driver > P2E_DRIVER_SCRIPT ||
            !in_range(v->top_speed, 1.0f, P2E_MAX_VEHICLE_SPEED) || !in_range(v->reverse_speed, 0.0f, P2E_MAX_VEHICLE_SPEED) ||
            !in_range(v->acceleration, 0.1f, 200.0f) || !in_range(v->braking, 0.1f, 200.0f) || !in_range(v->drag, 0.0f, 200.0f) ||
            !in_range(v->steer_rate, 0.0f, 10.5f) || !in_range(v->steer_at_speed, 0.0f, 1.0f) || !in_range(v->grip, 0.0f, 60.0f) ||
            !in_range(v->handbrake_grip, 0.0f, 60.0f) || !in_range(v->radius, P2E_MIN_VEHICLE_RADIUS, P2E_MAX_VEHICLE_RADIUS) ||
            !in_range(v->ride_height, 0.0f, 10.0f) || !in_range(v->skill, 0.1f, 1.0f))
            return P2E_ERR_FORMAT;
        pads += v->driver == P2E_DRIVER_PAD;
        /* What holds it must neither turn nor scale: the car is placed in the
         * world, and only the parents' offset is taken off again. */
        for (at = entities[v->entity].parent; at >= 0; at = entities[at].parent) {
            const P2eEntity *e = &entities[at];
            if (e->rotation[3] * e->rotation[3] < 0.9999f || e->scale[0] != 1.0f || e->scale[1] != 1.0f || e->scale[2] != 1.0f)
                return P2E_ERR_FORMAT;
        }
    }
    if (pads > 1u) return P2E_ERR_FORMAT;
    memset(taken, 0, sizeof taken);
    for (i = 0; i < points; i++) {
        const P2eTrackPoint *p = &track[i];
        if (p->entity >= count || (taken[p->entity / 8u] & (1u << (p->entity % 8u))) || !in_range(p->half_width, 0.5f, 200.0f) ||
            p->flags > P2E_TRACK_CHECKPOINT)
            return P2E_ERR_FORMAT;
        taken[p->entity / 8u] |= (uint8_t)(1u << (p->entity % 8u));
        checkpoints += p->flags & P2E_TRACK_CHECKPOINT;
    }
    if (points) {
        if (checkpoints > P2E_MAX_CHECKPOINTS) return P2E_ERR_LIMIT;
        if (points < P2E_MIN_TRACK_POINTS || checkpoints < P2E_MIN_CHECKPOINTS || !(track[0].flags & P2E_TRACK_CHECKPOINT) ||
            !s->laps || s->laps > P2E_MAX_LAPS)
            return P2E_ERR_FORMAT;
    } else if (s->laps) {
        return P2E_ERR_FORMAT;
    }
    for (i = 0; i < p2e_count(s, P2E_SEC_CHASE_CAMERA); i++) {
        const P2eChaseCamera *c = &chase[i];
        if (c->entity >= count || (i && c->entity <= chase[i - 1u].entity) || c->target >= count || c->target == c->entity ||
            entities[c->entity].parent >= 0 || !in_range(c->distance, 0.5f, 100.0f) || !in_range(c->height, -10.0f, 50.0f) ||
            !in_range(c->stiffness, 0.5f, 60.0f))
            return P2E_ERR_FORMAT;
        for (k = 0; k < p2e_count(s, P2E_SEC_CAMERA); k++)
            if (cameras[k].entity == c->entity) break;
        if (k == p2e_count(s, P2E_SEC_CAMERA)) return P2E_ERR_FORMAT;
    }
    return P2E_OK;
}
#endif

static P2eResult check_scene(const P2ePak *pak, const uint8_t *blob, uint32_t size)
{
    static const uint32_t stride[P2E_SEC_COUNT] = {
        sizeof(P2eEntity),  sizeof(P2eCamera),   sizeof(P2eMeshInstance), sizeof(P2eSprite),
        sizeof(P2eSpin),    sizeof(P2eTilemap),  sizeof(P2eAnimator),     sizeof(P2ePlayer),
        sizeof(P2eTrigger), sizeof(P2eMover),    sizeof(P2eText),         sizeof(uint32_t),
        sizeof(P2eEnvironment), sizeof(P2eFpsPlayer), sizeof(P2eCollider), sizeof(P2eScriptInstance),
        sizeof(P2eTag),     sizeof(P2eAnimation), sizeof(P2eKey),         sizeof(P2eLod),
        sizeof(P2eCluster), sizeof(uint64_t), sizeof(uint16_t), sizeof(P2eNavGrid), sizeof(P2eSkinInstance),
        sizeof(P2eSkinEvent), sizeof(P2eSocket), sizeof(P2eSector), sizeof(P2eEmitter), sizeof(P2eSky),
        sizeof(P2eVehicle), sizeof(P2eTrackPoint), sizeof(P2eChaseCamera)};
    const P2eSceneHeader *s = (const P2eSceneHeader *)blob;
    const void *at[P2E_SEC_COUNT];
    uint32_t i, k, n[P2E_SEC_COUNT], entities;
    uint32_t required = 0;
    uint8_t meshed[(P2E_MAX_ENTITIES + 7u) / 8u];
    uint8_t sector_of[P2E_MAX_ENTITIES]; /* 1 + the entity's sector, or 0 */
    if (size < sizeof *s || s->magic != P2E_SCENE_MAGIC) return P2E_ERR_FORMAT;
    if (s->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    for (k = 0; k < P2E_SEC_COUNT; k++) {
        n[k] = s->section[k].count;
        if (n[k] > (k == P2E_SEC_DRAW ? 3u * P2E_MAX_ENTITIES : P2E_MAX_ENTITIES)) return P2E_ERR_LIMIT;
        if (!aligned_array(s->section[k].offset, n[k], stride[k], size)) return P2E_ERR_FORMAT;
        at[k] = blob + s->section[k].offset;
    }
    /* Lower bound from cooked descriptors. Source-only features can set additional bits. */
    if (n[P2E_SEC_SPRITE] || n[P2E_SEC_TILEMAP] || n[P2E_SEC_ANIMATOR] || n[P2E_SEC_PLAYER] ||
        n[P2E_SEC_TEXT] || n[P2E_SEC_DRAW] || s->camera_follow >= 0)
        required |= P2E_MODULE_2D;
    if (n[P2E_SEC_CAMERA] || n[P2E_SEC_MESH] || n[P2E_SEC_ENVIRONMENT] || n[P2E_SEC_FPS_PLAYER] ||
        n[P2E_SEC_COLLIDER] || n[P2E_SEC_LOD] || n[P2E_SEC_CLUSTER] || n[P2E_SEC_NAV] || s->collision != P2E_NONE)
        required |= P2E_MODULE_3D;
    if (n[P2E_SEC_SKIN] || n[P2E_SEC_SKIN_EVENT] || n[P2E_SEC_SOCKET]) required |= P2E_MODULE_3D | P2E_MODULE_SKINNING;
    if (n[P2E_SEC_SECTOR]) required |= P2E_MODULE_3D | P2E_MODULE_SECTORS;
    if (n[P2E_SEC_EMITTER]) required |= P2E_MODULE_PARTICLES;
    if (n[P2E_SEC_SKY]) required |= P2E_MODULE_3D;
    if (n[P2E_SEC_VEHICLE] || n[P2E_SEC_TRACK_POINT] || n[P2E_SEC_CHASE_CAMERA] || s->laps)
        required |= P2E_MODULE_3D | P2E_MODULE_VEHICLES;
    if (required & ~pak->header->required_modules) return P2E_ERR_FORMAT;
    if (n[P2E_SEC_TILEMAP] > P2E_MAX_TILEMAPS || n[P2E_SEC_PLAYER] + n[P2E_SEC_FPS_PLAYER] > 1u || n[P2E_SEC_ENVIRONMENT] > 1u ||
        n[P2E_SEC_COLLIDER] > P2E_MAX_COLLIDERS || n[P2E_SEC_SCRIPT] > P2E_MAX_SCRIPTS ||
        n[P2E_SEC_ANIMATION] > P2E_MAX_ANIMATIONS || n[P2E_SEC_KEY] > P2E_MAX_KEYS || n[P2E_SEC_CLUSTER] > P2E_MAX_CLUSTERS ||
        n[P2E_SEC_SKIN] > P2E_MAX_SKINNED || n[P2E_SEC_SKIN_EVENT] > P2E_MAX_SKINNED * P2E_MAX_SKIN_EVENTS ||
        n[P2E_SEC_SOCKET] > P2E_MAX_SOCKETS || n[P2E_SEC_EMITTER] > P2E_MAX_EMITTERS || n[P2E_SEC_SKY] > 1u ||
        n[P2E_SEC_VEHICLE] > P2E_MAX_VEHICLES || n[P2E_SEC_TRACK_POINT] > P2E_MAX_TRACK_POINTS ||
        n[P2E_SEC_CHASE_CAMERA] > P2E_MAX_CHASE_CAMERAS)
        return P2E_ERR_LIMIT;
    entities = n[P2E_SEC_ENTITY];
    if (n[P2E_SEC_ENTITY_ID] != entities || n[P2E_SEC_ENTITY_ORDER] != entities ||
        s->section[P2E_SEC_ENTITY_ID].offset % sizeof(uint64_t))
        return P2E_ERR_FORMAT;
    {
        /* Strict order also proves uniqueness and full coverage without a scratch array. */
        const uint64_t *ids = (const uint64_t *)at[P2E_SEC_ENTITY_ID];
        const uint16_t *order = (const uint16_t *)at[P2E_SEC_ENTITY_ORDER];
        uint64_t previous = 0;
        for (i = 0; i < entities; i++) {
            if (order[i] >= entities || ids[order[i]] <= previous) return P2E_ERR_FORMAT;
            previous = ids[order[i]];
        }
    }

    if (s->group_offset % P2E_STREAM_ALIGN || (s->group_size && s->group_offset < pak->header->resident_size) ||
        !fits(s->group_offset, s->group_size, 1u, pak->header->total_size))
        return P2E_ERR_FORMAT;

    if (s->camera_follow < -1 || s->camera_follow >= (int32_t)entities || !finite_floats(s->camera_bounds, 4) ||
        !optional_scene_asset(pak, s, s->music, P2E_ASSET_SOUND) ||
        !optional_scene_asset(pak, s, s->collision, P2E_ASSET_COLLISION) ||
        !in_range(s->fade_seconds, 0.0f, 10.0f))
        return P2E_ERR_FORMAT;

    for (i = 0; i < entities; i++) {
        const P2eEntity *e = (const P2eEntity *)at[P2E_SEC_ENTITY] + i;
        float length;
        if (e->parent < -1 || e->parent >= (int32_t)i) return P2E_ERR_FORMAT;
        if (!finite_floats(e->position, 3) || !finite_floats(e->rotation, 4) || !finite_floats(e->scale, 3)) return P2E_ERR_FORMAT;
        length = e->rotation[0] * e->rotation[0] + e->rotation[1] * e->rotation[1] + e->rotation[2] * e->rotation[2] +
                 e->rotation[3] * e->rotation[3];
        if (!(length > 0.9f && length < 1.1f)) return P2E_ERR_FORMAT; /* not a unit quaternion */
    }
    memset(sector_of, 0, sizeof sector_of);
#if P2E_FEATURE_SECTORS
    {
        const P2eResult r = check_sectors(pak, s, sector_of);
        if (r != P2E_OK) return r;
    }
#else
    if (n[P2E_SEC_SECTOR] || s->sector_slots) return P2E_ERR_FORMAT;
#endif
    for (i = 0; i < n[P2E_SEC_CAMERA]; i++) {
        const P2eCamera *c = (const P2eCamera *)at[P2E_SEC_CAMERA] + i;
        if (!finite_floats(&c->fov_y, 3)) return P2E_ERR_FORMAT;
        if (c->entity >= entities || sector_of[c->entity] || !(c->near_z > 0.0f) || !(c->far_z > c->near_z) ||
            !(c->fov_y > 0.0f && c->fov_y < 3.14f))
            return P2E_ERR_FORMAT; /* a camera in a sector would unload itself */
    }
    memset(meshed, 0, sizeof meshed);
    for (i = 0; i < n[P2E_SEC_MESH]; i++) {
        const P2eMeshInstance *m = (const P2eMeshInstance *)at[P2E_SEC_MESH] + i;
        if (m->entity < entities) { /* one mesh per entity */
            if (meshed[m->entity / 8u] & (1u << (m->entity % 8u))) return P2E_ERR_FORMAT;
            meshed[m->entity / 8u] |= (uint8_t)(1u << (m->entity % 8u));
        }
        if (m->entity >= entities || !owned_asset(pak, s, m->mesh, P2E_ASSET_MESH, sector_of[m->entity]) ||
            !optional_owned_asset(pak, s, m->texture, P2E_ASSET_TEXTURE, sector_of[m->entity]))
            return P2E_ERR_FORMAT;
        if (m->flags >= (P2E_MAT_NO_FOG << 1) || (m->lod != P2E_NONE && m->lod >= n[P2E_SEC_LOD])) return P2E_ERR_FORMAT;
        if (m->lod != P2E_NONE) { /* its coarser meshes too */
            const P2eLod *l = (const P2eLod *)at[P2E_SEC_LOD] + m->lod;
            for (k = 0; k < P2E_LOD_LEVELS; k++)
                if (!optional_owned_asset(pak, s, l->mesh[k], P2E_ASSET_MESH, sector_of[m->entity])) return P2E_ERR_FORMAT;
        }
    }
    for (i = 0; i < n[P2E_SEC_LOD]; i++) {
        const P2eLod *l = (const P2eLod *)at[P2E_SEC_LOD] + i;
        float previous = 0.0f;
        if (!in_range(l->cull_distance, 0.0f, 1000000.0f)) return P2E_ERR_FORMAT;
        for (k = 0; k < P2E_LOD_LEVELS; k++) {
            /* Which sector's meshes a level may name is checked with the instances. */
            uint32_t of = 0, j;
            for (j = 0; j < n[P2E_SEC_SECTOR] && l->mesh[k] < pak->header->asset_count; j++)
                if (in_sector(pak, s, j + 1u, l->mesh[k])) of = j + 1u;
            if (!optional_owned_asset(pak, s, l->mesh[k], P2E_ASSET_MESH, of) ||
                !in_range(l->distance[k], previous, 1000000.0f) ||
                (k && l->mesh[k] != P2E_NONE && l->mesh[k - 1u] == P2E_NONE))
                return P2E_ERR_FORMAT;
            previous = l->distance[k];
        }
    }
    {
        uint32_t next = 0;
        for (i = 0; i < n[P2E_SEC_CLUSTER]; i++) {
            const P2eCluster *c = (const P2eCluster *)at[P2E_SEC_CLUSTER] + i;
            if (c->first != next || !c->count || c->count > n[P2E_SEC_MESH] - next) return P2E_ERR_FORMAT;
            next += c->count;
        }
        if (n[P2E_SEC_CLUSTER] && next != n[P2E_SEC_MESH]) return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_SPRITE]; i++) {
        const P2eSprite *p = (const P2eSprite *)at[P2E_SEC_SPRITE] + i;
        if (!in_range(p->size[0], 0.0f, 4096.0f) || !in_range(p->size[1], 0.0f, 4096.0f) || !finite_floats(p->uv, 4))
            return P2E_ERR_FORMAT;
        if (p->entity >= entities || !optional_owned_asset(pak, s, p->texture, P2E_ASSET_TEXTURE, sector_of[p->entity]) ||
            (p->animator != P2E_NONE && p->animator >= n[P2E_SEC_ANIMATOR]))
            return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_SPIN]; i++) {
        const P2eSpin *p = (const P2eSpin *)at[P2E_SEC_SPIN] + i;
        if (p->entity >= entities || !finite_floats(p->radians_per_second, 3)) return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_TILEMAP]; i++) {
        const P2eTilemap *t = (const P2eTilemap *)at[P2E_SEC_TILEMAP] + i;
        if (t->entity >= entities || !scene_asset(pak, s, t->tilemap, P2E_ASSET_TILEMAP) ||
            !owned_asset(pak, s, t->texture, P2E_ASSET_TEXTURE, sector_of[t->entity]))
            return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_ANIMATOR]; i++) {
        const P2eAnimator *a = (const P2eAnimator *)at[P2E_SEC_ANIMATOR] + i;
        if (!a->columns || !a->rows || a->columns > 64u || a->rows > 64u || !in_range(a->fps, 0.0f, 120.0f) || !a->count[0])
            return P2E_ERR_FORMAT;
        for (k = 0; k < P2E_CLIP_COUNT; k++)
            if ((uint32_t)a->first[k] + a->count[k] > (uint32_t)a->columns * a->rows) return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_PLAYER]; i++) {
        const P2ePlayer *p = (const P2ePlayer *)at[P2E_SEC_PLAYER] + i;
        if (p->entity >= entities || sector_of[p->entity] || !in_range(p->half_width, 1.0f, 256.0f) || !in_range(p->half_height, 1.0f, 256.0f) ||
            !in_range(p->move_speed, 0.0f, 2000.0f) || !in_range(p->jump_speed, 0.0f, 2000.0f) ||
            !in_range(p->gravity, 0.0f, 20000.0f) || !in_range(p->max_fall, 0.0f, 2000.0f) ||
            !optional_asset(pak, p->jump_sound, P2E_ASSET_SOUND) || !optional_asset(pak, p->hurt_sound, P2E_ASSET_SOUND))
            return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_TRIGGER]; i++) {
        const P2eTrigger *t = (const P2eTrigger *)at[P2E_SEC_TRIGGER] + i;
        if (t->entity >= entities || t->kind < P2E_TRIGGER_COLLECT || t->kind > P2E_TRIGGER_SCRIPT ||
            t->flags > (P2E_TRIGGER_USE | P2E_TRIGGER_NEEDS_ALL) || !in_range(t->half[0], 0.0f, 4096.0f) ||
            !in_range(t->half[1], 0.0f, 4096.0f) || !in_range(t->half[2], 0.0f, 4096.0f) ||
            !optional_asset(pak, t->sound, P2E_ASSET_SOUND))
            return P2E_ERR_FORMAT;
        if (t->kind == P2E_TRIGGER_GOAL ? !optional_asset(pak, t->target, P2E_ASSET_SCENE)
                                        : t->kind == P2E_TRIGGER_SWITCH ? t->target >= entities : t->target != P2E_NONE)
            return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_MOVER]; i++) {
        const P2eMover *m = (const P2eMover *)at[P2E_SEC_MOVER] + i;
        if (m->entity >= entities || m->flags > P2E_MOVER_TRIGGERED || !finite_floats(m->offset, 3) ||
            !in_range(m->period, 0.1f, 3600.0f))
            return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_ENVIRONMENT]; i++) {
        const P2eEnvironment *e = (const P2eEnvironment *)at[P2E_SEC_ENVIRONMENT] + i;
        if (!finite_floats(e->ambient, 11)) return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_FPS_PLAYER]; i++) {
        const P2eFpsPlayer *p = (const P2eFpsPlayer *)at[P2E_SEC_FPS_PLAYER] + i;
        if (p->entity >= entities || sector_of[p->entity] || !in_range(p->radius, 0.05f, 10.0f) ||
            !in_range(p->height, p->radius * 2.0f, 20.0f) ||
            !in_range(p->eye_height, 0.05f, p->height) || !in_range(p->step_height, 0.0f, p->height * 0.5f) ||
            !in_range(p->move_speed, 0.0f, 100.0f) || !in_range(p->turn_speed, 0.0f, 20.0f) ||
            !in_range(p->jump_speed, 0.0f, 100.0f) || !in_range(p->gravity, 0.0f, 200.0f) || !in_range(p->max_fall, 0.0f, 100.0f) ||
            !optional_asset(pak, p->jump_sound, P2E_ASSET_SOUND) || !optional_asset(pak, p->hurt_sound, P2E_ASSET_SOUND))
            return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_COLLIDER]; i++) {
        const P2eCollider *c = (const P2eCollider *)at[P2E_SEC_COLLIDER] + i;
        if (c->entity >= entities || !finite_floats(c->center, 6)) return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_SCRIPT]; i++) {
        const P2eScriptInstance *c = (const P2eScriptInstance *)at[P2E_SEC_SCRIPT] + i;
        if (c->entity >= entities || !finite_floats(c->param, 4)) return P2E_ERR_FORMAT;
        if (c->ref_kind == P2E_REF_NONE ? c->ref != P2E_NONE
            : c->ref_kind == P2E_REF_ENTITY ? c->ref >= entities
            : c->ref_kind == P2E_REF_SCENE ? !is_asset(pak, c->ref, P2E_ASSET_SCENE)
            : c->ref_kind == P2E_REF_SOUND ? !is_asset(pak, c->ref, P2E_ASSET_SOUND)
                                           : 1)
            return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_TAG]; i++) {
        const P2eTag *t = (const P2eTag *)at[P2E_SEC_TAG] + i;
        if (t->entity >= entities) return P2E_ERR_FORMAT;
    }
    for (i = 0; i < n[P2E_SEC_ANIMATION]; i++) {
        const P2eAnimation *a = (const P2eAnimation *)at[P2E_SEC_ANIMATION] + i;
        const P2eKey *keys = (const P2eKey *)at[P2E_SEC_KEY];
        float previous = 0.0f;
        if (a->entity >= entities || a->flags > (P2E_ANIMATION_LOOP | P2E_ANIMATION_AUTOPLAY) || !a->key_count ||
            a->first_key > n[P2E_SEC_KEY] || a->key_count > n[P2E_SEC_KEY] - a->first_key)
            return P2E_ERR_FORMAT;
        for (k = a->first_key; k < a->first_key + a->key_count; k++) {
            const float *q = keys[k].rotation;
            const float length = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
            if (!in_range(keys[k].time, previous, 3600.0f) || (k == a->first_key && keys[k].time != 0.0f) ||
                !finite_floats(keys[k].offset, 3) || !finite_floats(keys[k].scale, 3) || !(length > 0.9f && length < 1.1f))
                return P2E_ERR_FORMAT;
            previous = keys[k].time;
        }
    }
    for (i = 0; i < n[P2E_SEC_TEXT]; i++) {
        const P2eText *t = (const P2eText *)at[P2E_SEC_TEXT] + i;
        const int cooked = (t->flags & P2E_TEXT_FONT) != 0;
        if (t->entity >= entities || (t->flags & ~(P2E_SCREEN_SPACE | P2E_TEXT_FONT | P2E_TEXT_MULTILINE)) ||
            (cooked ? !scene_asset(pak, s, t->texture, P2E_ASSET_FONT)
                    : !owned_asset(pak, s, t->texture, P2E_ASSET_TEXTURE, sector_of[t->entity])) ||
            !in_range(t->glyph_size, 1.0f, 128.0f) || !finite_floats(&t->wrap_width, 1) || t->wrap_width < 0 ||
            t->alignment > 2u || t->reserved[0] || t->reserved[1] || t->reserved[2] ||
            !memchr(t->text, 0, sizeof t->text))
            return P2E_ERR_FORMAT;
        if (cooked) {
            const uint8_t *font = (const uint8_t *)p2e_pak_blob(pak, t->texture);
            if (font && check_font(pak, &pak->entries[t->texture], font, s) != P2E_OK) return P2E_ERR_FORMAT;
        }
    }
    for (i = 0; i < n[P2E_SEC_DRAW]; i++) {
        const uint32_t item = ((const uint32_t *)at[P2E_SEC_DRAW])[i];
        const uint32_t kind = P2E_DRAW_KIND(item);
        const uint32_t which = kind == P2E_DRAW_SPRITE ? P2E_SEC_SPRITE : kind == P2E_DRAW_TILEMAP ? P2E_SEC_TILEMAP : P2E_SEC_TEXT;
        if (kind > P2E_DRAW_TEXT || P2E_DRAW_INDEX(item) >= n[which]) return P2E_ERR_FORMAT;
    }
    {
        const P2eSkinInstance *skins = (const P2eSkinInstance *)at[P2E_SEC_SKIN];
        const P2eSkinEvent *events = (const P2eSkinEvent *)at[P2E_SEC_SKIN_EVENT];
        const P2eSocket *sockets = (const P2eSocket *)at[P2E_SEC_SOCKET];
        const P2eEntity *placed = (const P2eEntity *)at[P2E_SEC_ENTITY];
        uint32_t covered = 0;
        for (i = 0; i < n[P2E_SEC_SKIN]; i++) {
            const P2eSkinInstance *r = &skins[i];
            if (r->entity >= entities || !scene_asset(pak, s, r->skin, P2E_ASSET_SKIN) ||
                r->flags > (P2E_SKIN_AUTOPLAY | P2E_SKIN_LOOP | P2E_SKIN_ROOT_MOTION) ||
                !in_range(r->speed, 0.0f, P2E_MAX_SKIN_SPEED))
                return P2E_ERR_FORMAT;
            for (k = 0; k < i; k++) /* one skin per entity */
                if (skins[k].entity == r->entity) return P2E_ERR_FORMAT;
            /* Its events follow the last instance's, sorted by clip and time. */
            if (r->event_count > P2E_MAX_SKIN_EVENTS) return P2E_ERR_LIMIT;
            if (r->first_event != covered || r->event_count > n[P2E_SEC_SKIN_EVENT] - covered) return P2E_ERR_FORMAT;
            covered += r->event_count;
            for (k = r->first_event; k < covered; k++) {
                if (events[k].clip >= P2E_MAX_SKIN_CLIPS ||
                    !in_range(events[k].time, 0.0f, (float)P2E_MAX_SKIN_FRAMES / P2E_SKIN_RATE))
                    return P2E_ERR_FORMAT;
                if (k > r->first_event && (events[k].clip < events[k - 1u].clip ||
                                           (events[k].clip == events[k - 1u].clip && events[k].time < events[k - 1u].time)))
                    return P2E_ERR_FORMAT;
            }
        }
        if (covered != n[P2E_SEC_SKIN_EVENT]) return P2E_ERR_FORMAT;
        for (i = 0; i < n[P2E_SEC_SOCKET]; i++) {
            const uint32_t entity = sockets[i].entity;
            if (entity >= entities || sockets[i].joint >= P2E_MAX_JOINTS || (i && entity <= sockets[i - 1u].entity) ||
                placed[entity].parent < 0)
                return P2E_ERR_FORMAT;
            for (k = 0; k < n[P2E_SEC_SKIN]; k++)
                if (skins[k].entity == (uint32_t)placed[entity].parent) break;
            if (k == n[P2E_SEC_SKIN]) return P2E_ERR_FORMAT; /* the parent has no skin */
        }
    }
    {
        const P2eEmitter *emitters = (const P2eEmitter *)at[P2E_SEC_EMITTER];
        uint32_t particles = 0;
        for (i = 0; i < n[P2E_SEC_EMITTER]; i++) {
            const P2eEmitter *e = &emitters[i];
            if (e->entity >= entities || (i && e->entity <= emitters[i - 1u].entity) ||
                !optional_scene_asset(pak, s, e->texture, P2E_ASSET_TEXTURE) ||
                e->flags > (P2E_EMITTER_ADDITIVE | P2E_EMITTER_EMITTING | P2E_EMITTER_CANVAS) || !e->seed ||
                !e->max || e->max > P2E_MAX_EMITTER_PARTICLES || e->burst > e->max || e->rate > P2E_MAX_PARTICLE_RATE ||
                !e->life || e->life_vary >= e->life || (uint32_t)e->life + e->life_vary > P2E_MAX_PARTICLE_LIFE ||
                !in_range(e->speed, 0.0f, P2E_MAX_PARTICLE_VALUE) ||
                !in_range(e->speed_vary, 0.0f, P2E_MAX_PARTICLE_VALUE) || !in_range(e->spread, 0.0f, 3.1416f) ||
                !in_range(e->gravity, -P2E_MAX_PARTICLE_VALUE, P2E_MAX_PARTICLE_VALUE) ||
                !in_range(e->size[0], 0.0f, P2E_MAX_PARTICLE_VALUE) ||
                !in_range(e->size[1], 0.0f, P2E_MAX_PARTICLE_VALUE))
                return P2E_ERR_FORMAT;
            if (!(pak->header->required_modules & ((e->flags & P2E_EMITTER_CANVAS) ? P2E_MODULE_2D : P2E_MODULE_3D)))
                return P2E_ERR_FORMAT;
            particles += e->max;
        }
        if (particles > P2E_MAX_PARTICLES) return P2E_ERR_LIMIT;
    }
    if (n[P2E_SEC_SKY]) {
        const P2eSky *sky = (const P2eSky *)at[P2E_SEC_SKY];
        if (!scene_asset(pak, s, sky->mesh, P2E_ASSET_MESH) || !scene_asset(pak, s, sky->texture, P2E_ASSET_TEXTURE))
            return P2E_ERR_FORMAT;
    }
#if P2E_FEATURE_SKINNING
    if (n[P2E_SEC_SKIN]) {
        const P2eResult r = check_skinned(pak, blob);
        if (r != P2E_OK) return r;
    }
#endif
#if P2E_FEATURE_VEHICLES
    {
        const P2eResult r = check_vehicles(s);
        if (r != P2E_OK) return r;
    }
#else
    if (n[P2E_SEC_VEHICLE] || n[P2E_SEC_TRACK_POINT] || n[P2E_SEC_CHASE_CAMERA] || s->laps) return P2E_ERR_FORMAT;
#endif
    if (n[P2E_SEC_NAV]) {
        if (n[P2E_SEC_NAV] != 1u || n[P2E_SEC_FPS_PLAYER] != 1u) return P2E_ERR_FORMAT;
        return check_nav(blob, size, s->section[P2E_SEC_NAV].offset);
    }
    return P2E_OK;
}

static P2eResult check_asset(const P2ePak *pak, const P2ePakEntry *e, const uint8_t *blob)
{
    if (e->type == P2E_ASSET_FONT) return check_font(pak, e, blob, NULL);
    if (e->type == P2E_ASSET_MESH) return check_mesh(blob, e->size);
    if (e->type == P2E_ASSET_TEXTURE) return check_texture(blob, e->size);
    if (e->type == P2E_ASSET_TILEMAP) return check_tilemap(blob, e->size);
    if (e->type == P2E_ASSET_COLLISION) return check_collision(blob, e->size);
    if (e->type == P2E_ASSET_SOUND) return check_sound(blob, e->size, pak->header);
#if P2E_FEATURE_SKINNING
    if (e->type == P2E_ASSET_SKIN) return check_skin(blob, e->size);
#endif
    return P2E_ERR_FORMAT;
}

static int valid_data_string(const P2eData *d, uint16_t offset)
{
    return offset < d->header->string_bytes && (!offset || d->strings[offset - 1] == '\0');
}

static int valid_data_operations(const P2eData *d, const P2eDataOperation *ops, unsigned count, int condition)
{
    unsigned i;
    if (count > P2E_DATA_OPERATIONS) return 0;
    for (i = 0; i < P2E_DATA_OPERATIONS; ++i) {
        const P2eDataOperation *op = &ops[i];
        if (op->reserved) return 0;
        if (i >= count) {
            if (op->kind || op->target || op->value) return 0;
        } else if (!op->kind || op->kind > 5) {
            return 0;
        } else if (op->kind <= (condition ? P2E_ITEM_AT_LEAST : P2E_TAKE_ITEM)) {
            if (op->target >= d->header->items || op->value < 1 || op->value > 255) return 0;
        } else if (op->kind <= P2E_SET_STAGE) {
            if (op->target >= d->header->quests || op->value < 0 ||
                (op->value > d->quests[op->target].stages && op->value != 255)) return 0;
        } else if (op->target >= P2E_VARS) {
            return 0;
        }
    }
    return 1;
}

static int valid_data_key(const P2eDataKey *key, const P2eDataKey *const *previous, unsigned count,
                          unsigned kind_start)
{
    unsigned i;
    if (!key->id || key->reserved[0] || key->reserved[1]) return 0;
    for (i = 0; i < count; ++i)
        if (key->id == previous[i]->id || (i >= kind_start && key->hash == previous[i]->hash)) return 0;
    return 1;
}

static P2eResult check_data(P2eData *d, const uint8_t *blob, uint32_t bytes)
{
    const P2eDataHeader *h = (const P2eDataHeader *)blob;
    const P2eDataKey *keys[P2E_DATA_ITEMS + P2E_DATA_QUESTS + P2E_DATA_DIALOGUES];
    unsigned i, j, k, node_count = 0, key_count = 0;
    const char *text, *end;
    if (bytes < sizeof *h || h->magic != P2E_DATA_MAGIC || h->reserved) return P2E_ERR_FORMAT;
    if (h->items > P2E_DATA_ITEMS || h->quests > P2E_DATA_QUESTS || h->dialogues > P2E_DATA_DIALOGUES ||
        h->nodes > P2E_DATA_NODES || h->string_bytes > P2E_DATA_STRINGS) return P2E_ERR_LIMIT;
    if (bytes != sizeof *h + h->items * sizeof(P2eDataItem) + h->quests * sizeof(P2eDataQuest) +
        h->dialogues * sizeof(P2eDataDialogue) + h->nodes * sizeof(P2eDataNode) + h->string_bytes)
        return P2E_ERR_FORMAT;
    d->header = h;
    d->items = (const P2eDataItem *)(h + 1);
    d->quests = (const P2eDataQuest *)(d->items + h->items);
    d->dialogues = (const P2eDataDialogue *)(d->quests + h->quests);
    d->nodes = (const P2eDataNode *)(d->dialogues + h->dialogues);
    d->strings = (const char *)(d->nodes + h->nodes);
    end = d->strings + h->string_bytes;
    for (text = d->strings; text != end; ++text) {
        const char *nul = (const char *)memchr(text, 0, (size_t)(end - text));
        if (!nul || (size_t)(nul - text) > P2E_DATA_STRING) return P2E_ERR_FORMAT;
        while (text != nul)
            if (p2e_utf8_next(&text, nul) == P2E_UTF8_INVALID) return P2E_ERR_FORMAT;
    }
    for (i = 0; i < h->items; ++i) {
        const P2eDataItem *item = &d->items[i];
        if (!valid_data_key(&item->key, keys, key_count, 0) || !item->maximum ||
            item->slot > P2E_SLOT_ACCESSORY || item->reserved ||
            !valid_data_string(d, item->title) || !valid_data_string(d, item->description)) return P2E_ERR_FORMAT;
        keys[key_count++] = &item->key;
    }
    for (i = 0; i < h->quests; ++i) {
        const P2eDataQuest *quest = &d->quests[i];
        if (!valid_data_key(&quest->key, keys, key_count, h->items) || !quest->stages ||
            quest->stages > P2E_DATA_STAGES || quest->reserved || !valid_data_string(d, quest->title))
            return P2E_ERR_FORMAT;
        for (j = 0; j < P2E_DATA_STAGES; ++j)
            if (j < quest->stages ? !valid_data_string(d, quest->journal[j]) : quest->journal[j] != 0)
                return P2E_ERR_FORMAT;
        keys[key_count++] = &quest->key;
    }
    for (i = 0; i < h->dialogues; ++i) {
        const P2eDataDialogue *dialogue = &d->dialogues[i];
        if (!valid_data_key(&dialogue->key, keys, key_count, h->items + h->quests) || !dialogue->nodes ||
            dialogue->nodes > P2E_DATA_LOCAL_NODES || dialogue->reserved || dialogue->first_node != node_count ||
            dialogue->nodes > h->nodes - node_count) return P2E_ERR_FORMAT;
        keys[key_count++] = &dialogue->key;
        for (j = 0; j < dialogue->nodes; ++j) {
            const P2eDataNode *node = &d->nodes[node_count++];
            if (!valid_data_string(d, node->speaker) || !valid_data_string(d, node->text) ||
                (node->next != P2E_DATA_END && node->next >= dialogue->nodes) ||
                node->choice_count > P2E_DATA_CHOICES ||
                !valid_data_operations(d, node->effects, node->effect_count, 0)) return P2E_ERR_FORMAT;
            for (k = 0; k < P2E_DATA_CHOICES; ++k) {
                const P2eDataChoice *choice = &node->choices[k];
                if (choice->reserved) return P2E_ERR_FORMAT;
                if (k >= node->choice_count) {
                    if (choice->text || choice->next || choice->condition_count || choice->effect_count)
                        return P2E_ERR_FORMAT;
                } else if (!valid_data_string(d, choice->text) ||
                           (choice->next != P2E_DATA_END && choice->next >= dialogue->nodes)) {
                    return P2E_ERR_FORMAT;
                }
                if (!valid_data_operations(d, choice->conditions, choice->condition_count, 1) ||
                    !valid_data_operations(d, choice->effects, choice->effect_count, 0)) return P2E_ERR_FORMAT;
            }
        }
    }
    return node_count == h->nodes ? P2E_OK : P2E_ERR_FORMAT;
}

P2eResult p2e_pak_open(P2ePak *pak, const void *data, size_t size)
{
    const P2ePakHeader *h = (const P2ePakHeader *)data;
    uint32_t i, total, resident, sound_bytes = 0;
    int data_seen = 0;
    if (!data || (uintptr_t)data % P2E_ALIGN) return P2E_ERR_ALIGNMENT;
    if (size < 8u || h->magic != P2E_PAK_MAGIC) return P2E_ERR_FORMAT;
    if (h->version != P2E_FORMAT_VERSION) return P2E_ERR_VERSION;
    if (size < sizeof *h || h->reserved || (h->required_modules & ~P2E_MODULE_MASK) ||
        ((h->required_modules & P2E_MODULE_MUSIC_STREAM) && !(h->required_modules & P2E_MODULE_AUDIO)) ||
        ((h->required_modules & P2E_MODULE_SKINNING) && !(h->required_modules & P2E_MODULE_3D)) ||
        ((h->required_modules & P2E_MODULE_SECTORS) && !(h->required_modules & P2E_MODULE_3D)) ||
        ((h->required_modules & P2E_MODULE_VEHICLES) && !(h->required_modules & P2E_MODULE_3D)))
        return P2E_ERR_FORMAT;
    total = h->total_size;
    resident = h->resident_size;
    if (h->asset_count > P2E_MAX_ASSETS) return P2E_ERR_LIMIT;
    /* The whole file, or exactly the resident part: anything else is cut short. */
    if (resident > total || (size < total && size != resident)) return P2E_ERR_FORMAT;
    if (total > P2E_MAX_FILE_BYTES) return P2E_ERR_LIMIT;
    if (resident % P2E_STREAM_ALIGN && resident != total) return P2E_ERR_FORMAT;
    if (!memchr(h->title, 0, sizeof h->title)) return P2E_ERR_FORMAT;
    if (h->entry_offset < sizeof *h || h->entry_offset % P2E_ALIGN ||
        !fits(h->entry_offset, h->asset_count, sizeof(P2ePakEntry), resident))
        return P2E_ERR_FORMAT;

    memset(pak, 0, sizeof *pak);
    pak->data = (const uint8_t *)data;
    pak->header = h;
    pak->entries = (const P2ePakEntry *)(pak->data + h->entry_offset);
    pak->size = size < total ? size : total;

    for (i = 0; i < h->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        if (!e->size || e->offset % P2E_ALIGN || !fits(e->offset, e->size, 1u, total)) return P2E_ERR_FORMAT;
        if (e->type == P2E_ASSET_SOUND && !(h->required_modules & P2E_MODULE_AUDIO)) return P2E_ERR_FORMAT;
        if (e->type == P2E_ASSET_SKIN && !(h->required_modules & P2E_MODULE_SKINNING)) return P2E_ERR_FORMAT;
        if (e->type == P2E_ASSET_DATA) {
            if (data_seen || e->offset >= resident) return P2E_ERR_FORMAT;
            data_seen = 1;
        }
        /* Wholly on one side of the boundary; scenes are always resident. */
        if (e->offset < resident && e->size > resident - e->offset) return P2E_ERR_FORMAT;
        if (e->type == P2E_ASSET_SCENE && e->offset >= resident) return P2E_ERR_FORMAT;
    }
    /* Assets before scenes, so scene references point at validated blobs. */
    for (i = 0; i < h->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        const uint8_t *blob = (const uint8_t *)p2e_pak_blob(pak, i);
        P2eResult r;
        if (e->type == P2E_ASSET_SCENE || !blob) continue;
        if (e->type == P2E_ASSET_DATA) r = check_data(&pak->game_data, blob, e->size);
        else r = check_asset(pak, e, blob);
        if (r != P2E_OK) return r;
        if (e->type == P2E_ASSET_SOUND && !((const P2eSoundHeader *)blob)->stream_offset) {
            sound_bytes += ((const P2eSoundHeader *)blob)->data_size;
            if (sound_bytes > P2E_SPU_SAMPLE_BYTES) return P2E_ERR_LIMIT;
        }
    }
    for (i = 0; i < h->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        if (e->type == P2E_ASSET_SCENE) {
            P2eResult r = check_scene(pak, pak->data + e->offset, e->size);
            if (r != P2E_OK) return r;
        }
    }
    if (!is_asset(pak, h->startup_scene, P2E_ASSET_SCENE)) return P2E_ERR_FORMAT;
#if P2E_FEATURE_SECTORS
    /* With the whole file every sector can be checked now. */
    for (i = 0; i < h->asset_count && pak->size == total; i++) {
        const P2eSceneHeader *s;
        uint32_t k;
        if (pak->entries[i].type != P2E_ASSET_SCENE) continue;
        s = (const P2eSceneHeader *)(pak->data + pak->entries[i].offset);
        for (k = 0; k < p2e_count(s, P2E_SEC_SECTOR); k++) {
            const P2eSector *r = (const P2eSector *)p2e_section(s, P2E_SEC_SECTOR) + k;
            if (r->group_size) {
                const P2eResult result = p2e_pak_check_sector(pak, i, k, pak->data + r->group_offset, NULL, NULL);
                if (result != P2E_OK) return result;
            }
        }
    }
#endif
    /* A full open also checks grouped fonts that nothing references. All scene
     * group bounds have been validated above. */
    for (i = 0; i < h->asset_count; ++i) {
        const P2ePakEntry *e = &pak->entries[i];
        const P2eFontHeader *font;
        uint32_t j;
        if (e->type != P2E_ASSET_FONT || e->offset < resident) continue;
        font = (const P2eFontHeader *)p2e_pak_blob(pak, i);
        if (!font) continue;
        for (j = 0; j < h->asset_count; ++j) {
            const P2eSceneHeader *s;
            if (pak->entries[j].type != P2E_ASSET_SCENE) continue;
            s = (const P2eSceneHeader *)p2e_pak_blob(pak, j);
            if (available(pak, s, i) && available(pak, s, font->atlas)) break;
        }
        if (j == h->asset_count) return P2E_ERR_FORMAT;
    }
    return P2E_OK;
}

static void mark(uint8_t *used, uint32_t entry)
{
    if (entry != P2E_NONE) used[entry] = 1;
}

void p2e_pak_scene_textures(const P2ePak *pak, uint32_t scene_entry, uint8_t used[P2E_MAX_ASSETS])
{
    const uint8_t *blob;
    const P2eSceneHeader *s;
    uint32_t i;
    memset(used, 0, P2E_MAX_ASSETS);
    if (scene_entry >= pak->header->asset_count || pak->entries[scene_entry].type != P2E_ASSET_SCENE) return;
    blob = (const uint8_t *)p2e_pak_blob(pak, scene_entry);
    s = (const P2eSceneHeader *)blob;
    for (i = 0; i < s->section[P2E_SEC_MESH].count; i++)
        mark(used, ((const P2eMeshInstance *)(blob + s->section[P2E_SEC_MESH].offset) + i)->texture);
    for (i = 0; i < s->section[P2E_SEC_SPRITE].count; i++)
        mark(used, ((const P2eSprite *)(blob + s->section[P2E_SEC_SPRITE].offset) + i)->texture);
    for (i = 0; i < s->section[P2E_SEC_TILEMAP].count; i++)
        mark(used, ((const P2eTilemap *)(blob + s->section[P2E_SEC_TILEMAP].offset) + i)->texture);
    for (i = 0; i < s->section[P2E_SEC_TEXT].count; i++) {
        const P2eText *t = (const P2eText *)(blob + s->section[P2E_SEC_TEXT].offset) + i;
        if (t->flags & P2E_TEXT_FONT) {
            const P2eFontHeader *font = (const P2eFontHeader *)p2e_pak_blob(pak, t->texture);
            if (font) mark(used, font->atlas);
        } else mark(used, t->texture);
    }
    for (i = 0; i < s->section[P2E_SEC_EMITTER].count; i++)
        mark(used, ((const P2eEmitter *)(blob + s->section[P2E_SEC_EMITTER].offset) + i)->texture);
    if (s->section[P2E_SEC_SKY].count) mark(used, ((const P2eSky *)(blob + s->section[P2E_SEC_SKY].offset))->texture);
    for (i = 0; i < s->section[P2E_SEC_SECTOR].count; i++) /* uploaded with their sectors */
        for (uint32_t e = 0; e < pak->header->asset_count; e++)
            if (used[e] && in_sector(pak, s, i + 1u, e)) used[e] = 0;
}

void p2e_pak_scene_group(const P2ePak *pak, uint32_t scene_entry, uint32_t *offset, uint32_t *size)
{
    const P2eSceneHeader *s;
    *offset = *size = 0;
    if (scene_entry >= pak->header->asset_count || pak->entries[scene_entry].type != P2E_ASSET_SCENE) return;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    *offset = s->group_offset;
    *size = s->group_size;
}

P2eResult p2e_pak_load_group(P2ePak *pak, uint32_t scene_entry, const void *bytes)
{
    uint32_t i, offset, size;
    const P2eSceneHeader *scene;
    if (scene_entry >= pak->header->asset_count || pak->entries[scene_entry].type != P2E_ASSET_SCENE) return P2E_ERR_FORMAT;
    scene = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    p2e_pak_scene_group(pak, scene_entry, &offset, &size);
    pak->group = NULL;
    pak->group_offset = pak->group_size = 0;
    memset(pak->sector, 0, sizeof pak->sector); /* the old scene's */
    if (!size) return P2E_OK;
    if (!bytes || (uintptr_t)bytes % P2E_ALIGN) return P2E_ERR_ALIGNMENT;
    pak->group = (const uint8_t *)bytes;
    pak->group_offset = offset;
    pak->group_size = size;
    for (i = 0; i < pak->header->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        P2eResult r;
        if (e->offset < offset || e->offset - offset >= size) continue;
        if (e->size > size - (e->offset - offset)) r = P2E_ERR_FORMAT;
        else if (e->type == P2E_ASSET_FONT) r = check_font(pak, e, pak->group + (e->offset - offset), scene);
        else r = check_asset(pak, e, pak->group + (e->offset - offset));
        if (r != P2E_OK) {
            pak->group = NULL;
            pak->group_offset = pak->group_size = 0;
            return r;
        }
    }
#if P2E_FEATURE_SKINNING
    {
        const P2eResult r = check_skinned(pak, (const uint8_t *)scene);
        if (r != P2E_OK) {
            pak->group = NULL;
            pak->group_offset = pak->group_size = 0;
            return r;
        }
    }
#endif
    return P2E_OK;
}

/* --- Sector groups ---------------------------------------------------------- */

void p2e_pak_clear_sector(P2ePak *pak, uint32_t slot)
{
    if (slot < P2E_MAX_SECTOR_SLOTS) memset(&pak->sector[slot], 0, sizeof pak->sector[slot]);
}

#if P2E_FEATURE_SECTORS
static const P2eSector *sector_record(const P2ePak *pak, uint32_t scene_entry, uint32_t sector)
{
    const P2eSceneHeader *s;
    if (scene_entry >= pak->header->asset_count || pak->entries[scene_entry].type != P2E_ASSET_SCENE) return NULL;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    if (sector >= p2e_count(s, P2E_SEC_SECTOR)) return NULL;
    return (const P2eSector *)p2e_section(s, P2E_SEC_SECTOR) + sector;
}

void p2e_pak_place_sector(P2ePak *pak, uint32_t scene_entry, uint32_t sector, uint32_t slot, const void *bytes)
{
    const P2eSector *r = sector_record(pak, scene_entry, sector);
    if (!r || slot >= P2E_MAX_SECTOR_SLOTS || !r->group_size) return;
    pak->sector[slot].data = (const uint8_t *)bytes;
    pak->sector[slot].offset = r->group_offset;
    pak->sector[slot].size = r->group_size;
}

/* Every vertex inside its batch's sphere and the mesh's: culling and clipping
 * trust both. */
static int vertices_in_bounds(const uint8_t *blob, uint32_t first, uint32_t count)
{
    const P2eMeshHeader *h = (const P2eMeshHeader *)blob;
    const float *p = (const float *)(blob + h->position_offset) + 4u * first;
    const float *spheres = (const float *)(blob + h->batch_bounds_offset);
    uint32_t i;
    for (i = first; i < first + count; i++, p += 4) {
        const float *b = spheres + 4u * (i / h->batch_vertex_count);
        float x = p[0] - b[0], y = p[1] - b[1], z = p[2] - b[2], r = b[3] * 1.001f + 0.001f;
        if (!(x * x + y * y + z * z <= r * r) || p[3] != 1.0f) return 0;
        x = p[0] - h->bounds_center[0], y = p[1] - h->bounds_center[1], z = p[2] - h->bounds_center[2];
        r = h->bounds_radius * 1.001f + 0.001f;
        if (!(x * x + y * y + z * z <= r * r)) return 0;
    }
    return 1;
}

P2eResult p2e_pak_check_sector(const P2ePak *pak, uint32_t scene_entry, uint32_t sector, const void *bytes,
                               P2ePace pace, void *ctx)
{
    const P2eSector *r = sector_record(pak, scene_entry, sector);
    const uint8_t *data = (const uint8_t *)bytes;
    uint32_t i, pages = 0, blocks = 0, done = 0;
    if (!r) return P2E_ERR_FORMAT;
    if (!r->group_size) return P2E_OK;
    if (!data || (uintptr_t)data % P2E_ALIGN) return P2E_ERR_ALIGNMENT;
    for (i = 0; i < pak->header->asset_count; i++) {
        const P2ePakEntry *e = &pak->entries[i];
        const uint8_t *blob;
        P2eResult result;
        if (e->offset < r->group_offset || e->offset - r->group_offset >= r->group_size) continue;
        if (e->size > r->group_size - (e->offset - r->group_offset)) return P2E_ERR_FORMAT;
        blob = data + (e->offset - r->group_offset);
        if (e->type == P2E_ASSET_MESH) {
            const P2eMeshHeader *h = (const P2eMeshHeader *)blob;
            uint32_t first;
            result = check_mesh_layout(blob, e->size);
            if (result != P2E_OK) return result;
            for (first = 0; first < h->vertex_count; first += P2E_CHECK_SLICE) {
                const uint32_t n = h->vertex_count - first < P2E_CHECK_SLICE ? h->vertex_count - first : P2E_CHECK_SLICE;
                if (!finite_vertices(blob, first, n) || !vertices_in_bounds(blob, first, n)) return P2E_ERR_FORMAT;
                done += n;
                if (pace && done >= P2E_CHECK_SLICE) pace(ctx, done), done = 0;
            }
        } else if (e->type == P2E_ASSET_TEXTURE) {
            const P2eTextureHeader *t = (const P2eTextureHeader *)blob;
            result = check_texture(blob, e->size);
            if (result != P2E_OK) return result;
            pages += P2E_TEXTURE_PAGES(t->psm, t->width, t->height);
            blocks += P2E_CLUT_BLOCKS(t->psm);
        } else return P2E_ERR_FORMAT;
    }
    if (pages != r->texture_pages || blocks != r->clut_blocks) return P2E_ERR_FORMAT;
#if P2E_FEATURE_SKINNING
    {
        P2ePak view = *pak; /* the sector's meshes as they will be found */
        memset(view.sector, 0, sizeof view.sector);
        p2e_pak_place_sector(&view, scene_entry, sector, 0, bytes);
        return check_skinned(&view, (const uint8_t *)p2e_pak_blob(&view, scene_entry));
    }
#else
    return P2E_OK;
#endif
}
#endif
