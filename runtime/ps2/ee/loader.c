#include "crash.h"
#include "loader.h"
#include "audio.h"
#include "boot.h"
#include "p2e_features.h"

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <kernel.h>
#include <timer.h>

// The stream gets the device between chunks. Positions in the PAK are multiples
// of 2048 and so is this, so a disc is read in whole sectors.
enum { CHUNK = 32 * 1024, READ_TRIES = 3 };

static unsigned char data[P2E_MAX_PAK_BYTES] ALIGNED(64);
static uint32_t group_base, group_offset, group_size, group_scene;
static char message[160];

// The loader reads these words through a volatile-qualified pointer so the
// linker keeps the named section even with --gc-sections.
static const uint32_t pak_build[] __attribute__((used, section(P2E_ELF_PAK_SECTION))) = {
    P2E_ELF_PAK_MAGIC,
    P2E_FORMAT_VERSION,
    (P2E_FEATURE_2D ? P2E_MODULE_2D : 0u) | (P2E_FEATURE_3D ? P2E_MODULE_3D : 0u) |
    (P2E_FEATURE_AUDIO ? P2E_MODULE_AUDIO : 0u) | (P2E_FEATURE_MUSIC_STREAM ? P2E_MODULE_MUSIC_STREAM : 0u) |
    (P2E_FEATURE_SKINNING ? P2E_MODULE_SKINNING : 0u) | (P2E_FEATURE_SECTORS ? P2E_MODULE_SECTORS : 0u) |
    (P2E_FEATURE_PARTICLES ? P2E_MODULE_PARTICLES : 0u) | (P2E_FEATURE_VEHICLES ? P2E_MODULE_VEHICLES : 0u)
};
P2E_STATIC_ASSERT(elf_pak_marker, sizeof pak_build == P2E_ELF_PAK_SIZE);

// The main thread's use of the device: the music stream waits.
static void music_lock(int lock) { audio_lock(lock); }

// Opens GAME.PAK at `position` and reports its length. The stream stays off.
static const char *open_at(int *fd, off_t *end, uint32_t position)
{
    const char *error = boot_open_pak(fd);
    if (error) return error;
    *end = lseek(*fd, 0, SEEK_END);
    if (*end < 0 || (uint64_t)*end > P2E_MAX_FILE_BYTES ||
        lseek(*fd, position, SEEK_SET) != (off_t)position) {
        close(*fd);
        *fd = -1;
        return "Unreadable or oversized GAME.PAK";
    }
    return NULL;
}

// Fills `to` with [offset, offset + size) of the file. The initial header
// probe (length != NULL) accepts a shorter file so its version can be checked.
// A failed read reopens the file, a bounded number of times; a caller that must
// not print counts them in `retries`. `lock` is taken around each use of the device.
static const char *read_part(uint32_t offset, void *to, uint32_t size, uint32_t *length,
                             void (*lock)(int), unsigned *retries)
{
    int fd = -1;
    off_t end = -1;
    lock(1);
    const char *error = open_at(&fd, &end, offset);
    lock(0);
    if (!error && length && (uint32_t)end < size) size = (uint32_t)end;
    uint32_t done = 0;
    unsigned failures = 0;
    while (!error && done < size) {
        uint32_t bytes = size - done > CHUNK ? CHUNK : size - done;
        lock(1);
        ssize_t n = read(fd, (unsigned char *)to + done, bytes);
        if (n > 0) {
            done += n;
            failures = 0;
        } else if (offset + done >= (uint64_t)end) {
            error = "Incomplete GAME.PAK read";
        } else if (++failures == READ_TRIES) {
            error = "GAME.PAK read failed after 3 attempts";
        } else {
            if (retries) ++*retries;
            else printf("P2E read retry offset=%u\n", (unsigned)(offset + done));
            close(fd);
            fd = -1;
            error = open_at(&fd, &end, offset + done);
        }
        lock(0);
    }
    if (fd >= 0) {
        lock(1);
        if (close(fd) < 0 && !error) error = "Incomplete GAME.PAK read";
        lock(0);
    }
    if (length) *length = end < 0 ? 0 : (uint32_t)end;
    return error;
}

