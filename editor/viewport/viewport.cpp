// Scene view (editor camera, gizmos, picking, tile painting) and Game view (what
// the console shows).
#include <algorithm>
#include <cctype>
#include <cmath>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <ImGuizmo.h>

#include "editor.hpp"
#include "p2e/skin.h"

namespace p2e {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kFov = 1.05f;
constexpr float kCanvasW = P2E_CANVAS_WIDTH, kCanvasH = P2E_CANVAS_HEIGHT;

template <class T> const T* sceneArray(const P2eWorld* w, int section)
{
    return reinterpret_cast<const T*>(reinterpret_cast<const std::uint8_t*>(w->scene) + w->scene->section[section].offset);
}

int cookedIndex(const Editor& e, Id id)
{
    const auto& ids = e.preview.cooked().entities;
    const auto it = std::find(ids.begin(), ids.end(), id);
    return it == ids.end() ? -1 : static_cast<int>(it - ids.begin());
}

// Where the image of the current frame is, and which part of the canvas it shows.
struct Frame {
    ImVec2 origin, size;       // screen rectangle
    float view[2] = {0, 0};    // canvas position at its top-left
    float hud[2] = {0, 0};     // canvas position of the console screen's top-left
    float zoom = 1;            // screen pixels per canvas pixel

    // `screen` items ignore the camera: their position is relative to the console screen.
    ImVec2 toScreen(float x, float y, bool screen = false) const
    {
        return {origin.x + (x + (screen ? hud[0] : 0) - view[0]) * zoom, origin.y + (y + (screen ? hud[1] : 0) - view[1]) * zoom};
    }
    ImVec2 toWorld(ImVec2 mouse) const { return {view[0] + (mouse.x - origin.x) / zoom, view[1] + (mouse.y - origin.y) / zoom}; }
};

// Canvas rectangle of a 2D entity, from the document and the cooked transforms.
struct Box {
    float lo[2], hi[2];
    bool screen = false;
    int layer = 0;
};

void position2D(const Editor& e, const Entity& entity, float out[2], float scale[2])
{
    const int index = e.preview.world() && e.preview.world()->scene_entry == 0 ? cookedIndex(e, entity.id) : -1;
    if (index >= 0) {
        const float* m = e.preview.world()->matrices[index].m;
        out[0] = m[12];
        out[1] = m[13];
        scale[0] = std::sqrt(m[0] * m[0] + m[1] * m[1]);
        scale[1] = std::sqrt(m[4] * m[4] + m[5] * m[5]);
    } else {
        const Transform2D t = entity.transform2d.value_or(Transform2D{});
        out[0] = t.position[0];
        out[1] = t.position[1];
        scale[0] = std::fabs(t.scale[0]);
        scale[1] = std::fabs(t.scale[1]);
    }
}

bool box2D(const Editor& e, const Entity& entity, Box& box)
{
    if (!entity.is2D()) return false;
    float p[2], scale[2];
    position2D(e, entity, p, scale);
    float half[2] = {8, 8};
    if (entity.tilemap) {
        const Tilemap& map = *entity.tilemap;
        box = {{p[0], p[1]},
               {p[0] + static_cast<float>(map.width * map.tileSize[0]), p[1] + static_cast<float>(map.height * map.tileSize[1])},
               false,
               map.layer};
        return true;
    }
    if (entity.text) {
        const Text& t = *entity.text;
        const P2eWorld* world = e.preview.world();
        const int index = (t.font || t.multiline) && world && world->scene_entry == 0 ? cookedIndex(e, entity.id) : -1;
        if (index >= 0) {
            const P2eSection section = world->scene->section[P2E_SEC_TEXT];
            const auto* labels = reinterpret_cast<const P2eText*>(reinterpret_cast<const std::uint8_t*>(world->scene) + section.offset);
            const auto* label = std::find_if(labels, labels + section.count, [index](const P2eText& l) {
                return l.entity == static_cast<std::uint32_t>(index);
            });
            float ink[4];
            if (label != labels + section.count && p2e_text_ink_bounds(world, label, ink)) {
                const float x = std::floor(p[0] + 0.5f), y = std::floor(p[1] + 0.5f);
                box = {{x + ink[0], y + ink[1]}, {x + ink[2], y + ink[3]}, !t.world, t.layer};
                return true;
            }
        }
        const auto cells = t.font ? 1u : std::clamp<std::size_t>(t.text.size(), 1, P2E_BITMAP_TEXT_CAPACITY - 1);
        box = {{p[0], p[1]}, {p[0] + t.size * static_cast<float>(cells), p[1] + t.size}, !t.world, t.layer};
        return true;
    }
    if (entity.sprite) {
        half[0] = entity.sprite->size[0] * scale[0] * 0.5f;
        half[1] = entity.sprite->size[1] * scale[1] * 0.5f;
    } else if (entity.trigger) {
        half[0] = entity.trigger->halfSize[0];
        half[1] = entity.trigger->halfSize[1];
    } else if (entity.player) {
        half[0] = entity.player->halfSize[0];
        half[1] = entity.player->halfSize[1];
    }
    box = {{p[0] - half[0], p[1] - half[1]}, {p[0] + half[0], p[1] + half[1]},
           entity.sprite && entity.sprite->screen, entity.sprite ? entity.sprite->layer : 1000};
    return true;
}

// All 2D entities under the mouse, ordered topmost first (highest layer, then
// later scene order); tilemaps only where a tile is painted.
std::vector<Id> pickAll2D(const Editor& e, const Frame& f, ImVec2 mouse)
{
    struct Hit {
        Id id;
        int layer;
        std::size_t order;
    };
    std::vector<Hit> hits;
    for (std::size_t idx = 0; idx < e.doc.scene.entities.size(); ++idx) {
        const auto& entity = e.doc.scene.entities[idx];
        Box box;
        if (!entity.enabled || e.isEntityHidden(entity.id) || !box2D(e, entity, box)) continue;
        const ImVec2 lo = f.toScreen(box.lo[0], box.lo[1], box.screen), hi = f.toScreen(box.hi[0], box.hi[1], box.screen);
        if (mouse.x < lo.x || mouse.y < lo.y || mouse.x >= hi.x || mouse.y >= hi.y) continue;
        if (entity.tilemap) {
            const ImVec2 w = f.toWorld(mouse);
            const int x = static_cast<int>(std::floor((w.x - box.lo[0]) / static_cast<float>(entity.tilemap->tileSize[0])));
            const int y = static_cast<int>(std::floor((w.y - box.lo[1]) / static_cast<float>(entity.tilemap->tileSize[1])));
            if (x < 0 || y < 0 || x >= entity.tilemap->width || y >= entity.tilemap->height || !entity.tilemap->cell(x, y)) continue;
        }
        hits.push_back({entity.id, box.layer, idx});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        return a.layer != b.layer ? a.layer > b.layer : a.order > b.order;
    });
    std::vector<Id> out;
    out.reserve(hits.size());
    for (const auto& h : hits) out.push_back(h.id);
    return out;
}

void cameraRay(const Editor& e, ImVec2 ndc, float origin[3], float direction[3])
{
    const P2eMat4 cam = e.camera.world();
    const float th = std::tan(kFov * 0.5f);
    const float local[3] = {ndc.x * th * 4.0f / 3.0f, ndc.y * th, -1.0f};
    for (int i = 0; i < 3; i++) {
        origin[i] = cam.m[12 + i];
        direction[i] = cam.m[i] * local[0] + cam.m[4 + i] * local[1] + cam.m[8 + i] * local[2];
    }
}

// All visible 3D mesh entities hit by the camera ray, ordered nearest first.
std::vector<Id> pickAllMeshes(const Editor& e, ImVec2 ndc)
{
    const P2eWorld* w = e.preview.world();
    const auto& ids = e.preview.cooked().entities;
    if (!w || w->scene_entry != 0) return {};
    float origin[3], direction[3];
    cameraRay(e, ndc, origin, direction);
    struct Hit {
        Id id;
        float t;
    };
    std::vector<Hit> hits;
    const auto* meshes = sceneArray<P2eMeshInstance>(w, P2E_SEC_MESH);
    for (std::uint32_t i = 0; i < w->scene->section[P2E_SEC_MESH].count; i++) {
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
        if (t > 0) hits.push_back({ids[entity], t});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.t < b.t; });
    std::vector<Id> out;
    out.reserve(hits.size());
    for (const auto& h : hits)
        if (std::find(out.begin(), out.end(), h.id) == out.end()) out.push_back(h.id);
    return out;
}

