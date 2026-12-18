#include "card.h"
#include "p2e_features.h"
#if P2E_FEATURE_SAVE
#include "audio.h"
#include "boot.h"
#include "sectors.h"
#include "icon.h"

#include <stdio.h>
#include <string.h>
#include <kernel.h>
#include <libmc.h>
// mcOpen passes flags straight to MCMAN. Newlib's O_RDONLY is zero.
#define NEWLIB_PORT_AWARE
#include <io_common.h>

enum { PATH_BYTES = 64, RPC_ERROR = -1000 };
static char directory[16];
static const char *title;
// Keep the last DMA cache line private even for the trailing-byte probe.
static unsigned char buffer[(P2E_SAVE_READ_BYTES + 63) & ~63] ALIGNED(64);

// A failed submission has no pending command and no MCMAN result.
static int finish(int submitted)
{
    int result;
    if (submitted != 0 || mcSync(MC_WAIT, NULL, &result) != 1) return RPC_ERROR;
    return result;
}

static int failure(int result)
{
    switch (result) {
    case sceMcResChangedCard:
    case sceMcResNoFormat:
    case sceMcResFailDetect:
    case sceMcResFailDetect2:
    case sceMcResFailAuth:
    case sceMcResFailResetAuth:
        return -P2E_SAVE_NO_DEVICE;
    case sceMcResFullDevice:
        return -P2E_SAVE_FULL;
    default:
        return -P2E_SAVE_IO_ERROR;
    }
}

// Probe on demand so inserting a card after boot works. With rom0:MCSERV the
// format flag is synthesized, so check the actual RPC result instead.
static int probe(int *available)
{
    int type = MC_TYPE_NONE;
    int result = finish(mcGetInfo(0, 0, &type, available, NULL));
    if (result == RPC_ERROR) return -P2E_SAVE_IO_ERROR;
    if (type != MC_TYPE_PS2 || result == sceMcResNoFormat) return -P2E_SAVE_NO_DEVICE;
    if (result < 0 && result != sceMcResChangedCard) return failure(result);
    return 0;
}

static int open_file(const char *name, int flags)
{
    char path[PATH_BYTES];
    int n = snprintf(path, sizeof path, "%s/%s", directory, name);
    if (n < 0 || n >= (int)sizeof path) return RPC_ERROR;
    return finish(mcOpen(0, 0, path, flags));
}

static int load_file(void *ctx, const char *name, void *data, int capacity)
{
    (void)ctx;
    if (capacity <= 0 || capacity > P2E_SAVE_READ_BYTES) return -P2E_SAVE_IO_ERROR;
    int error = probe(NULL);
    if (error) return error;
    int fd = open_file(name, FIO_O_RDONLY);
    if (fd == sceMcResNoEntry) return 0;
    if (fd < 0) return failure(fd);
    int bytes = finish(mcRead(fd, buffer, capacity));
    int closed = finish(mcClose(fd));
    if (bytes < 0 || bytes > capacity) return failure(bytes);
    if (closed < 0) return failure(closed);
    memcpy(data, buffer, bytes);
    return bytes;
}

static int write_file(const char *name, const void *data, int size)
{
    int fd = open_file(name, FIO_O_WRONLY | FIO_O_CREAT | FIO_O_TRUNC);
    if (fd < 0) return failure(fd);
    int bytes = finish(mcWrite(fd, data, size));
    int closed = finish(mcClose(fd));
    if (bytes < 0) return failure(bytes);
    if (closed < 0) return failure(closed);
    return bytes == size ? 0 : -P2E_SAVE_IO_ERROR;
}

static int ensure_directory(int available, int bytes)
{
    static sceMcTblGetDir entry;
    static mcIcon info ALIGNED(64);
    int found = finish(mcGetDir(0, 0, directory, 0, 1, &entry));
    if (found == 0 || found == sceMcResNoEntry) {
        // Three directory clusters for five entries, plus two one-cluster icons
        // and the actual first save copy. The card also checks each allocation.
        if (available < 5 + (bytes + 1023) / 1024) return -P2E_SAVE_FULL;
        int result = finish(mcMkDir(0, 0, directory));
        if (result < 0) return failure(result);
    } else {
        if (found < 0) return failure(found);
        if (!(entry.AttrFile & MC_ATTR_SUBDIR)) return -P2E_SAVE_IO_ERROR;
        // Write icon.sys last. Its full size marks a completed directory,
        // including when retrying after a failed or interrupted first save.
        char path[PATH_BYTES];
        snprintf(path, sizeof path, "%s/icon.sys", directory);
        found = finish(mcGetDir(0, 0, path, 0, 1, &entry));
        if (found < 0 && found != sceMcResNoEntry) return failure(found);
        if (found > 0 && entry.FileSizeByte == sizeof info) return 0;
    }
    int error = write_file(ICON_NAME, &crystal, sizeof crystal);
    if (error) return error;
    icon_info(&info, title);
    return write_file("icon.sys", &info, sizeof info);
}

static int store_file(void *ctx, const char *name, const void *data, int size)
{
    (void)ctx;
    if (size <= 0 || size > P2E_SAVE_MAX_BYTES) return -P2E_SAVE_IO_ERROR;
    int available = 0;
    int error = probe(&available);
    if (!error) error = ensure_directory(available, size);
    if (error) return error;
    memcpy(buffer, data, size);
    return write_file(name, buffer, size);
}

// When the game runs from the card, the music stream reads it too: keep it off
// the card for the length of a save. It plays on from its buffers.
static int read_save(void *ctx, const char *name, void *data, int capacity)
{
    if (boot_on_card()) sectors_device(1), audio_lock(1);
    int result = load_file(ctx, name, data, capacity);
    if (boot_on_card()) audio_lock(0), sectors_device(0);
    return result;
}

static int write_save(void *ctx, const char *name, const void *data, int size)
{
    if (boot_on_card()) sectors_device(1), audio_lock(1);
    int result = store_file(ctx, name, data, size);
    if (boot_on_card()) audio_lock(0), sectors_device(0);
    return result;
}

const P2eStorage *card_init(const P2ePakHeader *header)
{
    static const P2eStorage storage = {NULL, read_save, write_save};
    if (!boot_load_card_modules() || mcInit(MC_TYPE_MC) < 0) {
        printf("P2E card service unavailable\n");
        return NULL;
    }
    snprintf(directory, sizeof directory, "/P2E-%08X", (unsigned)header->game_id);
    title = header->title;
    return &storage;
}
#endif
