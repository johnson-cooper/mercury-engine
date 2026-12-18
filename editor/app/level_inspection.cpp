#include "level_inspection.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "cook.hpp"
#include "p2e/query.h"

extern "C" {
#include "../../runtime/common/src/internal.h"
}

namespace p2e {
namespace {

const P2eFpsPlayer* walker(const P2eWorld& world)
{
    if (!p2e_count(world.scene, P2E_SEC_FPS_PLAYER)) return nullptr;
    return static_cast<const P2eFpsPlayer*>(p2e_section(world.scene, P2E_SEC_FPS_PLAYER));
}

std::array<float, 3> location(const P2eWorld& world, std::uint32_t entity)
{
    const float* p = world.matrices[entity].m + 12;
    return {p[0], p[1], p[2]};
}

bool overlapsWall(const P2eWorld& world, const LevelCollision& collision, const std::array<float, 3>& p,
                  std::uint32_t entity, std::span<const MovingBox> boxes)
{
    for (const auto& box : boxes) {
        if (box.entity == entity) continue;
        if (std::abs(p[0] - box.center[0]) < box.half[0] &&
            std::abs(p[1] - box.center[1]) < box.half[1] &&
            std::abs(p[2] - box.center[2]) < box.half[2]) return true;
    }
    if (!collision.header) return false;

    // Static collision is a triangle soup. A point inside closed geometry has
    // odd crossing parity in both directions. Checking both rays also rejects
    // an isolated wall face. Limit crossing work in a dense triangle soup.
    const float z = collision.header->origin[1];
    const float farZ = z + collision.header->cell_size * static_cast<float>(collision.header->rows);
    if (p[2] < z || p[2] > farZ) return false;
    const auto odd = [&](float sign, float reach) {
        std::array<float, 3> origin = p;
        origin[1] += 0.001f; // floor contact is not an embedded entity
        const float direction[3] = {0, 0, sign};
        unsigned crossings = 0;
        while (reach > 0 && crossings < 64) {
            P2eQueryHit hit{};
            const auto result = p2e_query_ray(&world, origin.data(), direction, reach, {P2E_QUERY_STATIC, -1}, &hit);
            if (result == P2E_QUERY_MISS) return crossings % 2 != 0;
            if (result == P2E_QUERY_INVALID) return false;
            const float distance = hit.fraction * reach + 0.0005f;
            reach -= distance;
            origin[2] += distance * sign;
            ++crossings;
        }
        return reach <= 0 && crossings % 2 != 0;
    };
    return odd(1, farZ - p[2] + 0.01f) && odd(-1, p[2] - z + 0.01f);
}

void inspectIslands(const P2eWorld& world, const LevelGrid& grid, const LevelCollision& collision,
                    const P2eFpsPlayer& body, LevelInspection& out)
{
    if (!grid.header || !collision.header) return;
    float bottom = std::numeric_limits<float>::max(), top = -bottom;
    for (std::size_t i = 1; i < collision.corners.size(); i += 3) {
        top = std::max(top, collision.corners[i]);
        bottom = std::min(bottom, collision.corners[i]);
    }
    top += body.height;
    const float reach = top - bottom + body.step_height;
    const std::size_t count = grid.heights.size();
    std::vector<float> floors(count);
    std::vector<std::uint8_t> disconnected(count, 0);
    for (std::size_t i = 0; i < count; ++i) {
        if (grid.heights[i] != P2E_NAV_BLOCKED) continue;
        const auto point = grid.center(i);
        float slope;
        if (navigationFloor(world, point[0], top, point[2], reach, floors[i], slope) &&
            navigationClear(world, body, point[0], point[2], point[0], point[2], floors[i]))
            disconnected[i] = 1;
    }

    // Report one location per adjoining region of usable cells absent from the
    // cooked grid. The cooker already floods the reachable cells from spawn.
    std::vector<std::size_t> cells;
    cells.reserve(count);
    const int width = grid.header->width, height = grid.header->height;
    constexpr int offsets[8][2] = P2E_NAV_STEP;
    for (std::size_t i = 0; i < count; ++i) {
        if (!disconnected[i]) continue;
        auto at = grid.center(i);
        at[1] = floors[i];
        disconnected[i] = 0;
        cells.clear();
        cells.push_back(i);
        for (std::size_t j = 0; j < cells.size(); ++j) {
            const std::size_t cell = cells[j];
            const int x = static_cast<int>(cell) % width, z = static_cast<int>(cell) / width;
            for (int d = 0; d < 8; d += 2) {
                const int nx = x + offsets[d][0], nz = z + offsets[d][1];
                if (nx < 0 || nx >= width || nz < 0 || nz >= height) continue;
                const std::size_t next = std::size_t(nz) * width + nx;
                if (!disconnected[next] || std::abs(floors[next] - floors[cell]) > body.step_height) continue;
                disconnected[next] = 0;
                cells.push_back(next);
            }
        }
        out.add({LevelIssueKind::Unreachable,
                 "Walkable region absent from the spawn navigation grid (" + std::to_string(cells.size()) + " cells).",
                 0, at, true});
    }
}

} // namespace

std::array<float, 3> LevelGrid::center(std::size_t cell) const
{
    return {header->origin[0] + (static_cast<float>(cell % header->width) + 0.5f) * header->cell_size,
            heights[cell] == P2E_NAV_BLOCKED ? 0.0f : static_cast<float>(heights[cell]) * 0.01f,
            header->origin[1] + (static_cast<float>(cell / header->width) + 0.5f) * header->cell_size};
}

LevelGrid levelGrid(const P2eWorld& world)
{
    if (!p2e_count(world.scene, P2E_SEC_NAV)) return {};
    const auto* header = static_cast<const P2eNavGrid*>(p2e_section(world.scene, P2E_SEC_NAV));
    const std::size_t cells = std::size_t(header->width) * header->height;
    const auto* heights = reinterpret_cast<const std::int16_t*>(header + 1);
    const auto* links = reinterpret_cast<const std::uint8_t*>(heights + cells);
    return {header, {heights, cells}, {links, cells}};
}

LevelCollision levelCollision(const P2eWorld& world)
{
    if (world.scene->collision == P2E_NONE) return {};
    const auto* header = static_cast<const P2eCollisionHeader*>(p2e_pak_blob(world.pak, world.scene->collision));
    if (!header) return {};
    const auto* vertices = reinterpret_cast<const float*>(reinterpret_cast<const std::uint8_t*>(header) + header->triangle_offset);
    return {header, {vertices, std::size_t(header->triangle_count) * 9}};
}

bool levelMovingBox(const P2eWorld& world, const P2eCollider& collider, MovingBox& box)
{
    if (!world.visible[collider.entity]) return false;
    box.entity = collider.entity;
    const float* m = world.matrices[collider.entity].m;
    for (int k = 0; k < 3; ++k) {
        box.center[k] = m[k] * collider.center[0] + m[4 + k] * collider.center[1] +
                        m[8 + k] * collider.center[2] + m[12 + k];
        box.half[k] = std::abs(m[k] * collider.half[0]) + std::abs(m[4 + k] * collider.half[1]) +
                      std::abs(m[8 + k] * collider.half[2]);
    }
    return true;
}

void LevelInspection::add(LevelIssue issue)
{
    if (issues.size() < 256) issues.push_back(std::move(issue));
    else ++omitted;
}

std::uint8_t LevelTiles::at(std::uint32_t column, std::uint32_t row) const
{
    const auto id = cells[std::size_t(row) * header->width + column];
    return id ? flags[id - 1] : 0;
}

LevelTiles levelTiles(const P2eWorld& world, const P2eTilemap& map)
{
    if (!world.visible[map.entity]) return {};
    const auto* header = static_cast<const P2eTilemapHeader*>(p2e_pak_blob(world.pak, map.tilemap));
    if (!header) return {};
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(header);
    const auto* cells = reinterpret_cast<const std::uint16_t*>(bytes + header->cell_offset);
    const auto pos = location(world, map.entity);
    return {header, cells, bytes + header->flag_offset, pos[0], pos[1]};
}

LevelInspection inspectLevel(const P2eWorld& world, const Scene& source)
{
    LevelInspection result;
    const LevelCollision collision = levelCollision(world);
    const LevelGrid grid = levelGrid(world);
    const auto* body = walker(world);
    const auto* colliders = static_cast<const P2eCollider*>(p2e_section(world.scene, P2E_SEC_COLLIDER));
    std::array<MovingBox, P2E_MAX_COLLIDERS> boxes{};
    std::size_t boxCount = 0;
    for (std::uint32_t i = 0; i < p2e_count(world.scene, P2E_SEC_COLLIDER); ++i)
        if (levelMovingBox(world, colliders[i], boxes[boxCount])) ++boxCount;

    for (std::uint32_t i = 0; i < p2e_entity_count(&world); ++i) {
        const auto id = p2e_pak_entity_id(world.pak, world.scene_entry, i);
        const Entity* entity = source.find(id);
        if (!world.visible[i] || !entity || entity->collider || entity->tilemap) continue;
        const auto p = location(world, i);
        bool inside = false;
        if (entity->is2D()) {
            const auto* maps = static_cast<const P2eTilemap*>(p2e_section(world.scene, P2E_SEC_TILEMAP));
            for (std::uint32_t j = 0; j < p2e_count(world.scene, P2E_SEC_TILEMAP) && !inside; ++j) {
                const auto tiles = levelTiles(world, maps[j]);
                if (!tiles.header) continue;
                const float x = std::floor((p[0] - tiles.x) / static_cast<float>(tiles.header->tile_width));
                const float y = std::floor((p[1] - tiles.y) / static_cast<float>(tiles.header->tile_height));
                if (x >= 0 && y >= 0 && x < static_cast<float>(tiles.header->width) && y < static_cast<float>(tiles.header->height))
                    inside = (tiles.at(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y)) & P2E_TILE_SOLID) != 0;
            }
        } else inside = overlapsWall(world, collision, p, i, {boxes.data(), boxCount});
        if (inside) result.add({LevelIssueKind::Wall, entity->name + " starts inside collision.", id, p, true});
    }
    if (body) {
        auto feet = location(world, body->entity);
        feet[1] -= body->eye_height;
        float y, slope;
        if (!navigationFloor(world, feet[0], feet[1] + body->step_height + 0.002f, feet[2], 100, y, slope))
            result.add({LevelIssueKind::NoFloor, "The spawn has no walkable floor.",
                        p2e_pak_entity_id(world.pak, world.scene_entry, body->entity), feet, true});
        inspectIslands(world, grid, collision, *body, result);
    } else if (p2e_count(world.scene, P2E_SEC_PLAYER)) {
        const auto& player = *static_cast<const P2ePlayer*>(p2e_section(world.scene, P2E_SEC_PLAYER));
        if (!(player.flags & P2E_PLAYER_TOPDOWN)) {
            auto feet = location(world, player.entity);
            feet[1] += player.half_height;
            bool floor = false;
            const auto* maps = static_cast<const P2eTilemap*>(p2e_section(world.scene, P2E_SEC_TILEMAP));
            for (std::uint32_t i = 0; i < p2e_count(world.scene, P2E_SEC_TILEMAP) && !floor; ++i) {
                const auto tiles = levelTiles(world, maps[i]);
                if (!tiles.header) continue;
                const float width = static_cast<float>(tiles.header->tile_width);
                const float height = static_cast<float>(tiles.header->tile_height);
                const float first = std::floor((feet[0] - player.half_width - tiles.x) / width);
                const float last = std::floor((feet[0] + player.half_width - tiles.x) / width);
                const float row = std::floor((feet[1] - tiles.y + 0.01f) / height);
                if (last < 0 || first >= static_cast<float>(tiles.header->width) ||
                    row >= static_cast<float>(tiles.header->height)) continue;
                const auto x0 = static_cast<std::uint32_t>(std::max(0.0f, first));
                const auto x1 = static_cast<std::uint32_t>(std::min(last, static_cast<float>(tiles.header->width - 1)));
                for (auto y = static_cast<std::uint32_t>(std::max(0.0f, row)); y < tiles.header->height && !floor; ++y) {
                    for (auto x = x0; x <= x1 && !floor; ++x)
                        floor = (tiles.at(x, y) & (P2E_TILE_SOLID | P2E_TILE_PLATFORM)) != 0;
                }
            }
            if (!floor) result.add({LevelIssueKind::NoFloor, "The spawn has no tile floor below it.",
                                    p2e_pak_entity_id(world.pak, world.scene_entry, player.entity), feet, true});
        }
    }
    return result;
}

