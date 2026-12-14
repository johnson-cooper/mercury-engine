// The 2D platformer template. All art, sound, music and levels are generated
// here and are original to this project.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <stdexcept>

#include "audio.hpp"
#include "p2e/format.h"
#include "project.hpp"

namespace p2e {
namespace {

namespace fs = std::filesystem;

struct Rgba { std::uint8_t r, g, b, a; };

struct Canvas {
    int width, height;
    std::vector<Rgba> px;
    Canvas(int w, int h) : width(w), height(h), px(static_cast<std::size_t>(w) * h, Rgba{0, 0, 0, 0}) {}
    void set(int x, int y, Rgba c)
    {
        if (x >= 0 && y >= 0 && x < width && y < height) px[static_cast<std::size_t>(y) * width + x] = c;
    }
    void rect(int x, int y, int w, int h, Rgba c)
    {
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) set(x + i, y + j, c);
    }
    void ellipse(float cx, float cy, float rx, float ry, Rgba c)
    {
        for (int y = static_cast<int>(cy - ry); y <= static_cast<int>(cy + ry); y++)
            for (int x = static_cast<int>(cx - rx); x <= static_cast<int>(cx + rx); x++) {
                const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
                if (dx * dx + dy * dy <= 1.0f) set(x, y, c);
            }
    }
    // 32-bit uncompressed TGA, top-left origin.
    std::string tga() const
    {
        std::string out(18, '\0');
        out[2] = 2;
        out[12] = static_cast<char>(width & 255);
        out[13] = static_cast<char>(width >> 8);
        out[14] = static_cast<char>(height & 255);
        out[15] = static_cast<char>(height >> 8);
        out[16] = 32;
        out[17] = 0x28;
        for (const Rgba& p : px) {
            out.push_back(static_cast<char>(p.b));
            out.push_back(static_cast<char>(p.g));
            out.push_back(static_cast<char>(p.r));
            out.push_back(static_cast<char>(p.a));
        }
        return out;
    }
};

// Deterministic speckle for textures.
int noise(int x, int y) { return ((x * 73856093) ^ (y * 19349663)) >> 3 & 15; }

constexpr Rgba kDirt{150, 96, 58, 255}, kDirtDark{118, 72, 44, 255}, kGrass{92, 186, 76, 255}, kGrassLight{150, 222, 96, 255},
    kStone{122, 128, 150, 255}, kStoneDark{82, 86, 108, 255}, kWood{196, 142, 72, 255}, kWoodDark{138, 94, 44, 255},
    kSteel{214, 220, 232, 255}, kLeaf{56, 140, 84, 255}, kCloud{236, 244, 255, 190}, kDark{30, 34, 52, 255}, kWhite{255, 255, 255, 255};

// 4x4 tiles of 32 pixels: grass, dirt, brick, plank, spikes, bush, cloud.
Canvas tiles()
{
    Canvas c(128, 128);
    for (int tile = 0; tile < 2; tile++) {
        const int ox = tile * 32;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) c.set(ox + x, y, noise(x, y) > 11 ? kDirtDark : kDirt);
    }
    for (int x = 0; x < 32; x++) {
        const int depth = 8 + (x / 4 % 2) * 3;
        for (int y = 0; y < depth; y++) c.set(x, y, y < 3 ? kGrassLight : kGrass);
    }
    c.rect(64, 0, 32, 32, kStoneDark);
    for (int row = 0; row < 4; row++) { // brick courses with staggered joints
        c.rect(64, row * 8 + 1, 32, 6, kStone);
        for (int k = 0; k < 2; k++) c.rect(64 + k * 16 + (row % 2) * 8 + 6, row * 8 + 1, 2, 6, kStoneDark);
    }
    c.rect(96, 0, 32, 10, kWood);
    c.rect(96, 8, 32, 3, kWoodDark);
    c.rect(96 + 10, 0, 1, 10, kWoodDark);
    c.rect(96 + 22, 0, 1, 10, kWoodDark);
    for (int s = 0; s < 4; s++) // spikes: tile 5 at (0,32)
        for (int y = 0; y < 16; y++) c.rect(s * 8 + 4 - (y + 1) / 4, 48 + y, std::max(1, (y + 1) / 2), 1, y < 4 ? kWhite : kSteel);
    c.ellipse(32 + 9, 32 + 24, 9, 9, kLeaf);
    c.ellipse(32 + 21, 32 + 22, 10, 11, kLeaf);
    c.ellipse(32 + 16, 32 + 27, 14, 6, kLeaf);
    c.ellipse(64 + 10, 32 + 18, 10, 8, kCloud);
    c.ellipse(64 + 21, 32 + 16, 10, 10, kCloud);
    c.ellipse(64 + 16, 32 + 21, 15, 6, kCloud);
    return c;
}

