#include "crash.h"
#include "p2e_features.h"

#include <kernel.h>
#include <sio.h>
#include <ee_regs.h>
#include <gif_tags.h>
#include <gs_gp.h>
#include <gs_psm.h>

// tools/hardware/package.mjs supplies a revision in the staged build.
#if __has_include("build_id.h")
#include "build_id.h"
#else
#define P2E_BUILD_ID "local-" __DATE__ "-" __TIME__
#endif
const char crash_build[] = P2E_BUILD_ID;
volatile CrashContext crash = { .scene = ~0u, .asset = ~0u };

// EE first-level exception. Leave EXL set, never resume, never use the
// interrupted stack. Reserve the first two words for kernel dispatch.
// Capture the low 32 bits used for pointers in this ABI.
unsigned crash_regs[12];
unsigned char crash_stack[4096] ALIGNED(64);
extern void crash_vector(void);
void crash_report(void) __attribute__((noreturn));

__asm__(
    ".text\n.align 4\n.set push\n.set noreorder\n"
    "crash_vector:\n nop\n nop\n"
    "lui $26,%hi(crash_regs)\n addiu $26,$26,%lo(crash_regs)\n"
    "sw $31,0($26)\n sw $29,4($26)\n sw $30,8($26)\n sw $28,12($26)\n"
    "sw $4,16($26)\n sw $5,20($26)\n sw $6,24($26)\n sw $7,28($26)\n"
    "mfc0 $8,$13\n mfc0 $9,$14\n mfc0 $10,$8\n mfc0 $11,$12\n"
    "sw $8,32($26)\n sw $9,36($26)\n sw $10,40($26)\n sw $11,44($26)\n"
    "lui $29,%hi(crash_stack+4096)\n addiu $29,$29,%lo(crash_stack+4096)\n"
    "lui $28,%hi(_gp)\n addiu $28,$28,%lo(_gp)\n"
    "j crash_report\n nop\n.set pop\n");

void crash_install(void)
{
    for (int i = 1; i <= 3; ++i) SetVTLBRefillHandler(i, crash_vector);
    for (int i = 4; i <= 13; ++i)
        if (i != 8) SetVCommonHandler(i, crash_vector); // leave syscalls alone
    FlushCache(0);
    FlushCache(2);
}

static char lines[10][72];
static unsigned row, col;

static void append(const char *s)
{
    while (col < sizeof lines[0] - 1 && *s) lines[row][col++] = *s++;
    lines[row][col] = 0;
}

static void field(const char *key, unsigned value)
{
    append(key);
    for (int shift = 28; shift >= 0 && col < sizeof lines[0] - 1; shift -= 4)
        lines[row][col++] = "0123456789ABCDEF"[(value >> shift) & 15];
    lines[row][col] = 0;
}

static void next(void)
{
    if (row + 1 < sizeof lines / sizeof lines[0]) ++row;
    col = 0;
}

// Same FIFO occupancy field as sdk-core sio_putc, with a timeout.
static int serial(char c)
{
    for (unsigned i = 0; i != 100000; ++i)
        if ((*(volatile unsigned *)SIO_ISR & 0xf000) != 0x8000) {
            *(volatile unsigned char *)SIO_TXFIFO = c;
            return 1;
        }
    return 0;
}

static void log_line(void)
{
    for (unsigned y = 0; y <= row; ++y) {
        for (unsigned x = 0; x < sizeof lines[0] && lines[y][x]; ++x)
            if (!serial(lines[y][x])) return;
        if (!serial(y == row ? '\n' : ' ')) return;
    }
}

// No DMA, RPC, kernel calls, game data or GS drawing state. Write the
// diagnostic pixels straight to both 640x448 CT32 buffers after video init.
static int fifo(u64 lo, u64 hi)
{
    for (unsigned i = 0; i != 100000; ++i)
        if ((*R_EE_GIF_STAT & 0x1f000000) < 0x10000000) {
            // A C u128 store can become two sd instructions. The FIFO
            // requires a single quadword write.
            __asm__ volatile ("pcpyld $8,%1,%0\n sq $8,0(%2)"
                              : : "r"(lo), "r"(hi), "r"(A_EE_GIF_FIFO) : "$8", "memory");
            return 1;
        }
    return 0;
}

