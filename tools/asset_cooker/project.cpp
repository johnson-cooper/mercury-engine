#include "project.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using json = nlohmann::ordered_json;

namespace p2e {
namespace {

constexpr int kVersion = 1;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

json parse(const std::string& text, const char* format)
{
    json j;
    try {
        j = json::parse(text);
    } catch (const json::exception& e) {
        fail(std::string("Not valid JSON: ") + e.what());
    }
    if (!j.is_object() || j.value("format", "") != format) fail(std::string("Not a ") + format + " file.");
    if (j.value("version", 0) != kVersion) fail(std::string("Unsupported ") + format + " version.");
    return j;
}

std::string extensionOf(const fs::path& p)
{
    std::string e = p.extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e;
}

std::optional<AssetType> typeOf(const fs::path& p)
{
    const std::string e = extensionOf(p);
    if (e == ".png" || e == ".bmp" || e == ".tga" || e == ".jpg" || e == ".jpeg") return AssetType::Texture;
    if (e == ".obj") return AssetType::Mesh;
    return std::nullopt;
}

} // namespace

Entity* Scene::find(Id id)
{
    for (auto& e : entities)
        if (e.id == id) return &e;
    return nullptr;
}

const Entity* Scene::find(Id id) const { return const_cast<Scene*>(this)->find(id); }

const Asset* Project::findAsset(Id id) const
{
    for (const auto& a : assets)
        if (a.id == id) return &a;
    return nullptr;
}

Id newId()
{
    static std::mt19937_64 rng{std::random_device{}()};
    Id id = 0;
    while (id < 256) id = rng();
    return id;
}

std::string idToString(Id id)
{
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(id));
    return buf;
}

Id idFromString(const std::string& text)
{
    if (text.size() != 16 || text.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) fail("Invalid ID: " + text);
    return std::stoull(text, nullptr, 16);
}

std::string readFile(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) fail("Cannot open " + file.string());
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

void writeFileAtomic(const fs::path& file, const std::string& bytes)
{
    const fs::path tmp = file.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.flush();
        if (!out) fail("Cannot write " + tmp.string());
    }
    std::error_code ec;
    fs::rename(tmp, file, ec);
    if (ec) fail("Cannot replace " + file.string() + ": " + ec.message());
}

std::string sceneToJson(const Scene& scene)
{
    json j = {{"format", "p2scene"}, {"version", kVersion}, {"name", scene.name}, {"clearColor", scene.clearColor}};
    j["entities"] = json::array();
    for (const auto& e : scene.entities) {
        json o = {{"id", idToString(e.id)}, {"name", e.name}};
        if (e.parent) o["parent"] = idToString(e.parent);
        if (!e.enabled) o["enabled"] = false;
        json c = json::object();
        if (const auto& t = e.transform3d) c["transform3d"] = {{"position", t->position}, {"rotation", t->rotation}, {"scale", t->scale}};
        if (const auto& t = e.transform2d) c["transform2d"] = {{"position", t->position}, {"rotation", t->rotation}, {"scale", t->scale}};
        if (const auto& v = e.camera) c["camera"] = {{"fovY", v->fovY}, {"near", v->nearZ}, {"far", v->farZ}};
        if (const auto& v = e.mesh) c["meshRenderer"] = {{"mesh", idToString(v->mesh)}, {"texture", idToString(v->texture)}, {"color", v->color}};
        if (const auto& v = e.sprite) c["spriteRenderer"] = {{"texture", idToString(v->texture)}, {"size", v->size}, {"color", v->color}, {"layer", v->layer}};
        if (const auto& v = e.spin) c["spin"] = {{"degreesPerSecond", v->degreesPerSecond}};
        o["components"] = std::move(c);
        j["entities"].push_back(std::move(o));
    }
    return j.dump(2) + "\n";
}

Scene sceneFromJson(const std::string& text)
{
    const json j = parse(text, "p2scene");
    Scene scene;
    try {
        scene.name = j.value("name", scene.name);
        scene.clearColor = j.value("clearColor", scene.clearColor);
        for (const auto& o : j.at("entities")) {
            Entity e;
            e.id = idFromString(o.at("id").get<std::string>());
            if (e.id == 0 || scene.find(e.id)) fail("Duplicate or zero entity ID.");
            e.name = o.value("name", "Entity");
            if (o.contains("parent")) e.parent = idFromString(o.at("parent").get<std::string>());
            e.enabled = o.value("enabled", true);
            const json c = o.value("components", json::object());
            for (const char* key : {"transform3d", "transform2d"}) {
                if (!c.contains(key)) continue;
                const json& v = c.at(key);
                if (std::string(key) == "transform3d") {
                    Transform3D t;
                    t.position = v.value("position", t.position);
                    t.rotation = v.value("rotation", t.rotation);
                    t.scale = v.value("scale", t.scale);
                    e.transform3d = t;
                } else {
                    Transform2D t;
                    t.position = v.value("position", t.position);
                    t.rotation = v.value("rotation", t.rotation);
                    t.scale = v.value("scale", t.scale);
                    e.transform2d = t;
                }
            }
            if (c.contains("camera")) {
                const json& v = c.at("camera");
                Camera cam;
                cam.fovY = v.value("fovY", cam.fovY);
                cam.nearZ = v.value("near", cam.nearZ);
                cam.farZ = v.value("far", cam.farZ);
                e.camera = cam;
            }
            if (c.contains("meshRenderer")) {
                const json& v = c.at("meshRenderer");
                MeshRenderer m;
                if (v.contains("mesh")) m.mesh = idFromString(v.at("mesh").get<std::string>());
                if (v.contains("texture")) m.texture = idFromString(v.at("texture").get<std::string>());
                m.color = v.value("color", m.color);
                e.mesh = m;
            }
            if (c.contains("spriteRenderer")) {
                const json& v = c.at("spriteRenderer");
                SpriteRenderer s;
                if (v.contains("texture")) s.texture = idFromString(v.at("texture").get<std::string>());
                s.size = v.value("size", s.size);
                s.color = v.value("color", s.color);
                s.layer = v.value("layer", s.layer);
                e.sprite = s;
            }
            if (c.contains("spin")) {
                Spin s;
                s.degreesPerSecond = c.at("spin").value("degreesPerSecond", s.degreesPerSecond);
                e.spin = s;
            }
            scene.entities.push_back(std::move(e));
        }
    } catch (const json::exception& e) {
        fail(std::string("Malformed scene: ") + e.what());
    }
    return scene;
}

