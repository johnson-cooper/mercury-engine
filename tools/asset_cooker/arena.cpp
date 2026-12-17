#include <array>
#include <string>

#include "arena_script.h"
#include "art.hpp"
#include "project.hpp"

namespace p2e {
namespace {
using Vec3 = std::array<float, 3>;

Canvas plate(Rgba base, Rgba trim)
{
    Canvas image(32, 32);
    image.rect(0, 0, 32, 32, trim);
    image.rect(2, 2, 28, 28, base);
    image.rect(4, 4, 2, 2, trim);
    image.rect(26, 26, 2, 2, trim);
    return image;
}

struct Arena {
    Scene scene;
    Id panel, floor, cover, white, drone, reticle;
    Id rifle, bolt, jump;
    int map = 0; // 0 Foundry Circuit, 1 Cooling Yard

    Entity& object(const std::string& name, Vec3 pos, Vec3 size = {1, 1, 1})
    {
        Entity e;
        e.id = newId();
        e.name = name;
        e.transform3d = Transform3D{pos, {0, 0, 0}, size};
        scene.entities.push_back(std::move(e));
        return scene.entities.back();
    }

    Entity& box(const std::string& name, Vec3 pos, Vec3 size, Id texture, Color color, bool solid = true)
    {
        Entity& e = object(name, pos, size);
        MeshRenderer m;
        m.texture = texture;
        m.color = color;
        m.lighting = solid ? Lighting::Baked : Lighting::Unlit;
        m.tiling = solid ? 1.75f : 0.0f;
        e.mesh = m;
        if (solid) e.collider = Collider{};
        return e;
    }

    Entity& hud(const std::string& name, float x, float y, const std::string& tag, bool enabled)
    {
        Entity e;
        e.id = newId();
        e.name = name;
        e.transform2d = Transform2D{{x, y}, 0, {1, 1}};
        e.enabled = enabled;
        e.tag = tag;
        scene.entities.push_back(std::move(e));
        return scene.entities.back();
    }

    void label(const std::string& name, float x, float y, const std::string& value, float size, Color color,
               const std::string& tag = {}, bool enabled = true)
    {
        hud(name, x, y, tag, enabled).text = Text{value, size, color, 100, false};
    }

    void sprite(const std::string& name, float x, float y, float w, float h, Id texture, Color color,
                const std::string& tag = {}, bool enabled = true)
    {
        hud(name, x, y, tag, enabled).sprite = SpriteRenderer{texture, {w, h}, color, 40, true};
    }

