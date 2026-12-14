// Standalone toolchain probe. No game data or editor contracts required.
#include <stdio.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libpad.h>
#include <dma.h>
#include <draw.h>
#include <graph.h>
#include <gs_psm.h>
#include <gs_privileged.h>

enum { WIDTH = 640, HEIGHT = 448, WAIT_LIMIT = 10000000 };
static unsigned char pad_area[256] __attribute__((aligned(64)));
// Environment (16), two sprites (3 each) and FINISH (2) in SDK core v2026.11.11.
static qword_t packet[32] __attribute__((aligned(64)));

static int open_pad(void)
{
    sceSifInitRpc(0);
    if (SifLoadModule("rom0:SIO2MAN", 0, NULL) < 0 ||
        SifLoadModule("rom0:PADMAN", 0, NULL) < 0)
        return 0;
    return padInit(0) == 1 && padPortOpen(0, 0, pad_area) > 0;
}

static int present(int address, int pressed)
{
    framebuffer_t frame = {
        .address = address, .width = WIDTH, .height = HEIGHT, .psm = GS_PSM_32
    };
    zbuffer_t depth = { .enable = DRAW_DISABLE, .mask = 1 };
    rect_t background = {
        .v1 = { WIDTH - 1, HEIGHT - 1, 0 },
        .color = { .r = 12, .g = 22, .b = 40, .a = 128, .q = 1 }
    };
    rect_t box = {
        .v0 = { 192, 160, 0 }, .v1 = { 447, 287, 0 },
        .color = { .r = pressed ? 255 : 46, .g = 202,
                   .b = pressed ? 65 : 205, .a = 128, .q = 1 }
    };

    qword_t *next = draw_setup_environment(packet, 0, &frame, &depth);
    next = draw_rect_filled(next, 0, &background);
    next = draw_rect_filled(next, 0, &box);
    next = draw_finish(next);
    if (next - packet != 24)
        return -1;

    // DMA completion releases the packet. GS completion releases the buffer for display.
    *GS_REG_CSR = 2; // clear any previous FINISH event
    if (dma_channel_send_normal(DMA_CHANNEL_GIF, packet, next - packet, 0, 0) < 0 ||
        dma_channel_wait(DMA_CHANNEL_GIF, WAIT_LIMIT) < 0)
        return -2;
    int remaining = WAIT_LIMIT;
    while (!(*GS_REG_CSR & 2))
        if (--remaining == 0)
            return -3;
    graph_wait_vsync();
    graph_set_framebuffer_filtered(address, WIDTH, GS_PSM_32, 0, 0);
    return 0;
}

int main(void)
{
    int buffers[2];
    for (int i = 0; i < 2; ++i) {
        buffers[i] = graph_vram_allocate(WIDTH, HEIGHT, GS_PSM_32, GRAPH_ALIGN_PAGE);
        if (buffers[i] < 0) {
            printf("PS2 framebuffer allocation failed\n");
            return 1;
        }
    }
    if (dma_channel_initialize(DMA_CHANNEL_GIF, NULL, 0) < 0 ||
        graph_initialize(buffers[0], WIDTH, HEIGHT, GS_PSM_32, 0, 0) < 0) {
        printf("PS2 video initialization failed\n");
        return 1;
    }

    int opened = open_pad();
    if (!opened)
        printf("PS2 pad unavailable, continuing without input\n");
    int previous = 0;
    for (unsigned frame = 0; ; ++frame) {
        struct padButtonStatus pad = {0};
        int ready = opened && padGetState(0, 0) == PAD_STATE_STABLE &&
                    padRead(0, 0, &pad) >= 4;
        int cross = ready && !(pad.btns & PAD_CROSS);
        int result = present(buffers[(frame + 1) & 1], cross);
        if (result < 0) {
            printf("PS2 present failed %d at frame %u\n", result, frame);
            return 1;
        }
        if (frame % 60 == 0 || cross != previous)
            printf("PS2 heartbeat frame=%u pad=%d cross=%d\n", frame, ready, cross);
        previous = cross;
    }
}
