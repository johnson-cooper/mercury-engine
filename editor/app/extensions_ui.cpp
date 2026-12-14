// The editor's side of extensions: the menu, the window where they are enabled,
// and when their programs run.
#include <algorithm>
#include <cctype>

#include <SDL3/SDL_stdinc.h>
#include <imgui.h>

#include "compiler.hpp"
#include "editor.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {

std::string utf8(const fs::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

std::string python()
{
    if (const char* set = SDL_getenv("MERCURY_PYTHON"); set && *set) return set;
#ifdef _WIN32
    return "python";
#else
    return "python3";
#endif
}

std::map<std::string, std::string> values(const Editor& e, const Extension& x)
{
    return {{"extension", utf8(x.folder)},
            {"project", utf8(e.doc.project.root)},
            {"scene", utf8(e.doc.project.root / e.doc.scenePath)},
            {"entity", e.selected ? idToString(e.selected) : std::string()},
            {"python", python()}};
}

// An extension's program written in C: compiled with the editor's compiler, then run.
bool queueC(Editor& e, const Extension& x, const std::string& title, std::vector<std::string> args, std::function<void(bool)> done)
{
    const fs::path source = fs::path(std::u8string(args.front().begin(), args.front().end())).lexically_normal();
    const fs::path inside = source.lexically_relative(x.folder.lexically_normal());
    // Only what was approved with the extension is compiled.
    if (inside.empty() || *inside.begin() == "..") throw std::runtime_error("A C program must be in the extension's folder.");
    const fs::path build = e.doc.project.root / ".build" / "extensions" / x.hash.substr(0, 16) / source.stem();
    const Compilation job = prepareCompile(Machine::current(), build, {{x.folder, "source"}},
                                           {"source/" + utf8(fs::path(inside.generic_u8string()))}, {}, utf8(source.stem()), false);
    if (job.args.empty()) {
        needTool(e, Dependency::Compiler);
        return false;
    }
    args.front() = utf8(job.output);
    Editor* editor = &e;
    const std::string name = x.name + ": " + title;
    const fs::path folder = x.folder;
    return e.jobs.add({x.name + ": compile " + utf8(source.filename()), job.args, job.folder, [=](bool built) {
                           if ((!built || !editor->jobs.add({name, args, folder, done})) && done) done(false);
                       }});
}

// Queues one of an extension's programs, if its files are still the approved ones.
bool queue(Editor& e, Extension& x, const std::string& title, const std::vector<std::string>& run,
           const std::map<std::string, std::string>& fill, std::function<void(bool)> done)
{
    if (!unchanged(x)) {
        x.enabled = false;
        e.log("warning: " + x.name + " has changed since you enabled it. Look at it, then Reload and enable it again.");
        return false;
    }
    try {
        std::vector<std::string> args = expandCommand(run, fill);
        const bool c = args.front().ends_with(".c");
        if (c ? queueC(e, x, title, std::move(args), std::move(done))
              : e.jobs.add({x.name + ": " + title, std::move(args), x.folder, std::move(done)}))
            return true;
        e.log(x.name + ": " + title + " could not be queued.");
    } catch (const std::exception& error) {
        e.log(x.name + ": " + error.what());
    }
    return false;
}

// An extension may have changed the project's files.
std::function<void(bool)> afterRun(Editor& e)
{
    std::error_code ec;
    const fs::path root = e.doc.project.root;
    const std::string scene = e.doc.scenePath;
    const auto before = fs::last_write_time(root / scene, ec);
    return [&e, root, scene, before](bool) {
        if (!e.open || e.doc.project.root != root) return;
        e.reimport();
        std::error_code error;
        if (e.doc.scenePath != scene || fs::last_write_time(root / scene, error) == before) return;
        if (e.doc.dirty()) {
            e.log("warning: an extension changed " + scene + " while you had unsaved changes. Saving overwrites its change.");
        } else {
            e.openScene(scene);
            e.log("Reloaded " + scene + ", which an extension changed.");
        }
    };
}

void runCommand(Editor& e, std::size_t extension, std::size_t command)
{
    if (e.playing) e.setPlaying(false);
    // The program reads the files, so they have to be current.
    if (e.doc.dirty()) e.save();
    if (e.doc.dirty()) return;
    Extension& x = e.extensions[extension];
    const ExtensionCommand c = x.commands[command];
    queue(e, x, c.title, c.run, values(e, x), afterRun(e));
}

} // namespace

void reloadExtensions(Editor& e)
{
    e.extensions = findExtensions(e.open ? e.doc.project.root : fs::path(), e.prefDir);
    for (const auto& x : e.extensions)
        if (!x.problem.empty()) e.log("warning: extension " + x.name + ": " + x.problem);
    const auto off = std::count_if(e.extensions.begin(), e.extensions.end(),
                                   [](const Extension& x) { return x.problem.empty() && !x.enabled; });
    if (off) e.log(std::to_string(off) + " extension(s) are off. Extensions > Manage shows what they run.");
}

