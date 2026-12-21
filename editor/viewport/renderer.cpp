#include "renderer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <SDL3/SDL.h>

#include "gl.hpp"

namespace p2e {
namespace {

// Mirrors the console: light and fog per vertex, colours clamped to 1.
const char* const kVertex = R"(#version 330 core
layout(location=0) in vec4 aPosition;
layout(location=1) in vec4 aUv;
layout(location=2) in vec4 aNormal;
layout(location=3) in vec4 aColor;
uniform mat4 uMvp;
uniform mat4 uWorld;
uniform bool uLit;
uniform vec3 uAmbient, uSunDirection, uSunColor;
uniform vec2 uFog; // start, end
uniform vec4 uColor;
out vec2 vUv;
out vec4 vColor;
out float vFog;
void main() {
    vUv = aUv.xy;
    gl_Position = uMvp * vec4(aPosition.xyz, 1.0);
    vec3 light = vec3(1.0);
    if (uLit) light = uAmbient + uSunColor * max(0.0, dot(normalize(mat3(uWorld) * aNormal.xyz), uSunDirection));
    vColor = vec4(min(aColor.rgb * uColor.rgb * light, vec3(1.0)), aColor.a * uColor.a);
    vFog = uFog.y > uFog.x ? clamp((uFog.y - gl_Position.w) / (uFog.y - uFog.x), 0.0, 1.0) : 1.0;
}
)";

// Cooked alpha is GS native (128 = opaque), hence the 255/128 rescale.
const char* const kFragment = R"(#version 330 core
in vec2 vUv;
in vec4 vColor;
in float vFog;
uniform sampler2D uTexture;
uniform vec3 uFogColor;
uniform bool uCutout;
out vec4 fragment;
void main() {
    vec4 t = texture(uTexture, vUv);
    t.a = min(t.a * (255.0 / 128.0), 1.0);
    if (uCutout && t.a < 0.5) discard;
    fragment = t * vColor;
    if (fragment.a < 1.0 / 255.0) discard;
    fragment.rgb = mix(uFogColor, fragment.rgb, vFog);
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
    uWorld_ = gl::GetUniformLocation(program_, "uWorld");
    uLit_ = gl::GetUniformLocation(program_, "uLit");
    uAmbient_ = gl::GetUniformLocation(program_, "uAmbient");
    uSunDirection_ = gl::GetUniformLocation(program_, "uSunDirection");
    uSunColor_ = gl::GetUniformLocation(program_, "uSunColor");
    uFog_ = gl::GetUniformLocation(program_, "uFog");
    uFogColor_ = gl::GetUniformLocation(program_, "uFogColor");
    uCutout_ = gl::GetUniformLocation(program_, "uCutout");

    const std::uint8_t white[4] = {255, 255, 255, 128};
    glGenTextures(1, &white_);
    glBindTexture(GL_TEXTURE_2D, white_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    setTextureParameters();

    makeBuffer(spriteVao_, spriteVbo_);
    quadLayout();

    makeBuffer(particleVao_, particleVbo_); // x,y,z,w, u,v, r,g,b,a
    const auto at = [](std::size_t floats) { return reinterpret_cast<void*>(floats * sizeof(float)); };
    gl::VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 10 * sizeof(float), at(0));
    gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), at(4));
    gl::VertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 10 * sizeof(float), at(6));
    gl::EnableVertexAttribArray(0);
    gl::EnableVertexAttribArray(1);
    gl::EnableVertexAttribArray(3);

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

void GlRenderer::release(Mesh& m)
{
    gl::DeleteVertexArrays(1, &m.vao);
    gl::DeleteBuffers(1, &m.vbo);
    if (m.posed) gl::DeleteVertexArrays(1, &m.posed);
}

float* GlRenderer::skinStreams(void* ctx, std::uint32_t vertices)
{
    auto* self = static_cast<GlRenderer*>(ctx);
    self->skinned_.resize(std::size_t(vertices) * 8);
    return self->skinned_.data();
}

