#include "boot.h"
#include "p2e_features.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>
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
#include <libcdvd.h>
#include "iomanx_irx.h"
#include "bdm_irx.h"
#include "bdmfs_fatfs_irx.h"
#include "usbd_irx.h"
#include "usbmass_bd_irx.h"
#if P2E_MMCE
#include "sio2man_irx.h"
#include "padman_irx.h"
#if P2E_FEATURE_SAVE
#include "mcman_irx.h"
#include "mcserv_irx.h"
#endif
#include "mmceman_irx.h"
#endif

enum { RESET_SECONDS = 5, DEVICE_SECONDS = 10, DISC_SECONDS = 20, RETRY_US = 100000,
       PATH_BYTES = 256,
       CDVD_INIT_SERVER = 0x80000592 }; // CDVDFSV's RPC number for sceCdInit
typedef enum { RESIDENT, USB, CARD, MMCE, DISC } Device;

static Device device;
static const char *elf_argument = "(no launch path)";
static char elf_path[PATH_BYTES], pak_path[PATH_BYTES] = "GAME.PAK";
static int sio2_loaded, mcman_loaded;

// "name:" or "nameN:".
static int on_device(const char *path, const char *name)
{
    size_t n = strlen(name);
    if (strncmp(path, name, n)) return 0;
    return path[n] == ':' || (path[n] >= '0' && path[n] <= '9' && path[n + 1] == ':');
}

static Device classify(const char *path)
{
    if (on_device(path, "mass")) return USB;
    if (!strncmp(path, "mc", 2) && (path[2] == '0' || path[2] == '1') && path[3] == ':')
        return CARD;
    if (on_device(path, "mmce")) return MMCE;
    if (on_device(path, "cdrom")) return DISC;
    return RESIDENT;
}

// ISO 9660 names as the console's driver wants them: "cdrom0:\DIR\NAME;1".
static int build_disc_paths(const char *rest)
{
    int length = snprintf(elf_path, sizeof elf_path, "cdrom0:\\%s", rest);
    if (length < 0 || length >= (int)sizeof elf_path) return 0;
    for (char *p = elf_path + 7; *p; ++p)
        *p = *p == '/' ? '\\' : toupper((unsigned char)*p);
    if (!strchr(elf_path, ';')) {
        if (length + 3 > (int)sizeof elf_path) return 0;
        strcpy(elf_path + length, ";1");
    }
    int directory = strrchr(elf_path, '\\') - elf_path + 1;
    length = snprintf(pak_path, sizeof pak_path, "%.*sGAME.PAK;1", directory, elf_path);
    return length >= 0 && length < (int)sizeof pak_path;
}

// "mass:DIR\game.elf" -> elf_path "mass:/DIR/game.elf", pak_path "mass:/DIR/GAME.PAK".
static int build_paths(const char *argument)
{
    const char *colon = strchr(argument, ':');
    int prefix = colon - argument + 1;
    const char *rest = colon + 1;
    while (*rest == '/' || *rest == '\\') ++rest;
    if (device == DISC) return build_disc_paths(rest);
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

// The SIO2 port is shared by pads, memory cards and MMCE devices. MMCEMAN hooks
// SIO2MAN for its turn and does not support the version 1 module in most ROMs,
// so an MMCE boot loads PS2SDK's whole set, as MMCEMAN's usual loaders do. With
// the ROM PADMAN and MCMAN the pad stayed silent and a save hung in PCSX2.
#if P2E_MMCE
#define LOAD_SIO2_MODULE(rom, name) (device == MMCE ? load_embedded(name##_irx, size_##name##_irx) \
                                                   : SifLoadModule(rom, 0, NULL) >= 0)
#else
#define LOAD_SIO2_MODULE(rom, name) (SifLoadModule(rom, 0, NULL) >= 0)
#endif

static int load_sio2(void)
{
    if (!sio2_loaded && LOAD_SIO2_MODULE("rom0:SIO2MAN", sio2man))
        sio2_loaded = 1;
    return sio2_loaded;
}

// Card boot uses the ROM file driver even when there is no save service.
static int load_mcman(void)
{
    if (mcman_loaded) return 1;
    if (!load_sio2()) return 0;
#if P2E_FEATURE_SAVE
    if (LOAD_SIO2_MODULE("rom0:MCMAN", mcman))
#else
    if (SifLoadModule("rom0:MCMAN", 0, NULL) >= 0)
#endif
        mcman_loaded = 1;
    return mcman_loaded;
}

#if P2E_FEATURE_SAVE
int boot_load_card_modules(void)
{
    return load_mcman() && LOAD_SIO2_MODULE("rom0:MCSERV", mcserv);
}
#endif

