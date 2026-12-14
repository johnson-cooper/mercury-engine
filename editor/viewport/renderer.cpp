#include "renderer.hpp"

#include <cmath>
#include <vector>

#include <SDL3/SDL.h>

#include "gl.hpp"

namespace p2e {
namespace {

const char* const kVertex = R"(#version 330 core
layout(location=0) in vec4 aPosition;
layout(location=1) in vec4 aUv;
uniform mat4 uMvp;
out vec2 vUv;
void main() { vUv = aUv.xy; gl_Position = uMvp * vec4(aPosition.xyz, 1.0); }
)";

// Cooked alpha is GS native (128 = opaque), hence the 255/128 rescale.
const char* const kFragment = R"(#version 330 core
in vec2 vUv;
uniform sampler2D uTexture;
uniform vec4 uColor;
out vec4 fragment;
void main() {
    vec4 t = texture(uTexture, vUv);
    t.a = min(t.a * (255.0 / 128.0), 1.0);
    fragment = t * uColor;
    if (fragment.a < 1.0 / 255.0) discard;
}
)";

unsigned compile(GLenum type, const char* source)
{
    const unsigned shader = gl::CreateShader(type);
    gl::ShaderSource(shader, 1, &source, nullptr);
    gl::CompileShader(shader);
    int ok = 0;
    gl::GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) SDL_Log("shader compilation failed");
    return shader;
}

void makeBuffer(unsigned& vao, unsigned& vbo)
{
    gl::GenVertexArrays(1, &vao);
    gl::GenBuffers(1, &vbo);
    gl::BindVertexArray(vao);
    gl::BindBuffer(GL_ARRAY_BUFFER, vbo);
}

// Interleaved x,y,z,u,v for sprites and grid lines.
void quadLayout()
{
    gl::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    gl::EnableVertexAttribArray(0);
    gl::EnableVertexAttribArray(1);
}

void setTextureParameters()
{
    // The GS offers bilinear filtering and power-of-two repeat.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

} // namespace

bool GlRenderer::init()
{
    bool loaded = true;
#define P2E_GL_LOAD(type, name)                                          \
    gl::name = reinterpret_cast<type>(SDL_GL_GetProcAddress("gl" #name)); \
    loaded = loaded && gl::name != nullptr;
    P2E_GL_FUNCTIONS(P2E_GL_LOAD)
#undef P2E_GL_LOAD
    if (!loaded) return false;

    const unsigned vs = compile(GL_VERTEX_SHADER, kVertex), fs = compile(GL_FRAGMENT_SHADER, kFragment);
    program_ = gl::CreateProgram();
    gl::AttachShader(program_, vs);
    gl::AttachShader(program_, fs);
    gl::LinkProgram(program_);
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);
    int ok = 0;
    gl::GetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) return false;
    uMvp_ = gl::GetUniformLocation(program_, "uMvp");
    uColor_ = gl::GetUniformLocation(program_, "uColor");
    uTexture_ = gl::GetUniformLocation(program_, "uTexture");

    const std::uint8_t white[4] = {255, 255, 255, 128};
    glGenTextures(1, &white_);
    glBindTexture(GL_TEXTURE_2D, white_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    setTextureParameters();

    makeBuffer(spriteVao_, spriteVbo_);
    quadLayout();

    std::vector<float> lines; // x,y,z,u,v per endpoint
    for (int i = -10; i <= 10; i++) {
        const float a = static_cast<float>(i);
        lines.insert(lines.end(), {a, 0, -10, 0, 0, a, 0, 10, 0, 0, -10, 0, a, 0, 0, 10, 0, a, 0, 0});
    }
    makeBuffer(gridVao_, gridVbo_);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lines.size() * sizeof(float)), lines.data(), GL_STATIC_DRAW);
    quadLayout();
    gridCount_ = static_cast<int>(lines.size() / 5);
    gl::BindVertexArray(0);
    return true;
}

void GlRenderer::clearCache()
{
    for (auto& [id, m] : meshes_) {
        gl::DeleteVertexArrays(1, &m.vao);
        gl::DeleteBuffers(1, &m.vbo);
    }
    for (auto& [id, t] : textures_) glDeleteTextures(1, &t);
    meshes_.clear();
    textures_.clear();
}

void GlRenderer::shutdown()
{
    if (!program_) return;
    clearCache();
    glDeleteTextures(1, &white_);
    glDeleteTextures(1, &color_);
    gl::DeleteRenderbuffers(1, &depth_);
    gl::DeleteFramebuffers(1, &fbo_);
    gl::DeleteVertexArrays(1, &spriteVao_);
    gl::DeleteVertexArrays(1, &gridVao_);
    gl::DeleteBuffers(1, &spriteVbo_);
    gl::DeleteBuffers(1, &gridVbo_);
    gl::DeleteProgram(program_);
    program_ = 0;
}