#if P2E_FEATURE_SECTORS
const char *loader_read(uint32_t offset, void *to, uint32_t size, void (*lock)(int), unsigned *retries)
{
    return read_part(offset, to, size, NULL, lock, retries);
}

unsigned char *loader_tail(size_t *free_bytes)
{
    size_t used = ((size_t)group_base + group_size + 63u) & ~(size_t)63u;
    if (used > sizeof data) used = sizeof data;
    *free_bytes = sizeof data - used;
    return data + used;
}
#endif

const char *loader_open(P2ePak *pak)
{
    const P2ePakHeader *header = (const P2ePakHeader *)data;
    const volatile uint32_t *build = pak_build;
    uint32_t length = 0;
    const char *error = read_part(0, data, sizeof *header, &length, music_lock, NULL);
    if (error) return error;
    if (length < 8u || header->magic != P2E_PAK_MAGIC) return "GAME.PAK is not a game PAK";
    if (header->version != build[1]) return "GAME.PAK has an unsupported format version";
    if (length < sizeof *header) return "GAME.PAK is truncated or its header is damaged";
    uint32_t resident = header->resident_size, total = header->total_size;
    if (resident < sizeof *header || resident > total || total > length)
        return "GAME.PAK is truncated or its header is damaged";
    if (resident > sizeof data) {
        snprintf(message, sizeof message, "GAME.PAK resident data needs %u KiB of %u KiB",
                 (unsigned)(resident / 1024 + 1), (unsigned)(sizeof data / 1024));
        return message;
    }
    // The loader would call such a PAK damaged: say what it really is.
    if (header->required_modules & P2E_MODULE_SECTORS & ~build[2])
        return "GAME.PAK needs features missing from this build";
    error = read_part(0, data, resident, NULL, music_lock, NULL);
    if (error) return error;
    FlushCache(0);
    P2eResult result = p2e_pak_open(pak, data, resident);
    if (result != P2E_OK) return p2e_result_string(result);
    if (!p2e_pak_supported(pak, build[2])) return "GAME.PAK needs features missing from this build";
    group_base = (resident + 63u) & ~63u;
    return NULL;
}

const char *loader_scene(P2ePak *pak, uint32_t scene_entry)
{
    uint32_t offset, size;
    p2e_pak_scene_group(pak, scene_entry, &offset, &size);
    if (offset == group_offset && size == group_size) return NULL;
    if (group_size)
        printf("P2E group release scene=%u offset=%u bytes=%u\n", (unsigned)group_scene,
               (unsigned)group_offset, (unsigned)group_size);
    group_offset = group_size = 0;
    if (size > sizeof data || group_base > sizeof data - size) {
        snprintf(message, sizeof message,
                 "Scene %u does not fit: resident %u KiB plus group %u KiB of %u KiB",
                 (unsigned)scene_entry, (unsigned)(group_base / 1024), (unsigned)(size / 1024),
                 (unsigned)(sizeof data / 1024));
        return message;
    }
    // Leave no line of the old group in the data cache, before or after.
    FlushCache(0);
    u64 start = GetTimerSystemTime();
    if (size) {
        const char *error = read_part(offset, data + group_base, size, NULL, music_lock, NULL);
        if (error) return error;
        FlushCache(0);
    }
    P2eResult result = p2e_pak_load_group(pak, scene_entry, data + group_base);
    if (result != P2E_OK) return p2e_result_string(result);
    group_offset = offset;
    group_size = size;
    group_scene = scene_entry;
    crash.asset = scene_entry;
    if (size)
        printf("P2E group load scene=%u offset=%u bytes=%u us=%u\n", (unsigned)scene_entry,
               (unsigned)offset, (unsigned)size,
               (unsigned)((GetTimerSystemTime() - start) * 1000000 / kBUSCLK));
    return NULL;
}

size_t loader_bytes(void)
{
    return group_base + group_size;
}

size_t loader_capacity(void)
{
    return sizeof data;
}
