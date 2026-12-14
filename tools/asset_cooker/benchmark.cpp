// The benchmark project: one still scene per thing worth measuring, with its art
// generated here. Results come from running them; nothing is assumed.
#include <cmath>
#include <cstdio>
#include <functional>

#include "art.hpp"
#include "project.hpp"

namespace p2e {
namespace {

// A UV sphere of radius 0.5: 2 * slices * (stacks - 1) triangles.
std::string sphereObj(int slices, int stacks)
{
    constexpr float kPi = 3.14159265358979f;
    std::string out;
    char line[128];
    for (int j = 0; j <= stacks; j++) {
        const float v = static_cast<float>(j) / stacks, phi = v * kPi;
        for (int i = 0; i <= slices; i++) {
            const float u = static_cast<float>(i) / slices, theta = u * 2 * kPi;
            const float x = std::sin(phi) * std::sin(theta), y = std::cos(phi), z = std::sin(phi) * std::cos(theta);
            std::snprintf(line, sizeof line, "v %.6f %.6f %.6f\nvt %.6f %.6f\nvn %.6f %.6f %.6f\n", x * 0.5f, y * 0.5f, z * 0.5f, u * 2, 1 - v, x, y, z);
            out += line;
        }
    }
    const auto corner = [&](int i, int j) {
        const std::string n = std::to_string(j * (slices + 1) + i + 1);
        return n + "/" + n + "/" + n;
    };
    for (int j = 0; j < stacks; j++)
        for (int i = 0; i < slices; i++) {
            // Counter-clockwise from outside; the caps have one triangle per slice.
            if (j) out += "f " + corner(i, j) + " " + corner(i, j + 1) + " " + corner(i + 1, j) + "\n";
            if (j != stacks - 1) out += "f " + corner(i + 1, j) + " " + corner(i, j + 1) + " " + corner(i + 1, j + 1) + "\n";
        }
    return out;
}

Canvas tile(int size, int hue)
{
    Canvas c(size, size);
    const auto shade = [](int v) { return static_cast<std::uint8_t>(std::min(255, std::max(0, v))); };
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            const bool edge = x < 2 || y < 2 || x >= size - 2 || y >= size - 2;
            const bool light = ((x * 4 / size) + (y * 4 / size)) % 2 == 0;
            const int base = edge ? 40 : light ? 210 : 130;
            c.set(x, y, {shade(base - (hue % 4) * 30), shade(base - (hue / 4 % 4) * 30), shade(base - (hue / 16 % 4) * 30), 255});
        }
    return c;
}

struct Builder {
    Scene scene;

    Entity& add(const std::string& name)
    {
        Entity e;
        e.id = newId();
        e.name = name;
        scene.entities.push_back(std::move(e));
        return scene.entities.back();
    }
    void camera(std::array<float, 3> at, std::array<float, 3> rotation = {0, 0, 0})
    {
        Entity& e = add("Camera");
        e.transform3d = Transform3D{at, rotation, {1, 1, 1}};
        e.camera = Camera{60, 0.2f, 100};
    }
    Entity& mesh(const std::string& name, Id id, Id texture, std::array<float, 3> at, float size, Lighting lighting)
    {
        Entity& e = add(name);
        e.transform3d = Transform3D{at, {0, 0, 0}, {size, size, size}};
        MeshRenderer m;
        m.mesh = id;
        m.texture = texture;
        m.lighting = lighting;
        e.mesh = m;
        return e;
    }
    Entity& sprite(const std::string& name, Id texture, float x, float y, float w, float h, Color color = {255, 255, 255, 255})
    {
        Entity& e = add(name);
        e.transform2d = Transform2D{{x, y}, 0, {1, 1}};
        SpriteRenderer s;
        s.texture = texture;
        s.size = {w, h};
        s.color = color;
        s.screen = true;
        e.sprite = s;
        return e;
    }
    void label(const std::string& value)
    {
        Entity& e = add("Label");
        e.transform2d = Transform2D{{24, 20}, 0, {1, 1}};
        e.text = Text{value, 16, {255, 255, 255, 255}, 120, false};
    }
};

// A square block of spheres, all in view of a camera at the origin.
void spheres(Builder& b, Id sphere, Id texture, int count)
{
    b.camera({0, 0, 0});
    const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    const int rows = (count + columns - 1) / columns;
    const float depth = 1.25f * columns;
    for (int i = 0; i < count; i++)
        b.mesh("Sphere " + std::to_string(i + 1), sphere, texture,
               {static_cast<float>(i % columns) - (columns - 1) * 0.5f, static_cast<float>(i / columns) - (rows - 1) * 0.5f, -depth}, 0.9f,
               Lighting::Lit);
    b.scene.environment.ambient = {80, 80, 90, 255};
    b.scene.environment.sunColor = {200, 190, 170, 255};
}

} // namespace