// Eight 32x32 frames of a small robot: idle x2, run x4, jump, fall.
Canvas hero()
{
    Canvas c(256, 32);
    const Rgba body{236, 130, 60, 255}, shade{176, 84, 40, 255}, visor{120, 224, 236, 255};
    for (int f = 0; f < 8; f++) {
        const int ox = f * 32;
        const int bob = f == 1 || f == 3 || f == 5 ? 1 : 0;
        const int top = 6 + bob;
        c.rect(ox + 15, top - 4, 2, 4, kDark); // antenna
        c.ellipse(ox + 16.0f, static_cast<float>(top - 4), 2.5f, 2.5f, visor);
        c.ellipse(ox + 16.0f, static_cast<float>(top + 10), 11, 11, shade);
        c.ellipse(ox + 15.5f, static_cast<float>(top + 9), 10, 10, body);
        c.rect(ox + 13, top + 4, 13, 7, kDark);
        c.rect(ox + 15, top + 5, 10, 5, visor);
        c.rect(ox + 21, top + 6, 2, 2, kWhite);
        int left = 9, right = 19, lift_left = 0, lift_right = 0;
        if (f >= 2 && f <= 5) {
            static const int stride[4][4] = {{6, 22, 0, 0}, {10, 18, 3, 0}, {13, 15, 0, 0}, {10, 18, 0, 3}};
            left = stride[f - 2][0];
            right = stride[f - 2][1];
            lift_left = stride[f - 2][2];
            lift_right = stride[f - 2][3];
        } else if (f == 6) {
            lift_left = 4;
            lift_right = 2;
        } else if (f == 7) {
            left = 6;
            right = 22;
            lift_right = 2;
        }
        c.rect(ox + left, 26 - lift_left, 5, 5, kDark);
        c.rect(ox + right, 26 - lift_right, 5, 5, kDark);
    }
    return c;
}

// Four 16x16 frames of a turning coin.
Canvas coin()
{
    Canvas c(64, 16);
    const float widths[4] = {7, 5, 2, 5};
    for (int f = 0; f < 4; f++) {
        c.ellipse(f * 16 + 8.0f, 8, widths[f], 7, {190, 128, 30, 255});
        c.ellipse(f * 16 + 8.0f, 8, std::max(1.0f, widths[f] - 1.5f), 5.5f, {255, 210, 70, 255});
        if (widths[f] > 3) c.rect(f * 16 + 7, 5, 2, 6, {255, 240, 170, 255});
    }
    return c;
}

