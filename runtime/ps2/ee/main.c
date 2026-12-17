#include "audio.h"
#include "boot.h"
#include "card.h"
#include "crash.h"
#include "loader.h"
#include "p2e/game.h"
#include "memory.h"
#include "profile.h"
#include "probe.h"
#include "renderer.h"
#include "sectors.h"
#if P2E_FEATURE_NETWORK
#include "../net/network.h"
#endif

#include <stdio.h>
#include <string.h>
#include <kernel.h>
#include <timer.h>
#include <iopheap.h>
#include <libpad.h>
#include <debug.h>

enum { STEP_TICKS = kBUSCLK / 60, MAX_STEPS = 4 };
static unsigned char arena[P2E_ARENA_BYTES] ALIGNED(64);
static unsigned char pad_area[256] ALIGNED(64);
static P2eGame game;
extern char _end;
extern void *_sbrk(size_t increment);

// sdk-core's _sbrk(0) reports the current break. This includes allocator slack.
static unsigned heap_bytes(void)
{
    return (uintptr_t)_sbrk(0) - (uintptr_t)&_end;
}

static unsigned micros(u64 ticks)
{
    return (unsigned)(ticks * 1000000 / kBUSCLK);
}

static void fatal(const char *reason)
{
    printf("P2E ERROR %s\n", reason);
    // Terminal only. The SDK debug console takes over GS and DMA state.
    init_scr();
    scr_printf("\n\n    Mercury Engine   /   Cannot run scene\n\n");
    scr_printf("    %s\n\n    %s\n\n", reason, strstr(reason, "GAME.PAK")
               ? "Check GAME.PAK beside the ELF and restart." : "Restart the console to try again.");
    scr_printf("    Build:  %s\n    Device: %s\n    ELF:    %s\n    PAK:    %s\n",
               crash_build, boot_device_name(), boot_elf_path(), boot_pak_path());
    for (;;) SleepThread();
}

// Loads what the scene needs and starts it: group, world, textures.
static void start_scene(P2eWorld *world, P2ePak *pak, uint32_t scene)
{
    crash.scene = scene;
    crash.heap = heap_bytes();
    crash.subsystem = CR_GROUP;
    sectors_end(pak); // the slots are behind the group, and the world is going
#if P2E_FEATURE_AUDIO
    uint32_t offset, size;
    p2e_pak_scene_group(pak, scene, &offset, &size);
    if (size && (offset != pak->group_offset || size != pak->group_size)) audio_flush();
#endif
    const char *error = loader_scene(pak, scene);
    if (error) fatal(error);
    crash.subsystem = CR_WORLD;
    crash.arena = p2e_world_memory(pak, scene);
    P2eResult result = p2e_world_init(world, pak, scene, arena, sizeof arena);
    if (result != P2E_OK) fatal(p2e_result_string(result));
    unsigned missing = p2e_world_bind(world, p2e_behaviours, p2e_behaviour_count, &game);
    if (missing) printf("P2E scripts unresolved=%u scene=%u\n", missing, (unsigned)scene);
}

static void load_textures(const P2ePak *pak, uint32_t scene)
{
    crash.subsystem = CR_TEXTURE;
    const char *error = renderer_scene(pak, scene);
    if (error) fatal(error);
}

// The sectors of the start view load with the scene, before its first frame.
static void start_sectors(P2eWorld *world, P2ePak *pak, uint32_t scene)
{
    crash.subsystem = CR_GROUP;
    const char *error = sectors_begin(world, pak, scene);
    if (error) fatal(error);
}

static float stick(unsigned value)
{
    int d = (int)value - 128;
    if (d > 12) return (d - 12) / 115.0f;
    if (d < -12) return (d + 12) / 116.0f;
    return 0;
}

static int poll_pad(P2eInput *input)
{
    static int mode_requested;
    struct padButtonStatus pad = {0};
    int state = padGetState(0, 0);
    *input = (P2eInput){0};
    if (state == PAD_STATE_DISCONN) mode_requested = 0;
    if (state != PAD_STATE_STABLE) return 0;
    int bytes = padRead(0, 0, &pad);
    if (bytes < 4) return 0;
    input->buttons = (~pad.btns) & 0xffffu;
    if ((pad.mode >> 4) == 7 && bytes >= 8) {
        input->left_x = stick(pad.ljoy_h);
        input->left_y = stick(pad.ljoy_v);
        input->right_x = stick(pad.rjoy_h);
        input->right_y = stick(pad.rjoy_v);
    } else if (!mode_requested) {
        padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
        mode_requested = 1;
    }
    return 1;
}