bool containsIgnoreCase(const std::string& text, const std::string& filter)
{
    if (filter.empty()) return true;
    return std::search(text.begin(), text.end(), filter.begin(), filter.end(),
                       [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != text.end();
}

float snapValue(float value, float step)
{
    return step > 0.0f ? std::round(value / step) * step : value;
}

void snapSelected(Editor& e)
{
    const auto roots = e.topLevelSelection();
    bool changed = false;
    for (const Id id : roots) {
        Entity* entity = e.doc.scene.find(id);
        if (!entity) continue;
        if (auto& t3 = entity->transform3d) {
            for (int i = 0; i < 3; i++) {
                t3->position[i] = snapValue(t3->position[i], e.snapMove3D);
                t3->rotation[i] = snapValue(t3->rotation[i], e.snapRotate);
                if (e.snapScale > 0.0f) t3->scale[i] = std::max(std::max(0.01f, e.snapScale), snapValue(t3->scale[i], e.snapScale));
            }
            changed = true;
        } else if (auto& t2 = entity->transform2d) {
            for (int i = 0; i < 2; i++) {
                t2->position[i] = snapValue(t2->position[i], e.snapMove2D);
                if (e.snapScale > 0.0f) t2->scale[i] = std::max(std::max(0.01f, e.snapScale), snapValue(t2->scale[i], e.snapScale));
            }
            t2->rotation = snapValue(t2->rotation, e.snapRotate);
            changed = true;
        }
    }
    if (changed) {
        e.doc.touch();
        e.doc.commit();
    }
}

void writeLocalFromMatrix(Entity& entity, const P2eMat4& local, int mode, bool snap, const Editor& e)
{
    Transform3D t = entity.transform3d.value_or(Transform3D{});
    float scale[3];
    for (int c = 0; c < 3; c++)
        scale[c] = std::sqrt(local.m[c * 4] * local.m[c * 4] + local.m[c * 4 + 1] * local.m[c * 4 + 1] + local.m[c * 4 + 2] * local.m[c * 4 + 2]);
    if (scale[0] < 1e-6f || scale[1] < 1e-6f || scale[2] < 1e-6f) return;
    if (mode == 0) {
        for (int i = 0; i < 3; i++) t.position[i] = snap ? snapValue(local.m[12 + i], e.snapMove3D) : local.m[12 + i];
    } else if (mode == 1) {
        for (int i = 0; i < 3; i++) t.position[i] = local.m[12 + i];
        const float r20 = local.m[2] / scale[0];
        t.rotation[0] = std::atan2(local.m[6] / scale[1], local.m[10] / scale[2]) * 180.0f / kPi;
        t.rotation[1] = std::asin(std::clamp(-r20, -1.0f, 1.0f)) * 180.0f / kPi;
        t.rotation[2] = std::atan2(local.m[1] / scale[0], local.m[0] / scale[0]) * 180.0f / kPi;
        if (snap)
            for (int i = 0; i < 3; i++) t.rotation[i] = snapValue(t.rotation[i], e.snapRotate);
    } else {
        for (int i = 0; i < 3; i++) {
            t.position[i] = local.m[12 + i];
            t.scale[i] = snap ? std::max(std::max(0.01f, e.snapScale), snapValue(scale[i], e.snapScale)) : scale[i];
        }
    }
    entity.transform3d = t;
}

bool worldToLocalMatrix(const Editor& e, const Entity& entity, int index, const P2eMat4& world, P2eMat4& local)
{
    local = world;
    const int parent = e.preview.world()->entities[index].parent;
    if (!entity.joint.empty()) {
        const P2eEntity& drawn = e.preview.world()->entities[index];
        P2eMat4 authored, inverse, frame;
        p2e_mat4_from_trs(&authored, drawn.position, drawn.rotation, drawn.scale);
        if (!p2e_mat4_inverse_affine(&inverse, &e.preview.world()->matrices[index])) return false;
        p2e_mat4_mul(&frame, &authored, &inverse);
        p2e_mat4_mul(&local, &frame, &world);
    } else if (parent >= 0) {
        P2eMat4 inverse;
        if (!p2e_mat4_inverse_affine(&inverse, &e.preview.world()->matrices[parent])) return false;
        p2e_mat4_mul(&local, &inverse, &world);
    }
    return true;
}

// Writes a gizmo result back into the document's local Transform3D.
void applyGizmo(Editor& e, const P2eMat4& world, int index, bool snap)
{
    Entity* entity = e.doc.scene.find(e.selected);
    if (!entity) return;
    P2eMat4 local;
    if (!worldToLocalMatrix(e, *entity, index, world, local)) return;
    Transform3D t = entity->transform3d.value_or(Transform3D{});
    float scale[3];
    for (int c = 0; c < 3; c++)
        scale[c] = std::sqrt(local.m[c * 4] * local.m[c * 4] + local.m[c * 4 + 1] * local.m[c * 4 + 1] + local.m[c * 4 + 2] * local.m[c * 4 + 2]);
    if (scale[0] < 1e-6f || scale[1] < 1e-6f || scale[2] < 1e-6f) return;
    // Update only what the active tool changes, so Euler angles do not drift.
    if (e.gizmo == 0) {
        for (int i = 0; i < 3; i++) t.position[i] = snap ? snapValue(local.m[12 + i], e.snapMove3D) : local.m[12 + i];
    } else if (e.gizmo == 1) {
        const float r20 = local.m[2] / scale[0];
        t.rotation[0] = std::atan2(local.m[6] / scale[1], local.m[10] / scale[2]) * 180.0f / kPi;
        t.rotation[1] = std::asin(std::clamp(-r20, -1.0f, 1.0f)) * 180.0f / kPi;
        t.rotation[2] = std::atan2(local.m[1] / scale[0], local.m[0] / scale[0]) * 180.0f / kPi;
        if (snap)
            for (int i = 0; i < 3; i++) t.rotation[i] = snapValue(t.rotation[i], e.snapRotate);
    } else {
        for (int i = 0; i < 3; i++)
            t.scale[i] = snap ? std::max(std::max(0.01f, e.snapScale), snapValue(scale[i], e.snapScale)) : scale[i];
    }
    entity->transform3d = t;
    e.touchTransform(entity->id);
}

struct MultiGizmoItem {
    Id id = 0;
    P2eMat4 startWorld{};
    P2eMat4 worldToLocal{};
};

struct MultiGizmoState {
    bool active = false;
    int mode = 0;
    float startCentroid[3] = {0, 0, 0};
    P2eMat4 pivot{};
    std::vector<MultiGizmoItem> items;
};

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

void pan2D(Editor& e, const Frame& f)
{
    const ImGuiIO& io = ImGui::GetIO();
    FlatCamera& c = e.flat;
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
        c.pan[0] -= io.MouseDelta.x / c.zoom;
        c.pan[1] -= io.MouseDelta.y / c.zoom;
    }
    if (io.MouseWheel != 0) { // zoom about the cursor
        const ImVec2 mouse = ImGui::GetMousePos(), at = f.toWorld(mouse);
        c.zoom = std::clamp(c.zoom * std::pow(1.15f, io.MouseWheel), 0.2f, 8.0f);
        c.pan[0] = at.x - (mouse.x - f.origin.x) / c.zoom;
        c.pan[1] = at.y - (mouse.y - f.origin.y) / c.zoom;
    }
}

// Paint, erase and rectangle fill on the selected tilemap. One stroke, one undo step.
void paint(Editor& e, const Frame& f, ImDrawList* draw, bool hovered)
{
    Entity* entity = e.doc.scene.find(e.selected);
    if (!entity || !entity->tilemap) return;
    Tilemap& map = *entity->tilemap;
    float p[2], scale[2];
    position2D(e, *entity, p, scale);
    const float tw = static_cast<float>(map.tileSize[0]), th = static_cast<float>(map.tileSize[1]);
    const ImVec2 world = f.toWorld(ImGui::GetMousePos());
    const int x = static_cast<int>(std::floor((world.x - p[0]) / tw)), y = static_cast<int>(std::floor((world.y - p[1]) / th));
    const bool inside = x >= 0 && y >= 0 && x < map.width && y < map.height;

    static int last[2], anchor[2];
    static bool stroke = false;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (ImGui::GetIO().KeyAlt) { // eyedropper
            if (inside && map.cell(x, y)) {
                e.brush = map.cell(x, y);
                e.tool = Tool::Paint;
            }
        } else {
            stroke = true;
            last[0] = anchor[0] = x;
            last[1] = anchor[1] = y;
        }
    }
    const std::uint16_t value = e.tool == Tool::Erase ? 0 : e.brush;
    const auto set = [&](int cx, int cy) {
        if (cx >= 0 && cy >= 0 && cx < map.width && cy < map.height && map.cell(cx, cy) != value) {
            map.setCell(cx, cy, value);
            e.doc.touch();
        }
    };
    if (stroke && ImGui::IsMouseDown(ImGuiMouseButton_Left) && e.tool != Tool::Rect) {
        // Fill the gap a fast mouse leaves between two frames.
        const int steps = std::min(512, std::max({std::abs(x - last[0]), std::abs(y - last[1]), 1}));
        for (int i = 0; i <= steps; i++)
            set(last[0] + static_cast<int>(std::lround((x - last[0]) * static_cast<float>(i) / steps)),
                last[1] + static_cast<int>(std::lround((y - last[1]) * static_cast<float>(i) / steps)));
        last[0] = x;
        last[1] = y;
    }

    int x0 = x, y0 = y, x1 = x, y1 = y;
    if (stroke && e.tool == Tool::Rect) {
        x0 = std::min(x, anchor[0]);
        y0 = std::min(y, anchor[1]);
        x1 = std::max(x, anchor[0]);
        y1 = std::max(y, anchor[1]);
    }
    if (stroke && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (e.tool == Tool::Rect)
            for (int cy = std::max(y0, 0); cy <= std::min(y1, map.height - 1); cy++)
                for (int cx = std::max(x0, 0); cx <= std::min(x1, map.width - 1); cx++) set(cx, cy);
        stroke = false;
    }
    if ((hovered && inside) || stroke)
        draw->AddRect(f.toScreen(p[0] + x0 * tw, p[1] + y0 * th), f.toScreen(p[0] + (x1 + 1) * tw, p[1] + (y1 + 1) * th),
                      e.tool == Tool::Erase ? IM_COL32(255, 110, 90, 255) : IM_COL32(255, 255, 255, 255), 0, 0, 2.0f);
}

