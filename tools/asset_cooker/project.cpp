#include "project.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "mesh.hpp"

namespace fs = std::filesystem;
using json = nlohmann::ordered_json;

namespace p2e {
namespace {

constexpr int kVersion = 1;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

// JSON has no NaN or infinity: they are written as null, which no file of ours
// holds otherwise and which would not load again.
bool hasNull(const json& value)
{
    if (value.is_null()) return true;
    if (value.is_object() || value.is_array())
        for (const json& item : value)
            if (hasNull(item)) return true;
    return false;
}

json parse(const std::string& text, const char* format, int newest)
{
    json j;
    try {
        j = json::parse(text);
    } catch (const json::exception& e) {
        fail(std::string("Not valid JSON: ") + e.what());
    }
    if (!j.is_object() || j.value("format", "") != format) fail(std::string("Not a ") + format + " file.");
    const int version = j.contains("version") && j["version"].is_number_integer() ? j["version"].get<int>() : 0;
    if (version > newest)
        fail(std::string("This ") + format + " file was saved by a newer Mercury Engine (format " + std::to_string(version) +
             "); this one reads up to " + std::to_string(newest) + ".");
    if (version < 1) fail(std::string("Unsupported ") + format + " version.");
    return j;
}

bool isDefault(const Environment& e)
{
    const Environment d;
    return e.ambient == d.ambient && e.sunDirection == d.sunDirection && e.sunColor == d.sunColor && e.fogColor == d.fogColor &&
           e.fogStart == d.fogStart && e.fogEnd == d.fogEnd;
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
    if (e == ".obj" || e == ".gltf" || e == ".glb") return AssetType::Mesh;
    if (e == ".wav") return AssetType::Sound;
    if (e == ".ttf") return AssetType::Font;
    return std::nullopt;
}

// A scene path must stay inside the project.
fs::path scenePath(const Project& project, const std::string& path)
{
    const std::string& relative = path.empty() ? project.startupScene : path;
    if (relative.empty() || fs::path(relative).has_root_path() || relative.find("..") != std::string::npos)
        fail("Scene paths must stay inside the project: " + relative);
    return project.root / relative;
}

bool validSegment(const std::string& name)
{
    return !name.empty() && name[0] != '.' && name.find_first_of("/\\:*?\"<>|") == std::string::npos;
}

bool hasHiddenSegment(const fs::path& rel)
{
    for (const auto& part : rel) {
        const auto u = part.u8string();
        if (!u.empty() && u.front() == '.') return true;
    }
    return false;
}

std::string genericUtf8(const fs::path& p)
{
    const auto u = p.generic_u8string();
    return {u.begin(), u.end()};
}

fs::path fromGenericUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

fs::path checkedSubfolder(const Project& project, const char* rootName, const std::string& folder, std::string& normalized)
{
    const std::string rootPrefix = std::string(rootName) + "/";
    if (folder != rootName && !folder.starts_with(rootPrefix))
        fail(std::string("Folder must be inside ") + rootName + "/: " + folder);
    normalized = rootName;
    if (folder.size() > rootPrefix.size()) {
        std::size_t at = rootPrefix.size();
        while (at <= folder.size()) {
            const std::size_t next = folder.find('/', at);
            const std::string seg = folder.substr(at, next == std::string::npos ? std::string::npos : next - at);
            if (!validSegment(seg)) fail("Invalid folder name: " + folder);
            normalized += '/' + seg;
            if (next == std::string::npos) break;
            at = next + 1;
        }
    }
    return project.root / fromGenericUtf8(normalized);
}

std::vector<std::string> listSubfolders(const fs::path& root, const char* rootName)
{
    std::vector<std::string> out;
    const fs::path dir = root / rootName;
    if (!fs::is_directory(dir)) return out;
    for (const auto& entry : fs::recursive_directory_iterator(dir)) {
        if (!entry.is_directory()) continue;
        const fs::path rel = fs::relative(entry.path(), root);
        if (hasHiddenSegment(rel)) continue;
        out.push_back(genericUtf8(rel));
    }
    std::sort(out.begin(), out.end());
    return out;
}

// One line per row of cells, so scene files stay readable and mergeable.
json cellsToJson(const Tilemap& map)
{
    json out = json::array();
    for (int y = 0; y < map.height; y++) {
        std::string row;
        for (int x = 0; x < map.width; x++) row += (x ? " " : "") + std::to_string(map.cell(x, y));
        out.push_back(row);
    }
    return out;
}

Id readId(const json& v, const char* key, Id fallback)
{
    if (!v.contains(key)) return fallback;
    const std::string text = v.at(key).get<std::string>();
    return idFromString(text);
}

const char* const kTriggerNames[] = {"", "collect", "hazard", "goal", "switch", "script"};
const char* const kLightingNames[] = {"unlit", "lit", "baked"};
const char* const kBlendNames[] = {"opaque", "cutout", "alpha", "additive"};

template <int N> int nameIndex(const json& v, const char* key, const char* const (&names)[N])
{
    const std::string name = v.value(key, names[0]);
    for (int i = 0; i < N; i++)
        if (name == names[i]) return i;
    fail(std::string("Unknown ") + key + ": " + name);
}
const char* const kClipNames[] = {"idle", "run", "jump", "fall"};
const char* const kDriverNames[] = {"pad", "computer", "script"};

void componentsToJson(const Entity& e, json& c)
{
    if (const auto& v = e.tilemap)
        c["tilemap"] = {{"tileset", idToString(v->tileset)}, {"tileSize", v->tileSize}, {"tilesetGrid", {v->columns, v->rows}},
                        {"size", {v->width, v->height}}, {"flags", v->flags}, {"color", v->color}, {"layer", v->layer},
                        {"cells", cellsToJson(*v)}};
    if (const auto& v = e.animation) {
        json clips = json::object();
        for (int i = 0; i < 4; i++) clips[kClipNames[i]] = v->clips[i];
        c["spriteAnimation"] = {{"grid", {v->columns, v->rows}}, {"fps", v->fps}, {"clips", clips}};
    }
    if (const auto& v = e.player)
        c["player"] = {{"halfSize", v->halfSize}, {"moveSpeed", v->moveSpeed}, {"jumpSpeed", v->jumpSpeed},
                       {"gravity", v->gravity}, {"maxFall", v->maxFall}, {"topDown", v->topDown},
                       {"jumpSound", idToString(v->jumpSound)}, {"hurtSound", idToString(v->hurtSound)}};
    if (const auto& v = e.trigger) {
        c["trigger"] = {{"kind", kTriggerNames[static_cast<int>(v->kind)]}, {"halfSize", v->halfSize}, {"scene", v->scene},
                        {"sound", idToString(v->sound)}};
        if (e.transform3d) c["trigger"]["halfDepth"] = v->halfDepth;
        if (v->target) c["trigger"]["target"] = idToString(v->target);
        if (v->use) c["trigger"]["use"] = true;
        if (v->needsAll) c["trigger"]["needsAll"] = true;
    }
    if (const auto& v = e.mover) {
        c["mover"] = {{"offset", v->offset}, {"period", v->period}};
        if (v->triggered) c["mover"]["triggered"] = true;
    }
    if (const auto& v = e.light) c["pointLight"] = {{"color", v->color}, {"intensity", v->intensity}, {"range", v->range}};
    if (const auto& v = e.fpsPlayer)
        c["fpsPlayer"] = {{"radius", v->radius}, {"height", v->height}, {"eyeHeight", v->eyeHeight}, {"stepHeight", v->stepHeight},
                          {"moveSpeed", v->moveSpeed}, {"turnSpeed", v->turnSpeed}, {"jumpSpeed", v->jumpSpeed},
                          {"gravity", v->gravity}, {"maxFall", v->maxFall}, {"jumpSound", idToString(v->jumpSound)},
                          {"hurtSound", idToString(v->hurtSound)}};
    if (const auto& v = e.collider) {
        c["collider"] = {{"shape", v->box ? "box" : "mesh"}};
        if (v->box) {
            c["collider"]["center"] = v->center;
            c["collider"]["halfSize"] = v->half;
        }
    }
    if (const auto& v = e.text) {
        c["text"] = {{"text", v->text}, {"size", v->size}, {"color", v->color}, {"layer", v->layer}, {"world", v->world}};
        if (v->font) c["text"]["font"] = idToString(v->font);
        if (v->wrapWidth) c["text"]["wrapWidth"] = v->wrapWidth;
        if (v->alignment) c["text"]["alignment"] = v->alignment;
        if (v->multiline) c["text"]["multiline"] = true;
    }
    if (e.cameraFollow) c["cameraFollow"] = json::object();
    if (const auto& v = e.script) {
        c["script"] = {{"behaviour", v->behaviour}};
        if (v->params != std::array<float, 4>{}) c["script"]["params"] = v->params;
        if (v->target) c["script"]["target"] = idToString(v->target);
        if (!v->scene.empty()) c["script"]["scene"] = v->scene;
        if (v->sound) c["script"]["sound"] = idToString(v->sound);
    }
    if (const auto& v = e.keyframes) {
        json keys = json::array();
        for (const auto& k : v->keys)
            keys.push_back({{"time", k.time}, {"offset", k.offset}, {"rotation", k.rotation}, {"scale", k.scale}});
        c["keyframes"] = {{"loop", v->loop}, {"autoplay", v->autoplay}, {"keys", keys}};
    }
    if (const auto& v = e.skin) {
        c["skin"] = {{"clip", v->clip}, {"autoplay", v->autoplay}, {"loop", v->loop}, {"speed", v->speed}};
        // Written only when used, so that older scenes are saved as they were.
        if (v->rootMotion) c["skin"]["rootMotion"] = true;
        if (!v->events.empty()) {
            json events = json::array();
            for (const auto& event : v->events)
                events.push_back({{"clip", event.clip}, {"time", event.time}, {"name", event.name}});
            c["skin"]["events"] = events;
        }
    }
    if (const auto& v = e.sector) c["sector"] = {{"halfSize", v->half}, {"margin", v->margin}};
    if (const auto& v = e.particles)
        c["particleEmitter"] = {{"texture", idToString(v->texture)}, {"maximum", v->maximum}, {"rate", v->rate},
                                {"burst", v->burst}, {"lifetime", v->lifetime}, {"lifetimeVariation", v->lifetimeVariation},
                                {"speed", v->speed}, {"speedVariation", v->speedVariation}, {"spread", v->spread},
                                {"gravity", v->gravity}, {"startSize", v->startSize}, {"endSize", v->endSize},
                                {"startColor", v->startColor}, {"endColor", v->endColor},
                                {"blend", v->additive ? "additive" : "alpha"}, {"emitting", v->emitting}};
    if (const auto& v = e.vehicle)
        c["vehicle"] = {{"driver", kDriverNames[static_cast<int>(v->driver)]}, {"topSpeed", v->topSpeed},
                        {"reverseSpeed", v->reverseSpeed}, {"acceleration", v->acceleration}, {"braking", v->braking},
                        {"drag", v->drag}, {"steering", v->steering}, {"steeringAtSpeed", v->steeringAtSpeed},
                        {"grip", v->grip}, {"handbrakeGrip", v->handbrakeGrip}, {"radius", v->radius},
                        {"rideHeight", v->rideHeight}, {"skill", v->skill}};
    if (const auto& v = e.trackPoint)
        c["trackPoint"] = {{"number", v->number}, {"halfWidth", v->halfWidth}, {"checkpoint", v->checkpoint}};
    if (const auto& v = e.chaseCamera)
        c["chaseCamera"] = {{"target", idToString(v->target)}, {"distance", v->distance}, {"height", v->height},
                            {"stiffness", v->stiffness}};
    if (!e.joint.empty()) c["socket"] = {{"joint", e.joint}};
}

void componentsFromJson(const json& c, Entity& e)
{
    if (c.contains("tilemap")) {
        const json& v = c.at("tilemap");
        Tilemap m;
        m.tileset = readId(v, "tileset", m.tileset);
        m.tileSize = v.value("tileSize", m.tileSize);
        const auto grid = v.value("tilesetGrid", std::array<int, 2>{m.columns, m.rows});
        m.columns = grid[0];
        m.rows = grid[1];
        const auto size = v.value("size", std::array<int, 2>{m.width, m.height});
        if (size[0] < 1 || size[1] < 1 || size[0] > 256 || size[1] > 256) fail("Tilemap size must be 1..256.");
        m.width = size[0];
        m.height = size[1];
        m.flags = v.value("flags", m.flags);
        m.color = v.value("color", m.color);
        m.layer = v.value("layer", m.layer);
        const auto rows = v.value("cells", std::vector<std::string>{});
        for (std::size_t y = 0; y < rows.size() && y < static_cast<std::size_t>(m.height); y++) {
            std::istringstream in(rows[y]);
            for (int x = 0, tile = 0; x < m.width && in >> tile; x++) {
                if (tile < 0 || tile > 1023) fail("Tilemap cell out of range.");
                m.setCell(x, static_cast<int>(y), static_cast<std::uint16_t>(tile));
            }
        }
        e.tilemap = std::move(m);
    }
    if (c.contains("spriteAnimation")) {
        const json& v = c.at("spriteAnimation");
        SpriteAnimation a;
        const auto grid = v.value("grid", std::array<int, 2>{a.columns, a.rows});
        a.columns = grid[0];
        a.rows = grid[1];
        a.fps = v.value("fps", a.fps);
        const json clips = v.value("clips", json::object());
        for (int i = 0; i < 4; i++) a.clips[i] = clips.value(kClipNames[i], a.clips[i]);
        e.animation = a;
    }
    if (c.contains("player")) {
        const json& v = c.at("player");
        Player p;
        p.halfSize = v.value("halfSize", p.halfSize);
        p.moveSpeed = v.value("moveSpeed", p.moveSpeed);
        p.jumpSpeed = v.value("jumpSpeed", p.jumpSpeed);
        p.gravity = v.value("gravity", p.gravity);
        p.maxFall = v.value("maxFall", p.maxFall);
        p.topDown = v.value("topDown", p.topDown);
        p.jumpSound = readId(v, "jumpSound", 0);
        p.hurtSound = readId(v, "hurtSound", 0);
        e.player = p;
    }
    if (c.contains("trigger")) {
        const json& v = c.at("trigger");
        Trigger t;
        const std::string kind = v.value("kind", "collect");
        if (kind == "collect") t.kind = TriggerKind::Collect;
        else if (kind == "hazard") t.kind = TriggerKind::Hazard;
        else if (kind == "goal") t.kind = TriggerKind::Goal;
        else if (kind == "switch") t.kind = TriggerKind::Switch;
        else if (kind == "script") t.kind = TriggerKind::Script;
        else fail("Unknown trigger kind: " + kind);
        t.halfSize = v.value("halfSize", t.halfSize);
        t.scene = v.value("scene", t.scene);
        t.sound = readId(v, "sound", 0);
        t.halfDepth = v.value("halfDepth", t.halfDepth);
        t.target = readId(v, "target", 0);
        t.use = v.value("use", t.use);
        t.needsAll = v.value("needsAll", t.needsAll);
        e.trigger = t;
    }
    if (c.contains("mover")) {
        const json& v = c.at("mover");
        Mover m;
        if (v.contains("offset")) { // two numbers in 2D scenes written before 3D movers
            const auto offset = v.at("offset").get<std::vector<float>>();
            if (offset.size() < 2 || offset.size() > 3) fail("A mover offset needs two or three numbers.");
            m.offset = {offset[0], offset[1], offset.size() == 3 ? offset[2] : 0};
        }
        m.period = v.value("period", m.period);
        m.triggered = v.value("triggered", m.triggered);
        e.mover = m;
    }
    if (c.contains("text")) {
        const json& v = c.at("text");
        Text x;
        x.text = v.value("text", x.text);
        if (v.contains("font")) x.font = idFromString(v.at("font").get<std::string>());
        x.wrapWidth = v.value("wrapWidth", x.wrapWidth);
        x.alignment = v.value("alignment", x.alignment);
        x.multiline = v.value("multiline", x.multiline);
        x.size = v.value("size", x.size);
        x.color = v.value("color", x.color);
        x.layer = v.value("layer", x.layer);
        x.world = v.value("world", x.world);
        e.text = x;
    }
    if (c.contains("script")) {
        const json& v = c.at("script");
        Script x;
        x.behaviour = v.value("behaviour", x.behaviour);
        x.params = v.value("params", x.params);
        x.target = readId(v, "target", 0);
        x.scene = v.value("scene", x.scene);
        x.sound = readId(v, "sound", 0);
        e.script = std::move(x);
    }
    if (c.contains("keyframes")) {
        const json& v = c.at("keyframes");
        KeyframeAnimation a;
        a.loop = v.value("loop", a.loop);
        a.autoplay = v.value("autoplay", a.autoplay);
        for (const auto& k : v.value("keys", json::array())) {
            Keyframe key;
            key.time = k.value("time", key.time);
            key.offset = k.value("offset", key.offset);
            key.rotation = k.value("rotation", key.rotation);
            key.scale = k.value("scale", key.scale);
            a.keys.push_back(key);
        }
        e.keyframes = std::move(a);
    }
    if (c.contains("skin")) {
        const json& v = c.at("skin");
        Skin s;
        s.clip = v.value("clip", s.clip);
        s.autoplay = v.value("autoplay", s.autoplay);
        s.loop = v.value("loop", s.loop);
        s.speed = v.value("speed", s.speed);
        s.rootMotion = v.value("rootMotion", s.rootMotion);
        for (const auto& k : v.value("events", json::array())) {
            SkinEvent event;
            event.clip = k.value("clip", event.clip);
            event.time = k.value("time", event.time);
            event.name = k.value("name", event.name);
            s.events.push_back(std::move(event));
        }
        e.skin = std::move(s);
    }
    if (c.contains("sector")) {
        const json& v = c.at("sector");
        Sector s;
        s.half = v.value("halfSize", s.half);
        s.margin = v.value("margin", s.margin);
        e.sector = s;
    }
    if (c.contains("socket")) e.joint = c.at("socket").value("joint", e.joint);
    if (c.contains("cameraFollow")) e.cameraFollow = CameraFollow{};
    if (c.contains("pointLight")) {
        const json& v = c.at("pointLight");
        PointLight l;
        l.color = v.value("color", l.color);
        l.intensity = v.value("intensity", l.intensity);
        l.range = v.value("range", l.range);
        e.light = l;
    }
    if (c.contains("fpsPlayer")) {
        const json& v = c.at("fpsPlayer");
        FpsPlayer p;
        p.radius = v.value("radius", p.radius);
        p.height = v.value("height", p.height);
        p.eyeHeight = v.value("eyeHeight", p.eyeHeight);
        p.stepHeight = v.value("stepHeight", p.stepHeight);
        p.moveSpeed = v.value("moveSpeed", p.moveSpeed);
        p.turnSpeed = v.value("turnSpeed", p.turnSpeed);
        p.jumpSpeed = v.value("jumpSpeed", p.jumpSpeed);
        p.gravity = v.value("gravity", p.gravity);
        p.maxFall = v.value("maxFall", p.maxFall);
        p.jumpSound = readId(v, "jumpSound", 0);
        p.hurtSound = readId(v, "hurtSound", 0);
        e.fpsPlayer = p;
    }
    if (c.contains("collider")) {
        const json& v = c.at("collider");
        Collider x;
        const std::string shape = v.value("shape", "mesh");
        if (shape != "mesh" && shape != "box") fail("Unknown collider shape: " + shape);
        x.box = shape == "box";
        x.center = v.value("center", x.center);
        x.half = v.value("halfSize", x.half);
        e.collider = x;
    }
    if (c.contains("particleEmitter")) {
        const json& v = c.at("particleEmitter");
        ParticleEmitter p = e.transform2d && !e.transform3d ? canvasEmitter() : ParticleEmitter{};
        p.texture = readId(v, "texture", 0);
        p.maximum = v.value("maximum", p.maximum);
        p.rate = v.value("rate", p.rate);
        p.burst = v.value("burst", p.burst);
        p.lifetime = v.value("lifetime", p.lifetime);
        p.lifetimeVariation = v.value("lifetimeVariation", p.lifetimeVariation);
        p.speed = v.value("speed", p.speed);
        p.speedVariation = v.value("speedVariation", p.speedVariation);
        p.spread = v.value("spread", p.spread);
        p.gravity = v.value("gravity", p.gravity);
        p.startSize = v.value("startSize", p.startSize);
        p.endSize = v.value("endSize", p.endSize);
        p.startColor = v.value("startColor", p.startColor);
        p.endColor = v.value("endColor", p.endColor);
        const std::string blend = v.value("blend", "alpha");
        if (blend != "alpha" && blend != "additive") fail("Unknown particle blend: " + blend);
        p.additive = blend == "additive";
        p.emitting = v.value("emitting", p.emitting);
        e.particles = p;
    }
    if (c.contains("vehicle")) {
        const json& v = c.at("vehicle");
        Vehicle x;
        const std::string driver = v.value("driver", "pad");
        int which = -1;
        for (int i = 0; i < 3; i++)
            if (driver == kDriverNames[i]) which = i;
        if (which < 0) fail("Unknown vehicle driver: " + driver);
        x.driver = static_cast<Driver>(which);
        x.topSpeed = v.value("topSpeed", x.topSpeed);
        x.reverseSpeed = v.value("reverseSpeed", x.reverseSpeed);
        x.acceleration = v.value("acceleration", x.acceleration);
        x.braking = v.value("braking", x.braking);
        x.drag = v.value("drag", x.drag);
        x.steering = v.value("steering", x.steering);
        x.steeringAtSpeed = v.value("steeringAtSpeed", x.steeringAtSpeed);
        x.grip = v.value("grip", x.grip);
        x.handbrakeGrip = v.value("handbrakeGrip", x.handbrakeGrip);
        x.radius = v.value("radius", x.radius);
        x.rideHeight = v.value("rideHeight", x.rideHeight);
        x.skill = v.value("skill", x.skill);
        e.vehicle = x;
    }
    if (c.contains("trackPoint")) {
        const json& v = c.at("trackPoint");
        TrackPoint x;
        x.number = v.value("number", x.number);
        x.halfWidth = v.value("halfWidth", x.halfWidth);
        x.checkpoint = v.value("checkpoint", x.checkpoint);
        e.trackPoint = x;
    }
    if (c.contains("chaseCamera")) {
        const json& v = c.at("chaseCamera");
        ChaseCamera x;
        x.target = readId(v, "target", 0);
        x.distance = v.value("distance", x.distance);
        x.height = v.value("height", x.height);
        x.stiffness = v.value("stiffness", x.stiffness);
        e.chaseCamera = x;
    }
}

} // namespace

std::uint16_t Tilemap::cell(int x, int y) const
{
    const std::size_t at = static_cast<std::size_t>(y) * width + x;
    return x >= 0 && y >= 0 && x < width && y < height && at < cells.size() ? cells[at] : 0;
}

void Tilemap::setCell(int x, int y, std::uint16_t tile)
{
    if (x < 0 || y < 0 || x >= width || y >= height) return;
    cells.resize(static_cast<std::size_t>(width) * height, 0);
    cells[static_cast<std::size_t>(y) * width + x] = tile;
}

void Tilemap::resize(int newWidth, int newHeight)
{
    Tilemap next = *this;
    next.width = std::clamp(newWidth, 1, 256);
    next.height = std::clamp(newHeight, 1, 256);
    next.cells.assign(static_cast<std::size_t>(next.width) * next.height, 0);
    for (int y = 0; y < next.height; y++)
        for (int x = 0; x < next.width; x++) next.cells[static_cast<std::size_t>(y) * next.width + x] = cell(x, y);
    *this = std::move(next);
}

ParticleEmitter canvasEmitter()
{
    ParticleEmitter p;
    p.speed = 60;
    p.speedVariation = 15;
    p.startSize = p.endSize = 8;
    return p;
}

bool Entity::is2D() const
{
    // Triggers and movers work in both: the transform decides there.
    return sprite || tilemap || animation || player || text || cameraFollow || (transform2d && !transform3d) ||
           ((trigger || mover) && !transform3d);
}

Entity* Scene::find(Id id)
{
    for (auto& e : entities)
        if (e.id == id) return &e;
    return nullptr;
}

const Entity* Scene::find(Id id) const { return const_cast<Scene*>(this)->find(id); }

SceneFolder* Scene::findFolder(Id id)
{
    for (auto& f : folders)
        if (f.id == id) return &f;
    return nullptr;
}

const SceneFolder* Scene::findFolder(Id id) const { return const_cast<Scene*>(this)->findFolder(id); }

const Asset* Project::findAssetByName(const std::string& wanted) const
{
    for (const auto& a : assets)
        if (a.name == wanted) return &a;
    return nullptr;
}

std::vector<std::string> Project::sceneFiles() const
{
    std::vector<std::string> out;
    const fs::path dir = root / "scenes";
    if (fs::is_directory(dir))
        for (const auto& entry : fs::recursive_directory_iterator(dir)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".p2scene") continue;
            const fs::path rel = fs::relative(entry.path(), root);
            if (!hasHiddenSegment(rel)) out.push_back(genericUtf8(rel));
        }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> Project::sceneFolders() const { return listSubfolders(root, "scenes"); }

std::string Project::createSceneFolder(const std::string& parentFolder, const std::string& folderName)
{
    if (!validSegment(folderName)) fail("Invalid folder name.");
    std::string base;
    const fs::path parentDir = checkedSubfolder(*this, "scenes", parentFolder.empty() ? "scenes" : parentFolder, base);
    const fs::path target = parentDir / fromGenericUtf8(folderName);
    fs::create_directories(target);
    return base + "/" + folderName;
}

void Project::deleteEmptySceneFolder(const std::string& folder)
{
    if (folder == "scenes") fail("Cannot remove the root scenes folder.");
    std::string normalized;
    const fs::path dir = checkedSubfolder(*this, "scenes", folder, normalized);
    if (!fs::is_directory(dir)) fail("No such folder: " + normalized);
    if (!fs::is_empty(dir)) fail("Folder is not empty: " + normalized);
    fs::remove(dir);
}

std::string Project::moveScene(const std::string& fromPath, const std::string& targetFolder)
{
    if (fromPath.empty() || fs::path(fromPath).extension() != ".p2scene" || !fromPath.starts_with("scenes/"))
        fail("Invalid scene path: " + fromPath);
    const fs::path src = scenePath(*this, fromPath);
    if (!fs::is_regular_file(src)) fail("No such scene: " + fromPath);
    std::string folder;
    const fs::path dstDir = checkedSubfolder(*this, "scenes", targetFolder.empty() ? "scenes" : targetFolder, folder);
    const std::string fileName = genericUtf8(src.filename());
    const std::string toPath = folder + "/" + fileName;
    if (toPath == fromPath) return fromPath;
    const fs::path dst = dstDir / src.filename();
    if (fs::exists(dst)) fail("A scene named \"" + fileName + "\" already exists in " + folder + ".");
    fs::create_directories(dstDir);
    fs::rename(src, dst);
    const fs::path srcAuto = src.string() + ".autosave";
    if (fs::exists(srcAuto)) {
        const fs::path dstAuto = dst.string() + ".autosave";
        fs::rename(srcAuto, dstAuto);
    }
    for (const std::string& otherPath : sceneFiles()) {
        Scene s = loadScene(*this, otherPath);
        bool updated = false;
        for (Entity& e : s.entities) {
            if (e.trigger && e.trigger->scene == fromPath) {
                e.trigger->scene = toPath;
                updated = true;
            }
            if (e.script && e.script->scene == fromPath) {
                e.script->scene = toPath;
                updated = true;
            }
        }
        if (updated) saveScene(*this, s, otherPath);
    }
    return toPath;
}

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
    if (scene.music) j["music"] = idToString(scene.music);
    if (scene.fade > 0) j["fade"] = scene.fade;
    if (scene.navigation) j["navigation"] = true;
    if (scene.residentSectors != int(P2E_DEFAULT_SECTOR_SLOTS)) j["residentSectors"] = scene.residentSectors;
    if (scene.sky.texture) j["sky"] = {{"texture", idToString(scene.sky.texture)}, {"tint", scene.sky.tint}};
    if (scene.laps != 3) j["laps"] = scene.laps;
    if (!scene.showHud) j["hud"] = false;
    const bool three = std::any_of(scene.entities.begin(), scene.entities.end(), [](const Entity& e) { return e.mesh.has_value(); });
    if (three || !isDefault(scene.environment)) {
        const Environment& v = scene.environment;
        j["environment"] = {{"ambient", v.ambient}, {"sunDirection", v.sunDirection}, {"sunColor", v.sunColor},
                            {"fogColor", v.fogColor}, {"fogStart", v.fogStart}, {"fogEnd", v.fogEnd}};
    }
    if (!scene.folders.empty()) {
        j["folders"] = json::array();
        for (const auto& f : scene.folders) {
            json o = {{"id", idToString(f.id)}, {"name", f.name}};
            if (f.parent) o["parent"] = idToString(f.parent);
            j["folders"].push_back(std::move(o));
        }
    }
    j["entities"] = json::array();
    for (const auto& e : scene.entities) {
        json o = {{"id", idToString(e.id)}, {"name", e.name}};
        if (e.parent) o["parent"] = idToString(e.parent);
        if (!e.parent && e.folder) o["folder"] = idToString(e.folder);
        if (!e.enabled) o["enabled"] = false;
        if (e.saved) o["saved"] = true;
        if (e.savedStateVersion) o["savedStateVersion"] = e.savedStateVersion;
        if (!e.tag.empty()) o["tag"] = e.tag;
        if (!e.prefab.empty()) o["prefab"] = e.prefab;
        if (e.prefabPart) o["prefabPart"] = true;
        json c = json::object();
        if (const auto& t = e.transform3d) c["transform3d"] = {{"position", t->position}, {"rotation", t->rotation}, {"scale", t->scale}};
        if (const auto& t = e.transform2d) c["transform2d"] = {{"position", t->position}, {"rotation", t->rotation}, {"scale", t->scale}};
        if (const auto& v = e.camera) c["camera"] = {{"fovY", v->fovY}, {"near", v->nearZ}, {"far", v->farZ}};
        if (const auto& v = e.mesh) {
            c["meshRenderer"] = {{"mesh", idToString(v->mesh)}, {"texture", idToString(v->texture)}, {"color", v->color}};
            if (v->lighting != Lighting::Unlit) c["meshRenderer"]["lighting"] = kLightingNames[static_cast<int>(v->lighting)];
            if (v->blend != Blend::Opaque) c["meshRenderer"]["blend"] = kBlendNames[static_cast<int>(v->blend)];
            if (v->doubleSided) c["meshRenderer"]["doubleSided"] = true;
            if (!v->fog) c["meshRenderer"]["fog"] = false;
            if (v->tiling != 0) c["meshRenderer"]["tiling"] = v->tiling;
            // The first empty level ends the list, as it does for the cooker.
            for (const auto& level : v->lods) {
                if (!level.mesh) break;
                c["meshRenderer"]["lods"].push_back({{"mesh", idToString(level.mesh)}, {"distance", level.distance}});
            }
            if (v->cullDistance != 0) c["meshRenderer"]["cullDistance"] = v->cullDistance;
        }
        if (const auto& v = e.sprite) {
            c["spriteRenderer"] = {{"texture", idToString(v->texture)}, {"size", v->size}, {"color", v->color}, {"layer", v->layer}};
            if (v->screen) c["spriteRenderer"]["screen"] = true;
        }
        if (const auto& v = e.spin) c["spin"] = {{"degreesPerSecond", v->degreesPerSecond}};
        componentsToJson(e, c);
        o["components"] = std::move(c);
        j["entities"].push_back(std::move(o));
    }
    return j.dump(2) + "\n";
}