// Uploads the streams skinStreams returned and binds them over the mesh's own.
void GlRenderer::bindPosed(Mesh& m, const float* streams)
{
    if (!skinVbo_) gl::GenBuffers(1, &skinVbo_);
    const auto offset = [](std::size_t bytes) { return reinterpret_cast<void*>(static_cast<std::uintptr_t>(bytes)); };
    if (!m.posed) {
        gl::GenVertexArrays(1, &m.posed);
        gl::BindVertexArray(m.posed);
        gl::BindBuffer(GL_ARRAY_BUFFER, skinVbo_);
        gl::VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 16, offset(0));
        gl::VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 16, offset(std::size_t(m.count) * 16));
        gl::BindBuffer(GL_ARRAY_BUFFER, m.vbo);
        gl::VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 16, offset(m.uvs));
        gl::EnableVertexAttribArray(0);
        gl::EnableVertexAttribArray(1);
        gl::EnableVertexAttribArray(2);
        if (m.colors) {
            gl::VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, offset(m.colors));
            gl::EnableVertexAttribArray(3);
        }
    }
    gl::BindVertexArray(m.posed);
    gl::BindBuffer(GL_ARRAY_BUFFER, skinVbo_);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(std::size_t(m.count) * 32), streams, GL_STREAM_DRAW);
}

void GlRenderer::clearCache()
{
    for (auto& [id, m] : meshes_) release(m);
    for (auto& slot : textures_.slots) if (slot.handle) glDeleteTextures(1, &slot.handle);
    meshes_.clear();
    textures_.slots.clear();
    preparedRevision_ = 0;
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
    gl::DeleteVertexArrays(1, &particleVao_);
    gl::DeleteBuffers(1, &particleVbo_);
    gl::DeleteVertexArrays(1, &gridVao_);
    gl::DeleteBuffers(1, &spriteVbo_);
    gl::DeleteBuffers(1, &gridVbo_);
    if (skinVbo_) gl::DeleteBuffers(1, &skinVbo_);
    skinVbo_ = 0;
    gl::DeleteProgram(program_);
    program_ = 0;
}

void GlRenderer::prepare(const P2ePak& pak, std::uint64_t revision)
{
    if (revision != 0 && revision == preparedRevision_) return;
    auto& slots = textures_.slots;
    for (std::size_t i = pak.header->asset_count; i < slots.size(); ++i)
        if (slots[i].handle) glDeleteTextures(1, &slots[i].handle);
    slots.resize(pak.header->asset_count);
    for (std::uint32_t i = 0; i < pak.header->asset_count; i++) {
        const P2ePakEntry& e = pak.entries[i];
        const auto* blob = static_cast<const std::uint8_t*>(p2e_pak_blob(&pak, i));
        auto& slot = slots[i];
        if ((e.type != P2E_ASSET_TEXTURE || !blob) && slot.handle) {
            glDeleteTextures(1, &slot.handle);
            slot = {};
        }
        if (!blob) continue;
        if (e.type == P2E_ASSET_TEXTURE) {
            // An entry may move or change contents after the next cook.
            std::uint64_t hash = 14695981039346656037ull;
            for (std::uint32_t b = 0; b < e.size; b++) hash = (hash ^ blob[b]) * 1099511628211ull;
            slot.assetId = e.asset_id;
            if (slot.handle && slot.hash == hash) continue;
            if (slot.handle) glDeleteTextures(1, &slot.handle);
            slot.hash = hash;
            const auto* h = reinterpret_cast<const P2eTextureHeader*>(blob);
            std::vector<std::uint8_t> rgba(std::size_t(h->width) * h->height * 4);
            p2e_texture_rgba(blob, rgba.data());
            unsigned t = 0;
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D, t);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<int>(h->width), static_cast<int>(h->height), 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            setTextureParameters();
            slot.handle = t;
        } else if (e.type == P2E_ASSET_MESH) {
            // Baked meshes change when lights or transforms do, under the same ID.
            std::uint64_t hash = 14695981039346656037ull;
            for (std::uint32_t b = 0; b < e.size; b++) hash = (hash ^ blob[b]) * 1099511628211ull;
            if (const auto it = meshes_.find(e.asset_id); it != meshes_.end()) {
                if (it->second.hash == hash) continue;
                release(it->second);
                meshes_.erase(it);
            }
            const auto* h = reinterpret_cast<const P2eMeshHeader*>(blob);
            Mesh m;
            m.hash = hash;
            m.count = static_cast<int>(h->vertex_count);
            m.uvs = h->uv_offset;
            m.colors = h->color_offset;
            makeBuffer(m.vao, m.vbo);
            gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(e.size), blob, GL_STATIC_DRAW);
            gl::VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 16, reinterpret_cast<void*>(static_cast<std::uintptr_t>(h->position_offset)));
            gl::VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 16, reinterpret_cast<void*>(static_cast<std::uintptr_t>(h->uv_offset)));
            gl::VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 16, reinterpret_cast<void*>(static_cast<std::uintptr_t>(h->normal_offset)));
            gl::EnableVertexAttribArray(0);
            gl::EnableVertexAttribArray(1);
            gl::EnableVertexAttribArray(2);
            if (h->color_offset) {
                gl::VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, reinterpret_cast<void*>(static_cast<std::uintptr_t>(h->color_offset)));
                gl::EnableVertexAttribArray(3);
            }
            gl::BindVertexArray(0);
            meshes_[e.asset_id] = m;
        }
    }
    preparedRevision_ = revision;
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
    const unsigned texture = textures_.forEntry(entry);
    return texture ? texture : white_;
}