bool importWithExtension(Editor& e, const fs::path& file)
{
    std::string type = utf8(file.extension());
    for (char& c : type) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (auto& x : e.extensions) {
        if (!x.enabled) continue;
        for (const auto& importer : x.importers) {
            if (std::find(importer.extensions.begin(), importer.extensions.end(), type) == importer.extensions.end()) continue;
            const fs::path root = e.doc.project.root;
            const fs::path output = root / ".build" / "import" / (utf8(file.stem()) + importer.produces);
            std::error_code ec;
            fs::create_directories(output.parent_path(), ec);
            fs::remove(output, ec);
            auto fill = values(e, x);
            fill["input"] = utf8(fs::absolute(file));
            fill["output"] = utf8(output);
            queue(e, x, "import " + utf8(file.filename()), importer.run, fill, [&e, root, output](bool succeeded) {
                if (!succeeded || !e.open || e.doc.project.root != root) return;
                if (!fs::exists(output)) {
                    e.log("Import failed: the extension wrote no " + utf8(output.filename()) + ".");
                    return;
                }
                e.importAsset(output);
            });
            return true;
        }
    }
    return false;
}

void runExportHooks(Editor& e, const fs::path& destination)
{
    for (auto& x : e.extensions) {
        if (!x.enabled) continue;
        for (const auto& step : x.afterExport) {
            auto fill = values(e, x);
            fill["output"] = utf8(destination);
            queue(e, x, "after export", step, fill, {});
        }
    }
}

void extensionsMenu(Editor& e)
{
    bool any = false;
    for (std::size_t i = 0; i < e.extensions.size(); i++) {
        const Extension& x = e.extensions[i];
        if (!x.enabled) continue;
        for (std::size_t c = 0; c < x.commands.size(); c++) {
            ImGui::PushID(static_cast<int>(i * 64 + c));
            if (ImGui::MenuItem(x.commands[c].title.c_str(), nullptr, false, e.open && !e.jobs.busy())) runCommand(e, i, c);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s. Saves the scene first.", x.name.c_str());
            ImGui::PopID();
            any = true;
        }
    }
    if (any) ImGui::Separator();
    if (ImGui::MenuItem("Cancel running program", nullptr, false, e.jobs.busy()))
        e.jobs.cancel([&](const std::string& line) { e.log(line); });
    if (ImGui::MenuItem("Manage extensions...")) e.showExtensions = true;
}

void extensionsWindow(Editor& e)
{
    if (!e.showExtensions) return;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(em * 42, em * 28), ImGuiCond_Appearing);
    if (ImGui::Begin("Extensions", &e.showExtensions, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextWrapped("An extension runs programs on this computer with your permissions. Enable only ones you "
                           "trust. If its files change, it is turned off until you enable it again.");
        if (ImGui::Button("Reload")) reloadExtensions(e);
        ImGui::SameLine();
        ImGui::TextDisabled("Found in <project>/extensions and the settings folder's extensions.");
        ImGui::Separator();
        if (e.extensions.empty()) ImGui::TextDisabled("No extensions. The documentation shows how to write one.");
        for (std::size_t i = 0; i < e.extensions.size(); i++) {
            Extension& x = e.extensions[i];
            ImGui::PushID(static_cast<int>(i));
            bool enabled = x.enabled;
            ImGui::BeginDisabled(!x.problem.empty() || e.prefDir.empty());
            if (ImGui::Checkbox("##enabled", &enabled)) {
                try {
                    if (enabled && !unchanged(x)) throw std::runtime_error("Its files have changed; press Reload.");
                    enableExtension(x, e.prefDir, enabled);
                } catch (const std::exception& error) {
                    e.log(x.name + ": " + error.what());
                }
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::Text("%s %s", x.name.c_str(), x.version.c_str());
            ImGui::Indent();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", utf8(x.folder).c_str());
            ImGui::PopStyleColor();
            if (!x.problem.empty()) ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", x.problem.c_str());
            if (!x.description.empty()) ImGui::TextWrapped("%s", x.description.c_str());
            if (x.problem.empty() && ImGui::TreeNode("What it runs")) {
                const auto row = [](const std::string& when, const std::vector<std::string>& run) {
                    std::string line = when + ":";
                    for (const auto& a : run) line += " " + a;
                    ImGui::TextWrapped("%s", line.c_str());
                };
                for (const auto& c : x.commands) row("Command \"" + c.title + "\"", c.run);
                for (const auto& importer : x.importers) {
                    std::string types;
                    for (const auto& t : importer.extensions) types += t + " ";
                    row("Importing " + types, importer.run);
                }
                for (const auto& step : x.afterExport) row("After export", step);
                ImGui::TreePop();
            }
            ImGui::Unindent();
            ImGui::Spacing();
            ImGui::PopID();
        }
    }
    ImGui::End();
}

} // namespace p2e