Scene sceneFromJson(const std::string& text)
{
    const json j = parse(text, "p2scene", kVersion);
    Scene scene;
    try {
        scene.name = j.value("name", scene.name);
        scene.clearColor = j.value("clearColor", scene.clearColor);
        scene.music = readId(j, "music", 0);
        scene.fade = j.value("fade", scene.fade);
        scene.navigation = j.value("navigation", scene.navigation);
        scene.residentSectors = j.value("residentSectors", scene.residentSectors);
        scene.laps = j.value("laps", scene.laps);
        scene.showHud = j.value("hud", true);
        if (j.contains("sky")) {
            const json& v = j.at("sky");
            scene.sky.texture = readId(v, "texture", 0);
            scene.sky.tint = v.value("tint", scene.sky.tint);
        }
        if (j.contains("environment")) {
            const json& v = j.at("environment");
            Environment& x = scene.environment;
            x.ambient = v.value("ambient", x.ambient);
            x.sunDirection = v.value("sunDirection", x.sunDirection);
            x.sunColor = v.value("sunColor", x.sunColor);
            x.fogColor = v.value("fogColor", x.fogColor);
            x.fogStart = v.value("fogStart", x.fogStart);
            x.fogEnd = v.value("fogEnd", x.fogEnd);
        }
        if (j.contains("folders")) {
            const json& list = j.at("folders");
            if (!list.is_array()) fail("Malformed scene: folders must be an array.");
            for (const auto& o : list) {
                SceneFolder f;
                f.id = idFromString(o.at("id").get<std::string>());
                if (f.id == 0 || scene.findFolder(f.id)) fail("Duplicate or zero folder ID.");
                f.name = o.value("name", "Folder");
                if (o.contains("parent")) f.parent = idFromString(o.at("parent").get<std::string>());
                scene.folders.push_back(std::move(f));
            }
            for (const auto& f : scene.folders) {
                if (f.parent && !scene.findFolder(f.parent)) fail("Malformed scene: missing parent folder.");
                std::size_t steps = 0;
                for (const SceneFolder* cur = &f; cur && cur->parent; cur = scene.findFolder(cur->parent))
                    if (++steps > scene.folders.size()) fail("Malformed scene: folder cycle.");
            }
        }
        for (const auto& o : j.at("entities")) {
            Entity e;
            e.id = idFromString(o.at("id").get<std::string>());
            if (e.id == 0 || scene.find(e.id)) fail("Duplicate or zero entity ID.");
            e.name = o.value("name", "Entity");
            if (o.contains("parent")) e.parent = idFromString(o.at("parent").get<std::string>());
            if (o.contains("folder")) e.folder = idFromString(o.at("folder").get<std::string>());
            if (e.parent || (e.folder && !scene.findFolder(e.folder))) e.folder = 0;
            e.enabled = o.value("enabled", true);
            e.saved = o.value("saved", false);
            e.savedStateVersion = o.value("savedStateVersion", 0u);
            e.tag = o.value("tag", e.tag);
            e.prefab = o.value("prefab", e.prefab);
            e.prefabPart = o.value("prefabPart", e.prefabPart);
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
                m.lighting = static_cast<Lighting>(nameIndex(v, "lighting", kLightingNames));
                m.blend = static_cast<Blend>(nameIndex(v, "blend", kBlendNames));
                m.doubleSided = v.value("doubleSided", m.doubleSided);
                m.fog = v.value("fog", m.fog);
                m.tiling = v.value("tiling", m.tiling);
                if (v.contains("lods")) {
                    const json& list = v.at("lods");
                    if (list.size() > m.lods.size()) fail("A mesh has at most " + std::to_string(m.lods.size()) + " coarser levels.");
                    for (std::size_t i = 0; i < list.size(); i++)
                        m.lods[i] = {idFromString(list[i].at("mesh").get<std::string>()), list[i].value("distance", 0.0f)};
                }
                m.cullDistance = v.value("cullDistance", m.cullDistance);
                e.mesh = m;
            }
            if (c.contains("spriteRenderer")) {
                const json& v = c.at("spriteRenderer");
                SpriteRenderer s;
                if (v.contains("texture")) s.texture = idFromString(v.at("texture").get<std::string>());
                s.size = v.value("size", s.size);
                s.color = v.value("color", s.color);
                s.layer = v.value("layer", s.layer);
                s.screen = v.value("screen", s.screen);
                e.sprite = s;
            }
            if (c.contains("spin")) {
                Spin s;
                s.degreesPerSecond = c.at("spin").value("degreesPerSecond", s.degreesPerSecond);
                e.spin = s;
            }
            componentsFromJson(c, e);
            scene.entities.push_back(std::move(e));
        }
    } catch (const json::exception& e) {
        fail(std::string("Malformed scene: ") + e.what());
    }
    return scene;
}

