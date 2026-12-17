/* Host half of tests/emulator/vehicles.mjs: runs the startup scene of a cooked
 * PAK with the engine's own code and prints each lap and finish as the check's
 * script does on the console.
 *   p2e_race_dump <GAME.PAK> [steps] */
#include <stdio.h>
#include <stdlib.h>

#include "p2e/game.h"
#include "p2e/runtime.h"

int main(int argc, char **argv)
{
    static P2eWorld world;
    static P2eGame game;
    FILE *file;
    long size, steps, step;
    uint8_t *data, *arena;
    P2ePak pak;
    size_t need;
    uint32_t e, laps[P2E_MAX_ENTITIES] = {0};
    uint8_t finished[P2E_MAX_ENTITIES] = {0};
    const P2eInput input = {0, 0.0f, 0.0f, 0.0f, 0.0f};

    if (argc < 2) return 2;
    steps = argc > 2 ? strtol(argv[2], NULL, 10) : 60 * 300;
    if (!(file = fopen(argv[1], "rb"))) return 2;
    if (fseek(file, 0, SEEK_END) || (size = ftell(file)) <= 0 || fseek(file, 0, SEEK_SET)) return 2;
    if (!(data = malloc((size_t)size + P2E_ALIGN))) return 2;
    data += (P2E_ALIGN - (uintptr_t)data % P2E_ALIGN) % P2E_ALIGN;
    if (fread(data, 1, (size_t)size, file) != (size_t)size) return 2;
    fclose(file);
    if (p2e_pak_open(&pak, data, (size_t)size) != P2E_OK) return 1;
    need = p2e_world_memory(&pak, pak.header->startup_scene);
    if (!(arena = malloc(need + P2E_ALIGN))) return 2;
    arena += (P2E_ALIGN - (uintptr_t)arena % P2E_ALIGN) % P2E_ALIGN;
    if (p2e_world_init(&world, &pak, pak.header->startup_scene, arena, need) != P2E_OK) return 1;
    p2e_world_bind(&world, NULL, 0, &game);
    for (step = 0; step < steps; step++) {
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        for (e = 0; e < p2e_entity_count(&world); e++) {
            const P2eVehicleState *s = p2e_vehicle(&world, e);
            if (!s) continue;
            if (s->lap != laps[e]) {
                laps[e] = s->lap;
                printf("P2E race car=%u lap=%u time=%u\n", (unsigned)e, (unsigned)s->lap, (unsigned)s->last_lap_steps);
            }
            if (s->finish_steps && !finished[e]) {
                finished[e] = 1;
                printf("P2E race car=%u finish=%u place=%u\n", (unsigned)e, (unsigned)s->finish_steps, (unsigned)s->place);
            }
        }
    }
    return 0;
}
