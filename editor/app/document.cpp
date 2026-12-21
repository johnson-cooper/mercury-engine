#include "document.hpp"

#include <algorithm>
#include <map>
#include <nlohmann/json.hpp>

#include "cook.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {
constexpr std::size_t kUndoLimit = 200;
using Json = nlohmann::ordered_json;

Json gameDataJson(const std::string& text)
{
    return text.empty() ? Json{{"items", Json::array()}, {"quests", Json::array()}, {"dialogues", Json::array()}}
                        : Json::parse(text);
}

// Moving nodes keeps all links aimed at the same authored records. Deleting a
// linked node clears that link to end the conversation at its source.
void remapNodeLinks(Json& nodes, std::size_t from, std::optional<std::size_t> to)
{
    const auto remap = [&](Json& record) {
        const auto link = record.find("next");
        if (link == record.end() || !link->is_number_unsigned()) return;
        const auto old = link->get<std::size_t>();
        if (old == from) {
            *link = to ? Json(*to) : Json(nullptr);
        } else if (old > from && (!to || old <= *to)) {
            *link = old - 1;
        } else if (to && old >= *to && old < from) {
            *link = old + 1;
        }
    };
    for (auto& node : nodes) {
        remap(node);
        const auto options = node.find("choices");
        if (options != node.end())
            for (auto& choice : *options) remap(choice);
    }
}
}

void GameDataDocument::open(const fs::path& root)
{
    const auto file = root / "data/game.p2data";
    const bool present = fs::exists(file);
    const auto source = present ? readFile(file) : std::string();
    file_ = file;
    source_ = saved_ = source;
    undo_.clear();
    redo_.clear();
    ++revision_;
    validate();
    if (present && source.empty()) diagnostic_ = "data/game.p2data: Expected a JSON object.";
}

void GameDataDocument::validate()
{
    diagnostic_.clear();
    if (source_.empty()) return;
    try {
        validateGameData(source_);
    } catch (const std::exception& e) {
        diagnostic_ = e.what();
    }
}

void GameDataDocument::save()
{
    if (!dirty()) return;
    if (source_.empty()) {
        fs::remove(file_);
    } else {
        fs::create_directories(file_.parent_path());
        writeFileAtomic(file_, source_);
    }
    saved_ = source_;
}

void GameDataDocument::discard()
{
    source_ = saved_;
    undo_.clear();
    redo_.clear();
    ++revision_;
    validate();
}

void GameDataDocument::change(std::string source)
{
    if (source == source_) return;
    undo_.push_back(std::move(source_));
    if (undo_.size() > kUndoLimit) undo_.erase(undo_.begin());
    redo_.clear();
    source_ = std::move(source);
    ++revision_;
    validate();
}

void GameDataDocument::replace(const std::string& path, const std::string& json)
{
    auto value = Json::parse(json);
    if (path.empty()) {
        change(value.dump(2) + "\n");
        return;
    }
    auto root = gameDataJson(source_);
    root[Json::json_pointer(path)] = std::move(value);
    change(root.dump(2) + "\n");
}

void GameDataDocument::append(const std::string& path, const std::string& json)
{
    auto root = gameDataJson(source_);
    auto& array = root[Json::json_pointer(path)];
    if (array.is_null()) array = Json::array();
    array.push_back(Json::parse(json));
    change(root.dump(2) + "\n");
}

void GameDataDocument::remove(const std::string& path, std::size_t index)
{
    auto root = gameDataJson(source_);
    auto& array = root.at(Json::json_pointer(path));
    array.erase(index);
    if (path.ends_with("/nodes")) remapNodeLinks(array, index, std::nullopt);
    change(root.dump(2) + "\n");
}

