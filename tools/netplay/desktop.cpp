#include "client_shared.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>

#include "gl.hpp"
#include "renderer.hpp"

namespace {

constexpr int width = P2E_CANVAS_WIDTH;
constexpr int height = P2E_CANVAS_HEIGHT;

struct Display {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    SDL_Gamepad* pad = nullptr;
    p2e::GlRenderer renderer;
    unsigned source = 0;
    PFNGLBLITFRAMEBUFFERPROC blit = nullptr;

    bool open()
    {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return false;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
        window = SDL_CreateWindow("Mercury Netplay | Connecting", width, height, SDL_WINDOW_OPENGL);
        if (!window || !(context = SDL_GL_CreateContext(window))) return false;
        SDL_GL_SetSwapInterval(0); // The loop paces rendering independently of display refresh.
        blit = reinterpret_cast<PFNGLBLITFRAMEBUFFERPROC>(SDL_GL_GetProcAddress("glBlitFramebuffer"));
        if (!blit || !renderer.init()) return SDL_SetError("OpenGL renderer initialization failed");
        p2e::gl::GenFramebuffers(1, &source);
        return source != 0;
    }

    bool choosePad(uint32_t index)
    {
        if (!index) return true;
        int count = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&count);
        if (ids && index <= static_cast<uint32_t>(count)) pad = SDL_OpenGamepad(ids[index - 1]);
        SDL_free(ids);
        if (!pad) return SDL_SetError("Cannot open gamepad %u (%d recognized)", index, count);
        fprintf(stdout, "gamepad %u: %s\n", index, SDL_GetGamepadName(pad));
        return true;
    }

    bool draw(const char* screenshot)
    {
        const unsigned texture = renderer.render(&world, width, height, nullptr);
        p2e::gl::BindFramebuffer(GL_READ_FRAMEBUFFER, source);
        p2e::gl::FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

        bool saved = true;
        if (screenshot) {
            SDL_Surface* pixels = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
            if (!pixels) return false;
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels->pixels);
            saved = glGetError() == GL_NO_ERROR &&
                    SDL_FlipSurface(pixels, SDL_FLIP_VERTICAL) && SDL_SaveBMP(pixels, screenshot);
            SDL_DestroySurface(pixels);
        }

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        if (w > 0 && h > 0)
            blit(0, 0, width, height, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        p2e::gl::BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return SDL_GL_SwapWindow(window) && saved;
    }

    ~Display()
    {
        if (pad) SDL_CloseGamepad(pad);
        if (context) {
            if (source) p2e::gl::DeleteFramebuffers(1, &source);
            renderer.shutdown();
            SDL_GL_DestroyContext(context);
        }
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

int16_t axis(SDL_Gamepad* pad, SDL_GamepadAxis which)
{
    constexpr int dead = 32767 * 12 / 128; // Same dead zone as editor Play.
    const int value = std::max(-32767, static_cast<int>(SDL_GetGamepadAxis(pad, which)));
    const int magnitude = std::abs(value);
    if (magnitude <= dead) return 0;
    const int scaled = (magnitude - dead) * 32767 / (32767 - dead);
    return static_cast<int16_t>(value < 0 ? -scaled : scaled);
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
            {SDL_GAMEPAD_BUTTON_WEST, P2E_PAD_SQUARE}, {SDL_GAMEPAD_BUTTON_NORTH, P2E_PAD_TRIANGLE},
            {SDL_GAMEPAD_BUTTON_START, P2E_PAD_START}, {SDL_GAMEPAD_BUTTON_BACK, P2E_PAD_SELECT},
        };
        for (const auto& b : buttons)
            if (SDL_GetGamepadButton(display.pad, b.from)) held.buttons |= b.to;
        held.left_x = axis(display.pad, SDL_GAMEPAD_AXIS_LEFTX);
        held.left_y = axis(display.pad, SDL_GAMEPAD_AXIS_LEFTY);
        held.right_x = axis(display.pad, SDL_GAMEPAD_AXIS_RIGHTX);
        held.right_y = axis(display.pad, SDL_GAMEPAD_AXIS_RIGHTY);
    } else if (SDL_GetKeyboardFocus() == display.window) {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) held.buttons |= P2E_PAD_UP;
        if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]) held.buttons |= P2E_PAD_DOWN;
        if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]) held.buttons |= P2E_PAD_LEFT;
        if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) held.buttons |= P2E_PAD_RIGHT;
        if (keys[SDL_SCANCODE_SPACE]) held.buttons |= P2E_PAD_CROSS;
    }
    return held;
}