void GlRenderer::prepare(const P2ePak& pak)
{
    for (std::uint32_t i = 0; i < pak.header->asset_count; i++) {
        const P2ePakEntry& e = pak.entries[i];
        const auto* blob = static_cast<const std::uint8_t*>(p2e_pak_blob(&pak, i));
        if (e.type == P2E_ASSET_TEXTURE && !textures_.count(e.asset_id)) {
            const auto* h = reinterpret_cast<const P2eTextureHeader*>(blob);
            unsigned t = 0;
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D, t);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<int>(h->width), static_cast<int>(h->height), 0, GL_RGBA, GL_UNSIGNED_BYTE, blob + h->pixel_offset);
            setTextureParameters();
            textures_[e.asset_id] = t;
        } else if (e.type == P2E_ASSET_MESH && !meshes_.count(e.asset_id)) {
            const auto* h = reinterpret_cast<const P2eMeshHeader*>(blob);
            Mesh m;
            m.count = static_cast<int>(h->vertex_count);
            makeBuffer(m.vao, m.vbo);
            gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(e.size), blob, GL_STATIC_DRAW);
            gl::VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 16, reinterpret_cast<void*>(static_cast<std::uintptr_t>(h->position_offset)));
            gl::VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 16, reinterpret_cast<void*>(static_cast<std::uintptr_t>(h->uv_offset)));
            gl::EnableVertexAttribArray(0);
            gl::EnableVertexAttribArray(1);
            gl::BindVertexArray(0);
            meshes_[e.asset_id] = m;
        }
    }
}

P2eMat4 GlRenderer::perspective(float fovY, float aspect, float nearZ, float farZ)
{
    P2eMat4 p{};
    const float f = 1.0f / std::tan(fovY * 0.5f);
    p.m[0] = f / aspect;
    p.m[5] = f;
    p.m[10] = (farZ + nearZ) / (nearZ - farZ);
    p.m[11] = -1.0f;
    p.m[14] = 2.0f * farZ * nearZ / (nearZ - farZ);
    return p;
}

unsigned GlRenderer::textureFor(std::uint32_t entry) const
{
    if (entry == P2E_NONE) return white_;
    const auto it = textures_.find(pak_->entries[entry].asset_id);
    return it == textures_.end() ? white_ : it->second;
}

void GlRenderer::setCamera(void* ctx, const P2eMat4* view, float fovY, float nearZ, float farZ)
{
    auto* self = static_cast<GlRenderer*>(ctx);
    if (self->overridden_) return;
    self->last_.view = *view;
    // 4:3 display aspect, independent of the target's pixel dimensions.
    self->last_.projection = perspective(fovY, 4.0f / 3.0f, nearZ, farZ);
}

void GlRenderer::drawMesh(void* ctx, std::uint32_t mesh, std::uint32_t texture, const P2eMat4* world, const std::uint8_t color[4])
{
    auto* self = static_cast<GlRenderer*>(ctx);
    const auto it = self->meshes_.find(self->pak_->entries[mesh].asset_id);
    if (it == self->meshes_.end()) return;
    P2eMat4 mvp;
    p2e_mat4_mul(&mvp, &self->last_.view, world);
    p2e_mat4_mul(&mvp, &self->last_.projection, &mvp);
    gl::UniformMatrix4fv(self->uMvp_, 1, GL_FALSE, mvp.m);
    gl::Uniform4f(self->uColor_, color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, color[3] / 255.0f);
    glBindTexture(GL_TEXTURE_2D, self->textureFor(texture));
    gl::BindVertexArray(it->second.vao);
    glDrawArrays(GL_TRIANGLES, 0, it->second.count);
}

// Draws vertices_ (canvas pixels, y down) on top of everything drawn so far.
void GlRenderer::draw2d(std::uint32_t texture, const std::uint8_t color[4])
{
    for (std::size_t i = 0; i < vertices_.size(); i += 5) {
        vertices_[i] = vertices_[i] / viewSize_[0] * 2.0f - 1.0f;
        vertices_[i + 1] = 1.0f - vertices_[i + 1] / viewSize_[1] * 2.0f;
    }
    P2eMat4 identity;
    p2e_mat4_identity(&identity);
    glDisable(GL_DEPTH_TEST);
    gl::UniformMatrix4fv(uMvp_, 1, GL_FALSE, identity.m);
    gl::Uniform4f(uColor_, color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, color[3] / 255.0f);
    glBindTexture(GL_TEXTURE_2D, textureFor(texture));
    gl::BindVertexArray(spriteVao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, spriteVbo_);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(float)), vertices_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<int>(vertices_.size() / 5));
}

