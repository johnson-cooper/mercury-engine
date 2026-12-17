// Arcade vehicles and tracks (contract C22): what the cooker writes and
// refuses, what the loader refuses, and the driving, race and camera rules.
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "areas.hpp"
#include "harness.hpp"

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
        if (ready) CHECK(p2e_world_bind(&w, nullptr, 0, &game) == 0);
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
}
