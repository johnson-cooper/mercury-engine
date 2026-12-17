// Arcade vehicles and tracks (contract C22): what the cooker writes and
// refuses, what the loader refuses, and the driving, race and camera rules.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "areas.hpp"
#include "harness.hpp"
#include "p2e/query.h"
// A test of gate rules puts a car just before a gate with a chosen velocity.
#include "../../../runtime/common/src/internal.h"

namespace vehicles {

constexpr float kStep = 1.0f / 60.0f;
constexpr float kPi = 3.14159265f;

static p2e::Entity entity(const std::string& name, float x, float y, float z, float turn = 0)
{
    p2e::Entity e;
    e.id = p2e::newId();
    e.name = name;
    p2e::Transform3D t;
    t.position = {x, y, z};
    t.rotation = {0, turn, 0}; // degrees, positive to the left
    e.transform3d = t;
    return e;
}

static p2e::Entity box(const std::string& name, float x, float y, float z, float hx, float hy, float hz)
{
    p2e::Entity e = entity(name, x, y, z);
    e.collider = p2e::Collider{true, {0, 0, 0}, {hx, hy, hz}};
    return e;
}

// A car standing on the floor at (x, z), facing `turn` degrees left of -z.
static p2e::Entity car(const std::string& name, float x, float z, float turn = 0,
                       p2e::Driver driver = p2e::Driver::Script, float y = 0)
{
    p2e::Entity e = entity(name, x, y + 0.5f, z, turn);
    p2e::Vehicle v;
    v.driver = driver;
    e.vehicle = v;
    return e;
}

// A flat floor, its top at y = 0, 300 m across.
struct Level {
    p2e::Project project;
    p2e::Scene scene;
    p2e::Id add(const p2e::Entity& e)
    {
        scene.entities.push_back(e);
        return e.id;
    }
    p2e::Entity& at(p2e::Id id)
    {
        for (auto& e : scene.entities)
            if (e.id == id) return e;
        throw std::runtime_error("no such entity");
    }
};

static Level level(const fs::path& dir)
{
    Level l;
    l.project = p2e::createProject(dir / p2e::idToString(p2e::newId()), "Vehicles");
    l.scene = p2e::loadScene(l.project);
    l.scene.entities.clear();
    l.add(box("Floor", 0, -0.5f, 0, 150, 0.5f, 150));
    return l;
}

// --- A running copy ----------------------------------------------------------

struct Run {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    P2eGame game{};
    std::uint32_t scene = 0;
    bool ready = false;