void GameDataDocument::move(const std::string& path, std::size_t from, std::size_t to)
{
    auto root = gameDataJson(source_);
    auto& array = root.at(Json::json_pointer(path));
    if (from == to || from >= array.size() || to >= array.size()) return;
    auto value = std::move(array.at(from));
    array.erase(from);
    array.insert(array.begin() + static_cast<std::ptrdiff_t>(to), std::move(value));
    if (path.ends_with("/nodes")) remapNodeLinks(array, from, to);
    change(root.dump(2) + "\n");
}

void GameDataDocument::undo()
{
    if (!canUndo()) return;
    redo_.push_back(std::move(source_));
    source_ = std::move(undo_.back());
    undo_.pop_back();
    ++revision_;
    validate();
}

void GameDataDocument::redo()
{
    if (!canRedo()) return;
    undo_.push_back(std::move(source_));
    source_ = std::move(redo_.back());
    redo_.pop_back();
    ++revision_;
    validate();
}

void Document::open(const fs::path& projectFile)
{
    Project loaded = loadProject(projectFile);
    Scene loadedScene = loadScene(loaded); // load both before changing state
    notice = migrateProject(loaded);
    gameData.open(loaded.root);
    project = std::move(loaded);
    adopt(std::move(loadedScene), project.startupScene);
}

void Document::adopt(Scene loaded, std::string path)
{
    scene = std::move(loaded);
    scenePath = std::move(path);
    undo_.clear();
    redo_.clear();
    committed_ = saved_ = sceneToJson(scene);
    touched_ = false;
    ++revision_;
}

void Document::openScene(const std::string& path) { adopt(loadScene(project, path), path); }

void Document::newScene(const std::string& name, bool twoD) { newSceneInFolder("scenes", name, twoD); }

std::string Document::newSceneInFolder(const std::string& folder, const std::string& name, bool twoD)
{
    if (name.empty() || name.find_first_of("/\\:*?\"<>|") != std::string::npos || name[0] == '.')
        throw std::runtime_error("A scene name is a plain file name.");
    const std::string cleanFolder = folder.empty() ? "scenes" : folder;
    if (cleanFolder != "scenes" && !cleanFolder.starts_with("scenes/"))
        throw std::runtime_error("Scene folders must be inside scenes/.");
    const std::string path = cleanFolder + "/" + name + ".p2scene";
    const std::u8string u8(path.begin(), path.end());
    if (fs::exists(project.root / fs::path(u8))) throw std::runtime_error(path + " already exists.");
    Scene fresh;
    if (twoD) {
        fresh.clearColor = {92, 160, 232, 255};
    } else {
        fresh = starterScene();
    }
    fresh.name = name;
    saveScene(project, fresh, path);
    adopt(std::move(fresh), path);
    return path;
}

std::string Document::newHudScene(const std::string& folder, const std::string& name)
{
    const std::string path = newSceneInFolder(folder, name, true);
    setHudScene(path);
    return path;
}

std::string Document::moveScene(const std::string& fromPath, const std::string& targetFolder)
{
    const bool movingCurrent = (fromPath == scenePath);
    if (movingCurrent) commit();
    const std::string toPath = project.moveScene(fromPath, targetFolder);
    if (project.startupScene == fromPath || project.hudScene == fromPath) {
        Project changed = project;
        if (changed.startupScene == fromPath) changed.startupScene = toPath;
        if (changed.hudScene == fromPath) changed.hudScene = toPath;
        saveProject(changed);
        project = std::move(changed);
    }
    bool touchedOpen = false;
    for (Entity& e : scene.entities) {
        if (e.trigger && e.trigger->scene == fromPath) {
            e.trigger->scene = toPath;
            touchedOpen = true;
        }
        if (e.script && e.script->scene == fromPath) {
            e.script->scene = toPath;
            touchedOpen = true;
        }
    }
    if (movingCurrent) scenePath = toPath;
    if (touchedOpen) {
        touch();
        commit();
    } else {
        ++revision_;
    }
    return toPath;
}

void Document::makeStartupScene()
{
    Project changed = project;
    changed.startupScene = scenePath;
    saveProject(changed);
    project = std::move(changed);
}

