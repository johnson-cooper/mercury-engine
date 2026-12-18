#include "editor.hpp"
#include "mesh.hpp"
#include "skin_import.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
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
    } else if (kind == DialogKind::Report) {
        static const SDL_DialogFileFilter filters[] = {{"Reports and logs", "txt;log"}};
        SDL_ShowOpenFileDialog(dialogCallback, request, e.window, filters, 1, nullptr, false);
    } else if (kind == DialogKind::ExportFolder || kind == DialogKind::ExportServer) {
        SDL_ShowOpenFolderDialog(dialogCallback, request, e.window, nullptr, false);
    } else if (kind == DialogKind::ExportIso) {
        static const SDL_DialogFileFilter filters[] = {{"ISO image", "iso"}};
        SDL_ShowSaveFileDialog(dialogCallback, request, e.window, filters, 1, nullptr);
    } else if (kind == DialogKind::Pcsx2) {
        SDL_ShowOpenFileDialog(dialogCallback, request, e.window, nullptr, 0, nullptr, false);
    } else {
        static const SDL_DialogFileFilter filters[] = {{"Images, meshes, sounds and fonts", "png;bmp;tga;jpg;jpeg;obj;gltf;glb;wav;ttf"}};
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
    if (e.playing) { // the keyboard is the pad
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) e.setPlaying(false);
        return;
    }
    const auto pressed = [](ImGuiKeyChord chord) { return ImGui::IsKeyChordPressed(chord); };
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_S)) e.save();
    if (pressed(ImGuiKey_F5)) e.buildAndRun();
    const bool undo = pressed(ImGuiMod_Ctrl | ImGuiKey_Z);
    const bool redo = pressed(ImGuiMod_Ctrl | ImGuiKey_Y) || pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z);
    if (e.gameDataFocused) { // the scene's other keys stay out of the way
        if (undo) e.doc.gameData.undo();
        if (redo) e.doc.gameData.redo();
        return;
    }
    if (undo) e.doc.undo();
    if (redo) e.doc.redo();
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_D)) duplicateSelected(e);
    if (pressed(ImGuiKey_Delete)) deleteSelected(e);
    if (e.view2D) {
        if (pressed(ImGuiKey_V)) e.tool = Tool::Select;
        if (pressed(ImGuiKey_B)) e.tool = Tool::Paint;
        if (pressed(ImGuiKey_E)) e.tool = Tool::Erase;
        if (pressed(ImGuiKey_R)) e.tool = Tool::Rect;
    } else {
        if (pressed(ImGuiKey_W)) e.gizmo = 0;
        if (pressed(ImGuiKey_E)) e.gizmo = 1;
        if (pressed(ImGuiKey_R)) e.gizmo = 2;
    }
}

// Runs a document operation, showing its message if it cannot be done.
void attempt(Editor& e, const std::function<void()>& action)
{
    try {
        action();
    } catch (const std::exception& error) {
        e.log(error.what());
    }
}

void addMenu(Editor& e, Id parent)
{
    struct Item { const char* name; NewEntity kind; };
    static constexpr Item items[] = {
        {"Empty", NewEntity::Empty},       {"Cube", NewEntity::Cube},          {"Camera", NewEntity::Camera},
        {"Sprite", NewEntity::Sprite},     {"Tilemap", NewEntity::Tilemap},    {"Player", NewEntity::Player},
        {"Collectible", NewEntity::Collectible}, {"Hazard", NewEntity::Hazard}, {"Level exit", NewEntity::Goal},
        {"Text", NewEntity::Text},
    };
    for (const auto& item : items) {
        if (item.kind == NewEntity::Sprite) ImGui::SeparatorText("2D");
        if (ImGui::MenuItem(item.name)) e.addEntity(item.kind, parent);
    }
    ImGui::Separator();
    if (ImGui::BeginMenu("Prefab")) {
        const auto files = prefabFiles(e.doc.project);
        if (files.empty()) ImGui::TextDisabled("Right-click an entity to save one.");
        for (const auto& path : files)
            if (ImGui::MenuItem(path.c_str())) attempt(e, [&] { e.selected = e.doc.addPrefab(path, parent); });
        ImGui::EndMenu();
    }
}