// Two 32x16 frames of a crawling blob.
Canvas blob()
{
    Canvas c(64, 16);
    for (int f = 0; f < 2; f++) {
        const float ox = f * 32 + 16.0f;
        c.ellipse(ox, f ? 11.0f : 10.0f, f ? 15.0f : 13.0f, f ? 6.0f : 7.0f, {112, 62, 160, 255});
        c.ellipse(ox - 2, f ? 10.0f : 9.0f, f ? 11.0f : 10.0f, f ? 4.0f : 5.0f, {164, 100, 214, 255});
        c.rect(static_cast<int>(ox) - 6, 7 + f, 4, 4, kWhite);
        c.rect(static_cast<int>(ox) + 3, 7 + f, 4, 4, kWhite);
        c.rect(static_cast<int>(ox) - 4, 9 + f, 2, 2, kDark);
        c.rect(static_cast<int>(ox) + 5, 9 + f, 2, 2, kDark);
        c.rect(static_cast<int>(ox) - 13, 15, 26, 1, {70, 38, 104, 255});
    }
    return c;
}

Canvas flag()
{
    Canvas c(32, 64);
    c.rect(6, 2, 3, 62, kSteel);
    c.ellipse(7.5f, 3, 3, 3, {255, 210, 70, 255});
    for (int y = 0; y < 20; y++) c.rect(9, 6 + y, 22 - std::abs(y - 10) * 2, 1, y % 10 < 5 ? Rgba{232, 70, 92, 255} : Rgba{255, 120, 130, 255});
    c.rect(2, 61, 11, 3, kStoneDark);
    return c;
}

constexpr int kRate = 22050;

// A square-ish tone sliding from `from` to `to` Hz with a linear fade out.
void tone(std::vector<std::int16_t>& out, std::size_t at, float seconds, float from, float to, float volume, float duty = 0.5f)
{
    const auto count = static_cast<std::size_t>(seconds * kRate);
    if (out.size() < at + count) out.resize(at + count, 0);
    float phase = 0;
    for (std::size_t i = 0; i < count; i++) {
        const float t = static_cast<float>(i) / count;
        phase += (from + (to - from) * t) / kRate;
        phase -= std::floor(phase);
        const float envelope = std::min(1.0f, i / 80.0f) * (1.0f - t);
        const float v = (phase < duty ? 1.0f : -1.0f) * volume * envelope * 32767.0f;
        out[at + i] = static_cast<std::int16_t>(std::clamp(out[at + i] + static_cast<int>(v), -32768, 32767));
    }
}

std::string sound(const std::function<void(std::vector<std::int16_t>&)>& make)
{
    Wave w;
    w.rate = kRate;
    make(w.samples);
    return writeWav(w);
}

// An eight-bar loop in C pentatonic: a plucked melody over a simple bass.
std::string music()
{
    static const int melody[32] = {0, 2, 4, 2, 5, 4, 2, -1, 0, 2, 4, 7, 5, 4, 2, -1,
                                   4, 5, 7, 5, 4, 2, 0, -1, 2, 4, 5, 4, 2, 0, 0, -1};
    static const float scale[8] = {523.25f, 587.33f, 659.25f, 698.46f, 783.99f, 880.0f, 987.77f, 1046.5f};
    static const float bass[8] = {130.81f, 130.81f, 174.61f, 130.81f, 146.83f, 196.0f, 174.61f, 130.81f};
    return sound([](std::vector<std::int16_t>& out) {
        const float beat = 0.25f;
        out.assign(static_cast<std::size_t>(32 * beat * kRate), 0);
        const auto at = [beat](int step) { return static_cast<std::size_t>(step * beat * kRate); };
        for (int i = 0; i < 32; i++) {
            if (melody[i] >= 0) tone(out, at(i), beat * 0.9f, scale[melody[i]], scale[melody[i]], 0.10f, 0.25f);
            if (i % 2 == 0) tone(out, at(i), beat * 0.8f, bass[i / 4], bass[i / 4], 0.13f);
        }
        out.resize(static_cast<std::size_t>(32 * beat * kRate));
    });
}

struct Art {
    Id tiles, hero, coin, blob, flag, jump, pick, hurt, goal, music;
};

Entity entity(const std::string& name, float x, float y)
{
    Entity e;
    e.id = newId();
    e.name = name;
    e.transform2d = Transform2D{{x, y}, 0, {1, 1}};
    return e;
}

