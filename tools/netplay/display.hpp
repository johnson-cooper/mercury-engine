// The window, renderer and gamepad of the two netplay desktop clients.
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "gl.hpp"
#include "p2e/net.h"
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

    bool open(const char* title)
    {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return false;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
        window = SDL_CreateWindow(title, width, height, SDL_WINDOW_OPENGL);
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

    bool draw(const P2eWorld& shown, const char* screenshot)
    {
        const unsigned texture = renderer.render(&shown, width, height, nullptr);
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

} // namespace
