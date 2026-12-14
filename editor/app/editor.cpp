#include "editor.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

namespace fs = std::filesystem;

namespace p2e {
namespace {

std::string utf8(const fs::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

void SDLCALL dialogCallback(void* userdata, const char* const* files, int)
{
    auto* request = static_cast<std::pair<Editor*, DialogKind>*>(userdata);
    if (files && files[0]) {
        std::lock_guard lock(request->first->dialogMutex);
        request->first->dialogResults.emplace_back(request->second, files[0]);
    }
    delete request;
}

void showDialog(Editor& e, DialogKind kind)
{
    auto* request = new std::pair<Editor*, DialogKind>(&e, kind);
    if (kind == DialogKind::NewProjectFolder) {
        SDL_ShowOpenFolderDialog(dialogCallback, request, e.window, nullptr, false);
    } else if (kind == DialogKind::OpenProject) {
        static const SDL_DialogFileFilter filters[] = {{"Project", "p2proj"}};
        SDL_ShowOpenFileDialog(dialogCallback, request, e.window, filters, 1, nullptr, false);
    } else if (kind == DialogKind::Pcsx2) {
        SDL_ShowOpenFileDialog(dialogCallback, request, e.window, nullptr, 0, nullptr, false);
    } else {
        static const SDL_DialogFileFilter filters[] = {{"Images and meshes", "png;bmp;tga;jpg;jpeg;obj"}};
        SDL_ShowOpenFileDialog(dialogCallback, request, e.window, filters, 1, nullptr, false);
    }
}

void deleteSelected(Editor& e)
{
    if (!e.selected) return;
    e.doc.remove(e.selected);
    e.selected = 0;
}

void duplicateSelected(Editor& e)
{
    if (e.selected) e.selected = e.doc.duplicate(e.selected);
}

void shortcuts(Editor& e)
{
    if (!e.open || ImGui::GetIO().WantTextInput) return;
    const auto pressed = [](ImGuiKeyChord chord) { return ImGui::IsKeyChordPressed(chord); };
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_S)) e.save();
    if (pressed(ImGuiKey_F5)) e.buildAndRun();
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Z)) e.doc.undo();
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Y) || pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) e.doc.redo();
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_D)) duplicateSelected(e);
    if (pressed(ImGuiKey_Delete)) deleteSelected(e);
    if (pressed(ImGuiKey_W)) e.gizmo = 0;
    if (pressed(ImGuiKey_E)) e.gizmo = 1;
    if (pressed(ImGuiKey_R)) e.gizmo = 2;
}

void addMenu(Editor& e, Id parent)
{
    if (ImGui::MenuItem("Empty")) e.selected = e.doc.add(NewEntity::Empty, parent);
    if (ImGui::MenuItem("Cube")) e.selected = e.doc.add(NewEntity::Cube, parent);
    if (ImGui::MenuItem("Sprite")) e.selected = e.doc.add(NewEntity::Sprite, parent);
    if (ImGui::MenuItem("Camera")) e.selected = e.doc.add(NewEntity::Camera, parent);
}

void menuBar(Editor& e)
{
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Close project", nullptr, false, e.open)) {
            e.doc.commit();
            e.doc.autosave();
            e.open = false;
        }
        if (ImGui::MenuItem("Save", "Ctrl+S", false, e.open)) e.save();
        if (ImGui::MenuItem("Import asset...", nullptr, false, e.open)) showDialog(e, DialogKind::ImportAsset);
        ImGui::Separator();
        if (ImGui::MenuItem("Quit")) e.requestQuit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit", e.open)) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, e.doc.canUndo())) e.doc.undo();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, e.doc.canRedo())) e.doc.redo();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, e.selected != 0)) duplicateSelected(e);
        if (ImGui::MenuItem("Delete", "Del", false, e.selected != 0)) deleteSelected(e);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Scene", e.open)) {
        addMenu(e, 0);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Build", e.open)) {
        if (ImGui::MenuItem("Build and Run in PCSX2", "F5", false, !e.build.busy())) e.buildAndRun();
        if (ImGui::MenuItem("Cancel build", nullptr, false, e.build.busy())) e.build.cancel([&e](const std::string& l) { e.log(l); });
        if (ImGui::MenuItem("Export cooked data (GAME.PAK)")) e.exportPak();
        ImGui::Separator();
        if (ImGui::MenuItem("Set PCSX2 executable...")) showDialog(e, DialogKind::Pcsx2);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Dark theme")) ImGui::StyleColorsDark();
        if (ImGui::MenuItem("Light theme")) ImGui::StyleColorsLight();
        ImGui::EndMenu();
    }
    if (e.open) {
        ImGui::Separator();
        if (ImGui::MenuItem(e.playing ? "Stop" : "Play")) {
            e.playing = !e.playing;
            e.accumulator = 0;
            if (!e.playing) e.cookedRevision = 0; // rebuild to the authored state
            else e.gameView = true;
        }
        ImGui::BeginDisabled(e.build.busy());
        if (ImGui::MenuItem(e.build.busy() ? "Building..." : "Build and Run")) e.buildAndRun();
        ImGui::EndDisabled();
        ImGui::Separator();
        ImGui::TextUnformatted(e.doc.project.name.c_str());
        if (e.doc.dirty()) ImGui::TextUnformatted("(unsaved)");
    }
    ImGui::EndMainMenuBar();
}

