// Windowed client of the arena (contract C14). It draws what the server sends
// with the editor's renderer and runs only the arena script's view behaviours.
//
//   netplay_arena_desktop --pak GAME.PAK [--actor hex-id] [--address a.b.c.d]
//       [--port n | --port-file path] [--pad index | --script file | --pattern hunt|walk|idle]
//       [--frames n] [--ticks n] [--screenshot file.bmp] [--result path]
//
// Keyboard: W A S D walk, arrows look, space jumps, J or left control fires,
// Q or tab swaps weapons, return is ready (Start). The window title shows the match's state:
// waiting, press ready, countdown, playing, results. It follows the server to its next map.
// It has no sound.
#include <string>

#include "script.h"

#include <SDL3/SDL_main.h>

#include "arena_tool.h"
#include "display.hpp"
#include "p2e/netarena.h"

namespace {

P2eNetClient session;
P2eNetArenaClient client;
P2ePak pak;
P2eWorld world;
Wire wire;
ArenaHunt hunt;

void receive(uint64_t now_us)
{
    uint8_t data[P2E_NET_MAX_BYTES];
    P2eUdpEndpoint peer;
    size_t length;
    for (unsigned n = 0; n < NETPLAY_DRAIN; ++n) {
        static P2eNetWorldSnapshot snapshot;
        const int got = wire_receive(&wire, &peer, data, &length);
        if (!got) break;
        if (got < 0) continue;
        if (p2e_net_client_receive_world(&session, now_us / 1000u, &peer, data, length,
                                         &snapshot) != P2E_NET_DELIVERED) continue;
        // Tick 0 is the server waiting for players: nothing to follow yet.
        if (!client.link.have_snapshot && !snapshot.next_tick) continue;
        p2e_netarena_client_snapshot(&client, &world, &snapshot, &session.snapshot_ack);
    }
}

P2eNetInputSample liveInput(const Display& display)
{
    P2eNetInputSample held{};
    if (display.pad) {
        if (!SDL_GamepadConnected(display.pad)) return held;
        const struct { SDL_GamepadButton from; uint16_t to; } buttons[] = {
            {SDL_GAMEPAD_BUTTON_DPAD_UP, P2E_PAD_UP}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, P2E_PAD_DOWN},
            {SDL_GAMEPAD_BUTTON_DPAD_LEFT, P2E_PAD_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, P2E_PAD_RIGHT},
            {SDL_GAMEPAD_BUTTON_SOUTH, P2E_PAD_CROSS}, {SDL_GAMEPAD_BUTTON_NORTH, P2E_PAD_TRIANGLE},
            {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, P2E_PAD_L1}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, P2E_PAD_R1},
            {SDL_GAMEPAD_BUTTON_START, P2E_PAD_START},
        };
        for (const auto& b : buttons)
            if (SDL_GetGamepadButton(display.pad, b.from)) held.buttons |= b.to;
        held.left_x = axis(display.pad, SDL_GAMEPAD_AXIS_LEFTX);
        held.left_y = axis(display.pad, SDL_GAMEPAD_AXIS_LEFTY);
        held.right_x = axis(display.pad, SDL_GAMEPAD_AXIS_RIGHTX);
        held.right_y = axis(display.pad, SDL_GAMEPAD_AXIS_RIGHTY);
    } else if (SDL_GetKeyboardFocus() == display.window) {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_W]) held.buttons |= P2E_PAD_UP;
        if (keys[SDL_SCANCODE_S]) held.buttons |= P2E_PAD_DOWN;
        if (keys[SDL_SCANCODE_A]) held.buttons |= P2E_PAD_LEFT;
        if (keys[SDL_SCANCODE_D]) held.buttons |= P2E_PAD_RIGHT;
        if (keys[SDL_SCANCODE_SPACE]) held.buttons |= P2E_PAD_CROSS;
        if (keys[SDL_SCANCODE_J] || keys[SDL_SCANCODE_LCTRL]) held.buttons |= P2E_PAD_R1;
        if (keys[SDL_SCANCODE_Q] || keys[SDL_SCANCODE_TAB]) held.buttons |= P2E_PAD_L1;
        if (keys[SDL_SCANCODE_RETURN]) held.buttons |= P2E_PAD_START;
        held.right_x = static_cast<int16_t>((keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]) * 32767);
        held.right_y = static_cast<int16_t>((keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP]) * 32767);
    }
    return held;
}

