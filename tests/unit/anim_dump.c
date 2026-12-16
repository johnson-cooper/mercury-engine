/* Host half of tests/emulator/anim.mjs: runs a PAK's startup scene with the
 * behaviours of tests/emulator/anim.c for as many fixed steps as asked, so that
 * what they print can be compared with the console's.
 *   p2e_anim_dump <GAME.PAK> <steps> */
#include <stdio.h>
#include <stdlib.h>

#include "p2e/game.h"

int main(int argc, char **argv)
{
    FILE *file;
    long size;
    uint8_t *memory, *data, *arena;
    size_t need;
    uint32_t i, steps;
    P2ePak pak;
    static P2eWorld world;
    static P2eGame game;
    const P2eInput input = {0};

    if (argc != 3) return 2;
    if (!(file = fopen(argv[1], "rb"))) return 2;
    if (fseek(file, 0, SEEK_END) || (size = ftell(file)) <= 0 || fseek(file, 0, SEEK_SET)) return 2;
    if (!(memory = (uint8_t *)malloc((size_t)size + 63u))) return 2;
    data = memory + (64u - (size_t)memory % 64u) % 64u;
    if (fread(data, 1, (size_t)size, file) != (size_t)size) return 2;
    fclose(file);
    if (p2e_pak_open(&pak, data, (uint32_t)size) != P2E_OK) return 3;
    need = p2e_pak_world_memory(&pak);
    if (!(arena = (uint8_t *)malloc(need + 63u))) return 2;
    arena += (64u - (size_t)arena % 64u) % 64u;
    if (p2e_world_init(&world, &pak, pak.header->startup_scene, arena, need) != P2E_OK) return 3;
    if (p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game)) return 3;
    steps = (uint32_t)strtoul(argv[2], NULL, 10);
    for (i = 0; i < steps; i++) p2e_world_update(&world, 1.0f / 60.0f, &input);
    return 0;
}