void projectManager(Editor& e)
{
    static std::string name = "My Game", folder;
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 36, 0), ImGuiCond_Appearing);
    ImGui::Begin("Projects", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse);
    ImGui::SeparatorText("New project");
    ImGui::InputText("Name", &name);
    ImGui::InputText("Folder", &folder);
    ImGui::SameLine();
    if (ImGui::Button("Browse...")) showDialog(e, DialogKind::NewProjectFolder);
    {
        std::lock_guard lock(e.dialogMutex);
        for (auto it = e.dialogResults.begin(); it != e.dialogResults.end();) {
            if (it->first == DialogKind::NewProjectFolder) {
                folder = it->second;
                it = e.dialogResults.erase(it);
            } else {
                ++it;
            }
        }
    }
    ImGui::BeginDisabled(name.empty() || folder.empty());
    if (ImGui::Button("Create")) e.newProject(fromUtf8(folder), name);
    ImGui::EndDisabled();
    ImGui::SeparatorText("Open");
    if (ImGui::Button("Open project file...")) showDialog(e, DialogKind::OpenProject);
    for (std::size_t i = 0; i < e.recent.size(); i++) {
        const std::string label = utf8(e.recent[i]);
        if (ImGui::Selectable(label.c_str())) {
            e.openProject(fs::path(e.recent[i]));
            break;
        }
    }
    if (!e.console.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", e.console.back().c_str());
    }
    ImGui::End();
}