void overlays(Editor& e, const Frame& f, ImDrawList* draw, const float camera[2])
{
    const P2eWorld* world = e.preview.world();
    if (e.showCollision && e.levelCookProblem.empty()) {
        const auto* maps = sceneArray<P2eTilemap>(world, P2E_SEC_TILEMAP);
        for (std::uint32_t i = 0; i < world->scene->section[P2E_SEC_TILEMAP].count; ++i) {
            const auto tiles = levelTiles(*world, maps[i]);
            if (!tiles.header) continue;
            const float tw = static_cast<float>(tiles.header->tile_width), th = static_cast<float>(tiles.header->tile_height);
            const int x0 = std::max(0, static_cast<int>((f.view[0] - tiles.x) / tw));
            const int y0 = std::max(0, static_cast<int>((f.view[1] - tiles.y) / th));
            const int x1 = std::min(static_cast<int>(tiles.header->width) - 1,
                                    static_cast<int>((f.view[0] + f.size.x / f.zoom - tiles.x) / tw));
            const int y1 = std::min(static_cast<int>(tiles.header->height) - 1,
                                    static_cast<int>((f.view[1] + f.size.y / f.zoom - tiles.y) / th));
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    const auto flags = tiles.at(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y));
                    if (!flags) continue;
                    const ImVec2 a = f.toScreen(tiles.x + x * tw, tiles.y + y * th);
                    const ImVec2 b = f.toScreen(tiles.x + (x + 1) * tw, tiles.y + (y + 1) * th);
                    if (flags & P2E_TILE_SOLID) draw->AddRect(a, b, IM_COL32(255, 80, 80, 130));
                    if (flags & P2E_TILE_PLATFORM) draw->AddLine(a, ImVec2(b.x, a.y), IM_COL32(255, 220, 60, 255), 2);
                    if (flags & P2E_TILE_HAZARD) draw->AddRectFilled(a, b, IM_COL32(255, 40, 200, 80));
                }
            }
        }
    }
    for (const auto& entity : e.doc.scene.entities) {
        Box box;
        if (!entity.enabled || e.isEntityHidden(entity.id) || !box2D(e, entity, box)) continue;
        const ImVec2 lo = f.toScreen(box.lo[0], box.lo[1], box.screen), hi = f.toScreen(box.hi[0], box.hi[1], box.screen);
        float p[2], scale[2];
        position2D(e, entity, p, scale);
        if (entity.trigger) {
            const ImU32 colour = entity.trigger->kind == TriggerKind::Collect ? IM_COL32(120, 255, 120, 180)
                                 : entity.trigger->kind == TriggerKind::Hazard ? IM_COL32(255, 90, 90, 200)
                                                                               : IM_COL32(120, 170, 255, 220);
            draw->AddRect(f.toScreen(p[0] - entity.trigger->halfSize[0], p[1] - entity.trigger->halfSize[1]),
                          f.toScreen(p[0] + entity.trigger->halfSize[0], p[1] + entity.trigger->halfSize[1]), colour);
        }
        if (entity.player)
            draw->AddRect(f.toScreen(p[0] - entity.player->halfSize[0], p[1] - entity.player->halfSize[1]),
                          f.toScreen(p[0] + entity.player->halfSize[0], p[1] + entity.player->halfSize[1]), IM_COL32(80, 240, 255, 220));
        if (entity.mover)
            draw->AddLine(f.toScreen(p[0], p[1]), f.toScreen(p[0] + entity.mover->offset[0], p[1] + entity.mover->offset[1]),
                          IM_COL32(255, 180, 60, 220), 2);
        if (entity.particles) draw->AddCircle(f.toScreen(p[0], p[1]), 5.0f, IM_COL32(255, 150, 60, 220), 0, 2.0f);
        if (e.isSelected(entity.id)) {
            const ImU32 selCol = entity.id == e.selected ? IM_COL32(255, 230, 60, 255) : IM_COL32(120, 220, 255, 255);
            draw->AddRect(lo, hi, selCol, 0, 0, 2.0f);
            if (entity.id == e.selected && entity.tilemap && e.tool != Tool::Select) {
                const Tilemap& map = *entity.tilemap;
                const ImU32 line = IM_COL32(255, 255, 255, 45);
                for (int x = 1; x < map.width; x++)
                    draw->AddLine(f.toScreen(box.lo[0] + x * map.tileSize[0], box.lo[1]),
                                  f.toScreen(box.lo[0] + x * map.tileSize[0], box.hi[1]), line);
                for (int y = 1; y < map.height; y++)
                    draw->AddLine(f.toScreen(box.lo[0], box.lo[1] + y * map.tileSize[1]),
                                  f.toScreen(box.hi[0], box.lo[1] + y * map.tileSize[1]), line);
            }
        }
    }
    // What the console shows when the scene starts, and the limits of its camera.
    draw->AddRect(f.toScreen(camera[0], camera[1]), f.toScreen(camera[0] + kCanvasW, camera[1] + kCanvasH), IM_COL32(255, 255, 255, 170));
    const float* bounds = world->scene->camera_bounds;
    if (bounds[2] > bounds[0] && bounds[3] > bounds[1])
        draw->AddRect(f.toScreen(bounds[0], bounds[1]), f.toScreen(bounds[2], bounds[3]), IM_COL32(255, 255, 255, 60));
}

struct Drag2DItem {
    Id id = 0;
    float start[2] = {0, 0};
};

void drag2D(Editor& e, Id dragging, float zoom, bool reset)
{
    static Id active = 0;
    static float deltaAccum[2] = {0, 0};
    static std::vector<Drag2DItem> items;
    if (reset || active != dragging) {
        active = dragging;
        deltaAccum[0] = deltaAccum[1] = 0.0f;
        items.clear();
        const std::vector<Id> roots = (e.isSelected(dragging) && e.selectedEntities.size() > 1)
                                          ? e.topLevelSelection()
                                          : std::vector<Id>{dragging};
        for (const Id id : roots) {
            if (const Entity* ent = e.doc.scene.find(id); ent && ent->transform2d)
                items.push_back({id, {ent->transform2d->position[0], ent->transform2d->position[1]}});
        }
    }
    if (items.empty() || !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) return;
    const ImVec2 delta = ImGui::GetIO().MouseDelta;
    deltaAccum[0] += delta.x / zoom;
    deltaAccum[1] += delta.y / zoom;
    const bool activeSnap = e.snapEnabled != ImGui::GetIO().KeyCtrl;
    const float snap = (activeSnap && e.snapMove2D > 0.0f) ? e.snapMove2D : 1.0f;
    // Snap the lead item to the grid and apply the exact same offset to all selected items to preserve spacing.
    const float leadX = std::round((items[0].start[0] + deltaAccum[0]) / snap) * snap;
    const float leadY = std::round((items[0].start[1] + deltaAccum[1]) / snap) * snap;
    const float offX = leadX - items[0].start[0];
    const float offY = leadY - items[0].start[1];
    bool anyMoved = false;
    std::vector<Id> movedIds;
    movedIds.reserve(items.size());
    for (const auto& item : items) {
        if (Entity* ent = e.doc.scene.find(item.id); ent && ent->transform2d) {
            const float nx = item.start[0] + offX;
            const float ny = item.start[1] + offY;
            if (ent->transform2d->position[0] != nx || ent->transform2d->position[1] != ny) {
                ent->transform2d->position[0] = nx;
                ent->transform2d->position[1] = ny;
                anyMoved = true;
            }
            movedIds.push_back(item.id);
        }
    }
    if (anyMoved) e.touchTransforms(movedIds);
}

// Whether the pad drives a vehicle of this scene, so the keys drive too.
bool padDriven(const P2eWorld* world)
{
    if (!world) return false;
    const P2eSceneHeader* s = world->scene;
    const auto* cars = reinterpret_cast<const P2eVehicle*>(reinterpret_cast<const std::uint8_t*>(s) +
                                                           s->section[P2E_SEC_VEHICLE].offset);
    for (std::uint32_t i = 0; i < s->section[P2E_SEC_VEHICLE].count; i++)
        if (cars[i].driver == P2E_DRIVER_PAD) return true;
    return false;
}

void step(Editor& e, float dt)
{
    P2eWorld* world = e.preview.mutableWorld();
    if (!world) return;
    // Same stepping rule as the console: fixed 1/60 s, at most 4 catch-up steps.
    constexpr float kStep = 1.0f / 60.0f;
    e.accumulator = std::min(e.accumulator + dt, kStep * 4);
    const P2eWorld* playing = e.preview.world();
    const P2eInput input = e.play.input(!ImGui::GetIO().WantTextInput,
                                        playing && playing->scene->section[P2E_SEC_FPS_PLAYER].count && playing->player_control,
                                        padDriven(playing));
    const FileStorage saves(e.doc.project.root / ".build" / "saves");
    while (e.accumulator >= kStep) {
        p2e_world_update(world, kStep, &input);
        e.accumulator -= kStep;
        if (const std::uint32_t request = e.preview.game().request; request != P2E_REQUEST_NONE) {
            const std::string slot = std::to_string(e.preview.game().slot);
            p2e_save_service(world, saves.storage());
            e.log((request == P2E_REQUEST_SAVE ? "Save slot " : "Load slot ") + slot + ": " +
                  saveStatusName(e.preview.game().status) + ".");
        }
    }
    e.play.update(*world);
    if (world->next_scene != P2E_NONE) {
        if (e.preview.load(world->next_scene)) e.play.scene(*e.preview.world());
        else e.log("The next scene could not be loaded.");
    }
}

