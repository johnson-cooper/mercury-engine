// Creates the racing template, cooks it and plays it from the pad (replay.h),
// with saves kept in memory: from the start menu to the results, the same way
// twice; the best lap saved and read back by a fresh start of the game; a
// careless driver losing; restarting, leaving, a changed circuit, and the
// circuits the generator refuses.
//   p2e_racing_tests <folder> <expected.txt> [--calibrate steering skill skill skill]
#include "cook.hpp"
#include "replay.h"
#include "p2e/save.h"

#include <cstring>
#include <exception>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

struct alignas(P2E_ALIGN) Block { unsigned char bytes[P2E_ALIGN]; };

// The platform, reduced to what the game asks of one.
struct Console {
    std::map<std::string, std::string>* card;
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eGame game{};
    P2eWorld world{};
    P2eStorage storage{};
    std::uint32_t dropped = 0, scenes = 0;
    int saves = 0;

    explicit Console(std::map<std::string, std::string>& card_) : card(&card_)
    {
        storage.ctx = this;
        storage.read = [](void* ctx, const char* name, void* out, int capacity) -> int {
            const auto& files = *static_cast<Console*>(ctx)->card;
            const auto it = files.find(name);
            if (it == files.end()) return 0;
            const int n = static_cast<int>(it->second.size()) < capacity ? static_cast<int>(it->second.size()) : capacity;
            std::memcpy(out, it->second.data(), static_cast<std::size_t>(n));
            return n;
        };
        storage.write = [](void* ctx, const char* name, const void* in, int size) -> int {
            auto* console = static_cast<Console*>(ctx);
            (*console->card)[name].assign(static_cast<const char*>(in), static_cast<std::size_t>(size));
            console->saves++;
            return 0;
        };
    }
    bool enter(std::uint32_t scene)
    {
        scenes++;
        return p2e_world_init(&world, &pak, scene, arena.data(), arena.size() * sizeof(Block)) == P2E_OK &&
               p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game) == 0;
    }
    bool boot(const std::vector<std::uint8_t>& cooked)
    {
        data.assign((cooked.size() + P2E_ALIGN - 1) / P2E_ALIGN, {});
        std::memcpy(data.data(), cooked.data(), cooked.size());
        game = {};
        if (p2e_pak_open(&pak, data.data(), cooked.size()) != P2E_OK) return false;
        arena.assign((p2e_pak_world_memory(&pak) + P2E_ALIGN - 1) / P2E_ALIGN, {});
        return enter(pak.header->startup_scene);
    }
    bool step(const P2eInput& input)
    {
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        p2e_save_service(&world, &storage);
        world.sound_count = 0;
        dropped += world.dropped_events;
        world.dropped_events = 0;
        return world.next_scene == P2E_NONE || enter(world.next_scene);
    }
    bool run(int steps, std::uint32_t buttons = 0)
    {
        for (int i = 0; i < steps; i++)
            if (!step({i == 0 ? buttons : 0u, 0, 0, 0, 0})) return false;
        return true;
    }
    bool shown(const char* tag) const
    {
        const auto e = p2e_find(&world, p2e_hash(tag), P2E_NONE);
        return e != P2E_NONE && p2e_enabled(&world, e);
    }
    int var(std::uint32_t v) const { return p2e_var(&world, v); }
    const P2eVehicleState* car(int n) const
    {
        const char tag[5] = {'c', 'a', 'r', static_cast<char>('0' + n), 0};
        return p2e_vehicle(&world, p2e_find(&world, p2e_hash(tag), P2E_NONE));
    }
};

int fail(const char* what)
{
    std::printf("FAIL %s\n", what);
    return 1;
}

// Plays one race from the menu the console is in until everyone has finished.
bool race(Console& console, RacingReplay& replay, int style)
{
    racing_replay_init(&replay, style);
    while (!replay.done && !replay.failed) {
        const P2eInput input = racing_input(&replay, &console.world);
        if (!replay.done && !console.step(input)) return false;
    }
    return !replay.failed;
}

std::vector<std::string> report(const RacingReplay& replay)
{
    std::vector<std::string> lines;
    char text[160];
    for (int i = 0; racing_report(&replay, i, text, sizeof text); i++) lines.emplace_back(text);
    return lines;
}

void print(const char* who, const RacingReplay& replay)
{
    for (const auto& line : report(replay)) std::printf("P2E racing %s %s\n", who, line.c_str());
    std::printf("P2E racing %s knocks=%d steps=%u\n", who, replay.knocks, replay.step);
}

// The order and laps must be the same; a time may differ by one in fifty, as
// compilers round floats differently.
bool matches(const std::string& got, const std::string& want)
{
    std::istringstream a(got), b(want);
    std::string x, y;
    while (b >> y) {
        if (!(a >> x)) return false;
        const auto eq = y.find('=');
        if (x.substr(0, eq + 1) != y.substr(0, eq + 1)) return false;
        if (y.rfind("order=", 0) == 0 || y.rfind("laps=", 0) == 0 || y.rfind("car=", 0) == 0) {
            if (x != y) return false;
        } else {
            const long u = std::stol(x.substr(eq + 1)), v = std::stol(y.substr(eq + 1));
            if (std::labs(u - v) * 50 > v) return false;
        }
    }
    return !(a >> x);
}