void saveScene(const Project& project, const Scene& scene, const std::string& path)
{
    const fs::path file = scenePath(project, path);
    fs::create_directories(file.parent_path());
    const std::string text = sceneToJson(scene);
    requireNumbers(text);
    writeFileAtomic(file, text);
}

Scene loadScene(const Project& project, const std::string& path) { return sceneFromJson(readFile(scenePath(project, path))); }

void requireNumbers(const std::string& text)
{
    const json j = json::parse(text);
    if (!hasNull(j)) return;
    for (const json& e : j.value("entities", json::array()))
        if (hasNull(e)) fail(e.value("name", std::string("An entity")) + " has a value that is not a number. Nothing was saved.");
    fail("The scene has a value that is not a number. Nothing was saved.");
}

unsigned resolveFeatures(unsigned features)
{
    for (const FeatureInfo& f : kFeatures)
        if (features & f.bit) features |= f.needs;
    return features & kAllFeatures;
}

unsigned withFeature(unsigned features, Feature feature, bool on)
{
    if (on) return resolveFeatures(features | feature);
    features &= ~static_cast<unsigned>(feature);
    for (const FeatureInfo& f : kFeatures)
        if (f.needs & feature) features &= ~static_cast<unsigned>(f.bit);
    return features;
}

void saveProject(const Project& project)
{
    const BudgetProfile& b = project.budget;
    const json budget = {{"profile", b.name}, {"targetFps", b.targetFps}, {"sceneTriangles", b.sceneTriangles},
                         {"meshTriangles", b.meshTriangles}, {"textureBinds", b.textureBinds},
                         {"transparentMeshes", b.transparentMeshes}, {"overdraw", b.overdraw}, {"textureKiB", b.textureKiB},
                         {"soundKiB", b.soundKiB}, {"pakKiB", b.pakKiB}, {"eeReserveKiB", b.eeReserveKiB}};
    json j = {{"format", "p2proj"}, {"version", kProjectVersion}, {"name", project.name}, {"startupScene", project.startupScene},
              {"budget", budget}};
    if (!project.hudScene.empty()) j["hudScene"] = project.hudScene;
    if (!project.gameId.empty()) j["id"] = project.gameId;
    j["features"] = json::array();
    for (const FeatureInfo& f : kFeatures)
        if (project.features & f.bit) j["features"].push_back(f.name);
    writeFileAtomic(project.root / "project.p2proj", j.dump(2) + "\n");
}

