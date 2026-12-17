// Windowed client of the co-op role-playing game (contract C24). It draws what
// the server sends with the editor's renderer and runs only the template
// script's view behaviours.
//
//   netplay_rpg_desktop --pak GAME.PAK [--address a.b.c.d] [--port n | --port-file path]
//       [--pad index | --script file | --pattern bot|idle] [--rules real|turns]
//       [--frames n] [--ticks n] [--screenshot file.bmp] [--result path]
//
// Keyboard: W A S D walk and pick, space acts, Q or tab opens the bag, K backs
// out. It has no sound. With --pattern bot it plays by itself and stops once the
// ending has been on show for two seconds.
#include "script.h"

#include <SDL3/SDL_main.h>

#include "display.hpp"
#include "rpg_bot.h"
#include "rpg_tool.h"

namespace {

P2eNetClient session;
P2eNetPartyClient client;
P2eWorld world;
Wire wire;
RpgBot bot;
P2ePak pak;

bool receive(uint64_t now_us)
{
    uint8_t data[P2E_NET_MAX_BYTES];
    P2eUdpEndpoint peer;
    size_t length;
    for (unsigned n = 0; n < NETPLAY_DRAIN; ++n) {
        static P2eNetParty snapshot;
        const int got = wire_receive(&wire, &peer, data, &length);
        if (!got) break;
        if (got < 0) continue;
        if (p2e_net_client_receive_party(&session, now_us / 1000u, &peer, data, length,
                                         &snapshot) != P2E_NET_DELIVERED) continue;
        // Tick 0 is the server waiting for players: nothing to follow yet.
        if (!client.link.have_snapshot && !snapshot.next_tick) continue;
        p2e_netparty_client_snapshot(&client, &world, &snapshot, &session.snapshot_ack);
        if (client.want_scene != P2E_NONE) {
            if (p2e_world_init(&world, &pak, client.want_scene, host_arena(), P2E_ARENA_BYTES) != P2E_OK) return false;
            p2e_netparty_client_entered(&client, &world);
            printf("scene %lu\n", static_cast<unsigned long>(world.scene_entry));
        }
    }
    return true;
}

P2eNetInputSample liveInput(const Display& display)
{
    P2eNetInputSample held{};
    if (display.pad) {
        if (!SDL_GamepadConnected(display.pad)) return held;
        const struct { SDL_GamepadButton from; uint16_t to; } buttons[] = {
            {SDL_GAMEPAD_BUTTON_DPAD_UP, P2E_PAD_UP}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, P2E_PAD_DOWN},
            {SDL_GAMEPAD_BUTTON_DPAD_LEFT, P2E_PAD_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, P2E_PAD_RIGHT},
            {SDL_GAMEPAD_BUTTON_SOUTH, P2E_PAD_CROSS}, {SDL_GAMEPAD_BUTTON_EAST, P2E_PAD_CIRCLE},
            {SDL_GAMEPAD_BUTTON_NORTH, P2E_PAD_TRIANGLE},
        };
        for (const auto& b : buttons)
            if (SDL_GetGamepadButton(display.pad, b.from)) held.buttons |= b.to;
        held.left_x = axis(display.pad, SDL_GAMEPAD_AXIS_LEFTX);
        held.left_y = axis(display.pad, SDL_GAMEPAD_AXIS_LEFTY);
    } else if (SDL_GetKeyboardFocus() == display.window) {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) held.buttons |= P2E_PAD_UP;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) held.buttons |= P2E_PAD_DOWN;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) held.buttons |= P2E_PAD_LEFT;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) held.buttons |= P2E_PAD_RIGHT;
        if (keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_RETURN]) held.buttons |= P2E_PAD_CROSS;
        if (keys[SDL_SCANCODE_Q] || keys[SDL_SCANCODE_TAB]) held.buttons |= P2E_PAD_TRIANGLE;
        if (keys[SDL_SCANCODE_K]) held.buttons |= P2E_PAD_CIRCLE;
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
    if (!strcmp(o.pattern, "bot")) return rpg_bot(&bot, &world);
    return held;
}

const char* status()
{
    if (session.phase == P2E_NET_EXPIRED) return "Server gone";
    if (session.phase == P2E_NET_REJECTED)
        return session.reason == P2E_NET_CONTENT_MISMATCH ? "Rejected (different content)" : "Rejected (server full)";
    if (session.phase != P2E_NET_ESTABLISHED) return "Connecting";
    if (!client.link.have_snapshot) return "Waiting for a player";
    return session.player_slot ? "Playing as player 2" : "Playing as player 1";
}