    void build()
    {
        constexpr Color ice{190, 248, 249, 255}, amber{255, 183, 83, 255},
            dark{12, 24, 32, 230}, neutral{255, 255, 255, 255};
        scene.name = map ? "Cooling Yard" : "Foundry Circuit";
        scene.navigation = true;
        scene.clearColor = {15, 30, 44, 255};
        scene.environment.ambient = {145, 155, 170, 255};
        scene.environment.sunColor = {106, 100, 93, 255};
        scene.environment.sunDirection = {-0.5f, 1.0f, 0.3f};
        scene.environment.fogColor = {22, 39, 55, 255};
        scene.environment.fogStart = 14;
        scene.environment.fogEnd = 28;

        // Each map leads to the other, so that cooking one cooks both. The link is off and far
        // below the floor: nothing ever touches it.
        Entity& link = object("Map link", {0, -40, 0});
        link.enabled = false;
        link.trigger = Trigger{TriggerKind::Goal, {0.1f, 0.1f}};
        link.trigger->halfDepth = 0.1f;
        link.trigger->scene = map ? "scenes/main.p2scene" : "scenes/yard.p2scene";

        Entity& control = object("Foundry Circuit rules", {0, 0, 0});
        control.script = Script{"arena_match"};
        control.script->sound = rifle;
        Entity& player = object("Player", {0, 1.5f, 7});
        player.camera = Camera{64, 0.15f, 32};
        player.fpsPlayer = FpsPlayer{};
        player.fpsPlayer->jumpSound = jump;
        player.trigger = Trigger{TriggerKind::Script, {0.32f, 0.52f}};
        player.trigger->halfDepth = 0.32f;

        Entity& spectator = object("Spectator camera", {8, 4.8f, 8});
        spectator.transform3d->rotation = {-16, 43, 0};
        spectator.camera = Camera{66, 0.15f, 32};
        spectator.tag = "arena-spectator";

        // The second player of a two-player match; off in single player.
        Entity& guest = object("Second player", {0, 1.5f, -7});
        guest.id = kArenaGuestId;
        guest.transform3d->rotation = {0, 180, 0};
        guest.enabled = false;
        guest.camera = Camera{64, 0.15f, 32};
        guest.trigger = Trigger{TriggerKind::Script, {0.32f, 0.52f}};
        guest.trigger->halfDepth = 0.32f;

        // The third and fourth players, off unless a match has that many.
        const struct { const char* name; Id id; Vec3 at; float yaw; } others[] = {
            {"Third player", kArenaThirdId, {-7, 1.5f, -2}, -90},
            {"Fourth player", kArenaFourthId, {7, 1.5f, -2}, 90}};
        for (const auto& o : others) {
            Entity& other = object(o.name, o.at);
            other.id = o.id;
            other.transform3d->rotation = {0, o.yaw, 0};
            other.enabled = false;
            other.camera = Camera{64, 0.15f, 32};
            other.trigger = Trigger{TriggerKind::Script, {0.32f, 0.52f}};
            other.trigger->halfDepth = 0.32f;
        }

        box("Foundry floor", {0, -0.15f, 0}, {20, 0.3f, 20}, floor, neutral);
        box("Ceiling", {0, 5.5f, 0}, {20, 0.4f, 20}, panel, {95, 120, 145, 255});
        for (float sign : {-1.0f, 1.0f}) {
            box("Long wall", {10 * sign, 2.6f, 0}, {0.45f, 5.4f, 20}, panel, {141, 192, 214, 255});
            box("End wall", {0, 2.6f, 10 * sign}, {20, 5.4f, 0.45f}, panel, {115, 159, 192, 255});
            box("Wall conduit", {9.72f * sign, 2.6f, 0}, {0.12f, 0.11f, 19.45f}, white, ice, false);
            box("Endpoint strip", {0, 2.6f, 9.72f * sign}, {19.45f, 0.11f, 0.12f}, white, amber, false);
        }

        if (!map) {
            box("Separator", {0, 1.25f, 0}, {5.5f, 2.5f, 0.85f}, cover, neutral);
            box("Safety stripe", {0, 2.3f, 0}, {5.52f, 0.12f, 0.87f}, white, amber, false);
            box("Pump housing", {-5.3f, 0.65f, 3.1f}, {1.4f, 1.3f, 2.2f}, cover, neutral);
            box("Power housing", {4.8f, 0.85f, -4.6f}, {1.8f, 1.7f, 1.8f}, cover, neutral);
            box("Observation deck", {7.7f, 0.45f, 3}, {3.2f, 0.9f, 7.2f}, panel, ice);
            for (int i = 0; i < 3; i++) {
                const float height = 0.225f * (i + 1);
                box("Deck step", {4.85f + i * 0.5f, height * 0.5f, 3}, {0.5f, height, 2.1f}, panel, ice);
            }
        } else {
            // Two baffles make a lane down the middle, with a crate in it and a stack at each end.
            for (float sign : {-1.0f, 1.0f}) {
                box("Baffle", {3.6f * sign, 1.25f, 0}, {0.85f, 2.5f, 6.4f}, cover, neutral);
                box("Baffle stripe", {3.6f * sign, 2.3f, 0}, {0.87f, 0.12f, 6.42f}, white, amber, false);
                box("Coolant stack", {5.6f * sign, 0.7f, -5.2f * sign}, {1.6f, 1.4f, 1.6f}, cover, neutral);
            }
            box("Middle crate", {0, 0.5f, 0}, {1.6f, 1.0f, 1.6f}, panel, ice);
            box("Low wall", {-2.2f, 0.45f, 5.6f}, {3.2f, 0.9f, 0.7f}, cover, neutral);
            box("Low wall", {2.2f, 0.45f, -5.6f}, {3.2f, 0.9f, 0.7f}, cover, neutral);
        }

        const Vec3 starts[] = {{0, 1.5f, 3}, {1.5f, 1.5f, -3.5f}, {-7, 1.5f, 4}};
        const Color colors[] = {{255, 137, 102, 255}, {155, 165, 255, 255}, {255, 222, 120, 255}};
        for (int i = 0; i < 3; i++) {
            Entity& bot = box("Drone " + std::to_string(i + 1), starts[i], {0.85f, 0.95f, 0.85f}, drone, colors[i], false);
            bot.tag = "arena-bot";
            bot.script = Script{"arena_bot"};
            bot.script->params[0] = static_cast<float>(i + 1);
            bot.trigger = Trigger{TriggerKind::Script, {0.44f, 0.49f}};
            bot.trigger->halfDepth = 0.44f;
        }

        const Vec3 posts[] = {{-7, 1.5f, -7}, {7, 1.5f, -7}, {-7, 1.5f, 7}, {7, map ? 1.5f : 2.4f, 4}, {0, 1.5f, 7}};
        for (const Vec3& p : posts) object("Spawn and patrol point", p).tag = "arena-post";

        for (int i = 0; i < 8; i++) {
            Entity& shot = box("Pooled charge", {0, 1, 0}, {0.19f, 0.19f, 0.19f}, white, ice, false);
            shot.enabled = false;
            shot.tag = "arena-bolt";
            shot.script = Script{"arena_bolt"};
            shot.script->params[0] = static_cast<float>(i);
        }

        for (const Vec3& p : {Vec3{-6.8f, 1.5f, 1}, Vec3{7.5f, map ? 1.5f : 2.4f, 2.5f}}) {
            Entity& charge = box("Pulse charge pickup", {p[0], p[1] - 0.42f, p[2]}, {0.33f, 0.5f, 0.33f}, white, ice, false);
            charge.spin = Spin{{0, 90, 0}};
            const Id model = charge.id;
            Entity& pickup = object("Charge pickup sensor", p);
            pickup.script = Script{"arena_ammo"};
            pickup.script->target = model;
        }

        // Bodies by which the players of a match see each other, with a
        // visor to show which way they look.
        const Color bodies[] = {{110, 236, 214, 255}, {214, 255, 122, 255}, {255, 150, 214, 255}, {150, 190, 255, 255}};
        for (const Color& color : bodies) {
            Entity& body = box("Player body", {0, 1.5f, 0}, {0.62f, 1.0f, 0.62f}, drone, color, false);
            body.enabled = false;
            body.tag = "arena-body";
            const Id of = body.id;
            box("Player visor", {0, 0.17f, -0.52f}, {0.66f, 0.14f, 0.08f}, white, amber, false).parent = of;
        }

        // The views come after the rules, so they show what this step did.
        Entity& view = object("Foundry Circuit view", {0, 0, 0});
        view.script = Script{"arena_view"};
        view.script->sound = rifle;
        Entity& pulse = object("Launcher sound", {0, 0, 0});
        pulse.script = Script{"arena_view_pulse"};
        pulse.script->sound = bolt;

        sprite("Match header", 320, 25, 608, 32, white, dark);
        sprite("Weapon panel", 320, 411, 608, 52, white, dark);
        label("Arena name", 26, 18, map ? "COOLING YARD" : "FOUNDRY CIRCUIT", 14, ice);
        label("Scores", 270, 18, "YOU {v0}  A {v1} B {v2} C {v3}", 11, neutral, "arena-score");
        label("Scores, first player", 270, 18, "YOU {v0}  P2 {v1} B {v2} C {v3}", 11, neutral, "arena-score-1", false);
        label("Scores, second player", 270, 18, "P1 {v0}  YOU {v1} B {v2} C {v3}", 11, neutral, "arena-score-2", false);
        // Among three or more, the other sides are people too, so nobody is "B".
        label("Scores, first of several", 270, 18, "P1  1:{v0} 2:{v1} 3:{v2} 4:{v3}", 11, neutral, "arena-score-1-all",
              false);
        label("Scores, second of several", 270, 18, "P2  1:{v0} 2:{v1} 3:{v2} 4:{v3}", 11, neutral, "arena-score-2-all",
              false);
        label("Scores, third player", 270, 18, "P3  1:{v0} 2:{v1} 3:{v2} 4:{v3}", 11, neutral, "arena-score-3", false);
        label("Scores, fourth player", 270, 18, "P4  1:{v0} 2:{v1} 3:{v2} 4:{v3}", 11, neutral, "arena-score-4", false);
        label("Health", 27, 395, "HP {v4}", 17, ice, "arena-hp");
        label("Health, third player", 27, 395, "HP {v29}", 17, ice, "arena-hp-3", false);
        label("Health, fourth player", 27, 395, "HP {v38}", 17, ice, "arena-hp-4", false);
        label("Pulse, third player", 138, 396, "PULSE / {v30}", 16, ice, "arena-launcher-3", false);
        label("Pulse, fourth player", 138, 396, "PULSE / {v39}", 16, ice, "arena-launcher-4", false);
        label("Health, second player", 27, 395, "HP {v17}", 17, ice, "arena-hp-2", false);
        label("Arc", 138, 396, "ARC / INF", 16, amber, "arena-rifle");
        label("Pulse", 138, 396, "PULSE / {v5}", 16, ice, "arena-launcher", false);
        label("Pulse, second player", 138, 396, "PULSE / {v18}", 16, ice, "arena-launcher-2", false);
        label("Controls", 28, 418, "R1 FIRE  L1 SWAP  X JUMP", 11, neutral);
        sprite("Crosshair", 320, 224, 16, 16, reticle, neutral, "arena-reticle");
        sprite("Muzzle pulse", 320, 239, 6, 3, white, amber, "arena-fire", false);
        label("Hit confirm", 315, 200, "+", 13, amber, "arena-hit", false);
        sprite("Damage flash", 320, 5, 640, 10, white, {255, 52, 44, 170}, "arena-hurt", false);
        label("Respawning", 181, 214, "OFFLINE   REBOOTING...", 16, amber, "arena-down", false);
        sprite("Result plate", 320, 224, 408, 108, white, dark, "arena-result", false);
        label("Win", 238, 195, "YOU WIN", 23, ice, "arena-win", false);
        label("Loss", 192, 195, "DRONES WIN", 21, amber, "arena-lose", false);
        label("Loss to the other player", 196, 195, "RIVAL WINS", 21, amber, "arena-rival", false);
        label("Draw", 270, 195, "DRAW", 23, ice, "arena-draw", false);
        label("Restart", 213, 240, "START TO RESTART", 14, neutral, "arena-result-help", false);
    }
};
} // namespace

Project createArenaProject(const std::filesystem::path& folder, const std::string& name)
{
    Project project = createProject(folder, name);
    const auto asset = [&](const std::string& filename, const std::string& data) {
        const Id id = newId();
        writeFileAtomic(project.root / "assets" / filename, data);
        writeFileAtomic(project.root / "assets" / (filename + ".meta"), "{\"id\":\"" + idToString(id) + "\"}\n");
        return id;
    };
    Canvas white(8, 8);
    white.rect(0, 0, 8, 8, {255, 255, 255, 255});
    Canvas drone = plate({140, 153, 164, 255}, {44, 55, 64, 255});
    drone.rect(5, 8, 22, 9, {17, 28, 37, 255});
    drone.rect(8, 10, 5, 4, {235, 255, 250, 255});
    drone.rect(19, 10, 5, 4, {235, 255, 250, 255});
    drone.rect(10, 23, 12, 3, {48, 66, 77, 255});
    Canvas reticle(16, 16);
    const Rgba ink{215, 255, 255, 255};
    reticle.rect(7, 1, 2, 4, ink);
    reticle.rect(7, 11, 2, 4, ink);
    reticle.rect(1, 7, 4, 2, ink);
    reticle.rect(11, 7, 4, 2, ink);
    Arena arena{
        {},
        asset("panels.tga", plate({66, 91, 112, 255}, {31, 50, 65, 255}).tga()),
        asset("floor.tga", plate({47, 64, 76, 255}, {29, 47, 56, 255}).tga()),
        asset("cover.tga", plate({103, 93, 81, 255}, {47, 52, 54, 255}).tga()),
        asset("white.tga", white.tga()),
        asset("drone.tga", drone.tga()),
        asset("reticle.tga", reticle.tga()),
        asset("arc.wav", sound([](auto& s) { tone(s, 0, 0.09f, 500, 82, 0.22f, 0.4f); })),
        asset("pulse.wav", sound([](auto& s) { tone(s, 0, 0.18f, 260, 670, 0.22f, 0.4f); })),
        asset("jump.wav", sound([](auto& s) { tone(s, 0, 0.1f, 400, 570, 0.1f); })),
    };
    arena.build();
    saveScene(project, arena.scene);
    // The second map: the same players, rules and screens on another floor plan.
    arena.scene = Scene{};
    arena.map = 1;
    arena.build();
    saveScene(project, arena.scene, "scenes/yard.p2scene");
    std::filesystem::create_directories(project.root / "scripts");
    writeFileAtomic(project.root / "scripts" / "arena.c",
                    std::string(reinterpret_cast<const char*>(kArenaScript), sizeof kArenaScript));
    writeFileAtomic(project.root / "ASSET_CREDITS.txt",
                    "Foundry Circuit: original procedural meshes, textures, and synthesized sounds.\n"
                    "Generated by Mercury Engine. The template uses no third-party art or sound.\n");
    project.scanAssets();
    return project;
}
} // namespace p2e
