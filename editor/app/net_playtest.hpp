#pragma once

#include "process.hpp"

#include <array>
#include <chrono>
#include <string_view>

namespace p2e {

class NetPlaytest {
public:
    static constexpr int maxClients = 4;
    static constexpr std::size_t logLimit = 64 * 1024;

    ~NetPlaytest() { stop(); }
    bool start(const std::vector<std::string>& server, const std::vector<std::string>& client,
               const std::filesystem::path& cwd, int count, std::string& error);
    void poll();
    void stop();
    bool running() const { return server_.running(); }
    int liveClients() const;
    const std::string& log() const { return log_; }
    const std::string& status() const { return status_; }
    const std::string& stats() const { return stats_; }

private:
    void append(std::string_view text);
    void serverOutput(std::string_view text);
    void launchClients(unsigned port);

    Process server_;
    std::array<Process, maxClients> clients_;
    std::vector<std::string> clientCommand_;
    std::filesystem::path directory_;
    std::chrono::steady_clock::time_point deadline_;
    int count_ = 0;
    bool waiting_ = false;
    std::string pending_, log_, status_, stats_;
};

} // namespace p2e
