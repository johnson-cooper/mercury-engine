// Scene view (editor camera, gizmos, picking) and Game view (what the console shows).
#include <algorithm>
#include <cmath>

#include <imgui.h>

#include <ImGuizmo.h>

#include "editor.hpp"

namespace p2e {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kFov = 1.05f;

template <class T> const T* sceneArray(const P2eWorld* w, std::uint32_t offset)
{
    return reinterpret_cast<const T*>(reinterpret_cast<const std::uint8_t*>(w->scene) + offset);
}

int cookedIndex(const Editor& e, Id id)
{
    const auto& ids = e.preview.cooked().entities;
    const auto it = std::find(ids.begin(), ids.end(), id);
    return it == ids.end() ? -1 : static_cast<int>(it - ids.begin());
}

// Entity under a point in the view; `canvas` is in 640x448 design pixels, `ndc` in -1..1.
Id pick(const Editor& e, ImVec2 canvas, ImVec2 ndc)
{
    const P2eWorld* w = e.preview.world();
    const auto& ids = e.preview.cooked().entities;
    const auto* sprites = sceneArray<P2eSprite>(w, w->scene->sprite_offset);
    for (std::uint32_t i = w->scene->sprite_count; i-- > 0;) { // topmost first
        const P2eSprite& s = sprites[i];
        if (!w->visible[s.entity]) continue;
        const float c = std::cos(s.rotation), n = std::sin(s.rotation), dx = canvas.x - s.center[0], dy = canvas.y - s.center[1];
        if (std::fabs(c * dx + n * dy) <= std::fabs(s.size[0]) * 0.5f && std::fabs(-n * dx + c * dy) <= std::fabs(s.size[1]) * 0.5f)
            return ids[s.entity];
    }
    if (e.gameView) return 0;

    const P2eMat4 cam = e.camera.world();
    const float th = std::tan(kFov * 0.5f);
    const float local[3] = {ndc.x * th * 4.0f / 3.0f, ndc.y * th, -1.0f};
    float origin[3], direction[3];
    for (int i = 0; i < 3; i++) {
        origin[i] = cam.m[12 + i];
        direction[i] = cam.m[i] * local[0] + cam.m[4 + i] * local[1] + cam.m[8 + i] * local[2];
    }
    Id best = 0;
    float nearest = INFINITY;
    const auto* meshes = sceneArray<P2eMeshInstance>(w, w->scene->mesh_offset);
    for (std::uint32_t i = 0; i < w->scene->mesh_count; i++) {
        const std::uint32_t entity = meshes[i].entity;
        P2eMat4 inverse;
        if (!w->visible[entity] || !p2e_mat4_inverse_affine(&inverse, &w->matrices[entity])) continue;
        // Ray against the mesh's bounding sphere in object space; t is preserved.
        const auto* mesh = static_cast<const P2eMeshHeader*>(p2e_pak_blob(w->pak, meshes[i].mesh));
        float o[3], d[3];
        for (int k = 0; k < 3; k++) {
            o[k] = inverse.m[k] * origin[0] + inverse.m[4 + k] * origin[1] + inverse.m[8 + k] * origin[2] + inverse.m[12 + k] - mesh->bounds_center[k];
            d[k] = inverse.m[k] * direction[0] + inverse.m[4 + k] * direction[1] + inverse.m[8 + k] * direction[2];
        }
        const float a = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        const float b = o[0] * d[0] + o[1] * d[1] + o[2] * d[2];
        const float c = o[0] * o[0] + o[1] * o[1] + o[2] * o[2] - mesh->bounds_radius * mesh->bounds_radius;
        const float disc = b * b - a * c;
        if (a <= 0 || disc < 0) continue;
        const float t = (-b - std::sqrt(disc)) / a;
        if (t > 0 && t < nearest) {
            nearest = t;
            best = ids[entity];
        }
    }
    return best;
}

// Writes a gizmo result back into the document's local Transform3D.
void applyGizmo(Editor& e, const P2eMat4& world, int index)
{
    Entity* entity = e.doc.scene.find(e.selected);
    if (!entity) return;
    P2eMat4 local = world;
    const int parent = e.preview.world()->entities[index].parent;
    if (parent >= 0) {
        P2eMat4 inverse;
        if (!p2e_mat4_inverse_affine(&inverse, &e.preview.world()->matrices[parent])) return;
        p2e_mat4_mul(&local, &inverse, &world);
    }
    Transform3D t = entity->transform3d.value_or(Transform3D{});
    float scale[3];
    for (int c = 0; c < 3; c++)
        scale[c] = std::sqrt(local.m[c * 4] * local.m[c * 4] + local.m[c * 4 + 1] * local.m[c * 4 + 1] + local.m[c * 4 + 2] * local.m[c * 4 + 2]);
    if (scale[0] < 1e-6f || scale[1] < 1e-6f || scale[2] < 1e-6f) return;
    // Update only what the active tool changes, so Euler angles do not drift.
    if (e.gizmo == 0) {
        for (int i = 0; i < 3; i++) t.position[i] = local.m[12 + i];
    } else if (e.gizmo == 1) {
        const float r20 = local.m[2] / scale[0];
        t.rotation[0] = std::atan2(local.m[6] / scale[1], local.m[10] / scale[2]) * 180.0f / kPi;
        t.rotation[1] = std::asin(std::clamp(-r20, -1.0f, 1.0f)) * 180.0f / kPi;
        t.rotation[2] = std::atan2(local.m[1] / scale[0], local.m[0] / scale[0]) * 180.0f / kPi;
    } else {
        for (int i = 0; i < 3; i++) t.scale[i] = scale[i];
    }
    entity->transform3d = t;
    e.doc.touch();
}

void orbit(Editor& e)
{
    const ImGuiIO& io = ImGui::GetIO();
    OrbitCamera& c = e.camera;
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f)) {
        c.yaw -= io.MouseDelta.x * 0.008f;
        c.pitch = std::clamp(c.pitch - io.MouseDelta.y * 0.008f, -1.5f, 1.5f);
    }
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
        const P2eMat4 m = c.world();
        for (int i = 0; i < 3; i++) c.target[i] += (-m.m[i] * io.MouseDelta.x + m.m[4 + i] * io.MouseDelta.y) * c.distance * 0.0016f;
    }
    if (io.MouseWheel != 0) c.distance = std::clamp(c.distance * std::pow(0.9f, io.MouseWheel), 0.5f, 100.0f);
}

} // namespace