void write(FILE* out)
{
    rpg_write_state(out, client.link.next_tick, &world, &client.game);
    fprintf(out, "client snapshots %lu stale %lu mismatched %lu loads %u ending %lu\n",
            static_cast<unsigned long>(client.link.accepted), static_cast<unsigned long>(client.link.stale),
            static_cast<unsigned long>(client.link.mismatched), client.loads, static_cast<unsigned long>(bot.ended));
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
    const char* lastStatus = "";
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return 0;

        const uint64_t now = host_us();
        if (session.phase == P2E_NET_ESTABLISHED) p2e_netparty_client_slot(&client, &world, session.player_slot);
        if (!receive(now)) {
            fprintf(stderr, "error: cannot load a scene\n");
            return 1;
        }
        p2e_net_client_poll(&session, now / 1000u, wire_send, &wire);
        const char* state = status();
        if (strcmp(lastStatus, state)) {
            char title[128];
            snprintf(title, sizeof title, "The Quiet Bell | %s", state);
            SDL_SetWindowTitle(display.window, title);
            fprintf(stdout, "%s\n", state);
            lastStatus = state;
        }

        // The server's last snapshots stop: a finished bot leaves then.
        const bool ended = (options.ticks && client.link.have_snapshot && client.link.next_tick >= options.ticks) ||
                           (session.phase == P2E_NET_EXPIRED && bot.ended);
        if (client.link.have_snapshot && !ended) {
            if (!nextTick || now > nextTick + NETPLAY_CATCH_UP * NETPLAY_TICK_US) nextTick = now;
            unsigned ran = 0;
            while (now >= nextTick && ran++ < NETPLAY_CATCH_UP) {
                if (session.phase == P2E_NET_ESTABLISHED) {
                    const P2eNetInputSample held = heldAt(options, display, inputs++);
                    p2e_netparty_client_send(&client, &session, now / 1000u, &held, wire_send, &wire);
                }
                p2e_netparty_client_tick(&client, &world);
                world.sound_count = 0; // no audio device in this client
                nextTick += NETPLAY_TICK_US;
            }
        }
        if (!ended && session.phase == P2E_NET_EXPIRED) {
            fprintf(stderr, "error: the server has gone at snapshot tick %u\n", client.link.next_tick);
            return 1;
        }

        if (now >= nextDraw || ended) {
            ++frames;
            const bool finished = ended || (options.frames && frames >= options.frames);
            if (finished) p2e_netparty_client_authority(&client, &world);
            if (finished) p2e_view_update(&world, 1.0f / 60.0f);
            if (!display.draw(world, finished ? options.screenshot : nullptr)) {
                fprintf(stderr, "error: drawing or saving screenshot: %s\n", SDL_GetError());
                return 1;
            }
            if (finished) {
                if (!client.link.have_snapshot) {
                    fprintf(stderr, "error: frame limit reached in state '%s'\n", state);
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
    if (!parse_options(&options, argc, argv, NETPLAY_RPG_DESKTOP)) {
        fprintf(stderr, "usage: netplay_rpg_desktop --pak GAME.PAK [--address a.b.c.d] [--port n | --port-file path]\n"
                        "       [--pad index | --script file | --pattern bot|idle] [--rules real|turns]\n"
                        "       [--frames n] [--ticks n] [--screenshot file.bmp] [--result path]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (options.script && !load_script(options.script)) {
        fprintf(stderr, "error: cannot read the script %s\n", options.script);
        return 1;
    }
    if (!host_pak(&pak, options.pak)) return 1;
    const auto result = p2e_netparty_client_init(&client, &world, &pak, host_arena(), P2E_ARENA_BYTES,
                                                 P2E_NETPARTY_TEMPLATE_GUEST, p2e_behaviours, p2e_behaviour_count);
    if (result != P2E_OK) {
        fprintf(stderr, "error: cannot start the scene: %s\n", p2e_result_string(result));
        return 1;
    }
    rpg_bot_init(&bot, options.rules);

    host_begin();
    if (options.port_file && !(options.address.port = read_port(options.port_file))) {
        fprintf(stderr, "error: no port in %s\n", options.port_file);
        return 1;
    }
    Display display;
    if (!display.open("The Quiet Bell | Connecting") || !display.choosePad(options.pad)) {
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
    wire_seed(&wire, &options, UINT64_C(0x5250474c));
    const uint64_t now = host_us();
    const uint64_t nonce = (now * UINT64_C(0x9e3779b97f4a7c15)) ^ options.seed ^ reinterpret_cast<uintptr_t>(&wire) ^ 1u;
    const int code = p2e_net_client_start(&session, &options.address, nonce ? nonce : 1,
                                          p2e_netparty_fingerprint(&pak), now / 1000u)
                         ? run(options, display)
                         : 1;
    p2e_udp_close(&wire.socket);
    return code;
}
