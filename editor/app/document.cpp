#include "document.hpp"

#include <algorithm>
#include <map>

namespace fs = std::filesystem;

namespace p2e {
namespace {
constexpr std::size_t kUndoLimit = 200;
}

void Document::open(const fs::path& projectFile)
{
    Project loaded = loadProject(projectFile);
    Scene loadedScene = loadScene(loaded); // load both before changing state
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

void Document::newScene(const std::string& name, bool twoD)
{
    if (name.empty() || name.find_first_of("/\\:*?\"<>|") != std::string::npos || name[0] == '.')
        throw std::runtime_error("A scene name is a plain file name.");
    const std::string path = "scenes/" + name + ".p2scene";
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
}

void Document::makeStartupScene()
{
    Project changed = project;
    changed.startupScene = scenePath;
    saveProject(changed);
    project = std::move(changed);
}

void Document::save()
{
    commit();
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

Id Document::add(NewEntity kind, Id parent)
{
    Entity e;
    e.id = newId();
    e.parent = parent;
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
    std::vector<Id> doomed{id};
    for (const auto& e : scene.entities)
        if (isDescendant(e.id, id)) doomed.push_back(e.id);
    std::erase_if(scene.entities, [&](const Entity& e) { return std::find(doomed.begin(), doomed.end(), e.id) != doomed.end(); });
    touch();
    commit();
}

Id Document::duplicate(Id id)
{
    if (!scene.find(id)) return 0;
    std::map<Id, Id> renamed;
    std::vector<Entity> copies;
    for (const auto& e : scene.entities) {
        if (e.id != id && !isDescendant(e.id, id)) continue;
        renamed[e.id] = newId();
        copies.push_back(e);
    }
    for (auto& c : copies) {
        if (c.id == id) c.name += " copy";
        c.id = renamed.at(c.id);
        if (renamed.count(c.parent)) c.parent = renamed.at(c.parent);
    }
    scene.entities.insert(scene.entities.end(), copies.begin(), copies.end());
    touch();
    commit();
    return renamed.at(id);
}

bool Document::reparent(Id id, Id parent)
{
    Entity* e = scene.find(id);
    if (!e || id == parent || (parent && (!scene.find(parent) || isDescendant(parent, id)))) return false;
    e->parent = parent;
    touch();
    commit();
    return true;
}

fs::path Document::autosavePath() const
{
    fs::path file = project.root / fs::path(std::u8string(scenePath.begin(), scenePath.end()));
    file += ".autosave";
    return file;
}

void Document::autosave() const
{
    if (dirty()) writeFileAtomic(autosavePath(), sceneToJson(scene));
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
