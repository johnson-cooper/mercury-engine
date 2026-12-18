#include "server_export.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;

namespace p2e {
namespace {

int racingSeats(const Scene& scene)
{
    int cars = 0;
    int points = 0;
    for (const Entity& entity : scene.entities) {
        if (entity.vehicle) {
            if (entity.vehicle->driver != Driver::Script) return 0;
            ++cars;
        }
        if (entity.trackPoint) ++points;
    }
    return cars >= 2 && points >= 3 ? std::min(cars, 4) : 0;
}

int racingSeats(const Project& project, const Scene& startup)
{
    // Follow scene references in cook order. The stock offline race links to
    // its online grid through a disabled goal, which the cooker still follows.
    std::set<std::string> seen{project.startupScene};
    std::vector<std::string> pending;
    const auto queue = [&](const std::string& path) {
        if (!path.empty() && seen.insert(path).second) pending.push_back(path);
    };
    const auto follow = [&](const Scene& scene) {
        for (const Entity& entity : scene.entities) {
            if (entity.script) queue(entity.script->scene);
            if (entity.trigger && entity.trigger->kind == TriggerKind::Goal) queue(entity.trigger->scene);
        }
    };
    if (const int seats = racingSeats(startup)) return seats;
    follow(startup);
    for (std::size_t i = 0; i < pending.size(); ++i) {
        const Scene scene = loadScene(project, pending[i]);
        if (const int seats = racingSeats(scene)) return seats;
        follow(scene);
    }
    return 0;
}

} // namespace

NetworkProfile networkProfile(const Project& project, const Scene& startup)
{
    if (!(project.features & kFeatureNetwork))
        throw std::runtime_error("This project has no network game. Enable Network in an Arena, RPG or Racing project.");
    const auto arenaBody = [&](Id id) {
        return std::any_of(startup.entities.begin(), startup.entities.end(), [&](const Entity& e) {
            return e.id == id && !e.parent && e.trigger && e.trigger->kind == TriggerKind::Script;
        });
    };
    const bool firstPerson = std::any_of(startup.entities.begin(), startup.entities.end(),
                                         [](const Entity& e) { return e.fpsPlayer.has_value(); });
    if (firstPerson && arenaBody(kArenaGuestId)) {
        int seats = 2;
        if (arenaBody(kArenaThirdId)) ++seats;
        if (seats == 3 && arenaBody(kArenaFourthId)) ++seats;
        return {NetworkGame::Arena, "netplay_arena_server", "netplay_arena_desktop", seats};
    }
    if (const int seats = racingSeats(project, startup))
        return {NetworkGame::Racing, "netplay_racing_server", "netplay_racing_desktop", seats};
    // The RPG template starts in a title menu. Its two bodies are in gameplay scenes.
    if (!firstPerson) {
        constexpr NetworkProfile party{NetworkGame::Party, "netplay_rpg_server", "netplay_rpg_desktop", 2};
        const auto hasParty = [](const Scene& scene) {
            const bool player = std::any_of(scene.entities.begin(), scene.entities.end(),
                                             [](const Entity& e) { return !e.parent && e.enabled && e.player.has_value(); });
            return player && std::any_of(scene.entities.begin(), scene.entities.end(),
                                         [](const Entity& e) { return e.id == kRpgPartnerId && !e.parent; });
        };
        if (hasParty(startup)) return party;
        for (const auto& path : project.sceneFiles()) {
            if (path != project.startupScene && hasParty(loadScene(project, path))) return party;
        }
    }
    throw std::runtime_error("This project has no supported network game. Use a networked Arena, RPG or Racing scene.");
}

CookResult cookNetworkGame(const Project& project, const Scene& startup)
{
    CookResult result = cook(project, startup, nullptr, "");
    if (!result.blockers.empty()) {
        std::string message = "Cannot cook the network game.";
        for (const auto& blocker : result.blockers) message += "\n" + blocker;
        throw std::runtime_error(message);
    }
    return result;
}

fs::path networkProgram(const fs::path& directory, const char* name)
{
    fs::path path = directory / name;
#ifdef _WIN32
    path += ".exe";
#endif
    if (!fs::is_regular_file(path))
        throw std::runtime_error("Host tool missing: " + path.filename().string());
    return fs::absolute(path);
}

void exportServer(const Project& project, const fs::path& folder, const fs::path& tools)
{
    if (folder.empty()) throw std::runtime_error("Choose a folder for the dedicated server.");
    fs::path destination = fs::absolute(folder).lexically_normal();
    if (!destination.has_filename() && destination != destination.root_path()) destination = destination.parent_path();
    const Scene startup = loadScene(project);
    const NetworkProfile profile = networkProfile(project, startup);
    const fs::path program = networkProgram(tools, profile.server);
    const bool existing = fs::exists(destination);
    if (fs::is_symlink(destination) || (existing && (!fs::is_directory(destination) || !fs::is_empty(destination))))
        throw std::runtime_error("Choose a new or empty folder for the dedicated server.");

    const CookResult result = cookNetworkGame(project, startup);
    std::string settings =
        "# Run the server from this folder. See README.txt for hosting.\n"
        "# Set address to the host interface IPv4 address to allow remote clients.\n"
        "# Leaving address unset listens on loopback.\n"
        "port=47800\npak=GAME.PAK\n"
        "# Seconds between statistics reports.\n"
        "stats=30\n";
    if (profile.game != NetworkGame::Party) {
        settings +=
            "# Seats and minimum for a match. With join_wait=0 wait for all seats.\n"
            "players=2\nmin_players=2\njoin_wait=0\n";
        if (profile.game == NetworkGame::Racing) {
            settings +=
                "# Computer cars (0 to 3). Players plus computer cars must fit the grid.\n"
                "ai=0\n"
                "# Seconds the remaining cars can race after the first finish.\n"
                "grace=20\n"
                "# Networked track numbers in rotation order.\n"
                "rotation=1\n";
        } else {
            settings +=
                "# Arena scene numbers in rotation order, and the score to win.\n"
                "rotation=1\nscore_limit=5\n";
        }
        settings +=
            "# Match timer in seconds. Zero disables it.\n"
            "time_limit=0\n"
            "# Optional ready check and countdown/results durations in seconds.\n"
            "ready=no\ncountdown=5\nresults=10\n"
            "# Reserve a disconnected player's seat for this many seconds.\n"
            "rejoin=15\n"
            "# Uncomment to write a bounded file log.\n"
            "# log=server.log\nlog_bytes=1048576\n";
    }
    const std::string readme =
        "Mercury Engine dedicated server\n\n"
        "Run the command below from a terminal in this folder.\n\n  "
#ifdef _WIN32
        ".\\"
#else
        "./"
#endif
        + program.filename().string() + " --config server.cfg\n\n"
        "This executable targets the exporter's host OS and architecture.\n"
#if defined(_MSC_VER)
        "Install the Microsoft Visual C++ Redistributable for this architecture if needed.\n"
#endif
        "Keep GAME.PAK beside it and give clients the matching game build.\n"
        "The default listener is loopback. For remote play add an address entry to\n"
        "server.cfg with the host's IPv4 address on the intended network. Allow\n"
        "inbound UDP on the configured port (47800 by default) on that host.\n"
        "If hosting across a router, forward that UDP port to the host if needed.\n"
        "Tell players the reachable address and UDP port. Use Ctrl+C to stop.\n";

    fs::create_directories(destination.parent_path());
    const fs::path staging = destination.parent_path() / (".mercury-server-" + idToString(newId()));
    if (!fs::create_directory(staging)) throw std::runtime_error("Could not reserve an export folder.");
    bool removedEmptyDestination = false;
    try {
        fs::copy_file(program, staging / program.filename());
        writeFileAtomic(staging / "GAME.PAK", std::string(result.pak.begin(), result.pak.end()));
        writeFileAtomic(staging / "server.cfg", settings);
        writeFileAtomic(staging / "README.txt", readme);
        if (existing) {
            if (fs::is_symlink(destination) || !fs::is_directory(destination) || !fs::remove(destination))
                throw std::runtime_error("The destination folder changed during export.");
            removedEmptyDestination = true;
        }
        if (fs::exists(destination)) throw std::runtime_error("The destination folder changed during export.");
        fs::rename(staging, destination);
    } catch (...) {
        std::error_code ec;
        fs::remove_all(staging, ec);
        if (removedEmptyDestination) fs::create_directory(destination, ec);
        throw;
    }
}

} // namespace p2e