void drawViewport(Editor& e, float dt)
{
    ImGui::Begin("Viewport");
    if (ImGui::RadioButton("Scene", !e.gameView)) e.gameView = false;
    ImGui::SameLine();
    if (ImGui::RadioButton("Game", e.gameView)) e.gameView = true;
    ImGui::SameLine();
    ImGui::Checkbox("640x448", &e.nativeResolution);
    if (!e.gameView) {
        static const char* const tools[] = {"Move (W)", "Rotate (E)", "Scale (R)"};
        for (int i = 0; i < 3; i++) {
            ImGui::SameLine();
            if (ImGui::RadioButton(tools[i], e.gizmo == i)) e.gizmo = i;
        }
    }

    if (e.playing && e.preview.mutableWorld()) {
        // Same stepping rule as the console: fixed 1/60 s, at most 4 catch-up steps.
        constexpr float step = 1.0f / 60.0f;
        e.accumulator = std::min(e.accumulator + dt, step * 4);
        const P2eInput input{};
        while (e.accumulator >= step) {
            p2e_world_update(e.preview.mutableWorld(), step, &input);
            e.accumulator -= step;
        }
    }

    const ImVec2 available = ImGui::GetContentRegionAvail();
    ImVec2 size(available.x, available.x * 0.75f); // 4:3, as on a television
    if (size.y > available.y) size = ImVec2(available.y / 0.75f, available.y);
    if (size.x < 32 || !e.preview.world()) {
        if (!e.preview.world()) ImGui::TextWrapped("The scene cannot be cooked. See the console.");
        ImGui::End();
        return;
    }
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const ImVec2 origin(cursor.x + (available.x - size.x) * 0.5f, cursor.y);

    GlRenderer::View view{};
    if (!e.gameView) {
        const P2eMat4 cam = e.camera.world();
        p2e_mat4_inverse_affine(&view.view, &cam);
        view.projection = GlRenderer::perspective(kFov, 4.0f / 3.0f, 0.1f, 500.0f);
    }
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    const int w = e.nativeResolution ? 640 : static_cast<int>(size.x * scale.x);
    const int h = e.nativeResolution ? 448 : static_cast<int>(size.y * scale.y);
    e.renderer.prepare(*e.preview.pak());
    const unsigned texture = e.renderer.render(e.preview.world(), w, h, e.gameView ? nullptr : &view);

    ImGui::SetCursorScreenPos(origin);
    ImGui::Image(static_cast<ImTextureID>(texture), size, ImVec2(0, 1), ImVec2(1, 0));
    ImGui::SetCursorScreenPos(origin);
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("canvas", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();

    bool gizmoBusy = false;
    const int index = cookedIndex(e, e.selected);
    const Entity* selected = e.doc.scene.find(e.selected);
    if (!e.gameView && !e.playing && index >= 0 && selected && selected->transform3d) {
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(origin.x, origin.y, size.x, size.y);
        P2eMat4 model = e.preview.world()->matrices[index];
        const ImGuizmo::OPERATION op = e.gizmo == 0 ? ImGuizmo::TRANSLATE : e.gizmo == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        if (ImGuizmo::Manipulate(view.view.m, view.projection.m, op, ImGuizmo::LOCAL, model.m)) applyGizmo(e, model, index);
        gizmoBusy = ImGuizmo::IsUsing() || ImGuizmo::IsOver();
    }

    const ImVec2 mouse = ImGui::GetMousePos();
    const ImVec2 canvas((mouse.x - origin.x) / size.x * 640.0f, (mouse.y - origin.y) / size.y * 448.0f);
    static Id dragging = 0;
    if (hovered && !gizmoBusy && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const ImVec2 ndc(canvas.x / 320.0f - 1.0f, 1.0f - canvas.y / 224.0f);
        e.selected = pick(e, canvas, ndc);
        const Entity* hit = e.doc.scene.find(e.selected);
        dragging = hit && hit->sprite && hit->transform2d && !hit->parent && !e.playing ? e.selected : 0;
    }
    if (dragging && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        if (Entity* entity = e.doc.scene.find(dragging)) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            entity->transform2d->position[0] += delta.x / size.x * 640.0f;
            entity->transform2d->position[1] += delta.y / size.y * 448.0f;
            e.doc.touch();
        }
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging = 0;
    if (hovered && !e.gameView) orbit(e);
    ImGui::End();
}

} // namespace p2e
