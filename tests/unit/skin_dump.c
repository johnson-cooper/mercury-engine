/* Host half of tests/emulator/skinning.mjs: skins the first skinned instance of a
 * PAK's startup scene from the state the console printed, with the engine's own
 * code, and prints bind position, skinned position and normal for each vertex.
 *   p2e_skin_dump <GAME.PAK> clip time from from_time blend_left blend_length speed flags
 * The floats are given as the hexadecimal of their bits. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p2e/skin.h"

#include "../../runtime/common/src/internal.h"

static float from_bits(const char *text)
{
    const uint32_t bits = (uint32_t)strtoul(text, NULL, 16);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

int main(int argc, char **argv)
{
    FILE *file;
    long size;
    uint8_t *memory, *data;
    P2ePak pak;
    P2eSkinState state;
    const P2eSceneHeader *scene;
    const P2eSkinInstance *instance;
    const P2eMeshInstance *meshes;
    const P2eSkinHeader *skin;
    const P2eMeshHeader *mesh;
    const float *positions, *normals;
    float palette[P2E_MAX_JOINTS][12], *out;
    uint32_t i, v;

    if (argc != 10) return 2;
    if (!(file = fopen(argv[1], "rb"))) return 2;
    if (fseek(file, 0, SEEK_END) || (size = ftell(file)) <= 0 || fseek(file, 0, SEEK_SET)) return 2;
    if (!(memory = (uint8_t *)malloc((size_t)size + 63u))) return 2;
    data = memory + (64u - (size_t)memory % 64u) % 64u;
    if (fread(data, 1, (size_t)size, file) != (size_t)size) return 2;
    fclose(file);
    if (p2e_pak_open(&pak, data, (uint32_t)size) != P2E_OK) return 3;

    scene = (const P2eSceneHeader *)p2e_pak_blob(&pak, pak.header->startup_scene);
    if (!scene || !scene->section[P2E_SEC_SKIN].count) return 3;
    instance = (const P2eSkinInstance *)p2e_section(scene, P2E_SEC_SKIN);
    meshes = (const P2eMeshInstance *)p2e_section(scene, P2E_SEC_MESH);
    for (i = 0; i < scene->section[P2E_SEC_MESH].count && meshes[i].entity != instance->entity; i++) {}
    if (i == scene->section[P2E_SEC_MESH].count) return 3;
    skin = (const P2eSkinHeader *)p2e_pak_blob(&pak, instance->skin);
    mesh = (const P2eMeshHeader *)p2e_pak_blob(&pak, meshes[i].mesh);
    positions = (const float *)((const uint8_t *)mesh + mesh->position_offset);
    normals = (const float *)((const uint8_t *)mesh + mesh->normal_offset);

    state.clip = (uint32_t)strtoul(argv[2], NULL, 10);
    state.time = from_bits(argv[3]);
    state.from = (uint32_t)strtoul(argv[4], NULL, 10);
    state.from_time = from_bits(argv[5]);
    state.blend_left = from_bits(argv[6]);
    state.blend_length = from_bits(argv[7]);
    state.speed = from_bits(argv[8]);
    state.flags = (uint32_t)strtoul(argv[9], NULL, 10);
    if (state.clip >= skin->clip_count || state.from >= skin->clip_count) return 3;

    if (!(out = (float *)malloc(sizeof(float) * 8u * skin->vertex_count))) return 2;
    p2e_skin_palette(skin, &state, palette);
    p2e_skin_vertices(skin, (const float(*)[12])palette, positions, normals, out, out + 4u * skin->vertex_count);
    for (v = 0; v < skin->vertex_count; v++) {
        const float *b = positions + 4u * v, *p = out + 4u * v, *n = out + 4u * (skin->vertex_count + v);
        printf("%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", b[0], b[1], b[2], p[0], p[1], p[2], n[0], n[1], n[2]);
    }
    free(out);
    free(memory);
    return 0;
}
