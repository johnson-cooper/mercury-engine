#include "editor.hpp"
#include "server_export.hpp"

#include <imgui.h>
#include <stdexcept>

namespace fs = std::filesystem;

namespace p2e {
namespace {

fs::path toolsDirectory()
{
    const char* base = SDL_GetBasePath();
    if (!base) throw std::runtime_error("Could not locate the editor's host tools.");
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(base)));
}

std::string argument(const fs::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

} // namespace

void Editor::exportDedicatedServer(const fs::path& destination)
{
    if (!open) return;
    try {
        save();
        if (doc.dirty()) return;
        exportServer(doc.project, destination, toolsDirectory());
        log("Exported dedicated server to " + argument(destination));
    } catch (const std::exception& error) {
        log(std::string("Server export failed: ") + error.what());
    }
}

bool Editor::startNetworkPlaytest(int count)
{
    showNetworkPlaytest = true;
    focusNetworkPlaytest = true;
    if (!open || networkPlaytest.running()) return false;
    stopNetworkPlaytest();
    networkPlaytestError.clear();
    try {
        save();
        if (doc.dirty()) throw std::runtime_error("Save the project before starting a network playtest.");
        const Scene startup = loadScene(doc.project);
        const NetworkProfile profile = networkProfile(doc.project, startup);
        if (count < 2 || count > profile.seats)
            throw std::runtime_error("This game supports up to " + std::to_string(profile.seats) + " network players.");
        const std::string address = networkAddress[0] ? networkAddress : "127.0.0.1";
        const std::string connect = address == "0.0.0.0" ? "127.0.0.1" : address;
        const auto hostTools = toolsDirectory();
        std::vector<std::string> server = {argument(networkProgram(hostTools, profile.server)), "--pak", "GAME.PAK",
            "--address", address, "--port", "0", "--join", "0", "--stats", "1"};
        if (profile.game != NetworkGame::Party) server.insert(server.end(), {"--players", std::to_string(count)});
        const std::vector<std::string> client = {argument(networkProgram(hostTools, profile.client)), "--pak", "GAME.PAK",
                                                 "--address", connect};
        const CookResult result = cookNetworkGame(doc.project, startup);
        const fs::path parent = fs::absolute(doc.project.root / ".build" / "netplay");
        fs::create_directories(parent);
        const auto directory = parent / idToString(newId());
        if (!fs::create_directory(directory)) throw std::runtime_error("Could not reserve a playtest folder.");
        networkPlaytestDirectory = directory;
        writeFileAtomic(directory / "GAME.PAK", std::string(result.pak.begin(), result.pak.end()));
        std::string error;
        if (!networkPlaytest.start(server, client, directory, count, error)) throw std::runtime_error(error);
        return true;
    } catch (const std::exception& error) {
        stopNetworkPlaytest();
        networkPlaytestError = error.what();
        log("Network playtest failed: " + networkPlaytestError);
        return false;
    }
}

void Editor::stopNetworkPlaytest()
{
    networkPlaytest.stop();
    if (networkPlaytestDirectory.empty()) return;
    std::error_code error;
    fs::remove(networkPlaytestDirectory / "GAME.PAK", error);
    fs::remove(networkPlaytestDirectory, error);
    networkPlaytestDirectory.clear();
}

void Editor::networkPlaytestWindow()
{
    networkPlaytest.poll();
    if (!networkPlaytest.running() && !networkPlaytestDirectory.empty()) stopNetworkPlaytest();
    if (!showNetworkPlaytest) return;
    if (focusNetworkPlaytest) {
        ImGui::SetNextWindowFocus();
        focusNetworkPlaytest = false;
    }
    ImGui::SetNextWindowSize(ImVec2(700 * scale, 320 * scale), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Network playtest", &showNetworkPlaytest)) {
        ImGui::TextUnformatted(networkPlaytestError.empty() ? networkPlaytest.status().c_str() : networkPlaytestError.c_str());
        ImGui::BeginDisabled(!networkPlaytest.running());
        if (ImGui::Button("Stop")) stopNetworkPlaytest();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Text("Desktop clients running: %d", networkPlaytest.liveClients());
        const std::string_view stats(networkPlaytest.stats());
        const auto summary = stats.substr(0, stats.find(" received "));
        if (!summary.empty()) ImGui::TextWrapped("%.*s", static_cast<int>(summary.size()), summary.data());
        if (ImGui::BeginChild("Process output", ImVec2(0, 0), ImGuiChildFlags_Borders)) {
            const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
            const auto& output = networkPlaytest.log();
            ImGui::TextUnformatted(output.data(), output.data() + output.size());
            if (atBottom) ImGui::SetScrollHereY(1);
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

} // namespace p2e