void Document::setHudScene(const std::string& path)
{
    if (!path.empty()) (void)loadScene(project, path); // validates path and JSON
    Project changed = project;
    changed.hudScene = path;
    saveProject(changed);
    project = std::move(changed);
    ++revision_;
}

void Document::save()
{
    commit();
    gameData.save();
    saveScene(project, scene, scenePath);
    saved_ = committed_;
    discardAutosave();
}

void Document::commit()
{
    if (!touched_) return;
    touched_ = false;
    std::string now = sceneToJson(scene);
    if (now == committed_) return;
    undo_.push_back(std::move(committed_));
    if (undo_.size() > kUndoLimit) undo_.erase(undo_.begin());
    redo_.clear();
    committed_ = std::move(now);
}

void Document::restore(const std::string& json)
{
    scene = sceneFromJson(json);
    committed_ = json;
    touched_ = false;
    ++revision_;
}

void Document::undo()
{
    commit();
    if (undo_.empty()) return;
    redo_.push_back(committed_);
    const std::string previous = std::move(undo_.back());
    undo_.pop_back();
    restore(previous);
}

void Document::redo()
{
    commit();
    if (redo_.empty()) return;
    undo_.push_back(committed_);
    const std::string next = std::move(redo_.back());
    redo_.pop_back();
    restore(next);
}

Id Document::add(NewEntity kind, Id parent, Id folder)
{
    Entity e;
    e.id = newId();
    e.parent = parent;
    e.folder = parent ? 0 : (scene.findFolder(folder) ? folder : 0);
    switch (kind) {
    case NewEntity::Empty:
        e.name = "Entity";
        e.transform3d = Transform3D{};
        break;
    case NewEntity::Cube:
        e.name = "Cube";
        e.transform3d = Transform3D{};
        e.mesh = MeshRenderer{};
        break;
    case NewEntity::Sprite:
        e.name = "Sprite";
        e.transform2d = Transform2D{{320, 224}, 0, {1, 1}};
        e.sprite = SpriteRenderer{};
        break;
    case NewEntity::Camera:
        e.name = "Camera";
        e.transform3d = Transform3D{{0, 1.5f, 4}, {-20, 0, 0}, {1, 1, 1}};
        e.camera = Camera{};
        break;
    default: break;
    }
    if (kind >= NewEntity::Tilemap) {
        e.transform2d = Transform2D{{320, 224}, 0, {1, 1}};
        switch (kind) {
        case NewEntity::Tilemap:
            e.name = "Tilemap";
            e.tilemap.emplace();
            e.transform2d->position = {0, 0};
            break;
        case NewEntity::Player:
            e.name = "Player";
            e.sprite = SpriteRenderer{};
            e.sprite->size = {32, 32};
            e.sprite->layer = 10;
            e.player.emplace();
            e.cameraFollow.emplace();
            break;
        case NewEntity::Collectible:
        case NewEntity::Hazard:
        case NewEntity::Goal:
            e.name = kind == NewEntity::Collectible ? "Collectible" : kind == NewEntity::Hazard ? "Hazard" : "Goal";
            e.sprite = SpriteRenderer{};
            e.sprite->size = {24, 24};
            e.trigger.emplace();
            e.trigger->kind = kind == NewEntity::Collectible ? TriggerKind::Collect
                              : kind == NewEntity::Hazard    ? TriggerKind::Hazard
                                                             : TriggerKind::Goal;
            break;
        case NewEntity::Paragraph:
            e.name = "Paragraph";
            e.text.emplace();
            e.text->text = "Line 1\nLine 2";
            e.text->size = 14;
            e.text->wrapWidth = 320;
            e.text->multiline = true;
            break;
        default:
            e.name = "Text";
            e.text.emplace();
            break;
        }
    }
    const Id id = e.id;
    scene.entities.push_back(std::move(e));
    touch();
    commit();
    return id;
}

