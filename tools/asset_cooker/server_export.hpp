#pragma once

#include "cook.hpp"

namespace p2e {

enum class NetworkGame { Arena, Party, Racing };

struct NetworkProfile {
    NetworkGame game;
    const char* server;
    const char* client;
    int seats;
};

// Uses the authored game scenes and the same player IDs as the host tools.
NetworkProfile networkProfile(const Project& project, const Scene& startup);
CookResult cookNetworkGame(const Project& project, const Scene& startup);
std::filesystem::path networkProgram(const std::filesystem::path& directory, const char* name);
void exportServer(const Project& project, const std::filesystem::path& destination,
                  const std::filesystem::path& tools);

} // namespace p2e