    explicit Run(const p2e::CookResult& cooked) : data(aligned(cooked.pak))
    {
        CHECK(cooked.blockers.empty());
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        if (!pak.header) return;
        scene = cooked.scenes[0].entry;
        arena.assign(p2e_world_memory(&pak, scene) / 16 + 1, {});
        ready = p2e_world_init(&w, &pak, scene, arena.data(), arena.size() * 16) == P2E_OK;
        CHECK(ready);
        if (ready) p2e_world_bind(&w, nullptr, 0, &game);
    }
    explicit Run(Level& l) : Run(p2e::cook(l.project, l.scene)) {}
    std::uint32_t index(p2e::Id id) const { return p2e_pak_entity_index(&pak, scene, id); }
    const P2eVehicleState& state(p2e::Id id) const
    {
        const P2eVehicleState* s = p2e_vehicle(&w, index(id));
        if (!s) throw std::runtime_error("not a vehicle");
        return *s;
    }
    void step(int n = 1, std::uint32_t buttons = 0, float stick = 0)
    {
        P2eInput input{};
        input.buttons = buttons;
        input.left_x = stick;
        for (int i = 0; i < n; i++) p2e_world_update(&w, kStep, &input);
    }
    bool drive(p2e::Id id, float throttle, float brake = 0, float steer = 0, bool handbrake = false)
    {
        return p2e_vehicle_drive(&w, index(id), throttle, brake, steer, handbrake) != 0;
    }
    float speed(p2e::Id id) const { return p2e_vehicle_speed(&w, index(id)); }
};

// Where a car is among the world's vehicles.
static std::uint32_t index_of(const Run& run, p2e::Id id)
{
    for (std::uint32_t i = 0; i < run.w.vehicles->count; i++)
        if (run.w.vehicles->state[i].entity == run.index(id)) return i;
    throw std::runtime_error("not a vehicle");
}

// --- Cooking -----------------------------------------------------------------

static const P2eSceneHeader* sceneOf(const Run& run)
{
    return static_cast<const P2eSceneHeader*>(p2e_pak_blob(&run.pak, run.scene));
}

template <class T> static const T* records(const Run& run, int section)
{
    const P2eSceneHeader* s = sceneOf(run);
    return reinterpret_cast<const T*>(reinterpret_cast<const std::uint8_t*>(s) + s->section[section].offset);
}

static std::string refusal(Level& l)
{
    try {
        p2e::cook(l.project, l.scene);
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}

static void cooking(const fs::path& dir)
{
    Level l = level(dir);
    const p2e::Id id = l.add(car("Car", 1, 2, 90, p2e::Driver::Pad));
    p2e::Vehicle& v = *l.at(id).vehicle;
    v = {p2e::Driver::Pad, 40, 9, 13, 31, 5, 90, 0.25f, 7, 2, 1.25f, 0.75f, 0.5f};
    Run run(l);
    if (!run.ready) return;
    CHECK(run.pak.header->version == 14);
    const std::uint32_t modules = run.pak.header->required_modules;
    CHECK((modules & P2E_MODULE_VEHICLES) && (modules & P2E_MODULE_3D));
    CHECK(p2e_pak_supported(&run.pak, P2E_MODULE_MASK));
    CHECK(!p2e_pak_supported(&run.pak, P2E_MODULE_MASK & ~P2E_MODULE_VEHICLES));
    CHECK(sceneOf(run)->section[P2E_SEC_VEHICLE].count == 1 && sceneOf(run)->laps == 0);
    const P2eVehicle& r = records<P2eVehicle>(run, P2E_SEC_VEHICLE)[0];
    CHECK(r.entity == run.index(id) && r.driver == P2E_DRIVER_PAD);
    CHECK(r.top_speed == 40 && r.reverse_speed == 9 && r.acceleration == 13 && r.braking == 31 && r.drag == 5);
    CHECK(std::fabs(r.steer_rate - kPi / 2) < 1e-6f && r.steer_at_speed == 0.25f && r.grip == 7);
    CHECK(r.handbrake_grip == 2 && r.radius == 1.25f && r.ride_height == 0.75f && r.skill == 0.5f);
    CHECK(run.state(id).control && !run.state(id).lap);
    CHECK(std::fabs(run.state(id).yaw - kPi / 2) < 1e-5f);

    // Without vehicles the sections are empty and the module is not asked for.
    l.at(id).vehicle.reset();
    Run without(l);
    if (without.ready) {
        CHECK(!(without.pak.header->required_modules & P2E_MODULE_VEHICLES));
        CHECK(sceneOf(without)->section[P2E_SEC_VEHICLE].count == 0);
        CHECK(!without.w.vehicles);
    }
}

static void refusals(const fs::path& dir)
{
    const auto base = [&](p2e::Id& id) {
        Level l = level(dir);
        id = l.add(car("Car", 0, 0));
        return l;
    };
    const auto refused = [&](const std::function<void(Level&, p2e::Id)>& change, const char* because) {
        p2e::Id id = 0;
        Level l = base(id);
        change(l, id);
        const std::string said = refusal(l);
        if (said.find(because) == std::string::npos) std::printf("wanted '%s', got '%s'\n", because, said.c_str());
        CHECK(said.find(because) != std::string::npos);
    };
    using L = Level&;
    refused([](L l, p2e::Id) { l.project.features &= ~p2e::kFeatureVehicles; }, "Vehicles feature turned off");
    refused([](L l, p2e::Id) { for (int i = 1; i < 9; i++) l.add(car("More", float(i) * 3, 0)); }, "at most 8 vehicles");
    refused([](L l, p2e::Id id) {
        l.at(id).vehicle->driver = p2e::Driver::Pad;
        l.add(car("Two", 5, 0, 0, p2e::Driver::Pad));
    }, "only one vehicle");
    refused([](L l, p2e::Id id) { l.at(id).mover = p2e::Mover{{1, 0, 0}, 2, false}; }, "cannot also be");
    refused([](L l, p2e::Id id) { l.at(id).spin = p2e::Spin{{0, 9, 0}}; }, "cannot also be");
    refused([](L l, p2e::Id id) { l.at(id).camera = p2e::Camera{60, 0.1f, 100}; }, "cannot also be");
    refused([](L l, p2e::Id id) { l.at(id).collider = p2e::Collider{true, {}, {1, 1, 1}}; }, "no colliders");
    refused([](L l, p2e::Id id) {
        p2e::Entity part = box("Bumper", 0, 0, -1, 0.5f, 0.2f, 0.2f);
        part.parent = id;
        l.add(part);
    }, "no colliders");
    const auto held = [](L l, p2e::Id id, const std::function<void(p2e::Entity&)>& change) {
        p2e::Entity holder = entity("Holder", 0, 0, 0);
        change(holder);
        l.scene.entities.insert(l.scene.entities.begin(), holder);
        l.at(id).parent = holder.id;
    };
    refused([&](L l, p2e::Id id) { held(l, id, [](p2e::Entity& h) { h.transform3d->rotation = {0, 10, 0}; }); }, "holds a vehicle");
    refused([&](L l, p2e::Id id) { held(l, id, [](p2e::Entity& h) { h.transform3d->scale = {2, 2, 2}; }); }, "holds a vehicle");
    refused([&](L l, p2e::Id id) { held(l, id, [](p2e::Entity& h) { h.mover = p2e::Mover{{1, 0, 0}, 2, false}; }); },
            "holds a vehicle");
    const std::pair<std::function<void(p2e::Vehicle&)>, const char*> bad[] = {
        {[](p2e::Vehicle& v) { v.topSpeed = 101; }, "top speed"},
        {[](p2e::Vehicle& v) { v.topSpeed = 0.5f; }, "top speed"},
        {[](p2e::Vehicle& v) { v.reverseSpeed = -1; }, "reverse speed"},
        {[](p2e::Vehicle& v) { v.acceleration = 0; }, "acceleration"},
        {[](p2e::Vehicle& v) { v.braking = 201; }, "braking"},
        {[](p2e::Vehicle& v) { v.drag = -1; }, "drag"},
        {[](p2e::Vehicle& v) { v.steering = 601; }, "steering rate"},
        {[](p2e::Vehicle& v) { v.steeringAtSpeed = 1.5f; }, "steering left"},
        {[](p2e::Vehicle& v) { v.grip = 61; }, "grip"},
        {[](p2e::Vehicle& v) { v.handbrakeGrip = -1; }, "handbrake grip"},
        {[](p2e::Vehicle& v) { v.radius = 0.05f; }, "collision radius"},
        {[](p2e::Vehicle& v) { v.rideHeight = 11; }, "ride height"},
        {[](p2e::Vehicle& v) { v.skill = 0; }, "skill"},
        {[](p2e::Vehicle& v) { v.topSpeed = std::numeric_limits<float>::quiet_NaN(); }, "top speed"},
    };
    for (const auto& [change, because] : bad)
        refused([&, change = change](L l, p2e::Id id) { change(*l.at(id).vehicle); }, because);

    // Under a parent that only moves it aside, the car is where it stands.
    p2e::Id id = 0;
    Level l = base(id);
    held(l, id, [](p2e::Entity& h) { h.transform3d->position = {10, 0, -4}; });
    Run run(l);
    if (run.ready) {
        CHECK(std::fabs(run.state(id).position[0] - 10) < 1e-4f && std::fabs(run.state(id).position[2] + 4) < 1e-4f);
        run.step(30);
        CHECK(std::fabs(run.w.entities[run.index(id)].position[0]) < 1e-3f);
    }
}

// --- What the loader refuses -------------------------------------------------

// Cooks, lets `damage` change the scene blob, and opens it.
static P2eResult damaged(const p2e::CookResult& cooked,
                         const std::function<void(std::uint8_t*, P2eSceneHeader*, P2ePakHeader*)>& damage)
{
    auto data = aligned(cooked.pak);
    auto* bytes = reinterpret_cast<std::uint8_t*>(data.data());
    auto* header = reinterpret_cast<P2ePakHeader*>(bytes);
    auto* entries = reinterpret_cast<P2ePakEntry*>(bytes + header->entry_offset);
    auto* blob = bytes + entries[cooked.scenes[0].entry].offset;
    damage(blob, reinterpret_cast<P2eSceneHeader*>(blob), header);
    P2ePak pak{};
    return p2e_pak_open(&pak, data.data(), cooked.pak.size());
}

template <class T> static void loaderField(const p2e::CookResult& cooked, int section, int record,
                                           const std::function<void(T&)>& change, P2eResult wanted, int line)
{
    const P2eResult got = damaged(cooked, [&](std::uint8_t* blob, P2eSceneHeader* s, P2ePakHeader*) {
        change(reinterpret_cast<T*>(blob + s->section[section].offset)[record]);
    });
    if (got != wanted) std::printf("loader check from line %d: got %d\n", line, int(got));
    CHECK(got == wanted);
}

static void loader(const fs::path& dir)
{
    Level l = level(dir);
    l.add(car("A", 0, 0, 0, p2e::Driver::Pad));
    l.add(car("B", 4, 0));
    // Room in the blob for an over-long array to reach the capacity check.
    for (int i = 0; i < 60; i++) l.add(entity("Filler", float(i), 0, 140));
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    CHECK(damaged(cooked, [](std::uint8_t*, P2eSceneHeader*, P2ePakHeader*) {}) == P2E_OK);
    const auto field = [&](const std::function<void(P2eVehicle&)>& change, int line) {
        loaderField<P2eVehicle>(cooked, P2E_SEC_VEHICLE, 1, change, P2E_ERR_FORMAT, line);
    };
    const float nan = std::numeric_limits<float>::quiet_NaN();
    field([](P2eVehicle& v) { v.entity = 1000; }, __LINE__);
    field([](P2eVehicle& v) { v.entity = 1; }, __LINE__); // the same car twice
    field([](P2eVehicle& v) { v.driver = 3; }, __LINE__);
    field([](P2eVehicle& v) { v.driver = P2E_DRIVER_PAD; }, __LINE__); // a second pad
    field([](P2eVehicle& v) { v.top_speed = 101; }, __LINE__);
    field([](P2eVehicle& v) { v.reverse_speed = -1; }, __LINE__);
    field([](P2eVehicle& v) { v.acceleration = 0; }, __LINE__);
    field([](P2eVehicle& v) { v.braking = 1000; }, __LINE__);
    field([](P2eVehicle& v) { v.drag = -1; }, __LINE__);
    field([](P2eVehicle& v) { v.steer_rate = 11; }, __LINE__);
    field([](P2eVehicle& v) { v.steer_at_speed = 2; }, __LINE__);
    field([](P2eVehicle& v) { v.grip = 61; }, __LINE__);
    field([](P2eVehicle& v) { v.handbrake_grip = -1; }, __LINE__);
    field([](P2eVehicle& v) { v.radius = 0; }, __LINE__);
    field([](P2eVehicle& v) { v.ride_height = 11; }, __LINE__);
    field([](P2eVehicle& v) { v.skill = 2; }, __LINE__);
    field([nan](P2eVehicle& v) { v.top_speed = nan; }, __LINE__);
    field([nan](P2eVehicle& v) { v.radius = nan; }, __LINE__);
    // Counts and offsets.
    const auto whole = [&](const std::function<void(P2eSceneHeader*, P2ePakHeader*)>& change, P2eResult wanted,
                           int line = __builtin_LINE()) {
        const P2eResult got = damaged(cooked, [&](std::uint8_t*, P2eSceneHeader* s, P2ePakHeader* h) { change(s, h); });
        if (got != wanted) std::printf("header check from line %d: got %d\n", line, int(got));
        CHECK(got == wanted);
    };
    const auto over = [&](int section, std::uint32_t count) {
        whole([&](P2eSceneHeader* s, P2ePakHeader*) { s->section[section] = {count, 16}; }, P2E_ERR_LIMIT);
    };
    over(P2E_SEC_VEHICLE, 9);
    over(P2E_SEC_TRACK_POINT, 129);
    over(P2E_SEC_CHASE_CAMERA, 9);
    whole([](P2eSceneHeader* s, P2ePakHeader*) { s->section[P2E_SEC_VEHICLE].offset = 0x7ffffff0u; }, P2E_ERR_FORMAT);
    whole([](P2eSceneHeader* s, P2ePakHeader*) { s->section[P2E_SEC_VEHICLE].offset += 2; }, P2E_ERR_FORMAT);
    whole([](P2eSceneHeader* s, P2ePakHeader*) { s->laps = 3; }, P2E_ERR_FORMAT); // laps and no track
    whole([](P2eSceneHeader*, P2ePakHeader* h) { h->required_modules &= ~P2E_MODULE_VEHICLES; }, P2E_ERR_FORMAT);
    fuzz(cooked.pak, 3000);
}

// --- Driving -----------------------------------------------------------------

static void pedals(const fs::path& dir)
{
    Level l = level(dir);
    const p2e::Id id = l.add(car("Car", 0, 100, 0, p2e::Driver::Pad));
    Run run(l);
    if (!run.ready) return;
    run.step(30);
    CHECK(run.state(id).grounded && std::fabs(run.speed(id)) < 1e-4f);
    CHECK(std::fabs(run.w.entities[run.index(id)].position[1] - 0.5f) < 0.03f); // rides where it was put
    run.step(60, P2E_PAD_CROSS);
    CHECK(std::fabs(run.speed(id) - 12) < 0.3f); // 12 m/s/s
    run.step(180, P2E_PAD_CROSS);
    CHECK(std::fabs(run.speed(id) - 30) < 0.05f && run.state(id).position[2] < 50);
    run.step(30); // coasting: 4 m/s/s
    CHECK(std::fabs(run.speed(id) - 28) < 0.1f);
    run.step(60, P2E_PAD_SQUARE); // braking: 30 m/s/s, down to rest and on into reverse
    CHECK(run.speed(id) <= 0.1f);
    run.step(90, P2E_PAD_SQUARE);
    CHECK(std::fabs(run.speed(id) + 8) < 0.05f);
    run.step(10, P2E_PAD_CROSS); // the accelerator brakes a car rolling backwards
    CHECK(run.speed(id) > -8 + 4);
    run.step(600);
    CHECK(std::fabs(run.speed(id)) < 1e-3f);
}

static void steering(const fs::path& dir)
{
    Level l = level(dir);
    const p2e::Id id = l.add(car("Car", 0, 0, 0, p2e::Driver::Pad));
    {
        Run run(l);
        if (!run.ready) return;
        run.step(30, P2E_PAD_LEFT);
        CHECK(std::fabs(run.state(id).yaw) < 1e-5f); // nothing turns at rest
        run.step(60, P2E_PAD_CROSS);
        run.step(20, P2E_PAD_CROSS | P2E_PAD_LEFT);
        const float left = run.state(id).yaw;
        CHECK(left > 0.2f && run.state(id).position[0] < -0.1f);
        run.step(40, P2E_PAD_CROSS | P2E_PAD_RIGHT);
        CHECK(run.state(id).yaw < left);
    }
    {
        Run run(l);
        run.step(60, P2E_PAD_CROSS);
        run.step(20, P2E_PAD_CROSS, -0.5f); // half the stick, half the lock
        const float half = run.state(id).yaw;
        CHECK(half > 0.1f && half < 0.4f);
    }
    { // backwards the same lock turns the nose the other way
        Run run(l);
        run.step(60, P2E_PAD_SQUARE);
        run.step(20, P2E_PAD_SQUARE | P2E_PAD_LEFT);
        CHECK(run.state(id).yaw < -0.1f);
    }
    // At top speed less of the steering is left.
    float turned[2];
    for (int i = 0; i < 2; i++) {
        l.at(id).vehicle->steeringAtSpeed = i ? 0.25f : 1.0f;
        Run run(l);
        run.step(200, P2E_PAD_CROSS);
        run.step(30, P2E_PAD_CROSS | P2E_PAD_LEFT);
        turned[i] = run.state(id).yaw;
    }
    CHECK(turned[1] < turned[0] * 0.4f);
    // The handbrake lets the back go: the car keeps more of its old direction.
    float side[2];
    for (int i = 0; i < 2; i++) {
        Run run(l);
        run.step(100, P2E_PAD_CROSS);
        run.step(30, P2E_PAD_CROSS | P2E_PAD_LEFT | (i ? std::uint32_t(P2E_PAD_CIRCLE) : 0u));
        const P2eVehicleState& s = run.state(id);
        side[i] = std::fabs(s.velocity[0] * std::cos(s.yaw) - s.velocity[2] * std::sin(s.yaw));
    }
    CHECK(side[1] > side[0] * 2);
}

static void scripted(const fs::path& dir)
{
    Level l = level(dir);
    const p2e::Id id = l.add(car("Car", 0, 0));
    const p2e::Id pad = l.add(car("Other", 6, 0, 0, p2e::Driver::Pad));
    Run run(l);
    if (!run.ready) return;
    CHECK(!run.drive(pad, 1));
    CHECK(!run.drive(id, std::numeric_limits<float>::quiet_NaN()));
    CHECK(!run.drive(id, 1, std::numeric_limits<float>::infinity()));
    CHECK(!p2e_vehicle(&run.w, 0) && !p2e_vehicle_control(&run.w, 0, 0) && p2e_vehicle_speed(&run.w, 0) == 0);
    // A countdown: without control nothing moves it, pad or script.
    CHECK(p2e_vehicle_control(&run.w, run.index(id), 0) && p2e_vehicle_control(&run.w, run.index(pad), 0));
    CHECK(run.drive(id, 1));
    run.step(60, P2E_PAD_CROSS);
    CHECK(std::fabs(run.speed(id)) < 1e-4f && std::fabs(run.speed(pad)) < 1e-4f);
    CHECK(p2e_vehicle_control(&run.w, run.index(id), 1));
    run.step(60);
    CHECK(run.speed(id) > 11);
    CHECK(run.drive(id, 5, -3, 7)); // clamped
    CHECK(run.state(id).throttle == 1 && run.state(id).brake == 0 && run.state(id).steer == 1);
    // A disabled car stays as it is.
    p2e_despawn(&run.w, run.index(id));
    const float at = run.state(id).position[2];
    run.step(30);
    CHECK(run.state(id).position[2] == at);
    // Activated again, it is back on its start with a new race.
    p2e_activate(&run.w, run.index(id));
    CHECK(std::fabs(run.state(id).position[2]) < 0.01f && run.state(id).velocity[2] == 0 && run.state(id).throttle == 0);
    CHECK(run.state(id).control && run.state(id).race_steps == 0);
}

static void walls(const fs::path& dir)
{
    // The thinnest wall at the highest speed the cooker takes, with small and
    // large radii, head on and at a slant, as part of the level or as a box
    // that can move.
    for (const float radius : {0.1f, 0.9f, 3.0f}) {
        for (const float turn : {0.0f, 40.0f}) {
            for (const bool moving : {false, true}) {
                Level l = level(dir);
                p2e::Entity wall = box("Wall", 0, 5, -80, 150, 6, 0.001f);
                if (moving) wall.mover = p2e::Mover{{0, 0, 0}, 5, false};
                l.add(wall);
                const p2e::Id id = l.add(car("Car", 30, 0, turn));
                l.at(id).vehicle->topSpeed = 100;
                l.at(id).vehicle->acceleration = 200;
                l.at(id).vehicle->radius = radius;
                Run run(l);
                if (!run.ready) return;
                run.drive(id, 1);
                float closest = 1000;
                for (int i = 0; i < 240; i++) {
                    run.step();
                    closest = std::min(closest, run.state(id).position[2] + 80);
                }
                CHECK(closest > radius - 0.01f && closest < radius + 0.1f);
                const P2eVehicleState& s = run.state(id);
                CHECK(s.position[1] < radius + 0.1f && s.velocity[2] > -1); // not lifted, speed lost
                if (turn != 0) CHECK(s.position[0] < 0);                    // slid along it
            }
        }
    }
}

static void slopes(const fs::path& dir)
{
    // A ramp up from z = -10 to a 6.8 m ledge at z = -28.8.
    Level l = level(dir);
    p2e::Entity ramp = box("Ramp", 0, 2.95f, -19.57f, 5, 0.5f, 10);
    ramp.transform3d->rotation = {20, 0, 0};
    l.add(ramp);
    const p2e::Id id = l.add(car("Car", 0, 0));
    l.at(id).vehicle->topSpeed = 15;
    Run run(l);
    if (!run.ready) return;
    run.drive(id, 1);
    bool climbed = false, flew = false, landed = false;
    float highest = 0;
    for (int i = 0; i < 300; i++) {
        run.step();
        const P2eVehicleState& s = run.state(id);
        highest = std::max(highest, s.position[1]);
        if (s.position[2] < -16 && s.position[2] > -26) {
            CHECK(s.grounded);
            CHECK(std::fabs(s.up[2] - 0.342f) < 0.05f && std::fabs(s.up[1] - 0.94f) < 0.05f); // tilted with it
            climbed = true;
            // The body follows: its up axis, from the quaternion written.
            const float* q = run.w.entities[run.index(id)].rotation;
            CHECK(std::fabs(2 * (q[1] * q[2] + q[3] * q[0]) - s.up[2]) < 0.02f);
        }
        if (s.position[2] < -30 && !s.grounded) flew = true;
        if (flew && s.grounded) landed = true;
    }
    CHECK(climbed && flew && landed && highest > 6);
    const P2eVehicleState& s = run.state(id);
    CHECK(s.position[1] > 0.85f && s.position[1] < 1.0f && std::fabs(s.up[1] - 1) < 0.01f);
    CHECK(s.velocity[1] == 0);
}

static void contact(const fs::path& dir)
{
    Level l = level(dir);
    const p2e::Id a = l.add(car("A", 0, 10));
    const p2e::Id b = l.add(car("B", 0, -10, 180));
    {
        Run run(l);
        if (!run.ready) return;
        run.drive(a, 1);
        bool hit = false;
        for (int i = 0; i < 200; i++) {
            run.step();
            const float gap = run.state(a).position[2] - run.state(b).position[2];
            CHECK(gap > 1.79f); // never closer than both radii
            if (run.state(b).velocity[2] < -1) hit = true;
        }
        CHECK(hit); // the one at rest was given speed
        CHECK(run.state(b).position[2] < -12);
    }
    for (const p2e::Id id : {a, b}) {
        l.at(id).vehicle->topSpeed = 100;
        l.at(id).vehicle->acceleration = 200;
        l.at(id).vehicle->radius = 0.1f;
    }
    l.at(a).transform3d->position[2] = 40;
    l.at(b).transform3d->position[2] = -40;
    for (const float offset : {0.0f, 0.15f}) { // head on and a graze
        l.at(b).transform3d->position[0] = offset;
        Run run(l);
        run.drive(a, 1);
        run.drive(b, 1);
        float nearest = 100;
        for (int i = 0; i < 120; i++) {
            run.step();
            const P2eVehicleState &x = run.state(a), &y = run.state(b);
            const float dx = x.position[0] - y.position[0], dz = x.position[2] - y.position[2];
            nearest = std::min(nearest, std::sqrt(dx * dx + dz * dz));
            if (offset == 0) CHECK(dz > 0); // they did not pass through each other
        }
        CHECK(nearest > 0.19f && nearest < 0.25f);
    }
}

static void deterministic(const fs::path& dir)
{
    Level l = level(dir);
    std::vector<p2e::Id> cars;
    for (int i = 0; i < 8; i++) cars.push_back(l.add(car("Car", float(i % 3) * 2 - 2, float(i) * 2.5f, float(i % 2) * 6)));
    l.add(box("Wall", 0, 2, -30, 150, 2, 0.1f));
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    std::vector<P2eVehicleState> first;
    for (int pass = 0; pass < 2; pass++) {
        Run run(cooked);
        if (!run.ready) return;
        for (int i = 0; i < 400; i++) {
            for (std::size_t c = 0; c < cars.size(); c++)
                run.drive(cars[c], 1, 0, std::sin(float(i) / 40 + float(c)), i % 90 > 80);
            run.step();
        }
        for (std::size_t c = 0; c < cars.size(); c++) {
            const P2eVehicleState& s = run.state(cars[c]);
            CHECK(std::isfinite(s.position[0]) && std::isfinite(s.position[2]) && s.position[1] > -1);
            CHECK(s.position[2] > -30); // none through the wall, however they push
            if (pass == 0) first.push_back(s);
            else CHECK(std::memcmp(&s, &first[c], sizeof s) == 0);
        }
    }
}

// --- The track and the race ---------------------------------------------------

static p2e::Entity point(int number, float x, float z, bool checkpoint, float y = 0)
{
    p2e::Entity e = entity("Point " + std::to_string(number), x, y, z);
    e.trackPoint = p2e::TrackPoint{number, 6, checkpoint};
    return e;
}

// A rectangle driven clockwise: from the line at the origin along -z, then +x,
// +z and back. Checkpoints: the line, point 1 and point 3.
static Level circuit(const fs::path& dir, int laps = 2)
{
    Level l = level(dir);
    l.add(point(0, 0, 0, false)); // cooked as a checkpoint all the same
    l.add(point(1, 0, -40, true));
    l.add(point(2, 40, -40, false));
    l.add(point(3, 40, 40, true));
    l.add(point(4, 0, 40, false));
    l.scene.laps = laps;
    return l;
}

struct Seen {
    std::vector<std::pair<std::string, int>> events;
};
static Seen* gSeen;

static void record(P2eWorld*, P2eScript*, const P2eEvent* e)
{
    const char* name = e->name == P2E_EVENT_CHECKPOINT ? "checkpoint" : e->name == P2E_EVENT_LAP ? "lap"
                       : e->name == P2E_EVENT_FINISH   ? "finish"
                                                       : "other";
    gSeen->events.push_back({name, e->value});
}

// Puts a car just short of (x, z), moving along (dx, dz) fast enough to pass it
// in one step, and takes that step.
static void pass(Run& run, p2e::Id id, float x, float z, float dx, float dz, float speed = 60)
{
    P2eVehicleState& s = run.w.vehicles->state[index_of(run, id)];
    const float length = std::sqrt(dx * dx + dz * dz);
    s.position[0] = x - dx / length * 0.3f;
    s.position[1] = 0.92f;
    s.position[2] = z - dz / length * 0.3f;
    s.velocity[0] = dx / length * speed;
    s.velocity[1] = 0;
    s.velocity[2] = dz / length * speed;
    s.yaw = std::atan2(-dx, -dz);
    s.up[0] = s.up[2] = 0;
    s.up[1] = 1;
    s.grounded = 1;
    run.step();
    s.velocity[0] = s.velocity[2] = 0;
    run.step(); // the events of that step arrive
}

// The gates of the circuit, forwards.
static void line(Run& run, p2e::Id id) { pass(run, id, 0, 0, 0, -1); }
static void first(Run& run, p2e::Id id) { pass(run, id, 0, -40, 0.707f, -0.707f); }
static void second(Run& run, p2e::Id id) { pass(run, id, 40, 40, -0.447f, 0.894f); }

static void trackCooking(const fs::path& dir)
{
    Level l = circuit(dir, 7);
    const p2e::Id id = l.add(car("Car", 0, 3, 0, p2e::Driver::Computer));
    // Written in any order, cooked by number.
    std::swap(l.scene.entities[1], l.scene.entities[4]);
    {
        Run run(l);
        if (!run.ready) return;
        CHECK(run.pak.header->required_modules & P2E_MODULE_VEHICLES);
        CHECK(sceneOf(run)->laps == 7 && sceneOf(run)->section[P2E_SEC_TRACK_POINT].count == 5);
        const P2eTrackPoint* t = records<P2eTrackPoint>(run, P2E_SEC_TRACK_POINT);
        const float x[] = {0, 0, 40, 40, 0}, z[] = {0, -40, -40, 40, 40};
        for (int i = 0; i < 5; i++) {
            CHECK(run.w.entities[t[i].entity].position[0] == x[i] && run.w.entities[t[i].entity].position[2] == z[i]);
            CHECK(t[i].half_width == 6 && t[i].flags == (i == 0 || i == 1 || i == 3 ? P2E_TRACK_CHECKPOINT : 0u));
        }
        CHECK(p2e_race_laps(&run.w) == 7 && p2e_race_checkpoints(&run.w) == 3);
        CHECK(run.state(id).checkpoint == 1 && run.state(id).lap == 0);
    }
    // A track that is not finished is left out, and blocks a build.
    const auto blocked = [&](const std::function<void(Level&)>& change, const char* because) {
        Level broken = circuit(dir);
        change(broken);
        const p2e::CookResult cooked = p2e::cook(broken.project, broken.scene);
        const bool said = cooked.blockers.size() == 1 && cooked.blockers[0].find(because) != std::string::npos;
        if (!said) std::printf("track blocker: wanted '%s'\n", because);
        CHECK(said);
        auto data = aligned(cooked.pak);
        P2ePak pak{};
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    };
    const auto pointOf = [](Level& level, int number) -> p2e::TrackPoint& {
        for (auto& e : level.scene.entities)
            if (e.trackPoint && e.trackPoint->number == number) return *e.trackPoint;
        throw std::runtime_error("no point");
    };
    blocked([&](Level& b) { pointOf(b, 2).number = 7; }, "no point number 2");
    blocked([&](Level& b) { pointOf(b, 2).number = 1; }, "two points have the number 1");
    blocked([&](Level& b) { pointOf(b, 0).number = -1; }, "no point number 0");
    blocked([&](Level& b) { pointOf(b, 1).checkpoint = pointOf(b, 3).checkpoint = false; }, "needs a checkpoint");
    blocked([&](Level& b) { b.scene.entities.resize(3); }, "at least 3 points");
    blocked([&](Level& b) {
        for (int i = 5; i < 129; i++) b.add(point(i, float(i), 60, false));
    }, "at most 128 track points");
    blocked([&](Level& b) {
        for (int i = 5; i < 36; i++) b.add(point(i, float(i), 60, true));
    }, "at most 32 checkpoints");
    { // the most of each cooks
        Level most = circuit(dir);
        for (int i = 5; i < 128; i++) most.add(point(i, float(i % 60), 60 + float(i / 60), i < 34));
        Run run(most);
        if (run.ready) CHECK(p2e_race_checkpoints(&run.w) == 32);
    }
    for (const int laps : {0, 100}) {
        Level broken = circuit(dir, laps);
        CHECK(refusal(broken).find("number of laps") != std::string::npos);
    }
    Level wide = circuit(dir);
    pointOf(wide, 2).halfWidth = 201;
    CHECK(refusal(wide).find("half width") != std::string::npos);
    Level none = level(dir);
    none.add(car("Car", 0, 0, 0, p2e::Driver::Computer));
    CHECK(p2e::cook(none.project, none.scene).warnings.size() == 1);
}

static void trackLoader(const fs::path& dir)
{
    Level l = circuit(dir);
    l.add(car("Car", 0, 3));
    for (int i = 0; i < 40; i++) l.add(entity("Filler", float(i), 0, 140));
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    CHECK(damaged(cooked, [](std::uint8_t*, P2eSceneHeader*, P2ePakHeader*) {}) == P2E_OK);
    const auto field = [&](int record, const std::function<void(P2eTrackPoint&)>& change, int line) {
        loaderField<P2eTrackPoint>(cooked, P2E_SEC_TRACK_POINT, record, change, P2E_ERR_FORMAT, line);
    };
    field(2, [](P2eTrackPoint& p) { p.entity = 1000; }, __LINE__);
    field(2, [](P2eTrackPoint& p) { p.entity = 1; }, __LINE__); // point 0's entity again
    field(2, [](P2eTrackPoint& p) { p.half_width = 0; }, __LINE__);
    field(2, [](P2eTrackPoint& p) { p.half_width = std::numeric_limits<float>::infinity(); }, __LINE__);
    field(2, [](P2eTrackPoint& p) { p.flags = 2; }, __LINE__);
    field(0, [](P2eTrackPoint& p) { p.flags = 0; }, __LINE__);
    const auto whole = [&](const std::function<void(std::uint8_t*, P2eSceneHeader*)>& change) {
        return damaged(cooked, [&](std::uint8_t* blob, P2eSceneHeader* s, P2ePakHeader*) { change(blob, s); });
    };
    CHECK(whole([](std::uint8_t*, P2eSceneHeader* s) { s->laps = 0; }) == P2E_ERR_FORMAT);
    CHECK(whole([](std::uint8_t*, P2eSceneHeader* s) { s->laps = 100; }) == P2E_ERR_FORMAT);
    CHECK(whole([](std::uint8_t*, P2eSceneHeader* s) { s->section[P2E_SEC_TRACK_POINT].count = 2; }) == P2E_ERR_FORMAT);
    CHECK(whole([](std::uint8_t* blob, P2eSceneHeader* s) { // the line is the only checkpoint
              auto* t = reinterpret_cast<P2eTrackPoint*>(blob + s->section[P2E_SEC_TRACK_POINT].offset);
              for (int i = 1; i < 5; i++) t[i].flags = 0;
          }) == P2E_ERR_FORMAT);
    CHECK(whole([](std::uint8_t*, P2eSceneHeader* s) {
              s->section[P2E_SEC_TRACK_POINT].offset = 0x7ffffff0u;
          }) == P2E_ERR_FORMAT);
    fuzz(cooked.pak, 3000);
}

static void order(const fs::path& dir)
{
    Level l = circuit(dir);
    const p2e::Id id = l.add(car("Car", 0, 3));
    l.at(id).script = p2e::Script{"watch"};
    const P2eBehaviour watch[] = {{"watch", nullptr, nullptr, nullptr, record, nullptr, 0}};
    Run run(l);
    if (!run.ready) return;
    CHECK(p2e_world_bind(&run.w, watch, 1, &run.game) == 0);
    Seen seen;
    gSeen = &seen;
    const auto events = [&](std::vector<std::pair<std::string, int>> wanted) {
        CHECK(seen.events == wanted);
        seen.events.clear();
    };
    line(run, id); // crossing the line at the start counts nothing
    CHECK(run.state(id).lap == 0 && run.state(id).checkpoint == 1);
    events({});
    // A shortcut: the second checkpoint without the first.
    second(run, id);
    line(run, id);
    CHECK(run.state(id).lap == 0 && run.state(id).checkpoint == 1);
    events({});
    first(run, id);
    CHECK(run.state(id).checkpoint == 2);
    events({{"checkpoint", 1}});
    line(run, id); // the line with one checkpoint still to cross
    CHECK(run.state(id).lap == 0);
    events({});
    // Backwards through a gate counts nothing, and neither does outside it or
    // far above it.
    pass(run, id, 40, 40, 0.447f, -0.894f);
    pass(run, id, 47, 40, -0.447f, 0.894f);
    CHECK(run.state(id).checkpoint == 2);
    {
        P2eVehicleState& s = run.w.vehicles->state[0];
        s.position[0] = 40.2f;
        s.position[1] = 9;
        s.position[2] = 39.7f;
        s.velocity[0] = -27;
        s.velocity[2] = 54;
        s.grounded = 0;
        run.step();
        CHECK(s.checkpoint == 2);
    }
    second(run, id);
    CHECK(run.state(id).checkpoint == 0);
    events({{"checkpoint", 2}});
    const std::uint32_t before = run.state(id).lap_steps;
    line(run, id);
    const std::uint32_t lap1 = run.state(id).last_lap_steps;
    CHECK(run.state(id).lap == 1 && run.state(id).checkpoint == 1 && lap1 == before + 1);
    CHECK(run.state(id).best_lap_steps == lap1 && run.state(id).finish_steps == 0 && run.state(id).lap_steps == 1);
    events({{"checkpoint", 0}, {"lap", 1}});
    first(run, id);
    second(run, id);
    line(run, id);
    const P2eVehicleState& s = run.state(id);
    CHECK(s.lap == 2 && s.finish_steps > lap1 && s.finish_steps == s.race_steps && s.place == 1);
    CHECK(s.best_lap_steps == s.last_lap_steps && s.last_lap_steps < lap1);
    events({{"checkpoint", 1}, {"checkpoint", 2}, {"checkpoint", 0}, {"lap", 2}, {"finish", 1}});
    // Nothing counts after the finish, and the clock stands.
    const std::uint32_t finished = s.finish_steps;
    first(run, id);
    second(run, id);
    line(run, id);
    CHECK(s.lap == 2 && s.finish_steps == finished && s.race_steps == finished);
    events({});
}

static void quickGates(const fs::path& dir)
{
    // Two checkpoints a metre apart, passed in one step at top speed.
    Level l = level(dir);
    l.add(point(0, 0, 0, true));
    l.add(point(1, 0, -40, true));
    l.add(point(2, 0, -40.8f, true));
    l.add(point(3, 30, -40.8f, false));
    const p2e::Id id = l.add(car("Car", 0, 3));
    l.at(id).vehicle->topSpeed = 100;
    Run run(l);
    if (!run.ready) return;
    pass(run, id, 0, -40, 0, -1, 100);
    CHECK(run.state(id).checkpoint == 0); // both
}

static void clockAndDirection(const fs::path& dir)
{
    Level l = circuit(dir);
    const p2e::Id id = l.add(car("Car", 0, -10));
    Run run(l);
    if (!run.ready) return;
    CHECK(p2e_vehicle_control(&run.w, run.index(id), 0));
    run.step(100);
    CHECK(run.state(id).race_steps == 0 && run.state(id).lap_steps == 0);
    p2e_vehicle_control(&run.w, run.index(id), 1);
    run.step(10);
    p2e_vehicle_control(&run.w, run.index(id), 0); // control taken again: the clock goes on
    run.step(10);
    CHECK(run.state(id).race_steps == 20 && run.state(id).lap_steps == 20);
    p2e_vehicle_control(&run.w, run.index(id), 1);
    // Along the track, then turned round: wrong way after half a second.
    run.drive(id, 1);
    run.step(90);
    CHECK(!run.state(id).wrong_way);
    P2eVehicleState& s = run.w.vehicles->state[0];
    s.yaw = kPi;
    s.velocity[2] = 10;
    run.step(29);
    CHECK(!s.wrong_way);
    run.step(2);
    CHECK(s.wrong_way);
    s.yaw = 0;
    s.velocity[2] = -10;
    run.step();
    CHECK(!s.wrong_way);
}

static void places(const fs::path& dir)
{
    Level l = circuit(dir, 1);
    const p2e::Id a = l.add(car("A", -3, 5));
    const p2e::Id b = l.add(car("B", 3, 10));
    Run run(l);
    if (!run.ready) return;
    run.step();
    CHECK(run.state(a).place == 1 && run.state(b).place == 2); // nearer the line
    pass(run, b, 3, -20, 0, -1);
    CHECK(run.state(b).place == 1 && run.state(a).place == 2);
    first(run, a);
    CHECK(run.state(a).place == 1); // further on
    second(run, a);
    line(run, a);
    CHECK(run.state(a).finish_steps && run.state(a).place == 1 && run.state(b).place == 2);
    first(run, b);
    second(run, b);
    line(run, b);
    CHECK(run.state(b).finish_steps > run.state(a).finish_steps && run.state(b).place == 2);
}

static void fallen(const fs::path& dir)
{
    // A floor that ends, with a track across the gap's near side.
    Level l = circuit(dir);
    l.scene.entities.erase(l.scene.entities.begin()); // the big floor
    l.add(box("Road", 0, -0.5f, 0, 8, 0.5f, 50));
    const p2e::Id id = l.add(car("Car", 0, -10));
    Run run(l);
    if (!run.ready) return;
    run.drive(id, 0);
    run.step(5);
    P2eVehicleState& s = run.w.vehicles->state[0];
    s.position[0] = 30;
    s.grounded = 0;
    int i = 0;
    while (i++ < 600 && s.position[1] < 0.5f + 100 && std::fabs(s.position[0] - 30) < 1) run.step();
    CHECK(i < 600);
    CHECK(std::fabs(s.position[0]) < 0.01f && std::fabs(s.position[2] - 1) < 0.01f); // back, just before point 0
    CHECK(s.grounded && s.velocity[1] == 0 && std::fabs(s.yaw) < 1e-4f && std::fabs(s.position[1] - 0.92f) < 0.01f);
    // Without a track it is put where it started.
    Level bare = level(dir);
    bare.scene.entities.clear();
    bare.add(box("Road", 0, -0.5f, 0, 8, 0.5f, 50));
    const p2e::Id lone = bare.add(car("Car", 1, 2));
    Run other(bare);
    if (!other.ready) return;
    other.w.vehicles->state[0].position[0] = 30;
    other.w.vehicles->state[0].grounded = 0;
    other.step(400);
    CHECK(std::fabs(other.state(lone).position[0] - 1) < 0.01f && std::fabs(other.state(lone).position[2] - 2) < 0.01f);
}

// --- The chase camera ---------------------------------------------------------

static p2e::Entity chaser(p2e::Id target, float x = 0, float y = 1, float z = 0)
{
    p2e::Entity e = entity("Camera", x, y, z);
    e.camera = p2e::Camera{60, 0.1f, 200};
    e.chaseCamera = p2e::ChaseCamera{target, 6, 2.5f, 6};
    return e;
}

static std::array<float, 3> place(const Run& run, p2e::Id id)
{
    const float* m = run.w.matrices[run.index(id)].m;
    return {m[12], m[13], m[14]};
}

static void chaseCooking(const fs::path& dir)
{
    Level l = level(dir);
    const p2e::Id id = l.add(car("Car", 0, 0));
    const p2e::Id camera = l.add(chaser(id));
    l.at(camera).chaseCamera = p2e::ChaseCamera{id, 8, 3, 4};
    Run run(l);
    if (!run.ready) return;
    CHECK(run.pak.header->required_modules & P2E_MODULE_VEHICLES);
    CHECK(sceneOf(run)->section[P2E_SEC_CHASE_CAMERA].count == 1);
    const P2eChaseCamera& r = records<P2eChaseCamera>(run, P2E_SEC_CHASE_CAMERA)[0];
    CHECK(r.entity == run.index(camera) && r.target == run.index(id));
    CHECK(r.distance == 8 && r.height == 3 && r.stiffness == 4);

    const auto refused = [&](const std::function<void(Level&, p2e::Entity&)>& change, const char* because) {
        Level broken = level(dir);
        const p2e::Id car1 = broken.add(car("Car", 0, 0));
        const p2e::Id eye = broken.add(chaser(car1));
        change(broken, broken.at(eye));
        const std::string said = refusal(broken);
        if (said.find(because) == std::string::npos) std::printf("wanted '%s', got '%s'\n", because, said.c_str());
        CHECK(said.find(because) != std::string::npos);
    };
    refused([](Level&, p2e::Entity& e) { e.camera.reset(); }, "needs a Camera");
    refused([](Level&, p2e::Entity& e) { e.chaseCamera->target = 0; }, "what the chase camera follows");
    refused([](Level&, p2e::Entity& e) { e.chaseCamera->target = e.id; }, "follow itself");
    refused([](Level&, p2e::Entity& e) { e.spin = p2e::Spin{{0, 1, 0}}; }, "cannot have a parent");
    refused([](Level&, p2e::Entity& e) { e.chaseCamera->distance = 0.2f; }, "chase distance");
    refused([](Level&, p2e::Entity& e) { e.chaseCamera->height = 51; }, "chase height");
    refused([](Level&, p2e::Entity& e) { e.chaseCamera->stiffness = 0; }, "chase stiffness");
    refused([](Level& b, p2e::Entity& e) {
        const p2e::Id target = e.chaseCamera->target;
        for (int i = 0; i < 8; i++) b.add(chaser(target));
    }, "at most 8 chase cameras");

    Level loaded = level(dir);
    const p2e::Id car1 = loaded.add(car("Car", 0, 0));
    loaded.add(chaser(car1));
    loaded.add(chaser(car1));
    loaded.add(entity("Plain", 0, 0, 5));
    const p2e::CookResult cooked = p2e::cook(loaded.project, loaded.scene);
    const auto field = [&](const std::function<void(P2eChaseCamera&)>& change, int line) {
        loaderField<P2eChaseCamera>(cooked, P2E_SEC_CHASE_CAMERA, 1, change, P2E_ERR_FORMAT, line);
    };
    field([](P2eChaseCamera& c) { c.entity = 1000; }, __LINE__);
    field([](P2eChaseCamera& c) { c.entity = 2; }, __LINE__); // the same camera twice
    field([](P2eChaseCamera& c) { c.entity = 4; }, __LINE__); // not a camera
    field([](P2eChaseCamera& c) { c.target = 1000; }, __LINE__);
    field([](P2eChaseCamera& c) { c.target = c.entity; }, __LINE__);
    field([](P2eChaseCamera& c) { c.distance = 0; }, __LINE__);
    field([](P2eChaseCamera& c) { c.height = 1000; }, __LINE__);
    field([](P2eChaseCamera& c) { c.stiffness = -1; }, __LINE__);
    fuzz(cooked.pak, 2000);
}

static void chasing(const fs::path& dir)
{
    Level l = level(dir);
    const p2e::Id id = l.add(car("Car", 0, 0));
    const p2e::Id camera = l.add(chaser(id, 30, 30, 30));
    {
        Run run(l);
        if (!run.ready) return;
        // Behind and above from the first step, looking at the car.
        std::array<float, 3> at = place(run, camera);
        CHECK(std::fabs(at[0]) < 0.01f && std::fabs(at[2] - 6) < 0.01f && std::fabs(at[1] - 3) < 0.05f);
        const float* m = run.w.matrices[run.index(camera)].m;
        CHECK(std::fabs(m[8]) < 1e-4f && m[10] > 0.9f && m[9] > 0.2f && std::fabs(m[1]) < 1e-4f);
        // It catches up as stiffly as set, so a fast car draws away from it.
        run.drive(id, 1);
        run.step(150);
        const float behind = place(run, camera)[2] - run.state(id).position[2];
        const float steady = 6 + run.speed(id) * (1.0f / 6 - kStep);
        CHECK(std::fabs(behind - steady) < 0.3f);
        // Turned round, the camera comes round behind it.
        run.drive(id, 0, 1);
        run.step(60);
        run.drive(id, 0);
        run.w.vehicles->state[0].velocity[0] = run.w.vehicles->state[0].velocity[2] = 0;
        run.w.vehicles->state[0].yaw = kPi / 2; // now facing -x
        run.step(200);
        at = place(run, camera);
        CHECK(std::fabs(at[0] - run.state(id).position[0] - 6) < 0.05f && std::fabs(at[2] - run.state(id).position[2]) < 0.05f);
        // The editor's still views: back where it was authored, and behind again.
        p2e_chase_show(&run.w, 0);
        CHECK(place(run, camera)[0] == 30 && place(run, camera)[1] == 30);
        p2e_chase_show(&run.w, 1);
        CHECK(std::fabs(place(run, camera)[0] - run.state(id).position[0] - 6) < 0.01f);
    }
    // A wall behind the car: the camera stays on the car's side of it.
    l.add(box("Wall", 0, 3, 3, 20, 3, 0.05f));
    {
        Run run(l);
        const float z = place(run, camera)[2];
        CHECK(z > 1 && z < 2.75f);
        run.drive(id, 1);
        for (int i = 0; i < 200; i++) {
            run.step();
            CHECK(place(run, camera)[2] < 2.75f || run.state(id).position[2] < -1);
        }
        CHECK(place(run, camera)[2] < 2.75f); // and never through it on the way out
    }
    // Driving past walls: the line from the car to the camera stays clear.
    Level maze = level(dir);
    const p2e::Id runner = maze.add(car("Car", 0, 0));
    const p2e::Id eye = maze.add(chaser(runner));
    for (int i = 0; i < 6; i++)
        maze.add(box("Pillar", float(i % 2) * 8 - 4, 3, -float(i) * 6 - 6, 2, 3, 0.2f));
    Run run(maze);
    if (!run.ready) return;
    for (int i = 0; i < 400; i++) {
        run.drive(runner, i < 300 ? 0.6f : 0.0f, 0, std::sin(float(i) / 25));
        run.step();
        const std::array<float, 3> at = place(run, eye), target = place(run, runner);
        const float from[3] = {target[0], target[1] + 1.0f, target[2]};
        const float ray[3] = {at[0] - from[0], at[1] - from[1], at[2] - from[2]};
        const float reach = std::sqrt(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
        const P2eQueryFilter any = {P2E_QUERY_ALL, -1};
        P2eQueryHit hit;
        CHECK(p2e_query_ray(&run.w, from, ray, reach, any, &hit) != P2E_QUERY_HIT);
    }
    // What it follows may be a moving box itself.
    Level lift = level(dir);
    p2e::Entity platform = box("Lift", 0, 2, 0, 3, 1, 3);
    platform.mover = p2e::Mover{{0, 2, 0}, 4, false};
    const p2e::Id followed = lift.add(platform);
    const p2e::Id watcher = lift.add(chaser(followed));
    Run other(lift);
    if (!other.ready) return;
    other.step(30);
    CHECK(place(other, watcher)[2] > 5.5f);
}

// --- The computer driver ------------------------------------------------------

struct Result {
    std::vector<std::uint32_t> laps, finish, best, place;
    int steps = 0, putBack = 0;
};

// Runs until every car has finished, or `limit` steps.
static Result race(Run& run, const std::vector<p2e::Id>& cars, int limit)
{
    Result r;
    std::vector<std::array<float, 3>> last;
    for (const p2e::Id id : cars) {
        const float* p = run.state(id).position;
        last.push_back({p[0], p[1], p[2]});
    }
    for (bool done = false; !done && r.steps < limit; r.steps++) {
        run.step();
        done = true;
        for (std::size_t c = 0; c < cars.size(); c++) {
            const P2eVehicleState& s = run.state(cars[c]);
            done = done && s.finish_steps;
            // A car moves 1.7 m a step at the most; more is being put back.
            if (std::fabs(s.position[0] - last[c][0]) + std::fabs(s.position[2] - last[c][2]) > 5) r.putBack++;
            last[c] = {s.position[0], s.position[1], s.position[2]};
        }
    }
    for (const p2e::Id id : cars) {
        const P2eVehicleState& s = run.state(id);
        r.laps.push_back(s.lap);
        r.finish.push_back(s.finish_steps);
        r.best.push_back(s.best_lap_steps);
        r.place.push_back(s.place);
    }
    return r;
}

static std::vector<p2e::Id> grid(Level& l, int count)
{
    std::vector<p2e::Id> cars;
    for (int i = 0; i < count; i++) {
        cars.push_back(l.add(car("Car", float(i % 2) * 5 - 2.5f, 4 + float(i / 2) * 3, 0, p2e::Driver::Computer)));
        l.at(cars.back()).vehicle->skill = 0.95f - float(i) * 0.05f;
    }
    return cars;
}

static void driver(const fs::path& dir)
{
    Level l = circuit(dir, 3);
    const std::vector<p2e::Id> cars = grid(l, 8);
    const p2e::CookResult cooked = p2e::cook(l.project, l.scene);
    Run run(cooked);
    if (!run.ready) return;
    const Result first = race(run, cars, 60 * 200);
    for (std::size_t c = 0; c < cars.size(); c++) {
        CHECK(first.laps[c] == 3 && first.finish[c] > 0 && first.best[c] > 0);
        // A lap of 240 m: between its top speed and a crawl.
        CHECK(first.best[c] > 8 * 60 && first.best[c] < 30 * 60);
    }
    CHECK(first.putBack == 0);
    // The same race again.
    Run again(cooked);
    const Result second = race(again, cars, 60 * 200);
    CHECK(second.steps == first.steps && second.finish == first.finish && second.best == first.best &&
          second.place == first.place);
    // A slower driver takes longer.
    Level one = circuit(dir, 1);
    const std::vector<p2e::Id> solo = grid(one, 1);
    std::uint32_t times[2];
    for (int i = 0; i < 2; i++) {
        one.at(solo[0]).vehicle->skill = i ? 0.5f : 1.0f;
        Run timed(one);
        times[i] = race(timed, solo, 60 * 100).finish[0];
        CHECK(times[i] > 0);
    }
    CHECK(times[1] > times[0] * 5 / 4);
}

static void driverRecovers(const fs::path& dir)
{
    // Nose first against a wall beside the road: it backs off, turns and goes.
    Level l = circuit(dir, 1);
    l.add(box("Side", -5, 1, 4, 0.5f, 1, 6));
    const p2e::Id id = l.add(car("Car", -3.55f, 4, 90, p2e::Driver::Computer));
    Run run(l);
    if (!run.ready) return;
    bool reversed = false;
    for (int i = 0; i < 300; i++) {
        run.step();
        if (run.speed(id) < -1) reversed = true;
    }
    CHECK(reversed);
    const Result r = race(run, {id}, 60 * 100);
    CHECK(r.laps[0] == 1 && r.putBack == 0);
    // Walled in on the road: it cannot pass, and is put back again and again.
    Level shut = circuit(dir, 1);
    shut.add(box("Wall", 0, 2, -20, 12, 2, 0.5f));
    const p2e::Id stuck = shut.add(car("Car", 0, 4, 0, p2e::Driver::Computer));
    Run other(shut);
    if (!other.ready) return;
    bool backed = false;
    int back = 0;
    float z = 4;
    for (int i = 0; i < 60 * 20; i++) {
        other.step();
        const P2eVehicleState& s = other.state(stuck);
        if (other.speed(stuck) < -1) backed = true;
        if (s.position[2] - z > 5) back++;
        z = s.position[2];
        CHECK(s.position[2] > -19.5f);
    }
    CHECK(backed && back >= 2);
    // One turned the wrong way past a checkpoint comes back for it.
    Level gone = circuit(dir, 1);
    const p2e::Id lost = gone.add(car("Car", 9, -52, -90, p2e::Driver::Computer));
    Run third(gone);
    if (!third.ready) return;
    const Result found = race(third, {lost}, 60 * 100);
    CHECK(found.laps[0] == 1);
    // Without control it waits; without a track it stands.
    Level waits = circuit(dir, 1);
    const p2e::Id waiting = waits.add(car("Car", 0, 4, 0, p2e::Driver::Computer));
    Run fourth(waits);
    if (!fourth.ready) return;
    p2e_vehicle_control(&fourth.w, fourth.index(waiting), 0);
    fourth.step(600);
    CHECK(std::fabs(fourth.state(waiting).position[2] - 4) < 0.01f);
    Level bare = level(dir);
    const p2e::Id lone = bare.add(car("Car", 0, 4, 0, p2e::Driver::Computer));
    Run fifth(bare);
    if (!fifth.ready) return;
    fifth.step(120);
    CHECK(std::fabs(fifth.state(lone).position[2] - 4) < 0.01f);
}

static void unevenTracks(const fs::path& dir)
{
    // With no reverse gear, holding the brake at rest keeps a car where it is.
    Level still = level(dir);
    const p2e::Id parked = still.add(car("Car", 0, 0));
    still.at(parked).vehicle->reverseSpeed = 0;
    Run held(still);
    if (!held.ready) return;
    held.drive(parked, 0, 1);
    held.step(600);
    CHECK(std::fabs(held.state(parked).position[2]) < 0.001f && held.speed(parked) == 0);

    // Checkpoints close together: what is left of the lap is one long stretch,
    // and a driver on it has not gone past the line.
    Level close = level(dir);
    close.add(point(0, 0, 0, true));
    close.add(point(1, 0, -12, true));
    close.add(point(2, 0, -40, false));
    close.add(point(3, 40, -40, false));
    close.add(point(4, 40, 40, false));
    close.add(point(5, 0, 40, false));
    close.scene.laps = 2;
    const p2e::Id uneven = close.add(car("Car", 0, 4, 0, p2e::Driver::Computer));
    Run lopsided(close);
    if (!lopsided.ready) return;
    const Result laps = race(lopsided, {uneven}, 60 * 120);
    CHECK(laps.laps[0] == 2 && laps.putBack == 0);
    // Slowly through the checkpoint, with the line 228 m ahead: it goes on.
    Run slow(close);
    if (!slow.ready) return;
    pass(slow, uneven, 0, -12, 0, -1, 30);
    CHECK(slow.state(uneven).checkpoint == 0);
    slow.step(120);
    CHECK(slow.state(uneven).position[2] < -16 && std::fabs(slow.state(uneven).yaw) < 0.5f);

    // Put back is never further on: a wall nearer the next point than the last.
    Level walled = circuit(dir, 1);
    walled.add(box("Wall", 0, 2, -30, 12, 2, 0.5f));
    const p2e::Id held_back = walled.add(car("Car", 0, 4, 0, p2e::Driver::Computer));
    Run against(walled);
    if (!against.ready) return;
    float nearest = 0;
    for (int i = 0; i < 60 * 30; i++) {
        against.step();
        nearest = std::min(nearest, against.state(held_back).position[2]);
    }
    CHECK(nearest < -25 && nearest > -29.5f);

    // A long straight with no points along it, and the way back 16 m beside it:
    // a car on the straight stays on its own part of the track.
    Level long_legs = level(dir);
    long_legs.add(point(0, 0, 0, true));
    long_legs.add(point(1, 0, -100, true));
    long_legs.add(point(2, 16, -100, false));
    long_legs.add(point(3, 16, -50, true));
    long_legs.add(point(4, 16, 12, false));
    long_legs.add(point(5, 0, 12, false));
    long_legs.scene.laps = 1;
    const p2e::Id straight = long_legs.add(car("Car", 0, 4, 0, p2e::Driver::Computer));
    Run beside(long_legs);
    if (!beside.ready) return;
    bool strayed = false;
    for (int i = 0; i < 60 * 60 && beside.state(straight).checkpoint == 1; i++) {
        beside.step();
        strayed = strayed || beside.state(straight).point > 1;
    }
    CHECK(!strayed && beside.state(straight).checkpoint == 2);
    const Result round = race(beside, {straight}, 60 * 120);
    CHECK(round.laps[0] == 1 && round.putBack == 0);
}

} // namespace vehicles

void vehicleTests(const fs::path& dir)
{
    vehicles::cooking(dir);
    vehicles::refusals(dir);
    vehicles::loader(dir);
    vehicles::pedals(dir);
    vehicles::steering(dir);
    vehicles::scripted(dir);
    vehicles::walls(dir);
    vehicles::slopes(dir);
    vehicles::contact(dir);
    vehicles::deterministic(dir);
    vehicles::trackCooking(dir);
    vehicles::trackLoader(dir);
    vehicles::order(dir);
    vehicles::quickGates(dir);
    vehicles::clockAndDirection(dir);
    vehicles::places(dir);
    vehicles::fallen(dir);
    vehicles::chaseCooking(dir);
    vehicles::chasing(dir);
    vehicles::driver(dir);
    vehicles::driverRecovers(dir);
    vehicles::unevenTracks(dir);
}