void GlRenderer::setView(void* ctx, const P2eView* view)
{
    auto* self = static_cast<GlRenderer*>(ctx);
    const P2eEnvironment& e = *view->environment;
    self->environment_ = e;
    if (self->overridden_) return;
    self->last_.view = view->view;
    // 4:3 display aspect, independent of the target's pixel dimensions.
    self->last_.projection = perspective(view->fov_y, 4.0f / 3.0f, view->near_z, view->far_z);
}

void GlRenderer::drawMesh(void* ctx, const P2eMeshDraw* mesh)
{
    auto* self = static_cast<GlRenderer*>(ctx);
    const auto it = self->meshes_.find(self->pak_->entries[mesh->mesh].asset_id);
    if (it == self->meshes_.end()) return;
    const P2eEnvironment& e = self->environment_;
    const std::uint32_t flags = mesh->flags;
    const std::uint8_t* color = mesh->color;
    P2eMat4 mvp;
    p2e_mat4_mul(&mvp, &self->last_.view, mesh->world);
    p2e_mat4_mul(&mvp, &self->last_.projection, &mvp);
    gl::UniformMatrix4fv(self->uMvp_, 1, GL_FALSE, mvp.m);
    gl::UniformMatrix4fv(self->uWorld_, 1, GL_FALSE, mesh->world->m);
    gl::Uniform4f(self->uColor_, color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, color[3] / 255.0f);
    gl::Uniform1i(self->uLit_, (flags & P2E_MAT_LIT) != 0);
    gl::Uniform3f(self->uAmbient_, e.ambient[0], e.ambient[1], e.ambient[2]);
    gl::Uniform3f(self->uSunDirection_, e.sun_direction[0], e.sun_direction[1], e.sun_direction[2]);
    gl::Uniform3f(self->uSunColor_, e.sun_color[0], e.sun_color[1], e.sun_color[2]);
    const bool fog = !(flags & P2E_MAT_NO_FOG);
    gl::Uniform2f(self->uFog_, fog ? e.fog_start : 0.0f, fog ? e.fog_end : 0.0f);
    const float scale = flags & P2E_MAT_ADDITIVE ? 0.0f : 1.0f / 255.0f;
    gl::Uniform3f(self->uFogColor_, e.fog_color[0] * scale, e.fog_color[1] * scale, e.fog_color[2] * scale);
    gl::Uniform1i(self->uCutout_, (flags & P2E_MAT_ALPHA_TEST) != 0);
    if (flags & P2E_MAT_DOUBLE_SIDED) glDisable(GL_CULL_FACE);
    else glEnable(GL_CULL_FACE);
    glBlendFunc(GL_SRC_ALPHA, flags & P2E_MAT_ADDITIVE ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(flags & (P2E_MAT_BLEND | P2E_MAT_ADDITIVE | P2E_MAT_SKY) ? GL_FALSE : GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D, self->textureFor(mesh->texture));
    const bool sky = (flags & P2E_MAT_SKY) != 0; // the image does not wrap up and down
    if (sky) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F /* GL_CLAMP_TO_EDGE */);
    // Both replaced streams are in the one buffer skinStreams handed out.
    if (mesh->positions) self->bindPosed(it->second, mesh->positions);
    else gl::BindVertexArray(it->second.vao);
    gl::VertexAttrib4f(3, 1.0f, 1.0f, 1.0f, 1.0f); // used where the mesh has no colour stream
    glDrawArrays(GL_TRIANGLES, 0, it->second.count);
    if (sky) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

// Undoes what a mesh's material set, for 2D items and the grid.
void GlRenderer::plainState()
{
    gl::Uniform1i(uLit_, 0);
    gl::Uniform2f(uFog_, 0.0f, 0.0f);
    gl::Uniform1i(uCutout_, 0);
    gl::VertexAttrib4f(3, 1.0f, 1.0f, 1.0f, 1.0f);
    glDisable(GL_CULL_FACE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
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
    plainState();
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

// World particles are squares already facing the camera; canvas ones are
// rectangles that become two triangles here.
void GlRenderer::drawParticles(void* ctx, const P2eParticleDraw* p)
{
    auto* self = static_cast<GlRenderer*>(ctx);
    if (p->canvas && self->overridden_) return; // as the other canvas items
    auto& out = self->vertices_;
    out.clear();
    const auto vertex = [&](float x, float y, float z, float u, float v, const std::uint8_t* c) {
        out.insert(out.end(), {x, y, z, 1.0f, u, v, c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3] / 255.0f});
    };
    static const float kUv[6][2] = P2E_PARTICLE_UV;
    for (std::uint32_t i = 0; i < p->count; i++) {
        if (p->canvas) {
            const float* a = p->positions + 8u * i;
            const float* b = a + 4;
            for (const auto& c : kCorner)
                vertex((c[0] ? b[0] : a[0]) / self->viewSize_[0] * 2.0f - 1.0f, 1.0f - (c[1] ? b[1] : a[1]) / self->viewSize_[1] * 2.0f,
                       0.0f, c[0] ? b[2] : a[2], c[1] ? b[3] : a[3], p->colors + 8u * i);
        } else {
            for (int v = 0; v < 6; v++) {
                const float* at = p->positions + 4u * (6u * i + v);
                vertex(at[0], at[1], at[2], kUv[v][0], kUv[v][1], p->colors + 4u * (6u * i + v));
            }
        }
    }
    self->plainState();
    P2eMat4 mvp;
    const bool additive = (p->flags & P2E_MAT_ADDITIVE) != 0;
    if (p->canvas) {
        p2e_mat4_identity(&mvp);
        glDisable(GL_DEPTH_TEST);
    } else {
        p2e_mat4_mul(&mvp, &self->last_.projection, &self->last_.view);
        glEnable(GL_DEPTH_TEST);
        const P2eEnvironment& e = self->environment_;
        gl::Uniform2f(self->uFog_, e.fog_start, e.fog_end);
        const float scale = additive ? 0.0f : 1.0f / 255.0f;
        gl::Uniform3f(self->uFogColor_, e.fog_color[0] * scale, e.fog_color[1] * scale, e.fog_color[2] * scale);
    }
    gl::UniformMatrix4fv(self->uMvp_, 1, GL_FALSE, mvp.m);
    gl::Uniform4f(self->uColor_, 1.0f, 1.0f, 1.0f, 1.0f);
    glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, self->textureFor(p->texture));
    gl::BindVertexArray(self->particleVao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, self->particleVbo_);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(out.size() * sizeof(float)), out.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<int>(out.size() / 10));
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
    plainState();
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
    culled_ = 0;
    if (viewOverride) {
        last_ = *viewOverride;
        drawGrid();
    }
    if (world) {
        pak_ = world->pak;
        viewSize_[0] = world->view_size[0];
        viewSize_[1] = world->view_size[1];
        environment_ = *p2e_scene_environment(world->scene);
        P2eRenderer table{this, &GlRenderer::setView, &GlRenderer::drawMesh, &GlRenderer::drawQuads, &GlRenderer::drawSprite,
                          animate_ ? &GlRenderer::skinStreams : nullptr, &GlRenderer::drawParticles};
        if (viewOverride) { // the HUD belongs to the game camera, not the editor's
            table.draw_quads = [](void*, std::uint32_t, const P2eQuad*, std::uint32_t, const std::uint8_t*) {};
            table.draw_sprite = [](void*, const P2eSpriteDraw*) {};
        }
        P2eWorld copy = *world;
        P2eView view{};
        P2eEnvironment clearAir = environment_;
        if (viewOverride) { // the editor looks through its own lens, without fog
            const P2eMat4& p = viewOverride->projection;
            view.view = viewOverride->view;
            // Widen the vertical angle until its 4:3 frustum covers the panel.
            const float tanY = 1.0f / p.m[5], tanX = 1.0f / p.m[0];
            view.fov_y = 2.0f * std::atan(std::max(tanY, tanX * 0.75f));
            view.near_z = 0.1f;
            view.far_z = 500.0f;
            clearAir.fog_start = clearAir.fog_end = 0.0f;
            view.environment = &clearAir;
            copy.view_override = &view;
        }
        culled_ = p2e_world_draw(&copy, &table);
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl::BindVertexArray(0);
    gl::UseProgram(0);
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    return color_;
}

} // namespace p2e
