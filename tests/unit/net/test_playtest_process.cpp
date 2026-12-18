#include "editor/app/net_playtest.hpp"

#include <cstdio>
#include <iostream>
#include <thread>

using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

int child(int argc, char** argv)
{
    const std::string_view mode = argv[1];
    if (mode == "server") {
        std::cout << "listen" << std::flush;
        std::this_thread::sleep_for(15ms);
        std::cout << "ing on 127.0.0.1:43210 for 2 players\nstats tick 50 seated 2 state playing tick us p99 20\n"
                  << std::string(150000, 'x') << '\n' << std::flush;
    } else if (mode == "client") {
        if (argc != 4 || std::string_view(argv[2]) != "--port" || std::string_view(argv[3]) != "43210") return 9;
        if (fs::create_directory("first-client")) return 17;
    }
    std::this_thread::sleep_for(30s);
    return 0;
}

int test(const std::string& program, const fs::path& working)
{
    p2e::Process unrelated;
    p2e::NetPlaytest playtest;
    std::string error;
    if (!unrelated.start({program, "hold"}, working, true, error)) return 1;
    const int result = [&] {
        if (!playtest.start({program, "server"}, {program, "client"}, working, 2, error)) return 2;
        if (playtest.start({program, "server"}, {program, "client"}, working, 2, error)) return 3;
        const auto end = std::chrono::steady_clock::now() + 8s;
        bool observedExit = false;
        while (std::chrono::steady_clock::now() < end) {
            playtest.poll();
            if (playtest.log().find("exited (17)") != std::string::npos) observedExit = true;
            if (observedExit && playtest.stats().find("state playing tick us p99 20") != std::string::npos &&
                playtest.log().size() == p2e::NetPlaytest::logLimit) break;
            std::this_thread::sleep_for(10ms);
        }
        if (!playtest.running() || playtest.liveClients() != 1 ||
            !observedExit ||
            playtest.stats().find("seated 2 state playing") == std::string::npos ||
            playtest.log().size() != p2e::NetPlaytest::logLimit) return 4;
        playtest.stop();
        if (playtest.running() || playtest.liveClients() || playtest.status() != "Stopped") return 5;
        std::string out;
        int code = 0;
        if (unrelated.poll(out, code)) return 6;
        return 0;
    }();
    unrelated.kill();
    fs::remove(working / "first-client");
    return result;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::string_view(argv[1]) != "--test") return child(argc, argv);
    if (argc != 3) return 1;
    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path working = fs::absolute(argv[2]) / std::to_string(id);
    fs::create_directories(working);
    const int result = test(argv[0], working);
    fs::remove(working);
    if (result) std::fprintf(stderr, "Playtest process assertion %d failed\n", result);
    return result;
}
