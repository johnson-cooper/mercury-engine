// The open project and scene, with undo/redo. No UI dependencies.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "project.hpp"

namespace p2e {

enum class NewEntity { Empty, Cube, Sprite, Camera, Tilemap, Player, Collectible, Hazard, Goal, Text, Paragraph };

class GameDataDocument {
public:
    void open(const std::filesystem::path& root);
    void save();
    void discard();
    void replace(const std::string& path, const std::string& json);
    void append(const std::string& path, const std::string& json);
    void remove(const std::string& path, std::size_t index);
    void move(const std::string& path, std::size_t from, std::size_t to);
    void undo();
    void redo();

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool dirty() const { return source_ != saved_; }
    const std::string& source() const { return source_; }
    const std::string& diagnostic() const { return diagnostic_; }
    std::uint64_t revision() const { return revision_; }

private:
    void change(std::string source);
    void validate();
    std::filesystem::path file_;
    std::string source_, saved_, diagnostic_;
    std::vector<std::string> undo_, redo_;
    std::uint64_t revision_ = 0;
};

class Document {
public:
    void open(const std::filesystem::path& projectFile); // loads the startup scene
    void openScene(const std::string& path);             // drops unsaved edits and history
    void newScene(const std::string& name, bool twoD);   // creates scenes/<name>.p2scene
    std::string newSceneInFolder(const std::string& folder, const std::string& name, bool twoD);
    std::string newHudScene(const std::string& folder, const std::string& name);
    std::string moveScene(const std::string& fromPath, const std::string& targetFolder);
    void makeStartupScene();
    void setHudScene(const std::string& path);
    void save();

    Project project;
    GameDataDocument gameData;
    Scene scene;
    std::string notice; // what opening the project changed, if anything
    std::string scenePath; // of `scene`, relative to the project root

    // Call after mutating `scene`; commit() later turns the changes into one undo step.
    void touch() { touched_ = true; ++revision_; }
    void commit();
    void undo();
    void redo();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool sceneDirty() const { return touched_ || committed_ != saved_; }
    bool dirty() const { return sceneDirty() || gameData.dirty(); }
    std::uint64_t revision() const { return revision_; }
    void bumpRevision() { ++revision_; }

    Id add(NewEntity kind, Id parent, Id folder = 0);
    void remove(Id id);              // with descendants
    void removeMany(const std::vector<Id>& ids); // atomic single undo step
    Id duplicate(Id id);             // with descendants
    std::vector<Id> duplicateMany(const std::vector<Id>& ids); // atomic single undo step
    bool reparent(Id id, Id parent); // false if it would create a cycle
    bool reparentMany(const std::vector<Id>& ids, Id parent);
    bool isDescendant(Id id, Id ancestor) const;

    // Editor-only Hierarchy folders (zero runtime cost) and grouping.
    Id addFolder(Id parentFolder = 0, const std::string& name = "Folder");
    bool renameFolder(Id id, const std::string& name);
    bool reparentFolder(Id id, Id parentFolder); // false if it would create a cycle
    bool isFolderDescendant(Id id, Id ancestor) const;
    bool moveEntityToFolder(Id id, Id folderId);
    bool moveEntitiesToFolder(const std::vector<Id>& ids, Id folderId);
    void removeFolder(Id id, bool deleteContents = false);
    Id groupInEmpty(Id id);
    Id groupManyInEmpty(const std::vector<Id>& ids);

    // Prefabs. Each throws std::runtime_error with a readable message.
    void makePrefab(Id id, const std::string& name); // the entity becomes its first instance
    Id addPrefab(const std::string& path, Id parent);
    // Writes the instance back to its prefab, then updates this scene's others.
    int applyToPrefab(Id instance);
    int updateFromPrefab(const std::string& path);
    // Disabled copies for scripts to spawn, all with the entity's tag (its name
    // if it has none). The entity is disabled too: it is one of the pool.
    void makePool(Id id, int copies);

    // Autosave sits beside the scene; recover() replaces the scene with it.
    void autosave() const;
    bool hasAutosave() const;
    void recover();
    void discardAutosave() const;

private:
    Id copySubtree(Id id); // no undo step
    std::filesystem::path autosavePath() const;
    void adopt(Scene loaded, std::string path);
    void restore(const std::string& json);

    std::vector<std::string> undo_, redo_;
    std::string committed_, saved_;
    bool touched_ = false;
    std::uint64_t revision_ = 1;
};

} // namespace p2e
