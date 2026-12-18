// Windowed client of the networked race (contract C25, proposed). It draws what the
// server sends with the editor's renderer and runs only the racing template's view
// behaviour (netdirector). It predicts its own car and draws the others a short delay behind.
//
//   netplay_racing_desktop --pak GAME.PAK [--address a.b.c.d]
//       [--port n | --port-file path] [--pad index | --script file | --pattern drive|idle]
//       [--frames n] [--ticks n] [--screenshot file.bmp] [--result path]
//
// Keyboard: W or up is the throttle, S or down the brake, A D or left right steer, space the
// handbrake, return is ready (Start). The pad: cross, square, circle, the D-pad or left stick.
// The window title shows the lifecycle: waiting, press ready, countdown, racing, results. It
// follows the server to its next track. It has no sound.
#include <string>

#include "script.h"

#include <SDL3/SDL_main.h>

#include "display.hpp"
#include "p2e/netrace.h"

namespace {

P2eNetClient session;
P2eNetRaceClient client;
P2ePak pak;
P2eWorld world;
Wire wire;

void receive(uint64_t now_us)
{
    uint8_t data[P2E_NET_MAX_BYTES];
    P2eUdpEndpoint peer;
    size_t length;
    for (unsigned n = 0; n < NETPLAY_DRAIN; ++n) {
        static P2eNetRace snapshot;
        const int got = wire_receive(&wire, &peer, data, &length);
        if (!got) break;
        if (got < 0) continue;
        if (p2e_net_client_receive_race(&session, now_us / 1000u, &peer, data, length,
                                         &snapshot) != P2E_NET_DELIVERED) continue;
        // Tick 0 is the server waiting for players: nothing to follow yet.
        if (!client.link.have_snapshot && !snapshot.next_tick) continue;
        p2e_netrace_client_snapshot(&client, &world, &snapshot, &session.snapshot_ack);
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
            {SDL_GAMEPAD_BUTTON_SOUTH, P2E_PAD_CROSS}, {SDL_GAMEPAD_BUTTON_WEST, P2E_PAD_SQUARE},
            {SDL_GAMEPAD_BUTTON_EAST, P2E_PAD_CIRCLE},
            {SDL_GAMEPAD_BUTTON_START, P2E_PAD_START},
        };
        for (const auto& b : buttons)
            if (SDL_GetGamepadButton(display.pad, b.from)) held.buttons |= b.to;
        held.left_x = axis(display.pad, SDL_GAMEPAD_AXIS_LEFTX);
    } else if (SDL_GetKeyboardFocus() == display.window) {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) held.buttons |= P2E_PAD_CROSS;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) held.buttons |= P2E_PAD_SQUARE;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) held.buttons |= P2E_PAD_LEFT;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) held.buttons |= P2E_PAD_RIGHT;
        if (keys[SDL_SCANCODE_SPACE]) held.buttons |= P2E_PAD_CIRCLE;
        if (keys[SDL_SCANCODE_RETURN]) held.buttons |= P2E_PAD_START;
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
        if (m.state == P2E_NETMATCH_READY && !((m.ready >> session.player_slot) & 1u) && !readyTicks) readyTicks = 12;
        if (readyTicks) {
            --readyTicks;
            held.buttons = P2E_PAD_START;
        }
        return held;
    }
    if (!strcmp(o.pattern, "drive")) p2e_netrace_client_pilot(&client, &world, &held);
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
    if (!client.link.have_snapshot) return "Waiting for the race";
    char line[64] = "";
    if (client.match.seen) p2e_netmatch_text(&client.match.info, session.player_slot, line, sizeof line);
    snprintf(text, sizeof text, "Racing as player %u%s%s", session.player_slot + 1u, line[0] ? " | " : "", line);
    return text;
}