bool Document::isDescendant(Id id, Id ancestor) const
{
    std::size_t steps = 0;
    for (const Entity* e = scene.find(id); e && e->parent && steps++ <= scene.entities.size(); e = scene.find(e->parent))
        if (e->parent == ancestor) return true;
    return false;
}

void Document::remove(Id id)
{
    removeMany({id});
}

void Document::removeMany(const std::vector<Id>& ids)
{
    std::vector<Id> doomed;
    for (const Id id : ids) {
        if (!scene.find(id)) continue;
        doomed.push_back(id);
        for (const auto& e : scene.entities)
            if (isDescendant(e.id, id)) doomed.push_back(e.id);
    }
    if (doomed.empty()) return;
    std::erase_if(scene.entities, [&](const Entity& e) { return std::find(doomed.begin(), doomed.end(), e.id) != doomed.end(); });
    touch();
    commit();
}

Id Document::duplicate(Id id)
{
    const auto copies = duplicateMany({id});
    return copies.empty() ? 0 : copies.front();
}

std::vector<Id> Document::duplicateMany(const std::vector<Id>& ids)
{
    std::vector<Id> roots;
    for (const Id id : ids) {
        if (!scene.find(id)) continue;
        if (std::find(roots.begin(), roots.end(), id) != roots.end()) continue;
        bool hasSelectedAncestor = false;
        for (const Id other : ids)
            if (other != id && isDescendant(id, other)) {
                hasSelectedAncestor = true;
                break;
            }
        if (!hasSelectedAncestor) roots.push_back(id);
    }
    std::vector<Id> created;
    for (const Id id : roots) created.push_back(copySubtree(id));
    if (!created.empty()) {
        touch();
        commit();
    }
    return created;
}

Id Document::copySubtree(Id id)
{
    std::map<Id, Id> renamed;
    std::vector<Entity> copies;
    for (const auto& e : scene.entities) {
        if (e.id != id && !isDescendant(e.id, id)) continue;
        renamed[e.id] = newId();
        copies.push_back(e);
    }
    const bool instance = !scene.find(id)->prefab.empty();
    const auto remap = [&](Id& target) {
        if (const auto it = renamed.find(target); it != renamed.end()) target = it->second;
    };
    for (auto& c : copies) {
        if (c.id == id) c.name += " copy";
        c.id = renamed.at(c.id);
        remap(c.parent);
        if (c.trigger) remap(c.trigger->target); // references inside the copy stay inside it
        if (c.script) remap(c.script->target);
        if (c.chaseCamera) remap(c.chaseCamera->target);
        if (!instance) c.prefabPart = false; // a copy taken out of an instance is the user's own
    }
    scene.entities.insert(scene.entities.end(), copies.begin(), copies.end());
    return renamed.at(id);
}

void Document::makePrefab(Id id, const std::string& name)
{
    const std::string path = savePrefab(project, scene, id, name);
    scene.find(id)->prefab = path;
    for (auto& e : scene.entities)
        if (isDescendant(e.id, id)) e.prefabPart = true;
    touch();
    commit();
}

Id Document::addPrefab(const std::string& path, Id parent)
{
    const Id id = instantiatePrefab(scene, loadPrefab(project, path), path, parent);
    touch();
    commit();
    return id;
}

int Document::applyToPrefab(Id instance)
{
    const Entity* e = scene.find(instance);
    if (!e || e->prefab.empty()) throw std::runtime_error("That entity is not a prefab instance.");
    const std::string path = e->prefab;
    const auto slash = path.find_last_of('/');
    savePrefab(project, scene, instance, path.substr(slash + 1, path.find_last_of('.') - slash - 1));
    return updateFromPrefab(path);
}

int Document::updateFromPrefab(const std::string& path)
{
    const int count = updateInstances(scene, loadPrefab(project, path), path);
    touch();
    commit();
    return count;
}