// Legend: # ground, B brick, = one-way plank, ^ spikes, * bush, ~ cloud,
// P start, o coin, S blob, F goal flag.
Scene level(const std::string& name, const std::vector<std::string>& rows, const Art& art, const std::string& next, Color sky)
{
    Scene scene;
    scene.name = name;
    scene.clearColor = sky;
    scene.music = art.music;
    Tilemap map;
    map.tileset = art.tiles;
    map.columns = map.rows = 4;
    map.width = static_cast<int>(rows[0].size());
    map.height = static_cast<int>(rows.size());
    map.flags = {P2E_TILE_SOLID, P2E_TILE_SOLID, P2E_TILE_SOLID, P2E_TILE_PLATFORM, P2E_TILE_HAZARD, 0, 0};
    std::vector<Entity> objects;
    int coins = 0, blobs = 0;
    for (int y = 0; y < map.height; y++) {
        if (static_cast<int>(rows[y].size()) != map.width) throw std::runtime_error("Level rows differ in length.");
        for (int x = 0; x < map.width; x++) {
            const float cx = x * 32 + 16.0f, cy = y * 32 + 16.0f;
            const char c = rows[y][x];
            int tile = 0;
            if (c == '#') tile = y > 0 && rows[y - 1][x] == '#' ? 2 : 1;
            else if (c == 'B') tile = 3;
            else if (c == '=') tile = 4;
            else if (c == '^') tile = 5;
            else if (c == '*') tile = 6;
            else if (c == '~') tile = 7;
            map.setCell(x, y, static_cast<std::uint16_t>(tile));
            if (c == 'P') {
                Entity e = entity("Player", cx, cy + 1);
                e.sprite = SpriteRenderer{art.hero, {32, 32}, {255, 255, 255, 255}, 10, false};
                e.animation = SpriteAnimation{8, 1, 10, {{{0, 2}, {2, 4}, {6, 1}, {7, 1}}}};
                Player p;
                p.halfSize = {10, 15};
                p.jumpSound = art.jump;
                p.hurtSound = art.hurt;
                e.player = p;
                e.cameraFollow = CameraFollow{};
                objects.push_back(e);
            } else if (c == 'o') {
                Entity e = entity("Coin " + std::to_string(++coins), cx, cy);
                e.sprite = SpriteRenderer{art.coin, {16, 16}, {255, 255, 255, 255}, 5, false};
                e.animation = SpriteAnimation{4, 1, 8, {{{0, 4}, {0, 0}, {0, 0}, {0, 0}}}};
                e.trigger = Trigger{TriggerKind::Collect, {9, 9}, {}, art.pick};
                objects.push_back(e);
            } else if (c == 'S') {
                Entity e = entity("Blob " + std::to_string(++blobs), cx, cy + 8);
                e.sprite = SpriteRenderer{art.blob, {32, 16}, {255, 255, 255, 255}, 6, false};
                e.animation = SpriteAnimation{2, 1, 4, {{{0, 2}, {0, 0}, {0, 0}, {0, 0}}}};
                e.trigger = Trigger{TriggerKind::Hazard, {12, 6}, {}, 0};
                e.mover = Mover{{96, 0}, 3.0f};
                objects.push_back(e);
            } else if (c == 'F') {
                Entity e = entity("Goal", cx, cy - 16);
                e.sprite = SpriteRenderer{art.flag, {32, 64}, {255, 255, 255, 255}, 4, false};
                e.trigger = Trigger{TriggerKind::Goal, {8, 32}, next, art.goal};
                objects.push_back(e);
            }
        }
    }
    Entity ground = entity("Level", 0, 0);
    ground.tilemap = map;
    Entity hud = entity("HUD coins", 16, 14);
    hud.text = Text{"COINS {c}/{t}", 16, {255, 255, 255, 255}, 100, false};
    Entity title = entity("HUD level", 640 - 16 - 16 * static_cast<float>(name.size()), 14);
    title.text = Text{name, 16, {255, 226, 120, 255}, 100, false};
    scene.entities = {ground};
    scene.entities.insert(scene.entities.end(), objects.begin(), objects.end());
    scene.entities.push_back(hud);
    scene.entities.push_back(title);
    return scene;
}

} // namespace

