#include "replication_inspection.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "p2e/netplay.h"
#include "replication_tables.hpp"

namespace p2e {
namespace {

unsigned seatLimit(NetworkGame game)
{
    switch (game) {
    case NetworkGame::Arena: return P2E_NET_WORLD_ACTORS;
    case NetworkGame::Party: return P2E_NET_PARTY_PLAYERS;
    case NetworkGame::Racing: return P2E_NET_RACE_CARS;
    }
    return 0;
}

std::size_t packetBytes(const ReplicationConfig& config, unsigned players, ReplicationRow& row)
{
    switch (config.game) {
    case NetworkGame::Arena:
        row.actors = std::max(players, 2u); // the dedicated server includes the computer side
        row.moved = std::min(config.moved, P2E_NET_WORLD_ENTITIES);
        return P2E_NET_HEADER_BYTES + wire::WORLD_PREFIX + P2E_NET_WORLD_VARS * sizeof(std::int32_t) +
               row.actors * wire::ACTOR_BYTES + row.moved * wire::ENTITY_BYTES;
    case NetworkGame::Party: {
        const unsigned entities = std::clamp(config.entities, 1u, P2E_NET_PARTY_ENTITIES);
        row.actors = P2E_NET_PARTY_PLAYERS;
        row.moved = std::min({config.moved, entities, P2E_NET_PARTY_MOVED});
        return P2E_NET_HEADER_BYTES + wire::PARTY_PREFIX + std::min(config.items, P2E_NET_PARTY_ITEMS) +
               std::min(config.quests, P2E_NET_PARTY_QUESTS) + (entities + 7) / 8 + row.moved * wire::PARTY_MOVED_BYTES;
    }
    case NetworkGame::Racing:
        row.actors = players + std::min(config.computers, P2E_NET_RACE_CARS - players);
        return P2E_NET_HEADER_BYTES + wire::RACE_PREFIX + row.actors * wire::RACE_CAR_BYTES;
    }
    return 0;
}

template <class T>
void exclude(const P2eSceneHeader& scene, int section, std::array<bool, P2E_MAX_ENTITIES>& ignored)
{
    const auto range = scene.section[section];
    const auto* items = reinterpret_cast<const T*>(reinterpret_cast<const std::uint8_t*>(&scene) + range.offset);
    for (std::uint32_t i = 0; i < range.count; ++i) ignored[items[i].entity] = true;
}

unsigned arenaCandidates(const P2ePak& pak, unsigned seats)
{
    const auto entry = pak.header->startup_scene;
    const auto* scene = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, entry));
    if (!scene) return 0;
    std::array<bool, P2E_MAX_ENTITIES> ignored{};
    exclude<P2eSprite>(*scene, P2E_SEC_SPRITE, ignored);
    exclude<P2eText>(*scene, P2E_SEC_TEXT, ignored);
    exclude<P2eTilemap>(*scene, P2E_SEC_TILEMAP, ignored);
    exclude<P2ePlayer>(*scene, P2E_SEC_PLAYER, ignored);
    exclude<P2eFpsPlayer>(*scene, P2E_SEC_FPS_PLAYER, ignored);
    constexpr Id guest[] = {kArenaGuestId, kArenaThirdId, kArenaFourthId};
    for (unsigned i = 0; i + 1 < seats && i < std::size(guest); ++i) {
        const auto index = p2e_pak_entity_index(&pak, entry, guest[i]);
        if (index != P2E_NONE) ignored[index] = true;
    }
    return static_cast<unsigned>(std::count(ignored.begin(), ignored.begin() + scene->section[P2E_SEC_ENTITY].count, false));
}

} // namespace