void Document::makePool(Id id, int copies)
{
    Entity* original = scene.find(id);
    if (!original) return;
    if (original->tag.empty()) original->tag = original->name;
    original->enabled = false;
    const std::string name = original->name;
    const std::string prefab = original->prefab;
    const Id parent = original->parent;
    for (int i = 0; i < copies; i++) {
        const Id copy = copySubtree(id); // may move `original`
        Entity* added = scene.find(copy);
        added->name = name + " " + std::to_string(i + 2);
        added->prefab = prefab;
        added->parent = parent;
    }
    touch();
    commit();
}

bool Document::reparent(Id id, Id parent)
{
    Entity* e = scene.find(id);
    if (!e || id == parent || (parent && (!scene.find(parent) || isDescendant(parent, id)))) return false;
    if (e->parent != parent) e->joint.clear(); // it names a joint of the old parent's skin
    e->parent = parent;
    if (parent) e->folder = 0;
    touch();
    commit();
    return true;
}

bool Document::isFolderDescendant(Id id, Id ancestor) const
{
    std::size_t steps = 0;
    for (const SceneFolder* f = scene.findFolder(id); f && f->parent && steps++ <= scene.folders.size(); f = scene.findFolder(f->parent))
        if (f->parent == ancestor) return true;
    return false;
}

Id Document::addFolder(Id parentFolder, const std::string& name)
{
    SceneFolder f;
    f.id = newId();
    f.parent = scene.findFolder(parentFolder) ? parentFolder : 0;
    f.name = name.empty() ? "Folder" : name;
    const Id id = f.id;
    scene.folders.push_back(std::move(f));
    touch();
    commit();
    return id;
}

bool Document::renameFolder(Id id, const std::string& name)
{
    SceneFolder* f = scene.findFolder(id);
    if (!f || name.empty()) return false;
    f->name = name;
    touch();
    commit();
    return true;
}

bool Document::reparentFolder(Id id, Id parentFolder)
{
    SceneFolder* f = scene.findFolder(id);
    if (!f || id == parentFolder || (parentFolder && (!scene.findFolder(parentFolder) || isFolderDescendant(parentFolder, id))))
        return false;
    f->parent = parentFolder;
    touch();
    commit();
    return true;
}

bool Document::moveEntityToFolder(Id id, Id folderId)
{
    return moveEntitiesToFolder({id}, folderId);
}

bool Document::moveEntitiesToFolder(const std::vector<Id>& ids, Id folderId)
{
    if (folderId && !scene.findFolder(folderId)) return false;
    bool changed = false;
    for (const Id id : ids) {
        Entity* e = scene.find(id);
        if (!e) continue;
        bool hasSelectedAncestor = false;
        for (const Id other : ids)
            if (other != id && isDescendant(id, other)) {
                hasSelectedAncestor = true;
                break;
            }
        if (hasSelectedAncestor) continue;
        if (e->parent != 0) e->joint.clear();
        e->parent = 0;
        e->folder = folderId;
        changed = true;
    }
    if (!changed) return false;
    touch();
    commit();
    return true;
}

bool Document::reparentMany(const std::vector<Id>& ids, Id parent)
{
    if (parent && !scene.find(parent)) return false;
    bool changed = false;
    for (const Id id : ids) {
        Entity* e = scene.find(id);
        if (!e || id == parent || (parent && isDescendant(parent, id))) continue;
        bool hasSelectedAncestor = false;
        for (const Id other : ids)
            if (other != id && isDescendant(id, other)) {
                hasSelectedAncestor = true;
                break;
            }
        if (hasSelectedAncestor) continue;
        if (e->parent != parent) e->joint.clear();
        e->parent = parent;
        if (parent) e->folder = 0;
        changed = true;
    }
    if (!changed) return false;
    touch();
    commit();
    return true;
}