void saveScene(const Project& project, const Scene& scene)
{
    const fs::path file = project.root / project.startupScene;
    fs::create_directories(file.parent_path());
    writeFileAtomic(file, sceneToJson(scene));
}

Scene loadScene(const Project& project) { return sceneFromJson(readFile(project.root / project.startupScene)); }

void saveProject(const Project& project)
{
    const json j = {{"format", "p2proj"}, {"version", kVersion}, {"name", project.name}, {"startupScene", project.startupScene}};
    writeFileAtomic(project.root / "project.p2proj", j.dump(2) + "\n");
}

void Project::scanAssets()
{
    assets = {
        {kBuiltinCube, AssetType::Mesh, "Cube (built-in)", {}},
        {kBuiltinChecker, AssetType::Texture, "Checker (built-in)", {}},
        {kBuiltinBadge, AssetType::Texture, "Badge (built-in)", {}},
    };
    const fs::path dir = root / "assets";
    if (!fs::exists(dir)) return;
    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(dir))
        if (entry.is_regular_file() && typeOf(entry.path())) files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        const fs::path meta = file.string() + ".meta";
        if (!fs::exists(meta)) continue;
        try {
            const Id id = idFromString(json::parse(readFile(meta)).at("id").get<std::string>());
            if (id >= 256 && !findAsset(id)) assets.push_back({id, *typeOf(file), file.filename().string(), fs::relative(file, root)});
        } catch (const std::exception&) {
            // A broken sidecar leaves the asset unlisted; references then report it missing.
        }
    }
}

Id Project::importAsset(const fs::path& source)
{
    if (!typeOf(source)) fail("Unsupported asset type: " + source.extension().string());
    if (!fs::is_regular_file(source)) fail("No such file: " + source.string());
    const fs::path dir = root / "assets";
    fs::create_directories(dir);
    fs::path target = dir / source.filename();
    for (int n = 2; fs::exists(target); n++)
        target = dir / (source.stem().string() + "_" + std::to_string(n) + source.extension().string());
    fs::copy_file(source, target);
    const Id id = newId();
    writeFileAtomic(target.string() + ".meta", json{{"id", idToString(id)}}.dump(2) + "\n");
    scanAssets();
    return id;
}

Project loadProject(const fs::path& projectFile)
{
    const json j = parse(readFile(projectFile), "p2proj");
    Project p;
    p.root = fs::absolute(projectFile).parent_path();
    p.name = j.value("name", p.name);
    p.startupScene = j.value("startupScene", p.startupScene);
    const fs::path scene(p.startupScene);
    if (scene.is_absolute() || p.startupScene.find("..") != std::string::npos) fail("startupScene must stay inside the project.");
    p.scanAssets();
    return p;
}

Scene starterScene()
{
    Scene s;
    Entity camera;
    camera.id = newId();
    camera.name = "Camera";
    camera.transform3d = Transform3D{{0, 1.5f, 4}, {-20, 0, 0}, {1, 1, 1}};
    camera.camera = Camera{};
    Entity cube;
    cube.id = newId();
    cube.name = "Cube";
    cube.transform3d = Transform3D{{0, 0, 0}, {0, 30, 0}, {1.5f, 1.5f, 1.5f}};
    cube.mesh = MeshRenderer{};
    cube.spin = Spin{};
    Entity sprite;
    sprite.id = newId();
    sprite.name = "Badge";
    sprite.transform2d = Transform2D{{80, 80}, 0, {1, 1}};
    sprite.sprite = SpriteRenderer{};
    s.entities = {camera, cube, sprite};
    return s;
}

Project createProject(const fs::path& folder, const std::string& name)
{
    if (fs::exists(folder / "project.p2proj")) fail("A project already exists in " + folder.string());
    fs::create_directories(folder / "assets");
    Project p;
    p.root = fs::absolute(folder);
    p.name = name;
    saveProject(p);
    saveScene(p, starterScene());
    writeFileAtomic(p.root / ".gitignore", ".build/\n*.tmp\n*.autosave\n");
    p.scanAssets();
    return p;
}

} // namespace p2e