bool matches(const std::string& name, const std::string& filter)
{
    return std::search(name.begin(), name.end(), filter.begin(), filter.end(),
                       [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != name.end();
}

void hierarchy(Editor& e)
{
    ImGui::Begin("Hierarchy");
    static std::string filter;
    if (ImGui::Button("Add")) ImGui::OpenPopup("add");
    if (ImGui::BeginPopup("add")) {
        addMenu(e, 0);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "Search", &filter);

    // Structural edits are applied after the tree is drawn.
    std::function<void()> pending;
    const auto row = [&](const Entity& entity, ImGuiTreeNodeFlags flags) {
        const Id id = entity.id;
        if (e.selected == id) flags |= ImGuiTreeNodeFlags_Selected;
        ImGui::PushID(static_cast<int>(id));
        ImGui::PushID(static_cast<int>(id >> 32));
        if (!entity.enabled) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        const bool isOpen = ImGui::TreeNodeEx("node", flags, "%s", entity.name.c_str());
        if (!entity.enabled) ImGui::PopStyleColor();
        if (ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) e.selected = id;
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("entity", &id, sizeof id);
            ImGui::TextUnformatted(entity.name.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("entity")) {
                const Id moved = *static_cast<const Id*>(p->Data);
                pending = [&e, moved, id] {
                    if (!e.doc.reparent(moved, id)) e.log("Cannot parent an entity under itself.");
                };
            }
            ImGui::EndDragDropTarget();
        }
        if (ImGui::BeginPopupContextItem("context")) {
            if (ImGui::BeginMenu("Add child")) {
                addMenu(e, id);
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Duplicate")) pending = [&e] { duplicateSelected(e); };
            if (ImGui::MenuItem("Delete")) pending = [&e] { deleteSelected(e); };
            ImGui::EndPopup();
        }
        ImGui::PopID();
        ImGui::PopID();
        return isOpen;
    };

    const std::vector<Entity> entities = e.doc.scene.entities; // stable while drawing
    std::function<void(Id, int)> tree = [&](Id parent, int depth) {
        for (const auto& entity : entities) {
            if (entity.parent != parent || depth > 64) continue;
            const bool leaf = std::none_of(entities.begin(), entities.end(), [&](const Entity& c) { return c.parent == entity.id; });
            const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow |
                                             ImGuiTreeNodeFlags_SpanAvailWidth | (leaf ? ImGuiTreeNodeFlags_Leaf : 0);
            ImGui::PushID(static_cast<int>(entity.id));
            if (row(entity, flags)) {
                tree(entity.id, depth + 1);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    };
    if (filter.empty()) {
        tree(0, 0);
    } else {
        for (const auto& entity : entities)
            if (matches(entity.name, filter) &&
                row(entity, ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
            }
    }
    // Dropping on empty space makes the entity a root.
    ImGui::Dummy(ImVec2(-1, ImGui::GetFrameHeight() * 2));
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("entity")) {
            const Id moved = *static_cast<const Id*>(p->Data);
            pending = [&e, moved] { e.doc.reparent(moved, 0); };
        }
        ImGui::EndDragDropTarget();
    }
    if (pending) pending();
    ImGui::End();
}

bool assetCombo(Editor& e, const char* label, AssetType type, Id& value)
{
    const Asset* current = e.doc.project.findAsset(value);
    const std::string preview = current ? current->name : value ? "Missing: " + idToString(value) : "None";
    bool changed = false;
    if (ImGui::BeginCombo(label, preview.c_str())) {
        if (type == AssetType::Texture && ImGui::Selectable("None", value == 0)) {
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

void inspector(Editor& e)
{
    ImGui::Begin("Inspector");
    Entity* entity = e.doc.scene.find(e.selected);
    bool changed = false;
    if (!entity) {
        ImGui::SeparatorText("Scene");
        changed |= ImGui::InputText("Name", &e.doc.scene.name);
        changed |= colorEdit("Clear color", e.doc.scene.clearColor);
        if (changed) e.doc.touch();
        ImGui::End();
        return;
    }
    ImGui::PushItemWidth(-ImGui::GetFontSize() * 7);
    changed |= ImGui::InputText("Name", &entity->name);
    changed |= ImGui::Checkbox("Enabled", &entity->enabled);

    if (component(e, "Transform3D", entity->transform3d)) {
        Transform3D& t = *entity->transform3d;
        changed |= ImGui::DragFloat3("Position", t.position.data(), 0.05f);
        changed |= ImGui::DragFloat3("Rotation", t.rotation.data(), 1.0f);
        changed |= ImGui::DragFloat3("Scale", t.scale.data(), 0.02f);
    }
    if (component(e, "Transform2D", entity->transform2d)) {
        Transform2D& t = *entity->transform2d;
        changed |= ImGui::DragFloat2("Position##2d", t.position.data(), 1.0f);
        changed |= ImGui::DragFloat("Rotation##2d", &t.rotation, 1.0f);
        changed |= ImGui::DragFloat2("Scale##2d", t.scale.data(), 0.02f);
    }
    if (component(e, "Camera", entity->camera)) {
        Camera& c = *entity->camera;
        changed |= ImGui::SliderFloat("Field of view", &c.fovY, 20, 120, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Near", &c.nearZ, 0.01f, 0.01f, 10, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Far", &c.farZ, 1, 11, 10000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (component(e, "MeshRenderer", entity->mesh)) {
        MeshRenderer& m = *entity->mesh;
        changed |= assetCombo(e, "Mesh", AssetType::Mesh, m.mesh);
        changed |= assetCombo(e, "Texture##mesh", AssetType::Texture, m.texture);
        changed |= colorEdit("Tint##mesh", m.color);
    }
    if (component(e, "SpriteRenderer", entity->sprite)) {
        SpriteRenderer& s = *entity->sprite;
        changed |= assetCombo(e, "Texture##sprite", AssetType::Texture, s.texture);
        changed |= ImGui::DragFloat2("Size (px)", s.size.data(), 1.0f, 1.0f, 2048.0f);
        changed |= colorEdit("Tint##sprite", s.color);
        changed |= ImGui::DragInt("Layer", &s.layer);
    }
    if (component(e, "Spin", entity->spin)) changed |= ImGui::DragFloat3("Degrees/s", entity->spin->degreesPerSecond.data(), 1.0f);
    ImGui::PopItemWidth();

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
        item("Spin", entity->spin);
        ImGui::EndPopup();
    }
    if (changed) e.doc.touch();
    ImGui::End();
}

void assets(Editor& e)
{
    ImGui::Begin("Assets");
    static std::string filter;
    if (ImGui::Button("Import...")) showDialog(e, DialogKind::ImportAsset);
    ImGui::SameLine();
    if (ImGui::Button("Reimport all")) {
        e.doc.project.scanAssets();
        e.cache.clear();
        e.renderer.clearCache();
        e.doc.bumpRevision();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "Search (or drop files on the window)", &filter);
    if (ImGui::BeginTable("assets", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6);
        ImGui::TableHeadersRow();
        for (const auto& a : e.doc.project.assets) {
            if (!matches(a.name, filter)) continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID(static_cast<int>(a.id));
            if (ImGui::Selectable(a.name.c_str(), false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick) &&
                ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                Entity* entity = e.doc.scene.find(e.selected);
                if (entity && a.type == AssetType::Mesh && entity->mesh) entity->mesh->mesh = a.id;
                else if (entity && a.type == AssetType::Texture && entity->mesh) entity->mesh->texture = a.id;
                else if (entity && a.type == AssetType::Texture && entity->sprite) entity->sprite->texture = a.id;
                else e.log("Select an entity that can use this asset, then double-click it.");
                e.doc.touch();
            }
            ImGui::PopID();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(a.type == AssetType::Mesh ? "Mesh" : "Texture");
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

void consolePanel(Editor& e)
{
    ImGui::Begin("Console");
    if (ImGui::SmallButton("Clear")) e.console.clear();
    ImGui::BeginChild("lines");
    for (const auto& line : e.console) ImGui::TextWrapped("%s", line.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::End();
}

void budget(Editor& e)
{
    ImGui::Begin("PS2 Budget");
    ImGui::TextDisabled("Calculated from cooked data. Nothing here is a hardware measurement.");
    const P2ePak* pak = e.preview.pak();
    if (!pak) {
        ImGui::TextUnformatted("Unavailable: the scene does not cook.");
        ImGui::End();
        return;
    }
    const std::size_t textures = e.preview.cooked().textureBytes;
    std::size_t meshes = 0, vertices = 0, triangles = 0;
    for (std::uint32_t i = 0; i < pak->header->asset_count; i++) {
        const void* blob = p2e_pak_blob(pak, i);
        if (pak->entries[i].type == P2E_ASSET_MESH) {
            meshes += pak->entries[i].size;
            vertices += static_cast<const P2eMeshHeader*>(blob)->vertex_count;
        }
    }
    const P2eWorld* world = e.preview.world();
    const auto* instances = reinterpret_cast<const P2eMeshInstance*>(reinterpret_cast<const std::uint8_t*>(world->scene) + world->scene->section[P2E_SEC_MESH].offset);
    for (std::uint32_t i = 0; i < world->scene->section[P2E_SEC_MESH].count; i++)
        if (world->visible[instances[i].entity])
            triangles += static_cast<const P2eMeshHeader*>(p2e_pak_blob(pak, instances[i].mesh))->vertex_count / 3;

    const auto bar = [](const char* label, double used, double total) {
        char text[64];
        SDL_snprintf(text, sizeof text, "%.0f / %.0f KiB", used / 1024.0, total / 1024.0);
        ImGui::TextUnformatted(label);
        ImGui::ProgressBar(static_cast<float>(used / total), ImVec2(-1, 0), text);
    };
    ImGui::SeparatorText("GS memory (4 MiB, 640x448 CT32 double buffer, Z16S)");
    bar("Frame and depth buffers", 2800.0 * 1024, 4096.0 * 1024);
    bar("Scene textures, if all resident", static_cast<double>(textures), static_cast<double>(P2E_GS_TEXTURE_BYTES));
    if (textures > P2E_GS_TEXTURE_BYTES) ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "Textures cannot all stay resident.");
    ImGui::SeparatorText("EE memory (32 MiB, shared with code and everything else)");
    bar("Cooked PAK", static_cast<double>(pak->header->total_size), static_cast<double>(P2E_MAX_PAK_BYTES));
    if (pak->header->total_size > P2E_MAX_PAK_BYTES) ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "Too large for the PS2 runtime.");
    bar("Runtime scene arena", static_cast<double>(p2e_world_memory(pak, pak->header->startup_scene)), 32.0 * 1024 * 1024);
    ImGui::SeparatorText("Geometry");
    ImGui::Text("Mesh data: %.1f KiB (%zu vertices)", meshes / 1024.0, vertices);
    ImGui::Text("Enabled mesh triangles, before culling: %zu", triangles);
    ImGui::SeparatorText("Frame time, IOP, SPU2");
    ImGui::TextUnformatted("Not measured: no runtime telemetry yet.");
    ImGui::End();
}

void buildDefaultLayout(ImGuiID dockspace)
{
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID center = dockspace;
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
    const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
    const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.30f, nullptr, &center);
    ImGuiID bottomRight = 0, bottomLeft = 0;
    ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Right, 0.35f, &bottomRight, &bottomLeft);
    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Viewport", center);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Assets", bottomLeft);
    ImGui::DockBuilderDockWindow("Console", bottomLeft);
    ImGui::DockBuilderDockWindow("PS2 Budget", bottomRight);
    ImGui::DockBuilderFinish(dockspace);
}

void popups(Editor& e)
{
    if (e.confirmQuit) ImGui::OpenPopup("Unsaved changes");
    if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Save the scene before quitting?");
        if (ImGui::Button("Save")) {
            e.save();
            e.quit = !e.doc.dirty();
            e.confirmQuit = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) {
            e.doc.discardAutosave();
            e.quit = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            e.confirmQuit = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (e.askRecover) ImGui::OpenPopup("Recover autosave");
    if (ImGui::BeginPopupModal("Recover autosave", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("An autosave from an earlier session exists. Recover it?");
        bool done = false;
        if (ImGui::Button("Recover")) {
            try {
                e.doc.recover();
            } catch (const std::exception& error) {
                e.log(error.what());
            }
            done = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) {
            e.doc.discardAutosave();
            done = true;
        }
        if (done) {
            e.askRecover = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace

std::string Preview::rebuild(const Document& doc, CookCache& cache)
{
    try {
        CookResult cooked = cook(doc.project, doc.scene, &cache);
        std::vector<Block> data((cooked.pak.size() + 15) / 16);
        std::memcpy(data.data(), cooked.pak.data(), cooked.pak.size());
        P2ePak pak{};
        P2eResult r = p2e_pak_open(&pak, data.data(), cooked.pak.size());
        if (r != P2E_OK) return std::string("Runtime rejected the cooked data: ") + p2e_result_string(r);
        std::vector<Block> arena(p2e_world_memory(&pak, pak.header->startup_scene) / 16 + 1);
        P2eWorld world{};
        r = p2e_world_init(&world, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16);
        if (r != P2E_OK) return std::string("Runtime could not load the scene: ") + p2e_result_string(r);
        cooked_ = std::move(cooked);
        data_ = std::move(data); // moving keeps the heap blocks that pak and world point into
        arena_ = std::move(arena);
        pak_ = pak;
        world_ = world;
        world_.pak = &pak_;
        valid_ = true;
        return {};
    } catch (const std::exception& error) {
        return error.what();
    }
}

P2eMat4 OrbitCamera::world() const
{
    const float cy = SDL_cosf(yaw), sy = SDL_sinf(yaw), cp = SDL_cosf(pitch), sp = SDL_sinf(pitch);
    P2eMat4 m{{cy, 0, -sy, 0, sy * sp, cp, cy * sp, 0, sy * cp, -sp, cy * cp, 0, 0, 0, 0, 1}};
    for (int i = 0; i < 3; i++) m.m[12 + i] = target[i] + m.m[8 + i] * distance;
    return m;
}

void Editor::log(const std::string& line)
{
    console.push_back(line);
    if (console.size() > 500) console.erase(console.begin());
    SDL_Log("%s", line.c_str());
}

void Editor::loadRecent()
{
    recent.clear();
    try {
        const std::string text = readFile(prefDir / "recent.txt");
        std::size_t at = 0;
        while (at < text.size()) {
            const std::size_t end = text.find('\n', at);
            const fs::path p = fromUtf8(text.substr(at, end - at));
            if (!p.empty() && fs::exists(p)) recent.push_back(p);
            if (end == std::string::npos) break;
            at = end + 1;
        }
    } catch (const std::exception&) {
    }
}

void Editor::openProject(const fs::path& file)
{
    try {
        doc.open(file);
        open = true;
        selected = 0;
        playing = false;
        cache.clear();
        renderer.clearCache();
        preview.reset();
        cookedRevision = 0;
        askRecover = doc.hasAutosave();
        const fs::path full = fs::absolute(file);
        std::erase(recent, full);
        recent.insert(recent.begin(), full);
        if (recent.size() > 8) recent.resize(8);
        std::string text;
        for (const auto& p : recent) text += utf8(p) + "\n";
        if (!prefDir.empty()) writeFileAtomic(prefDir / "recent.txt", text);
        log("Opened " + utf8(full));
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::newProject(const fs::path& folder, const std::string& name)
{
    try {
        createProject(folder, name);
        openProject(folder / "project.p2proj");
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::save()
{
    try {
        doc.save();
        log("Saved.");
    } catch (const std::exception& error) {
        log(std::string("Save failed: ") + error.what());
    }
}

void Editor::importAsset(const fs::path& file)
{
    if (!open) return;
    try {
        doc.project.importAsset(file);
        doc.bumpRevision();
        log("Imported " + utf8(file.filename()));
    } catch (const std::exception& error) {
        log(std::string("Import failed: ") + error.what());
    }
}

void Editor::exportPak()
{
    try {
        const CookResult r = cook(doc.project, doc.scene);
        for (const auto& b : r.blockers) log("error: " + b);
        if (!r.blockers.empty()) throw std::runtime_error("The scene exceeds PS2 limits.");
        const fs::path dir = doc.project.root / ".build" / "export";
        fs::create_directories(dir);
        writeFileAtomic(dir / "GAME.PAK", std::string(r.pak.begin(), r.pak.end()));
        for (const auto& w : r.warnings) log("warning: " + w);
        log("Wrote " + utf8(dir / "GAME.PAK") + " (" + std::to_string(r.pak.size()) + " bytes)");
    } catch (const std::exception& error) {
        log(std::string("Export failed: ") + error.what());
    }
}

fs::path Editor::pcsx2Setting() const
{
    if (prefDir.empty()) return {};
    try {
        return fromUtf8(readFile(prefDir / "pcsx2.txt"));
    } catch (const std::exception&) {
        return {};
    }
}

void Editor::buildAndRun()
{
    if (build.busy()) return;
    const auto report = [this](const std::string& line) { log(line); };
    try {
        save(); // the build must match what is on disk
        if (doc.dirty()) return;
        build.start(doc.project, doc.scene, BuildManager::findPcsx2(pcsx2Setting()), report);
    } catch (const std::exception& error) {
        log(std::string("Build failed: ") + error.what());
    }
}

void Editor::requestQuit()
{
    if (open && doc.dirty()) confirmQuit = true;
    else quit = true;
}

void Editor::frame(float dt)
{
    std::vector<std::pair<DialogKind, std::string>> results;
    {
        std::lock_guard lock(dialogMutex);
        std::erase_if(dialogResults, [&](const auto& r) {
            if (r.first == DialogKind::NewProjectFolder) return false; // consumed by the project manager
            results.push_back(r);
            return true;
        });
    }
    for (const auto& [kind, path] : results) {
        if (kind == DialogKind::OpenProject) openProject(fromUtf8(path));
        if (kind == DialogKind::ImportAsset) importAsset(fromUtf8(path));
        if (kind == DialogKind::Pcsx2 && !prefDir.empty()) {
            try {
                writeFileAtomic(prefDir / "pcsx2.txt", path);
                log("PCSX2 set to " + path);
            } catch (const std::exception& error) {
                log(error.what());
            }
        }
    }
    build.poll([this](const std::string& line) { log(line); });
    {
    }

    menuBar(*this);
    if (!open) {
        projectManager(*this);
        return;
    }
    shortcuts(*this);

    const ImGuiID dockspace = ImGui::GetID("dock");
    if (!ImGui::DockBuilderGetNode(dockspace)) buildDefaultLayout(dockspace);
    ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());

    hierarchy(*this);
    inspector(*this);
    assets(*this);
    consolePanel(*this);

    // Recook before drawing, so the viewport and budget reflect this frame's edits.
    if (cookedRevision != doc.revision()) {
        cookedRevision = doc.revision();
        static std::string lastError;
        const std::string error = preview.rebuild(doc, cache);
        if (!error.empty() && error != lastError) log(error);
        if (error.empty()) {
            const auto logOnce = [&](const std::string& line) {
                if (std::find(console.begin(), console.end(), line) == console.end()) log(line);
            };
            for (const auto& w : preview.cooked().warnings) logOnce("warning: " + w);
            for (const auto& b : preview.cooked().blockers) logOnce("error: " + b);
        }
        lastError = error;
    }
    drawViewport(*this, dt);
    budget(*this);
    popups(*this);

    if (!ImGui::IsAnyItemActive()) doc.commit();
}

} // namespace p2e