std::string migrateProject(Project& project)
{
    if (project.formatVersion >= kProjectVersion) return {};
    const std::string from = std::to_string(project.formatVersion);
    const fs::path backup = project.root / ("project.p2proj.v" + from + ".bak");
    if (!fs::exists(backup)) writeFileAtomic(backup, readFile(project.root / "project.p2proj"));
    saveProject(project);
    project.formatVersion = kProjectVersion;
    return "Updated the project from format " + from + " to " + std::to_string(kProjectVersion) + "; the old file is " +
           backup.filename().string() + ".";
}

BudgetProfile budgetPreset(const std::string& name)
{
    BudgetProfile p;
    if (name == "2d") {
        p.name = name;
        p.sceneTriangles = 2000;
        p.meshTriangles = 500;
        p.textureBinds = 32;
        p.overdraw = 3;
    } else if (name == "large3d") {
        p.name = name;
        p.targetFps = 30;
        p.sceneTriangles = 30000;
        p.meshTriangles = 6000;
        p.textureBinds = 64;
        p.eeReserveKiB = 4096;
    } else if (name == "custom") {
        p.name = name;
    }
    return p;
}

// In TextureFormat order.
static const char* const kTextureFormats[4] = {"rgba32", "auto", "indexed8", "indexed4"};