LevelInspection inspectFailedLevel(const std::string& message)
{
    LevelInspection result;
    const bool limit = message.find("Static collision has ") != std::string::npos ||
                       message.find("Static collision is too dense") != std::string::npos ||
                       message.find("Too many moving colliders") != std::string::npos ||
                       message.find("collider half size") != std::string::npos;
    if (!message.empty())
        result.add({limit ? LevelIssueKind::Limit : LevelIssueKind::Cook, message});
    return result;
}

LevelPath probeLevelPath(P2eWorld& world, const std::array<float, 3>& from, const std::array<float, 3>& to)
{
    LevelPath path;
    const auto* body = walker(world);
    if (!body || !world.nav || !p2e_enabled(&world, body->entity)) {
        path.status = P2E_PATH_UNAVAILABLE;
        return path;
    }
    p2e_path_cancel(&world, body->entity);
    path.status = p2e_path_request(&world, body->entity, from.data(), to.data());
    constexpr unsigned limit = P2E_NAV_MAX_SIDE * P2E_NAV_MAX_SIDE / P2E_NAV_EXPANSIONS + 2;
    for (unsigned i = 0; i < limit && path.status == P2E_PATH_PENDING; ++i) {
        p2e_nav_update(&world);
        path.status = p2e_path_status(&world, body->entity);
    }
    if (path.status == P2E_PATH_READY) {
        path.count = p2e_path_count(&world, body->entity);
        for (std::size_t i = 0; i < path.count; ++i)
            p2e_path_waypoint(&world, body->entity, static_cast<std::uint32_t>(i), path.points[i].data());
    }
    p2e_path_cancel(&world, body->entity);
    return path;
}

} // namespace p2e
