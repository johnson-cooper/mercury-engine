// VU1 microprogram upload and the VIF1 source chain that carries all 3D work:
// state (DIRECT), constants and vertex batches (UNPACK, MSCAL). The chain is
// built in two fixed segments, one filling while the other is sent.
#ifndef PS2_VU_H
#define PS2_VU_H

#include <stdint.h>
#include <packet2_types.h>

#define VIF_NOP 0u
#define VIF_STCYCL_1_1 0x01000101u
#define VIF_FLUSHE 0x10000000u
#define VIF_FLUSH 0x11000000u
#define VIF_FLUSHA 0x13000000u
#define VIF_MSCAL_0 0x14000000u
#define VIF_OFFSET(n) (0x02000000u | (n))
#define VIF_BASE(n) (0x03000000u | (n))
#define VIF_DIRECT(qwc) (0x50000000u | (qwc))
// `address` is in VU quadwords; `flags` is VIF_TOPS to add the buffer base.
#define VIF_TOPS 0x8000u
#define VIF_UNPACK_V4_32(address, num, flags) (0x6c000000u | ((num) << 16) | (flags) | (address))
#define VIF_UNPACK_V4_8(address, num, flags) (0x6e004000u | ((num) << 16) | (flags) | (address))

// Largest single reservation, in quadwords.
#define VU_CHAIN_QW 4096u

typedef struct {
    unsigned qw, kicks;
    uint64_t wait_ticks;
} VuChainStats;

const char *vu_init(void);
// Read a quadword of VU1 data memory. Only between vu_end and the next kick.
const uint32_t *vu_memory(unsigned address);

void vu_begin(void);
// Ticks spent waiting for the DMA channel since vu_begin.
uint64_t vu_waited(void);
// A CNT tag carrying two VIF codes, followed by `qwc` quadwords to fill.
qword_t *vu_data(unsigned qwc, uint32_t code0, uint32_t code1);
// A REF tag: `qwc` quadwords sent from `data`, which must stay unchanged until
// vu_end and be 16-byte aligned.
void vu_ref(const void *data, unsigned qwc, uint32_t code0, uint32_t code1);
// Space for a group of tags that must not be split between segments.
void vu_reserve(unsigned qwc);
// Sends what remains and waits until VIF1, VU1 and the GIF paths are idle.
const char *vu_end(VuChainStats *stats);

#endif
