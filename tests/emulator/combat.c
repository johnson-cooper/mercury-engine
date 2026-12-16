// Test ELF only (M-032). In the scripted combat scene it feeds the pad input of
// tests/unit/core/combat through GNU ld --wrap and prints the result line the
// host test also builds. In the benchmark scene combat.mjs writes, which has
// entities tagged "bench-target", it times p2e_hitscan with the EE cycle counter.
#include "../../scripts/combat.h"
#include "p2e/query.h"
#include <math.h>
#include <stdio.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);

#define RAYS 256
#define REPEATS 8

static inline uint32_t cycles(void)
{
    uint32_t count;
    __asm__ volatile("sync.p\n\tmfc0 %0, $9" : "=r"(count));
    return count;
}

// Times every ray once as it comes and then keeps its best of REPEATS, which
// leaves out interrupts and most cache misses.
static void measure(const P2eWorld *w, const char *name, float origin[RAYS][3], float toward[RAYS][3])
{
    const P2eQueryFilter triangles = {P2E_QUERY_STATIC, -1.0f};
    uint64_t first = 0, warm = 0, grid = 0;
    uint32_t first_max = 0, warm_max = 0, cells = 0, candidates = 0;
    unsigned targets = 0, geometry = 0, misses = 0, errors = 0;
    for (int i = 0; i < RAYS; i++) {
        P2eShot shot;
        P2eQueryHit hit;
        P2eQueryResult result = P2E_QUERY_MISS;
        uint32_t best = UINT32_MAX, best_grid = UINT32_MAX;
        for (int repeat = 0; repeat < REPEATS; repeat++) {
            uint32_t start = cycles(), took;
            result = p2e_hitscan(w, origin[i], toward[i], 64.0f, p2e_player(w), &shot);
            took = cycles() - start;
            if (!repeat) {
                first += took;
                if (took > first_max) first_max = took;
            }
            if (took < best) best = took;
            start = cycles();
            p2e_query_ray(w, origin[i], toward[i], 64.0f, triangles, &hit);
            took = cycles() - start;
            if (took < best_grid) best_grid = took;
        }
        warm += best;
        grid += best_grid;
        if (best > warm_max) warm_max = best;
        cells += hit.cells;
        candidates += hit.candidates;
        if (result == P2E_QUERY_INVALID) errors++;
        else if (result == P2E_QUERY_MISS) misses++;
        else if (shot.target == P2E_NONE) geometry++;
        else targets++;
    }
    printf("P2E bench set=%s rays=%d target=%u geometry=%u miss=%u invalid=%u first_avg=%u first_max=%u warm_avg=%u "
           "warm_max=%u grid_only_avg=%u cells_avg=%u candidates_avg=%u (cycles)\n",
           name, RAYS, targets, geometry, misses, errors, (unsigned)(first / RAYS), (unsigned)first_max,
           (unsigned)(warm / RAYS), (unsigned)warm_max, (unsigned)(grid / RAYS), (unsigned)(cells / RAYS),
           (unsigned)(candidates / RAYS));
}

static void bench(P2eWorld *w)
{
    static float origin[RAYS][3], toward[RAYS][3];
    float eye[3], look[3];
    unsigned targets = 0;
    for (uint32_t e = P2E_NONE; (e = p2e_find(w, p2e_hash("bench-target"), e)) != P2E_NONE;) {
        p2e_set_health(w, e, 100);
        targets++;
    }
    if (!p2e_aim(w, eye, look)) return;
    printf("P2E bench targets=%u entities=%u\n", targets, (unsigned)p2e_entity_count(w));
    // From the player, all the way round, a little up and down.
    for (int i = 0; i < RAYS; i++) {
        const float yaw = (float)i * 6.2831853f / RAYS + 0.001f;
        for (int k = 0; k < 3; k++) origin[i][k] = eye[k];
        toward[i][0] = -sinf(yaw);
        toward[i][1] = (float)(i % 5 - 2) * 0.03f;
        toward[i][2] = -cosf(yaw);
    }
    measure(w, "around", origin, toward);
    // Over everything, from one corner towards the other: the longest walk.
    for (int i = 0; i < RAYS; i++) {
        origin[i][0] = -19.0f + (float)(i % 16) * 0.1f;
        origin[i][1] = 3.0f;
        origin[i][2] = -19.0f;
        toward[i][0] = 1.0f;
        toward[i][1] = 0.0f;
        toward[i][2] = 1.0f + (float)(i / 16) * 0.001f;
    }
    measure(w, "diagonal", origin, toward);
    printf("P2E bench done\n");
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    static uint32_t step;
    P2eInput input;
    (void)pad;
    if (p2e_find(w, p2e_hash("bench-target"), P2E_NONE) != P2E_NONE) {
        input = combat_input(0);
        __real_p2e_world_update(w, dt, &input);
        if (++step == 30) bench(w);
        return;
    }
    input = combat_input(step);
    __real_p2e_world_update(w, dt, &input);
    if (++step == COMBAT_STEPS) {
        char line[512];
        combat_report(w, line, sizeof line);
        printf("P2E combat result %s\n", line);
        printf("P2E combat done dropped=%u\n", (unsigned)w->dropped_events);
    }
}