Project createPlatformerProject(const fs::path& folder, const std::string& name)
{
    Project project = createProject(folder, name);
    const auto add = [&](const std::string& file, const std::string& bytes) {
        const Id id = newId();
        writeFileAtomic(project.root / "assets" / file, bytes);
        writeFileAtomic(project.root / "assets" / (file + ".meta"), "{\n  \"id\": \"" + idToString(id) + "\"\n}\n");
        return id;
    };
    Art art{};
    art.tiles = add("tiles.tga", tiles().tga());
    art.hero = add("hero.tga", hero().tga());
    art.coin = add("coin.tga", coin().tga());
    art.blob = add("blob.tga", blob().tga());
    art.flag = add("flag.tga", flag().tga());
    art.jump = add("jump.wav", sound([](auto& s) { tone(s, 0, 0.16f, 330, 720, 0.25f); }));
    art.pick = add("coin.wav", sound([](auto& s) {
        tone(s, 0, 0.06f, 988, 988, 0.2f);
        tone(s, static_cast<std::size_t>(0.05f * kRate), 0.18f, 1319, 1319, 0.2f);
    }));
    art.hurt = add("hurt.wav", sound([](auto& s) { tone(s, 0, 0.35f, 400, 90, 0.3f, 0.3f); }));
    art.goal = add("goal.wav", sound([](auto& s) {
        const float notes[4] = {523.25f, 659.25f, 783.99f, 1046.5f};
        for (int i = 0; i < 4; i++) tone(s, static_cast<std::size_t>(i * 0.08f * kRate), 0.2f, notes[i], notes[i], 0.2f);
    }));
    art.music = add("theme.wav", music());

    const std::vector<std::string> first = {
        "                                                                ",
        "                                                                ",
        "    ~                   ~                        ~              ",
        "              ~                       ~                    ~    ",
        "                                                                ",
        "                                                                ",
        "                       o o             oo                       ",
        "                      =====           ====                      ",
        "              oo                   o            o               ",
        "             ====          BB     ===          ===              ",
        "  P    o                BBBB                             o    F ",
        "  *            *      BBBBBBBB     S     *  S             BBBBBB",
        "##########   ####################################  ###  ########",
        "##########^^^####################################^^###^^########",
    };
    const std::vector<std::string> second = {
        "                                                                ",
        "        ~                  ~                                    ",
        "                                                ~               ",
        "                                                                ",
        "                                                                ",
        "                                    oo                          ",
        "                o                  ====                         ",
        "               ===             o              o                 ",
        "        o   o          o      ===            ===      o         ",
        "           ===        BB                             ===        ",
        "  P                   BB      S            S                  F ",
        "BBBBBBB   BBBBBBB  BBBBBBB   BBBBBBBBB   BBBBBBB   BBBBBB   BBBB",
        "BBBBBBB   BBBBBBB  BBBBBBB   BBBBBBBBB   BBBBBBB   BBBBBB   BBBB",
        "BBBBBBB^^^BBBBBBB^^BBBBBBB^^^BBBBBBBBB^^^BBBBBBB^^^BBBBBB^^^BBBB",
    };
    const std::string level2 = "scenes/level2.p2scene";
    saveScene(project, level("WORLD 1-1", first, art, level2, {92, 162, 232, 255}));
    saveScene(project, level("WORLD 1-2", second, art, project.startupScene, {52, 40, 92, 255}), level2);
    project.scanAssets();
    return project;
}

} // namespace p2e