Project createBenchmarkProject(const std::filesystem::path& folder, const std::string& name)
{
    Project project = createProject(folder, name);
    const auto add = [&](const std::string& file, const std::string& bytes) {
        const Id id = newId();
        writeFileAtomic(project.root / "assets" / file, bytes);
        writeFileAtomic(project.root / "assets" / (file + ".meta"), "{\n  \"id\": \"" + idToString(id) + "\"\n}\n");
        return id;
    };
    const Id sphere = add("sphere.obj", sphereObj(16, 16)); // 480 triangles
    const Id stone = add("stone.tga", tile(64, 0).tga());
    std::vector<Id> tiles, indexed;
    for (int i = 0; i < 32; i++) tiles.push_back(add("tile" + std::to_string(i) + ".tga", tile(64, i).tga()));
    for (int i = 0; i < 32; i++) indexed.push_back(add("indexed" + std::to_string(i) + ".tga", tile(64, i).tga()));
    project.scanAssets();
    for (const Id id : indexed) project.setTextureFormat(id, TextureFormat::Auto);

    std::string first;
    const auto scene = [&](const std::string& file, const std::string& title, const std::function<void(Builder&)>& make) {
        Builder b;
        b.scene.name = title;
        b.scene.clearColor = {20, 24, 40, 255};
        make(b);
        b.label(title);
        const std::string path = "scenes/" + file + ".p2scene";
        saveScene(project, b.scene, path);
        if (first.empty()) first = path;
    };

    scene("01_baseline", "BASELINE: ONE CUBE", [&](Builder& b) {
        b.camera({0, 0, 3});
        b.mesh("Cube", kBuiltinCube, stone, {0, 0, 0}, 1, Lighting::Unlit);
    });
    scene("02_triangles_8k", "LIT TRIANGLES: 7680", [&](Builder& b) { spheres(b, sphere, stone, 16); });
    scene("03_triangles_23k", "LIT TRIANGLES: 23040", [&](Builder& b) { spheres(b, sphere, stone, 48); });
    scene("04_clipping", "CLIPPING: SPHERES ALL AROUND", [&](Builder& b) {
        b.camera({0, 0, 0});
        for (int i = 0; i < 12; i++) {
            const float a = i * 3.14159265f / 6;
            b.mesh("Sphere " + std::to_string(i + 1), sphere, stone, {std::sin(a) * 2.2f, 0, -std::cos(a) * 2.2f}, 3, Lighting::Unlit);
            b.scene.entities.back().mesh->doubleSided = true;
        }
    });
    scene("05_fill", "FILL: 12 BLENDED SCREENS", [&](Builder& b) {
        b.camera({0, 0, 3});
        for (int i = 0; i < 12; i++)
            b.sprite("Layer " + std::to_string(i + 1), stone, 320, 224, 640, 448, {255, 255, 255, 64}).sprite->layer = i;
    });
    scene("06_sprites", "SPRITES: 1500", [&](Builder& b) {
        b.camera({0, 0, 3});
        for (int i = 0; i < 1500; i++)
            b.sprite("Sprite " + std::to_string(i + 1), stone, 8.0f + (i % 50) * 12.8f, 48.0f + (i / 50) * 13.0f, 12, 12);
    });
    const auto switching = [&](const std::vector<Id>& textures) {
        return [&](Builder& b) {
            b.camera({0, 0, 3});
            for (int i = 0; i < 256; i++) // neighbours differ, so every sprite switches texture
                b.sprite("Sprite " + std::to_string(i + 1), textures[i % 32], 36.0f + (i % 16) * 38.0f, 60.0f + (i / 16) * 24.0f, 32, 22);
        };
    };
    scene("07_textures_ct32", "TEXTURE SWITCHES: CT32", switching(tiles));
    scene("08_textures_indexed", "TEXTURE SWITCHES: INDEXED", switching(indexed));
    scene("09_entities", "ENTITIES: 1500, MOSTLY CULLED", [&](Builder& b) {
        b.camera({0, 0, 0});
        for (int i = 0; i < 1500; i++) {
            const float a = i * 0.0837758f, r = 8.0f + (i % 10) * 2.0f;
            Entity& e = b.mesh("Cube " + std::to_string(i + 1), kBuiltinCube, stone,
                               {std::sin(a) * r, static_cast<float>(i % 7) - 3, std::cos(a) * r}, 0.3f, Lighting::Unlit);
            e.spin = Spin{};
        }
    });

    // The same receding field with and without coarser meshes.
    const Id sphereMid = add("sphere_mid.obj", sphereObj(10, 10)); // 180 triangles
    const Id sphereLow = add("sphere_low.obj", sphereObj(6, 5));   //  48 triangles
    project.scanAssets();
    const auto field = [&](bool lod) {
        return [&, lod](Builder& b) {
            b.camera({0, 1.5f, 0});
            for (int i = 0; i < 100; i++) {
                const int row = i / 5;
                Entity& e = b.mesh("Sphere " + std::to_string(i + 1), sphere, stone,
                                   {(i % 5 - 2) * 1.6f * (1 + row * 0.15f), 0, -4.0f - row * 2.5f}, 1, Lighting::Lit);
                if (lod) e.mesh->lods = {{{sphereMid, 10.0f}, {sphereLow, 22.0f}}};
            }
            b.scene.environment.ambient = {80, 80, 90, 255};
            b.scene.environment.sunColor = {200, 190, 170, 255};
        };
    };
    scene("10_field", "FIELD: 100 SPHERES", field(false));
    scene("11_field_lod", "FIELD: 100 SPHERES WITH LOD", field(true));

    project.startupScene = first;
    saveProject(project);
    return project;
}

} // namespace p2e
