// Test ELF only (M-037), used by skinning.mjs through GNU ld --wrap. It times the
// two skinning calls with the EE cycle counter, keeps the clips of entities
// tagged "skin-bench" blending, and for one tagged "skin-dump" prints a mid-blend
// state with the vertices skinned from it, for the host to repeat.
#include "p2e/game.h"
#include "p2e/skin.h"
#include <stdio.h>
#include <string.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_p2e_skin_palette(const void *, const P2eSkinState *, float (*)[12]);
void __real_p2e_skin_vertices(const void *, const float (*)[12], const float *, const float *, float *, float *);

static unsigned updates, calls, blending, vertices, dumping;
static uint64_t palette_total, vertex_total;
static uint32_t palette_min = UINT32_MAX, vertex_min = UINT32_MAX;
static P2eSkinState posed;

static inline uint32_t cycles(void)
{
    uint32_t count;
    __asm__ volatile("sync.p\n\tmfc0 %0, $9" : "=r"(count));
    return count;
}

static unsigned bits(float value)
{
    uint32_t out;
    memcpy(&out, &value, sizeof out);
    return (unsigned)out;
}

void __wrap_p2e_skin_palette(const void *skin, const P2eSkinState *s, float (*palette)[12])
{
    const uint32_t start = cycles();
    uint32_t took;
    __real_p2e_skin_palette(skin, s, palette);
    took = cycles() - start;
    palette_total += took;
    if (took < palette_min) palette_min = took;
    posed = *s;
}

void __wrap_p2e_skin_vertices(const void *skin, const float (*palette)[12], const float *positions,
                              const float *normals, float *out_positions, float *out_normals)
{
    const uint32_t start = cycles();
    uint32_t took, v;
    __real_p2e_skin_vertices(skin, palette, positions, normals, out_positions, out_normals);
    took = cycles() - start;
    vertex_total += took;
    if (took < vertex_min) vertex_min = took;
    vertices = ((const P2eSkinHeader *)skin)->vertex_count;
    ++calls;
    blending += posed.blend_left > 0;
    if (dumping != 1) return;
    dumping = 2;
    printf("P2E skin state %u %08x %u %08x %08x %08x %08x %u\n", (unsigned)posed.clip, bits(posed.time),
           (unsigned)posed.from, bits(posed.from_time), bits(posed.blend_left), bits(posed.blend_length),
           bits(posed.speed), (unsigned)posed.flags);
    for (v = 0; v < vertices; v++) {
        const float *p = out_positions + 4u * v, *n = out_normals + 4u * v;
        printf("P2E skin v %u %08x %08x %08x %08x %08x %08x\n", (unsigned)v, bits(p[0]), bits(p[1]), bits(p[2]),
               bits(n[0]), bits(n[1]), bits(n[2]));
    }
    printf("P2E skin done\n");
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *input)
{
    uint32_t e;
    __real_p2e_world_update(w, dt, input);
    ++updates;
    if ((e = p2e_find(w, p2e_hash("skin-dump"), P2E_NONE)) != P2E_NONE) {
        if (updates == 60) p2e_skin_play(w, e, p2e_hash("wave"), 1.0f, 1);
        if (updates == 90) dumping = 1;
    }
    /* A blend longer than the time between switches, so one is always running. */
    for (e = P2E_NONE; (e = p2e_find(w, p2e_hash("skin-bench"), e)) != P2E_NONE;)
        if (updates % 240u == 1u) p2e_skin_play(w, e, p2e_hash(updates / 240u % 2u ? "walk" : "idle"), 5.0f, 1);
    if (updates == 180) { /* measure a settled scene */
        calls = blending = 0;
        palette_total = vertex_total = 0;
        palette_min = vertex_min = UINT32_MAX;
    }
    if (updates == 480)
        printf("P2E skin bench calls=%u blending=%u vertices=%u palette_avg=%u palette_min=%u vertex_avg=%u "
               "vertex_min=%u (cycles per instance)\n",
               calls, blending, vertices, calls ? (unsigned)(palette_total / calls) : 0u,
               calls ? (unsigned)palette_min : 0u, calls ? (unsigned)(vertex_total / calls) : 0u,
               calls ? (unsigned)vertex_min : 0u);
}