void Project::scanAssets()
{
    assets = {
        {kBuiltinCube, AssetType::Mesh, "Cube (built-in)", {}},
        {kBuiltinChecker, AssetType::Texture, "Checker (built-in)", {}},
        {kBuiltinBadge, AssetType::Texture, "Badge (built-in)", {}},
        {kBuiltinFont, AssetType::Texture, "Font (built-in)", {}},
        {kBuiltinQuad, AssetType::Mesh, "Quad (built-in)", {}},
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
            const json sidecar = json::parse(readFile(meta));
            const Id id = idFromString(sidecar.at("id").get<std::string>());
            if (id >= 256 && !findAsset(id)) {
                assets.push_back({id, *typeOf(file), file.filename().string(), fs::relative(file, root)});
                const std::string format = sidecar.value("format", std::string());
                for (int i = 0; i < 4; i++)
                    if (format == kTextureFormats[i]) assets.back().format = static_cast<TextureFormat>(i);
                assets.back().loops = assets.back().type == AssetType::Sound && sidecar.value("loops", false);
            }
        } catch (const std::exception&) {
            // A broken sidecar leaves the asset unlisted; references then report it missing.
        }
    }
}

void Project::setTextureFormat(Id id, TextureFormat format)
{
    for (auto& a : assets) {
        if (a.id != id) continue;
        // A glTF model's setting applies to the atlas of its textures.
        const bool model = a.type == AssetType::Mesh && isGltf(a.path);
        if (a.path.empty() || (a.type != AssetType::Texture && !model)) fail(a.name + " has no format to change.");
        const fs::path meta = (root / a.path).string() + ".meta";
        json sidecar = json::parse(readFile(meta));
        sidecar["format"] = kTextureFormats[static_cast<int>(format)];
        writeFileAtomic(meta, sidecar.dump(2) + "\n");
        a.format = format;
        return;
    }
    fail("No such asset.");
}

