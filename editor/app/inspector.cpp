// Scene and entity properties, including the tile palette.
#include <algorithm>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "editor.hpp"

namespace p2e {
namespace {

bool colorEdit(const char* label, Color& color)
{
    float f[4];
    for (int i = 0; i < 4; i++) f[i] = color[i] / 255.0f;
    if (!ImGui::ColorEdit4(label, f, ImGuiColorEditFlags_Uint8)) return false;
    for (int i = 0; i < 4; i++) color[i] = static_cast<std::uint8_t>(f[i] * 255.0f + 0.5f);
    return true;
}

// Header with a remove button; returns false once removed.
template <class T> bool component(Editor& e, const char* title, std::optional<T>& value)
{
    if (!value) return false;
    ImGui::PushID(title);
    bool keep = true;
    const bool isOpen = ImGui::CollapsingHeader(title, &keep, ImGuiTreeNodeFlags_DefaultOpen);
    ImGui::PopID();
    if (!keep) {
        value.reset();
        e.doc.touch();
        return false;
    }
    return isOpen;
}

bool sceneCombo(Editor& e, const char* label, std::string& value)
{
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? "(restart this scene)" : value.c_str())) {
        if (ImGui::Selectable("(restart this scene)", value.empty())) {
            value.clear();
            changed = true;
        }
        for (const auto& path : e.doc.project.sceneFiles()) {
            if (ImGui::Selectable(path.c_str(), path == value)) {
                value = path;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool tilemap(Editor& e, Tilemap& map)
{
    bool changed = assetCombo(e, "Tileset", AssetType::Texture, map.tileset);
    changed |= ImGui::DragInt2("Tile size (px)", map.tileSize.data(), 1.0f, 4, 256, "%d", ImGuiSliderFlags_AlwaysClamp);
    int grid[2] = {map.columns, map.rows};
    if (ImGui::DragInt2("Tileset grid", grid, 0.1f, 1, 31, "%d", ImGuiSliderFlags_AlwaysClamp)) {
        map.columns = grid[0];
        map.rows = grid[1];
        changed = true;
    }
    // Applied on Enter, so that typing a smaller number does not cut cells midway.
    int cells[2] = {map.width, map.height};
    if (ImGui::InputInt2("Map size", cells, ImGuiInputTextFlags_EnterReturnsTrue)) {
        map.resize(std::clamp(cells[0], 1, static_cast<int>(P2E_MAX_TILEMAP_SIDE)),
                   std::clamp(cells[1], 1, static_cast<int>(P2E_MAX_TILEMAP_SIDE)));
        changed = true;
    }
    changed |= ImGui::DragInt("Layer", &map.layer);
    changed |= colorEdit("Tint##map", map.color);

    ImGui::SeparatorText("Tiles");
    const unsigned texture = e.renderer.assetTexture(map.tileset);
    const int count = std::min(map.columns * map.rows, static_cast<int>(P2E_MAX_TILES));
    const float side = ImGui::GetFontSize() * 2;
    ImGui::BeginChild("palette", ImVec2(0, side * 4.6f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY);
    const float width = ImGui::GetContentRegionAvail().x;
    const float advance = side + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x;
    const int perRow = std::max(1, static_cast<int>(width / advance));
    for (int tile = 1; tile <= count; tile++) {
        ImGui::PushID(tile);
        const float u = static_cast<float>((tile - 1) % map.columns) / map.columns;
        const float v = static_cast<float>((tile - 1) / map.columns) / map.rows;
        const bool current = e.brush == tile;
        if (current) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 0.85f, 0.2f, 1.0f));
        if (ImGui::ImageButton("tile", static_cast<ImTextureID>(texture), ImVec2(side, side), ImVec2(u, v),
                               ImVec2(u + 1.0f / map.columns, v + 1.0f / map.rows))) {
            e.brush = static_cast<std::uint16_t>(tile);
            if (e.tool == Tool::Select || e.tool == Tool::Erase) e.tool = Tool::Paint;
            e.view2D = true;
            e.gameView = false;
        }
        if (current) ImGui::PopStyleColor();
        ImGui::PopID();
        if (tile % perRow && tile < count) ImGui::SameLine();
    }
    ImGui::EndChild();

    if (e.brush < 1 || e.brush > count) e.brush = 1;
    ImGui::Text("Tile %d collision", static_cast<int>(e.brush));
    if (map.flags.size() < e.brush) map.flags.resize(e.brush, 0);
    unsigned flags = map.flags[e.brush - 1];
    bool edited = ImGui::CheckboxFlags("Solid", &flags, P2E_TILE_SOLID);
    ImGui::SameLine();
    edited |= ImGui::CheckboxFlags("One-way", &flags, P2E_TILE_PLATFORM);
    ImGui::SameLine();
    edited |= ImGui::CheckboxFlags("Hazard", &flags, P2E_TILE_HAZARD);
    if (edited) map.flags[e.brush - 1] = static_cast<std::uint8_t>(flags);
    return changed || edited;
}

bool entityComponents(Editor& e, Entity& entity)
{
    bool changed = false;
    if (component(e, "Transform3D", entity.transform3d)) {
        Transform3D& t = *entity.transform3d;
        changed |= ImGui::DragFloat3("Position", t.position.data(), 0.05f);
        changed |= ImGui::DragFloat3("Rotation", t.rotation.data(), 1.0f);
        changed |= ImGui::DragFloat3("Scale", t.scale.data(), 0.02f);
    }
    if (component(e, "Transform2D", entity.transform2d)) {
        Transform2D& t = *entity.transform2d;
        changed |= ImGui::DragFloat2("Position##2d", t.position.data(), 1.0f);
        changed |= ImGui::DragFloat("Rotation##2d", &t.rotation, 1.0f);
        changed |= ImGui::DragFloat2("Scale##2d", t.scale.data(), 0.02f);
    }
    if (component(e, "Camera", entity.camera)) {
        Camera& c = *entity.camera;
        changed |= ImGui::SliderFloat("Field of view", &c.fovY, 20, 120, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Near", &c.nearZ, 0.01f, 0.01f, 10, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Far", &c.farZ, 1, 11, 10000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (component(e, "MeshRenderer", entity.mesh)) {
        MeshRenderer& m = *entity.mesh;
        changed |= assetCombo(e, "Mesh", AssetType::Mesh, m.mesh);
        changed |= assetCombo(e, "Texture##mesh", AssetType::Texture, m.texture);
        changed |= colorEdit("Tint##mesh", m.color);
    }
    if (component(e, "SpriteRenderer", entity.sprite)) {
        SpriteRenderer& s = *entity.sprite;
        changed |= assetCombo(e, "Texture##sprite", AssetType::Texture, s.texture);
        changed |= ImGui::DragFloat2("Size (px)", s.size.data(), 1.0f, 1.0f, 2048.0f);
        changed |= colorEdit("Tint##sprite", s.color);
        changed |= ImGui::DragInt("Layer##sprite", &s.layer);
        changed |= ImGui::Checkbox("Fixed on screen (HUD)", &s.screen);
    }
    if (component(e, "SpriteAnimation", entity.animation)) {
        SpriteAnimation& a = *entity.animation;
        changed |= ImGui::DragInt("Columns", &a.columns, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragInt("Rows", &a.rows, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Frames/s", &a.fps, 0.25f, 0.0f, 60.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        static const char* const clips[] = {"Idle", "Run", "Jump", "Fall"};
        for (int i = 0; i < 4; i++) changed |= ImGui::DragInt2(clips[i], a.clips[i].data(), 0.1f, 0, 4095, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextDisabled("Each clip: first frame, frame count. 0 frames uses Idle.");
    }
    if (component(e, "Tilemap", entity.tilemap)) changed |= tilemap(e, *entity.tilemap);
    if (component(e, "Player", entity.player)) {
        Player& p = *entity.player;
        changed |= ImGui::DragFloat2("Half size", p.halfSize.data(), 0.5f, 1.0f, 128.0f);
        changed |= ImGui::DragFloat("Move speed", &p.moveSpeed, 2.0f, 0.0f, 2000.0f);
        changed |= ImGui::Checkbox("Top down (no gravity)", &p.topDown);
        ImGui::BeginDisabled(p.topDown);
        changed |= ImGui::DragFloat("Jump speed", &p.jumpSpeed, 2.0f, 0.0f, 3000.0f);
        changed |= ImGui::DragFloat("Gravity", &p.gravity, 5.0f, 0.0f, 10000.0f);
        changed |= ImGui::DragFloat("Fall limit", &p.maxFall, 5.0f, 1.0f, 3000.0f);
        if (p.gravity > 0) ImGui::TextDisabled("Full jump: %.0f px", p.jumpSpeed * p.jumpSpeed / (2 * p.gravity));
        ImGui::EndDisabled();
        changed |= assetCombo(e, "Jump sound", AssetType::Sound, p.jumpSound);
        changed |= assetCombo(e, "Hurt sound", AssetType::Sound, p.hurtSound);
    }
    if (component(e, "Trigger", entity.trigger)) {
        Trigger& t = *entity.trigger;
        static const char* const kinds[] = {"Collectible", "Hazard", "Level exit"};
        int kind = static_cast<int>(t.kind) - 1;
        if (ImGui::Combo("Kind", &kind, kinds, 3)) {
            t.kind = static_cast<TriggerKind>(kind + 1);
            changed = true;
        }
        changed |= ImGui::DragFloat2("Half size##trigger", t.halfSize.data(), 0.5f, 1.0f, 512.0f);
        changed |= assetCombo(e, "Sound", AssetType::Sound, t.sound);
        if (t.kind == TriggerKind::Goal) changed |= sceneCombo(e, "Next scene", t.scene);
    }
    if (component(e, "Mover", entity.mover)) {
        changed |= ImGui::DragFloat2("Travel (px)", entity.mover->offset.data(), 1.0f);
        changed |= ImGui::DragFloat("Period (s)", &entity.mover->period, 0.05f, 0.1f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (component(e, "Text", entity.text)) {
        Text& t = *entity.text;
        if (ImGui::InputText("Text##value", &t.text)) {
            if (t.text.size() >= P2E_TEXT_CAPACITY) t.text.resize(P2E_TEXT_CAPACITY - 1);
            changed = true;
        }
        ImGui::TextDisabled("{c} collected, {t} total");
        changed |= ImGui::DragFloat("Glyph size", &t.size, 0.5f, 4.0f, 128.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        changed |= colorEdit("Color##text", t.color);
        changed |= ImGui::DragInt("Layer##text", &t.layer);
        changed |= ImGui::Checkbox("Moves with the world", &t.world);
    }
    if (component(e, "CameraFollow", entity.cameraFollow)) ImGui::TextDisabled("The 2D camera follows this entity.");
    if (component(e, "Spin", entity.spin)) changed |= ImGui::DragFloat3("Degrees/s", entity.spin->degreesPerSecond.data(), 1.0f);
    return changed;
}

} // namespace

bool assetCombo(Editor& e, const char* label, AssetType type, Id& value)
{
    const Asset* current = e.doc.project.findAsset(value);
    const std::string preview = current ? current->name : value ? "Missing: " + idToString(value) : "None";
    bool changed = false;
    if (ImGui::BeginCombo(label, preview.c_str())) {
        if (type != AssetType::Mesh && ImGui::Selectable("None", value == 0)) {
            value = 0;
            changed = true;
        }
        for (const auto& a : e.doc.project.assets) {
            if (a.type != type) continue;
            ImGui::PushID(static_cast<int>(a.id));
            if (ImGui::Selectable(a.name.c_str(), a.id == value)) {
                value = a.id;
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

void drawInspector(Editor& e)
{
    ImGui::Begin("Inspector");
    Entity* entity = e.doc.scene.find(e.selected);
    bool changed = false;
    ImGui::PushItemWidth(-ImGui::GetFontSize() * 7);
    if (!entity) {
        ImGui::SeparatorText("Scene");
        ImGui::TextDisabled("%s", e.doc.scenePath.c_str());
        changed |= ImGui::InputText("Name", &e.doc.scene.name);
        changed |= colorEdit("Clear color", e.doc.scene.clearColor);
        changed |= assetCombo(e, "Music", AssetType::Sound, e.doc.scene.music);
        if (e.doc.scenePath == e.doc.project.startupScene) {
            ImGui::TextDisabled("This is the startup scene.");
        } else if (ImGui::Button("Make this the startup scene")) {
            try {
                e.doc.makeStartupScene();
            } catch (const std::exception& error) {
                e.log(error.what());
            }
        }
    } else {
        changed |= ImGui::InputText("Name", &entity->name);
        changed |= ImGui::Checkbox("Enabled", &entity->enabled);
        changed |= entityComponents(e, *entity);

        ImGui::Separator();
        if (ImGui::Button("Add component")) ImGui::OpenPopup("component");
        if (ImGui::BeginPopup("component")) {
            const auto item = [&](const char* name, auto& slot) {
                if (ImGui::MenuItem(name, nullptr, false, !slot)) {
                    slot.emplace();
                    changed = true;
                }
            };
            item("Transform3D", entity->transform3d);
            item("Transform2D", entity->transform2d);
            item("Camera", entity->camera);
            item("MeshRenderer", entity->mesh);
            item("SpriteRenderer", entity->sprite);
            item("SpriteAnimation", entity->animation);
            item("Tilemap", entity->tilemap);
            item("Player", entity->player);
            item("Trigger", entity->trigger);
            item("Mover", entity->mover);
            item("Text", entity->text);
            item("CameraFollow", entity->cameraFollow);
            item("Spin", entity->spin);
            ImGui::EndPopup();
        }
    }
    ImGui::PopItemWidth();
    if (changed) e.doc.touch();
    ImGui::End();
}

} // namespace p2e
