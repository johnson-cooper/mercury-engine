// Test ELF only (M-033). In the scripted enemy scene it feeds the pad input of
// tests/unit/core/enemy through GNU ld --wrap and prints the result line the
// host test also builds. In the benchmark scene enemy.mjs writes, which has an
// entity tagged "bench-agent", it draws grids over the cooked one and times the
// path search with the EE cycle counter.
#include "../../scripts/enemy.h"
#include <stdint.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_p2e_nav_update(P2eWorld *);

#define SIDE 128
#define REPEATS 4
#define MOST_STEPS 512

static inline uint32_t cycles(void)
{
    uint32_t count;
    __asm__ volatile("sync.p\n\tmfc0 %0, $9" : "=r"(count));
    return count;
}

// The searches of the scripted scene, one reading per step that expanded.
static uint32_t live_steps, live_worst, live_expanded;
static uint64_t live_cycles;

void __wrap_p2e_nav_update(P2eWorld *w)
{
    const uint32_t start = cycles();
    uint32_t took;
    __real_p2e_nav_update(w);
    took = cycles() - start;
    if (!w->nav_expanded) return;
    live_steps++;
    live_expanded += w->nav_expanded;
    live_cycles += took;
    if (took > live_worst) live_worst = took;
}

static int open_island(int x, int z)
{
    const int ring = (x >= 60 && x <= 68 && (z == 60 || z == 68)) || (z >= 60 && z <= 68 && (x == 60 || x == 68));
    return !ring;
}

static int scatter(int x, int z)
{
    uint32_t h = (uint32_t)(z * SIDE + x) * 2654435761u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (x + z < 3) || (x + z > 2 * SIDE - 5) || h % 100u >= 10u;
}

static int pillars_island(int x, int z) { return open_island(x, z) && !(x % 4 == 2 && z % 4 == 2); }

// Walls every sixth row, their gaps at alternate ends.
static int serpentine(int x, int z) { return z % 6 != 3 || x == ((z / 6) % 2 ? 0 : SIDE - 1); }

static int everywhere(int x, int z) { return x >= 0 && z >= 0; }

static void paint(P2eNavGrid *grid, int (*walkable)(int, int))
{
    static const int step[8][2] = P2E_NAV_STEP;
    int16_t *floor = (int16_t *)(grid + 1);
    uint8_t *links = (uint8_t *)(floor + SIDE * SIDE);
    for (int z = 0; z < SIDE; z++) {
        for (int x = 0; x < SIDE; x++) {
            const int open = walkable(x, z);
            uint8_t mask = 0;
            floor[z * SIDE + x] = open ? 0 : P2E_NAV_BLOCKED;
            for (int d = 0; open && d < 8; d++) {
                const int nx = x + step[d][0], nz = z + step[d][1];
                if (nx < 0 || nz < 0 || nx >= SIDE || nz >= SIDE) continue;
                if (walkable(nx, nz) && walkable(nx, z) && walkable(x, nz)) mask |= (uint8_t)(1u << d);
            }
            links[z * SIDE + x] = mask;
        }
    }
}

static void centre(const P2eNavGrid *g, int x, int z, float out[3])
{
    out[0] = g->origin[0] + ((float)x + 0.5f) * g->cell_size;
    out[1] = 0.0f;
    out[2] = g->origin[1] + ((float)z + 0.5f) * g->cell_size;
}

static const char *status_name(P2ePathStatus s)
{
    static const char *const names[] = {"idle", "pending", "ready", "none", "open-limit", "length-limit"};
    return (unsigned)s < 6u ? names[s] : "refused";
}

// One search, timed step by step. Each step keeps its best time of REPEATS,
// which leaves out interrupts.
static void measure(P2eWorld *w, const char *name, uint32_t agent, int (*walkable)(int, int), int sx, int sz, int gx, int gz)
{
    static uint32_t best[MOST_STEPS];
    P2eNavGrid *grid = (P2eNavGrid *)((uint8_t *)w->scene + w->scene->section[P2E_SEC_NAV].offset);
    float from[3], to[3];
    uint32_t steps = 0, expanded = 0, worst = 0, waypoints = 0;
    uint64_t total = 0;
    P2ePathStatus status = P2E_PATH_IDLE;
    paint(grid, walkable);
    centre(grid, sx, sz, from);
    centre(grid, gx, gz, to);
    for (int i = 0; i < MOST_STEPS; i++) best[i] = UINT32_MAX;
    for (int repeat = 0; repeat < REPEATS; repeat++) {
        uint32_t step = 0;
        expanded = 0;
        p2e_path_cancel(w, agent);
        p2e_path_request(w, agent, from, to);
        while (p2e_path_status(w, agent) == P2E_PATH_PENDING && step < MOST_STEPS) {
            const uint32_t start = cycles();
            uint32_t took;
            __real_p2e_nav_update(w);
            took = cycles() - start;
            if (took < best[step]) best[step] = took;
            expanded += w->nav_expanded;
            step++;
        }
        steps = step;
        status = p2e_path_status(w, agent);
        waypoints = p2e_path_count(w, agent);
    }
    for (uint32_t i = 0; i < steps; i++) {
        total += best[i];
        if (best[i] > worst) worst = best[i];
    }
    printf("P2E bench set=%s status=%s waypoints=%u steps=%u expanded=%u total=%u avg_step=%u worst_step=%u (cycles)\n",
           name, status_name(status), (unsigned)waypoints, (unsigned)steps, (unsigned)expanded, (unsigned)total,
           (unsigned)(steps ? total / steps : 0), (unsigned)worst);
}

static void bench(P2eWorld *w, uint32_t agent)
{
    const P2eNavGrid *grid = (const P2eNavGrid *)((const uint8_t *)w->scene + w->scene->section[P2E_SEC_NAV].offset);
    if (grid->width != SIDE || grid->height != SIDE) return;
    printf("P2E bench grid=%ux%u arena=%u expansions=%u open=%u\n", (unsigned)grid->width, (unsigned)grid->height,
           (unsigned)p2e_world_memory(w->pak, w->scene_entry), P2E_NAV_EXPANSIONS, P2E_NAV_OPEN);
    measure(w, "straight", agent, everywhere, 0, 0, SIDE - 1, SIDE - 1);
    measure(w, "island", agent, open_island, 0, 0, 64, 64);
    measure(w, "pillars-island", agent, pillars_island, 0, 0, 64, 64);
    measure(w, "scatter", agent, scatter, 0, 0, SIDE - 1, SIDE - 1);
    measure(w, "serpentine", agent, serpentine, 0, 0, 0, SIDE - 1);
    printf("P2E bench done\n");
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    static uint32_t step;
    static EnemyRun run;
    const uint32_t agent = p2e_find(w, p2e_hash("bench-agent"), P2E_NONE);
    P2eInput input;
    (void)pad;
    if (agent != P2E_NONE) {
        input = enemy_input(0);
        __real_p2e_world_update(w, dt, &input);
        if (++step == 30) bench(w, agent);
        return;
    }
    input = enemy_input(step);
    __real_p2e_world_update(w, dt, &input);
    enemy_watch(w, step, &run);
    if (++step == ENEMY_STEPS) {
        char line[512];
        enemy_report(w, &run, line, sizeof line);
        printf("P2E enemy result %s\n", line);
        printf("P2E enemy steps=%u expanded=%u avg_step=%u worst_step=%u (cycles)\n", (unsigned)live_steps,
               (unsigned)live_expanded, (unsigned)(live_steps ? live_cycles / live_steps : 0), (unsigned)live_worst);
        printf("P2E enemy done dropped=%u\n", (unsigned)w->dropped_events);
    }
}
