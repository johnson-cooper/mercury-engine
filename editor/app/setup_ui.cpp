// The window that says which tools are missing and, when asked to, installs them.
#include <algorithm>

#include <imgui.h>

#include "editor.hpp"

namespace p2e {
namespace {

constexpr char kQuiet[] = "setup.quiet"; // its presence: do not offer at startup
constexpr std::size_t kTail = 8;

std::string utf8(const std::filesystem::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

void refresh(Editor& e)
{
    const Machine machine = Machine::current();
    e.tools.clear();
    for (const Dependency which : kDependencies) {
        const DependencyStatus status = checkDependency(machine, which);
        // On Windows the compiler comes with the editor: nothing to set up unless it is gone.
        if (which == Dependency::Compiler && status.found && machine.os == Machine::Os::Windows) continue;
        e.tools.push_back({status, status.found ? InstallPlan{} : installPlan(machine, status)});
    }
}

void install(Editor& e, const DependencyStatus& status, const InstallPlan& plan)
{
    const std::string name = dependencyName(status.id);
    e.installTail.clear();
    e.log("Installing " + name + ": " + plan.command);
    Editor* editor = &e;
    e.installs.add({"Install " + name, plan.args, {}, [editor](bool) {
                        refresh(*editor);
                        editor->scripts.retry(); // a compiler may be here now
                    }});
}

void row(Editor& e, const Editor::Tool_& tool)
{
    const DependencyStatus& status = tool.status;
    const InstallPlan& plan = tool.plan;
    ImGui::PushID(static_cast<int>(status.id));
    ImGui::Separator();
    ImGui::TextUnformatted(dependencyName(status.id));
    ImGui::SameLine();
    if (status.found) ImGui::TextColored(ImVec4(0.35f, 0.75f, 0.4f, 1), "found");
    else ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.2f, 1), "%s", status.missing.c_str());
    ImGui::TextDisabled("%s", dependencyUse(status.id));
    if (status.found) {
        ImGui::TextDisabled("%s", utf8(status.path).c_str());
    } else {
        if (!plan.command.empty()) {
            ImGui::Indent();
            ImGui::TextWrapped("%s", plan.command.c_str());
            ImGui::Unindent();
        }
        ImGui::TextWrapped("%s", plan.note.c_str());
        ImGui::BeginDisabled(e.installs.busy());
        if (!plan.args.empty() && ImGui::Button("Install")) install(e, status, plan);
        ImGui::EndDisabled();
        if (!plan.command.empty()) {
            if (!plan.args.empty()) ImGui::SameLine();
            if (ImGui::Button("Copy command")) ImGui::SetClipboardText(plan.command.c_str());
        }
        if (!plan.link.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Instructions") && !SDL_OpenURL(plan.link.c_str()))
                e.log("Cannot open " + plan.link + ": " + SDL_GetError());
        }
    }
    ImGui::PopID();
}

} // namespace

void openSetup(Editor& e)
{
    refresh(e);
    e.showSetup = e.focusSetup = true;
}

void offerSetup(Editor& e)
{
    std::error_code ec;
    e.setupAtStartup = e.prefDir.empty() || !std::filesystem::exists(e.prefDir / kQuiet, ec);
    if (!e.setupAtStartup) return;
    refresh(e);
    e.showSetup = e.focusSetup = std::any_of(e.tools.begin(), e.tools.end(), [](const auto& t) { return !t.status.found; });
}

bool needTool(Editor& e, Dependency which)
{
    if (checkDependency(Machine::current(), which).found) return false;
    e.log(std::string(dependencyName(which)) + " is missing. See \"Set up your tools\".");
    openSetup(e);
    return true;
}

void pollInstalls(Editor& e)
{
    e.installs.poll([&e](const std::string& line) {
        e.log(line);
        e.installTail.push_back(line);
        if (e.installTail.size() > kTail) e.installTail.erase(e.installTail.begin());
    });
}

void setupWindow(Editor& e)
{
    if (!e.showSetup) return;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    const ImVec2 room = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(ImVec2(std::min(40 * em, room.x * 0.95f), std::min(28 * em, room.y * 0.95f)), ImGuiCond_Appearing);
    if (e.focusSetup) ImGui::SetNextWindowFocus();
    e.focusSetup = false;
    if (ImGui::Begin("Set up your tools", &e.showSetup, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextWrapped("Mercury Engine uses a few programs that are not part of it. Nothing is installed until you "
                           "press Install, and the command shown is what runs.");
        for (const auto& tool : e.tools) row(e, tool);
        ImGui::Separator();
        ImGui::TextWrapped("PCSX2, the emulator, is yours to install: it needs a BIOS dumped from your own console. "
                           "Then choose it with Build > Set PCSX2 executable.");
        ImGui::Spacing();
        if (e.installs.busy()) {
            ImGui::TextWrapped("Installing. Keep the editor open until it has finished; the Console has all of the output.");
            if (ImGui::Button("Cancel install")) e.installs.cancel([&e](const std::string& line) { e.log(line); });
        } else if (ImGui::Button("Check again")) {
            refresh(e);
        }
        for (const std::string& line : e.installTail) ImGui::TextDisabled("%s", line.c_str());
        if (!e.prefDir.empty() && ImGui::Checkbox("Show this at startup when something is missing", &e.setupAtStartup)) {
            std::error_code ec;
            if (e.setupAtStartup) std::filesystem::remove(e.prefDir / kQuiet, ec);
            else std::ofstream(e.prefDir / kQuiet) << "\n";
        }
    }
    ImGui::End();
}

} // namespace p2e