void Project::setSoundLoops(Id id, bool loops)
{
    for (auto& a : assets) {
        if (a.id != id) continue;
        if (a.type != AssetType::Sound || a.path.empty()) fail(a.name + " is not an imported sound.");
        const fs::path meta = (root / a.path).string() + ".meta";
        json sidecar = json::parse(readFile(meta));
        if (loops) sidecar["loops"] = true;
        else sidecar.erase("loops"); // off is the default: the file reads as before
        writeFileAtomic(meta, sidecar.dump(2) + "\n");
        a.loops = loops;
        return;
    }
    fail("No such asset.");
}

Id Project::importAsset(const fs::path& source, const std::string& targetFolder)
{
    if (!typeOf(source)) fail("Unsupported asset type: " + source.extension().string());
    if (!fs::is_regular_file(source)) fail("No such file: " + source.string());
    std::string normalized;
    fs::path dir = checkedSubfolder(*this, "assets", targetFolder.empty() ? "assets" : targetFolder, normalized);
    // The images of a model with several textures stay files of their own.
    std::vector<fs::path> images;
    if (isGltf(source) && gltfImageCount(source) >= 2) {
        for (const auto& image : gltfImageFiles(source))
            if (fs::is_regular_file(source.parent_path() / image)) images.push_back(image);
        // Another model's image of the same name stays: this model then gets a
        // folder of its own, where its own names still hold.
        const auto taken = [&](const fs::path& image) {
            return fs::exists(dir / image) && readFile(dir / image) != readFile(source.parent_path() / image);
        };
        if (std::any_of(images.begin(), images.end(), taken)) {
            const fs::path base = dir;
            dir = base / source.stem();
            for (int n = 2; fs::exists(dir); n++) dir = base / (source.stem().string() + "_" + std::to_string(n));
        }
    }
    fs::create_directories(dir);
    fs::path target = dir / source.filename();
    for (int n = 2; fs::exists(target); n++)
        target = dir / (source.stem().string() + "_" + std::to_string(n) + source.extension().string());
    const auto identify = [](const fs::path& file) {
        const Id id = newId();
        writeFileAtomic(file.string() + ".meta", json{{"id", idToString(id)}}.dump(2) + "\n");
        return id;
    };
    if (isGltf(source)) {
        // Buffers and images keep their names, so the model still finds them.
        std::vector<fs::path> beside = gltfBuffers(source);
        beside.insert(beside.end(), images.begin(), images.end());
        for (const auto& buffer : beside) {
            const fs::path from = source.parent_path() / buffer, to = dir / buffer;
            if (fs::exists(to)) {
                if (readFile(to) != readFile(from)) fail("assets/ already holds a different " + buffer.generic_string());
                continue;
            }
            fs::create_directories(to.parent_path());
            fs::copy_file(from, to);
        }
        if (const auto image = gltfBaseColor(source)) {
            const fs::path texture = dir / (target.stem().string() + "_color" + image->extension);
            if (!fs::exists(texture)) {
                writeFileAtomic(texture, std::string(image->bytes.begin(), image->bytes.end()));
                identify(texture);
            }
        }
    }
    fs::copy_file(source, target);
    const Id id = identify(target);
    scanAssets();
    return id;
}

