#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "p2e/game.h"

namespace p2e {

struct Scene;

struct LevelGrid {
    const P2eNavGrid* header = nullptr;
    std::span<const std::int16_t> heights;
    std::span<const std::uint8_t> links;

    std::array<float, 3> center(std::size_t cell) const;
};

struct LevelCollision {
    const P2eCollisionHeader* header = nullptr;
    std::span<const float> corners;
};

struct MovingBox {
    std::uint32_t entity;
    std::array<float, 3> center, half;
};

LevelGrid levelGrid(const P2eWorld& world);
LevelCollision levelCollision(const P2eWorld& world);
bool levelMovingBox(const P2eWorld& world, const P2eCollider& collider, MovingBox& box);

enum class LevelIssueKind { Wall, NoFloor, Unreachable, Limit, Cook };
struct LevelIssue {
    LevelIssueKind kind;
    std::string message;
    std::uint64_t entity = 0;
    std::array<float, 3> point{};
    bool hasPoint = false;
};

struct LevelInspection {
    std::vector<LevelIssue> issues;
    std::size_t omitted = 0;
    void add(LevelIssue issue);
};

LevelInspection inspectLevel(const P2eWorld& world, const Scene& source);

struct LevelTiles {
    const P2eTilemapHeader* header = nullptr;
    const std::uint16_t* cells = nullptr;
    const std::uint8_t* flags = nullptr;
    float x = 0, y = 0;
    std::uint8_t at(std::uint32_t column, std::uint32_t row) const;
};

LevelTiles levelTiles(const P2eWorld& world, const P2eTilemap& map);
LevelInspection inspectFailedLevel(const std::string& message);

struct LevelPath {
    P2ePathStatus status = P2E_PATH_IDLE;
    std::size_t count = 0;
    std::array<std::array<float, 3>, P2E_NAV_WAYPOINTS> points{};
};

LevelPath probeLevelPath(P2eWorld& world, const std::array<float, 3>& from, const std::array<float, 3>& to);

} // namespace p2e