ReplicationReport replicationReport(const ReplicationConfig& config)
{
    ReplicationReport report;
    report.config = config;
    const unsigned seats = seatLimit(config.game);
    const unsigned rate = std::min(config.rate, P2E_NETGAME_SIMULATION_HZ);
    if (!config.seats || config.seats > seats)
        report.warnings.emplace_back("Configured players exceed the game seat limit or leave no seats.");
    if (!config.rate || config.rate > P2E_NETGAME_SNAPSHOT_HZ)
        report.warnings.push_back("Snapshot rate is outside the 1 to " + std::to_string(P2E_NETGAME_SNAPSHOT_HZ) +
                                  " Hz protocol budget.");
    if (config.rate > P2E_NETPLAY_DRAIN * P2E_NETGAME_SIMULATION_HZ)
        report.warnings.emplace_back("Snapshot rate exceeds the PS2 receive drain limit.");
    ReplicationConfig maximum{config.game, seats, P2E_NET_PARTY_ENTITIES, P2E_NET_WORLD_ENTITIES,
                              P2E_NET_PARTY_ITEMS, P2E_NET_PARTY_QUESTS, 0, P2E_NETGAME_SNAPSHOT_HZ};
    switch (config.game) {
    case NetworkGame::Arena:
        report.records = {{{"Arena actor", wire::P2eNetWorldActor, wire::ACTOR_BYTES},
                           {"Changed 3D entity", wire::P2eNetWorldEntity, wire::ENTITY_BYTES}}};
        report.snapshotFields = wire::P2eNetWorldSnapshot;
        report.matchFields = wire::P2eNetMatchInfo;
        if (config.moved > P2E_NET_WORLD_ENTITIES)
            report.warnings.push_back("If all eligible arena entities change, some exceed the " +
                                      std::to_string(P2E_NET_WORLD_ENTITIES) + "-entry snapshot limit.");
        break;
    case NetworkGame::Party:
        report.records = {{{"Party player", wire::P2eNetPartyPlayer, wire::PARTY_PLAYER_BYTES},
                           {"Moved 2D entity", wire::P2eNetPartyMoved, wire::PARTY_MOVED_BYTES}}};
        report.snapshotFields = wire::P2eNetParty;
        maximum.moved = P2E_NET_PARTY_MOVED;
        if (config.entities > P2E_NET_PARTY_ENTITIES)
            report.warnings.push_back("The scene exceeds the " + std::to_string(P2E_NET_PARTY_ENTITIES) + "-entity party limit.");
        if (config.moved > P2E_NET_PARTY_MOVED)
            report.warnings.push_back("If all eligible party entities move, some exceed the " +
                                      std::to_string(P2E_NET_PARTY_MOVED) + "-entry snapshot limit.");
        if (config.items > P2E_NET_PARTY_ITEMS || config.quests > P2E_NET_PARTY_QUESTS)
            report.warnings.emplace_back("Item or quest count exceeds the party snapshot limit.");
        break;
    case NetworkGame::Racing:
        report.records[0] = {"Race car", wire::P2eNetRaceCar, wire::RACE_CAR_BYTES};
        report.snapshotFields = wire::P2eNetRace;
        report.matchFields = wire::P2eNetMatchInfo;
        if (config.computers >= P2E_NET_RACE_CARS || config.seats > P2E_NET_RACE_CARS - std::min(config.computers, P2E_NET_RACE_CARS))
            report.warnings.emplace_back("Players and computer cars exceed the race grid limit.");
        break;
    }
    ReplicationRow measured;
    report.budgetBytes = packetBytes(maximum, seats, measured);
    report.budgetPerSecond = report.budgetBytes * P2E_NETGAME_SNAPSHOT_HZ;
    const unsigned shown = std::min(config.seats, seats);
    for (unsigned i = 0; i < shown; ++i) {
        auto& row = report.rows[i];
        row.seats = i + 1;
        row.bytes = packetBytes(config, row.seats, row);
        row.eachPerSecond = row.bytes * rate;
        row.serverPerSecond = row.eachPerSecond * row.seats;
    }
    return report;
}

ProjectReplication projectReplication(const Project& project, const Scene& startup)
{
    if (!(project.features & kFeatureNetwork)) return {{}, "This project has no network game."};
    try {
        const auto profile = networkProfile(project, startup);
        ReplicationConfig config{};
        config.game = profile.game;
        config.seats = static_cast<unsigned>(profile.seats);
        if (config.game == NetworkGame::Racing) {
            // The exported dedicated server defaults to human seats only.
            return {replicationReport(config), {}};
        }
        const auto cooked = cookNetworkGame(project, startup);
        struct alignas(16) Block { std::byte bytes[16]; };
        std::vector<Block> data((cooked.pak.size() + sizeof(Block) - 1) / sizeof(Block));
        std::memcpy(data.data(), cooked.pak.data(), cooked.pak.size());
        P2ePak pak{};
        const auto opened = p2e_pak_open(&pak, data.data(), cooked.pak.size());
        if (opened != P2E_OK) throw std::runtime_error(p2e_result_string(opened));
        if (config.game == NetworkGame::Arena) config.moved = arenaCandidates(pak, config.seats);
        else {
            for (const auto& scene : cooked.scenes)
                config.entities = std::max(config.entities, static_cast<unsigned>(scene.entities.size()));
            config.moved = config.entities - std::min(config.entities, P2E_NET_PARTY_PLAYERS);
            if (pak.game_data.header) {
                config.items = pak.game_data.header->items;
                config.quests = pak.game_data.header->quests;
            }
        }
        return {replicationReport(config), {}};
    } catch (const std::exception& error) {
        return {{}, error.what()};
    }
}

} // namespace p2e
