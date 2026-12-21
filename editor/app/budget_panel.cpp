// The PS2 Budget window: what the project costs (calculated), what is wrong with
// it (and where), and what the running game reports (measured).
#include <algorithm>
#include "p2e/save.h"
#include <cstdio>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "editor.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {

const ImVec4 kError(1.0f, 0.42f, 0.36f, 1), kWarning(1.0f, 0.75f, 0.28f, 1), kAdvice(0.55f, 0.75f, 1.0f, 1);
const char* const kFormatNames[4] = {"RGBA32 (full colour)", "Auto (lossless)", "Indexed 8-bit", "Indexed 4-bit"};

double kib(std::size_t bytes) { return bytes / 1024.0; }

void bar(const char* label, double used, double total)
{
    char text[64];
    SDL_snprintf(text, sizeof text, "%.0f / %.0f KiB", used / 1024.0, total / 1024.0);
    ImGui::TextUnformatted(label);
    if (used > total) ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kError);
    ImGui::ProgressBar(static_cast<float>(std::min(used / total, 1.0)), ImVec2(-1, 0), text);
    if (used > total) ImGui::PopStyleColor();
}

bool table(const char* id, std::initializer_list<const char*> columns)
{
    if (!ImGui::BeginTable(id, static_cast<int>(columns.size()), ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable))
        return false;
    bool first = true;
    for (const char* c : columns) {
        ImGui::TableSetupColumn(c, first ? ImGuiTableColumnFlags_WidthStretch : ImGuiTableColumnFlags_WidthFixed);
        first = false;
    }
    ImGui::TableHeadersRow();
    return true;
}

void cell(const char* format, ...) IM_FMTARGS(1);
void cell(const char* format, ...)
{
    ImGui::TableNextColumn();
    va_list args;
    va_start(args, format);
    ImGui::TextV(format, args);
    va_end(args);
}

void warnings(Editor& e, const std::vector<Diagnostic>& list)
{
    if (list.empty() && e.preview.cooked().warnings.empty()) ImGui::TextUnformatted("Nothing to report.");
    for (std::size_t i = 0; i < list.size(); i++) {
        const Diagnostic& d = list[i];
        ImGui::PushID(static_cast<int>(i));
        const char* kind = d.severity == Severity::Error ? "ERROR" : d.severity == Severity::Warning ? "WARNING" : "ADVICE";
        ImGui::TextColored(d.severity == Severity::Error ? kError : d.severity == Severity::Warning ? kWarning : kAdvice, "%s", kind);
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(d.text.c_str());
        ImGui::PopTextWrapPos();
        const bool linked = d.entity || d.asset || (!d.scene.empty() && d.scene != e.doc.scenePath);
        if (linked && ImGui::SmallButton("Show")) e.reveal(d.scene, d.entity, d.asset);
        if (d.offerAutoFormat) {
            if (linked) ImGui::SameLine();
            if (ImGui::SmallButton(d.asset ? "Use auto format" : "Use auto format for all")) {
                if (d.asset) e.setTextureFormat(d.asset, TextureFormat::Auto);
                else if (e.budget)
                    for (const Id id : losslessAutoCandidates(*e.budget)) e.setTextureFormat(id, TextureFormat::Auto);
            }
        }
        ImGui::PopID();
        ImGui::Separator();
    }
    for (const auto& w : e.preview.cooked().warnings) {
        ImGui::TextColored(kAdvice, "IMPORT");
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(w.c_str());
        ImGui::PopTextWrapPos();
    }
}

std::optional<std::uint64_t> measured(const Editor& e, const char* key) { return e.capture.memory.get(key); }