p2e::CookResult cooked(const p2e::Project& project)
{
    p2e::CookResult r = p2e::cook(project, p2e::loadScene(project));
    for (const auto& issue : r.blockers) std::puts(issue.c_str());
    for (const auto& issue : r.warnings) std::puts(issue.c_str());
    return r;
}

bool refused(const p2e::Project& project, const std::string& track, const char* why)
{
    p2e::writeFileAtomic(project.root / "data" / "track.txt", track);
    try {
        p2e::rebuildRacingTrack(project.root / "project.p2proj");
    } catch (const std::exception& e) {
        if (std::string(e.what()).find(why) != std::string::npos) return true;
        std::printf("refused for another reason: %s\n", e.what());
        return false;
    }
    return false;
}

// How the rivals fare against the three ways of driving, with their skill and
// steering set to other values than the template's: for tuning them.
//   --calibrate steering skill1 skill2 skill3
int calibrate(const p2e::Project& project, char** values)
{
    p2e::Scene scene = p2e::loadScene(project);
    int n = 0;
    for (auto& e : scene.entities)
        if (e.vehicle && e.vehicle->driver == p2e::Driver::Computer && n < 3) {
            e.vehicle->steering = std::stof(values[0]);
            e.vehicle->skill = std::stof(values[1 + n++]);
        }
    const auto built = p2e::cook(project, scene);
    const char* const styles[3] = {"tidy", "careless", "ordinary"};
    for (int style = 0; style < 3; style++) {
        std::map<std::string, std::string> card;
        Console console(card);
        RacingReplay replay;
        if (!console.boot(built.pak) || !console.run(30) || !race(console, replay, style)) {
            std::printf("%s did not finish\n", styles[style]);
            continue;
        }
        std::printf("%-8s place %u, knocks %d; seconds:", styles[style], replay.place_at_finish, replay.knocks);
        for (int car = 0; car < RK_CARS; car++) std::printf(" %.2f", replay.finish[car] / 60.0);
        std::printf("\n");
    }
    return 0;
}

} // namespace

