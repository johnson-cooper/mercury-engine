// The first-person template, "Relay Station": collect three power cells, open the
// bay door at the console and reach the lift. All art, sound, music and level
// geometry are generated here and are original to this project.
#include <cmath>
#include <string>

#include "art.hpp"
#include "p2e/format.h"
#include "project.hpp"

namespace p2e {
namespace {

namespace fs = std::filesystem;

Rgba shade(Rgba c, int by)
{
    const auto f = [by](std::uint8_t v) { return static_cast<std::uint8_t>(std::clamp(v + by, 0, 255)); };
    return {f(c.r), f(c.g), f(c.b), c.a};
}

// Speckled plates with a bevel; `plates` per side.
Canvas panels(int size, int plates, Rgba base, Rgba seam)
{
    Canvas c(size, size);
    const int step = size / plates;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const int u = x % step, v = y % step;
            Rgba p = shade(base, noise(x, y) - 8);
            if (u < 2 || v < 2) p = seam;
            else if (u < 4 || v < 4) p = shade(p, 22);
            else if (u >= step - 2 || v >= step - 2) p = shade(p, -26);
            c.set(x, y, p);
        }
    }
    for (int y = 6; y < size; y += step) // rivets
        for (int x = 6; x < size; x += step) c.ellipse(static_cast<float>(x) + 1, static_cast<float>(y) + 1, 2, 2, shade(base, 40));
    return c;
}

Canvas crate()
{
    Canvas c(64, 64);
    const Rgba wood{178, 126, 66, 255}, dark{112, 76, 40, 255};
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) c.set(x, y, shade(wood, noise(x / 3, y) - 8));
    for (int i = 0; i < 64; i++) {
        for (int w = -3; w <= 3; w++) c.set(i + w, i, dark);
    }
    c.rect(0, 0, 64, 7, dark);
    c.rect(0, 57, 64, 7, dark);
    c.rect(0, 0, 7, 64, dark);
    c.rect(57, 0, 7, 64, dark);
    return c;
}

Canvas stripes()
{
    Canvas c(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            const bool yellow = ((x + y) / 12) % 2 == 0;
            Rgba p = yellow ? Rgba{232, 184, 40, 255} : Rgba{44, 46, 56, 255};
            if (x < 3 || x > 60) p = {90, 96, 110, 255};
            c.set(x, y, shade(p, noise(x, y) - 8));
        }
    return c;
}

Canvas screen()
{
    Canvas c(64, 64);
    c.rect(0, 0, 64, 64, {54, 60, 74, 255});
    c.rect(6, 6, 52, 36, {14, 40, 34, 255});
    for (int row = 0; row < 5; row++) c.rect(10, 11 + row * 6, 20 + (row * 17) % 24, 2, {96, 232, 150, 255});
    for (int i = 0; i < 4; i++) c.rect(9 + i * 13, 48, 8, 8, i == 0 ? Rgba{230, 80, 80, 255} : Rgba{120, 130, 150, 255});
    return c;
}

// Ripples of coolant; translucent.
Canvas coolant()
{
    Canvas c(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            const float wave = std::sin(x * 0.29f) + std::sin(y * 0.39f) + std::sin((x + y) * 0.196f);
            const int lift = static_cast<int>(wave * 30);
            c.set(x, y, shade({40, 196, 150, 176}, lift));
        }
    return c;
}

// A soft disc for the exit pad and the power cells (drawn additively).
Canvas glow()
{
    Canvas c(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            const float dx = (x + 0.5f - 32) / 32, dy = (y + 0.5f - 32) / 32;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float ring = std::max(0.0f, 1.0f - d) + std::max(0.0f, 0.25f - std::fabs(d - 0.7f)) * 2.0f;
            const int v = std::min(255, static_cast<int>(ring * 230));
            c.set(x, y, {static_cast<std::uint8_t>(v / 2), static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v * 3 / 4), static_cast<std::uint8_t>(v)});
        }
    return c;
}

Canvas metal()
{
    Canvas c(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) c.set(x, y, shade({188, 196, 214, 255}, noise(x, y / 4) - 8 - (y % 16 < 2 ? 50 : 0)));
    return c;
}

Canvas crosshair()
{
    Canvas c(16, 16);
    const Rgba white{255, 255, 255, 200};
    c.rect(7, 2, 2, 4, white);
    c.rect(7, 10, 2, 4, white);
    c.rect(2, 7, 4, 2, white);
    c.rect(10, 7, 4, 2, white);
    return c;
}