void toolbar(Editor& e)
{
    if (ImGui::RadioButton("Scene", !e.gameView)) e.gameView = false;
    ImGui::SameLine();
    if (ImGui::RadioButton("Game", e.gameView)) e.gameView = true;
    ImGui::SameLine();
    if (e.gameView) {
        ImGui::Checkbox("640x448", &e.nativeResolution);
        if (e.playing) {
            ImGui::SameLine();
            const P2eWorld* world = e.preview.world();
            ImGui::TextDisabled(world && world->scene->section[P2E_SEC_FPS_PLAYER].count
                                    ? "WASD move, arrows look, Space jumps, E uses, F is R1, Esc stops"
                                : padDriven(world) ? "Arrows/WASD drive, Space is the handbrake, Esc stops"
                                                   : "Arrows/WASD move, Space jumps, Esc stops");
        }
        return;
    }
    ImGui::Checkbox("2D", &e.view2D);
    if (!e.doc.project.hudScene.empty() && e.doc.scenePath != e.doc.project.hudScene && e.doc.scene.showHud) {
        ImGui::SameLine();
        ImGui::Checkbox("HUD", &e.showHudPreview);
        ImGui::SetItemTooltip("Preview the global HUD (%s) in the Scene view", e.doc.project.hudScene.c_str());
    }
    if (!e.view2D) {
        ImGui::SameLine();
        ImGui::Checkbox("Volumes", &e.showVolumes);
    }
    if (e.view2D) {
        const Entity* selected = e.doc.scene.find(e.selected);
        ImGui::SameLine();
        ImGui::Checkbox("Collision", &e.showCollision);
        ImGui::SameLine();
        if (ImGui::Button("Frame")) e.flat.fit = true;
        if (selected && selected->tilemap) {
            static const char* const tools[] = {"Select (V)", "Paint (B)", "Erase (E)", "Fill rect (R)"};
            for (int i = 0; i < 4; i++) {
                ImGui::SameLine();
                if (ImGui::RadioButton(tools[i], static_cast<int>(e.tool) == i)) e.tool = static_cast<Tool>(i);
            }
        }
    } else {
        static const char* const tools[] = {"Move (W)", "Rotate (E)", "Scale (R)"};
        for (int i = 0; i < 3; i++) {
            ImGui::SameLine();
            if (ImGui::RadioButton(tools[i], e.gizmo == i)) e.gizmo = i;
        }
    }
    ImGui::SameLine();
    ImGui::Checkbox("Snap", &e.snapEnabled);
    ImGui::SetItemTooltip("Snap placement, rotation and scale evenly (hold Ctrl while dragging to toggle temporarily)");
    ImGui::SameLine();
    if (ImGui::SmallButton("Grid...")) ImGui::OpenPopup("snap_settings");
    if (ImGui::BeginPopup("snap_settings")) {
        ImGui::SeparatorText("Viewport Snapping");
        ImGui::SetNextItemWidth(110 * e.scale);
        ImGui::DragFloat("3D Move (m)", &e.snapMove3D, 0.05f, 0.05f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        if (ImGui::SmallButton("0.25##m3")) e.snapMove3D = 0.25f;
        ImGui::SameLine();
        if (ImGui::SmallButton("0.5##m3")) e.snapMove3D = 0.5f;
        ImGui::SameLine();
        if (ImGui::SmallButton("1##m3")) e.snapMove3D = 1.0f;

        ImGui::SetNextItemWidth(110 * e.scale);
        ImGui::DragFloat("Rotate (deg)", &e.snapRotate, 1.0f, 1.0f, 180.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        if (ImGui::SmallButton("5##rot")) e.snapRotate = 5.0f;
        ImGui::SameLine();
        if (ImGui::SmallButton("15##rot")) e.snapRotate = 15.0f;
        ImGui::SameLine();
        if (ImGui::SmallButton("45##rot")) e.snapRotate = 45.0f;
        ImGui::SameLine();
        if (ImGui::SmallButton("90##rot")) e.snapRotate = 90.0f;

        ImGui::SetNextItemWidth(110 * e.scale);
        ImGui::DragFloat("Scale step", &e.snapScale, 0.05f, 0.05f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        if (ImGui::SmallButton("0.1##sc")) e.snapScale = 0.1f;
        ImGui::SameLine();
        if (ImGui::SmallButton("0.25##sc")) e.snapScale = 0.25f;
        ImGui::SameLine();
        if (ImGui::SmallButton("0.5##sc")) e.snapScale = 0.5f;
        ImGui::SameLine();
        if (ImGui::SmallButton("1##sc")) e.snapScale = 1.0f;

        ImGui::SetNextItemWidth(110 * e.scale);
        ImGui::DragFloat("2D Move (px)", &e.snapMove2D, 1.0f, 1.0f, 256.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        if (ImGui::SmallButton("4##m2")) e.snapMove2D = 4.0f;
        ImGui::SameLine();
        if (ImGui::SmallButton("8##m2")) e.snapMove2D = 8.0f;
        ImGui::SameLine();
        if (ImGui::SmallButton("16##m2")) e.snapMove2D = 16.0f;
        ImGui::SameLine();
        if (ImGui::SmallButton("32##m2")) e.snapMove2D = 32.0f;

        ImGui::Separator();
        const auto roots = e.topLevelSelection();
        const bool anyTransform = std::any_of(roots.begin(), roots.end(), [&](Id id) {
            const Entity* sel = e.doc.scene.find(id);
            return sel && (sel->transform3d || sel->transform2d);
        });
        ImGui::BeginDisabled(!anyTransform);
        if (ImGui::Button("Snap selected now")) snapSelected(e);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }

    // Selection lock toggle + dropdown picker (for overlapping objects).
    const auto curSel = e.selectionList();
    ImGui::SameLine();
    if (e.selectionLocked) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.50f, 0.12f, 1.0f));
    ImGui::BeginDisabled(curSel.empty() && !e.selectionLocked);
    if (ImGui::SmallButton(e.selectionLocked ? "Locked" : "Lock")) e.selectionLocked = !e.selectionLocked;
    ImGui::EndDisabled();
    if (e.selectionLocked) ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Lock Viewport selection so clicking overlapping items will not switch away.\n"
                          "In 2D view, dragging moves the locked entity even underneath overlapping sprites.");

    ImGui::SameLine();
    std::string pickLabel = "Pick...";
    if (curSel.size() > 1) {
        pickLabel = "Sel (" + std::to_string(curSel.size()) + ")";
    } else if (curSel.size() == 1) {
        if (const Entity* sel = e.doc.scene.find(curSel[0])) {
            pickLabel = "Sel: " + (sel->name.size() > 12 ? sel->name.substr(0, 11) + "..." : sel->name);
        }
    }
    if (ImGui::SmallButton((pickLabel + "##sel_pick").c_str())) ImGui::OpenPopup("selection_picker");
    ImGui::SetItemTooltip("Choose an entity (including overlapping items under the last click) and optionally lock selection.\n"
                          "Tip: click repeatedly on overlapping items in the Viewport to cycle through them.");
    if (ImGui::BeginPopup("selection_picker")) {
        ImGui::BeginDisabled(curSel.empty() && !e.selectionLocked);
        ImGui::Checkbox("Lock selection in Viewport", &e.selectionLocked);
        ImGui::EndDisabled();
        if (e.lastViewportHits.size() > 1) {
            ImGui::SeparatorText("Overlapping under last click");
            for (std::size_t i = 0; i < e.lastViewportHits.size(); ++i) {
                const Id hid = e.lastViewportHits[i];
                const Entity* ent = e.doc.scene.find(hid);
                if (!ent) continue;
                ImGui::PushID(static_cast<int>(hid));
                ImGui::PushID(static_cast<int>(hid >> 32));
                const std::string row = std::to_string(i + 1) + ". " + ent->name;
                if (ImGui::Selectable(row.c_str(), e.isSelected(hid))) {
                    e.selectSingle(hid);
                }
                ImGui::PopID();
                ImGui::PopID();
            }
        }
        ImGui::SeparatorText("Scene entities");
        static std::string pickFilter;
        ImGui::SetNextItemWidth(200 * e.scale);
        ImGui::InputTextWithHint("##pick_filter", "Filter entities", &pickFilter);
        ImGui::BeginChild("pick_list", ImVec2(220 * e.scale, 160 * e.scale), ImGuiChildFlags_Borders);
        for (const Entity& ent : e.doc.scene.entities) {
            if (e.isEntityHidden(ent.id) || !containsIgnoreCase(ent.name, pickFilter)) continue;
            ImGui::PushID(static_cast<int>(ent.id));
            ImGui::PushID(static_cast<int>(ent.id >> 32));
            std::string row = ent.name;
            if (!ent.enabled) row += " (off)";
            if (ImGui::Selectable(row.c_str(), e.isSelected(ent.id))) {
                e.selectSingle(ent.id);
            }
            ImGui::PopID();
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (!curSel.empty()) {
            ImGui::Separator();
            if (ImGui::SmallButton("Unlock & clear")) e.clearEntitySelection();
        }
        ImGui::EndPopup();
    }
}

// Wireframes of what the 3D scene does not show: colliders, triggers, lights and
// the first-person body.
void overlays3D(const Editor& e, const Frame& f, ImDrawList* draw, const GlRenderer::View& view)
{
    const P2eWorld* w = e.preview.world();
    if (w->scene_entry != 0) return;
    P2eMat4 viewProjection;
    p2e_mat4_mul(&viewProjection, &view.projection, &view.view);
    const auto line = [&](const float* a, const float* b, ImU32 color, float width) {
        float p[2][4];
        for (int i = 0; i < 4; i++) {
            const float* m = viewProjection.m;
            p[0][i] = m[i] * a[0] + m[4 + i] * a[1] + m[8 + i] * a[2] + m[12 + i];
            p[1][i] = m[i] * b[0] + m[4 + i] * b[1] + m[8 + i] * b[2] + m[12 + i];
        }
        constexpr float kNear = 0.05f;
        if (p[0][3] < kNear && p[1][3] < kNear) return;
        for (int end = 0; end < 2; end++) { // cut at the camera plane
            if (p[end][3] >= kNear) continue;
            const float t = (kNear - p[end][3]) / (p[1 - end][3] - p[end][3]);
            for (int i = 0; i < 4; i++) p[end][i] += (p[1 - end][i] - p[end][i]) * t;
        }
        ImVec2 s[2];
        for (int end = 0; end < 2; end++)
            s[end] = ImVec2(f.origin.x + (p[end][0] / p[end][3] * 0.5f + 0.5f) * f.size.x,
                            f.origin.y + (0.5f - p[end][1] / p[end][3] * 0.5f) * f.size.y);
        draw->AddLine(s[0], s[1], color, width);
    };
    // Corners of a box given by centre and half size, through a transform.
    const auto box = [&](const float* m, const float* centre, const float* half, ImU32 color, float width) {
        float corner[8][3];
        for (int c = 0; c < 8; c++) {
            float local[3];
            for (int k = 0; k < 3; k++) local[k] = centre[k] + ((c >> k) & 1 ? half[k] : -half[k]);
            for (int k = 0; k < 3; k++)
                corner[c][k] = m ? m[k] * local[0] + m[4 + k] * local[1] + m[8 + k] * local[2] + m[12 + k] : local[k];
        }
        for (int c = 0; c < 8; c++)
            for (int k = 0; k < 3; k++)
                if (!((c >> k) & 1)) line(corner[c], corner[c | (1 << k)], color, width);
    };
    if (e.showCookedLevel && e.levelCookProblem.empty()) {
        const auto collision = levelCollision(*w);
        const auto corners = collision.corners;
        for (std::size_t i = 0; i < corners.size(); i += 9) {
            const float* v = corners.data() + i;
            constexpr ImU32 color = IM_COL32(105, 210, 252, 130);
            line(v, v + 3, color, 1);
            line(v + 3, v + 6, color, 1);
            line(v + 6, v, color, 1);
        }
        const auto* colliders = sceneArray<P2eCollider>(w, P2E_SEC_COLLIDER);
        for (std::uint32_t i = 0; i < w->scene->section[P2E_SEC_COLLIDER].count; ++i) {
            MovingBox shape{};
            if (levelMovingBox(*w, colliders[i], shape))
                box(nullptr, shape.center.data(), shape.half.data(), IM_COL32(105, 210, 252, 220), 1.5f);
        }
        const auto grid = levelGrid(*w);
        if (grid.header) {
            const int width = grid.header->width;
            constexpr int steps[8][2] = P2E_NAV_STEP;
            for (std::size_t i = 0; i < grid.heights.size(); ++i) {
                if (grid.heights[i] == P2E_NAV_BLOCKED) continue;
                auto a = grid.center(i);
                a[1] += 0.035f;
                constexpr ImU32 green = IM_COL32(115, 255, 150, 145);
                if (!grid.links[i]) {
                    box(nullptr, a.data(), std::array<float, 3>{0.04f, 0.01f, 0.04f}.data(), green, 1);
                    continue;
                }
                for (unsigned d = 0; d < 4; ++d) {
                    if (!(grid.links[i] & (1u << d))) continue;
                    const int index = static_cast<int>(i) + steps[d][0] + steps[d][1] * width;
                    auto b = grid.center(static_cast<std::size_t>(index));
                    b[1] += 0.035f;
                    line(a.data(), b.data(), green, 1);
                }
            }
        }
        constexpr ImU32 yellow = IM_COL32(255, 218, 100, 255);
        constexpr std::array<float, 3> probeHalf{0.1f, 0.1f, 0.1f};
        for (unsigned i = 0; i < e.levelPicks; ++i)
            box(nullptr, e.levelPoints[i].data(), probeHalf.data(), yellow, 2);
        if (e.levelPath.status == P2E_PATH_READY) {
            auto previous = e.levelPoints[0];
            previous[1] += 0.12f;
            for (std::size_t i = 0; i < e.levelPath.count; ++i) {
                auto next = e.levelPath.points[i];
                next[1] += 0.12f;
                line(previous.data(), next.data(), yellow, 3);
                previous = next;
            }
        }
    }
    const auto& ids = e.preview.cooked().entities;
    // Always outline multi-selected 3D entities so selection is clearly visible even when Volumes is off.
    if (e.selectedEntities.size() > 1) {
        const auto* meshes = sceneArray<P2eMeshInstance>(w, P2E_SEC_MESH);
        const std::uint32_t meshCount = w->scene->section[P2E_SEC_MESH].count;
        for (std::size_t i = 0; i < ids.size(); i++) {
            const Entity* entity = e.doc.scene.find(ids[i]);
            if (!entity || entity->is2D() || !w->visible[i] || !e.isSelected(entity->id)) continue;
            const ImU32 selCol = entity->id == e.selected ? IM_COL32(255, 230, 60, 255) : IM_COL32(120, 220, 255, 230);
            const float* m = w->matrices[i].m;
            bool drewMeshBounds = false;
            for (std::uint32_t mi = 0; mi < meshCount; mi++) {
                if (meshes[mi].entity != static_cast<std::uint32_t>(i)) continue;
                const auto* mh = static_cast<const P2eMeshHeader*>(p2e_pak_blob(w->pak, meshes[mi].mesh));
                if (mh) {
                    const float half[3] = {mh->bounds_radius, mh->bounds_radius, mh->bounds_radius};
                    box(m, mh->bounds_center, half, selCol, 1.5f);
                    drewMeshBounds = true;
                }
                break;
            }
            if (!drewMeshBounds) {
                const float zero[3] = {0, 0, 0}, half[3] = {0.25f, 0.25f, 0.25f};
                box(m, zero, half, selCol, 1.5f);
            }
        }
    }
    if (!e.showVolumes) return;
    // The track, by the numbers as they stand, finished or not: the line along
    // it and a gate across it at each point.
    struct Gate {
        int number;
        std::size_t index;
        const Entity* entity;
    };
    std::vector<Gate> gates;
    for (std::size_t i = 0; i < ids.size(); i++) {
        const Entity* entity = e.doc.scene.find(ids[i]);
        if (entity && entity->trackPoint && !entity->is2D() && w->visible[i])
            gates.push_back({entity->trackPoint->number, i, entity});
    }
    std::stable_sort(gates.begin(), gates.end(), [](const Gate& a, const Gate& b) { return a.number < b.number; });
    for (std::size_t g = 0; g < gates.size(); g++) {
        const float* at = w->matrices[gates[g].index].m + 12;
        const float* next = w->matrices[gates[(g + 1) % gates.size()].index].m + 12;
        const float* previous = w->matrices[gates[(g + gates.size() - 1) % gates.size()].index].m + 12;
        const TrackPoint& t = *gates[g].entity->trackPoint;
        const bool selected = e.isSelected(gates[g].entity->id), start = t.number == 0;
        const ImU32 color = start ? IM_COL32(255, 255, 255, 255)
                            : t.checkpoint ? IM_COL32(80, 255, 140, selected ? 255 : 200)
                                           : IM_COL32(170, 170, 170, selected ? 255 : 120);
        const float width = selected || start ? 2.5f : t.checkpoint ? 1.5f : 1.0f;
        float forward[3];
        p2e_track_direction(previous, at, next, forward);
        float ends[2][3], posts[2][3];
        for (int side = 0; side < 2; side++) {
            const float reach = side ? t.halfWidth : -t.halfWidth;
            ends[side][0] = at[0] - forward[2] * reach;
            ends[side][1] = at[1];
            ends[side][2] = at[2] + forward[0] * reach;
            std::copy(ends[side], ends[side] + 3, posts[side]);
            posts[side][1] += start || t.checkpoint ? 1.5f : 0.5f;
            line(ends[side], posts[side], color, width);
        }
        line(ends[0], ends[1], color, width);
        if (gates.size() > 1) line(at, next, IM_COL32(255, 230, 90, 110), 1.0f);
        const float tip[3] = {at[0] + forward[0] * 1.5f, at[1], at[2] + forward[2] * 1.5f};
        line(at, tip, color, width);
    }
    for (std::size_t i = 0; i < ids.size(); i++) {
        const Entity* entity = e.doc.scene.find(ids[i]);
        if (!entity || entity->is2D() || !w->visible[i]) continue;
        const bool selected = e.isSelected(entity->id);
        const float width = selected ? 2.0f : 1.0f;
        const float* m = w->matrices[i].m;
        const float* at = m + 12;
        if (const auto& c = entity->collider; c && c->box) {
            box(m, c->center.data(), c->half.data(), IM_COL32(90, 220, 255, 220), width);
        } else if (c && selected && entity->mesh) { // the triangles are the mesh: outline its bounds
            const float zero[3] = {0, 0, 0}, half[3] = {0.5f, 0.5f, 0.5f};
            if (entity->mesh->mesh == kBuiltinCube) box(m, zero, half, IM_COL32(90, 220, 255, 220), width);
            if (entity->mesh->mesh == kBuiltinQuad) {
                const float flat[3] = {half[0], half[1], 0};
                box(m, zero, flat, IM_COL32(90, 220, 255, 220), width);
            }
        }
        if (const auto& s = entity->sector) {
            const ImU32 color = IM_COL32(190, 150, 255, selected ? 255 : 170);
            box(nullptr, at, s->half.data(), color, width);
            if (selected && s->margin > 0) { // where it stays loaded
                const float grown[3] = {s->half[0] + s->margin, s->half[1] + s->margin, s->half[2] + s->margin};
                box(nullptr, at, grown, IM_COL32(190, 150, 255, 90), 1.0f);
            }
        }
        if (const auto& t = entity->trigger) {
            const float half[3] = {t->halfSize[0], t->halfSize[1], t->halfDepth};
            box(nullptr, at, half, t->kind == TriggerKind::Hazard ? IM_COL32(255, 90, 80, 220) : IM_COL32(255, 210, 60, 220), width);
        }
        if (const auto& p = entity->fpsPlayer) {
            const float centre[3] = {at[0], at[1] - p->eyeHeight + p->height * 0.5f, at[2]};
            const float half[3] = {p->radius, p->height * 0.5f, p->radius};
            box(nullptr, centre, half, IM_COL32(120, 255, 120, 220), width);
        }
        if (const auto& v = entity->vehicle) { // the sphere that collides
            const float centre[3] = {at[0], at[1] + v->radius + 0.02f - v->rideHeight, at[2]};
            const ImU32 color = IM_COL32(255, 120, 200, selected ? 255 : 140);
            for (int axis = 0; axis < 3; axis++) {
                float previous[3] = {0, 0, 0};
                for (int step = 0; step <= 24; step++) {
                    const float angle = step * 2.0f * kPi / 24;
                    float point[3] = {centre[0], centre[1], centre[2]};
                    point[(axis + 1) % 3] += std::cos(angle) * v->radius;
                    point[(axis + 2) % 3] += std::sin(angle) * v->radius;
                    if (step) line(previous, point, color, width);
                    std::copy(point, point + 3, previous);
                }
            }
        }
        if (const auto& c = entity->chaseCamera; c && selected) {
            const auto it = std::find(ids.begin(), ids.end(), c->target);
            if (it != ids.end()) line(at, w->matrices[it - ids.begin()].m + 12, IM_COL32(230, 120, 255, 255), 2.0f);
        }
        if (const auto& v = entity->mover) {
            const float to[3] = {at[0] + v->offset[0], at[1] + v->offset[1], at[2] + v->offset[2]};
            if (selected) line(at, to, IM_COL32(230, 120, 255, 255), 2.0f);
        }
        if (const auto& p = entity->particles) { // the emitter, and where a selected one throws
            const ImU32 color = IM_COL32(255, 150, 60, selected ? 255 : 170);
            for (int axis = 0; axis < 3; axis++) {
                float a[3] = {at[0], at[1], at[2]}, b[3] = {at[0], at[1], at[2]};
                a[axis] -= 0.12f;
                b[axis] += 0.12f;
                line(a, b, color, width);
            }
            if (selected) {
                float up[3] = {m[4], m[5], m[6]};
                float side[3] = {m[0], m[1], m[2]}, front[3] = {m[8], m[9], m[10]};
                for (float* v : {up, side, front}) {
                    const float length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                    for (int k = 0; k < 3; k++) v[k] /= length > 0 ? length : 1;
                }
                const float reach = std::clamp(p->speed * p->lifetime, 0.3f, 3.0f), angle = p->spread * kPi / 180;
                float previous[3] = {0, 0, 0};
                for (int step = 0; step <= 24; step++) {
                    const float turn = step * 2.0f * kPi / 24;
                    float point[3];
                    for (int k = 0; k < 3; k++)
                        point[k] = at[k] + reach * (up[k] * std::cos(angle) +
                                                    (side[k] * std::cos(turn) + front[k] * std::sin(turn)) * std::sin(angle));
                    if (step) line(previous, point, color, 1.0f);
                    if (step && step % 6 == 0) line(at, point, color, 1.0f);
                    std::copy(point, point + 3, previous);
                }
            }
        }
        if (const auto& l = entity->light) {
            const ImU32 color = IM_COL32(l->color[0], l->color[1], l->color[2], 255);
            const float radius = selected ? l->range : 0.2f;
            for (int axis = 0; axis < 3; axis++) { // three circles
                float previous[3] = {0, 0, 0};
                for (int step = 0; step <= 24; step++) {
                    const float angle = step * 2.0f * kPi / 24;
                    float point[3] = {at[0], at[1], at[2]};
                    point[(axis + 1) % 3] += std::cos(angle) * radius;
                    point[(axis + 2) % 3] += std::sin(angle) * radius;
                    if (step) line(previous, point, color, width);
                    std::copy(point, point + 3, previous);
                }
            }
        }
    }
}

// Stopped views run the particle emitters, and nothing else, so that they can
// be seen. A change to the scene starts them again.
void preview(P2eWorld* world, float dt)
{
    static float owed = 0;
    constexpr float kStep = 1.0f / 60.0f;
    owed = std::min(owed + dt, kStep * 4);
    for (; owed >= kStep; owed -= kStep) p2e_particles_preview(world);
}

} // namespace

void drawViewport(Editor& e, float dt)
{
    ImGui::Begin("Viewport", &e.ui.show[kViewport]);
    toolbar(e);
    e.levelTools();
    if (e.playing) step(e, dt);

    const ImVec2 available = ImGui::GetContentRegionAvail();
    const bool flat = !e.gameView && e.view2D;
    ImVec2 size(available.x, available.x * 0.75f); // 4:3, as on a television
    if (size.y > available.y) size = ImVec2(available.y / 0.75f, available.y);
    if (flat) size = available; // the 2D editor uses the whole panel
    if (size.x < 32 || size.y < 32 || !e.preview.world()) {
        if (!e.preview.world()) ImGui::TextWrapped("The scene cannot be cooked. See the console.");
        ImGui::End();
        return;
    }
    P2eWorld* world = e.preview.mutableWorld();
    // Outside Play the Scene view has every sector; the Game view what the console starts with.
    if (!e.playing) {
        p2e_sector_show_all(world, !e.gameView);
        p2e_chase_show(world, e.gameView);
        preview(world, dt);
    }
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const ImVec2 origin(cursor.x + (available.x - size.x) * 0.5f, cursor.y);
    const float camera[2] = {world->camera[0], world->camera[1]};

    Frame frame;
    frame.origin = origin;
    frame.size = size;
    if (flat) {
        if (e.flat.fit) {
            e.flat.zoom = std::clamp(std::min(size.x / (kCanvasW + 96), size.y / (kCanvasH + 96)), 0.2f, 8.0f);
            e.flat.pan[0] = camera[0] - (size.x / e.flat.zoom - kCanvasW) * 0.5f;
            e.flat.pan[1] = camera[1] - (size.y / e.flat.zoom - kCanvasH) * 0.5f;
            // Keep framing until the panel's size settles (docking takes a few frames).
            static ImVec2 previous;
            e.flat.fit = previous.x != size.x || previous.y != size.y;
            previous = size;
        }
        frame.zoom = e.flat.zoom;
        frame.view[0] = std::floor(e.flat.pan[0]);
        frame.view[1] = std::floor(e.flat.pan[1]);
        frame.hud[0] = camera[0]; // the HUD is shown inside the camera frame
        frame.hud[1] = camera[1];
    } else {
        frame.zoom = size.x / kCanvasW;
        frame.view[0] = frame.hud[0] = camera[0];
        frame.view[1] = frame.hud[1] = camera[1];
    }

    GlRenderer::View view{};
    const bool orbiting = !e.gameView && !e.view2D;
    if (orbiting) {
        const P2eMat4 cam = e.camera.world();
        p2e_mat4_inverse_affine(&view.view, &cam);
        view.projection = GlRenderer::perspective(kFov, 4.0f / 3.0f, 0.1f, 500.0f);
    }
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    const bool native = e.gameView && e.nativeResolution;
    const int w = native ? 640 : static_cast<int>(size.x * scale.x);
    const int h = native ? 448 : static_cast<int>(size.y * scale.y);
    if (flat) { // borrow the runtime's camera for the editor view
        world->camera[0] = frame.view[0];
        world->camera[1] = frame.view[1];
        world->view_size[0] = size.x / frame.zoom;
        world->view_size[1] = size.y / frame.zoom;
        world->screen_origin[0] = frame.hud[0] - frame.view[0];
        world->screen_origin[1] = frame.hud[1] - frame.view[1];
    }
    e.renderer.prepare(*e.preview.pak(), e.preview.pakRevision());
    P2eWorld posed{};
    P2eSkinState states[P2E_MAX_SKINNED]{};
    std::uint8_t skinOf[P2E_MAX_ENTITIES];
    const bool posing = orbiting && !e.playing && e.renderClipPreview(dt, posed, states, skinOf);
    e.renderer.animate(e.playing || posing);
    const bool maskHudInSceneView =
        !e.gameView && !e.playing && !e.showHudPreview && !e.doc.project.hudScene.empty() &&
        e.doc.scenePath != e.doc.project.hudScene && e.doc.scene.showHud;
    const bool hideInSceneView =
        (!e.gameView && !e.playing && (!e.hiddenEntities.empty() || !e.hiddenFolders.empty())) || maskHudInSceneView;
    std::vector<std::uint8_t> savedVisible;
    std::vector<std::uint8_t> savedPosedVisible;
    if (hideInSceneView && world->scene_entry == 0) {
        const auto& ids = e.preview.cooked().entities;
        savedVisible.assign(world->visible, world->visible + ids.size());
        if (posing) savedPosedVisible.assign(posed.visible, posed.visible + ids.size());
        for (std::size_t i = 0; i < ids.size(); i++) {
            const bool isHudEntity = e.doc.scene.find(ids[i]) == nullptr;
            const bool hide = (isHudEntity && maskHudInSceneView) || (!isHudEntity && e.isEntityHidden(ids[i]));
            if (!hide) continue;
            world->visible[i] = 0;
            if (posing) posed.visible[i] = 0;
        }
    }
    const unsigned texture = e.renderer.render(posing ? &posed : world, w, h, orbiting ? &view : nullptr);
    world->camera[0] = camera[0];
    world->camera[1] = camera[1];
    world->view_size[0] = kCanvasW;
    world->view_size[1] = kCanvasH;
    world->screen_origin[0] = world->screen_origin[1] = 0;

    ImGui::SetCursorScreenPos(origin);
    ImGui::Image(static_cast<ImTextureID>(texture), size, ImVec2(0, 1), ImVec2(1, 0));
    e.viewRect[0] = origin.x, e.viewRect[1] = origin.y, e.viewRect[2] = size.x, e.viewRect[3] = size.y;
    // The image has no ID, so hovering it is not hovering an item: ImGuizmo
    // starts a drag only when no item is hovered. Do not put a button over it.
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);

    bool gizmoBusy = false;
    static MultiGizmoState multiGizmo;
    const Entity* selected = e.doc.scene.find(e.selected);
    std::vector<std::pair<Id, int>> gizmoTargets;
    if (orbiting && !e.playing && !(e.levelProbe && world->nav) && world->scene_entry == 0) {
        for (const Id tid : e.topLevelSelection()) {
            const Entity* ent = e.doc.scene.find(tid);
            const int idx = cookedIndex(e, tid);
            if (idx >= 0 && ent && ent->transform3d && !e.isEntityHidden(tid)) gizmoTargets.emplace_back(tid, idx);
        }
    }
    if (gizmoTargets.size() == 1) {
        multiGizmo.active = false;
        const int index = gizmoTargets[0].second;
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(origin.x, origin.y, size.x, size.y);
        P2eMat4 model = world->matrices[index];
        const ImGuizmo::OPERATION op = e.gizmo == 0 ? ImGuizmo::TRANSLATE : e.gizmo == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        const bool activeSnap = e.snapEnabled != ImGui::GetIO().KeyCtrl;
        const float step = e.gizmo == 0 ? e.snapMove3D : e.gizmo == 1 ? e.snapRotate : e.snapScale;
        const float snap3[3] = {step, step, step};
        if (ImGuizmo::Manipulate(view.view.m, view.projection.m, op, ImGuizmo::LOCAL, model.m, nullptr,
                                 (activeSnap && step > 0.0f) ? snap3 : nullptr)) {
            const Id prevSel = e.selected;
            e.selected = gizmoTargets[0].first;
            applyGizmo(e, model, index, activeSnap && step > 0.0f);
            e.selected = prevSel;
        }
        gizmoBusy = ImGuizmo::IsUsing() || ImGuizmo::IsOver();
    } else if (gizmoTargets.size() > 1) {
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(origin.x, origin.y, size.x, size.y);
        if (!multiGizmo.active || multiGizmo.mode != e.gizmo) {
            float c[3] = {0, 0, 0};
            for (const auto& [tid, idx] : gizmoTargets) {
                (void)tid;
                const float* m = world->matrices[idx].m;
                for (int k = 0; k < 3; k++) c[k] += m[12 + k];
            }
            for (int k = 0; k < 3; k++) c[k] /= static_cast<float>(gizmoTargets.size());
            p2e_mat4_identity(&multiGizmo.pivot);
            for (int k = 0; k < 3; k++) multiGizmo.pivot.m[12 + k] = c[k];
            multiGizmo.mode = e.gizmo;
        }
        const ImGuizmo::OPERATION op = e.gizmo == 0 ? ImGuizmo::TRANSLATE : e.gizmo == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        const bool activeSnap = e.snapEnabled != ImGui::GetIO().KeyCtrl;
        const float step = e.gizmo == 0 ? e.snapMove3D : e.gizmo == 1 ? e.snapRotate : e.snapScale;
        const float snap3[3] = {step, step, step};
        const bool manipulated = ImGuizmo::Manipulate(view.view.m, view.projection.m, op, ImGuizmo::WORLD, multiGizmo.pivot.m,
                                                      nullptr, (activeSnap && step > 0.0f) ? snap3 : nullptr);
        const bool usingNow = ImGuizmo::IsUsing();
        if (usingNow && !multiGizmo.active) {
            multiGizmo.active = true;
            multiGizmo.mode = e.gizmo;
            multiGizmo.items.clear();
            float c[3] = {0, 0, 0};
            for (const auto& [tid, idx] : gizmoTargets) {
                const float* m = world->matrices[idx].m;
                for (int k = 0; k < 3; k++) c[k] += m[12 + k];
                MultiGizmoItem item;
                item.id = tid;
                item.startWorld = world->matrices[idx];
                const Entity* ent = e.doc.scene.find(tid);
                p2e_mat4_identity(&item.worldToLocal);
                if (ent) {
                    const int parent = world->entities[idx].parent;
                    if (!ent->joint.empty()) {
                        const P2eEntity& drawn = world->entities[idx];
                        P2eMat4 authored, inv;
                        p2e_mat4_from_trs(&authored, drawn.position, drawn.rotation, drawn.scale);
                        if (p2e_mat4_inverse_affine(&inv, &world->matrices[idx]))
                            p2e_mat4_mul(&item.worldToLocal, &authored, &inv);
                    } else if (parent >= 0) {
                        p2e_mat4_inverse_affine(&item.worldToLocal, &world->matrices[parent]);
                    }
                }
                multiGizmo.items.push_back(item);
            }
            for (int k = 0; k < 3; k++) multiGizmo.startCentroid[k] = c[k] / static_cast<float>(gizmoTargets.size());
        }
        if (manipulated && multiGizmo.active) {
            const float* c = multiGizmo.startCentroid;
            P2eMat4 groupTransform;
            p2e_mat4_identity(&groupTransform);
            if (e.gizmo == 0) {
                float d[3];
                for (int k = 0; k < 3; k++) {
                    d[k] = multiGizmo.pivot.m[12 + k] - c[k];
                    if (activeSnap && e.snapMove3D > 0.0f) d[k] = snapValue(d[k], e.snapMove3D);
                    groupTransform.m[12 + k] = d[k];
                }
            } else {
                P2eMat4 toOrigin, fromOrigin, piv = multiGizmo.pivot;
                p2e_mat4_identity(&toOrigin);
                p2e_mat4_identity(&fromOrigin);
                for (int k = 0; k < 3; k++) {
                    toOrigin.m[12 + k] = -c[k];
                    fromOrigin.m[12 + k] = c[k];
                }
                // piv already has translation at c; remove translation to apply pure rotation/scale about c.
                piv.m[12] = piv.m[13] = piv.m[14] = 0.0f;
                if (e.gizmo == 2 && activeSnap && e.snapScale > 0.0f) {
                    for (int col = 0; col < 3; col++) {
                        float len = std::sqrt(piv.m[col * 4] * piv.m[col * 4] + piv.m[col * 4 + 1] * piv.m[col * 4 + 1] +
                                              piv.m[col * 4 + 2] * piv.m[col * 4 + 2]);
                        if (len > 1e-6f) {
                            const float snapped = std::max(std::max(0.01f, e.snapScale), snapValue(len, e.snapScale));
                            const float ratio = snapped / len;
                            for (int row = 0; row < 3; row++) piv.m[col * 4 + row] *= ratio;
                        }
                    }
                }
                P2eMat4 tmp;
                p2e_mat4_mul(&tmp, &piv, &toOrigin);
                p2e_mat4_mul(&groupTransform, &fromOrigin, &tmp);
            }
            std::vector<Id> movedIds;
            movedIds.reserve(multiGizmo.items.size());
            for (const auto& item : multiGizmo.items) {
                Entity* ent = e.doc.scene.find(item.id);
                if (!ent || !ent->transform3d) continue;
                P2eMat4 newWorld, newLocal;
                p2e_mat4_mul(&newWorld, &groupTransform, &item.startWorld);
                p2e_mat4_mul(&newLocal, &item.worldToLocal, &newWorld);
                writeLocalFromMatrix(*ent, newLocal, e.gizmo, false, e);
                movedIds.push_back(item.id);
            }
            e.touchTransforms(movedIds);
        }
        if (!usingNow) multiGizmo.active = false;
        gizmoBusy = usingNow || ImGuizmo::IsOver();
    } else {
        multiGizmo.active = false;
    }
    if (flat && !e.playing) overlays(e, frame, draw, camera);
    if (orbiting && !e.playing && (e.showVolumes || e.showCookedLevel || e.selectedEntities.size() > 1))
        overlays3D(e, frame, draw, view);

    const bool painting = flat && !e.playing && e.tool != Tool::Select && selected && selected->tilemap && e.selectedEntities.size() <= 1;
    static Id dragging = 0;
    static Id pendingNarrow = 0;
    static Id pendingCycle = 0;
    static ImVec2 clickDownPos{};
    static bool marquee = false;
    static ImVec2 marqueeStart{};
    if (painting) {
        paint(e, frame, draw, hovered);
        dragging = 0;
        marquee = false;
        pendingNarrow = 0;
        pendingCycle = 0;
    } else if (hovered && !gizmoBusy && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !e.playing) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const ImGuiIO& io = ImGui::GetIO();
        std::vector<Id> hits;
        bool handledProbe = false;
        if (orbiting) {
            const ImVec2 ndc((mouse.x - origin.x) / size.x * 2 - 1, 1 - (mouse.y - origin.y) / size.y * 2);
            if (e.levelProbe && world->nav) {
                float rayOrigin[3], direction[3];
                cameraRay(e, ndc, rayOrigin, direction);
                e.pickLevelPoint(rayOrigin, direction);
                handledProbe = true;
            } else {
                hits = pickAllMeshes(e, ndc);
            }
        } else {
            hits = pickAll2D(e, frame, mouse);
        }
        if (!handledProbe) e.lastViewportHits = hits;
        pendingNarrow = 0;
        pendingCycle = 0;
        clickDownPos = mouse;

        if (handledProbe) {
            dragging = 0;
        } else if (e.selectionLocked) {
            // Selection is locked: Viewport clicks never switch away; in 2D, drag moves the locked entity directly.
            dragging = 0;
            if (!orbiting) {
                const auto roots = e.topLevelSelection();
                for (const Id rid : roots) {
                    const Entity* ent = e.doc.scene.find(rid);
                    if (ent && ent->transform2d && (!ent->tilemap || ent == selected)) {
                        dragging = rid;
                        break;
                    }
                }
                if (dragging) drag2D(e, dragging, frame.zoom, true);
            }
        } else if (!hits.empty()) {
            const auto selectedIt = std::find(hits.begin(), hits.end(), e.selected);
            if (io.KeyCtrl) {
                e.toggleSelect(hits.front());
                dragging = 0;
            } else if (io.KeyShift) {
                // Shift+Click adds the first unselected overlapping entity, or the topmost hit.
                Id toAdd = hits.front();
                for (const Id hid : hits)
                    if (!e.isSelected(hid)) {
                        toAdd = hid;
                        break;
                    }
                e.addSelect(toAdd);
                dragging = 0;
            } else if (selectedIt != hits.end() && e.selectedEntities.size() <= 1) {
                // Already selected item is under cursor: keep it for dragging (so overlapping items
                // never steal a drag), and cycle to the next overlapping item on a clean click-release!
                if (hits.size() > 1) {
                    const std::size_t idx = static_cast<std::size_t>(selectedIt - hits.begin());
                    pendingCycle = hits[(idx + 1) % hits.size()];
                }
                const Entity* entity = e.doc.scene.find(e.selected);
                dragging = !orbiting && entity && entity->transform2d ? e.selected : 0;
                if (dragging) drag2D(e, dragging, frame.zoom, true);
            } else {
                Id alreadyMulti = 0;
                if (e.selectedEntities.size() > 1) {
                    for (const Id hid : hits)
                        if (e.isSelected(hid)) {
                            alreadyMulti = hid;
                            break;
                        }
                }
                if (alreadyMulti) {
                    pendingNarrow = alreadyMulti;
                    const Entity* entity = e.doc.scene.find(alreadyMulti);
                    dragging = !orbiting && entity && entity->transform2d ? alreadyMulti : 0;
                    if (dragging) drag2D(e, dragging, frame.zoom, true);
                } else {
                    const Id hit = hits.front();
                    const Entity* prevSelected = selected;
                    e.selectSingle(hit);
                    const Entity* entity = e.doc.scene.find(hit);
                    // A tilemap only moves once it is already selected, not on the first click.
                    dragging = !orbiting && entity && entity->transform2d && (!entity->tilemap || entity == prevSelected) ? hit : 0;
                    if (dragging) drag2D(e, dragging, frame.zoom, true);
                }
            }
        } else {
            dragging = 0;
            marquee = true;
            marqueeStart = mouse;
            if (!io.KeyCtrl && !io.KeyShift) e.clearEntitySelection();
        }
    }
    if (marquee) {
        const ImVec2 cur = ImGui::GetMousePos();
        const ImVec2 rMin(std::min(marqueeStart.x, cur.x), std::min(marqueeStart.y, cur.y));
        const ImVec2 rMax(std::max(marqueeStart.x, cur.x), std::max(marqueeStart.y, cur.y));
        const bool dragged = (rMax.x - rMin.x) > 4.0f || (rMax.y - rMin.y) > 4.0f;
        if (dragged) {
            draw->AddRectFilled(rMin, rMax, IM_COL32(80, 160, 255, 45));
            draw->AddRect(rMin, rMax, IM_COL32(100, 190, 255, 220), 0.0f, 0, 1.5f);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (dragged && !e.selectionLocked) {
                const ImGuiIO& io = ImGui::GetIO();
                std::vector<Id> hits;
                if (flat) {
                    for (const auto& entity : e.doc.scene.entities) {
                        Box box;
                        if (!entity.enabled || e.isEntityHidden(entity.id) || entity.tilemap || !box2D(e, entity, box)) continue;
                        const ImVec2 lo = frame.toScreen(box.lo[0], box.lo[1], box.screen);
                        const ImVec2 hi = frame.toScreen(box.hi[0], box.hi[1], box.screen);
                        if (hi.x >= rMin.x && lo.x <= rMax.x && hi.y >= rMin.y && lo.y <= rMax.y) hits.push_back(entity.id);
                    }
                } else if (orbiting && world->scene_entry == 0) {
                    P2eMat4 vp;
                    p2e_mat4_mul(&vp, &view.projection, &view.view);
                    const auto& ids = e.preview.cooked().entities;
                    for (std::size_t i = 0; i < ids.size(); i++) {
                        const Entity* entity = e.doc.scene.find(ids[i]);
                        if (!entity || entity->is2D() || !entity->enabled || e.isEntityHidden(entity->id) || !world->visible[i])
                            continue;
                        const float* pos = world->matrices[i].m + 12;
                        float clip[4];
                        for (int k = 0; k < 4; k++)
                            clip[k] = vp.m[k] * pos[0] + vp.m[4 + k] * pos[1] + vp.m[8 + k] * pos[2] + vp.m[12 + k];
                        if (clip[3] < 0.05f) continue;
                        const float sx = origin.x + (clip[0] / clip[3] * 0.5f + 0.5f) * size.x;
                        const float sy = origin.y + (0.5f - clip[1] / clip[3] * 0.5f) * size.y;
                        if (sx >= rMin.x && sx <= rMax.x && sy >= rMin.y && sy <= rMax.y) hits.push_back(entity->id);
                    }
                }
                if (io.KeyCtrl) {
                    for (const Id hid : hits) e.toggleSelect(hid);
                } else {
                    if (!io.KeyShift) e.clearEntitySelection();
                    for (const Id hid : hits) e.addSelect(hid);
                }
            }
            marquee = false;
        }
    }
    if (!savedVisible.empty()) std::copy(savedVisible.begin(), savedVisible.end(), world->visible);
    if (dragging) drag2D(e, dragging, frame.zoom, false);
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const ImVec2 rel = ImGui::GetMousePos();
        const float thresh = ImGui::GetIO().MouseDragThreshold;
        const bool cleanClick = std::fabs(rel.x - clickDownPos.x) <= thresh && std::fabs(rel.y - clickDownPos.y) <= thresh;
        if (cleanClick) {
            if (pendingCycle) e.selectSingle(pendingCycle);
            else if (pendingNarrow) e.selectSingle(pendingNarrow);
        }
        dragging = 0;
        pendingNarrow = 0;
        pendingCycle = 0;
    }
    draw->PopClipRect();
    if (hovered && orbiting) orbit(e);
    if (hovered && flat) pan2D(e, frame);
    ImGui::End();
}

} // namespace p2e
