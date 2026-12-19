// Hierarchy, Assets, and Scenes panels: folder trees, type groups, and Scene-view visibility.
#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "editor.hpp"

namespace p2e {
namespace {

bool matchesFilter(const std::string& name, const std::string& filter)
{
    if (filter.empty()) return true;
    return std::search(name.begin(), name.end(), filter.begin(), filter.end(),
                       [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != name.end();
}

std::string parentFolderOf(const std::string& path)
{
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

std::string baseNameOf(const std::string& path)
{
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

const char* assetTypeName(AssetType type)
{
    return type == AssetType::Mesh ? "Mesh" : type == AssetType::Sound ? "Sound" : type == AssetType::Font ? "Font" : "Texture";
}

const char* assetGroupName(AssetType type)
{
    return type == AssetType::Mesh ? "Meshes" : type == AssetType::Sound ? "Sounds" : type == AssetType::Font ? "Fonts" : "Textures";
}

struct FolderTreeNode {
    std::string fullPath;
    std::string label;
    std::vector<FolderTreeNode> children;
    std::vector<std::size_t> items;
};

template <class ItemPath>
FolderTreeNode buildFolderTree(const std::string& rootPath, const std::vector<std::string>& folders,
                               const std::vector<std::size_t>& indices, ItemPath&& itemPath)
{
    FolderTreeNode root{rootPath, rootPath, {}, {}};
    std::map<std::string, std::vector<std::string>> subdirsByParent;
    std::map<std::string, std::vector<std::size_t>> itemsByFolder;

    for (const std::string& f : folders) {
        if (f == rootPath) continue;
        const std::string parent = parentFolderOf(f);
        if (!parent.empty()) subdirsByParent[parent].push_back(f);
    }
    for (const std::size_t idx : indices) {
        const std::string p = itemPath(idx);
        const std::string dir = parentFolderOf(p);
        itemsByFolder[dir.empty() ? rootPath : dir].push_back(idx);
    }

    std::function<void(FolderTreeNode&)> populate = [&](FolderTreeNode& node) {
        if (const auto it = itemsByFolder.find(node.fullPath); it != itemsByFolder.end()) node.items = it->second;
        if (const auto it = subdirsByParent.find(node.fullPath); it != subdirsByParent.end()) {
            for (const std::string& sub : it->second) {
                FolderTreeNode child{sub, baseNameOf(sub), {}, {}};
                populate(child);
                node.children.push_back(std::move(child));
            }
        }
    };
    populate(root);
    return root;
}

std::size_t countSubtreeItems(const FolderTreeNode& node)
{
    std::size_t total = node.items.size();
    for (const auto& c : node.children) total += countSubtreeItems(c);
    return total;
}

bool subtreeContainsItem(const FolderTreeNode& node, std::size_t wanted)
{
    if (std::find(node.items.begin(), node.items.end(), wanted) != node.items.end()) return true;
    for (const auto& c : node.children)
        if (subtreeContainsItem(c, wanted)) return true;
    return false;
}

int entityTypeGroup(const Entity& e)
{
    if (e.camera || e.chaseCamera) return 0;
    if (e.light) return 1;
    if (e.mesh || e.skin) return 2;
    if (e.sprite || e.tilemap || e.text || e.animation) return 3;
    if (e.player || e.fpsPlayer || e.vehicle || e.trackPoint) return 4;
    if (e.trigger || e.script || e.mover || e.particles || e.sector || e.collider) return 5;
    return 6;
}

constexpr const char* kEntityGroupNames[7] = {
    "Cameras", "Lights", "3D Meshes", "2D & UI", "Players & Vehicles", "Gameplay & Volumes", "Empty & Groups",
};

void setFolderSubtreeEnabled(Editor& e, Id folderId, bool enabled)
{
    std::vector<Id> folderIds{folderId};
    for (const auto& f : e.doc.scene.folders)
        if (e.doc.isFolderDescendant(f.id, folderId)) folderIds.push_back(f.id);
    std::vector<Id> roots;
    for (const auto& ent : e.doc.scene.entities)
        if (!ent.parent && std::find(folderIds.begin(), folderIds.end(), ent.folder) != folderIds.end())
            roots.push_back(ent.id);
    bool changed = false;
    for (auto& ent : e.doc.scene.entities) {
        bool inSubtree = std::find(roots.begin(), roots.end(), ent.id) != roots.end();
        if (!inSubtree) {
            for (const Id r : roots) {
                if (e.doc.isDescendant(ent.id, r)) {
                    inSubtree = true;
                    break;
                }
            }
        }
        if (inSubtree && ent.enabled != enabled) {
            ent.enabled = enabled;
            changed = true;
        }
    }
    if (changed) {
        e.doc.touch();
        e.doc.commit();
    }
}

void drawAssetRow(Editor& e, const Asset& a, ImGuiTreeNodeFlags extraFlags, bool showSubfolderHint)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID(static_cast<int>(a.id));
    ImGui::PushID(static_cast<int>(a.id >> 32));

    const bool selected = e.selectedAsset == a.id;
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                               ImGuiTreeNodeFlags_SpanAvailWidth | extraFlags;
    if (selected) flags |= ImGuiTreeNodeFlags_Selected;

    std::string label = a.name;
    if (showSubfolderHint && !a.path.empty()) {
        const std::string dir = parentFolderOf(a.path.generic_string());
        if (!dir.empty() && dir != "assets") label += "  [" + dir.substr(7) + "]";
    }

    ImGui::TreeNodeEx("asset", flags, "%s", label.c_str());
    const bool clicked = ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right);
    if (clicked) e.selectedAsset = a.id;
    if (e.scrollToAsset && selected) {
        ImGui::SetScrollHereY();
        e.scrollToAsset = false;
    }

    if (!a.path.empty() && ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload("asset", &a.id, sizeof a.id);
        ImGui::TextUnformatted(a.name.c_str());
        ImGui::EndDragDropSource();
    }
    if (!a.path.empty()) ImGui::SetItemTooltip("%s", a.path.generic_string().c_str());

    const bool formatted = !a.path.empty() && (a.type == AssetType::Texture || (a.type == AssetType::Mesh && e.hasSeveralTextures(a.id)));
    if (formatted && ImGui::BeginPopupContextItem("format")) {
        if (a.type == AssetType::Mesh) ImGui::TextDisabled("Format of its texture atlas");
        static const char* const names[4] = {"RGBA32 (full colour)", "Auto (lossless)", "Indexed 8-bit", "Indexed 4-bit"};
        for (int i = 0; i < 4; i++)
            if (ImGui::MenuItem(names[i], nullptr, static_cast<int>(a.format) == i)) e.setTextureFormat(a.id, static_cast<TextureFormat>(i));
        ImGui::EndPopup();
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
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
    ImGui::PopID();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(assetTypeName(a.type));
}

} // namespace

void hierarchyPanel(Editor& e)
{
    ImGui::Begin(panelName(kHierarchy), &e.ui.show[kHierarchy]);
    static std::string filter;
    static int viewMode = 0; // 0 = Tree, 1 = By type
    int expandRequest = 0;

    if (ImGui::Button("Add")) ImGui::OpenPopup("add");
    if (ImGui::BeginPopup("add")) {
        if (ImGui::MenuItem("Folder")) {
            const Id added = e.doc.addFolder(e.selectedFolder, "Folder");
            e.selectedFolder = added;
            e.selected = 0;
        }
        ImGui::Separator();
        addMenu(e, 0, e.selectedFolder);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("+Folder")) {
        const Id added = e.doc.addFolder(e.selectedFolder, "Folder");
        e.selectedFolder = added;
        e.selected = 0;
    }
    ImGui::SetItemTooltip("Create a Hierarchy folder (editor-only; uses zero PS2 memory)");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "Search", &filter);

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.2f);
    ImGui::Combo("##mode", &viewMode, "Tree\0By type\0");
    ImGui::SameLine();
    if (ImGui::SmallButton("+")) expandRequest = 1;
    ImGui::SetItemTooltip("Expand all");
    ImGui::SameLine();
    if (ImGui::SmallButton("-")) expandRequest = -1;
    ImGui::SetItemTooltip("Collapse all");
    if (!e.hiddenEntities.empty() || !e.hiddenFolders.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("All")) {
            e.hiddenEntities.clear();
            e.hiddenFolders.clear();
        }
        ImGui::SetItemTooltip("Show all hidden items in Scene view");
    }

