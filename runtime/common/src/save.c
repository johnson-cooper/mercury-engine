/* Save layout, checksum and two-file recovery (p2e/save.h). */
#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/game.h"
#include "p2e/save.h"

enum {
    HEADER_BYTES = 32, CRC_OFFSET = 28, RECORD_BYTES = 4,
    VARIABLES = 1, V1_VARIABLE_BYTES = 4 * P2E_SAVE_V1_VARS, VARIABLE_BYTES = 4 * P2E_VARS,
    ITEMS = 2, ITEM_BYTES = 10, QUESTS = 3, QUEST_BYTES = 9,
    ENTITIES = 4, SCRIPTS = 5, SPAWNS = 6,
    BASE_BYTES = HEADER_BYTES + RECORD_BYTES + VARIABLE_BYTES,
    SAVE_BYTES = BASE_BYTES + 2 * RECORD_BYTES + ITEM_BYTES * P2E_DATA_ITEMS + QUEST_BYTES * P2E_DATA_QUESTS +
        3 * RECORD_BYTES + P2E_SAVE_ENTITIES * P2E_SAVE_ENTITY_BYTES +
        P2E_SAVE_SCRIPTS * P2E_SAVE_SCRIPT_BYTES + P2E_SAVE_SPAWNS * P2E_SAVE_SPAWN_BYTES
};
P2E_STATIC_ASSERT(save_bound, SAVE_BYTES <= P2E_SAVE_MAX_BYTES);
P2E_STATIC_ASSERT(save_checksum_offset, offsetof(P2eSaveFile, checksum) == CRC_OFFSET);