namespace {
constexpr int kCorner[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
}

void GlRenderer::drawQuads(void* ctx, std::uint32_t texture, const P2eQuad* quads, std::uint32_t count, const std::uint8_t color[4])
{
    auto* self = static_cast<GlRenderer*>(ctx);
    self->vertices_.clear();
    for (std::uint32_t q = 0; q < count; q++) {
        const P2eQuad& r = quads[q];
        for (const auto& c : kCorner)
            self->vertices_.insert(self->vertices_.end(), {c[0] ? r.x1 : r.x0, c[1] ? r.y1 : r.y0, 0.0f, c[0] ? r.u1 : r.u0, c[1] ? r.v1 : r.v0});
    }
    self->draw2d(texture, color);
}

void GlRenderer::drawSprite(void* ctx, const P2eSpriteDraw* s)
{
    auto* self = static_cast<GlRenderer*>(ctx);
    const float cosine = std::cos(s->rotation), sine = std::sin(s->rotation);
    self->vertices_.clear();
    for (const auto& c : kCorner) {
        const float lx = (c[0] - 0.5f) * s->size[0], ly = (c[1] - 0.5f) * s->size[1];
        self->vertices_.insert(self->vertices_.end(), {s->center[0] + cosine * lx - sine * ly, s->center[1] + sine * lx + cosine * ly, 0.0f,
                                                       c[0] ? s->uv[2] : s->uv[0], c[1] ? s->uv[3] : s->uv[1]});
    }
    self->draw2d(s->texture, s->color);
}

void GlRenderer::resize(int width, int height)
{
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    if (!fbo_) {
        gl::GenFramebuffers(1, &fbo_);
        glGenTextures(1, &color_);
        gl::GenRenderbuffers(1, &depth_);
    }
    glBindTexture(GL_TEXTURE_2D, color_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl::BindRenderbuffer(GL_RENDERBUFFER, depth_);
    gl::RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    gl::BindFramebuffer(GL_FRAMEBUFFER, fbo_);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_);
}

void GlRenderer::drawGrid()
{
    P2eMat4 mvp;
    p2e_mat4_mul(&mvp, &last_.projection, &last_.view);
    gl::UniformMatrix4fv(uMvp_, 1, GL_FALSE, mvp.m);
    gl::Uniform4f(uColor_, 0.45f, 0.45f, 0.5f, 1.0f);
    glBindTexture(GL_TEXTURE_2D, white_);
    gl::BindVertexArray(gridVao_);
    glDrawArrays(GL_LINES, 0, gridCount_);
}

unsigned GlRenderer::render(const P2eWorld* world, int width, int height, const View* viewOverride)
{
    resize(width, height);
    gl::BindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, width, height);
    const std::uint8_t* clear = world ? world->scene->clear_color : nullptr;
    if (clear) glClearColor(clear[0] / 255.0f, clear[1] / 255.0f, clear[2] / 255.0f, 1.0f);
    else glClearColor(0.1f, 0.05f, 0.05f, 1.0f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // The target stays opaque: the UI would otherwise blend translucent texels twice.
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    gl::UseProgram(program_);
    gl::ActiveTexture(GL_TEXTURE0);
    gl::Uniform1i(uTexture_, 0);

    overridden_ = viewOverride != nullptr;
    p2e_mat4_identity(&last_.view);
    last_.projection = perspective(1.05f, 4.0f / 3.0f, 0.1f, 100.0f);
    if (viewOverride) {
        last_ = *viewOverride;
        drawGrid();
    }
    if (world) {
        pak_ = world->pak;
        viewSize_[0] = world->view_size[0];
        viewSize_[1] = world->view_size[1];
        const P2eRenderer table{this, &GlRenderer::setCamera, &GlRenderer::drawMesh, &GlRenderer::drawQuads, &GlRenderer::drawSprite};
        if (viewOverride && world->scene->section[P2E_SEC_CAMERA].count == 0) {
            const auto* meshes = reinterpret_cast<const P2eMeshInstance*>(reinterpret_cast<const std::uint8_t*>(world->scene) +
                                                                          world->scene->section[P2E_SEC_MESH].offset);
            for (std::uint32_t i = 0; i < world->scene->section[P2E_SEC_MESH].count; i++)
                if (world->visible[meshes[i].entity])
                    drawMesh(this, meshes[i].mesh, meshes[i].texture, &world->matrices[meshes[i].entity], meshes[i].color);
        }
        p2e_world_draw(world, &table);
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl::BindVertexArray(0);
    gl::UseProgram(0);
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    return color_;
}

} // namespace p2e