    // Structural edits are applied after the tree is drawn.
    std::function<void()> pending;
    static Id prefabSource = 0;
    static std::string prefabName;
    bool askPrefab = false;
    static Id renameFolderId = 0;
    static std::string renameFolderName;
    bool askRenameFolder = false;

    const std::vector<SceneFolder> folders = e.doc.scene.folders;
    const std::vector<Entity> entities = e.doc.scene.entities;

    const auto countInFolder = [&](Id folderId) {
        std::size_t count = 0;
        for (const auto& f : folders)
            if (f.parent == folderId) ++count;
        for (const auto& ent : entities)
            if (!ent.parent && ent.folder == folderId) ++count;
        return count;
    };

    const auto visibilityButton = [&](Id id, bool isFolder, bool hidden) {
        ImGui::TableNextColumn();
        ImGui::PushID(isFolder ? "fvis" : "evis");
        ImGui::PushID(static_cast<int>(id));
        ImGui::PushID(static_cast<int>(id >> 32));
        if (hidden) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        if (ImGui::SmallButton(hidden ? "Show" : "Hide")) {
            auto& set = isFolder ? e.hiddenFolders : e.hiddenEntities;
            if (hidden) set.erase(id);
            else set.insert(id);
        }
        if (hidden) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Toggle visibility in Scene view (does not affect Play or PS2 export)");
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
    };