static const char *load_storage(void)
{
    if (device == CARD) {
        if (!load_mcman()) return "Cannot load the memory card drivers";
        return NULL;
    }
    // The ROM loader rejects loading from EE memory without this IOP RAM patch.
    if (sbv_patch_enable_lmb() < 0) return "Cannot enable IOP module loading";
    if (!load_embedded(iomanx_irx, size_iomanx_irx))
        return "Cannot load the IOP file manager";
#if P2E_MMCE
    if (device == MMCE) {
        if (!load_sio2()) return "Cannot load the SIO2 driver for MMCE";
        if (!load_embedded(mmceman_irx, size_mmceman_irx)) return "Cannot load the MMCE driver";
        return NULL;
    }
#endif
    if (!load_embedded(bdm_irx, size_bdm_irx) ||
        !load_embedded(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx) ||
        !load_embedded(usbd_irx, size_usbd_irx) ||
        !load_embedded(usbmass_bd_irx, size_usbmass_bd_irx))
        return "Cannot load the USB storage drivers";
    return NULL;
}

// libcdvd binds its server in an endless loop: look for it first.
static int server_present(int number)
{
    static SifRpcClientData_t client ALIGNED(64);
    u64 deadline = deadline_in(RESET_SECONDS);
    do {
        if (sceSifBindRpc(&client, number, 0) < 0) return 0;
        if (client.server) return 1;
        DelayThread(RETRY_US);
    } while (!expired(deadline));
    return 0;
}

// The IOP is left as the console or the disc loader set it up: its CDVD modules
// are what reads this disc. Wait for the drive and set the media mode.
static const char *start_disc(void)
{
    if (!server_present(CDVD_INIT_SERVER)) return "The CD/DVD service is not running";
    if (!sceCdInit(SCECdINoD)) return "Cannot start the CD/DVD drive";
    u64 deadline = deadline_in(DISC_SECONDS);
    int type, known;
    for (;;) {
        type = sceCdGetDiskType();
        known = type != SCECdNODISC && !(type >= SCECdDETCT && type <= SCECdDETCTDVDD);
        if (known && sceCdDiskReady(1) == SCECdComplete) break;
        if (expired(deadline))
            return type == SCECdNODISC ? "No disc in the drive"
                                       : "The disc drive is not ready after 20 s";
        DelayThread(RETRY_US);
    }
    // Loaders may report other types for a disc that reads fine, so the file
    // open decides. The type is here for the log.
    printf("P2E disc type=0x%02x\n", (unsigned)type);
    sceCdMmode(type == SCECdPS2DVD || type == SCECdDVDV ? SCECdMmodeDvd : SCECdMmodeCd);
    return NULL;
}

const char *boot_start(int argc, char **argv)
{
    sceSifInitRpc(0);
    if (argc < 1 || !argv || !argv[0]) return NULL; // SDK cwd is then host:
    elf_argument = argv[0];
    device = classify(argv[0]);
    printf("P2E boot %s device=%s\n", argv[0], boot_device_name());
    if (!P2E_MMCE && device == MMCE) return "This build does not include MMCE support";
    // Resident devices open GAME.PAK relative to the SDK's argv[0] directory.
    if (device == RESIDENT) return NULL;
    if (!build_paths(argv[0])) return "Launch path is too long";
    if (device == DISC) return start_disc();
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

static const char *not_ready(void)
{
    switch (device) {
    case USB: return "Cannot open GAME.PAK: USB device not ready after 10 s";
    case CARD: return "Cannot open GAME.PAK: memory card not ready after 10 s";
    case MMCE:
        return pak_path[4] == '1' ? "Cannot open GAME.PAK: no MMCE device answered in slot 2 after 10 s"
                                  : "Cannot open GAME.PAK: no MMCE device answered in slot 1 after 10 s";
    default: return "Cannot open GAME.PAK: disc not readable after 10 s";
    }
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
        if (expired(deadline)) return not_ready();
        DelayThread(RETRY_US);
    }
    return "Cannot open GAME.PAK";
}

const char *boot_load_pad_modules(void)
{
    if (!load_sio2() || !LOAD_SIO2_MODULE("rom0:PADMAN", padman))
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

#if P2E_FEATURE_NETWORK
int boot_sibling(const char *name, char *out, size_t size)
{
    // The PAK's path ends in its name, with ";1" on a disc.
    const char *version = device == DISC ? ";1" : "";
    const size_t tail = strlen("GAME.PAK") + strlen(version), length = strlen(pak_path);
    if (length < tail) return 0;
    const int written = snprintf(out, size, "%.*s%s%s", (int)(length - tail), pak_path, name, version);
    return written >= 0 && (size_t)written < size;
}
#endif

#if P2E_FEATURE_MUSIC_STREAM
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
#endif

int boot_on_card(void)
{
    return device == CARD || device == MMCE;
}


const char *boot_device_name(void)
{
    static const char *const names[] = {"launcher", "usb", "memory card", "mmce", "disc"};
    return names[device];
}
