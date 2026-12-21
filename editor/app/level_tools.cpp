#include "editor.hpp"

#include <algorithm>
#include <cmath>

#include <imgui.h>

#include "p2e/query.h"

namespace p2e {

void Editor::levelTools()
{
    if (gameView || playing) return;
    const P2eWorld* world = levelCookProblem.empty() ? preview.world() : nullptr;
    if (!view2D) {
        ImGui::Checkbox("Cooked collision and navigation", &showCookedLevel);
        ImGui::SameLine();
    }
    if (ImGui::Button("Check level")) {
        levelInspection = world ? inspectLevel(*world, doc.scene) : inspectFailedLevel(levelCookProblem);
        if (world) {
            for (const auto& blocker : preview.cooked().blockers) {
                if (blocker.find(": navigation: ") == std::string::npos) continue;
                levelInspection.add({blocker.find("too large") != std::string::npos ? LevelIssueKind::Limit : LevelIssueKind::Cook,
                                     blocker});
            }
        }
        ImGui::OpenPopup("Level check");
    }
    if (ImGui::BeginPopup("Level check")) {
        if (!world) ImGui::TextUnformatted("Current scene could not be cooked.");
        if (world) {
            const auto grid = levelGrid(*world);
            const auto collision = levelCollision(*world);
            ImGui::Text("Static triangles %u / %u", collision.header ? collision.header->triangle_count : 0,
                        P2E_MAX_COLLISION_TRIANGLES);
            ImGui::Text("Moving boxes %u / %u", world->scene->section[P2E_SEC_COLLIDER].count, P2E_MAX_COLLIDERS);
            if (grid.header)
                ImGui::Text("Navigation %u x %u / %u x %u cells", unsigned(grid.header->width), unsigned(grid.header->height),
                            P2E_NAV_MAX_SIDE, P2E_NAV_MAX_SIDE);
            else ImGui::Text("No cooked grid. Navigation limit %u x %u cells.", P2E_NAV_MAX_SIDE, P2E_NAV_MAX_SIDE);
            if (levelInspection.issues.empty()) ImGui::TextUnformatted("No issues found.");
        }
        for (std::size_t i = 0; i < levelInspection.issues.size(); ++i) {
            const auto& issue = levelInspection.issues[i];
            ImGui::PushID(static_cast<int>(i));
            if (issue.hasPoint && ImGui::SmallButton("Show")) {
                if (issue.entity) selectSingle(issue.entity);
                if (view2D) {
                    flat.fit = false;
                    flat.pan[0] = issue.point[0] - viewRect[2] / flat.zoom * 0.5f;
                    flat.pan[1] = issue.point[1] - viewRect[3] / flat.zoom * 0.5f;
                } else std::copy(issue.point.begin(), issue.point.end(), camera.target);
                ImGui::CloseCurrentPopup();
            }
            if (issue.hasPoint) ImGui::SameLine();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 330 * scale);
            ImGui::TextUnformatted(issue.message.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopID();
        }
        if (levelInspection.omitted) ImGui::Text("%zu more results", levelInspection.omitted);
        ImGui::EndPopup();
    }

    if (view2D || !world || !world->nav) return;
    ImGui::SameLine();
    if (ImGui::Checkbox("Path probe", &levelProbe)) {
        levelPicks = 0;
        levelPath = {};
        if (levelProbe) showCookedLevel = true;
    }
    if (!levelProbe) return;
    ImGui::SameLine();
    if (levelPicks == 1) ImGui::TextUnformatted("Pick destination");
    else if (levelPath.status == P2E_PATH_READY) ImGui::Text("%zu waypoints", levelPath.count);
    else if (levelPath.status != P2E_PATH_IDLE) ImGui::TextUnformatted("No path");
    else ImGui::TextUnformatted("Pick start");
}

void Editor::pickLevelPoint(const float origin[3], const float direction[3])
{
    if (!levelProbe || !levelCookProblem.empty()) return;
    P2eWorld* world = preview.mutableWorld();
    if (!world || !world->nav) return;

    constexpr float reach = 500.0f; // Scene camera far plane
    P2eQueryHit hit{};
    if (p2e_query_ray(world, origin, direction, reach, {P2E_QUERY_STATIC, P2E_GROUND_NORMAL}, &hit) != P2E_QUERY_HIT)
        return;
    if (levelPicks == 2) levelPicks = 0;
    const float distance = hit.fraction * reach /
        std::sqrt(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
    for (int k = 0; k < 3; ++k) levelPoints[levelPicks][k] = origin[k] + direction[k] * distance;
    if (++levelPicks == 2) levelPath = probeLevelPath(*world, levelPoints[0], levelPoints[1]);
    else levelPath = {};
}

} // namespace p2e