// What this client holds of the race: its own car (as drawn), and every car's place and laps from the
// newest snapshot, in the words of the server's result.
void write(FILE* out)
{
    fprintf(out, "final tick %lu slot %u state %s\n", static_cast<unsigned long>(client.link.next_tick),
            session.player_slot, client.match.seen ? p2e_netmatch_state_name(client.match.info.state) : "none");
    for (unsigned n = 0; n < client.cars; ++n) {
        const P2eVehicleState* car = p2e_vehicle(&world, client.entity[n]);
        if (!car) continue;
        fprintf(out, "car %u place %u finished %u laps %u finish_steps %lu x %.2f z %.2f\n", n,
                static_cast<unsigned>(car->place), car->finish_steps ? 1u : 0u, static_cast<unsigned>(car->lap),
                static_cast<unsigned long>(car->finish_steps), static_cast<double>(car->position[0]),
                static_cast<double>(car->position[2]));
    }
    fprintf(out, "prediction commands %lu replayed %lu most %lu reconciled %lu corrected %lu blended %lu snapped %lu skipped %lu\n",
            static_cast<unsigned long>(client.stats.commands), static_cast<unsigned long>(client.stats.replayed),
            static_cast<unsigned long>(client.stats.most_replayed), static_cast<unsigned long>(client.stats.reconciled),
            static_cast<unsigned long>(client.stats.corrected), static_cast<unsigned long>(client.stats.blended),
            static_cast<unsigned long>(client.stats.snapped), static_cast<unsigned long>(client.stats.skipped));
}

int finish(const Options& options)
{
    write(stdout);
    if (!options.result) return 0;
    FILE* out = fopen(options.result, "w");
    if (!out) {
        fprintf(stderr, "error: cannot write %s\n", options.result);
        return 1;
    }
    write(out);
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
            if (session.phase == P2E_NET_ESTABLISHED) p2e_netrace_client_slot(&client, &world, session.player_slot);
            receive(now);
            p2e_net_client_poll(&session, now / 1000u, wire_send, &wire);
        }
        if (client.want_scene != P2E_NONE) {
            // The next track of the rotation: load it as the server's snapshots say, then carry on.
            if (p2e_world_init(&world, &pak, client.want_scene, host_arena(), P2E_ARENA_BYTES) != P2E_OK ||
                p2e_netrace_client_entered(&client, &world) != P2E_OK) {
                fprintf(stderr, "error: cannot load the scene the server moved to\n");
                return 1;
            }
        }
        const char* state = status();
        if (lastStatus != state) {
            char title[128];
            snprintf(title, sizeof title, "Mercury Racing | %s", state);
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
                    p2e_netrace_client_send(&client, &world, &session, now / 1000u, &held, wire_send, &wire);
                }
                p2e_netrace_client_tick(&client, &world);
                world.sound_count = 0; // no audio device in this client
                nextTick += NETPLAY_TICK_US;
            }
        }

        if (now >= nextDraw || reachedTick) {
            ++frames;
            const bool finished = reachedTick || (options.frames && frames >= options.frames);
            if (finished) p2e_netrace_client_tick(&client, &world); // show the last snapshot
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
    if (!parse_options(&options, argc, argv, NETPLAY_RACING_DESKTOP)) {
        fprintf(stderr, "usage: netplay_racing_desktop --pak GAME.PAK [--address a.b.c.d]\n"
                        "       [--port n | --port-file path] [--pad index | --script file | --pattern drive|idle]\n"
                        "       [--frames n] [--ticks n] [--screenshot file.bmp] [--result path]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (options.script && !load_script(options.script)) {
        fprintf(stderr, "error: cannot read the script %s\n", options.script);
        return 1;
    }
    if (!host_pak(&pak, options.pak)) return 1;
    const auto result = p2e_netrace_client_init(&client, &world, &pak, host_arena(), P2E_ARENA_BYTES,
                                                p2e_behaviours, p2e_behaviour_count);
    if (result != P2E_OK) {
        fprintf(stderr, "error: cannot start the scene: %s\n", p2e_result_string(result));
        return 1;
    }

    host_begin();
    if (options.port_file && !(options.address.port = read_port(options.port_file))) {
        fprintf(stderr, "error: no port in %s\n", options.port_file);
        return 1;
    }
    Display display;
    if (!display.open("Mercury Racing | Connecting") || !display.choosePad(options.pad)) {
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
    wire_seed(&wire, &options, UINT64_C(0x5261636531));
    const uint64_t now = host_us();
    const uint64_t nonce = (now * UINT64_C(0x9e3779b97f4a7c15)) ^ options.seed ^ reinterpret_cast<uintptr_t>(&wire) ^ 1u;
    const int code = p2e_net_client_start(&session, &options.address, nonce ? nonce : 1,
                                          p2e_netrace_fingerprint(&pak), now / 1000u)
                         ? run(options, display)
                         : 1;
    p2e_udp_close(&wire.socket);
    return code;
}