void sceneMenu(Editor& e, bool& askName, bool& twoD)
{
    if (ImGui::BeginMenu("Add")) {
        addMenu(e, 0);
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("New 2D scene...")) askName = twoD = true;
    if (ImGui::MenuItem("New 3D scene...")) {
        askName = true;
        twoD = false;
    }
    if (ImGui::BeginMenu("Open scene")) {
        for (const auto& path : e.doc.project.sceneFiles())
            if (ImGui::MenuItem(path.c_str(), nullptr, path == e.doc.scenePath))
                e.guarded([&e, path] { e.openScene(path); });
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Make this the startup scene", nullptr, false, e.doc.scenePath != e.doc.project.startupScene)) {
        try {
            e.doc.makeStartupScene();
        } catch (const std::exception& error) {
            e.log(error.what());
        }
    }
}

// Which optional modules the project uses. Kept with the project, so no undo.
void featuresPopup(Editor& e)
{
    if (!ImGui::BeginPopupModal("Project features", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted("Content that needs a feature you turn off will not cook.");
    ImGui::TextDisabled("Console builds leave out what you turn off.");
    ImGui::Separator();
    unsigned& features = e.doc.project.features;
    for (const FeatureInfo& f : kFeatures) {
        bool on = (features & f.bit) != 0;
        if (ImGui::Checkbox(f.title, &on)) {
            features = withFeature(features, f.bit, on);
            e.saveTargets();
        }
        ImGui::SameLine(180.0f * ImGui::GetStyle().FontScaleDpi);
        ImGui::TextDisabled("%s", f.help);
    }
    ImGui::Separator();
    if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void menuBar(Editor& e)
{
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Close project", nullptr, false, e.open)) {
            const auto close = [&e] {
                e.doc.commit();
                e.doc.autosave();
                e.doc.gameData.discard();
                e.open = false;
            };
            // The scene is kept as an autosave; game data has none, so ask.
            if (e.doc.gameData.dirty()) e.guarded(close, true);
            else close();
        }
        if (ImGui::MenuItem("Save", "Ctrl+S", false, e.open)) e.save();
        if (ImGui::MenuItem("Import asset...", nullptr, false, e.open)) showDialog(e, DialogKind::ImportAsset);
        if (ImGui::MenuItem("Game data...", nullptr, false, e.open)) e.showGameData = true;
        if (ImGui::MenuItem("Project features...", nullptr, false, e.open)) e.askFeatures = true;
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
    bool askName = false;
    static bool twoD = true;
    if (ImGui::BeginMenu("Scene", e.open)) {
        sceneMenu(e, askName, twoD);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Play", e.open)) {
        ImGui::BeginDisabled(e.networkPlaytest.running());
        ImGui::SetNextItemWidth(155 * e.scale);
        ImGui::InputTextWithHint("Bind IPv4", "Local loopback", e.networkAddress, sizeof e.networkAddress);
        for (int count = 2; count <= NetPlaytest::maxClients; ++count) {
            const std::string label = "Play with " + std::to_string(count) + " clients";
            if (ImGui::MenuItem(label.c_str())) e.startNetworkPlaytest(count);
        }
        ImGui::EndDisabled();
        if (ImGui::MenuItem("Stop network playtest", nullptr, false, e.networkPlaytest.running())) e.stopNetworkPlaytest();
        if (ImGui::MenuItem("Network playtest panel")) {
            e.showNetworkPlaytest = true;
            e.focusNetworkPlaytest = true;
        }
        if (ImGui::MenuItem("Network replication inspector")) {
            e.showReplication = true;
            e.focusReplication = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Build", e.open)) {
        if (ImGui::MenuItem("Build and Run in PCSX2", "F5", false, !e.build.busy())) e.buildAndRun();
        if (ImGui::MenuItem("Cancel build", nullptr, false, e.build.busy())) e.build.cancel([&e](const std::string& l) { e.log(l); });
        ImGui::Separator();
        if (ImGui::MenuItem("Export game folder...", nullptr, false, !e.build.busy())) e.exportDialog(false);
        if (ImGui::MenuItem("Export ISO image...", nullptr, false, !e.build.busy())) e.exportDialog(true);
        if (ImGui::MenuItem("Export cooked data (GAME.PAK)")) e.exportPak();
        ImGui::Separator();
        if (ImGui::MenuItem("Set PCSX2 executable...")) showDialog(e, DialogKind::Pcsx2);
        if (ImGui::MenuItem("Set up tools...")) openSetup(e);
        ImGui::EndMenu();
    }
    bool askLayoutName = false;
    if (ImGui::BeginMenu("View")) {
        viewMenu(e, askLayoutName);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Extensions")) {
        extensionsMenu(e);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        helpMenu(e);
        ImGui::EndMenu();
    }
    if (e.open) {
        ImGui::Separator();
        ImGui::TextDisabled("%s", e.doc.project.name.c_str());
    }
    ImGui::EndMainMenuBar();
    layoutNamePopup(e, askLayoutName);

    static std::string sceneName;
    if (askName) {
        sceneName.clear();
        ImGui::OpenPopup("New scene");
    }
    if (ImGui::BeginPopupModal("New scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", &sceneName);
        ImGui::BeginDisabled(sceneName.empty());
        if (ImGui::Button("Create")) {
            const std::string name = sceneName;
            const bool flat = twoD;
            e.guarded([&e, name, flat] { e.newScene(name, flat); });
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (e.askFeatures) ImGui::OpenPopup("Project features");
    e.askFeatures = false;
    featuresPopup(e);
}

void projectManager(Editor& e)
{
    static std::string name = "My Game", folder;
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 36, 0), ImGuiCond_Appearing);
    ImGui::Begin("Projects", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse);
    drawLogo(e, ImGui::GetFontSize() * 4);
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.6f));
    ImGui::TextUnformatted("Mercury Engine");
    ImGui::TextDisabled("Make PlayStation 2 games on your computer.");
    ImGui::EndGroup();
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
    static int kind = 1;
    ImGui::RadioButton("2D platformer (sample game)", &kind, 1); // one per line: the window is narrow
    ImGui::RadioButton("3D first-person (sample game)", &kind, 2);
    ImGui::RadioButton("Scripted 2D game (sample)", &kind, 4);
    ImGui::RadioButton("Arena shooter (sample)", &kind, 5);
    ImGui::RadioButton("Role-playing game (sample)", &kind, 6);
    ImGui::RadioButton("Racing (sample game)", &kind, 7);
    ImGui::RadioButton("Benchmark scenes (to measure)", &kind, 3);
    ImGui::RadioButton("Empty 3D scene", &kind, 0);
    ImGui::BeginDisabled(name.empty() || folder.empty());
    if (ImGui::Button("Create")) e.newProject(fromUtf8(folder), name, static_cast<ProjectTemplate>(kind));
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
    ImGui::Begin("Hierarchy", &e.ui.show[kHierarchy]);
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
    static Id prefabSource = 0;
    static std::string prefabName;
    bool askPrefab = false;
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
            ImGui::Separator();
            if (ImGui::MenuItem("Save as prefab...")) {
                prefabSource = id;
                prefabName = entity.name;
                askPrefab = true;
            }
            if (!entity.prefab.empty()) {
                if (ImGui::MenuItem("Apply to the prefab and its instances"))
                    pending = [&e, id] {
                        attempt(e, [&] { e.log("Updated " + std::to_string(e.doc.applyToPrefab(id)) + " instance(s)."); });
                    };
                if (ImGui::MenuItem("Reload instances from the prefab"))
                    pending = [&e, path = entity.prefab] {
                        attempt(e, [&] { e.log("Updated " + std::to_string(e.doc.updateFromPrefab(path)) + " instance(s)."); });
                    };
            }
            if (ImGui::MenuItem("Make a pool of 8")) pending = [&e, id] { attempt(e, [&] { e.doc.makePool(id, 7); }); };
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
    if (askPrefab) ImGui::OpenPopup("Save prefab");
    if (ImGui::BeginPopupModal("Save prefab", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", &prefabName);
        ImGui::BeginDisabled(prefabName.empty());
        if (ImGui::Button("Save")) {
            attempt(e, [&] { e.doc.makePrefab(prefabSource, prefabName); });
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
}

void assets(Editor& e)
{
    ImGui::Begin("Assets", &e.ui.show[kAssets]);
    static std::string filter;
    if (ImGui::Button("Import...")) showDialog(e, DialogKind::ImportAsset);
    ImGui::SameLine();
    if (ImGui::Button("Reimport all")) e.reimport();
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
            const bool clicked = ImGui::Selectable(a.name.c_str(), e.selectedAsset == a.id,
                                                   ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick);
            if (clicked) e.selectedAsset = a.id;
            if (e.scrollToAsset && e.selectedAsset == a.id) {
                ImGui::SetScrollHereY();
                e.scrollToAsset = false;
            }
            const bool formatted = !a.path.empty() && (a.type == AssetType::Texture || (a.type == AssetType::Mesh && e.hasSeveralTextures(a.id)));
            if (formatted && ImGui::BeginPopupContextItem("format")) {
                if (a.type == AssetType::Mesh) ImGui::TextDisabled("Format of its texture atlas");
                static const char* const names[4] = {"RGBA32 (full colour)", "Auto (lossless)", "Indexed 8-bit", "Indexed 4-bit"};
                for (int i = 0; i < 4; i++)
                    if (ImGui::MenuItem(names[i], nullptr, static_cast<int>(a.format) == i)) e.setTextureFormat(a.id, static_cast<TextureFormat>(i));
                ImGui::EndPopup();
            }
            if (clicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                Entity* entity = e.doc.scene.find(e.selected);
                if (entity && a.type == AssetType::Mesh && entity->mesh) e.assignMesh(*entity, a.id);
                else if (entity && a.type == AssetType::Texture && entity->mesh) entity->mesh->texture = a.id;
                else if (entity && a.type == AssetType::Texture && entity->sprite) entity->sprite->texture = a.id;
                else if (entity && a.type == AssetType::Texture && entity->tilemap) entity->tilemap->tileset = a.id;
                else if (entity && a.type == AssetType::Font && entity->text) entity->text->font = a.id;
                else if (!entity && a.type == AssetType::Sound) e.doc.scene.music = a.id;
                else e.log("Select an entity that can use this asset, then double-click it.");
                e.doc.touch();
            }
            ImGui::PopID();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(a.type == AssetType::Mesh ? "Mesh" : a.type == AssetType::Sound ? "Sound" : a.type == AssetType::Font ? "Font" : "Texture");
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

void consolePanel(Editor& e)
{
    ImGui::Begin("Console", &e.ui.show[kConsole]);
    if (ImGui::SmallButton("Clear")) e.console.clear();
    ImGui::BeginChild("lines");
    for (const auto& line : e.console) ImGui::TextWrapped("%s", line.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::End();
}

void popups(Editor& e)
{
    if (e.afterUnsaved) ImGui::OpenPopup("Unsaved changes");
    if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const bool data = e.unsavedLeaves && e.doc.gameData.dirty();
        ImGui::Text("Save changes to %s%s?", e.doc.scenePath.c_str(), data ? " and the game data" : "");
        const auto proceed = [&e] {
            const auto action = std::move(e.afterUnsaved);
            e.afterUnsaved = nullptr;
            ImGui::CloseCurrentPopup();
            if (action) action();
        };
        if (ImGui::Button("Save")) {
            e.save();
            if (!(e.unsavedLeaves ? e.doc.dirty() : e.doc.sceneDirty())) proceed();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) {
            e.doc.discardAutosave();
            if (e.unsavedLeaves) e.doc.gameData.discard();
            proceed();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            e.afterUnsaved = nullptr;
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
        // Unsaved game data plays like unsaved scene edits. Data with an error is
        // left out, so the scene stays on screen and editable while it is fixed.
        const auto& story = doc.gameData;
        std::optional<std::string_view> source;
        if (!story.diagnostic().empty()) source = "{}";
        else if (!story.source().empty()) source = story.source();
        CookResult cooked = cook(doc.project, doc.scene, &cache, doc.scenePath, source);
        if (!story.diagnostic().empty()) cooked.blockers.push_back(story.diagnostic());
        std::vector<Block> data((cooked.pak.size() + 15) / 16);
        std::memcpy(data.data(), cooked.pak.data(), cooked.pak.size());
        P2ePak pak{};
        P2eResult r = p2e_pak_open(&pak, data.data(), cooked.pak.size());
        if (r != P2E_OK) return std::string("Runtime rejected the cooked data: ") + p2e_result_string(r);
        std::vector<Block> arena(p2e_pak_world_memory(&pak) / 16 + 1);
        P2eWorld world{};
        r = p2e_world_init(&world, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16);
        if (r != P2E_OK) return std::string("Runtime could not load the scene: ") + p2e_result_string(r);
        cooked_ = std::move(cooked);
        data_ = std::move(data); // moving keeps the heap blocks that pak and world point into
        arena_ = std::move(arena);
        pak_ = pak;
        world_ = world;
        world_.pak = &pak_;
        p2e_world_bind(&world_, behaviours_, behaviourCount_, &game_);
        valid_ = true;
        return {};
    } catch (const std::exception& error) {
        return error.what();
    }
}

bool Preview::load(std::uint32_t entry)
{
    if (!valid_) return false;
    P2eWorld world{};
    if (p2e_world_init(&world, &pak_, entry, arena_.data(), arena_.size() * 16) != P2E_OK) return false;
    world_ = world;
    p2e_world_bind(&world_, behaviours_, behaviourCount_, &game_);
    return true;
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
    if (logFile) logFile << line << std::endl; // flushed: it must survive a crash
}

void Editor::startLog()
{
    if (prefDir.empty()) return;
    std::error_code ec;
    const bool unclean = fs::exists(prefDir / "running", ec);
    fs::rename(prefDir / "editor.log", prefDir / "editor.previous.log", ec);
    logFile.open(prefDir / "editor.log", std::ios::binary | std::ios::trunc);
    std::ofstream(prefDir / "running") << "1";
    log("Mercury Engine " MERCURY_VERSION " (" MERCURY_COMMIT ") on " + std::string(SDL_GetPlatform()));
    if (unclean)
        log("warning: the editor did not close normally last time. Its log is editor.previous.log; "
            "opening the project offers any autosave.");
}

void Editor::endLog()
{
    if (prefDir.empty()) return;
    std::error_code ec;
    fs::remove(prefDir / "running", ec);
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
        stopNetworkPlaytest();
        doc.open(file);
        open = true;
        cache.clear();
        skins.clear();
        clipPreview = {};
        severalTextures.clear();
        renderer.clearCache();
        play.reset();
        sceneChanged();
        const fs::path full = fs::absolute(file);
        std::erase(recent, full);
        recent.insert(recent.begin(), full);
        if (recent.size() > 8) recent.resize(8);
        std::string text;
        for (const auto& p : recent) text += utf8(p) + "\n";
        if (!prefDir.empty()) writeFileAtomic(prefDir / "recent.txt", text);
        log("Opened " + utf8(full));
        if (!doc.notice.empty()) log(doc.notice);
        jobs.shutdown(); // the last project's extension programs
        reloadExtensions(*this);
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::sceneChanged()
{
    clipPreview = {};
    replicationRevision = 0;
    levelProbe = false;
    levelPicks = 0;
    levelPath = {};
    levelInspection = {};
    levelCookProblem.clear();
    if (playing) setPlaying(false);
    selected = 0;
    preview.reset();
    budget.reset();
    elfWritten = {};
    elf.reset();
    pollCountdown = 0;
    cookedRevision = 0;
    askRecover = doc.hasAutosave();
    // Choose the view that suits the content.
    bool has2D = false, solid = false;
    for (const auto& entity : doc.scene.entities) {
        has2D = has2D || entity.is2D();
        solid = solid || entity.mesh.has_value();
    }
    view2D = (has2D || doc.scene.entities.empty()) && !solid;
    flat.fit = true;
    tool = Tool::Select;
}

void Editor::openScene(const std::string& path)
{
    try {
        doc.openScene(path);
        sceneChanged();
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::newScene(const std::string& name, bool twoD)
{
    try {
        doc.newScene(name, twoD);
        sceneChanged();
        view2D = twoD;
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::newProject(const fs::path& folder, const std::string& name, ProjectTemplate kind)
{
    try {
        if (kind == ProjectTemplate::Platformer) createPlatformerProject(folder, name);
        else if (kind == ProjectTemplate::FirstPerson) createFirstPersonProject(folder, name);
        else if (kind == ProjectTemplate::Benchmark) createBenchmarkProject(folder, name);
        else if (kind == ProjectTemplate::Gameplay) createGameplayProject(folder, name);
        else if (kind == ProjectTemplate::Arena) createArenaProject(folder, name);
        else if (kind == ProjectTemplate::Rpg) createRpgProject(folder, name);
        else if (kind == ProjectTemplate::Racing) createRacingProject(folder, name);
        else createProject(folder, name);
        openProject(folder / "project.p2proj");
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::setPlaying(bool start)
{
    ImGuiIO& io = ImGui::GetIO();
    const auto report = [this](const std::string& line) { log(line); };
    if (!start) playPending = false;
    if (start && preview.world() && !playing) {
        if (!scripts.ready(doc.project, report)) {
            playPending = !scripts.failed();
            if (!playPending && !needTool(*this, Dependency::Compiler))
                log("Play needs the scripts to compile. Fix the errors and press Play again.");
            return;
        }
        preview.bind(scripts.behaviours(), scripts.count());
        preview.game() = {};
        // Scripts are native code: a fault in one takes the editor down with it.
        try {
            doc.commit();
            doc.autosave();
        } catch (const std::exception& error) {
            log(error.what());
        }
        if (const std::string error = preview.rebuild(doc, cache); !error.empty()) {
            log(error);
            return;
        }
        for (const auto& name : preview.cooked().behaviours)
            if (!scripts.has(name)) log("warning: no script registers the behaviour \"" + name + "\".");
        playing = true;
        gameView = true;
        accumulator = 0;
        io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
        play.scene(*preview.world());
    } else if (!start && playing) {
        playing = false;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        play.stop();
        preview.bind(nullptr, 0);
        cookedRevision = 0; // rebuild to the authored state
    }
}

void Editor::addEntity(NewEntity kind, Id parent)
{
    selected = doc.add(kind, parent);
    Entity* entity = doc.scene.find(selected);
    if (!entity || !entity->transform2d) return;
    view2D = true;
    gameView = false;
    if (kind != NewEntity::Tilemap && !flat.fit) {
        // The middle of what is in view, on a 16 pixel grid.
        for (int i = 0; i < 2; i++) {
            const float middle = flat.pan[i] + (i ? 224.0f : 320.0f) / flat.zoom;
            entity->transform2d->position[i] = 16.0f * static_cast<float>(static_cast<int>(middle / 16.0f));
        }
        doc.touch();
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

void Editor::reimport()
{
    doc.project.scanAssets();
    cache.clear();
    skins.clear();
    severalTextures.clear();
    renderer.clearCache();
    play.reset();
    doc.bumpRevision();
}

const Editor::SkinInfo& Editor::skinInfo(Id mesh)
{
    const Asset* asset = doc.project.findAsset(mesh);
    std::error_code ec;
    fs::file_time_type written{};
    if (asset && !asset->path.empty()) written = fs::last_write_time(doc.project.root / asset->path, ec);
    const auto [at, added] = skins.try_emplace(mesh);
    SkinInfo& info = at->second;
    if (!added && info.written == written) return info;
    info = SkinInfo{};
    info.written = written;
    info.problem = "has no skin";
    if (asset && !asset->path.empty()) {
        try {
            info.materials = gltfMaterials(doc.project.root / asset->path);
        } catch (const std::exception& error) {
            info.materialProblem = error.what();
        }
        try {
            SkinImport skin = loadSkin(doc.project.root / asset->path, asset->name);
            info.skinned = skin.skinned;
            info.jointCount = skin.jointCount;
            info.frames = skin.frames;
            info.clips = std::move(skin.clips);
            for (const std::uint32_t frames : skin.frames) info.lengths.push_back(static_cast<float>(frames - 1) / P2E_SKIN_RATE);
            info.joints = std::move(skin.jointNames);
            info.problem = std::move(skin.problem);
        } catch (const std::exception& error) {
            info.problem = std::string("cannot be read: ") + error.what();
        }
    }
    return info;
}

bool Editor::hasSeveralTextures(Id mesh)
{
    const auto [at, added] = severalTextures.try_emplace(mesh, false);
    const Asset* asset = added ? doc.project.findAsset(mesh) : nullptr;
    if (asset && asset->type == AssetType::Mesh && !asset->path.empty()) {
        try {
            const fs::path file = doc.project.root / asset->path;
            at->second = isGltf(file) && gltfImageCount(file) >= 2;
        } catch (const std::exception&) { // the cook reports a model that cannot be read
        }
    }
    return at->second;
}

void Editor::assignMesh(Entity& entity, Id mesh)
{
    if (!entity.mesh) return;
    entity.mesh->mesh = mesh;
    // The checker is what a new renderer holds, not a choice: it would hide the
    // textures of a model that brings its own.
    if (entity.mesh->texture == kBuiltinChecker && hasSeveralTextures(mesh)) entity.mesh->texture = 0;
    const SkinInfo& info = skinInfo(mesh);
    if (!info.skinned) {
        entity.skin.reset();
        return;
    }
    if (!entity.skin) entity.skin.emplace();
    if (std::find(info.clips.begin(), info.clips.end(), entity.skin->clip) == info.clips.end()) entity.skin->clip.clear();
}

void Editor::importAsset(const fs::path& file)
{
    if (!open) return;
    if (importWithExtension(*this, file)) return;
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
        std::optional<std::string_view> source;
        if (!doc.gameData.source().empty()) source = doc.gameData.source();
        const CookResult r = cook(doc.project, doc.scene, nullptr, doc.scenePath, source);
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

void Editor::reveal(const std::string& scene, Id entity, Id asset)
{
    const auto show = [this, entity, asset] {
        if (entity && doc.scene.find(entity)) selected = entity;
        if (asset) {
            selectedAsset = asset;
            scrollToAsset = true;
            ImGui::SetWindowFocus("Assets");
        }
    };
    if (scene.empty() || scene == doc.scenePath) show();
    else
        guarded([this, scene, show] {
            openScene(scene);
            show();
        });
}

void Editor::setTextureFormat(Id asset, TextureFormat format)
{
    try {
        doc.project.setTextureFormat(asset, format);
        cache.clear();
        play.reset();
        doc.bumpRevision();
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::setSoundLoops(Id asset, bool loops)
{
    try {
        doc.project.setSoundLoops(asset, loops);
        cache.clear();
        play.reset();
        doc.bumpRevision();
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::saveTargets()
{
    try {
        saveProject(doc.project);
        doc.bumpRevision();
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::openReportDialog() { showDialog(*this, DialogKind::Report); }

void Editor::openReport(const fs::path& file)
{
    try {
        capture = loadCapture(file);
        tail.close();
        captureSource = utf8(file);
        budgetTab = "profiler";
        if (capture.perf.empty()) log("No measurements in " + utf8(file));
    } catch (const std::exception& error) {
        log(error.what());
    }
}

// Picks up what the last export and the running emulator have written.
void Editor::followGame()
{
    if (build.launches() != launchesSeen) {
        launchesSeen = build.launches();
        const fs::path file = build.emulatorLog();
        capture.clear();
        // The emulator rewrites its log as it starts; an older file is another run's.
        tail.open(file, fs::file_time_type::clock::now() - std::chrono::seconds(2));
        captureSource = "PCSX2 log " + utf8(file);
        pollCountdown = 0;
    }
    if (pollCountdown-- > 0) return;
    pollCountdown = 30;
    tail.poll(capture);
    const fs::path file = doc.project.root / ".build" / "export" / "game.elf";
    std::error_code ec;
    const auto written = fs::last_write_time(file, ec);
    if (ec) {
        elf.reset();
        elfWritten = {};
    } else if (written != elfWritten) {
        elfWritten = written;
        try {
            elf = elfFootprint(readFile(file));
        } catch (const std::exception&) {
            elf.reset();
        }
    }
}

void Editor::buildAndRun()
{
    if (build.busy() || needTool(*this, Dependency::Ps2Build)) return;
    const auto report = [this](const std::string& line) { log(line); };
    try {
        save(); // the build must match what is on disk
        if (doc.dirty()) return;
        build.start(doc.project, doc.scene, doc.scenePath, BuildManager::findPcsx2(pcsx2Setting()), report);
    } catch (const std::exception& error) {
        log(std::string("Build failed: ") + error.what());
    }
}

void Editor::exportServerDialog() { showDialog(*this, DialogKind::ExportServer); }

void Editor::exportDialog(bool iso) { showDialog(*this, iso ? DialogKind::ExportIso : DialogKind::ExportFolder); }

void Editor::exportGame(const fs::path& destination, bool iso)
{
    if (!open || build.busy() || needTool(*this, Dependency::Ps2Build)) return;
    const auto report = [this](const std::string& line) { log(line); };
    try {
        save(); // the build must match what is on disk
        if (doc.dirty()) return;
        fs::path to = destination;
        if (iso && to.extension().empty()) to += ".iso";
        build.start(doc.project, doc.scene, doc.scenePath, {}, report, {to, iso});
    } catch (const std::exception& error) {
        log(std::string("Export failed: ") + error.what());
    }
}

void Editor::setTheme(Theme theme)
{
    ui.theme = theme;
    applyTheme(theme, scale);
    saveUi();
}

void Editor::saveUi()
{
    try {
        saveUiSettings(prefDir, ui);
    } catch (const std::exception& error) {
        log(std::string("Could not save the interface settings: ") + error.what());
    }
}

void Editor::storeLayout(const std::string& name)
{
    try {
        saveLayout(prefDir, name, ui.show);
        ui.layout = name;
        saveUi();
        log("Saved the layout \"" + name + "\".");
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::removeLayout(const std::string& name)
{
    try {
        deleteLayout(prefDir, name);
        if (ui.layout == name) ui.layout = "Custom";
        saveUi();
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::beforeFrame()
{
    if (applyLayoutName.empty()) return;
    const std::string name = std::move(applyLayoutName);
    applyLayoutName.clear();
    try {
        loadLayout(prefDir, name, ui.show);
        ui.layout = name;
        saveUi();
    } catch (const std::exception& error) {
        log(error.what());
    }
}

void Editor::guarded(std::function<void()> action, bool leaving)
{
    doc.commit();
    if (open && (leaving ? doc.dirty() : doc.sceneDirty())) {
        afterUnsaved = std::move(action);
        unsavedLeaves = leaving;
    } else {
        action();
    }
}

void Editor::requestQuit()
{
    if (installs.busy()) {
        log("An install is still running. Let it finish, or cancel it, before closing.");
        openSetup(*this);
        return;
    }
    guarded([this] { quit = true; }, true);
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
        if (kind == DialogKind::Report) openReport(fromUtf8(path));
        if (kind == DialogKind::ExportFolder) exportGame(fromUtf8(path), false);
        if (kind == DialogKind::ExportIso) exportGame(fromUtf8(path), true);
        if (kind == DialogKind::ExportServer) exportDedicatedServer(fromUtf8(path));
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
    if (const auto exported = build.takeExported(); !exported.empty()) runExportHooks(*this, exported);
    jobs.poll([this](const std::string& line) { log(line); });
    pollInstalls(*this);
    scripts.poll([this](const std::string& line) { log(line); });
    if (playPending && !scripts.building()) {
        playPending = false;
        setPlaying(true);
    }

    menuBar(*this);
    // The welcome window first, so that what is opened over it is on top.
    if (!open) projectManager(*this);
    helpWindows(*this);
    extensionsWindow(*this);
    setupWindow(*this);
    if (!open) return;
    shortcuts(*this);

    mainToolbar(*this);
    statusBar(*this);
    const ImGuiID dockspace = ImGui::GetID("dock");
    if (applyPreset) {
        buildLayout(dockspace, *applyPreset, ui.show);
        ui.layout = presetName(*applyPreset);
        applyPreset.reset();
        saveUi();
    } else if (!ImGui::DockBuilderGetNode(dockspace)) {
        buildLayout(dockspace, LayoutPreset::Default, ui.show);
    }
    ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());

    bool shown[kPanelCount];
    std::copy(std::begin(ui.show), std::end(ui.show), shown);
    if (ui.show[kHierarchy]) hierarchy(*this);
    if (ui.show[kInspector]) drawInspector(*this);
    if (ui.show[kAssets]) assets(*this);
    if (ui.show[kConsole]) consolePanel(*this);

    // Saved values are indexed by record, so changed data starts them over.
    if (gameDataRevision != doc.gameData.revision()) {
        gameDataRevision = doc.gameData.revision();
        preview.game() = {};
        doc.bumpRevision();
    }

    // Recook before drawing, so the viewport and budget reflect this frame's edits.
    if (cookedRevision != doc.revision()) {
        cookedRevision = doc.revision();
        static std::string lastError;
        const std::string error = preview.rebuild(doc, cache);
        // Editing views do not step the world, so a scene's fade-in would stay black.
        if (!playing && preview.world()) {
            preview.mutableWorld()->fade = 0;
            // Still views draw skinned meshes in their bind pose: attached entities belong on it.
            preview.mutableWorld()->bind_pose = 1;
            p2e_world_transforms(preview.mutableWorld());
        }
        if (playing && error.empty()) { // an edit during Play restarts the scene
            play.reset();
            play.scene(*preview.world());
        }
        levelCookProblem = error;
        levelPicks = 0;
        levelPath = {};
        levelInspection = {};
        updateModelWarnings();
        budget.reset();
        if (error.empty()) {
            try {
                budget = analyzeBudget(doc.project, preview.cooked());
            } catch (const std::exception& problem) {
                log(problem.what());
            }
        }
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
    if (ui.show[kViewport]) drawViewport(*this, dt);
    else if (playing) setPlaying(false); // the game is stepped by the viewport
    followGame();
    networkPlaytestWindow();
    replicationWindow();
    if (ui.show[kBudget]) drawBudget(*this);
    gameDataWindow(*this);
    popups(*this);
    // A panel closed with its own button is remembered.
    if (!std::equal(std::begin(shown), std::end(shown), ui.show)) saveUi();

    // One undo step per edit: wait for a held button too, since a drag on a
    // view makes nothing active until the frame it starts on has ended.
    if (!ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) doc.commit();
}

} // namespace p2e
