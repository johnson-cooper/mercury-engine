/* Save layout, checksum and two-file recovery (p2e/save.h). */
#include <string.h>
#include "p2e/game.h"
#include "p2e/save.h"

enum {
    HEADER_BYTES = 32, CRC_OFFSET = 28, RECORD_BYTES = 4,
    VARIABLES = 1, VARIABLE_BYTES = 4 * P2E_VARS,
    ITEMS = 2, ITEM_BYTES = 10, QUESTS = 3, QUEST_BYTES = 9,
    BASE_BYTES = HEADER_BYTES + RECORD_BYTES + VARIABLE_BYTES,
    SAVE_BYTES = BASE_BYTES + 2 * RECORD_BYTES + ITEM_BYTES * P2E_DATA_ITEMS + QUEST_BYTES * P2E_DATA_QUESTS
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

/* Both versions use the same CRC field. Never need a second copy to clear it. */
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
           file->game_id == game_id && file->var_count == P2E_VARS && file->checksum == p2e_save_checksum(file);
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

static int encode(uint8_t data[SAVE_BYTES], const P2eWorld *w, uint32_t sequence)
{
    const P2eData *defs = &w->pak->game_data;
    const P2eGame *game = w->game;
    unsigned i, end = BASE_BYTES;
    put32(data, P2E_SAVE_MAGIC);
    put32(data + 4, P2E_SAVE_SCHEMA_VERSION);
    put32(data + 8, w->pak->header->game_id);
    put32(data + 12, sequence);
    put64(data + 16, w->pak->entries[w->scene_entry].asset_id);
    put16(data + HEADER_BYTES, VARIABLES);
    put16(data + HEADER_BYTES + 2, VARIABLE_BYTES);
    for (i = 0; i < P2E_VARS; ++i)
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
    put32(data + 24, end - HEADER_BYTES);
    put32(data + CRC_OFFSET, checksum(data, end));
    return (int)end;
}

typedef struct Records {
    const uint8_t *vars, *items, *quests;
    uint32_t item_bytes, quest_bytes;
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

/* Validate every record before using a copy. Unknown types are skippable. */
static int read_records(const uint8_t *data, int size, uint32_t game_id, Records *out)
{
    uint32_t offset = HEADER_BYTES;
    memset(out, 0, sizeof *out);
    if (size < HEADER_BYTES || size > P2E_SAVE_MAX_BYTES || get32(data) != P2E_SAVE_MAGIC ||
        get32(data + 8) != game_id || get32(data + CRC_OFFSET) != checksum(data, size)) return 0;
    if (get32(data + 4) == P2E_SAVE_VERSION) {
        if (size != HEADER_BYTES + VARIABLE_BYTES || get32(data + 24) != P2E_VARS) return 0;
        out->vars = data + HEADER_BYTES;
        return 1;
    }
    if (get32(data + 4) != P2E_SAVE_SCHEMA_VERSION || get32(data + 24) != (uint32_t)size - HEADER_BYTES)
        return 0;
    while (offset < (uint32_t)size) {
        uint32_t type, bytes;
        if ((uint32_t)size - offset < RECORD_BYTES) return 0;
        type = get16(data + offset);
        bytes = get16(data + offset + 2);
        offset += RECORD_BYTES;
        if (bytes > (uint32_t)size - offset) return 0;
        if (type == VARIABLES) {
            if (out->vars || bytes != VARIABLE_BYTES) return 0;
            out->vars = data + offset;
        } else if (type == ITEMS) {
            if (out->items || !valid_state_record(data + offset, bytes, ITEM_BYTES, P2E_DATA_ITEMS)) return 0;
            out->items = data + offset;
            out->item_bytes = bytes;
        } else if (type == QUESTS) {
            if (out->quests || !valid_state_record(data + offset, bytes, QUEST_BYTES, P2E_DATA_QUESTS)) return 0;
            out->quests = data + offset;
            out->quest_bytes = bytes;
        }
        offset += bytes;
    }
    return out->vars != NULL;
}

static void restore(P2eGame *game, const P2eData *defs, const Records *records)
{
    unsigned i, j;
    for (i = 0; i < P2E_VARS; ++i) {
        uint32_t bits = get32(records->vars + 4 * i);
        memcpy(game->var + i, &bits, sizeof bits);
    }
    memset(game->inventory, 0, sizeof game->inventory);
    memset(game->equipped, 0, sizeof game->equipped);
    memset(game->stages, 0, sizeof game->stages);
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
    result = storage->write(storage->ctx, name, file, size);
    if (result < 0) return 0u - (uint32_t)result;
    if (result != 0) return P2E_SAVE_IO_ERROR;
    result = storage->read(storage->ctx, name, data, P2E_SAVE_READ_BYTES);
    if (result < 0) return 0u - (uint32_t)result;
    if (result != size || memcmp(data, file, (size_t)size) != 0) return P2E_SAVE_IO_ERROR;
    return P2E_SAVE_OK;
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
    memcpy(game->var, state.var, sizeof game->var);
    memcpy(game->inventory, state.inventory, sizeof game->inventory);
    memcpy(game->equipped, state.equipped, sizeof game->equipped);
    memcpy(game->stages, state.stages, sizeof game->stages);
    /* A scene removed since the save: resume at the start, keeping the variables. */
    *scene_entry = pak->header->startup_scene;
    for (i = 0; i < pak->header->asset_count; i++)
        if (pak->entries[i].type == P2E_ASSET_SCENE && pak->entries[i].asset_id == pair.scene_id) *scene_entry = i;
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