int main(int argc, char** argv)
try {
    if (argc < 3) return fail("usage: p2e_racing_tests <folder> <expected.txt>");
    fs::create_directories(argv[1]);
    const auto project = p2e::createRacingProject(fs::path(argv[1]) / p2e::idToString(p2e::newId()), "Sunspur Circuit");
    const auto built = cooked(project);
    if (!built.blockers.empty() || !built.warnings.empty()) return fail("the template cooks with complaints");
    if (argc == 8 && !std::strcmp(argv[3], "--calibrate")) return calibrate(project, argv + 4);

    std::map<std::string, std::string> card;
    Console console(card);
    if (!console.boot(built.pak) || !console.run(30)) return fail("boot");
    if (console.var(RK_V_STATE) != RK_MENU || !console.shown("menu") || !console.shown("menu-none"))
        return fail("a new player sees the menu and no best lap");

    // The race, from the menu to the results.
    RacingReplay tidy;
    if (!race(console, tidy, RK_TIDY)) return fail("the tidy race did not finish");
    print("tidy", tidy);
    if (!console.run(2)) return fail("at the results"); // the scripts see a finish a step later
    if (console.var(RK_V_STATE) != RK_RESULTS || !console.shown("results") || !console.shown("results-mark"))
        return fail("no results");
    if (tidy.place_at_finish != 1 || !console.shown("result-win")) return fail("tidy driving should win");
    for (int n = 0; n < RK_CARS; n++) {
        if (tidy.laps[n] != RK_LAPS || !tidy.finish[n]) return fail("every car finishes three laps");
        const char name[] = {'c', 'a', 'r', static_cast<char>('0' + n), '-', 't', 'i', 'm', 'e', 0};
        if (!console.shown(name)) return fail("every car's time is shown");
    }
    std::uint32_t best = tidy.lap[0][0];
    for (int l = 1; l < RK_LAPS; l++) best = tidy.lap[0][l] < best ? tidy.lap[0][l] : best;
    if (console.var(RK_V_BEST) != static_cast<int>(best)) return fail("the best lap is the shortest one driven");
    if (console.saves != 1 || card.empty()) return fail("the best lap is saved once, at the results");
    if (console.dropped) return fail("events were dropped");

    const auto lines = report(tidy);
    std::vector<std::string> expected;
    {
        std::istringstream in(p2e::readFile(argv[2]));
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) expected.push_back(line);
        }
    }
    bool same = expected.size() == lines.size();
    for (std::size_t i = 0; same && i < lines.size(); i++) same = matches(lines[i], expected[i]);
    if (!same) return fail("the race differs from expected.txt");

    // The same buttons, the same race.
    {
        std::map<std::string, std::string> none;
        Console again(none);
        RacingReplay replay;
        if (!again.boot(built.pak) || !again.run(30) || !race(again, replay, RK_TIDY)) return fail("the second race");
        if (replay.hash != tidy.hash || report(replay) != lines || replay.step != tidy.step)
            return fail("two runs of the replay differ");
    }

    // Back to the menu, which shows the best lap.
    if (!console.run(100) || !console.run(3, P2E_PAD_DOWN) || !console.run(40, P2E_PAD_CROSS)) return fail("leaving the results");
    if (console.var(RK_V_STATE) != RK_MENU || !console.shown("menu-best") || console.shown("menu-none"))
        return fail("MAIN MENU leads to the menu with the best lap");

    // The game started again reads it from the card.
    {
        Console restarted(card);
        if (!restarted.boot(built.pak) || !restarted.run(60)) return fail("the second start");
        if (restarted.game.status != P2E_SAVE_OK || restarted.var(RK_V_BEST) != static_cast<int>(best) ||
            restarted.var(RK_V_STATE) != RK_MENU || !restarted.shown("menu-best") || restarted.scenes != 2)
            return fail("the best lap is shown again after a restart");
    }

    // RACE AGAIN starts a countdown at once; SELECT gives the race up.
    {
        std::map<std::string, std::string> none;
        Console c(none);
        RacingReplay replay;
        if (!c.boot(built.pak) || !c.run(30) || !race(c, replay, RK_TIDY) || !c.run(100) || !c.run(40, P2E_PAD_CROSS))
            return fail("RACE AGAIN");
        if (c.var(RK_V_STATE) != RK_COUNTDOWN || c.shown("menu") || c.shown("results") || c.car(0)->lap ||
            c.car(0)->control)
            return fail("RACE AGAIN counts down from the grid");
        if (!c.run(260)) return fail("countdown");
        if (c.var(RK_V_STATE) != RK_RACE || !c.car(0)->control || !c.car(1)->control) return fail("control after the countdown");
        if (!c.run(40, P2E_PAD_SELECT) || c.var(RK_V_STATE) != RK_MENU) return fail("SELECT goes to the menu");
    }

    // Holding the accelerator and steering late loses.
    RacingReplay careless;
    {
        std::map<std::string, std::string> none;
        Console c(none);
        if (!c.boot(built.pak) || !c.run(30) || !race(c, careless, RK_CARELESS)) return fail("the careless race did not finish");
        print("careless", careless);
        if (careless.place_at_finish <= 1 || !c.shown("result-lose")) return fail("careless driving should lose");
    }

    // A changed circuit builds again, cooks cleanly and starts its own record.
    {
        const std::string original = p2e::readFile(project.root / "data" / "track.txt");
        std::string wider = original;
        const auto at = wider.find("108 18\n");
        if (at == std::string::npos) return fail("the default track");
        wider.replace(at, 7, "122 18\n");
        p2e::writeFileAtomic(project.root / "data" / "track.txt", wider);
        const auto count = p2e::loadScene(project).entities.size();
        p2e::rebuildRacingTrack(project.root / "project.p2proj");
        const auto changed = p2e::loadProject(project.root / "project.p2proj");
        const auto again = cooked(changed);
        if (!again.blockers.empty() || !again.warnings.empty()) return fail("the changed track cooks with complaints");
        Console c(card);
        if (!c.boot(again.pak) || !c.run(60) || c.var(RK_V_BEST) || !c.shown("menu-none"))
            return fail("a changed circuit has no best lap yet");
        RacingReplay replay;
        if (!race(c, replay, RK_TIDY) || replay.laps[0] != RK_LAPS) return fail("the changed circuit cannot be raced");
        print("changed", replay);
        // Back as it was: the same number of things, nothing left over.
        p2e::writeFileAtomic(project.root / "data" / "track.txt", original);
        p2e::rebuildRacingTrack(project.root / "project.p2proj");
        if (p2e::loadScene(project).entities.size() != count) return fail("rebuilding leaves things behind");

        if (!refused(changed, "0 0\n0 -100\n4 0\n", "at least 4")) return fail("three points");
        if (!refused(changed, "0 0\nx\n", "line 2")) return fail("a bad line");
        if (!refused(changed, "0 0\n0 -20\n20 -20\n20 0\n", "150 to 1000")) return fail("a short lap");
        if (!refused(changed, "0 0\n0 -60\n0 -120\n6 -126\n12 -120\n12 -60\n12 0\n6 6\n", "tighter"))
            return fail("a hairpin too tight");
        if (!refused(changed, "0 0\n30 -30\n60 -30\n75 0\n60 30\n30 30\n-30 -30\n-60 -30\n-75 0\n-60 30\n-30 30\n", "walls"))
            return fail("a circuit that crosses itself");
    }

    std::puts("Racing tests passed");
    return 0;
} catch (const std::exception& e) {
    std::puts(e.what());
    return 1;
}