// A unit square facing +y, and a unit octahedron.
const char* const kPanel = "v -0.5 0 -0.5\nv 0.5 0 -0.5\nv 0.5 0 0.5\nv -0.5 0 0.5\n"
                           "vt 0 1\nvt 1 1\nvt 1 0\nvt 0 0\nvn 0 1 0\nf 1/1/1 4/4/1 3/3/1 2/2/1\n";
const char* const kGem = "v 0.5 0 0\nv -0.5 0 0\nv 0 0.5 0\nv 0 -0.5 0\nv 0 0 0.5\nv 0 0 -0.5\n"
                         "vt 0 0\nvt 1 0\nvt 0.5 1\n"
                         "f 1/1 3/3 5/2\nf 5/1 3/3 2/2\nf 2/1 3/3 6/2\nf 6/1 3/3 1/2\n"
                         "f 5/1 4/3 1/2\nf 2/1 4/3 5/2\nf 6/1 4/3 2/2\nf 1/1 4/3 6/2\n";

struct Art {
    Id floor, wall, ceiling, crate, stripes, screen, coolant, glow, metal, cross, panel, gem;
    Id jump, pick, hurt, door, goal, hum;
};

struct Builder {
    Scene scene;
    const Art& art;

    Entity& add(const std::string& name, std::array<float, 3> at, std::array<float, 3> scale = {1, 1, 1},
                std::array<float, 3> rotation = {0, 0, 0})
    {
        Entity e;
        e.id = newId();
        e.name = name;
        e.transform3d = Transform3D{at, rotation, scale};
        scene.entities.push_back(std::move(e));
        return scene.entities.back();
    }
    // Static geometry: baked light, world-space texture tiling and a mesh collider.
    Entity& solid(const std::string& name, Id mesh, Id texture, std::array<float, 3> at, std::array<float, 3> scale,
                  std::array<float, 3> rotation = {0, 0, 0}, float tiling = 2)
    {
        Entity& e = add(name, at, scale, rotation);
        MeshRenderer m;
        m.mesh = mesh;
        m.texture = texture;
        m.lighting = Lighting::Baked;
        m.tiling = tiling;
        e.mesh = m;
        e.collider = Collider{};
        return e;
    }
    // A box from its two corners.
    Entity& box(const std::string& name, Id texture, float x0, float y0, float z0, float x1, float y1, float z1, float tiling = 2)
    {
        return solid(name, kBuiltinCube, texture, {(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2}, {x1 - x0, y1 - y0, z1 - z0}, {0, 0, 0},
                     tiling);
    }
    void floorAndCeiling(const std::string& name, float x0, float z0, float x1, float z1, float height)
    {
        solid(name + " floor", art.panel, art.floor, {(x0 + x1) / 2, 0, (z0 + z1) / 2}, {x1 - x0, 1, z1 - z0});
        solid(name + " ceiling", art.panel, art.ceiling, {(x0 + x1) / 2, height, (z0 + z1) / 2}, {x1 - x0, 1, z1 - z0}, {180, 0, 0});
    }
    void light(const std::string& name, std::array<float, 3> at, Color color, float intensity, float range)
    {
        add(name, at).light = PointLight{color, intensity, range};
    }
    void cell(int n, std::array<float, 3> at)
    {
        Entity& e = add("Power cell " + std::to_string(n), at, {0.42f, 0.6f, 0.42f});
        MeshRenderer m;
        m.mesh = art.gem;
        m.texture = art.metal;
        m.color = {120, 255, 190, 255};
        m.fog = false;
        e.mesh = m;
        e.spin = Spin{{0, 90, 0}};
        Trigger t;
        t.kind = TriggerKind::Collect;
        t.halfSize = {0.35f, 0.5f};
        t.halfDepth = 0.35f;
        t.sound = art.pick;
        e.trigger = t;
    }
    Entity& decal(const std::string& name, Id texture, std::array<float, 3> at, float wide, float deep, Blend blend)
    {
        Entity& e = add(name, at, {wide, 1, deep});
        MeshRenderer m;
        m.mesh = art.panel;
        m.texture = texture;
        m.blend = blend;
        e.mesh = m;
        return e;
    }
    void text(const std::string& name, float x, float y, const std::string& value, float size, Color color)
    {
        Entity e;
        e.id = newId();
        e.name = name;
        e.transform2d = Transform2D{{x, y}, 0, {1, 1}};
        e.text = Text{value, size, color, 100, false};
        scene.entities.push_back(std::move(e));
    }
};

Scene station(const Art& art, const std::string& name)
{
    Builder b{{}, art};
    b.scene.name = name;
    b.scene.clearColor = {14, 16, 28, 255};
    b.scene.music = art.hum;
    Environment& sky = b.scene.environment;
    sky.ambient = {74, 78, 96, 255};
    sky.sunColor = {70, 66, 58, 255};
    sky.sunDirection = {0.35f, 1.0f, 0.25f};
    sky.fogColor = {14, 16, 28, 255};
    sky.fogStart = 7;
    sky.fogEnd = 36;

    Entity& player = b.add("Player", {0, 1.5f, 4});
    player.camera = Camera{62, 0.2f, 40}; // far enough for Z16, inside the body
    FpsPlayer walker;
    walker.jumpSound = art.jump;
    walker.hurtSound = art.hurt;
    player.fpsPlayer = walker;

    // Dock, where the player starts.
    b.floorAndCeiling("Dock", -6, -6, 6, 6, 4);
    b.box("Dock wall south", art.wall, -6.4f, 0, 6, 6.4f, 4, 6.4f);
    b.box("Dock wall west", art.wall, -6.4f, 0, -6, -6, 4, 6);
    b.box("Dock wall east", art.wall, 6, 0, -6, 6.4f, 4, 6);
    b.box("Dock wall north-west", art.wall, -6.4f, 0, -6.4f, -1.5f, 4, -6);
    b.box("Dock wall north-east", art.wall, 1.5f, 0, -6.4f, 6.4f, 4, -6);
    b.box("Dock lintel", art.stripes, -1.5f, 3, -6.4f, 1.5f, 4, -6, 1.5f);
    b.box("Pedestal", art.metal, 3.6f, 0, -2.4f, 4.6f, 0.3f, -1.4f, 1);
    b.cell(1, {4.1f, 1.0f, -1.9f});
    b.box("Dock crate", art.crate, -4.8f, 0, -4.8f, -3.6f, 1.2f, -3.6f, 1.2f);

    // Corridor.
    b.floorAndCeiling("Corridor", -1.5f, -12, 1.5f, -6, 3);
    b.box("Corridor wall west", art.wall, -1.9f, 0, -12, -1.5f, 3, -6.4f);
    b.box("Corridor wall east", art.wall, 1.5f, 0, -12, 1.9f, 3, -6.4f);

    // Reactor hall.
    b.floorAndCeiling("Hall", -8, -28, 8, -12, 5);
    b.box("Hall wall south-west", art.wall, -8.4f, 0, -12, -1.5f, 5, -11.6f);
    b.box("Hall wall south-east", art.wall, 1.5f, 0, -12, 8.4f, 5, -11.6f);
    b.box("Hall lintel south", art.stripes, -1.5f, 3, -12, 1.5f, 5, -11.6f, 1.5f);
    b.box("Hall wall west", art.wall, -8.4f, 0, -28, -8, 5, -12);
    b.box("Hall wall east", art.wall, 8, 0, -28, 8.4f, 5, -12);
    b.box("Hall wall north-west", art.wall, -8.4f, 0, -28.4f, -1.5f, 5, -28);
    b.box("Hall wall north-east", art.wall, 1.5f, 0, -28.4f, 8.4f, 5, -28);
    b.box("Hall lintel north", art.stripes, -1.5f, 3, -28.4f, 1.5f, 5, -28, 1.5f);

    b.box("Gantry", art.metal, 4, 0, -28, 8, 1.2f, -22);
    for (int i = 0; i < 4; i++) // steps up to the gantry
        b.box("Step " + std::to_string(i + 1), art.metal, 2.0f + 0.5f * i, 0, -26, 2.5f + 0.5f * i, 0.3f * (i + 1), -24, 1);
    b.cell(2, {6, 2.0f, -25});

    b.box("Low crate", art.crate, -6.4f, 0, -16.4f, -5.0f, 0.9f, -15.0f, 1.4f);
    b.box("High crate", art.crate, -8.0f, 0, -16.6f, -6.4f, 1.8f, -15.0f, 1.6f);
    b.cell(3, {-7.2f, 2.5f, -15.8f});

    b.decal("Coolant", art.coolant, {-5.4f, 0.02f, -21}, 5.0f, 4.0f, Blend::Alpha);
    {
        Entity& e = b.add("Coolant hazard", {-5.4f, 0.1f, -21});
        Trigger t;
        t.kind = TriggerKind::Hazard;
        t.halfSize = {2.3f, 0.15f};
        t.halfDepth = 1.8f;
        e.trigger = t;
    }

    b.box("Reactor base", art.metal, -0.9f, 0, -20.9f, 0.9f, 0.3f, -19.1f, 1);
    for (int i = 0; i < 3; i++) { // lit at run time, so their shading turns with them
        Entity& e = b.add("Reactor ring " + std::to_string(i + 1), {0, 1.0f + 0.8f * i, -20},
                          {1.2f - 0.2f * i, 0.3f, 1.2f - 0.2f * i}, {0, 30.0f * i, 0});
        MeshRenderer m;
        m.texture = art.stripes;
        m.lighting = Lighting::Lit;
        e.mesh = m;
        e.spin = Spin{{0, i % 2 ? -60.0f : 45.0f, 0}};
    }
    {
        Entity& e = b.add("Reactor blocker", {0, 1.5f, -20});
        e.collider = Collider{true, {0, 0, 0}, {0.6f, 1.5f, 0.6f}};
    }

    {
        Entity& e = b.add("Sentry", {-3.5f, 1.0f, -23.5f}, {0.9f, 0.9f, 0.9f});
        MeshRenderer m;
        m.mesh = art.gem;
        m.texture = art.metal;
        m.color = {255, 110, 90, 255};
        m.lighting = Lighting::Lit;
        e.mesh = m;
        e.spin = Spin{{0, 180, 0}};
        e.mover = Mover{{7, 0, 0}, 6};
        Trigger t;
        t.kind = TriggerKind::Hazard;
        t.halfSize = {0.35f, 0.5f};
        t.halfDepth = 0.35f;
        e.trigger = t;
    }

    // The bay door and its console.
    Id door = 0;
    {
        Entity& e = b.add("Bay door", {0, 1.5f, -28.2f}, {3, 3, 0.3f});
        MeshRenderer m;
        m.texture = art.stripes;
        m.lighting = Lighting::Lit;
        e.mesh = m;
        e.collider = Collider{};
        e.mover = Mover{{0, 2.95f, 0}, 1.6f, true};
        door = e.id;
    }
    b.box("Console", art.metal, -3.0f, 0, -28, -2.0f, 1.0f, -27.4f, 1);
    {
        Entity& e = b.add("Console screen", {-2.5f, 1.25f, -27.9f}, {0.9f, 0.5f, 0.1f});
        MeshRenderer m;
        m.texture = art.screen;
        m.fog = false;
        e.mesh = m;
    }
    {
        Entity& e = b.add("Console switch", {-2.5f, 1.0f, -26.9f});
        Trigger t;
        t.kind = TriggerKind::Switch;
        t.halfSize = {0.9f, 1.0f};
        t.halfDepth = 0.7f;
        t.target = door;
        t.use = true;
        t.needsAll = true;
        t.sound = art.door;
        e.trigger = t;
    }

    // The lift beyond the door.
    b.floorAndCeiling("Lift", -3, -34, 3, -28, 3.5f);
    b.box("Lift wall north", art.wall, -3.4f, 0, -34.4f, 3.4f, 3.5f, -34);
    b.box("Lift wall west", art.wall, -3.4f, 0, -34, -3, 3.5f, -28.4f);
    b.box("Lift wall east", art.wall, 3, 0, -34, 3.4f, 3.5f, -28.4f);
    b.decal("Lift pad", art.glow, {0, 0.02f, -32}, 2.4f, 2.4f, Blend::Additive);
    {
        Entity& e = b.add("Lift goal", {0, 1.0f, -32});
        Trigger t;
        t.kind = TriggerKind::Goal;
        t.halfSize = {0.8f, 1.0f};
        t.halfDepth = 0.8f;
        t.sound = art.goal;
        e.trigger = t;
    }

    b.light("Dock light", {0, 3.4f, 0}, {255, 226, 180, 255}, 1.1f, 11);
    b.light("Corridor light", {0, 2.6f, -9}, {120, 160, 255, 255}, 1.0f, 6);
    b.light("Reactor light", {0, 4.2f, -20}, {120, 220, 255, 255}, 0.9f, 11);
    b.light("Gantry light", {5.5f, 4.0f, -24.5f}, {255, 170, 90, 255}, 1.0f, 8);
    b.light("Crate light", {-6.0f, 4.0f, -16}, {255, 236, 200, 255}, 0.8f, 7);
    b.light("Coolant light", {-5.4f, 1.2f, -21}, {60, 255, 180, 255}, 0.9f, 5);
    b.light("Door light", {0, 4.0f, -26.5f}, {255, 90, 80, 255}, 0.9f, 7);
    b.light("Lift light", {0, 3.0f, -31}, {130, 255, 160, 255}, 1.0f, 7);

    {
        Entity e;
        e.id = newId();
        e.name = "Crosshair";
        e.transform2d = Transform2D{{320, 224}, 0, {1, 1}};
        e.sprite = SpriteRenderer{art.cross, {16, 16}, {255, 255, 255, 255}, 90, true};
        b.scene.entities.push_back(std::move(e));
    }
    b.text("HUD cells", 16, 14, "CELLS {c}/{t}", 16, {140, 255, 200, 255});
    b.text("HUD title", 640 - 16 - 16 * 13, 14, "RELAY STATION", 16, {255, 226, 120, 255});
    b.text("HUD help", 16, 420, "X JUMP  SQUARE USE CONSOLE", 12, {200, 208, 230, 255});
    return b.scene;
}

std::string hum()
{
    return sound([](std::vector<std::int16_t>& out) {
        // Two seconds of whole cycles, so the loop has no click.
        out.assign(static_cast<std::size_t>(2 * kRate), 0);
        for (std::size_t i = 0; i < out.size(); i++) {
            const float t = static_cast<float>(i) / kRate, two_pi = 6.2831853f;
            const float swell = 0.75f + 0.25f * std::sin(two_pi * 0.5f * t);
            const float v = 0.5f * std::sin(two_pi * 55 * t) + 0.3f * std::sin(two_pi * 82.5f * t) + 0.12f * std::sin(two_pi * 220 * t) * swell;
            out[i] = static_cast<std::int16_t>(v * swell * 0.18f * 32767.0f);
        }
    });
}

} // namespace

