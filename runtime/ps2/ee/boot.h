#ifndef PS2_BOOT_H
#define PS2_BOOT_H

#include <stddef.h>
#include "p2e_features.h"

// Start-up from the device that holds the ELF (argv[0]).
//   mass:, massN:  reset the IOP, load the embedded USB storage drivers.
//   mc0:, mc1:     reset the IOP, load the console's ROM memory card drivers.
//   mmce0:, mmce1: reset the IOP, load MMCEMAN, and use PS2SDK's SIO2, pad and
//                  card modules in place of the ROM ones.
//   cdrom0:        keep the IOP and its CDVD modules, wait for the drive.
//   anything else  keep the launcher's IOP. host: is served by a driver living
//                  there (ps2link), which a reset would destroy.
// A non-null return is a terminal error for the caller to display.

// First call of main, before any file or IOP service is used.
const char *boot_start(int argc, char **argv);
// Open GAME.PAK beside the ELF, waiting a bounded time for a removable device.
const char *boot_open_pak(int *fd);
// Load SIO2MAN (once) and PADMAN.
const char *boot_load_pad_modules(void);
// Once at startup. Reuse MCMAN on card boot. Failure disables saves only.
int boot_load_card_modules(void);
// For the error screen and log. Valid even when boot_start failed.
const char *boot_elf_path(void);
const char *boot_pak_path(void);
#if P2E_FEATURE_NETWORK
// The file `name` beside GAME.PAK, as boot_open_pak opens it. 0 if the path
// does not fit.
int boot_sibling(const char *name, char *out, size_t size);
#endif
// GAME.PAK with its device and directory, for code that does not share the
// SDK's working directory: the IOP music stream. NULL if it does not fit.
const char *boot_pak_full_path(void);
// GAME.PAK is read through a memory card slot (a card or an MMCE device), which
// saves also use.
int boot_on_card(void);
const char *boot_device_name(void);

#endif
