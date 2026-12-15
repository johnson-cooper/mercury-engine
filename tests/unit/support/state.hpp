// Simulation state of a world as bytes, field by field (no padding, no pointers),
// to compare two runs of the same build exactly. Not portable between compilers:
// never commit these bytes or a hash of them.
#pragma once

#include <cstdint>
#include <vector>

#include "p2e/game.h"
#include "p2e/runtime.h"

struct State {
    std::vector<std::uint8_t> bytes;
    template <class T> void put(const T& value) // scalars, arrays of them, and padding-free structs
    {
        const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
        bytes.insert(bytes.end(), p, p + sizeof value);
    }
};

inline void capture(State& s, const P2eWorld& w)
{
    static_assert(sizeof(P2eEntity) == 12 * 4, "a field was added to P2eEntity: check for padding");
    static_assert(sizeof(P2eEvent) == 3 * 4 && sizeof(P2eTimer) == 4 * 4 && sizeof(P2eAnimationState) == 2 * 4);
    const std::uint32_t entities = w.scene->section[P2E_SEC_ENTITY].count;
    s.put(w.scene_entry);
    for (std::uint32_t i = 0; i < entities; i++) {
        s.put(w.entities[i]);
        s.put(w.matrices[i]);
        s.put(w.visible[i]);
        s.put(w.activated[i]);
        s.put(w.clips[i]);
    }
    s.put(w.time);
    s.put(w.camera);
    s.put(w.previous_buttons);
    const P2ePlayerState& p = w.player;
    s.put(p.velocity);
    s.put(p.spawn);
    s.put(p.coyote);
    s.put(p.jump_buffer);
    s.put(p.animation_time);
    s.put(p.clip);
    s.put(p.grounded);
    s.put(p.facing_left);
    s.put(p.spawn3);
    s.put(p.yaw);
    s.put(p.pitch);
    s.put(p.spawn_yaw);
    s.put(p.rise);
    s.put(w.collected);
    s.put(w.next_scene);
    s.put(w.pending_scene);
    s.put(w.fade);
    s.put(w.sound_count);
    for (std::uint32_t i = 0; i < w.sound_count; i++) s.put(w.sounds[i]);
    s.put(w.event_count);
    s.put(w.dropped_events);
    for (std::uint32_t i = 0; i < w.event_count; i++) s.put(w.events[i]);
    for (const P2eTimer& t : w.timers) {
        s.put(t.name);
        if (!t.name) continue; // a free slot keeps nothing
        s.put(t.entity);
        s.put(t.remaining);
        s.put(t.period);
    }
    for (std::uint32_t i = 0; i < w.scene->section[P2E_SEC_SCRIPT].count; i++) {
        const P2eScript& x = w.scripts[i];
        s.put(x.entity);
        s.put(x.behaviour);
        s.put(x.ref);
        s.put(x.flags);
        s.put(x.param);
        s.put(x.state.bytes);
    }
    for (std::uint32_t i = 0; i < w.scene->section[P2E_SEC_ANIMATION].count; i++) s.put(w.animations[i]);
    for (std::uint32_t i = 0; i < 4u * w.scene->section[P2E_SEC_MESH].count; i++) s.put(w.spheres[i]);
    if (w.game) s.put(w.game->var);
}

// FNV-1a, to keep one number per step.
inline std::uint64_t stateHash(const P2eWorld& w)
{
    State s;
    capture(s, w);
    std::uint64_t h = 1469598103934665603ull;
    for (const std::uint8_t b : s.bytes) h = (h ^ b) * 1099511628211ull;
    return h;
}