BatchImportResult Project::importAssetFolder(const fs::path& folder, const std::string& targetFolder)
{
    if (!fs::is_directory(folder)) fail("No such folder: " + folder.string());
    std::string baseFolder;
    checkedSubfolder(*this, "assets", targetFolder.empty() ? "assets" : targetFolder, baseFolder);

    std::vector<fs::path> files;
    std::set<fs::path> companions;
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file()) continue;
        const fs::path rel = fs::relative(entry.path(), folder);
        if (hasHiddenSegment(rel) || !typeOf(entry.path())) continue;
        const fs::path abs = fs::weakly_canonical(entry.path());
        files.push_back(entry.path());
        if (isGltf(entry.path())) {
            for (const auto& b : gltfBuffers(entry.path()))
                companions.insert(fs::weakly_canonical(entry.path().parent_path() / b));
            for (const auto& img : gltfImageFiles(entry.path()))
                companions.insert(fs::weakly_canonical(entry.path().parent_path() / img));
        }
    }
    std::sort(files.begin(), files.end());

    BatchImportResult out;
    for (const fs::path& file : files) {
        if (companions.count(fs::weakly_canonical(file))) continue;
        const fs::path rel = fs::relative(file, folder);
        const fs::path relParent = rel.parent_path();
        std::string dest = baseFolder;
        if (!relParent.empty() && relParent != ".") dest += "/" + genericUtf8(relParent);
        try {
            out.imported.push_back(importAsset(file, dest));
        } catch (const std::exception& error) {
            out.skipped.push_back(genericUtf8(rel) + ": " + error.what());
        }
    }
    return out;
}