static void screen(void)
{
    // Three bits per row, top to bottom. Lowercase folds to uppercase.
    static const unsigned short glyph[96] = {
        ['0']=075557, ['1']=026227, ['2']=071747, ['3']=071717, ['4']=055711,
        ['5']=074717, ['6']=074757, ['7']=071222, ['8']=075757, ['9']=075717,
        ['A']=025755, ['B']=065656, ['C']=074447, ['D']=065556, ['E']=074647,
        ['F']=074644, ['G']=074557, ['H']=055755, ['I']=072227, ['J']=011152,
        ['K']=055655, ['L']=044447, ['M']=057755, ['N']=057775, ['O']=025552,
        ['P']=075744, ['Q']=075573, ['R']=065655, ['S']=074717, ['T']=072222,
        ['U']=055557, ['V']=055552, ['W']=055775, ['X']=055255, ['Y']=055222,
        ['Z']=071247, ['=']=007070, ['-']=000700, ['_']=000007, ['.']=000002, [':']=002020
    };
    unsigned wait = 1000000;
    while (((*R_EE_D1_CHCR | *R_EE_D2_CHCR) & 0x100) || (*R_EE_GIF_STAT & 0x1f000e00))
        if (!--wait) return;

    for (unsigned page = 0; page <= 140; page += 140) {
        if (!fifo(GIF_SET_TAG(4, 1, 0, 0, GIF_FLG_PACKED, 1), GIF_REG_AD) ||
            !fifo(GS_SET_BITBLTBUF(0, 0, 0, page * 32, 10, GS_PSM_32), GS_REG_BITBLTBUF) ||
            !fifo(0, GS_REG_TRXPOS) || !fifo(GS_SET_TRXREG(640, 448), GS_REG_TRXREG) ||
            !fifo(0, GS_REG_TRXDIR)) return;
        for (unsigned y = 0; y < 448; ++y) {
            if (!(y % 64) && !fifo(GIF_SET_TAG(64 * 160, 1, 0, 0, GIF_FLG_IMAGE, 0), 0)) return;
            unsigned line = (y - 80) / 28, ly = (y - 80) % 28 / 3;
            for (unsigned x = 0; x < 80; ++x) {
                unsigned bits = 0;
                if (line <= row && ly < 5 && x - 4 < sizeof lines[0]) {
                    unsigned c = (unsigned char)lines[line][x - 4];
                    if (c >= 'a' && c <= 'z') c -= 32;
                    if (c < 96) bits = glyph[c] >> (12 - ly * 3);
                }
                u64 bg = 0x28181200281812ull, fg = line ? 0xeefaff00eefaffull : 0x509aff00509affull;
                if (!fifo(bits & 4 ? fg : bg, bits & 2 ? fg : bg) ||
                    !fifo(bits & 1 ? fg : bg, bg)) return;
            }
        }
    }
}

void crash_report(void)
{
    static const char *const names[] = {
        "boot", "pak", "group", "world", "pad", "video", "texture",
        "audio", "card", "update", "draw", "profile",
#if P2E_FEATURE_NETWORK
        "network"
#endif
    };
    static volatile unsigned entered;
    if (!entered) {
        entered = 1;
        row = col = 0;
        unsigned sub = crash.subsystem;
        static const char *const causes[] = {
            "INT", "MOD", "TLBL", "TLBS", "ADEL", "ADES", "IBE", "DBE",
            "SYS", "BREAK", "RI", "CPU", "OV", "TRAP"
        };
        unsigned code = (crash_regs[8] >> 2) & 31;
        append("P2E CRASH Mercury Engine - ");
        append(code < sizeof causes / sizeof causes[0] ? causes[code] : "unknown");
        next();
        append("build=" P2E_BUILD_ID);
        next();
        field("cause=", crash_regs[8]);
        field(" epc=", crash_regs[9]);
        field(" bad=", crash_regs[10]);
        field(" sr=", crash_regs[11]);
        next();
        field("ra=", crash_regs[0]);
        field(" sp=", crash_regs[1]);
        field(" fp=", crash_regs[2]);
        field(" gp=", crash_regs[3]);
        next();
        field("a0=", crash_regs[4]);
        field(" a1=", crash_regs[5]);
        field(" a2=", crash_regs[6]);
        field(" a3=", crash_regs[7]);
        next();
        append("subsystem=");
        append(sub < sizeof names / sizeof names[0] ? names[sub] : "unknown");
        field(" scene=", crash.scene);
        field(" frame=", crash.frame);
        next();
        field("heap=", crash.heap);
        field(" arena=", crash.arena);
        field(" asset=", crash.asset);
        log_line();
        if (crash.video) screen();
    }
    for (;;) __asm__ volatile ("nop");
}
