// Scene and entity properties, including the tile palette.
#include <algorithm>

#include <imgui.h>
#include <imgui_internal.h>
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

template <class E> bool enumCombo(const char* label, E& value, const char* const* names, int count)
{
    int index = static_cast<int>(value);
    if (!ImGui::Combo(label, &index, names, count)) return false;
    value = static_cast<E>(index);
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

// A choice among this scene's entities that pass `want`.
bool entityCombo(Editor& e, const char* label, const char* none, Id& value)
{
    const Entity* current = e.doc.scene.find(value);
    bool changed = false;
    if (ImGui::BeginCombo(label, current ? current->name.c_str() : none)) {
        if (ImGui::Selectable(none, value == 0)) {
            value = 0;
            changed = true;
        }
        for (const auto& other : e.doc.scene.entities) {
            ImGui::PushID(static_cast<int>(other.id));
            if (ImGui::Selectable(other.name.c_str(), other.id == value)) {
                value = other.id;
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool script(Editor& e, Script& s)
{
    bool changed = ImGui::InputText("Behaviour", &s.behaviour);
    if (e.scripts.count()) {
        if (ImGui::BeginCombo("Registered", e.scripts.has(s.behaviour) ? s.behaviour.c_str() : "(choose)")) {
            for (std::uint32_t i = 0; i < e.scripts.count(); i++) {
                const char* name = e.scripts.behaviours()[i].name;
                if (ImGui::Selectable(name, s.behaviour == name)) {
                    s.behaviour = name;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        if (!s.behaviour.empty() && !e.scripts.has(s.behaviour)) ImGui::TextDisabled("No script registers this name.");
    } else if (ImGui::Button(e.scripts.building() ? "Compiling..." : "Compile scripts") && !e.scripts.building()) {
        e.scripts.ready(e.doc.project, [&e](const std::string& line) { e.log(line); });
    }
    changed |= ImGui::DragFloat4("Parameters", s.params.data(), 0.1f);

    // One reference at most: choosing one clears the others.
    if (entityCombo(e, "Entity##ref", "None", s.target)) {
        if (s.target) s.scene.clear(), s.sound = 0;
        changed = true;
    }
    if (ImGui::BeginCombo("Scene##ref", s.scene.empty() ? "None" : s.scene.c_str())) {
        if (ImGui::Selectable("None", s.scene.empty())) s.scene.clear(), changed = true;
        for (const auto& path : e.doc.project.sceneFiles()) {
            if (ImGui::Selectable(path.c_str(), path == s.scene)) {
                s.scene = path;
                s.target = 0;
                s.sound = 0;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    if (assetCombo(e, "Sound##ref", AssetType::Sound, s.sound)) {
        if (s.sound) s.target = 0, s.scene.clear();
        changed = true;
    }
    return changed;
}

// Times in clips at which the entity's scripts are sent an event.
bool skinEvents(Editor& e, Entity& entity)
{
    Skin& k = *entity.skin;
    static const Editor::SkinInfo none;
    const Editor::SkinInfo& info = entity.mesh ? e.skinInfo(entity.mesh->mesh) : none;
    const std::string first = info.clips.empty() ? std::string() : info.clips.front();
    const auto lengthOf = [&](const std::string& clip) {
        const std::string& name = clip.empty() ? first : clip;
        for (std::size_t i = 0; i < info.clips.size() && i < info.lengths.size(); i++)
            if (info.clips[i] == name) return info.lengths[i];
        return -1.0f; // not a clip of this mesh
    };
    bool changed = false;
    std::size_t remove = k.events.size();
    ImGui::SeparatorText("Events");
    for (std::size_t i = 0; i < k.events.size(); i++) {
        SkinEvent& event = k.events[i];
        ImGui::PushID(static_cast<int>(i));
        char name[32]{}; // a name is at most 31 bytes
        event.name.copy(name, sizeof name - 1);
        if (ImGui::InputText("Event", name, sizeof name)) {
            event.name = name;
            changed = true;
        }
        const std::string& shown = event.clip.empty() ? first : event.clip;
        if (ImGui::BeginCombo("In clip", shown.c_str())) {
            for (std::size_t c = 0; c < info.clips.size(); c++) {
                ImGui::PushID(static_cast<int>(c));
                if (ImGui::Selectable(info.clips[c].c_str(), info.clips[c] == shown)) {
                    event.clip = info.clips[c];
                    event.time = std::min(event.time, lengthOf(event.clip));
                    changed = true;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        const float length = lengthOf(event.clip);
        if (length >= 0)
            changed |= ImGui::DragFloat("At (s)", &event.time, 0.01f, 0.0f, length, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        else
            ImGui::TextDisabled("This mesh has no such clip.");
        if (ImGui::SmallButton("Remove event")) remove = i;
        ImGui::PopID();
    }
    if (remove < k.events.size()) {
        k.events.erase(k.events.begin() + static_cast<std::ptrdiff_t>(remove));
        ImGui::ClearActiveID();
        changed = true;
    }
    ImGui::BeginDisabled(k.events.size() >= P2E_MAX_SKIN_EVENTS || info.clips.empty());
    if (ImGui::Button("Add event")) {
        k.events.push_back({k.clip.empty() ? first : k.clip, 0.0f, "event"});
        changed = true;
    }
    ImGui::EndDisabled();
    return changed;
}

// The joint of the parent's skin that a child entity is carried by.
bool socket(Editor& e, Entity& entity)
{
    const Entity* parent = entity.parent ? e.doc.scene.find(entity.parent) : nullptr;
    const bool skinned = parent && parent->skin && parent->mesh;
    if (!skinned && entity.joint.empty()) return false;
    bool changed = false;
    if (ImGui::BeginCombo("Attach to joint", entity.joint.empty() ? "None" : entity.joint.c_str())) {
        if (ImGui::Selectable("None", entity.joint.empty())) {
            entity.joint.clear();
            changed = true;
        }
        if (skinned) {
            const std::vector<std::string>& joints = e.skinInfo(parent->mesh->mesh).joints;
            for (std::size_t i = 0; i < joints.size(); i++) {
                ImGui::PushID(static_cast<int>(i));
                // A name two joints share does not choose one.
                const bool shared = std::count(joints.begin(), joints.end(), joints[i]) > 1;
                if (ImGui::Selectable(joints[i].c_str(), joints[i] == entity.joint,
                                      shared ? ImGuiSelectableFlags_Disabled : ImGuiSelectableFlags_None)) {
                    entity.joint = joints[i];
                    changed = true;
                }
                ImGui::PopID();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The entity follows the joint as the parent's clips play; its transform is\n"
                          "relative to the joint. Stopped views show the bind pose.");
    if (!skinned) ImGui::TextDisabled("Its parent has no Skin: choose None.");
    return changed;
}

bool skin(Editor& e, Entity& entity)
{
    Skin& k = *entity.skin;
    bool changed = false;
    if (!entity.mesh) {
        ImGui::TextDisabled("Needs a MeshRenderer with a skinned mesh.");
    } else {
        const Editor::SkinInfo& info = e.skinInfo(entity.mesh->mesh);
        if (!info.problem.empty()) ImGui::TextWrapped("The mesh %s.", info.problem.c_str());
        const char* first = info.clips.empty() ? "(none)" : info.clips.front().c_str();
        if (ImGui::BeginCombo("Clip##skin", k.clip.empty() ? first : k.clip.c_str())) {
            for (std::size_t i = 0; i < info.clips.size(); i++) {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(info.clips[i].c_str(), info.clips[i] == (k.clip.empty() ? first : k.clip))) {
                    k.clip = info.clips[i];
                    changed = true;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
    }
    changed |= ImGui::Checkbox("Starts playing##skin", &k.autoplay);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Loops##skin", &k.loop);
    changed |= ImGui::DragFloat("Speed##skin", &k.speed, 0.02f, 0.0f, P2E_MAX_SKIN_SPEED, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::Checkbox("Root motion##skin", &k.rootMotion);
    ImGui::SetItemTooltip("The root joint stays over the entity. Scripts read how far it moved with\n"
                          "p2e_skin_root_motion and move the entity themselves.");
    changed |= skinEvents(e, entity);
    ImGui::TextDisabled("Shown in its bind pose until you press Play.");
    return changed;
}

bool keyframes(KeyframeAnimation& a, bool flat)
{
    bool changed = ImGui::Checkbox("Loops", &a.loop);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Starts playing", &a.autoplay);
    std::size_t remove = a.keys.size();
    for (std::size_t i = 0; i < a.keys.size(); i++) {
        Keyframe& k = a.keys[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Separator();
        ImGui::BeginDisabled(i == 0); // the first key is at time 0
        const float after = i ? a.keys[i - 1].time : 0.0f;
        const float before = i + 1 < a.keys.size() ? a.keys[i + 1].time : 3600.0f;
        changed |= ImGui::DragFloat("Time (s)", &k.time, 0.02f, after, before, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        if (flat) {
            changed |= ImGui::DragFloat2("Offset (px)", k.offset.data(), 1.0f);
            changed |= ImGui::DragFloat("Turn", &k.rotation[2], 1.0f);
            changed |= ImGui::DragFloat2("Scale##key", k.scale.data(), 0.02f);
        } else {
            changed |= ImGui::DragFloat3("Offset (m)", k.offset.data(), 0.05f);
            changed |= ImGui::DragFloat3("Turn", k.rotation.data(), 1.0f);
            changed |= ImGui::DragFloat3("Scale##key", k.scale.data(), 0.02f);
        }
        if (i && ImGui::SmallButton("Remove key")) remove = i;
        ImGui::PopID();
    }
    if (remove < a.keys.size()) {
        a.keys.erase(a.keys.begin() + static_cast<std::ptrdiff_t>(remove));
        ImGui::ClearActiveID();
        changed = true;
    }
    if (ImGui::Button("Add key")) {
        Keyframe next = a.keys.empty() ? Keyframe{} : a.keys.back();
        next.time = a.keys.empty() ? 0.0f : next.time + 1.0f;
        a.keys.push_back(next);
        changed = true;
    }
    return changed;
}

bool vehicle(Vehicle& v)
{
    static const char* const drivers[] = {"Pad", "Computer", "Script"};
    const auto clamp = ImGuiSliderFlags_AlwaysClamp;
    bool changed = enumCombo("Driver", v.driver, drivers, 3);
    ImGui::SetItemTooltip("Pad: cross accelerates, square brakes and reverses, the left stick or D-pad\n"
                          "steers, circle is the handbrake. Script: p2e_vehicle_drive.");
    changed |= ImGui::DragFloat("Top speed (m/s)", &v.topSpeed, 0.5f, 1.0f, P2E_MAX_VEHICLE_SPEED, "%.1f", clamp);
    changed |= ImGui::DragFloat("Reverse speed", &v.reverseSpeed, 0.2f, 0.0f, P2E_MAX_VEHICLE_SPEED, "%.1f", clamp);
    changed |= ImGui::DragFloat("Acceleration (m/s2)", &v.acceleration, 0.2f, 0.1f, 200.0f, "%.1f", clamp);
    changed |= ImGui::DragFloat("Braking (m/s2)", &v.braking, 0.5f, 0.1f, 200.0f, "%.1f", clamp);
    changed |= ImGui::DragFloat("Coasting drag", &v.drag, 0.1f, 0.0f, 200.0f, "%.1f", clamp);
    changed |= ImGui::DragFloat("Steering (deg/s)", &v.steering, 1.0f, 0.0f, 600.0f, "%.0f", clamp);
    changed |= ImGui::DragFloat("Left at top speed", &v.steeringAtSpeed, 0.01f, 0.0f, 1.0f, "%.2f", clamp);
    ImGui::SetItemTooltip("The share of the steering that is left at top speed.");
    changed |= ImGui::DragFloat("Grip", &v.grip, 0.1f, 0.0f, 60.0f, "%.1f", clamp);
    ImGui::SetItemTooltip("How fast sideways speed dies, per second.");
    changed |= ImGui::DragFloat("Handbrake grip", &v.handbrakeGrip, 0.1f, 0.0f, 60.0f, "%.1f", clamp);
    changed |= ImGui::DragFloat("Collision radius (m)", &v.radius, 0.02f, P2E_MIN_VEHICLE_RADIUS, P2E_MAX_VEHICLE_RADIUS, "%.2f", clamp);
    changed |= ImGui::DragFloat("Ride height (m)", &v.rideHeight, 0.01f, 0.0f, 10.0f, "%.2f", clamp);
    ImGui::SetItemTooltip("How far above the ground the entity is carried.");
    if (v.driver == Driver::Computer) changed |= ImGui::DragFloat("Skill", &v.skill, 0.01f, 0.1f, 1.0f, "%.2f", clamp);
    return changed;
}

// The number after the highest of the scene's track points.
int nextTrackNumber(const Scene& scene, Id without)
{
    int next = 0;
    for (const Entity& each : scene.entities)
        if (each.trackPoint && each.id != without) next = std::max(next, each.trackPoint->number + 1);
    return next;
}

bool entityComponents(Editor& e, Entity& entity, bool& transformChanged)
{
    bool changed = false;
    if (component(e, "Transform3D", entity.transform3d)) {
        Transform3D& t = *entity.transform3d;
        transformChanged |= ImGui::DragFloat3("Position", t.position.data(), 0.05f);
        transformChanged |= ImGui::DragFloat3("Rotation", t.rotation.data(), 1.0f);
        transformChanged |= ImGui::DragFloat3("Scale", t.scale.data(), 0.02f);
    }
    if (component(e, "Transform2D", entity.transform2d)) {
        Transform2D& t = *entity.transform2d;
        transformChanged |= ImGui::DragFloat2("Position##2d", t.position.data(), 1.0f);
        transformChanged |= ImGui::DragFloat("Rotation##2d", &t.rotation, 1.0f);
        transformChanged |= ImGui::DragFloat2("Scale##2d", t.scale.data(), 0.02f);
    }
    if (component(e, "Camera", entity.camera)) {
        Camera& c = *entity.camera;
        changed |= ImGui::SliderFloat("Field of view", &c.fovY, 20, 120, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Near", &c.nearZ, 0.01f, 0.01f, 10, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Far", &c.farZ, 1, 11, 10000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (component(e, "MeshRenderer", entity.mesh)) {
        MeshRenderer& m = *entity.mesh;
        if (Id mesh = m.mesh; assetCombo(e, "Mesh", AssetType::Mesh, mesh)) {
            e.assignMesh(entity, mesh);
            changed = true;
        }
        changed |= assetCombo(e, "Texture##mesh", AssetType::Texture, m.texture, false,
                              e.hasSeveralTextures(m.mesh) ? "None (the model's own)" : nullptr);
        changed |= colorEdit("Tint##mesh", m.color);
        static const char* const lighting[] = {"Unlit", "Lit (sun and ambient)", "Baked (static)"};
        static const char* const blend[] = {"Opaque", "Cutout", "Alpha blend", "Additive"};
        changed |= enumCombo("Lighting", m.lighting, lighting, 3);
        if (m.lighting == Lighting::Baked) {
            changed |= ImGui::DragFloat("Tiling (m)", &m.tiling, 0.05f, 0.0f, 64.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextDisabled("0 keeps the mesh UVs. Point lights reach baked meshes only.");
        }
        changed |= enumCombo("Blending", m.blend, blend, 4);
        changed |= ImGui::Checkbox("Both sides", &m.doubleSided);
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Fog", &m.fog);

        ImGui::SeparatorText("Detail by distance");
        const char* const names[] = {"Coarser mesh", "Coarsest mesh"};
        // A level follows the one before it, and starts no closer than it does.
        float previous = 0;
        for (std::size_t i = 0; i < m.lods.size() && (i == 0 || m.lods[i - 1].mesh); i++) {
            MeshRenderer::Level& level = m.lods[i];
            ImGui::PushID(static_cast<int>(i));
            if (assetCombo(e, names[i], AssetType::Mesh, level.mesh, true)) {
                changed = true;
                if (level.mesh && level.distance <= previous) level.distance = previous + 10.0f;
                // Saved levels have no gaps.
                if (!level.mesh)
                    for (std::size_t j = i + 1; j < m.lods.size(); j++) std::swap(m.lods[j - 1], m.lods[j]);
            }
            if (level.mesh) {
                changed |= ImGui::DragFloat("From (m)", &level.distance, 0.25f, previous, 10000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                if (level.distance < previous) level.distance = previous;
                previous = level.distance;
            }
            ImGui::PopID();
        }
        changed |= ImGui::DragFloat("Hide past (m)", &m.cullDistance, 0.25f, 0.0f, 10000.0f,
                                    m.cullDistance > 0 ? "%.1f" : "Never", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextDisabled("Measured camera to object.");
    }
    if (component(e, "Skin", entity.skin)) changed |= skin(e, entity);
    if (component(e, "Sector", entity.sector)) {
        Sector& s = *entity.sector;
        changed |= ImGui::DragFloat3("Half size (m)", s.half.data(), 0.1f, 0.01f, P2E_MAX_SECTOR_EXTENT, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Unload margin (m)", &s.margin, 0.1f, 0.0f, P2E_MAX_SECTOR_EXTENT, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("This entity and everything below it. Meshes and textures only it uses are in "
                           "memory while the camera is in the box, and until it leaves the box grown by the margin.");
        ImGui::PopStyleColor();
    }
    if (component(e, "PointLight", entity.light)) {
        PointLight& l = *entity.light;
        changed |= colorEdit("Color##light", l.color);
        changed |= ImGui::DragFloat("Intensity", &l.intensity, 0.02f, 0.0f, 16.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Range (m)", &l.range, 0.1f, 0.1f, 1000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (component(e, "FpsPlayer", entity.fpsPlayer)) {
        FpsPlayer& p = *entity.fpsPlayer;
        changed |= ImGui::DragFloat("Radius", &p.radius, 0.01f, 0.05f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Height", &p.height, 0.02f, p.radius * 2, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Eye height", &p.eyeHeight, 0.02f, 0.05f, p.height, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Step height", &p.stepHeight, 0.01f, 0.0f, p.height * 0.5f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Walk speed", &p.moveSpeed, 0.05f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Turn speed", &p.turnSpeed, 0.05f, 0.0f, 20.0f, "%.1f rad/s", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Jump speed##fps", &p.jumpSpeed, 0.05f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Gravity##fps", &p.gravity, 0.1f, 0.0f, 200.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Fall limit##fps", &p.maxFall, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (p.gravity > 0) ImGui::TextDisabled("Full jump: %.2f m", p.jumpSpeed * p.jumpSpeed / (2 * p.gravity));
        changed |= assetCombo(e, "Jump sound##fps", AssetType::Sound, p.jumpSound);
        changed |= assetCombo(e, "Hurt sound##fps", AssetType::Sound, p.hurtSound);
        ImGui::TextDisabled("The entity is the eye; give it a Camera.");
    }
    if (component(e, "Collider", entity.collider)) {
        Collider& c = *entity.collider;
        int shape = c.box ? 1 : 0;
        if (ImGui::Combo("Shape", &shape, "Mesh triangles\0Box\0")) {
            c.box = shape == 1;
            changed = true;
        }
        if (c.box) {
            changed |= ImGui::DragFloat3("Centre", c.center.data(), 0.02f);
            changed |= ImGui::DragFloat3("Half size##collider", c.half.data(), 0.02f, 0.0f, 1000.0f);
        }
        ImGui::TextDisabled("A collider that moves is always a box.");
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
        static const char* const kinds[] = {"Collectible", "Hazard", "Level exit", "Switch", "Script only"};
        int kind = static_cast<int>(t.kind) - 1;
        if (ImGui::Combo("Kind", &kind, kinds, 5)) {
            t.kind = static_cast<TriggerKind>(kind + 1);
            changed = true;
        }
        if (entity.transform3d) {
            float half[3] = {t.halfSize[0], t.halfSize[1], t.halfDepth};
            if (ImGui::DragFloat3("Half size##trigger3d", half, 0.02f, 0.0f, 1000.0f)) {
                t.halfSize = {half[0], half[1]};
                t.halfDepth = half[2];
                changed = true;
            }
        } else {
            changed |= ImGui::DragFloat2("Half size##trigger", t.halfSize.data(), 0.5f, 1.0f, 512.0f);
        }
        changed |= ImGui::Checkbox("Needs the use button", &t.use);
        changed |= ImGui::Checkbox("Needs every collectible", &t.needsAll);
        changed |= assetCombo(e, "Sound", AssetType::Sound, t.sound);
        if (t.kind == TriggerKind::Switch) {
            const Entity* target = e.doc.scene.find(t.target);
            if (ImGui::BeginCombo("Opens", target ? target->name.c_str() : "(choose a triggered mover)")) {
                for (const auto& other : e.doc.scene.entities) {
                    if (!other.mover || !other.mover->triggered) continue;
                    ImGui::PushID(static_cast<int>(other.id));
                    if (ImGui::Selectable(other.name.c_str(), other.id == t.target)) {
                        t.target = other.id;
                        changed = true;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        }
        if (t.kind == TriggerKind::Goal) changed |= sceneCombo(e, "Next scene", t.scene);
    }
    if (component(e, "Mover", entity.mover)) {
        if (entity.transform3d) changed |= ImGui::DragFloat3("Travel (m)", entity.mover->offset.data(), 0.05f);
        else changed |= ImGui::DragFloat2("Travel (px)", entity.mover->offset.data(), 1.0f);
        changed |= ImGui::Checkbox("Waits for a switch", &entity.mover->triggered);
        changed |= ImGui::DragFloat("Period (s)", &entity.mover->period, 0.05f, 0.1f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (component(e, "Text", entity.text)) {
        Text& t = *entity.text;
        changed |= assetCombo(e, "Font", AssetType::Font, t.font);
        if (ImGui::Checkbox("Paragraph (multi-line)", &t.multiline)) {
            if (t.multiline && t.wrapWidth <= 0.0f) t.wrapWidth = 320.0f;
            changed = true;
        }
        ImGui::SetItemTooltip("Allows multiple lines (Enter), word wrap and alignment up to 127 bytes");
        if (t.font || t.multiline) {
            changed |= ImGui::InputTextMultiline("Text##value", &t.text, ImVec2(0, 5 * ImGui::GetTextLineHeight()));
            if (t.text.size() >= P2E_TEXT_CAPACITY)
                ImGui::TextWrapped("%zu bytes. Text can use up to %u UTF-8 bytes.", t.text.size(), P2E_TEXT_CAPACITY - 1);
            changed |= ImGui::DragFloat("Wrap width", &t.wrapWidth, 1.0f, 0.0f, 65536.0f, "%.0f",
                                        ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Max line width in canvas pixels (0 wraps only on manual line breaks)");
            changed |= ImGui::Combo("Alignment", &t.alignment, "Left\0Center\0Right\0");
        } else {
            char bitmap[P2E_BITMAP_TEXT_CAPACITY]{};
            t.text.copy(bitmap, sizeof bitmap - 1);
            if (ImGui::InputText("Text##bitmap", bitmap, sizeof bitmap)) {
                t.text = bitmap;
                changed = true;
            }
        }
        ImGui::TextDisabled("{c} collected, {t} total, {v0}..{v255} vars, {ui:key} runtime UI");
        changed |= ImGui::DragFloat((t.font || t.multiline) ? "Line height" : "Glyph size", &t.size, 0.5f, 1.0f, 128.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        changed |= colorEdit("Color##text", t.color);
        changed |= ImGui::DragInt("Layer##text", &t.layer);
        changed |= ImGui::Checkbox("Moves with the world", &t.world);
    }
    if (component(e, "Particle emitter", entity.particles)) {
        ParticleEmitter& p = *entity.particles;
        const bool flat = entity.is2D();
        constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
        changed |= assetCombo(e, "Texture##particles", AssetType::Texture, p.texture);
        changed |= ImGui::SliderInt("Max particles", &p.maximum, 1, int(P2E_MAX_EMITTER_PARTICLES), "%d", clamp);
        changed |= ImGui::DragFloat("Rate (/s)", &p.rate, 0.5f, 0.0f, 12000.0f, "%.1f", clamp);
        ImGui::SetItemTooltip("0: particles come only from bursts and scripts.");
        changed |= ImGui::SliderInt("Burst at start", &p.burst, 0, p.maximum, "%d", clamp);
        p.burst = std::min(p.burst, p.maximum);
        changed |= ImGui::Checkbox("Emits at start", &p.emitting);
        changed |= ImGui::DragFloat("Lifetime (s)", &p.lifetime, 0.02f, 1.0f / 60, 600.0f, "%.2f", clamp);
        changed |= ImGui::DragFloat("Lifetime +/-", &p.lifetimeVariation, 0.01f, 0.0f, p.lifetime, "%.2f", clamp);
        const float fine = flat ? 1.0f : 0.02f;
        changed |= ImGui::DragFloat(flat ? "Speed (px/s)" : "Speed (m/s)", &p.speed, fine, 0.0f, 100000.0f, "%.2f", clamp);
        changed |= ImGui::DragFloat("Speed +/-", &p.speedVariation, fine, 0.0f, 100000.0f, "%.2f", clamp);
        changed |= ImGui::SliderFloat("Spread", &p.spread, 0.0f, 180.0f, "%.0f deg", clamp);
        ImGui::SetItemTooltip("How far from the entity's up direction particles may start; 180 is every way.");
        changed |= ImGui::DragFloat(flat ? "Gravity (px/s2)" : "Gravity (m/s2)", &p.gravity, fine, -100000.0f, 100000.0f, "%.2f",
                                    clamp);
        changed |= ImGui::DragFloat(flat ? "Start size (px)" : "Start size (m)", &p.startSize, fine, 0.0f, 100000.0f, "%.2f", clamp);
        changed |= ImGui::DragFloat(flat ? "End size (px)" : "End size (m)", &p.endSize, fine, 0.0f, 100000.0f, "%.2f", clamp);
        changed |= colorEdit("Start color", p.startColor);
        changed |= colorEdit("End color", p.endColor);
        changed |= ImGui::Checkbox("Additive", &p.additive);
        ImGui::SetItemTooltip("Adds its light, for fire and sparks; otherwise alpha blended, as smoke.");
    }
    if (component(e, "CameraFollow", entity.cameraFollow)) ImGui::TextDisabled("The 2D camera follows this entity.");
    if (component(e, "Spin", entity.spin)) changed |= ImGui::DragFloat3("Degrees/s", entity.spin->degreesPerSecond.data(), 1.0f);
    if (component(e, "Script", entity.script)) changed |= script(e, *entity.script);
    if (!entity.script && entity.savedStateVersion) {
        entity.savedStateVersion = 0;
        changed = true;
    }
    if (component(e, "Keyframes", entity.keyframes)) changed |= keyframes(*entity.keyframes, entity.is2D());
    if (component(e, "Vehicle", entity.vehicle)) changed |= vehicle(*entity.vehicle);
    if (component(e, "Track point", entity.trackPoint)) {
        TrackPoint& t = *entity.trackPoint;
        changed |= ImGui::InputInt("Number", &t.number);
        ImGui::SetItemTooltip("Its place along the lap; 0 is the start and finish line.");
        changed |= ImGui::DragFloat("Half width (m)", &t.halfWidth, 0.1f, 0.5f, 200.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (t.number) changed |= ImGui::Checkbox("Checkpoint", &t.checkpoint);
        else ImGui::TextDisabled("The start and finish line.");
    }
    if (component(e, "Chase camera", entity.chaseCamera)) {
        ChaseCamera& c = *entity.chaseCamera;
        changed |= entityCombo(e, "Follows##chase", "(choose)", c.target);
        changed |= ImGui::DragFloat("Distance (m)", &c.distance, 0.1f, 0.5f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Height (m)", &c.height, 0.05f, -10.0f, 50.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Stiffness", &c.stiffness, 0.1f, 0.5f, 60.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("How fast it catches up, per second.");
    }
    return changed;
}

} // namespace

bool assetCombo(Editor& e, const char* label, AssetType type, Id& value, bool optional, const char* none)
{
    const Asset* current = e.doc.project.findAsset(value);
    const char* empty = none ? none : type == AssetType::Font ? "Built-in bitmap" : "None";
    const std::string preview = current ? current->name : value ? "Missing: " + idToString(value) : empty;
    bool changed = false;
    if (ImGui::BeginCombo(label, preview.c_str())) {
        if ((optional || type != AssetType::Mesh) && ImGui::Selectable(empty, value == 0)) {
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
    ImGui::Begin("Inspector", &e.ui.show[kInspector]);
    const auto selectedIds = e.selectionList();
    const bool multi = selectedIds.size() > 1;
    Entity* entity = multi ? nullptr : e.doc.scene.find(e.selected);
    bool changed = false;
    bool transformChanged = false;
    ImGui::PushItemWidth(-ImGui::GetFontSize() * 7);
    // The import setting of the sound selected in Assets, above what is selected in the scene.
    if (const Asset* a = e.doc.project.findAsset(e.selectedAsset); a && a->type == AssetType::Sound && !a->path.empty()) {
        ImGui::PushID("sound_asset");
        ImGui::PushID(static_cast<int>(a->id));
        ImGui::PushID(static_cast<int>(a->id >> 32));
        ImGui::SeparatorText("Sound asset");
        ImGui::TextUnformatted(a->name.c_str());
        bool loops = a->loops;
        if (ImGui::Checkbox("Loops", &loops)) e.setSoundLoops(a->id, loops);
        ImGui::SetItemTooltip("Scripts can start it as a loop (p2e_loop_sound). It then stays in sound memory,\n"
                              "at most 256 KiB cooked, and Player and Trigger sound fields will not play it.\n"
                              "Scene music repeats either way.");
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
    }
    const Asset* model = e.doc.project.findAsset(e.selectedAsset);
    if (model && model->type == AssetType::Mesh &&
        (!entity || !entity->mesh || entity->mesh->mesh != model->id))
        e.inspectModel(model->id, nullptr);
    if (entity && entity->mesh) e.inspectModel(entity->mesh->mesh, entity);
    if (multi) {
        const auto roots = e.topLevelSelection();
        std::size_t count3d = 0, count2d = 0;
        for (const Id id : roots) {
            if (const Entity* item = e.doc.scene.find(id)) {
                if (item->transform3d) ++count3d;
                if (item->transform2d) ++count2d;
            }
        }
        ImGui::SeparatorText("Selection");
        ImGui::Text("%zu entities selected (%zu top-level)", selectedIds.size(), roots.size());
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("Use the Viewport gizmo or drag to move them together, or nudge below.");
        ImGui::PopStyleColor();

        if (count3d > 0) {
            static float offset3[3] = {0, 0, 0};
            ImGui::DragFloat3("Move 3D offset", offset3, 0.1f);
            if (ImGui::Button("Apply 3D offset")) {
                for (const Id id : roots) {
                    if (Entity* item = e.doc.scene.find(id); item && item->transform3d) {
                        for (int k = 0; k < 3; k++) item->transform3d->position[k] += offset3[k];
                    }
                }
                offset3[0] = offset3[1] = offset3[2] = 0;
                e.doc.touch();
                e.doc.commit();
            }
        }
        if (count2d > 0) {
            static float offset2[2] = {0, 0};
            ImGui::DragFloat2("Move 2D offset", offset2, 1.0f);
            if (ImGui::Button("Apply 2D offset")) {
                for (const Id id : roots) {
                    if (Entity* item = e.doc.scene.find(id); item && item->transform2d) {
                        item->transform2d->position[0] += offset2[0];
                        item->transform2d->position[1] += offset2[1];
                    }
                }
                offset2[0] = offset2[1] = 0;
                e.doc.touch();
                e.doc.commit();
            }
        }

        ImGui::Separator();
        if (ImGui::Button("Enable all")) {
            for (const Id id : selectedIds)
                if (Entity* item = e.doc.scene.find(id)) item->enabled = true;
            e.doc.touch();
            e.doc.commit();
        }
        ImGui::SameLine();
        if (ImGui::Button("Disable all")) {
            for (const Id id : selectedIds)
                if (Entity* item = e.doc.scene.find(id)) item->enabled = false;
            e.doc.touch();
            e.doc.commit();
        }
        if (ImGui::Button("Hide in Scene")) {
            for (const Id id : selectedIds) e.hiddenEntities.insert(id);
        }
        ImGui::SameLine();
        if (ImGui::Button("Show in Scene")) {
            for (const Id id : selectedIds) e.hiddenEntities.erase(id);
        }

        static std::string batchTag;
        ImGui::InputText("Batch tag", &batchTag);
        if (ImGui::Button("Apply tag to all")) {
            for (const Id id : selectedIds)
                if (Entity* item = e.doc.scene.find(id)) item->tag = batchTag;
            e.doc.touch();
            e.doc.commit();
        }

        ImGui::Separator();
        if (ImGui::Button("Group in new Empty")) {
            e.selectSingle(e.doc.groupManyInEmpty(roots));
        }
        ImGui::SameLine();
        if (ImGui::Button("Duplicate")) duplicateSelectedEntity(e);
        ImGui::SameLine();
        if (ImGui::Button("Delete")) deleteSelectedEntity(e);
    } else if (!entity) {
        ImGui::PushID("scene_props");
        ImGui::PushID(e.doc.scenePath.c_str());
        ImGui::SeparatorText("Scene");
        ImGui::TextDisabled("%s", e.doc.scenePath.c_str());
        changed |= ImGui::InputText("Name", &e.doc.scene.name);
        changed |= colorEdit("Clear color", e.doc.scene.clearColor);
        Sky& panorama = e.doc.scene.sky;
        if (panorama.texture || (e.doc.project.features & kFeature3D)) {
            changed |= assetCombo(e, "Sky", AssetType::Texture, panorama.texture, true, "None (clear color)");
            ImGui::SetItemTooltip("A panorama around the camera, in 3D: the image's width goes once around,\n"
                                  "its height from straight up to straight down.");
            if (panorama.texture) changed |= colorEdit("Tint##sky", panorama.tint);
        }
        changed |= assetCombo(e, "Music", AssetType::Sound, e.doc.scene.music);
        changed |= ImGui::DragFloat("Fade (s)", &e.doc.scene.fade, 0.02f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        const bool walked = std::any_of(e.doc.scene.entities.begin(), e.doc.scene.entities.end(),
                                        [](const Entity& each) { return each.fpsPlayer.has_value(); });
        if (walked || e.doc.scene.navigation) {
            changed |= ImGui::Checkbox("Navigation grid", &e.doc.scene.navigation);
            ImGui::SetItemTooltip("Scripts can find paths. The grid is cooked from the static collision\n"
                                  "around the player start; moving boxes are not in it.");
        }
        const bool sectored = std::any_of(e.doc.scene.entities.begin(), e.doc.scene.entities.end(),
                                          [](const Entity& each) { return each.sector.has_value(); });
        if (sectored || e.doc.scene.residentSectors != int(P2E_DEFAULT_SECTOR_SLOTS)) {
            changed |= ImGui::SliderInt("Resident sectors", &e.doc.scene.residentSectors, 1, int(P2E_MAX_SECTOR_SLOTS), "%d",
                                        ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("How many sectors are in memory at once. Each takes room for the largest one.");
        }
        const bool raced = std::any_of(e.doc.scene.entities.begin(), e.doc.scene.entities.end(),
                                       [](const Entity& each) { return each.trackPoint.has_value(); });
        if (raced || e.doc.scene.laps != 3)
            changed |= ImGui::SliderInt("Laps", &e.doc.scene.laps, 1, int(P2E_MAX_LAPS), "%d", ImGuiSliderFlags_AlwaysClamp);
        const bool three = std::any_of(e.doc.scene.entities.begin(), e.doc.scene.entities.end(), [](const Entity& each) {
            return each.mesh.has_value() || (each.particles && !each.is2D());
        });
        if (three) {
            Environment& sky = e.doc.scene.environment;
            ImGui::SeparatorText("3D light and fog");
            changed |= colorEdit("Ambient", sky.ambient);
            changed |= colorEdit("Sun", sky.sunColor);
            changed |= ImGui::DragFloat3("Sun from", sky.sunDirection.data(), 0.02f, -1.0f, 1.0f);
            changed |= colorEdit("Fog color", sky.fogColor);
            changed |= ImGui::DragFloat("Fog start", &sky.fogStart, 0.2f, 0.0f, 100000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::DragFloat("Fog end", &sky.fogEnd, 0.2f, 0.0f, 100000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            if (sky.fogEnd <= sky.fogStart) ImGui::TextDisabled("No fog: the end is not past the start.");
        }
        if (e.doc.scenePath == e.doc.project.startupScene) {
            ImGui::TextDisabled("This is the startup scene.");
        } else if (ImGui::Button("Make this the startup scene")) {
            try {
                e.doc.makeStartupScene();
            } catch (const std::exception& error) {
                e.log(error.what());
            }
        }
        if (!e.doc.project.hudScene.empty()) {
            if (e.doc.scenePath == e.doc.project.hudScene) {
                ImGui::TextDisabled("This is the project's global HUD scene.");
                if (ImGui::Button("Clear global HUD")) {
                    try {
                        e.doc.setHudScene({});
                    } catch (const std::exception& error) {
                        e.log(error.what());
                    }
                }
            } else {
                changed |= ImGui::Checkbox("Show global HUD", &e.doc.scene.showHud);
                ImGui::SetItemTooltip("Render %s over this scene across transitions", e.doc.project.hudScene.c_str());
            }
        }
        ImGui::PopID();
        ImGui::PopID();
    } else {
        // Scope every entity widget ID to the 64-bit entity ID so switching entities
        // while an InputText / DragFloat is active can never copy edit buffers across entities.
        ImGui::PushID("entity_props");
        ImGui::PushID(static_cast<int>(entity->id));
        ImGui::PushID(static_cast<int>(entity->id >> 32));
        changed |= ImGui::InputText("Name", &entity->name);
        changed |= ImGui::Checkbox("Enabled", &entity->enabled);
        changed |= ImGui::Checkbox("Saved", &entity->saved);
        if (entity->script) {
            bool saveState = entity->savedStateVersion != 0;
            if (ImGui::Checkbox("Saved state", &saveState)) {
                entity->savedStateVersion = saveState ? 1u : 0u;
                changed = true;
            }
            if (saveState) {
                int version = static_cast<int>(entity->savedStateVersion);
                if (ImGui::InputInt("State layout version", &version)) {
                    entity->savedStateVersion = static_cast<std::uint32_t>(
                        std::clamp(version, 1, static_cast<int>(P2E_ENTITY_STATE_MAX)));
                    changed = true;
                }
                ImGui::SetItemTooltip("Increment this when the behaviour changes how it uses its 64 state bytes.");
            }
        }
        changed |= ImGui::InputText("Tag", &entity->tag);
        changed |= socket(e, *entity);
        if (!entity->prefab.empty()) ImGui::TextDisabled("Instance of %s", entity->prefab.c_str());
        if (entity->prefabPart) ImGui::TextDisabled("Part of a prefab instance");
        changed |= entityComponents(e, *entity, transformChanged);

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
            item("Skin", entity->skin);
            item("SpriteRenderer", entity->sprite);
            item("SpriteAnimation", entity->animation);
            item("Tilemap", entity->tilemap);
            item("Player", entity->player);
            item("Trigger", entity->trigger);
            item("Mover", entity->mover);
            item("Text", entity->text);
            item("CameraFollow", entity->cameraFollow);
            item("Spin", entity->spin);
            if (ImGui::MenuItem("Particle emitter", nullptr, false, !entity->particles)) {
                entity->particles = entity->is2D() ? canvasEmitter() : ParticleEmitter{};
                changed = true;
            }
            item("Sector", entity->sector);
            item("PointLight", entity->light);
            item("FpsPlayer", entity->fpsPlayer);
            item("Collider", entity->collider);
            item("Script", entity->script);
            item("Vehicle", entity->vehicle);
            if (ImGui::MenuItem("Track point", nullptr, false, !entity->trackPoint)) {
                entity->trackPoint.emplace();
                entity->trackPoint->number = nextTrackNumber(e.doc.scene, entity->id);
                entity->trackPoint->checkpoint = entity->trackPoint->number % 4 == 0;
                changed = true;
            }
            if (ImGui::MenuItem("Chase camera", nullptr, false, !entity->chaseCamera)) {
                entity->chaseCamera.emplace();
                if (!entity->camera) entity->camera.emplace(); // it moves a camera
                for (const Entity& each : e.doc.scene.entities)
                    if (each.vehicle && each.id != entity->id &&
                        (!entity->chaseCamera->target || each.vehicle->driver == Driver::Pad))
                        entity->chaseCamera->target = each.id;
                changed = true;
            }
            if (ImGui::MenuItem("Keyframes", nullptr, false, !entity->keyframes)) {
                entity->keyframes.emplace();
                entity->keyframes->keys = {Keyframe{}, Keyframe{1.0f}};
                changed = true;
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
    }
    ImGui::PopItemWidth();
    if (changed) e.doc.touch();
    else if (transformChanged && entity) e.touchTransform(entity->id);
    ImGui::End();
}

} // namespace p2e