static uint32_t get16(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t get32(const uint8_t *p)
{
    return get16(p) | (get16(p + 2) << 16);
}

static void put16(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *p, uint32_t value)
{
    put16(p, value);
    put16(p + 2, value >> 16);
}

/* Every schema uses the same CRC field. No second copy is needed to clear it. */
static uint32_t checksum(const uint8_t *data, size_t size)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int bit;
    for (i = 0; i < size; i++) {
        if (i < CRC_OFFSET || i >= CRC_OFFSET + 4) crc ^= data[i];
        for (bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

uint32_t p2e_save_checksum(const P2eSaveFile *file)
{
    return checksum((const uint8_t *)file, sizeof *file);
}

int p2e_save_valid(const P2eSaveFile *file, int size, uint32_t game_id)
{
    return size == (int)sizeof *file && file->magic == P2E_SAVE_MAGIC && file->version == P2E_SAVE_VERSION &&
           file->game_id == game_id && file->var_count == P2E_SAVE_V1_VARS && file->checksum == p2e_save_checksum(file);
}

static uint64_t get64(const uint8_t *p)
{
    return get32(p) | ((uint64_t)get32(p + 4) << 32);
}

static void put64(uint8_t *p, uint64_t value)
{
    put32(p, (uint32_t)value);
    put32(p + 4, (uint32_t)(value >> 32));
}

static float get_float(const uint8_t *p)
{
    const uint32_t bits = get32(p);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static void put_float(uint8_t *p, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    put32(p, bits);
}

static uint32_t pool_tag(const P2eSceneHeader *scene, const P2eEntity *e, uint32_t index)
{
    const P2eTag *tags = (const P2eTag *)p2e_section(scene, P2E_SEC_TAG);
    uint32_t i;
    if (e->flags & P2E_ENTITY_ENABLED) return 0;
    for (i = 0; i < p2e_count(scene, P2E_SEC_TAG); i++)
        if (tags[i].entity == index) return tags[i].tag;
    return 0;
}

enum { MOTION_NONE, MOTION_PLAYER, MOTION_FPS, MOTION_MOVER };

static uint32_t motion_kind(const P2eSceneHeader *scene, uint32_t entity)
{
    const P2ePlayer *player = (const P2ePlayer *)p2e_section(scene, P2E_SEC_PLAYER);
    const P2eFpsPlayer *fps = (const P2eFpsPlayer *)p2e_section(scene, P2E_SEC_FPS_PLAYER);
    const P2eMover *movers = (const P2eMover *)p2e_section(scene, P2E_SEC_MOVER);
    uint32_t i;
    if (p2e_count(scene, P2E_SEC_PLAYER) && player->entity == entity) return MOTION_PLAYER;
    if (p2e_count(scene, P2E_SEC_FPS_PLAYER) && fps->entity == entity) return MOTION_FPS;
    for (i = 0; i < p2e_count(scene, P2E_SEC_MOVER); i++)
        if (movers[i].entity == entity) return MOTION_MOVER;
    return MOTION_NONE;
}

static void encode_entity(uint8_t *out, const P2eWorld *w, uint32_t i)
{
    const P2eEntity *e = &w->entities[i];
    const uint32_t motion = motion_kind(w->scene, i);
    float a = 0.0f, b = 0.0f;
    unsigned k;
    if (motion == MOTION_PLAYER) {
        a = w->player.velocity[0];
        b = w->player.velocity[1];
    } else if (motion == MOTION_FPS) {
        a = w->player.rise;
    } else if (motion == MOTION_MOVER) {
        a = w->time;
        b = w->activated[i];
    }
    put64(out, p2e_pak_entity_id(w->pak, w->scene_entry, i));
    for (k = 0; k < 3; k++) put_float(out + 8 + 4 * k, e->position[k]);
    for (k = 0; k < 4; k++) put_float(out + 20 + 4 * k, e->rotation[k]);
    put_float(out + 36, a);
    put_float(out + 40, b);
    put16(out + 44, w->health[2u * i]);
    put16(out + 46, w->health[2u * i + 1u]);
    put32(out + 48, (e->flags & P2E_ENTITY_ENABLED) | (motion << 1));
}

static int encode_snapshots(uint8_t *data, unsigned *end, const P2eWorld *w)
{
    const P2eEntity *original = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY);
    const P2eScriptInstance *scripts = (const P2eScriptInstance *)p2e_section(w->scene, P2E_SEC_SCRIPT);
    const unsigned types[] = {ENTITIES, SCRIPTS, SPAWNS};
    const unsigned limits[] = {P2E_SAVE_ENTITIES, P2E_SAVE_SCRIPTS, P2E_SAVE_SPAWNS};
    unsigned t;
    for (t = 0; t < sizeof types / sizeof types[0]; t++) {
        const unsigned type = types[t];
        const unsigned first = *end;
        const unsigned total = type == SCRIPTS ? p2e_count(w->scene, P2E_SEC_SCRIPT) : p2e_entity_count(w);
        unsigned i, marked = 0;
        *end += RECORD_BYTES;
        for (i = 0; i < total; i++) {
            const uint32_t entity = type == SCRIPTS ? scripts[i].entity : i;
            const uint32_t flags = original[entity].flags;
            const uint32_t version = flags >> P2E_ENTITY_STATE_SHIFT;
            const uint32_t tag = pool_tag(w->scene, &original[entity], entity);
            uint8_t *out = data + *end;
            if (type == SCRIPTS ? !version : !(flags & P2E_ENTITY_SAVED) || (!!tag != (type == SPAWNS))) continue;
            if (++marked > limits[t]) return 0;
            if (tag && (flags & P2E_ENTITY_SAVED) && !(w->entities[entity].flags & P2E_ENTITY_ENABLED))
                continue;
            if (type == SCRIPTS) {
                put64(out, p2e_pak_entity_id(w->pak, w->scene_entry, entity));
                put32(out + 8, scripts[i].behaviour);
                put32(out + 12, version);
                memcpy(out + 16, w->scripts[i].state.bytes, P2E_SCRIPT_STATE_BYTES);
                *end += P2E_SAVE_SCRIPT_BYTES;
            } else {
                encode_entity(out, w, entity);
                if (type == SPAWNS) put32(out + P2E_SAVE_ENTITY_BYTES, tag);
                *end += type == SPAWNS ? P2E_SAVE_SPAWN_BYTES : P2E_SAVE_ENTITY_BYTES;
            }
        }
        if (*end == first + RECORD_BYTES) {
            *end = first;
        } else {
            put16(data + first, type);
            put16(data + first + 2, *end - first - RECORD_BYTES);
        }
    }
    return 1;
}

static int encode(uint8_t data[SAVE_BYTES], const P2eWorld *w, uint32_t sequence)
{
    const P2eData *defs = &w->pak->game_data;
    const P2eGame *game = w->game;
    unsigned var_count = P2E_SAVE_V1_VARS;
    unsigned i, end;
    if (game) {
        for (i = P2E_VARS; i > P2E_SAVE_V1_VARS; --i) {
            if (game->var[i - 1u] != 0) {
                var_count = i;
                break;
            }
        }
    }
    end = HEADER_BYTES + RECORD_BYTES + 4u * var_count;
    put32(data, P2E_SAVE_MAGIC);
    put32(data + 4, P2E_SAVE_SCHEMA_VERSION);
    put32(data + 8, w->pak->header->game_id);
    put32(data + 12, sequence);
    put64(data + 16, w->pak->entries[w->scene_entry].asset_id);
    put16(data + HEADER_BYTES, VARIABLES);
    put16(data + HEADER_BYTES + 2, 4u * var_count);
    for (i = 0; i < var_count; ++i)
        put32(data + HEADER_BYTES + RECORD_BYTES + 4 * i, game ? (uint32_t)game->var[i] : 0);
    if (game && defs->header) {
        unsigned first = end;
        end += RECORD_BYTES;
        for (i = 0; i < defs->header->items; ++i) {
            unsigned slot = defs->items[i].slot;
            if (!game->inventory[i]) continue;
            put64(data + end, defs->items[i].key.id);
            data[end + 8] = game->inventory[i];
            data[end + 9] = (uint8_t)(slot && game->equipped[slot - 1] == i + 1);
            end += ITEM_BYTES;
        }
        put16(data + first, ITEMS);
        put16(data + first + 2, end - first - RECORD_BYTES);
        first = end;
        end += RECORD_BYTES;
        for (i = 0; i < defs->header->quests; ++i) {
            if (!game->stages[i]) continue;
            put64(data + end, defs->quests[i].key.id);
            data[end + 8] = game->stages[i];
            end += QUEST_BYTES;
        }
        put16(data + first, QUESTS);
        put16(data + first + 2, end - first - RECORD_BYTES);
    }
    if (w->scene && !encode_snapshots(data, &end, w)) return -P2E_SAVE_CAPACITY;
    put32(data + 24, end - HEADER_BYTES);
    put32(data + CRC_OFFSET, checksum(data, end));
    return (int)end;
}

typedef struct Records {
    const uint8_t *vars, *items, *quests;
    uint32_t var_bytes, item_bytes, quest_bytes;
    const uint8_t *snapshots[3];
    uint32_t snapshot_bytes[3];
} Records;

static int valid_state_record(const uint8_t *data, uint32_t bytes, uint32_t stride, uint32_t max)
{
    uint32_t i, j;
    if (bytes % stride || bytes / stride > max) return 0;
    for (i = 0; i < bytes; i += stride) {
        uint64_t id = get64(data + i);
        uint8_t value = data[i + 8];
        if (!id || !value ||
            (stride == ITEM_BYTES ? data[i + 9] > 1 : value > P2E_DATA_STAGES && value != 255)) return 0;
        for (j = 0; j < i; j += stride)
            if (get64(data + j) == id) return 0;
    }
    return 1;
}

static int valid_snapshots(const uint8_t *data, uint32_t bytes, uint32_t type)
{
    const uint32_t stride = type == ENTITIES ? P2E_SAVE_ENTITY_BYTES :
                            type == SCRIPTS ? P2E_SAVE_SCRIPT_BYTES : P2E_SAVE_SPAWN_BYTES;
    const uint32_t limit = type == ENTITIES ? P2E_SAVE_ENTITIES :
                            type == SCRIPTS ? P2E_SAVE_SCRIPTS : P2E_SAVE_SPAWNS;
    uint32_t i, j;
    if (!bytes || bytes % stride || bytes / stride > limit) return 0;
    for (i = 0; i < bytes; i += stride) {
        const uint8_t *record = data + i;
        if (!get64(record)) return 0;
        for (j = 0; j < i; j += stride)
            if (get64(data + j) == get64(record)) return 0;
        if (type == SCRIPTS) {
            if (!get32(record + 12) || get32(record + 12) > P2E_ENTITY_STATE_MAX) return 0;
        } else {
            float norm = 0.0f;
            for (j = 8; j < 44; j += 4) {
                const float value = get_float(record + j);
                if (!isfinite(value)) return 0;
                if (j >= 20 && j < 36) norm += value * value;
            }
            if (norm < 0.99f || norm > 1.01f || get16(record + 44) > get16(record + 46) ||
                get32(record + 48) > (MOTION_MOVER << 1 | 1) ||
                (type == SPAWNS && (!(get32(record + 48) & 1u) || !get32(record + 52)))) return 0;
        }
    }
    return 1;
}

/* Schema 2 allowed skippable records. Schemas 3 and 4 validate the entire
 * snapshot. Schema 4 trims trailing zero variables above 64 to keep small saves
 * to a single memory-card cluster while supporting up to P2E_VARS. */
static int read_records(const uint8_t *data, int size, uint32_t game_id, Records *out)
{
    uint32_t offset = HEADER_BYTES;
    uint32_t version, cap;
    memset(out, 0, sizeof *out);
    if (size < HEADER_BYTES) return 0;
    version = get32(data + 4);
    cap = version <= 2u ? 2048u : version == 3u ? 9600u : (uint32_t)P2E_SAVE_MAX_BYTES;
    if ((uint32_t)size > cap || get32(data) != P2E_SAVE_MAGIC ||
        get32(data + 8) != game_id || get32(data + CRC_OFFSET) != checksum(data, size)) return 0;
    if (version == P2E_SAVE_VERSION) {
        if (size != HEADER_BYTES + V1_VARIABLE_BYTES || get32(data + 24) != P2E_SAVE_V1_VARS) return 0;
        out->vars = data + HEADER_BYTES;
        out->var_bytes = V1_VARIABLE_BYTES;
        return 1;
    }
    if ((version != 2u && version != 3u && version != P2E_SAVE_SCHEMA_VERSION) ||
        get32(data + 24) != (uint32_t)size - HEADER_BYTES)
        return 0;
    while (offset < (uint32_t)size) {
        uint32_t type, bytes;
        if ((uint32_t)size - offset < RECORD_BYTES) return 0;
        type = get16(data + offset);
        bytes = get16(data + offset + 2);
        offset += RECORD_BYTES;
        if (bytes > (uint32_t)size - offset) return 0;
        if (type == VARIABLES) {
            const int ok = version >= 4u ? (bytes >= V1_VARIABLE_BYTES && bytes <= VARIABLE_BYTES && (bytes % 4u) == 0u)
                                         : (bytes == V1_VARIABLE_BYTES);
            if (out->vars || !ok) return 0;
            out->vars = data + offset;
            out->var_bytes = bytes;
        } else if (type == ITEMS) {
            if (out->items || !valid_state_record(data + offset, bytes, ITEM_BYTES, P2E_DATA_ITEMS)) return 0;
            out->items = data + offset;
            out->item_bytes = bytes;
        } else if (type == QUESTS) {
            if (out->quests || !valid_state_record(data + offset, bytes, QUEST_BYTES, P2E_DATA_QUESTS)) return 0;
            out->quests = data + offset;
            out->quest_bytes = bytes;
        } else if (version >= 3u) {
            uint32_t index = type - ENTITIES;
            if (type < ENTITIES || type > SPAWNS || out->snapshots[index] ||
                !valid_snapshots(data + offset, bytes, type)) return 0;
            out->snapshots[index] = data + offset;
            out->snapshot_bytes[index] = bytes;
        }
        offset += bytes;
    }
    return out->vars != NULL;
}

static void restore(P2eGame *game, const P2eData *defs, const Records *records)
{
    unsigned i, j, var_count = records->var_bytes / 4u;
    memset(game->var, 0, sizeof game->var);
    for (i = 0; i < var_count && i < P2E_VARS; ++i) {
        uint32_t bits = get32(records->vars + 4 * i);
        memcpy(game->var + i, &bits, sizeof bits);
    }
    memset(game->inventory, 0, sizeof game->inventory);
    memset(game->equipped, 0, sizeof game->equipped);
    memset(game->stages, 0, sizeof game->stages);
    game->saved_entity_bytes = records->snapshot_bytes[0];
    game->saved_script_bytes = records->snapshot_bytes[1];
    game->saved_spawn_bytes = records->snapshot_bytes[2];
    if (game->saved_entity_bytes) memcpy(game->saved_entities, records->snapshots[0], game->saved_entity_bytes);
    if (game->saved_script_bytes) memcpy(game->saved_scripts, records->snapshots[1], game->saved_script_bytes);
    if (game->saved_spawn_bytes) memcpy(game->saved_spawns, records->snapshots[2], game->saved_spawn_bytes);
    if (!defs->header) return;
    for (i = 0; i < records->item_bytes; i += ITEM_BYTES) {
        const uint8_t *record = records->items + i;
        const uint64_t id = get64(record);
        for (j = 0; j < defs->header->items; ++j) {
            const P2eDataItem *item = &defs->items[j];
            if (item->key.id != id) continue;
            game->inventory[j] = record[8] < item->maximum ? record[8] : item->maximum;
            if (record[9] && item->slot && !game->equipped[item->slot - 1])
                game->equipped[item->slot - 1] = (uint8_t)(j + 1);
            break;
        }
    }
    for (i = 0; i < records->quest_bytes; i += QUEST_BYTES) {
        const uint8_t *record = records->quests + i;
        const uint64_t id = get64(record);
        for (j = 0; j < defs->header->quests; ++j) {
            if (defs->quests[j].key.id != id) continue;
            if (record[8] == 255 || record[8] <= defs->quests[j].stages) game->stages[j] = record[8];
            break;
        }
    }
}

/* "slot0a.sav" */
static void file_name(char out[11], uint32_t slot, int copy)
{
    memcpy(out, "slot0a.sav", 11);
    out[4] = (char)('0' + slot);
    out[5] = (char)('a' + copy);
}

typedef struct Pair {
    uint64_t scene_id;
    uint32_t sequence, error;
    int newest, present, future;
} Pair;

static void read_pair(const P2eStorage *storage, const P2ePak *pak, uint32_t slot, Pair *pair,
                      uint8_t data[P2E_SAVE_READ_BYTES], P2eGame *state)
{
    char name[11];
    int copy;
    memset(pair, 0, sizeof *pair);
    pair->newest = -1;
    for (copy = 0; copy < 2; copy++) {
        Records records;
        uint32_t sequence, delta;
        int size;
        file_name(name, slot, copy);
        size = storage->read(storage->ctx, name, data, P2E_SAVE_READ_BYTES);
        if (size < 0) {
            if (!pair->error || size == -P2E_SAVE_NO_DEVICE) pair->error = 0u - (uint32_t)size;
            continue;
        }
        if (!size) continue;
        pair->present = 1;
        /* Even a newer schema too large for this reader must survive. */
        if (size >= 8 && get32(data) == P2E_SAVE_MAGIC && get32(data + 4) > P2E_SAVE_SCHEMA_VERSION) {
            pair->future = 1;
            continue;
        }
        if (!read_records(data, size, pak->header->game_id, &records)) continue;
        sequence = get32(data + 12);
        delta = sequence - pair->sequence;
        /* Equal or exactly half a range apart: keep A. */
        if (pair->newest >= 0 && (!delta || delta >= 0x80000000u)) continue;
        pair->newest = copy;
        pair->sequence = sequence;
        if (state) {
            pair->scene_id = get64(data + 16);
            restore(state, &pak->game_data, &records);
        }
    }
}

uint32_t p2e_save_slot(const P2eStorage *storage, const P2eWorld *w, uint32_t slot)
{
    Pair pair;
    uint8_t file[SAVE_BYTES], data[P2E_SAVE_READ_BYTES];
    char name[11];
    int result, size;
    if (!storage || !storage->read || !storage->write) return P2E_SAVE_NO_DEVICE;
    if (slot >= P2E_SAVE_SLOTS) return P2E_SAVE_IO_ERROR;
    read_pair(storage, w->pak, slot, &pair, data, NULL);
    /* An unreadable copy might be the newest. Never truncate it or a future save. */
    if (pair.error) return pair.error;
    if (pair.future) return P2E_SAVE_IO_ERROR;
    file_name(name, slot, pair.newest == 0 ? 1 : 0);
    size = encode(file, w, pair.sequence + 1u);
    if (size < 0) return 0u - (uint32_t)size;
    {
        Records records;
        if (!read_records(file, size, w->pak->header->game_id, &records)) return P2E_SAVE_CORRUPT;
    }
    result = storage->write(storage->ctx, name, file, size);
    if (result < 0) return 0u - (uint32_t)result;
    if (result != 0) return P2E_SAVE_IO_ERROR;
    result = storage->read(storage->ctx, name, data, P2E_SAVE_READ_BYTES);
    if (result < 0) return 0u - (uint32_t)result;
    if (result != size || memcmp(data, file, (size_t)size) != 0) return P2E_SAVE_IO_ERROR;
    return P2E_SAVE_OK;
}

static uint32_t check_snapshot_targets(const P2ePak *pak, uint32_t entry, const P2eGame *state)
{
    const P2eSceneHeader *scene = (const P2eSceneHeader *)p2e_pak_blob(pak, entry);
    const P2eEntity *entities = (const P2eEntity *)p2e_section(scene, P2E_SEC_ENTITY);
    const P2eScriptInstance *scripts = (const P2eScriptInstance *)p2e_section(scene, P2E_SEC_SCRIPT);
    const uint8_t *lists[] = {state->saved_entities, state->saved_spawns};
    const uint32_t counts[] = {state->saved_entity_bytes, state->saved_spawn_bytes};
    uint32_t t, i, j;
    float mover_time = -1.0f;
    for (t = 0; t < 2; t++) {
        const uint32_t stride = t ? P2E_SAVE_SPAWN_BYTES : P2E_SAVE_ENTITY_BYTES;
        for (i = 0; i < counts[t]; i += stride) {
            const uint8_t *record = lists[t] + i;
            const uint32_t entity = p2e_pak_entity_index(pak, entry, get64(record));
            const uint32_t motion = get32(record + 48) >> 1;
            if (entity == P2E_NONE || !(entities[entity].flags & P2E_ENTITY_SAVED) ||
                pool_tag(scene, &entities[entity], entity) != (t ? get32(record + 52) : 0) ||
                motion != motion_kind(scene, entity)) return P2E_SAVE_CORRUPT;
            if (motion == MOTION_MOVER) {
                const float time = get_float(record + 36), activated = get_float(record + 40);
                if (time < 0.0f || (mover_time >= 0.0f && mover_time != time) || activated < -1.0f ||
                    activated > time) return P2E_SAVE_CORRUPT;
                mover_time = time;
            }
        }
    }
    for (i = 0; i < state->saved_script_bytes; i += P2E_SAVE_SCRIPT_BYTES) {
        const uint8_t *record = state->saved_scripts + i;
        const uint32_t entity = p2e_pak_entity_index(pak, entry, get64(record));
        if (entity == P2E_NONE || (entities[entity].flags >> P2E_ENTITY_STATE_SHIFT) != get32(record + 12))
            return P2E_SAVE_STATE_VERSION;
        for (j = 0; j < p2e_count(scene, P2E_SEC_SCRIPT); j++)
            if (scripts[j].entity == entity && scripts[j].behaviour == get32(record + 8)) break;
        if (j == p2e_count(scene, P2E_SEC_SCRIPT)) return P2E_SAVE_STATE_VERSION;
        if ((entities[entity].flags & P2E_ENTITY_SAVED) && pool_tag(scene, &entities[entity], entity)) {
            for (j = 0; j < state->saved_spawn_bytes; j += P2E_SAVE_SPAWN_BYTES)
                if (get64(state->saved_spawns + j) == get64(record)) break;
            if (j == state->saved_spawn_bytes) return P2E_SAVE_CORRUPT;
        }
    }
    return P2E_SAVE_OK;
}

static void apply_entity(P2eWorld *w, const uint8_t *record)
{
    const uint32_t entity = p2e_pak_entity_index(w->pak, w->scene_entry, get64(record));
    const uint32_t bits = get32(record + 48);
    const uint32_t motion = bits >> 1;
    const float a = get_float(record + 36), b = get_float(record + 40);
    P2eEntity *e = &w->entities[entity];
    uint32_t k;
    for (k = 0; k < 3; k++) e->position[k] = get_float(record + 8 + 4 * k);
    for (k = 0; k < 4; k++) e->rotation[k] = get_float(record + 20 + 4 * k);
    e->flags = (e->flags & ~P2E_ENTITY_ENABLED) | (bits & 1u);
    w->health[2u * entity] = (uint16_t)get16(record + 44);
    w->health[2u * entity + 1] = (uint16_t)get16(record + 46);
    for (k = 0; k < p2e_count(w->scene, P2E_SEC_SCRIPT); k++)
        if (w->scripts[k].entity == entity) w->scripts[k].flags |= P2E_SCRIPT_RESTORED_HEALTH;
    if (motion == MOTION_PLAYER) {
        w->player.velocity[0] = a;
        w->player.velocity[1] = b;
    } else if (motion == MOTION_FPS) {
        const float *q = e->rotation;
        w->player.rise = a;
        w->player.yaw = atan2f(2.0f * (q[0] * q[2] + q[1] * q[3]), 1.0f - 2.0f * (q[0] * q[0] + q[1] * q[1]));
        w->player.pitch = asinf(p2e_clamp(2.0f * (q[0] * q[3] - q[1] * q[2]), -1.0f, 1.0f));
    } else if (motion == MOTION_MOVER) {
        w->time = a;
        w->activated[entity] = b;
    }
}

void p2e_save_apply(P2eWorld *w)
{
    P2eGame *game = w->game;
    uint32_t i, j;
    if (!game || !game->saved_scene) return;
    if (game->saved_scene == w->pak->entries[w->scene_entry].asset_id) {
        for (i = 0; i < game->saved_spawn_bytes; i += P2E_SAVE_SPAWN_BYTES)
            apply_entity(w, game->saved_spawns + i);
        for (i = 0; i < game->saved_entity_bytes; i += P2E_SAVE_ENTITY_BYTES)
            apply_entity(w, game->saved_entities + i);
        for (i = 0; i < game->saved_script_bytes; i += P2E_SAVE_SCRIPT_BYTES) {
            const uint8_t *record = game->saved_scripts + i;
            const uint32_t entity = p2e_pak_entity_index(w->pak, w->scene_entry, get64(record));
            for (j = 0; j < p2e_count(w->scene, P2E_SEC_SCRIPT); j++) {
                P2eScript *script = &w->scripts[j];
                if (script->entity != entity) continue;
                memcpy(script->state.bytes, record + 16, P2E_SCRIPT_STATE_BYTES);
                script->flags |= P2E_SCRIPT_RESTORED;
                break;
            }
        }
        p2e_update_transforms(w);
    }
    game->saved_scene = 0;
    game->saved_entity_bytes = game->saved_script_bytes = game->saved_spawn_bytes = 0;
}

uint32_t p2e_load_slot(const P2eStorage *storage, const P2ePak *pak, uint32_t slot, P2eGame *game, uint32_t *scene_entry)
{
    Pair pair;
    uint8_t data[P2E_SAVE_READ_BYTES];
    P2eGame state;
    uint32_t i;
    if (!storage || !storage->read) return P2E_SAVE_NO_DEVICE;
    if (slot >= P2E_SAVE_SLOTS) return P2E_SAVE_IO_ERROR;
    read_pair(storage, pak, slot, &pair, data, &state);
    if (pair.error == P2E_SAVE_NO_DEVICE) return pair.error;
    if (pair.newest < 0) {
        if (pair.error) return pair.error;
        return pair.present ? P2E_SAVE_CORRUPT : P2E_SAVE_EMPTY;
    }
    /* A removed scene falls back to startup with the portable progress. */
    for (i = 0; i < pak->header->asset_count; i++)
        if (pak->entries[i].type == P2E_ASSET_SCENE && pak->entries[i].asset_id == pair.scene_id) break;
    if (i < pak->header->asset_count && (state.saved_entity_bytes || state.saved_script_bytes || state.saved_spawn_bytes)) {
        const uint32_t status = check_snapshot_targets(pak, i, &state);
        if (status != P2E_SAVE_OK) return status;
        game->saved_scene = pair.scene_id;
        game->saved_entity_bytes = state.saved_entity_bytes;
        game->saved_script_bytes = state.saved_script_bytes;
        game->saved_spawn_bytes = state.saved_spawn_bytes;
        memcpy(game->saved_entities, state.saved_entities, state.saved_entity_bytes);
        memcpy(game->saved_scripts, state.saved_scripts, state.saved_script_bytes);
        memcpy(game->saved_spawns, state.saved_spawns, state.saved_spawn_bytes);
    } else {
        game->saved_scene = 0;
        game->saved_entity_bytes = game->saved_script_bytes = game->saved_spawn_bytes = 0;
    }
    memcpy(game->var, state.var, sizeof game->var);
    memcpy(game->inventory, state.inventory, sizeof game->inventory);
    memcpy(game->equipped, state.equipped, sizeof game->equipped);
    memcpy(game->stages, state.stages, sizeof game->stages);
    *scene_entry = i < pak->header->asset_count ? i : pak->header->startup_scene;
    return P2E_SAVE_OK;
}

void p2e_save_service(P2eWorld *w, const P2eStorage *storage)
{
    P2eGame *game = w->game;
    if (!game || game->request == P2E_REQUEST_NONE) return;
    if (game->request == P2E_REQUEST_SAVE) {
        game->status = p2e_save_slot(storage, w, game->slot);
        game->save_cooldown = 1.0f;
        p2e_send(w, P2E_NONE, P2E_EVENT_SAVED, (int32_t)game->status);
    } else {
        uint32_t scene = P2E_NONE;
        game->status = p2e_load_slot(storage, w->pak, game->slot, game, &scene);
        if (game->status == P2E_SAVE_OK) {
            w->next_scene = scene;
            w->pending_scene = P2E_NONE;
        } else {
            p2e_send(w, P2E_NONE, P2E_EVENT_NOT_LOADED, (int32_t)game->status);
        }
    }
    game->request = P2E_REQUEST_NONE;
}