P2eNetInputSample heldAt(const Options& o, const Display& display, uint32_t frame)
{
    P2eNetInputSample held{};
    if (o.script) {
        for (unsigned i = 0; i < script_length; ++i) {
            if (frame < script[i].ticks) return script[i].held;
            frame -= script[i].ticks;
        }
        return held;
    }
    if (!o.pattern) return liveInput(display);
    // A scripted player is ready when asked, as a person would be, and otherwise waits for play.
    if (client.match.seen && client.match.info.state != P2E_NETMATCH_PLAYING) {
        static unsigned readyTicks = 0;
        const P2eNetMatchInfo& m = client.match.info;
        if (m.state == P2E_NETMATCH_READY && !((m.ready >> world.view_slot) & 1u) && !readyTicks) readyTicks = 12;
        if (readyTicks) {
            --readyTicks;
            held.buttons = P2E_PAD_START;
        }
        return held;
    }
    if (!strcmp(o.pattern, "hunt")) return arena_hunt(&world, world.view_slot, &hunt);
    if (!strcmp(o.pattern, "walk")) held.buttons = (frame / 60u) % 2u ? P2E_PAD_DOWN : P2E_PAD_UP;
    return held;
}

const char* status()
{
    static char text[160];
    if (client.link.status == P2E_NETGAME_SCENE_CHANGED) return "Scene changed";
    if (session.phase == P2E_NET_EXPIRED) return "Server gone";
    if (session.phase == P2E_NET_REJECTED)
        return session.reason == P2E_NET_CONTENT_MISMATCH ? "Rejected (different content)" : "Rejected (server full)";
    if (session.phase != P2E_NET_ESTABLISHED) return "Connecting";
    if (!client.link.have_snapshot) return "Waiting for a player";
    char line[64] = "";
    if (client.match.seen) p2e_netmatch_text(&client.match.info, session.player_slot, line, sizeof line);
    snprintf(text, sizeof text, "Playing as player %u%s%s", session.player_slot + 1u, line[0] ? " | " : "", line);
    return text;
}

int finish(const Options& options)
{
    arena_write_client(stdout, &client, &world);
    if (!options.result) return 0;
    FILE* out = fopen(options.result, "w");
    if (!out) {
        fprintf(stderr, "error: cannot write %s\n", options.result);
        return 1;
    }
    arena_write_client(out, &client, &world);
    return close_output(out, options.result) ? 0 : 1;
}

int run(const Options& options, Display& display)
{
    uint64_t nextTick = 0, nextDraw = 0;
    uint32_t inputs = 0, frames = 0;
    std::string lastStatus;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return 0;

        const uint64_t now = host_us();
        if (client.link.status != P2E_NETGAME_SCENE_CHANGED) {
            if (session.phase == P2E_NET_ESTABLISHED) p2e_netarena_client_slot(&client, &world, session.player_slot);
            receive(now);
            p2e_net_client_poll(&session, now / 1000u, wire_send, &wire);
        }
        if (client.want_scene != P2E_NONE) {
            // The next map of the rotation: load it as the server's snapshots say, then carry on.
            if (p2e_world_init(&world, &pak, client.want_scene, host_arena(), P2E_ARENA_BYTES) != P2E_OK ||
                p2e_netarena_client_entered(&client, &world) != P2E_OK) {
                fprintf(stderr, "error: cannot load the scene the server moved to\n");
                return 1;
            }
        }
        const char* state = status();
        if (lastStatus != state) {
            char title[128];
            snprintf(title, sizeof title, "Mercury Arena | %s", state);
            SDL_SetWindowTitle(display.window, title);
            fprintf(stdout, "%s\n", state);
            lastStatus = state; // a copy: the text is rebuilt
        }

        const bool reachedTick = options.ticks && client.link.have_snapshot && client.link.next_tick >= options.ticks;
        if (client.link.have_snapshot && client.link.status == P2E_NETGAME_RUNNING) {
            if (!nextTick || now > nextTick + NETPLAY_CATCH_UP * NETPLAY_TICK_US) nextTick = now;
            unsigned ran = 0;
            while (now >= nextTick && ran++ < NETPLAY_CATCH_UP) {
                if (!reachedTick && session.phase == P2E_NET_ESTABLISHED) {
                    const P2eNetInputSample held = heldAt(options, display, inputs++);
                    p2e_netarena_client_send(&client, &world, &session, now / 1000u, &held, wire_send, &wire);
                }
                p2e_netarena_client_tick(&client, &world);
                world.sound_count = 0; // no audio device in this client
                nextTick += NETPLAY_TICK_US;
            }
        }

        if (now >= nextDraw || reachedTick) {
            ++frames;
            const bool finished = reachedTick || (options.frames && frames >= options.frames);
            if (finished) p2e_netarena_client_tick(&client, &world); // show the last snapshot
            if (!display.draw(world, finished ? options.screenshot : nullptr)) {
                fprintf(stderr, "error: drawing or saving screenshot: %s\n", SDL_GetError());
                return 1;
            }
            if (finished) {
                if (!client.link.have_snapshot || (options.ticks && !reachedTick)) {
                    fprintf(stderr, "error: frame limit reached in state '%s', snapshot tick %u\n", state,
                            client.link.next_tick);
                    return 1;
                }
                return finish(options);
            }
            nextDraw = now + NETPLAY_TICK_US;
        }
        host_sleep();
    }
}

} // namespace

