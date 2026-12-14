// OpenGL 3.3 implementation of P2eRenderer, limited to what the GS path supports.
#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "p2e/runtime.h"

namespace p2e {

class GlRenderer {
public:
    bool init(); // needs a current GL 3.3 context
    void shutdown();
    void clearCache(); // after assets change

    // Uploads anything new or changed in the PAK, keyed by asset ID.
    void prepare(const P2ePak& pak);

    // Renders into an internal target and returns its GL texture name.
    // `viewOverride` non-null replaces the scene camera, turns fog off and draws
    // the ground grid. `aspect` is that of the panel, for culling.
    struct View {
        P2eMat4 view;
        P2eMat4 projection;
    };
    unsigned render(const P2eWorld* world, int width, int height, const View* viewOverride);
    // Meshes skipped as out of view in the last render.
    std::uint32_t culled() const { return culled_; }

    // The projection the last render used (for gizmos and picking).
    const View& lastView() const { return last_; }
    // GL texture of an uploaded asset (0 if not uploaded), for palettes.
    unsigned assetTexture(std::uint64_t id) const
    {
        const auto it = textures_.find(id);
        return it == textures_.end() ? 0 : it->second;
    }
    static P2eMat4 perspective(float fovY, float aspect, float nearZ, float farZ);

private:
    struct Mesh { unsigned vao = 0, vbo = 0; int count = 0; std::uint64_t hash = 0; };
    static void setView(void* ctx, const P2eView* view);
    static void drawMesh(void* ctx, const P2eMeshDraw* mesh);
    static void drawQuads(void* ctx, std::uint32_t texture, const P2eQuad* quads, std::uint32_t count, const std::uint8_t color[4]);
    static void drawSprite(void* ctx, const P2eSpriteDraw* sprite);
    void draw2d(std::uint32_t texture, const std::uint8_t color[4]);
    unsigned textureFor(std::uint32_t entry) const;
    void resize(int width, int height);
    void drawGrid();
    void plainState();

    std::unordered_map<std::uint64_t, Mesh> meshes_;
    std::unordered_map<std::uint64_t, unsigned> textures_;
    std::unordered_map<std::uint64_t, std::uint64_t> textureHashes_;
    const P2ePak* pak_ = nullptr;
    std::vector<float> vertices_; // 2D triangles being built, x,y,z,u,v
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