void memory(Editor& e, const BudgetReport& r)
{
    ImGui::SeparatorText("EE memory, 32 MiB");
    if (table("ee", {"Use", "KiB", "Basis"})) {
        for (const EeEntry& entry : eeLayout(e.elf)) {
            ImGui::TableNextRow();
            cell("%s", entry.label.c_str());
            cell("%.0f", kib(entry.bytes));
            cell("%s", entry.basis);
        }
        ImGui::EndTable();
    }
    if (!e.elf) ImGui::TextDisabled("Build and Run once to read the program's size from its ELF.");
    bar("Resident data and the largest scene", static_cast<double>(r.loadedBytes), P2E_MAX_PAK_BYTES);
    for (const SceneUse& s : r.scenes) {
        if (s.sectors.empty()) continue;
        const double slots = static_cast<double>(s.sectorSlots) * static_cast<double>(s.slotBytes);
        ImGui::Spacing();
        ImGui::TextWrapped("%s: %.0f KiB resident + %.0f KiB scene + %d sector slots of %.0f KiB = %.0f KiB, set aside when it loads.",
                           s.path.c_str(), kib(r.residentBytes), kib(s.groupBytes), s.sectorSlots, kib(s.slotBytes),
                           kib(r.residentBytes + s.groupBytes) + slots / 1024.0);
        ImGui::TextWrapped("GS: %.0f KiB of the scene's textures + %d slots of %.0f KiB.", kib(s.sceneTextureBytes), s.sectorSlots,
                           kib(s.slotTextureBytes));
        if (table(s.path.c_str(), {"Sector", "KiB", "GS KiB"})) {
            for (const CookedSector& sector : s.sectors) {
                ImGui::TableNextRow();
                cell("%s", sector.name.c_str());
                cell("%.0f", kib(sector.bytes));
                cell("%.0f", kib(sector.textureBytes));
            }
            ImGui::EndTable();
        }
    }
    ImGui::TextDisabled("GAME.PAK is %.0f KiB; %.0f KiB of it is streamed and never held whole.", kib(r.pakBytes), kib(r.streamedBytes));
    bar("Scene state in the arena (largest scene)", static_cast<double>(r.arenaBytes), P2E_ARENA_BYTES);
    if (r.particles)
        ImGui::Text("Particles: %u of %u in %u of %u emitters (the maxima of one scene).", r.particles, P2E_MAX_PARTICLES,
                    r.emitters, P2E_MAX_EMITTERS);

    ImGui::SeparatorText("Reported by the running game");
    struct Row { const char* label; const char* key; const char* limit; };
    bool any = false;
    for (const Row& row : {Row{"Heap high-water mark", "heap_high", "heap_high_limit"}, Row{"Stack used (high-water mark)", "stack_used", "stack_used_limit"},
                           Row{"Scene arena", "arena", "arena_limit"}, Row{"PAK buffer", "pak", "pak_limit"}}) {
        const auto value = measured(e, row.key), limit = measured(e, row.limit);
        if (!value || !limit) continue;
        any = true;
        bar(row.label, static_cast<double>(*value), static_cast<double>(*limit));
    }
    if (!any) ImGui::TextDisabled("Nothing reported yet.");
}

