/* Save layout, checksum and two-file recovery (p2e/save.h). */
#include <string.h>
#include "p2e/game.h"
#include "p2e/save.h"

static uint32_t crc32(const uint8_t *data, size_t size)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int bit;
    for (i = 0; i < size; i++) {
        crc ^= data[i];
        for (bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

uint32_t p2e_save_checksum(const P2eSaveFile *file)
{
    P2eSaveFile copy = *file;
    copy.checksum = 0;
    return crc32((const uint8_t *)&copy, sizeof copy);
}

int p2e_save_valid(const P2eSaveFile *file, int size, uint32_t game_id)
{
    return size == (int)sizeof *file && file->magic == P2E_SAVE_MAGIC && file->version == P2E_SAVE_VERSION &&
           file->game_id == game_id && file->var_count == P2E_VARS && file->checksum == p2e_save_checksum(file);
}

/* "slot0a.sav" */
static void file_name(char out[11], uint32_t slot, int copy)
{
    memcpy(out, "slot0a.sav", 11);
    out[4] = (char)('0' + slot);
    out[5] = (char)('a' + copy);
}

typedef struct Pair {
    P2eSaveFile file[2];
    int size[2]; /* bytes read, 0 missing, or a negated status */
    int newest;  /* index of the valid file with the highest sequence, or -1 */
} Pair;

static void read_pair(const P2eStorage *storage, uint32_t game_id, uint32_t slot, Pair *pair)
{
    char name[11];
    int copy;
    pair->newest = -1;
    for (copy = 0; copy < 2; copy++) {
        file_name(name, slot, copy);
        memset(&pair->file[copy], 0, sizeof pair->file[copy]);
        pair->size[copy] = storage->read(storage->ctx, name, &pair->file[copy], (int)sizeof pair->file[copy]);
        if (p2e_save_valid(&pair->file[copy], pair->size[copy], game_id) &&
            (pair->newest < 0 || pair->file[copy].sequence > pair->file[pair->newest].sequence))
            pair->newest = copy;
    }
}

static int no_device(const Pair *pair)
{
    return pair->size[0] == -P2E_SAVE_NO_DEVICE || pair->size[1] == -P2E_SAVE_NO_DEVICE;
}

uint32_t p2e_save_slot(const P2eStorage *storage, const P2eWorld *w, uint32_t slot)
{
    Pair pair;
    P2eSaveFile file, check;
    char name[11];
    int target, result;
    if (!storage) return P2E_SAVE_NO_DEVICE;
    if (slot >= P2E_SAVE_SLOTS) return P2E_SAVE_IO_ERROR;
    read_pair(storage, w->pak->header->game_id, slot, &pair);
    if (no_device(&pair)) return P2E_SAVE_NO_DEVICE;
    target = pair.newest == 0 ? 1 : 0; /* never the newest good one */
    memset(&file, 0, sizeof file);
    file.magic = P2E_SAVE_MAGIC;
    file.version = P2E_SAVE_VERSION;
    file.game_id = w->pak->header->game_id;
    file.sequence = pair.newest < 0 ? 1u : pair.file[pair.newest].sequence + 1u;
    file.scene_id = w->pak->entries[w->scene_entry].asset_id;
    file.var_count = P2E_VARS;
    if (w->game) memcpy(file.var, w->game->var, sizeof file.var);
    file.checksum = p2e_save_checksum(&file);
    file_name(name, slot, target);
    result = storage->write(storage->ctx, name, &file, (int)sizeof file);
    if (result < 0) return (uint32_t)-result;
    /* Read back: a full or failing card can accept a write and keep less. */
    result = storage->read(storage->ctx, name, &check, (int)sizeof check);
    if (result != (int)sizeof check || memcmp(&check, &file, sizeof file) != 0)
        return result < 0 ? (uint32_t)-result : (uint32_t)P2E_SAVE_IO_ERROR;
    return P2E_SAVE_OK;
}

uint32_t p2e_load_slot(const P2eStorage *storage, const P2ePak *pak, uint32_t slot, P2eGame *game, uint32_t *scene_entry)
{
    Pair pair;
    const P2eSaveFile *file;
    uint32_t i;
    if (!storage) return P2E_SAVE_NO_DEVICE;
    if (slot >= P2E_SAVE_SLOTS) return P2E_SAVE_IO_ERROR;
    read_pair(storage, pak->header->game_id, slot, &pair);
    if (no_device(&pair)) return P2E_SAVE_NO_DEVICE;
    if (pair.newest < 0) {
        if (pair.size[0] < 0) return (uint32_t)-pair.size[0];
        if (pair.size[1] < 0) return (uint32_t)-pair.size[1];
        return pair.size[0] == 0 && pair.size[1] == 0 ? P2E_SAVE_EMPTY : P2E_SAVE_CORRUPT;
    }
    file = &pair.file[pair.newest];
    memcpy(game->var, file->var, sizeof game->var);
    /* A scene removed since the save: resume at the start, keeping the variables. */
    *scene_entry = pak->header->startup_scene;
    for (i = 0; i < pak->header->asset_count; i++)
        if (pak->entries[i].type == P2E_ASSET_SCENE && pak->entries[i].asset_id == file->scene_id) *scene_entry = i;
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
