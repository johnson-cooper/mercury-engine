#include "editor.hpp"

#include <imgui.h>

#include "p2e/netplay.h"

namespace p2e {

void Editor::replicationWindow()
{
    if (!showReplication) return;
    if (replicationRevision != doc.revision()) {
        replicationRevision = doc.revision();
        try {
            if (!(doc.project.features & kFeatureNetwork))
                replication = projectReplication(doc.project, doc.scene);
            else {
                const Scene startup = doc.scenePath == doc.project.startupScene ? doc.scene : loadScene(doc.project);
                replication = projectReplication(doc.project, startup);
            }
        } catch (const std::exception& error) {
            replication = {{}, error.what()};
        }
    }
    if (focusReplication) {
        ImGui::SetNextWindowFocus();
        focusReplication = false;
    }
    ImGui::SetNextWindowSize(ImVec2(680 * scale, 445 * scale), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Network replication", &showReplication)) {
        if (!replication.report) {
            ImGui::TextWrapped("%s", replication.message.c_str());
        } else {
            const auto& report = *replication.report;
            const auto& config = report.config;
            const bool racing = config.game == NetworkGame::Racing;
            const bool arena = config.game == NetworkGame::Arena;
            ImGui::SeparatorText(arena ? "Arena world snapshot" : racing ? "Racing snapshot" : "Co-op party snapshot");
            ImGui::Text("%u Hz | %u seats supported by the project", config.rate, config.seats);
            ImGui::TextWrapped("Protocol budget %zu bytes per snapshot and %zu B/s per client. "
                               "PS2 receive limit %u bytes per datagram, %u datagrams per frame.",
                               report.budgetBytes, report.budgetPerSecond, P2E_NET_MAX_BYTES, P2E_NETPLAY_DRAIN);
            if (config.moved) ImGui::Text("%u entities eligible for changed-state entries", config.moved);
            if (ImGui::BeginTable("snapshots", 6, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Clients");
                ImGui::TableSetupColumn(racing ? "Cars" : "Actors");
                ImGui::TableSetupColumn("Changed");
                ImGui::TableSetupColumn("Snapshot B");
                ImGui::TableSetupColumn("Client B/s");
                ImGui::TableSetupColumn("Server B/s");
                ImGui::TableHeadersRow();
                for (const auto& row : report.rows) {
                    if (!row.seats) break;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", row.seats);
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", row.actors);
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", row.moved);
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", row.bytes);
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", row.eachPerSecond);
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", row.serverPerSecond);
                }
                ImGui::EndTable();
            }
            ImGui::TextDisabled("Server snapshot traffic, including Mercury's UDP payload header.");
            for (const auto& warning : report.warnings) ImGui::TextWrapped("%s", warning.c_str());
            for (const auto& record : report.records) {
                if (!record.bytes) continue;
                ImGui::SeparatorText(record.name);
                ImGui::TextWrapped("%u bytes each. %s", record.bytes, record.fields);
            }
            if (ImGui::TreeNode("Snapshot fields")) {
                ImGui::TextWrapped("%s", report.snapshotFields);
                if (*report.matchFields) ImGui::TextWrapped("Match: %s", report.matchFields);
                ImGui::TreePop();
            }
            if (networkPlaytest.running()) {
                ImGui::SeparatorText("Live playtest");
                if (networkPlaytest.stats().empty()) ImGui::TextUnformatted("Waiting for server statistics.");
                else ImGui::TextWrapped("%s", networkPlaytest.stats().c_str());
            }
        }
    }
    ImGui::End();
}

} // namespace p2e