void formatCombo(Editor& e, Id id)
{
    const Asset* a = e.doc.project.findAsset(id);
    if (a && a->type == AssetType::Font) {
        ImGui::TextDisabled("Font atlas");
        return;
    }
    if (!a || a->path.empty()) {
        ImGui::TextDisabled("built-in");
        return;
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    int format = static_cast<int>(a->format);
    if (ImGui::Combo("##format", &format, kFormatNames, 4)) e.setTextureFormat(id, static_cast<TextureFormat>(format));
}

void graphicsMemory(Editor& e, const BudgetReport& r)
{
    ImGui::SeparatorText("GS memory, 4 MiB");
    bar("Frame and depth buffers (640x448 CT32 twice, Z16S)", 2800.0 * 1024, 4096.0 * 1024);
    bar("Textures and palettes (largest scene)", static_cast<double>(r.textureBytes + r.clutBytes + r.sectorTextureBytes),
        P2E_GS_TEXTURE_BYTES);
    if (r.sectorTextureBytes) ImGui::TextDisabled("%.0f KiB of it is set aside for sector slots.", kib(r.sectorTextureBytes));
    ImGui::TextWrapped("Palettes: %.0f KiB. A scene's textures are uploaded when it loads and stay; only a sector's are uploaded "
                       "during play, into its slot.", kib(r.clutBytes));
    if (table("textures", {"Texture", "Size", "KiB", "Format"})) {
        for (std::size_t i = 0; i < r.textures.size(); ++i) {
            const TextureUse& t = r.textures[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(t.name.c_str(), e.selectedAsset == t.id)) e.selectedAsset = t.id;
            cell("%ux%u %s", t.width, t.height, t.psm == P2E_PSMT4 ? "T4" : t.psm == P2E_PSMT8 ? "T8" : "CT32");
            cell("%.0f", kib(t.gsBytes));
            ImGui::TableNextColumn();
            formatCombo(e, t.id);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::TextDisabled("Each texture takes whole 8 KiB pages, so small textures cost at least one.");
}

void audio(Editor& e, const BudgetReport& r)
{
    ImGui::SeparatorText("SPU2 memory, 2 MiB");
    bar("Sound samples", static_cast<double>(r.soundBytes), P2E_SPU_SAMPLE_BYTES);
    if (table("sounds", {"Sound", "KiB", "Hz", "Seconds"})) {
        for (const SoundUse& s : r.sounds) {
            ImGui::TableNextRow();
            cell("%s%s%s", s.name.c_str(), s.loop ? " (loop)" : "", s.streamed ? " (streamed)" : "");
            cell("%.0f", kib(s.bytes));
            cell("%u", s.rate);
            cell("%.2f", s.seconds);
        }
        ImGui::EndTable();
    }
    ImGui::SeparatorText("IOP and voices, reported by the running game");
    const auto latest = [&](const char* key) { return e.capture.perf.empty() ? std::optional<std::uint64_t>() : e.capture.perf.back().get(key); };
    if (const auto v = latest("iop_free_bytes")) ImGui::Text("IOP memory free: %.0f KiB", kib(static_cast<std::size_t>(*v)));
    else ImGui::TextDisabled("IOP memory free: not reported.");
    if (const auto v = latest("voices")) ImGui::Text("Most SPU2 voices playing: %llu", static_cast<unsigned long long>(*v));
    else ImGui::TextDisabled("Voices playing: not reported.");
    if (const auto v = latest("stream_underruns"))
        ImGui::Text("Music stream underruns since boot: %llu", static_cast<unsigned long long>(*v));
    else ImGui::TextDisabled("Music stream underruns: not reported.");
    ImGui::TextDisabled("Long looping sounds stream from the game file; the others are uploaded to the SPU2 once.");
}

void scenes(const BudgetReport& r)
{
    ImGui::SeparatorText("First frame of each scene (calculated)");
    if (table("scenes", {"Scene", "Triangles in view", "Quads", "Texture switches", "Blended", "2D screens", "Arena KiB"})) {
        for (const SceneUse& s : r.scenes) {
            ImGui::TableNextRow();
            cell("%s", s.path.c_str());
            cell("%u of %u", s.visibleTriangles, s.triangles);
            cell("%u", s.quads);
            cell("%u", s.textureSwitches);
            cell("%u", s.transparentDraws);
            cell("%.1f", s.overdraw);
            cell("%.1f", kib(s.arenaBytes));
        }
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Meshes");
    if (r.meshes.empty()) ImGui::TextDisabled("No meshes.");
    else if (table("meshes", {"Mesh", "Triangles", "KiB"})) {
        for (const MeshUse& m : r.meshes) {
            ImGui::TableNextRow();
            cell("%s", m.name.c_str());
            cell("%u", m.triangles);
            cell("%.1f", kib(m.bytes));
        }
        ImGui::EndTable();
    }
}

void profiler(Editor& e)
{
    if (ImGui::Button("Open report...")) e.openReportDialog();
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
        e.capture.clear();
        e.captureSource.clear();
        e.tail.close();
    }
    if (e.captureSource.empty()) {
        ImGui::TextWrapped("No measurements. Build and Run follows the emulator's log; on a console, SELECT+START writes P2EPERF.TXT "
                           "beside GAME.PAK, which opens here.");
        return;
    }
    ImGui::TextWrapped("Source: %s", e.captureSource.c_str());
    ImGui::TextColored(kWarning, "%s", e.tail.active() ? "Emulator timing is not console timing: PCSX2 does not time VU1 or the GS."
                                                        : "A report does not say whether it came from a console or an emulator.");
    if (!e.capture.build.empty()) ImGui::Text("Build %s", e.capture.build.c_str());
    if (!e.capture.error.empty()) ImGui::TextColored(kError, "The game stopped: %s", e.capture.error.c_str());
    if (e.capture.perf.empty()) {
        ImGui::TextDisabled("Waiting for the first second of frames.");
        return;
    }

    std::vector<float> frame, work, worst;
    std::uint64_t late = 0, slowest = 0, fastestCount = 0;
    double total = 0;
    for (const Fields& s : e.capture.perf) {
        const auto average = s.get("frame_avg_us"), busy = s.get("work_avg_us"), peak = s.get("work_max_us");
        frame.push_back(average ? *average / 1000.0f : 0);
        work.push_back(busy ? *busy / 1000.0f : 0);
        worst.push_back(peak ? *peak / 1000.0f : 0);
        late += s.get("late").value_or(0);
        slowest = std::max(slowest, s.get("frame_max_us").value_or(0));
        if (average) {
            total += static_cast<double>(*average);
            fastestCount++;
        }
    }
    const float budgetMs = 1000.0f / static_cast<float>(e.doc.project.budget.targetFps);
    const auto plot = [&](const char* label, const std::vector<float>& values) {
        char overlay[64];
        SDL_snprintf(overlay, sizeof overlay, "%s, latest %.2f ms (budget %.1f)", label, values.back(), budgetMs);
        ImGui::PushID(label);
        ImGui::PlotLines("##plot", values.data(), static_cast<int>(values.size()), 0, overlay, 0, budgetMs * 2, ImVec2(-1, ImGui::GetFontSize() * 3.5f));
        ImGui::PopID();
    };
    plot("Frame, average per second", frame);
    plot("EE work, average", work);
    plot("EE work, worst frame", worst);
    if (fastestCount && total > 0) ImGui::Text("Average %.1f FPS", 1e6 * fastestCount / total);
    if (slowest) {
        ImGui::SameLine();
        ImGui::Text("   slowest frame %.2f ms (%.1f FPS)", slowest / 1000.0, 1e6 / slowest);
    }
    ImGui::Text("Late frames: %llu in %zu seconds", static_cast<unsigned long long>(late), e.capture.perf.size());

    struct Row { const char* label; const char* key; bool time; };
    const Fields& last = e.capture.perf.back();
    if (table("latest", {"Latest second", "Value"})) {
        for (const Row& row : {Row{"Gameplay update", "update_us", true}, Row{"Audio", "audio_us", true}, Row{"Render submission", "submit_us", true},
                               Row{"Waiting for the GS", "gs_wait_us", true}, Row{"Waiting for vertical sync", "vsync_us", true},
                               Row{"EE work, median frame", "work_p50_us", true}, Row{"EE work, 95th percentile", "work_p95_us", true},
                               Row{"EE work, 99th percentile", "work_p99_us", true}, Row{"Triangles drawn", "tris", false}, Row{"Clipped triangles", "clipped", false},
                               Row{"Culled batches and meshes", "culled", false}, Row{"Render batches", "batches", false}, Row{"Texture switches", "binds", false},
                               Row{"2D sprites", "sprites", false}, Row{"GIF data, quadwords", "gif_qw", false}, Row{"VIF1 chain, quadwords", "chain_qw", false},
                               Row{"Texture uploads, bytes", "tex_upload_bytes", false}, Row{"Texture memory, bytes", "tex_bytes", false},
                               Row{"Palette memory, bytes", "clut_bytes", false}}) {
            ImGui::TableNextRow();
            cell("%s", row.label);
            const auto v = last.get(row.key);
            if (!v) cell("not reported");
            else if (row.time) cell("%.2f ms", *v / 1000.0);
            else cell("%llu", static_cast<unsigned long long>(*v));
        }
        ImGui::EndTable();
    }
    ImGui::TextDisabled("Not measured: VU1 and GS busy time, and collision or animation apart from the update.");
}

void targets(Editor& e)
{
    ImGui::PushID("budget_targets");
    ImGui::PushID(e.doc.project.root.generic_string().c_str());
    BudgetProfile& p = e.doc.project.budget;
    static const char* const ids[4] = {"2d", "balanced3d", "large3d", "custom"};
    static const char* const names[4] = {"2D", "Balanced 3D", "Large world 3D", "Custom"};
    int current = 3;
    for (int i = 0; i < 4; i++)
        if (p.name == ids[i]) current = i;
    bool changed = false;
    if (ImGui::Combo("Profile", &current, names, 4)) {
        if (ImGui::GetCurrentContext()) ImGui::ClearActiveID();
        if (current == 3) p.name = ids[3]; // keeps the values as a starting point
        else p = budgetPreset(ids[current]);
        changed = true;
    }
    ImGui::TextWrapped("Targets are what this project aims for, not limits of the console: adjust them from your own measurements. "
                       "Memory budgets can only be lowered below the real capacity.");
    const auto field = [&](const char* label, int& value, int lo, int hi) {
        ImGui::InputInt(label, &value, 0);
        value = std::clamp(value, lo, hi);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            p.name = "custom";
            changed = true;
        }
    };
    field("Target frames per second", p.targetFps, 1, 60);
    field("Triangles in view", p.sceneTriangles, 1, 1000000);
    field("Triangles per mesh", p.meshTriangles, 1, P2E_MAX_MESH_VERTICES / 3);
    field("Texture switches per frame", p.textureBinds, 1, P2E_MAX_ASSETS);
    field("Blended meshes in view", p.transparentMeshes, 1, P2E_MAX_ENTITIES);
    ImGui::InputFloat("2D screens drawn", &p.overdraw, 0, 0, "%.1f");
    p.overdraw = std::clamp(p.overdraw, 1.0f, 64.0f);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        p.name = "custom";
        changed = true;
    }
    field("Texture memory, KiB", p.textureKiB, 1, P2E_GS_TEXTURE_BYTES / 1024);
    field("Sound memory, KiB", p.soundKiB, 1, P2E_SPU_SAMPLE_BYTES / 1024);
    field("GAME.PAK, KiB", p.pakKiB, 1, P2E_MAX_PAK_BYTES / 1024);
    field("EE memory to keep free, KiB", p.eeReserveKiB, 1, 16 * 1024);
    if (changed) e.saveTargets();
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace

void drawBudget(Editor& e)
{
    ImGui::Begin("PS2 Budget", &e.ui.show[kBudget]);
    if (!e.budget || !e.preview.pak()) {
        ImGui::TextUnformatted("Unavailable: the scene does not cook.");
        warnings(e, e.modelWarnings);
        ImGui::End();
        return;
    }
    const BudgetReport& r = *e.budget;
    ImGui::Text("Worst-case save: %zu / %d bytes per copy", r.saveBytes, P2E_SAVE_MAX_BYTES);
    std::vector<Diagnostic> list = r.diagnostics;
    list.insert(list.end(), e.modelWarnings.begin(), e.modelWarnings.end());
    if (e.elf)
        if (const auto reserve = checkEeReserve(e.doc.project.budget, *e.elf)) list.insert(list.begin(), *reserve);
    for (const Diagnostic& d : checkMeasured(e.doc.project.budget, e.capture, e.preview.cooked())) list.insert(list.begin(), d);
    int serious = 0;
    for (const auto& d : list) serious += d.severity != Severity::Advice;
    char label[48];
    SDL_snprintf(label, sizeof label, serious ? "Warnings (%d)###warnings" : "Warnings###warnings", serious);

    if (ImGui::BeginTabBar("budget", ImGuiTabBarFlags_FittingPolicyScroll)) {
        const auto tab = [&](const char* name, const char* key) {
            const bool requested = e.budgetTab == key;
            const bool open = ImGui::BeginTabItem(name, nullptr, requested ? ImGuiTabItemFlags_SetSelected : 0);
            if (requested && open) e.budgetTab.clear();
            return open;
        };
        const auto body = [&](const auto& draw) {
            ImGui::BeginChild("body");
            draw();
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        if (tab(label, "warnings")) body([&] { warnings(e, list); });
        if (tab("Memory", "memory")) body([&] { memory(e, r); });
        if (tab("GS", "gs")) body([&] { graphicsMemory(e, r); });
        if (tab("Audio", "audio")) body([&] { audio(e, r); });
        if (tab("Scenes", "scenes")) body([&] { scenes(r); });
        if (tab("Profiler", "profiler")) body([&] { profiler(e); });
        if (tab("Targets", "targets")) body([&] { targets(e); });
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace p2e