const char* status()
{
    if (game.status == P2E_NETGAME_SCENE_CHANGED) return "Scene changed";
    if (session.phase == P2E_NET_EXPIRED) return "Server gone";
    if (session.phase == P2E_NET_REJECTED)
        return session.reason == P2E_NET_CONTENT_MISMATCH ? "Rejected (different content)" : "Rejected (server full)";
    if (session.phase != P2E_NET_ESTABLISHED) return "Connecting";
    return game.have_snapshot ? "Playing" : "Waiting for a player";
}

int run(const Options& options, Display& display)
{
    uint64_t nextInput = 0, nextDraw = 0;
    uint32_t inputs = 0, frames = 0;
    const char* lastStatus = "";
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return 0;

        const uint64_t now = host_us();
        if (game.status != P2E_NETGAME_SCENE_CHANGED) {
            receive(now);
            p2e_net_client_poll(&session, now / 1000u, wire_send, &wire);
        }
        const char* state = status();
        if (strcmp(lastStatus, state)) {
            char title[128];
            snprintf(title, sizeof title, "Mercury Netplay | %s", state);
            SDL_SetWindowTitle(display.window, title);
            fprintf(stdout, "%s\n", state);
            lastStatus = state;
        }

        const bool reachedTick = options.ticks && game.have_snapshot && game.next_tick >= options.ticks;
        if (!reachedTick && session.phase == P2E_NET_ESTABLISHED && game.have_snapshot &&
            game.status == P2E_NETGAME_RUNNING) {
            if (!nextInput || now > nextInput + NETPLAY_CATCH_UP * NETPLAY_TICK_US) nextInput = now;
            unsigned ran = 0;
            while (now >= nextInput && ran++ < NETPLAY_CATCH_UP) {
                const auto held = options.script || options.pattern ? held_at(&options, inputs) : liveInput(display);
                p2e_netgame_client_send(&game, &session, now / 1000u, &held, wire_send, &wire);
                nextInput += NETPLAY_TICK_US;
                ++inputs;
            }
        }

        if (now >= nextDraw || reachedTick) {
            ++frames;
            const bool finished = reachedTick || (options.frames && frames >= options.frames);
            if (!display.draw(finished ? options.screenshot : nullptr)) {
                fprintf(stderr, "error: drawing or saving screenshot: %s\n", SDL_GetError());
                return 1;
            }
            if (finished) {
                if (!game.have_snapshot || (options.ticks && !reachedTick)) {
                    fprintf(stderr, "error: frame limit reached in state '%s', snapshot tick %u\n", state, game.next_tick);
                    return 1;
                }
                write_state(stdout, game.next_tick, game.actor_ids, game.position);
                if (options.result) {
                    FILE* out = fopen(options.result, "w");
                    if (!out) {
                        fprintf(stderr, "error: cannot write %s\n", options.result);
                        return 1;
                    }
                    write_state(out, game.next_tick, game.actor_ids, game.position);
                    if (!close_output(out, options.result)) return 1;
                }
                return 0;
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
    if (!parse_options(&options, argc, argv, NETPLAY_DESKTOP)) {
        fprintf(stderr, "usage: netplay_desktop --pak GAME.PAK --actor hex-id [--address a.b.c.d]\n"
                        "       [--port n | --port-file path] [--pad index | --script file | --pattern walk|idle]\n"
                        "       [--frames n] [--ticks n] [--screenshot file.bmp] [--result path]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (options.script && !load_script(options.script)) {
        fprintf(stderr, "error: cannot read the script %s\n", options.script);
        return 1;
    }
    P2ePak pak;
    if (!host_pak(&pak, options.pak)) return 1;
    const auto result = p2e_netgame_client_init(&game, &world, &pak, host_arena(), P2E_ARENA_BYTES,
                                               options.actors, options.actor_count);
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
    if (!display.open() || !display.choosePad(options.pad)) {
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
    wire_seed(&wire, &options, UINT64_C(0x4465736b746f70));
    const uint64_t now = host_us();
    const uint64_t nonce = (now * UINT64_C(0x9e3779b97f4a7c15)) ^ options.seed ^ 1u;
    const int code = p2e_net_client_start(&session, &options.address, nonce ? nonce : 1,
                 p2e_netgame_fingerprint(&pak), now / 1000u) ? run(options, display) : 1;
    p2e_udp_close(&wire.socket);
    return code;
}
