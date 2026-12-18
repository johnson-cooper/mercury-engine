#include "replication_inspection.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {

using namespace p2e;

void check(bool passed, const char* message)
{
    if (!passed) throw std::runtime_error(message);
}

std::size_t encode(const P2eNetPacket& packet)
{
    std::array<std::uint8_t, P2E_NET_MAX_BYTES> bytes{};
    return p2e_net_encode(&packet, bytes.data(), bytes.size());
}

void run()
{
    const auto arena = replicationReport({NetworkGame::Arena, 4, 100, P2E_NET_WORLD_ENTITIES});
    const auto racing = replicationReport({NetworkGame::Racing, 4});
    const auto party = replicationReport({NetworkGame::Party, 2, 512, 48, 128, 32});
    check(arena.budgetBytes == 1198 && party.budgetBytes == 832 && racing.budgetBytes == 238,
          "documented maximum snapshot sizes");
    check(arena.records[0].bytes == 24 && arena.records[1].bytes == 18 && std::strstr(arena.records[1].fields, "rotation"),
          "arena record metadata comes from the shared codec and header");
    check(party.records[0].bytes == 12 && party.records[1].bytes == 8 && std::strstr(party.records[1].fields, "clip"),
          "party record metadata comes from the shared codec and header");
    check(racing.records[0].bytes == 48 && std::strstr(racing.records[0].fields, "race_steps"),
          "racing record metadata comes from the shared codec and header");

    for (unsigned i = 0; i < P2E_NETMATCH_SEATS; ++i) {
        P2eNetPacket snapshot{};
        snapshot.session = 4;
        snapshot.kind = P2E_NET_WORLD_SNAPSHOT;
        snapshot.game.world.scene_id = 42;
        snapshot.game.world.actor_count = static_cast<std::uint8_t>(std::max(2u, i + 1));
        snapshot.game.world.count = P2E_NET_WORLD_ENTITIES;
        for (unsigned j = 0; j < P2E_NET_WORLD_ENTITIES; ++j) {
            snapshot.game.world.entities[j].index = static_cast<std::uint16_t>(100 + j);
            snapshot.game.world.entities[j].rotation[3] = 32767;
        }
        check(encode(snapshot) == arena.rows[i].bytes, "arena row agrees with real encoded snapshot");
        snapshot = {};
        snapshot.session = 7;
        snapshot.kind = P2E_NET_RACE_SNAPSHOT;
        snapshot.game.race.scene_id = 19;
        snapshot.game.race.laps = 3;
        snapshot.game.race.car_count = static_cast<std::uint8_t>(i + 1);
        check(encode(snapshot) == racing.rows[i].bytes, "race row agrees with real encoded snapshot");
        check(racing.rows[i].eachPerSecond == racing.rows[i].bytes * P2E_NETGAME_SNAPSHOT_HZ &&
              racing.rows[i].serverPerSecond == (i + 1) * racing.rows[i].eachPerSecond, "row bandwidth");
    }
    P2eNetPacket snapshot{};
    snapshot.session = 8;
    snapshot.kind = P2E_NET_PARTY_SNAPSHOT;
    snapshot.game.party.scene_id = 51;
    snapshot.game.party.entity_count = 512;
    snapshot.game.party.item_count = 128;
    snapshot.game.party.quest_count = 32;
    snapshot.game.party.moved_count = 48;
    for (unsigned j = 0; j < 48; ++j) snapshot.game.party.moved[j].entity = static_cast<std::uint16_t>(j + 1);
    check(encode(snapshot) == party.rows[0].bytes && encode(snapshot) == party.rows[1].bytes,
          "party includes both players even when only one has joined");

    check(replicationReport({NetworkGame::Arena, 5, 100, 49, 0, 0, 0, 16}).warnings.size() == 3,
          "warn for arena players, changed entries, and rate");
    check(replicationReport({NetworkGame::Party, 2, 513, 49, 129, 0, 0, 15}).warnings.size() == 3,
          "warn for party scene capacity, moved entries, and inventory");
    check(replicationReport({NetworkGame::Racing, 4, 0, 0, 0, 0, 1, 15}).warnings.size() == 1,
          "warn when lineup exceeds the race grid");
    const auto none = projectReplication(Project{}, Scene{});
    check(!none.report && none.message == "This project has no network game.", "non-network project panel message");
}

} // namespace

int main()
{
    try {
        run();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
