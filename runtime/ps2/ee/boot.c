#include "boot.h"

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <kernel.h>
#include <timer.h>
#include <delaythread.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <sbv_patches.h>
#include "iomanx_irx.h"
#include "bdm_irx.h"
#include "bdmfs_fatfs_irx.h"
#include "usbd_irx.h"
#include "usbmass_bd_irx.h"

enum { RESET_SECONDS = 5, DEVICE_SECONDS = 10, RETRY_US = 100000, PATH_BYTES = 256 };
typedef enum { RESIDENT, USB, CARD } Device;

static Device device;
static const char *elf_argument = "(no launch path)";
static char elf_path[PATH_BYTES], pak_path[PATH_BYTES] = "GAME.PAK";
static int sio2_loaded, mcman_loaded;

static Device classify(const char *path)
{
    if (!strncmp(path, "mass", 4) &&
        (path[4] == ':' || (path[4] >= '0' && path[4] <= '9' && path[5] == ':')))
        return USB;
    if (!strncmp(path, "mc", 2) && (path[2] == '0' || path[2] == '1') && path[3] == ':')
        return CARD;
    return RESIDENT;
}

// "mass:DIR\game.elf" -> elf_path "mass:/DIR/game.elf", pak_path "mass:/DIR/GAME.PAK".
static int build_paths(const char *argument)
{
    const char *colon = strchr(argument, ':');
    int prefix = colon - argument + 1;
    const char *rest = colon + 1;
    while (*rest == '/' || *rest == '\\') ++rest;
    int length = snprintf(elf_path, sizeof elf_path, "%.*s/%s", prefix, argument, rest);
    if (length < 0 || length >= (int)sizeof elf_path) return 0;
    for (char *p = elf_path; *p; ++p)
        if (*p == '\\') *p = '/';
    const char *slash = strrchr(elf_path, '/');
    int directory = slash - elf_path + 1;
    length = snprintf(pak_path, sizeof pak_path, "%.*sGAME.PAK", directory, elf_path);
    return length >= 0 && length < (int)sizeof pak_path;
}

static int expired(u64 deadline)
{
    return GetTimerSystemTime() >= deadline;
}

static u64 deadline_in(unsigned seconds)
{
    return GetTimerSystemTime() + (u64)seconds * kBUSCLK;
}

static int reset_iop(void)
{
    SifExitIopHeap();
    SifLoadFileExit();
    sceSifExitRpc();
    u64 deadline = deadline_in(RESET_SECONDS);
    while (!SifIopReset("", 0))
        if (expired(deadline)) return 0;
    while (!SifIopSync())
        if (expired(deadline)) return 0;
    sceSifInitRpc(0);
    SifLoadFileInit();
    SifInitIopHeap();
    return 1;
}

static int load_embedded(void *irx, unsigned bytes)
{
    int status = -1;
    // 1 is MODULE_NO_RESIDENT_END: the module started and gave up.
    return SifExecModuleBuffer(irx, bytes, 0, NULL, &status) >= 0 && status != 1;
}

static int load_sio2(void)
{
    if (!sio2_loaded && SifLoadModule("rom0:SIO2MAN", 0, NULL) >= 0) sio2_loaded = 1;
    return sio2_loaded;
}

static int load_mcman(void)
{
    if (!mcman_loaded && load_sio2() && SifLoadModule("rom0:MCMAN", 0, NULL) >= 0)
        mcman_loaded = 1;
    return mcman_loaded;
}

int boot_load_card_modules(void)
{
    return load_mcman() && SifLoadModule("rom0:MCSERV", 0, NULL) >= 0;
}

static const char *load_storage(void)
{
    if (device == CARD) {
        if (!load_mcman()) return "Cannot load the memory card drivers";
        return NULL;
    }
    // The ROM loader rejects loading from EE memory without this IOP RAM patch.
    if (sbv_patch_enable_lmb() < 0) return "Cannot enable IOP module loading";
    if (!load_embedded(iomanx_irx, size_iomanx_irx) ||
        !load_embedded(bdm_irx, size_bdm_irx) ||
        !load_embedded(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx) ||
        !load_embedded(usbd_irx, size_usbd_irx) ||
        !load_embedded(usbmass_bd_irx, size_usbmass_bd_irx))
        return "Cannot load the USB storage drivers";
    return NULL;
}

const char *boot_start(int argc, char **argv)
{
    sceSifInitRpc(0);
    if (argc < 1 || !argv || !argv[0]) return NULL; // SDK cwd is then host:
    elf_argument = argv[0];
    device = classify(argv[0]);
    printf("P2E boot %s device=%s\n", argv[0], boot_device_name());
    // Resident devices open GAME.PAK relative to the SDK's argv[0] directory.
    if (device == RESIDENT) return NULL;
    if (!build_paths(argv[0])) return "Launch path is too long";
    if (!reset_iop()) return "IOP reset timed out";
    return load_storage();
}

static int readable(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    close(fd);
    return 1;
}

const char *boot_open_pak(int *fd)
{
    u64 deadline = deadline_in(DEVICE_SECONDS);
    unsigned mounted = 0;
    for (;;) {
        *fd = open(pak_path, O_RDONLY);
        if (*fd >= 0) return NULL;
        if (device == RESIDENT) break;
        // The ELF opens: the device is up and the PAK is simply not there.
        if (readable(elf_path) && ++mounted == 5) break;
        if (expired(deadline))
            return device == USB ? "Cannot open GAME.PAK: USB device not ready after 10 s"
                                 : "Cannot open GAME.PAK: memory card not ready after 10 s";
        DelayThread(RETRY_US);
    }
    return "Cannot open GAME.PAK";
}

const char *boot_load_pad_modules(void)
{
    if (!load_sio2() || SifLoadModule("rom0:PADMAN", 0, NULL) < 0)
        return "Controller service initialization failed";
    return NULL;
}

const char *boot_elf_path(void)
{
    return elf_argument;
}

const char *boot_pak_path(void)
{
    return pak_path;
}

const char *boot_pak_full_path(void)
{
    static char full[PATH_BYTES];
    if (strchr(pak_path, ':')) return pak_path;
    if (!getcwd(full, sizeof full)) return NULL;
    size_t n = strlen(full);
    const char *separator = n && strchr(":/\\", full[n - 1]) ? "" : "/";
    int length = snprintf(full + n, sizeof full - n, "%s%s", separator, pak_path);
    return length >= 0 && length < (int)(sizeof full - n) ? full : NULL;
}

int boot_on_card(void)
{
    return device == CARD;
}

const char *boot_device_name(void)
{
    return device == USB ? "usb" : device == CARD ? "memory card" : "launcher";
}
