#include "harness.hpp"

#include <cstring>

int runFrames(const P2ePak& pak, Recorder& rec, const P2eBehaviour* behaviours, std::uint32_t count)
{
    std::vector<Block> arena(p2e_world_memory(&pak, pak.header->startup_scene) / 16 + 1);
    P2eWorld world;
    if (p2e_world_init(&world, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16) != P2E_OK) return 0;
    P2eGame game{};
    if (behaviours) p2e_world_bind(&world, behaviours, count, &game);
    const P2eInput input{};
    for (int i = 0; i < (behaviours ? 20 : 4); i++) {
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        if (behaviours) p2e_save_service(&world, nullptr);
    }
    draw(world, rec);
    return 1;
}

void draw(const P2eWorld& world, Recorder& rec)
{
    P2eRenderer r{};
    r.ctx = &rec;
    r.set_view = [](void* c, const P2eView*) { static_cast<Recorder*>(c)->cameras++; };
    r.draw_mesh = [](void* c, const P2eMeshDraw* m) {
        auto* rec = static_cast<Recorder*>(c);
        rec->meshes++;
        const bool later = (m->flags & (P2E_MAT_BLEND | P2E_MAT_ADDITIVE)) != 0;
        if (rec->blended && !later) rec->unordered = true; // blended meshes come last
        rec->blended |= later;
    };
    r.draw_quads = [](void* c, uint32_t, const P2eQuad* q, uint32_t count, const uint8_t*) {
        auto* rec = static_cast<Recorder*>(c);
        rec->sprites += static_cast<int>(count);
        for (uint32_t i = 0; i < count; i++)
            if (q[i].x0 < 0 || q[i].y0 < 0 || q[i].x1 > P2E_CANVAS_WIDTH || q[i].y1 > P2E_CANVAS_HEIGHT || count > P2E_MAX_QUADS_PER_DRAW)
                rec->outside = true;
    };
    r.draw_sprite = [](void* c, const P2eSpriteDraw*) { static_cast<Recorder*>(c)->rotated++; };
    rec.culled = p2e_world_draw(&world, &r);
}

void fuzz(const std::vector<std::uint8_t>& original, int rounds, const P2eBehaviour* behaviours, std::uint32_t count)
{
    std::mt19937 rng(12345);
    for (int i = 0; i < rounds; i++) {
        std::vector<std::uint8_t> copy = original;
        const std::size_t headerArea = copy.size() < 900 ? copy.size() : 900;
        for (unsigned k = 0; k < 1 + rng() % 4; k++) copy[rng() % (i % 2 ? copy.size() : headerArea)] = static_cast<std::uint8_t>(rng());
        // Exact-size heap block so the sanitizer sees the true bound.
        std::unique_ptr<Block[]> block(new Block[copy.size() / 16]);
        std::memcpy(block.get(), copy.data(), copy.size());
        P2ePak p{};
        if (p2e_pak_open(&p, block.get(), copy.size()) == P2E_OK) {
            Recorder r;
            runFrames(p, r, behaviours, count);
        }
    }
}