    const auto drawEntityRow = [&](const Entity& entity, ImGuiTreeNodeFlags flags, const std::function<void()>& drawChildren) {
        const Id id = entity.id;
        if (e.selected == id) flags |= ImGuiTreeNodeFlags_Selected;
        const bool hiddenSelf = e.hiddenEntities.count(id) > 0;
        const bool hiddenAny = e.isEntityHidden(id);

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(id));
        ImGui::PushID(static_cast<int>(id >> 32));
        if (expandRequest != 0 && !(flags & ImGuiTreeNodeFlags_Leaf)) ImGui::SetNextItemOpen(expandRequest > 0);
        if (!entity.enabled || hiddenAny)
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));

        std::string label = entity.name;
        if (!entity.prefab.empty()) label += " [Prefab]";
        if (entity.sector) label += " [Sector]";
        if (!entity.enabled) label += " (off)";
        if (hiddenSelf) label += " (hidden)";

        const bool isOpen = ImGui::TreeNodeEx("node", flags, "%s", label.c_str());
        if (!entity.enabled || hiddenAny) ImGui::PopStyleColor();
        if (ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            e.selected = id;
            e.selectedFolder = 0;
        }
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
                addMenu(e, id, 0);
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Duplicate")) pending = [&e] { duplicateSelectedEntity(e); };
            if (ImGui::MenuItem("Delete")) pending = [&e] { deleteSelectedEntity(e); };
            ImGui::Separator();
            if (ImGui::MenuItem("Group in new Empty"))
                pending = [&e, id] {
                    e.selected = e.doc.groupInEmpty(id);
                    e.selectedFolder = 0;
                };
            if (ImGui::MenuItem("Move to new folder")) {
                const Id parentFolder = entity.parent ? 0 : entity.folder;
                pending = [&e, id, parentFolder] {
                    const Id f = e.doc.addFolder(parentFolder, "Group");
                    e.doc.moveEntityToFolder(id, f);
                };
            }
            if (entity.parent != 0 || entity.folder != 0) {
                if (ImGui::MenuItem("Move to root")) pending = [&e, id] { e.doc.moveEntityToFolder(id, 0); };
            }
            if (ImGui::MenuItem(hiddenSelf ? "Show in Scene view" : "Hide in Scene view")) {
                if (hiddenSelf) e.hiddenEntities.erase(id);
                else e.hiddenEntities.insert(id);
            }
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

        visibilityButton(id, false, hiddenSelf);

        if (isOpen && !(flags & ImGuiTreeNodeFlags_NoTreePushOnOpen)) {
            if (drawChildren) drawChildren();
            ImGui::TreePop();
        }
    };

    std::function<void(Id, int)> drawEntityTree = [&](Id parent, int depth) {
        for (const auto& entity : entities) {
            if (entity.parent != parent || depth > 64) continue;
            const bool leaf = std::none_of(entities.begin(), entities.end(), [&](const Entity& c) { return c.parent == entity.id; });
            const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow |
                                             ImGuiTreeNodeFlags_SpanAvailWidth | (leaf ? ImGuiTreeNodeFlags_Leaf : 0);
            drawEntityRow(entity, flags, [&] { drawEntityTree(entity.id, depth + 1); });
        }
    };

    std::function<void(Id, int)> drawFolderTree = [&](Id parentFolder, int depth) {
        for (const auto& folder : folders) {
            if (folder.parent != parentFolder || depth > 64) continue;
            const Id fid = folder.id;
            const std::size_t count = countInFolder(fid);
            const bool hiddenSelf = e.hiddenFolders.count(fid) > 0;
            const bool hiddenAny = e.isFolderHidden(fid);

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID("folder");
            ImGui::PushID(static_cast<int>(fid));
            ImGui::PushID(static_cast<int>(fid >> 32));

            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
            if (e.selectedFolder == fid) flags |= ImGuiTreeNodeFlags_Selected;
            if (expandRequest != 0) ImGui::SetNextItemOpen(expandRequest > 0);
            if (hiddenAny) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            const std::string label = "[F] " + folder.name + " (" + std::to_string(count) + ")" + (hiddenSelf ? " (hidden)" : "");
            const bool isOpen = ImGui::TreeNodeEx("fnode", flags, "%s", label.c_str());
            if (hiddenAny) ImGui::PopStyleColor();

            if (ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                e.selectedFolder = fid;
                e.selected = 0;
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                renameFolderId = fid;
                renameFolderName = folder.name;
                askRenameFolder = true;
            }
            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("folder", &fid, sizeof fid);
                ImGui::TextUnformatted(folder.name.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("entity")) {
                    const Id moved = *static_cast<const Id*>(p->Data);
                    pending = [&e, moved, fid] { e.doc.moveEntityToFolder(moved, fid); };
                } else if (const ImGuiPayload* fp = ImGui::AcceptDragDropPayload("folder")) {
                    const Id moved = *static_cast<const Id*>(fp->Data);
                    pending = [&e, moved, fid] {
                        if (!e.doc.reparentFolder(moved, fid)) e.log("Cannot move a folder inside itself.");
                    };
                }
                ImGui::EndDragDropTarget();
            }
            if (ImGui::BeginPopupContextItem("fcontext")) {
                if (ImGui::BeginMenu("Add entity")) {
                    addMenu(e, 0, fid);
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("New subfolder"))
                    pending = [&e, fid] {
                        e.selectedFolder = e.doc.addFolder(fid, "Folder");
                        e.selected = 0;
                    };
                if (ImGui::MenuItem("Rename...")) {
                    renameFolderId = fid;
                    renameFolderName = folder.name;
                    askRenameFolder = true;
                }
                if (ImGui::MenuItem(hiddenSelf ? "Show in Scene view" : "Hide in Scene view")) {
                    if (hiddenSelf) e.hiddenFolders.erase(fid);
                    else e.hiddenFolders.insert(fid);
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Enable all in folder")) pending = [&e, fid] { setFolderSubtreeEnabled(e, fid, true); };
                if (ImGui::MenuItem("Disable all in folder")) pending = [&e, fid] { setFolderSubtreeEnabled(e, fid, false); };
                ImGui::Separator();
                if (ImGui::MenuItem("Delete folder (keep entities)"))
                    pending = [&e, fid] {
                        e.hiddenFolders.erase(fid);
                        if (e.selectedFolder == fid) e.selectedFolder = 0;
                        e.doc.removeFolder(fid, false);
                    };
                if (ImGui::MenuItem("Delete folder and contents"))
                    pending = [&e, fid] {
                        e.hiddenFolders.erase(fid);
                        if (e.selectedFolder == fid) e.selectedFolder = 0;
                        e.doc.removeFolder(fid, true);
                        if (!e.doc.scene.find(e.selected)) e.selected = 0;
                    };
                ImGui::EndPopup();
            }
            ImGui::PopID();
            ImGui::PopID();
            ImGui::PopID();

            visibilityButton(fid, true, hiddenSelf);

            if (isOpen) {
                drawFolderTree(fid, depth + 1);
                for (const auto& entity : entities) {
                    if (entity.parent != 0 || entity.folder != fid) continue;
                    const bool leaf = std::none_of(entities.begin(), entities.end(),
                                                   [&](const Entity& c) { return c.parent == entity.id; });
                    const ImGuiTreeNodeFlags eflags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow |
                                                      ImGuiTreeNodeFlags_SpanAvailWidth | (leaf ? ImGuiTreeNodeFlags_Leaf : 0);
                    drawEntityRow(entity, eflags, [&] { drawEntityTree(entity.id, depth + 1); });
                }
                ImGui::TreePop();
            }
        }
    };

    if (ImGui::BeginTable("hierarchy_tree", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Item");
        ImGui::TableSetupColumn("Vis", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 2.8f);
        if (!filter.empty()) {
            for (const auto& folder : folders) {
                if (!matchesFilter(folder.name, filter)) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID("ffilt");
                ImGui::PushID(static_cast<int>(folder.id));
                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
                if (e.selectedFolder == folder.id) flags |= ImGuiTreeNodeFlags_Selected;
                ImGui::TreeNodeEx("f", flags, "[F] %s", folder.name.c_str());
                if (ImGui::IsItemClicked()) {
                    e.selectedFolder = folder.id;
                    e.selected = 0;
                }
                ImGui::PopID();
                ImGui::PopID();
                visibilityButton(folder.id, true, e.hiddenFolders.count(folder.id) > 0);
            }
            for (const auto& entity : entities)
                if (matchesFilter(entity.name, filter))
                    drawEntityRow(entity,
                                  ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
                                  {});
        } else if (viewMode == 1) {
            for (int g = 0; g < 7; g++) {
                std::vector<const Entity*> grouped;
                for (const auto& entity : entities)
                    if (entityTypeGroup(entity) == g) grouped.push_back(&entity);
                if (grouped.empty()) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (expandRequest != 0) ImGui::SetNextItemOpen(expandRequest > 0);
                const std::string title = std::string(kEntityGroupNames[g]) + " (" + std::to_string(grouped.size()) +
                                          ")###group_" + std::to_string(g);
                const bool open = ImGui::TreeNodeEx(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth);
                ImGui::TableNextColumn();
                if (open) {
                    for (const Entity* entity : grouped)
                        drawEntityRow(*entity,
                                      ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
                                      {});
                    ImGui::TreePop();
                }
            }
        } else {
            drawFolderTree(0, 0);
            for (const auto& entity : entities) {
                if (entity.parent != 0 || entity.folder != 0) continue;
                const bool leaf = std::none_of(entities.begin(), entities.end(), [&](const Entity& c) { return c.parent == entity.id; });
                const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow |
                                                 ImGuiTreeNodeFlags_SpanAvailWidth | (leaf ? ImGuiTreeNodeFlags_Leaf : 0);
                drawEntityRow(entity, flags, [&] { drawEntityTree(entity.id, 1); });
            }
        }
        // Dropping on empty space moves an entity or folder to the scene root.
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Dummy(ImVec2(-1, ImGui::GetFrameHeight() * 2));
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("entity")) {
                const Id moved = *static_cast<const Id*>(p->Data);
                pending = [&e, moved] { e.doc.moveEntityToFolder(moved, 0); };
            } else if (const ImGuiPayload* fp = ImGui::AcceptDragDropPayload("folder")) {
                const Id moved = *static_cast<const Id*>(fp->Data);
                pending = [&e, moved] { e.doc.reparentFolder(moved, 0); };
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::TableNextColumn();
        ImGui::EndTable();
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
    if (askRenameFolder) ImGui::OpenPopup("Rename folder");
    if (ImGui::BeginPopupModal("Rename folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", &renameFolderName);
        ImGui::BeginDisabled(renameFolderName.empty());
        if (ImGui::Button("Rename")) {
            e.doc.renameFolder(renameFolderId, renameFolderName);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
}

void assetsPanel(Editor& e)
{
    ImGui::Begin(panelName(kAssets), &e.ui.show[kAssets]);
    e.refreshBrowserCaches();
    static std::string filter;
    static int viewMode = 0; // 0 = Tree, 1 = By type, 2 = List
    static std::string newFolderParent = "assets";
    static std::string newFolderName;
    bool askNewFolder = false;
    int expandRequest = 0;

    if (ImGui::Button("Import...")) ImGui::OpenPopup("import_menu");
    if (ImGui::BeginPopup("import_menu")) {
        if (ImGui::MenuItem("Import file(s)...")) openAssetImportDialog(e);
        if (ImGui::MenuItem("Import folder (recursive)...")) openAssetFolderImportDialog(e);
        ImGui::EndPopup();
    }
    ImGui::SetItemTooltip("Batch import files or an entire folder into %s", e.selectedAssetFolder.c_str());
    ImGui::SameLine();
    if (ImGui::Button("+Folder")) {
        newFolderParent = e.selectedAssetFolder;
        newFolderName.clear();
        askNewFolder = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reimport")) e.reimport();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "Search (or drop files on the window)", &filter);

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
    ImGui::Combo("##amode", &viewMode, "Tree\0By type\0List\0");
    ImGui::SameLine();
    if (ImGui::SmallButton("Expand")) expandRequest = 1;
    ImGui::SameLine();
    if (ImGui::SmallButton("Collapse")) expandRequest = -1;
    if (viewMode == 0 && filter.empty() && e.selectedAssetFolder != "assets") {
        ImGui::SameLine();
        if (ImGui::SmallButton(("In: " + e.selectedAssetFolder).c_str())) e.selectedAssetFolder = "assets";
        ImGui::SetItemTooltip("Imports and +Folder target this folder. Click to reset to assets/.");
    }

    std::function<void()> pending;
    const auto& assets = e.doc.project.assets;
    std::optional<std::size_t> scrollIndex;
    if (e.scrollToAsset && e.selectedAsset) {
        for (std::size_t i = 0; i < assets.size(); i++)
            if (assets[i].id == e.selectedAsset) {
                scrollIndex = i;
                break;
            }
    }

    if (ImGui::BeginTable("assets", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6);
        ImGui::TableHeadersRow();

        if (!filter.empty() || viewMode == 2) {
            for (const auto& a : assets) {
                if (!matchesFilter(a.name, filter) && !matchesFilter(a.path.generic_string(), filter)) continue;
                drawAssetRow(e, a, 0, true);
            }
        } else if (viewMode == 1) {
            static constexpr AssetType order[4] = {AssetType::Mesh, AssetType::Texture, AssetType::Sound, AssetType::Font};
            for (const AssetType type : order) {
                std::vector<std::size_t> group;
                bool hasScrollTarget = false;
                for (std::size_t i = 0; i < assets.size(); i++) {
                    if (assets[i].type != type) continue;
                    group.push_back(i);
                    if (scrollIndex && *scrollIndex == i) hasScrollTarget = true;
                }
                if (group.empty()) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (hasScrollTarget) ImGui::SetNextItemOpen(true);
                else if (expandRequest != 0) ImGui::SetNextItemOpen(expandRequest > 0);
                const std::string title = std::string(assetGroupName(type)) + " (" + std::to_string(group.size()) +
                                          ")###atype_" + std::to_string(static_cast<int>(type));
                const bool open = ImGui::TreeNodeEx(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth);
                ImGui::TableNextColumn();
                if (open) {
                    for (const std::size_t idx : group) drawAssetRow(e, assets[idx], 0, true);
                    ImGui::TreePop();
                }
            }
        } else {
            std::vector<std::size_t> builtins, userIndices;
            bool builtinScroll = false;
            for (std::size_t i = 0; i < assets.size(); i++) {
                if (assets[i].path.empty()) {
                    builtins.push_back(i);
                    if (scrollIndex && *scrollIndex == i) builtinScroll = true;
                } else {
                    userIndices.push_back(i);
                }
            }
            if (!builtins.empty()) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (builtinScroll) ImGui::SetNextItemOpen(true);
                else if (expandRequest != 0) ImGui::SetNextItemOpen(expandRequest > 0);
                const std::string title = "Built-in (" + std::to_string(builtins.size()) + ")###abuiltin";
                const bool open = ImGui::TreeNodeEx(title.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
                ImGui::TableNextColumn();
                ImGui::TextDisabled("Group");
                if (open) {
                    for (const std::size_t idx : builtins) drawAssetRow(e, assets[idx], 0, false);
                    ImGui::TreePop();
                }
            }

            const FolderTreeNode tree = buildFolderTree("assets", e.cachedAssetFolders, userIndices, [&](std::size_t idx) {
                return assets[idx].path.generic_string();
            });

            std::function<void(const FolderTreeNode&)> drawNode = [&](const FolderTreeNode& node) {
                const bool isRoot = node.fullPath == "assets";
                const std::size_t count = countSubtreeItems(node);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(node.fullPath.c_str());

                if (scrollIndex && subtreeContainsItem(node, *scrollIndex)) ImGui::SetNextItemOpen(true);
                else if (expandRequest != 0) ImGui::SetNextItemOpen(expandRequest > 0);

                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
                if (e.selectedAssetFolder == node.fullPath) flags |= ImGuiTreeNodeFlags_Selected;

                const std::string label = "[F] " + node.label + " (" + std::to_string(count) + ")";
                const bool open = ImGui::TreeNodeEx("afolder", flags, "%s", label.c_str());
                if (ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) e.selectedAssetFolder = node.fullPath;

                if (ImGui::BeginDragDropTarget()) {
                    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("asset")) {
                        const Id moved = *static_cast<const Id*>(p->Data);
                        const std::string targetFolder = node.fullPath;
                        pending = [&e, moved, targetFolder] {
                            attempt(e, [&] {
                                e.doc.project.moveAsset(moved, targetFolder);
                                e.doc.bumpRevision();
                                e.refreshBrowserCaches(true);
                            });
                        };
                    }
                    ImGui::EndDragDropTarget();
                }
                if (ImGui::BeginPopupContextItem("afcontext")) {
                    if (ImGui::MenuItem("New subfolder...")) {
                        newFolderParent = node.fullPath;
                        newFolderName.clear();
                        askNewFolder = true;
                    }
                    if (ImGui::MenuItem("Import file(s) here...")) {
                        e.selectedAssetFolder = node.fullPath;
                        openAssetImportDialog(e);
                    }
                    if (ImGui::MenuItem("Import folder here...")) {
                        e.selectedAssetFolder = node.fullPath;
                        openAssetFolderImportDialog(e);
                    }
                    if (!isRoot) {
                        ImGui::Separator();
                        ImGui::BeginDisabled(count > 0);
                        if (ImGui::MenuItem("Delete empty folder")) {
                            const std::string dir = node.fullPath;
                            pending = [&e, dir] {
                                attempt(e, [&] {
                                    e.doc.project.deleteEmptyAssetFolder(dir);
                                    e.refreshBrowserCaches(true);
                                });
                            };
                        }
                        ImGui::EndDisabled();
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopID();
                ImGui::TableNextColumn();
                ImGui::TextDisabled("Folder");

                if (open) {
                    for (const auto& child : node.children) drawNode(child);
                    for (const std::size_t idx : node.items) drawAssetRow(e, assets[idx], 0, false);
                    ImGui::TreePop();
                }
            };
            drawNode(tree);
        }
        ImGui::EndTable();
    }

    if (pending) pending();
    if (askNewFolder) ImGui::OpenPopup("New asset folder");
    if (ImGui::BeginPopupModal("New asset folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextDisabled("Parent: %s", newFolderParent.c_str());
        ImGui::InputText("Name", &newFolderName);
        ImGui::BeginDisabled(newFolderName.empty());
        if (ImGui::Button("Create")) {
            attempt(e, [&] {
                e.selectedAssetFolder = e.doc.project.createAssetFolder(newFolderParent, newFolderName);
                e.refreshBrowserCaches(true);
            });
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
}

void scenesPanel(Editor& e)
{
    if (e.focusScenes && !e.applyPreset && ImGui::GetFrameCount() > 1) {
        ImGui::SetNextWindowFocus();
        e.focusScenes = false;
    }
    ImGui::Begin(panelName(kScenes), &e.ui.show[kScenes]);
    e.refreshBrowserCaches();
    static std::string filter;
    static int viewMode = 0; // 0 = Tree, 1 = List
    static std::string newFolderParent = "scenes";
    static std::string newFolderName;
    static std::string newSceneFolder = "scenes";
    static std::string newSceneName;
    static int newSceneKind = 0; // 0 = 2D, 1 = 3D, 2 = Global HUD
    bool askNewFolder = false;
    bool askNewScene = false;
    int expandRequest = 0;

    if (ImGui::Button("New...")) {
        newSceneFolder = e.selectedSceneFolder;
        newSceneName.clear();
        askNewScene = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("+Folder")) {
        newFolderParent = e.selectedSceneFolder;
        newFolderName.clear();
        askNewFolder = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) e.refreshBrowserCaches(true);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##sfilter", "Search scenes", &filter);

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
    ImGui::Combo("##smode", &viewMode, "Tree\0List\0");
    ImGui::SameLine();
    if (ImGui::SmallButton("Expand")) expandRequest = 1;
    ImGui::SameLine();
    if (ImGui::SmallButton("Collapse")) expandRequest = -1;
    if (viewMode == 0 && filter.empty() && e.selectedSceneFolder != "scenes") {
        ImGui::SameLine();
        if (ImGui::SmallButton(("In: " + e.selectedSceneFolder).c_str())) e.selectedSceneFolder = "scenes";
    }

    std::function<void()> pending;
    const auto& scenes = e.cachedSceneFiles;

    const auto drawSceneRow = [&](const std::string& path, bool showSubfolderHint) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(path.c_str());
        const bool isCurrent = path == e.doc.scenePath;
        const bool isStartup = path == e.doc.project.startupScene;
        const bool isHud = path == e.doc.project.hudScene;

        std::string label = baseNameOf(path);
        if (showSubfolderHint) {
            const std::string dir = parentFolderOf(path);
            if (!dir.empty() && dir != "scenes") label += "  [" + dir.substr(7) + "]";
        }

        const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                         ImGuiTreeNodeFlags_SpanAvailWidth | (isCurrent ? ImGuiTreeNodeFlags_Selected : 0);
        ImGui::TreeNodeEx("scene", flags, "%s", label.c_str());

        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("scene_path", path.c_str(), path.size() + 1);
            ImGui::TextUnformatted(path.c_str());
            ImGui::EndDragDropSource();
        }
        ImGui::SetItemTooltip("%s (double-click to open)", path.c_str());
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !isCurrent) {
            pending = [&e, path] { e.guarded([&e, path] { e.openScene(path); }); };
        }
        if (ImGui::BeginPopupContextItem("scontext")) {
            if (ImGui::MenuItem("Open scene", nullptr, false, !isCurrent))
                pending = [&e, path] { e.guarded([&e, path] { e.openScene(path); }); };
            if (ImGui::MenuItem("Make startup scene", nullptr, isStartup, !isStartup)) {
                pending = [&e, path] {
                    attempt(e, [&] {
                        Project changed = e.doc.project;
                        changed.startupScene = path;
                        saveProject(changed);
                        e.doc.project = std::move(changed);
                        e.doc.bumpRevision();
                        e.refreshBrowserCaches(true);
                    });
                };
            }
            if (ImGui::MenuItem(isHud ? "Clear global HUD" : "Set as global HUD", nullptr, isHud)) {
                pending = [&e, path, isHud] {
                    attempt(e, [&] {
                        e.doc.setHudScene(isHud ? std::string() : path);
                        e.refreshBrowserCaches(true);
                    });
                };
            }
            if (parentFolderOf(path) != "scenes") {
                if (ImGui::MenuItem("Move to root (scenes/)")) {
                    pending = [&e, path] {
                        attempt(e, [&] {
                            e.doc.moveScene(path, "scenes");
                            e.refreshBrowserCaches(true);
                        });
                    };
                }
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        ImGui::TableNextColumn();
        std::string role;
        if (isCurrent) role += "Open";
        if (isStartup) role += (role.empty() ? "" : ", ") + std::string("Startup");
        if (isHud) role += (role.empty() ? "" : ", ") + std::string("HUD");
        if (!role.empty()) ImGui::TextUnformatted(role.c_str());
        else ImGui::TextDisabled("Scene");
    };

    if (ImGui::BeginTable("scenes", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Scene");
        ImGui::TableSetupColumn("Role", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7.5f);
        ImGui::TableHeadersRow();

        if (!filter.empty() || viewMode == 1) {
            for (const std::string& path : scenes)
                if (matchesFilter(path, filter)) drawSceneRow(path, true);
        } else {
            std::vector<std::size_t> indices(scenes.size());
            for (std::size_t i = 0; i < scenes.size(); i++) indices[i] = i;
            const FolderTreeNode tree = buildFolderTree("scenes", e.cachedSceneFolders, indices, [&](std::size_t idx) { return scenes[idx]; });

            std::function<void(const FolderTreeNode&)> drawNode = [&](const FolderTreeNode& node) {
                const bool isRoot = node.fullPath == "scenes";
                const std::size_t count = countSubtreeItems(node);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(node.fullPath.c_str());

                if (expandRequest != 0) ImGui::SetNextItemOpen(expandRequest > 0);
                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
                if (e.selectedSceneFolder == node.fullPath) flags |= ImGuiTreeNodeFlags_Selected;

                const std::string label = "[F] " + node.label + " (" + std::to_string(count) + ")";
                const bool open = ImGui::TreeNodeEx("sfolder", flags, "%s", label.c_str());
                if (ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) e.selectedSceneFolder = node.fullPath;

                if (ImGui::BeginDragDropTarget()) {
                    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("scene_path")) {
                        const std::string moved(static_cast<const char*>(p->Data));
                        const std::string targetFolder = node.fullPath;
                        pending = [&e, moved, targetFolder] {
                            attempt(e, [&] {
                                e.doc.moveScene(moved, targetFolder);
                                e.refreshBrowserCaches(true);
                            });
                        };
                    }
                    ImGui::EndDragDropTarget();
                }
                if (ImGui::BeginPopupContextItem("sfcontext")) {
                    if (ImGui::MenuItem("New 2D scene here...")) {
                        newSceneFolder = node.fullPath;
                        newSceneName.clear();
                        newSceneKind = 0;
                        askNewScene = true;
                    }
                    if (ImGui::MenuItem("New 3D scene here...")) {
                        newSceneFolder = node.fullPath;
                        newSceneName.clear();
                        newSceneKind = 1;
                        askNewScene = true;
                    }
                    if (ImGui::MenuItem("New global HUD here...")) {
                        newSceneFolder = node.fullPath;
                        newSceneName.clear();
                        newSceneKind = 2;
                        askNewScene = true;
                    }
                    if (ImGui::MenuItem("New subfolder...")) {
                        newFolderParent = node.fullPath;
                        newFolderName.clear();
                        askNewFolder = true;
                    }
                    if (!isRoot) {
                        ImGui::Separator();
                        ImGui::BeginDisabled(count > 0);
                        if (ImGui::MenuItem("Delete empty folder")) {
                            const std::string dir = node.fullPath;
                            pending = [&e, dir] {
                                attempt(e, [&] {
                                    e.doc.project.deleteEmptySceneFolder(dir);
                                    e.refreshBrowserCaches(true);
                                });
                            };
                        }
                        ImGui::EndDisabled();
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopID();
                ImGui::TableNextColumn();
                ImGui::TextDisabled("Folder");

                if (open) {
                    for (const auto& child : node.children) drawNode(child);
                    for (const std::size_t idx : node.items) drawSceneRow(scenes[idx], false);
                    ImGui::TreePop();
                }
            };
            drawNode(tree);
        }
        ImGui::EndTable();
    }

    if (pending) pending();
    if (askNewFolder) ImGui::OpenPopup("New scene folder");
    if (ImGui::BeginPopupModal("New scene folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextDisabled("Parent: %s", newFolderParent.c_str());
        ImGui::InputText("Name", &newFolderName);
        ImGui::BeginDisabled(newFolderName.empty());
        if (ImGui::Button("Create")) {
            attempt(e, [&] {
                e.selectedSceneFolder = e.doc.project.createSceneFolder(newFolderParent, newFolderName);
                e.refreshBrowserCaches(true);
            });
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (askNewScene) ImGui::OpenPopup("New scene in folder");
    if (ImGui::BeginPopupModal("New scene in folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextDisabled("Folder: %s", newSceneFolder.c_str());
        ImGui::InputText("Name", &newSceneName);
        if (ImGui::RadioButton("2D", newSceneKind == 0)) newSceneKind = 0;
        ImGui::SameLine();
        if (ImGui::RadioButton("3D", newSceneKind == 1)) newSceneKind = 1;
        ImGui::SameLine();
        if (ImGui::RadioButton("Global HUD", newSceneKind == 2)) newSceneKind = 2;
        ImGui::BeginDisabled(newSceneName.empty());
        if (ImGui::Button("Create")) {
            const std::string name = newSceneName;
            const std::string folder = newSceneFolder;
            const int kind = newSceneKind;
            e.guarded([&e, name, kind, folder] {
                if (kind == 2) {
                    try {
                        e.doc.newHudScene(folder, name);
                        e.openScene(e.doc.scenePath);
                        e.view2D = true;
                    } catch (const std::exception& error) {
                        e.log(error.what());
                    }
                } else {
                    e.newScene(name, kind == 0, folder);
                }
            });
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
}

} // namespace p2e