int main(int argc, char **argv)
{
    crash_install();
    memory_init();
    profile_log(PROFILE_BUILD, "P2E build %s\n", crash_build);
    const char *error = boot_start(argc, argv);
    if (error) fatal(error);
    P2ePak pak;
    P2eWorld world;
    crash.subsystem = CR_PAK;
    error = loader_open(&pak);
    if (error) fatal(error);
    uint32_t scene = pak.header->startup_scene;
    size_t used = p2e_pak_world_memory(&pak); // the largest scene
    if (used > sizeof arena) fatal("A scene needs more memory than the arena holds");
    start_scene(&world, &pak, scene);
#if P2E_FEATURE_NETWORK
    crash.subsystem = CR_NETWORK;
    error = network_init(&pak, &world, arena, sizeof arena);
    if (error) fatal(error);
#endif

    crash.subsystem = CR_PAD;
    error = boot_load_pad_modules();
    if (error) fatal(error);
    if (padInit(0) != 1 || padPortOpen(0, 0, pad_area) <= 0)
        fatal("Controller service initialization failed");

    crash.subsystem = CR_VIDEO;
    error = renderer_init();
    if (error) fatal(error);
    crash.video = 1;
    load_textures(&pak, scene);
    start_sectors(&world, &pak, scene);
#if P2E_FEATURE_AUDIO
    crash.subsystem = CR_AUDIO;
#if P2E_FEATURE_MUSIC_STREAM
    const char *path = boot_pak_full_path();
    error = audio_init(&pak, path ? path : boot_pak_path());
#else
    error = audio_init(&pak, NULL);
#endif
    if (error) fatal(error);
    if (audio_silent_reason()) {
        printf("P2E WARNING audio disabled: %s\n", audio_silent_reason());
        renderer_warning(WARNING_SILENT);
    }
#endif
#if P2E_FEATURE_SAVE
    crash.subsystem = CR_CARD;
    const P2eStorage *storage = card_init(pak.header);
#else
    // Keep the shared request/event path, including P2E_SAVE_NO_DEVICE.
    const P2eStorage *storage = NULL;
#endif
    crash.subsystem = CR_AUDIO;
    audio_scene(&world);
    size_t bytes = loader_bytes() + sectors_bytes();
    profile_log(PROFILE_READY, "P2E ready pak=%u arena=%u/%u heap_limit=%u\n", (unsigned)bytes,
           (unsigned)used, (unsigned)sizeof arena, (unsigned)((uintptr_t)EndOfHeap() - (uintptr_t)&_end));

    MemoryBuffers buffers = {bytes, loader_capacity(), used, sizeof arena};
#if P2E_MEMSTATS
    if (!probe_start()) printf("P2E WARNING IOP memory sample unavailable\n");
#endif
    error = memory_report(&buffers);
    if (error) fatal(error);
    u64 previous = GetTimerSystemTime(), pending = 0;
    unsigned updates = 0, dropped = 0;
    int heartbeat_due = 0;
    for (unsigned frame = 0; ; ++frame) {
        u64 start = GetTimerSystemTime();
        crash.frame = frame;
        crash.subsystem = CR_PAD;
        P2eInput input;
        int ready = poll_pad(&input);
        pending += start - previous;
        previous = start;
#if P2E_PROFILE
        int saving = ready && profile_pad(input.buttons);
        if (saving) previous = GetTimerSystemTime(); // no catch-up for synchronous I/O
#endif
#if P2E_FEATURE_NETWORK
        crash.subsystem = CR_NETWORK;
        if (network_frame(&world, input.buttons)) {
            previous = GetTimerSystemTime(); // loading and file I/O are not game time
            pending = 0;
        }
#endif
        if (pending >= (MAX_STEPS + 1) * STEP_TICKS) {
            dropped += (unsigned)(pending / STEP_TICKS) - MAX_STEPS;
            pending = MAX_STEPS * STEP_TICKS + pending % STEP_TICKS;
        }
        while (pending >= STEP_TICKS) {
            crash.subsystem = CR_UPDATE;
#if P2E_FEATURE_NETWORK
            network_tick(&world, &input); // the server simulates; this runs the views
#else
            p2e_world_update(&world, 1.0f / 60.0f, &input);
#endif
            unsigned request = game.request;
            crash.subsystem = CR_CARD;
#if P2E_PROFILE
            u64 save_start = request ? GetTimerSystemTime() : 0;
#endif
            p2e_save_service(&world, storage);
#if P2E_PROFILE
            if (request) present_time(PROFILE_SAVE, GetTimerSystemTime() - save_start);
#endif
            pending -= STEP_TICKS;
            ++updates;
            if (request != P2E_REQUEST_NONE) {
                printf("P2E %s slot=%u status=%u\n", request == P2E_REQUEST_SAVE ? "save" : "load",
                       (unsigned)game.slot, (unsigned)game.status);
                if (game.status != P2E_SAVE_OK && game.status != P2E_SAVE_EMPTY)
                    renderer_warning(request == P2E_REQUEST_SAVE ? WARNING_SAVE : WARNING_LOAD);
                // Exclude synchronous I/O from simulation debt and perf v1.
                previous = GetTimerSystemTime();
#if P2E_PROFILE
                saving = 1;
#endif
                if (world.next_scene != P2E_NONE) break;
            }
        }
#if P2E_PROFILE
        u64 audio_start = GetTimerSystemTime();
#endif
        crash.subsystem = CR_AUDIO;
        audio_update(&world); // before a scene change discards the events
#if P2E_FEATURE_NETWORK
        world.next_scene = network_scene(); // the server decides the scene
#endif
#if P2E_PROFILE
        u64 audio = GetTimerSystemTime() - audio_start;
#endif
        if (world.next_scene != P2E_NONE) {
#if P2E_PROFILE
            u64 load_start = GetTimerSystemTime();
#endif
            scene = world.next_scene;
            uint32_t loaded = pak.group_offset;
            start_scene(&world, &pak, scene);
            load_textures(&pak, scene);
            start_sectors(&world, &pak, scene);
#if P2E_FEATURE_NETWORK
            network_entered(&world); // the views, and what the server has there
#endif
            buffers.pak = loader_bytes() + sectors_bytes();
            // Loading is not simulation time.
            if (pak.group_offset != loaded || sectors_bytes()) previous = GetTimerSystemTime();
#if P2E_PROFILE
            audio_start = GetTimerSystemTime();
#endif
            crash.subsystem = CR_AUDIO;
            audio_scene(&world);
#if P2E_PROFILE
            u64 loaded_at = GetTimerSystemTime();
            audio += loaded_at - audio_start;
            present_time(PROFILE_LOAD, loaded_at - load_start);
#endif
            printf("P2E scene entry=%u frame=%u collected=%u/%u arena=%u heap=%u\n",
                   (unsigned)scene, frame, (unsigned)world.collected, (unsigned)world.collectibles,
                   (unsigned)p2e_world_memory(&pak, scene), heap_bytes());
            pending = 0;
        }
        crash.subsystem = CR_GROUP;
        error = sectors_update(&world, &pak);
        if (error) fatal(error);
        RenderStats stats;
        u64 draw_start = GetTimerSystemTime();
        crash.subsystem = CR_DRAW;
        error = renderer_frame(&world, &stats);
        if (error) fatal(error);
        crash.subsystem = CR_PROFILE;
#if P2E_PROFILE
        u64 end = GetTimerSystemTime();
        profile_frame(frame, scene, end, draw_start - start - audio, audio, end - draw_start, &stats, saving, dropped);
#endif
#if P2E_MEMSTATS
        probe_update(frame);
#endif
        if (frame % 60 == 0) heartbeat_due = 1;
        if (heartbeat_due && !sectors_reading()) { // a line would wait for the read
            heartbeat_due = 0;
            crash.heap = heap_bytes();
#if !P2E_PROFILE
            u64 end = GetTimerSystemTime();
#endif
            u64 submit = end - draw_start - stats.finish_ticks - stats.vsync_ticks;
            printf("P2E draw frame=%u scene=%u collected=%u/%u batches=%u binds=%u gif_qw=%u "
                   "update_us=%u submit_us=%u gs_wait_us=%u vsync_us=%u\n",
                   frame, (unsigned)scene, (unsigned)world.collected, (unsigned)world.collectibles,
                   stats.batches, stats.tex_binds, stats.gif_qw, micros(draw_start - start),
                   micros(submit), micros(stats.finish_ticks), micros(stats.vsync_ticks));
            printf("P2E heartbeat frame=%u updates=%u dropped=%u pad=%d buttons=%04x "
                   "arena=%u heap=%u textures=%u triangles=%u clipped=%u vu=%u sprites=%u frame_us=%u\n",
                   frame, updates, dropped, ready, (unsigned)input.buttons, (unsigned)used,
                   heap_bytes(), stats.textures_bytes, stats.triangles, stats.clipped, stats.vu_batches,
                   stats.sprites, micros(end - start));
#if P2E_FEATURE_MUSIC_STREAM
            AudioStatus audio;
            if (audio_status(&audio) && audio.starts)
                printf("P2E audio frame=%u scene=%u starts=%u played=%u loops=%u underruns=%u "
                       "read_errors=%u iop_free=%u opens=%u closes=%u\n",
                       frame, (unsigned)scene, audio.starts, audio.played, audio.loops,
                       audio.underruns, audio.read_errors, audio.iop_free, audio.opens, audio.closes);
#endif
            error = memory_report(&buffers);
            if (error) fatal(error);
        }
    }
}