void Document::removeFolder(Id id, bool deleteContents)
{
    SceneFolder* target = scene.findFolder(id);
    if (!target) return;
    const Id parentFolder = target->parent;
    if (!deleteContents) {
        for (auto& f : scene.folders)
            if (f.parent == id) f.parent = parentFolder;
        for (auto& e : scene.entities)
            if (e.folder == id) e.folder = parentFolder;
        std::erase_if(scene.folders, [id](const SceneFolder& f) { return f.id == id; });
    } else {
        std::vector<Id> doomedFolders{id};
        for (const auto& f : scene.folders)
            if (isFolderDescendant(f.id, id)) doomedFolders.push_back(f.id);
        std::vector<Id> doomedEntities;
        for (const auto& e : scene.entities)
            if (!e.parent && std::find(doomedFolders.begin(), doomedFolders.end(), e.folder) != doomedFolders.end())
                doomedEntities.push_back(e.id);
        const std::size_t rootCount = doomedEntities.size();
        for (const auto& e : scene.entities)
            for (std::size_t i = 0; i < rootCount; i++)
                if (isDescendant(e.id, doomedEntities[i])) {
                    doomedEntities.push_back(e.id);
                    break;
                }
        std::erase_if(scene.entities,
                      [&](const Entity& e) { return std::find(doomedEntities.begin(), doomedEntities.end(), e.id) != doomedEntities.end(); });
        std::erase_if(scene.folders,
                      [&](const SceneFolder& f) { return std::find(doomedFolders.begin(), doomedFolders.end(), f.id) != doomedFolders.end(); });
    }
    touch();
    commit();
}

Id Document::groupInEmpty(Id id)
{
    return groupManyInEmpty({id});
}

Id Document::groupManyInEmpty(const std::vector<Id>& ids)
{
    std::vector<Id> roots;
    for (const Id id : ids) {
        if (!scene.find(id)) continue;
        if (std::find(roots.begin(), roots.end(), id) != roots.end()) continue;
        bool hasSelectedAncestor = false;
        for (const Id other : ids)
            if (other != id && isDescendant(id, other)) {
                hasSelectedAncestor = true;
                break;
            }
        if (!hasSelectedAncestor) roots.push_back(id);
    }
    if (roots.empty()) return 0;
    const Entity* first = scene.find(roots.front());
    const Id commonParent = std::all_of(roots.begin(), roots.end(), [&](Id r) { return scene.find(r)->parent == first->parent; })
                                ? first->parent
                                : 0;
    const Id commonFolder =
        commonParent == 0 && std::all_of(roots.begin(), roots.end(), [&](Id r) { return scene.find(r)->folder == first->folder; })
            ? first->folder
            : 0;
    const bool twoD = std::all_of(roots.begin(), roots.end(), [&](Id r) { return scene.find(r)->is2D(); });
    Entity group;
    group.id = newId();
    group.parent = commonParent;
    group.folder = commonParent ? 0 : commonFolder;
    group.name = roots.size() == 1 ? (first->name + " group") : "Group";
    if (twoD) group.transform2d = Transform2D{{0, 0}, 0, {1, 1}};
    else group.transform3d = Transform3D{};
    const Id groupId = group.id;
    scene.entities.push_back(std::move(group));
    for (const Id r : roots) {
        Entity* child = scene.find(r);
        child->joint.clear();
        child->parent = groupId;
        child->folder = 0;
    }
    touch();
    commit();
    return groupId;
}

fs::path Document::autosavePath() const
{
    fs::path file = project.root / fs::path(std::u8string(scenePath.begin(), scenePath.end()));
    file += ".autosave";
    return file;
}

void Document::autosave() const
{
    if (sceneDirty()) writeFileAtomic(autosavePath(), sceneToJson(scene));
}

bool Document::hasAutosave() const { return fs::exists(autosavePath()); }

void Document::recover()
{
    Scene recovered = sceneFromJson(readFile(autosavePath()));
    commit();
    scene = std::move(recovered);
    touch();
    commit();
}

void Document::discardAutosave() const
{
    std::error_code ec;
    fs::remove(autosavePath(), ec);
}

} // namespace p2e