int main(int argc, char** argv)
{
    Options options;
    if (!parse_options(&options, argc, argv, NETPLAY_ARENA_DESKTOP)) {
        fprintf(stderr, "usage: netplay_arena_desktop --pak GAME.PAK [--actor hex-id] [--address a.b.c.d]\n"
                        "       [--port n | --port-file path] [--pad index | --script file | --pattern hunt|walk|idle]\n"
                        "       [--frames n] [--ticks n] [--screenshot file.bmp] [--result path]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (options.script && !load_script(options.script)) {
        fprintf(stderr, "error: cannot read the script %s\n", options.script);
        return 1;
    }
    if (!host_pak(&pak, options.pak)) return 1;
    const auto result = p2e_netarena_client_init(&client, &world, &pak, host_arena(), P2E_ARENA_BYTES,
                                                 options.actors[0], p2e_behaviours, p2e_behaviour_count);
    if (result != P2E_OK) {
        fprintf(stderr, "error: cannot start the scene: %s\n", p2e_result_string(result));
        return 1;
    }
    if (p2e_netarena_client_add(&client, &world, options.actor_count > 1 ? options.actors[1]
                                                                         : P2E_NETARENA_TEMPLATE_THIRD) == P2E_OK)
        p2e_netarena_client_add(&client, &world,
                                options.actor_count > 2 ? options.actors[2] : P2E_NETARENA_TEMPLATE_FOURTH);

    host_begin();
    if (options.port_file && !(options.address.port = read_port(options.port_file))) {
        fprintf(stderr, "error: no port in %s\n", options.port_file);
        return 1;
    }
    Display display;
    if (!display.open("Mercury Arena | Connecting") || !display.choosePad(options.pad)) {
        fprintf(stderr, "error: %s\n", SDL_GetError());
        return 1;
    }
    display.renderer.prepare(pak);
    P2eUdpEndpoint any{};
    if (options.address.address[0] == 127) {
        any = options.address;
        any.port = 0;
    }
    if (!options.address.port || p2e_udp_open(&wire.socket, &any) != P2E_UDP_OK) {
        fprintf(stderr, "error: cannot open the UDP socket\n");
        return 1;
    }
    wire_seed(&wire, &options, UINT64_C(0x4172656e61));
    const uint64_t now = host_us();
    const uint64_t nonce = (now * UINT64_C(0x9e3779b97f4a7c15)) ^ options.seed ^ reinterpret_cast<uintptr_t>(&wire) ^ 1u;
    const int code = p2e_net_client_start(&session, &options.address, nonce ? nonce : 1,
                                          p2e_netarena_fingerprint(&pak), now / 1000u)
                         ? run(options, display)
                         : 1;
    p2e_udp_close(&wire.socket);
    return code;
}
