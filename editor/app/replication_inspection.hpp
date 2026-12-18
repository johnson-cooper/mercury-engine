#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "p2e/net.h"
#include "p2e/netgame.h"
#include "server_export.hpp"

namespace p2e {

struct ReplicationConfig {
    NetworkGame game = NetworkGame::Arena;
    unsigned seats = 0, entities = 0, moved = 0, items = 0, quests = 0, computers = 0;
    unsigned rate = P2E_NETGAME_SNAPSHOT_HZ;
};

struct ReplicationRow {
    unsigned seats = 0, actors = 0, moved = 0;
    std::size_t bytes = 0, eachPerSecond = 0, serverPerSecond = 0;
};

struct ReplicationRecord {
    const char* name = "";
    const char* fields = "";
    unsigned bytes = 0;
};

struct ReplicationReport {
    ReplicationConfig config;
    std::array<ReplicationRow, P2E_NETMATCH_SEATS> rows{};
    std::array<ReplicationRecord, 2> records{};
    const char* snapshotFields = "";
    const char* matchFields = "";
    std::size_t budgetBytes = 0, budgetPerSecond = 0;
    std::vector<std::string> warnings;
};

struct ProjectReplication {
    std::optional<ReplicationReport> report;
    std::string message;
};

ReplicationReport replicationReport(const ReplicationConfig& config);
ProjectReplication projectReplication(const Project& project, const Scene& startup);

} // namespace p2e
