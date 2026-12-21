// OpenGL 3.3 implementation of P2eRenderer, limited to what the GS path supports.
#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "p2e/runtime.h"
#include "texture_slots.hpp"

namespace p2e {

class GlRenderer {
public:
    bool init(); // needs a current GL 3.3 context
    void shutdown();
    void clearCache(); // after assets change

    // Uploads anything new or changed in the PAK. When `revision` is nonzero and
    // matches the last prepared revision, returns immediately without re-hashing.
    void prepare(const P2ePak& pak, std::uint64_t revision = 0);

    // Renders into an internal target and returns its GL texture name.
    // `viewOverride` non-null replaces the scene camera, turns fog off and draws
    // the ground grid. `aspect` is that of the panel, for culling.
    struct View {
        P2eMat4 view;
        P2eMat4 projection;
    };
    unsigned render(const P2eWorld* world, int width, int height, const View* viewOverride);
    // Skinned meshes are posed and drawn from replaced streams; otherwise they
    // show their bind pose. Set while the scene is playing.
    void animate(bool on) { animate_ = on; }
    // Meshes skipped as out of view in the last render.
    std::uint32_t culled() const { return culled_; }

    // The projection the last render used (for gizmos and picking).
    const View& lastView() const { return last_; }
    // GL texture of an uploaded asset (0 if not uploaded), for palettes.
    unsigned assetTexture(std::uint64_t id) const
    {
        return textures_.forAsset(id);
    }
    static P2eMat4 perspective(float fovY, float aspect, float nearZ, float farZ);

private:
    struct Mesh {
        unsigned vao = 0, vbo = 0;
        int count = 0;
        std::uint64_t hash = 0;
        std::uint32_t uvs = 0, colors = 0; // offsets in vbo
        unsigned posed = 0;                // VAO that takes positions and normals from skinVbo_
    };
    static float* skinStreams(void* ctx, std::uint32_t vertices);
    void bindPosed(Mesh& mesh, const float* streams);
    static void release(Mesh& mesh);
    static void setView(void* ctx, const P2eView* view);
    static void drawMesh(void* ctx, const P2eMeshDraw* mesh);
    static void drawQuads(void* ctx, std::uint32_t texture, const P2eQuad* quads, std::uint32_t count, const std::uint8_t color[4]);
    static void drawSprite(void* ctx, const P2eSpriteDraw* sprite);
    static void drawParticles(void* ctx, const P2eParticleDraw* particles);
    void draw2d(std::uint32_t texture, const std::uint8_t color[4]);
    unsigned textureFor(std::uint32_t entry) const;
    void resize(int width, int height);
    void drawGrid();
    void plainState();

    std::unordered_map<std::uint64_t, Mesh> meshes_;
    TextureSlots textures_;
    std::uint64_t preparedRevision_ = 0;
    const P2ePak* pak_ = nullptr;
    std::vector<float> vertices_; // 2D triangles being built, x,y,z,u,v
    std::vector<float> skinned_;  // one skinned mesh's positions, then its normals
    unsigned skinVbo_ = 0;
    unsigned particleVao_ = 0, particleVbo_ = 0;
    bool animate_ = false;
    float viewSize_[2] = {P2E_CANVAS_WIDTH, P2E_CANVAS_HEIGHT};
    View last_{};
    P2eEnvironment environment_{};
    std::uint32_t culled_ = 0;
    bool overridden_ = false;
    unsigned program_ = 0, fbo_ = 0, color_ = 0, depth_ = 0, white_ = 0;
    unsigned spriteVao_ = 0, spriteVbo_ = 0, gridVao_ = 0, gridVbo_ = 0;
    int gridCount_ = 0, width_ = 0, height_ = 0;
    int uMvp_ = -1, uColor_ = -1, uTexture_ = -1;
    int uWorld_ = -1, uLit_ = -1, uAmbient_ = -1, uSunDirection_ = -1, uSunColor_ = -1, uFog_ = -1, uFogColor_ = -1, uCutout_ = -1;
};

} // namespace p2e