std::vector<std::string> Project::assetFolders() const { return listSubfolders(root, "assets"); }

std::string Project::createAssetFolder(const std::string& parentFolder, const std::string& folderName)
{
    if (!validSegment(folderName)) fail("Invalid folder name.");
    std::string base;
    const fs::path parentDir = checkedSubfolder(*this, "assets", parentFolder.empty() ? "assets" : parentFolder, base);
    const fs::path target = parentDir / fromGenericUtf8(folderName);
    fs::create_directories(target);
    return base + "/" + folderName;
}

void Project::moveAsset(Id id, const std::string& targetFolder)
{
    const Asset* a = findAsset(id);
    if (!a || a->path.empty()) fail("Built-in assets cannot be moved.");
    std::string folder;
    const fs::path dstDir = checkedSubfolder(*this, "assets", targetFolder.empty() ? "assets" : targetFolder, folder);
    const fs::path src = root / a->path;
    if (!fs::is_regular_file(src)) fail("Asset file is missing on disk.");
    if (isGltf(src) && (!gltfBuffers(src).empty() || !gltfImageFiles(src).empty()))
        fail("Multi-file glTF models keep relative paths to their textures and buffers; use a self-contained .glb to move individually.");
    const fs::path dst = dstDir / src.filename();
    if (src == dst) return;
    if (fs::exists(dst) || fs::exists(dst.string() + ".meta"))
        fail("An asset with that name already exists in " + folder + ".");
    fs::create_directories(dstDir);
    fs::rename(src, dst);
    const fs::path srcMeta = src.string() + ".meta";
    const fs::path dstMeta = dst.string() + ".meta";
    if (fs::exists(srcMeta)) fs::rename(srcMeta, dstMeta);
    scanAssets();
}

void Project::deleteEmptyAssetFolder(const std::string& folder)
{
    if (folder == "assets") fail("Cannot remove the root assets folder.");
    std::string normalized;
    const fs::path dir = checkedSubfolder(*this, "assets", folder, normalized);
    if (!fs::is_directory(dir)) fail("No such folder: " + normalized);
    if (!fs::is_empty(dir)) fail("Folder is not empty: " + normalized);
    fs::remove(dir);
}

Project loadProject(const fs::path& projectFile)
{
    const json j = parse(readFile(projectFile), "p2proj", kProjectVersion);
    Project p;
    p.root = fs::absolute(projectFile).parent_path();
    p.name = j.value("name", p.name);
    p.gameId = j.value("id", p.gameId);
    p.formatVersion = j.at("version").get<int>();
    // Format 1 named the save data after the project when it had no id. Keeping
    // that name as the id keeps old saves through a rename.
    if (p.formatVersion < 2 && p.gameId.empty()) p.gameId = p.name;
    p.startupScene = j.value("startupScene", p.startupScene);
    p.hudScene = j.value("hudScene", p.hudScene);
    if (!p.hudScene.empty()) scenePath(p, p.hudScene);
    if (j.contains("budget")) {
        const json& b = j.at("budget");
        BudgetProfile& out = p.budget;
        out = budgetPreset(b.value("profile", out.name));
        const auto read = [&](const char* key, int& value, int hi) { value = std::clamp(b.value(key, value), 1, hi); };
        read("targetFps", out.targetFps, 60);
        read("sceneTriangles", out.sceneTriangles, 1000000);
        read("meshTriangles", out.meshTriangles, P2E_MAX_MESH_VERTICES / 3);
        read("textureBinds", out.textureBinds, P2E_MAX_ASSETS);
        read("transparentMeshes", out.transparentMeshes, P2E_MAX_ENTITIES);
        read("textureKiB", out.textureKiB, P2E_GS_TEXTURE_BYTES / 1024);
        read("soundKiB", out.soundKiB, P2E_SPU_SAMPLE_BYTES / 1024);
        read("pakKiB", out.pakKiB, P2E_MAX_PAK_BYTES / 1024);
        read("eeReserveKiB", out.eeReserveKiB, 16 * 1024);
        out.overdraw = std::clamp(b.value("overdraw", out.overdraw), 1.0f, 64.0f);
    }
    if (p.formatVersion >= 3 && j.contains("features")) {
        const json& list = j.at("features");
        if (!list.is_array()) fail("The project's features must be a list.");
        unsigned features = 0;
        for (const json& entry : list) {
            const std::string name = entry.is_string() ? entry.get<std::string>() : entry.dump();
            const auto it = std::find_if(std::begin(kFeatures), std::end(kFeatures),
                                         [&](const FeatureInfo& f) { return name == f.name; });
            if (it == std::end(kFeatures))
                fail("The project uses a feature this Mercury Engine does not have: " + name + ". It needs a newer one.");
            features |= it->bit;
        }
        p.features = resolveFeatures(features);
    }
    scenePath(p, {}); // rejects a startup scene outside the project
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
    p.gameId = idToString(newId());
    saveProject(p);
    saveScene(p, starterScene());
    writeFileAtomic(p.root / ".gitignore", ".build/\n*.tmp\n*.autosave\n");
    p.scanAssets();
    return p;
}

} // namespace p2e
