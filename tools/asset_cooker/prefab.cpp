// Prefabs: an entity and its children saved as prefabs/<name>.p2prefab, in the
// scene format. Instances are ordinary entities, so cooking needs nothing
// special and scene files stay readable.
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>

#include "project.hpp"

namespace p2e {
namespace {

namespace fs = std::filesystem;

[[noreturn]] void refuse(const std::string& why) { throw std::runtime_error(why); }

fs::path prefabPath(const Project& project, const std::string& path)
{
    const fs::path relative = fs::path(std::u8string(path.begin(), path.end())).lexically_normal();
    if (relative.empty() || relative.has_root_path() || *relative.begin() == fs::path(".."))
        refuse("A prefab path must stay inside the project: " + path);
    return project.root / relative;
}

// The same instance and prefab entity always give the same ID, so updating an
// instance keeps the references that point into it.
Id derived(Id instance, Id part)
{
    std::uint64_t h = 14695981039346656037ull;
    for (const std::uint64_t value : {instance, part})
        for (int i = 0; i < 8; i++) h = (h ^ ((value >> (i * 8)) & 0xFF)) * 1099511628211ull;
    return h > 255 ? h : h + 256;
}

std::vector<Id> subtree(const Scene& scene, Id root)
{
    std::vector<Id> out{root};
    for (std::size_t i = 0; i < out.size(); i++)
        for (const auto& e : scene.entities)
            if (e.parent == out[i] && std::find(out.begin(), out.end(), e.id) == out.end()) out.push_back(e.id);
    return out;
}

// The prefab's entities as they appear in an instance rooted at `rootId`.
std::vector<Entity> expand(const Scene& prefab, Id rootId)
{
    if (prefab.entities.empty() || prefab.entities.front().parent) refuse("The prefab is empty or damaged.");
    std::map<Id, Id> ids;
    for (const auto& e : prefab.entities) ids[e.id] = derived(rootId, e.id);
    ids[prefab.entities.front().id] = rootId;
    const auto remap = [&](Id& id) {
        if (const auto it = ids.find(id); it != ids.end()) id = it->second;
    };
    std::vector<Entity> out = prefab.entities;
    for (std::size_t i = 0; i < out.size(); i++) {
        Entity& e = out[i];
        remap(e.id);
        remap(e.parent);
        if (e.trigger) remap(e.trigger->target);
        if (e.script) remap(e.script->target);
        if (e.chaseCamera) remap(e.chaseCamera->target);
        e.prefab.clear();
        e.prefabPart = i > 0;
    }
    return out;
}

} // namespace

Scene extractPrefab(const Scene& scene, Id root)
{
    const Entity* top = scene.find(root);
    if (!top) refuse("Choose an entity to make a prefab from.");
    Scene out;
    out.name = top->name;
    for (const Id id : subtree(scene, root)) {
        Entity e = *scene.find(id);
        if (id == root) {
            e.parent = 0;
            e.joint.clear(); // placement, which each instance keeps for itself
        }
        e.folder = 0;
        e.prefab.clear();
        e.prefabPart = false;
        out.entities.push_back(std::move(e));
    }
    return out;
}

Id instantiatePrefab(Scene& scene, const Scene& prefab, const std::string& path, Id parent)
{
    const Id root = newId();
    std::vector<Entity> added = expand(prefab, root);
    added.front().parent = parent;
    added.front().prefab = path;
    scene.entities.insert(scene.entities.end(), added.begin(), added.end());
    return root;
}

int updateInstances(Scene& scene, const Scene& prefab, const std::string& path)
{
    std::vector<Id> roots;
    for (const auto& e : scene.entities)
        if (e.prefab == path) roots.push_back(e.id);
    for (const Id root : roots) {
        const Entity before = *scene.find(root);
        std::vector<Entity> fresh = expand(prefab, root);

        // An instance keeps its own name, placement and script settings.
        Entity& top = fresh.front();
        top.name = before.name;
        top.parent = before.parent;
        top.joint = before.joint;
        top.enabled = before.enabled;
        top.saved = before.saved;
        top.prefab = path;
        if (top.transform2d && before.transform2d) top.transform2d = before.transform2d;
        if (top.transform3d && before.transform3d) top.transform3d = before.transform3d;
        if (top.script && before.script && top.script->behaviour == before.script->behaviour) {
            top.script = before.script;
            top.savedStateVersion = before.savedStateVersion;
        }

        std::set<Id> replaced{root};
        for (const Id id : subtree(scene, root))
            if (scene.find(id)->prefabPart) replaced.insert(id);
        // Entities the user added under the instance stay; orphans move to its root.
        std::set<Id> remaining;
        for (const auto& e : fresh) remaining.insert(e.id);
        for (auto& e : scene.entities)
            if (!replaced.count(e.id) && replaced.count(e.parent) && !remaining.count(e.parent)) e.parent = root;

        const auto at = std::find_if(scene.entities.begin(), scene.entities.end(), [&](const Entity& e) { return e.id == root; });
        const auto position = std::count_if(scene.entities.begin(), at, [&](const Entity& e) { return !replaced.count(e.id); });
        std::erase_if(scene.entities, [&](const Entity& e) { return replaced.count(e.id) > 0; });
        scene.entities.insert(scene.entities.begin() + position, fresh.begin(), fresh.end());
    }
    return static_cast<int>(roots.size());
}

std::string savePrefab(const Project& project, const Scene& scene, Id root, const std::string& name)
{
    if (name.empty() || name.find_first_of("/\\:*?\"<>|") != std::string::npos || name.front() == '.')
        refuse("A prefab needs a plain file name.");
    const std::string path = "prefabs/" + name + ".p2prefab";
    const fs::path file = prefabPath(project, path);
    fs::create_directories(file.parent_path());
    const std::string text = sceneToJson(extractPrefab(scene, root));
    requireNumbers(text);
    writeFileAtomic(file, text);
    return path;
}

Scene loadPrefab(const Project& project, const std::string& path) { return sceneFromJson(readFile(prefabPath(project, path))); }

std::vector<std::string> prefabFiles(const Project& project)
{
    std::vector<std::string> out;
    const fs::path folder = project.root / "prefabs";
    if (!fs::is_directory(folder)) return out;
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".p2prefab") continue;
        const auto name = entry.path().filename().generic_u8string();
        out.push_back("prefabs/" + std::string(name.begin(), name.end()));
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace p2e