Project createFirstPersonProject(const fs::path& folder, const std::string& name)
{
    Project project = createProject(folder, name);
    const auto add = [&](const std::string& file, const std::string& bytes) {
        const Id id = newId();
        writeFileAtomic(project.root / "assets" / file, bytes);
        writeFileAtomic(project.root / "assets" / (file + ".meta"), "{\n  \"id\": \"" + idToString(id) + "\"\n}\n");
        return id;
    };
    Art art{};
    art.floor = add("floor.tga", panels(128, 4, {92, 98, 112, 255}, {40, 44, 56, 255}).tga());
    art.wall = add("wall.tga", panels(128, 2, {126, 132, 150, 255}, {50, 56, 72, 255}).tga());
    art.ceiling = add("ceiling.tga", panels(64, 2, {72, 76, 92, 255}, {30, 32, 44, 255}).tga());
    art.crate = add("crate.tga", crate().tga());
    art.stripes = add("stripes.tga", stripes().tga());
    art.screen = add("screen.tga", screen().tga());
    art.coolant = add("coolant.tga", coolant().tga());
    art.glow = add("glow.tga", glow().tga());
    art.metal = add("metal.tga", metal().tga());
    art.cross = add("crosshair.tga", crosshair().tga());
    art.panel = add("panel.obj", kPanel);
    art.gem = add("gem.obj", kGem);
    art.jump = add("jump.wav", sound([](auto& s) { tone(s, 0, 0.14f, 260, 520, 0.2f); }));
    art.pick = add("cell.wav", sound([](auto& s) {
        const float notes[3] = {660, 880, 1320};
        for (int i = 0; i < 3; i++) tone(s, static_cast<std::size_t>(i * 0.06f * kRate), 0.16f, notes[i], notes[i], 0.2f, 0.25f);
    }));
    art.hurt = add("hurt.wav", sound([](auto& s) { tone(s, 0, 0.35f, 360, 80, 0.3f, 0.3f); }));
    art.door = add("door.wav", sound([](auto& s) {
        tone(s, 0, 1.4f, 60, 140, 0.25f, 0.4f);
        tone(s, 0, 0.1f, 900, 600, 0.2f);
    }));
    art.goal = add("lift.wav", sound([](auto& s) {
        const float notes[4] = {392, 523.25f, 659.25f, 783.99f};
        for (int i = 0; i < 4; i++) tone(s, static_cast<std::size_t>(i * 0.1f * kRate), 0.3f, notes[i], notes[i], 0.2f);
    }));
    art.hum = add("hum.wav", hum());
    saveScene(project, station(art, "RELAY STATION"));
    project.scanAssets();
    return project;
}

} // namespace p2e
