#include <chrono>
#include <cstring>
#include <string>

#include "budget.hpp"
#include "telemetry.hpp"
#include "areas.hpp"
#include "harness.hpp"

static const p2e::Diagnostic* find(const p2e::BudgetReport& r, p2e::Severity severity, const char* part)
{
    for (const auto& d : r.diagnostics)
        if (d.severity == severity && d.text.find(part) != std::string::npos) return &d;
    return nullptr;
}

void budgetTests(const fs::path& dir)
{
    p2e::Project project = p2e::createBenchmarkProject(dir, "Bench");
    const auto analyze = [&](const char* scene) {
        const std::string path = std::string("scenes/") + scene + ".p2scene";
        const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project, path), nullptr, path);
        CHECK(cooked.blockers.empty());
        return p2e::analyzeBudget(project, cooked);
    };
    // Every benchmark fits the console.
    for (const std::string& path : project.sceneFiles()) {
        const std::string name = path.substr(7, path.size() - 15);
        CHECK(analyze(name.c_str()).fits());
    }

    const p2e::BudgetReport heavy = analyze("03_triangles_23k");
    CHECK(heavy.scenes.size() == 1 && heavy.scenes[0].visibleTriangles == 23040);
    const p2e::Diagnostic* over = find(heavy, p2e::Severity::Warning, "triangles in view");
    CHECK(over && over->entity && p2e::loadScene(project, over->scene).find(over->entity)->mesh);

    const p2e::BudgetReport fill = analyze("05_fill");
    CHECK(fill.scenes[0].overdraw > 11.9f && fill.scenes[0].overdraw < 12.1f);
    CHECK(find(fill, p2e::Severity::Warning, "GS fill"));

    // The same pictures, indexed, take about half the pages and are not flagged.
    const p2e::BudgetReport full = analyze("07_textures_ct32"), indexed = analyze("08_textures_indexed");
    CHECK(full.textureBytes + full.clutBytes > indexed.textureBytes + indexed.clutBytes);
    CHECK(indexed.clutBytes > 0);
    CHECK(find(full, p2e::Severity::Advice, "without changing a pixel"));
    CHECK(!find(indexed, p2e::Severity::Advice, "without changing a pixel"));
    CHECK(full.scenes[0].textureSwitches >= 256);

    // Targets are saved with the project and change what is reported.
    project.budget = p2e::budgetPreset("large3d");
    project.budget.sceneTriangles = 100;
    p2e::saveProject(project);
    const p2e::Project loaded = p2e::loadProject(dir / "project.p2proj");
    CHECK(loaded.budget.name == "large3d" && loaded.budget.sceneTriangles == 100 && loaded.budget.targetFps == 30);
    CHECK(find(analyze("02_triangles_8k"), p2e::Severity::Warning, "over the target of 100"));

    // Two 512x512 full-colour textures cannot both stay in GS memory.
    p2e::Scene scene = p2e::loadScene(project, "scenes/01_baseline.p2scene");
    for (int n = 0; n < 2; n++) {
        std::string big(18 + 512 * 512 * 4, static_cast<char>(n + 1));
        const char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 32, 0x28};
        std::memcpy(big.data(), header, sizeof header);
        p2e::writeFileAtomic(dir / "big.tga", big);
        const p2e::Id id = project.importAsset(dir / "big.tga");
        p2e::Entity extra;
        extra.id = p2e::newId();
        extra.name = "Big";
        extra.transform3d = p2e::Transform3D{};
        extra.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, id, {255, 255, 255, 255}};
        scene.entities.push_back(extra);
    }
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(!cooked.blockers.empty());
    const p2e::BudgetReport too = p2e::analyzeBudget(project, cooked);
    CHECK(!too.fits() && !too.diagnostics.empty() && too.diagnostics[0].severity == p2e::Severity::Error && too.diagnostics[0].asset);
}

void telemetryTests(const fs::path& dir)
{
    p2e::Capture c;
    c.feed("[   1.0] P2E build abc123");
    c.feed("[   2.0] P2E mem image=100 heap_high=2172/524288 stack_used=5104/131072\r");
    c.feed("P2E perf v=1 frame=60 scene=0 frames=60 frame_avg_us=16684 work_avg_us=5000 junk=x later=7");
    c.feed("P2E perf v=2 frame=120");          // a newer format is not guessed at
    c.feed("P2E perf v=1 frames=60");          // no frame number
    c.feed("something else entirely");
    c.feed("P2E ERROR out of cheese\n");
    CHECK(c.build == "abc123" && c.error == "out of cheese");
    CHECK(c.memory.get("heap_high") == 2172u && c.memory.get("heap_high_limit") == 524288u && c.memory.get("image") == 100u);
    CHECK(c.perf.size() == 1 && c.perf[0].get("frame_avg_us") == 16684u && c.perf[0].get("later") == 7u);
    CHECK(!c.perf[0].get("junk") && !c.perf[0].get("vsync_us"));
    for (std::size_t i = 0; i < p2e::Capture::kMaxSamples + 5; i++) c.feed("P2E perf v=1 frame=" + std::to_string(i));
    CHECK(c.perf.size() == p2e::Capture::kMaxSamples && c.dropped == 6);

    // Measured trouble is reported per scene, against the profile's frame rate.
    p2e::CookResult cooked;
    cooked.scenes = {{0, "scenes/a.p2scene", {}}, {3, "scenes/b.p2scene", {}}};
    p2e::Capture slow;
    slow.feed("P2E perf v=1 frame=60 scene=0 late=0 work_p95_us=5000");
    slow.feed("P2E perf v=1 frame=120 scene=3 late=2 work_p95_us=21000");
    const auto measured = p2e::checkMeasured(p2e::budgetPreset("balanced3d"), slow, cooked);
    CHECK(measured.size() == 1 && measured[0].scene == "scenes/b.p2scene" && measured[0].text.find("21.0 ms") != std::string::npos);
    CHECK(p2e::checkMeasured(p2e::budgetPreset("large3d"), slow, cooked).size() == 1); // 30 FPS: still late twice

    // Following a log: partial lines wait, and a rewritten file starts over.
    const fs::path log = dir / "emulog.txt";
    p2e::Capture live;
    p2e::LogTail tail;
    tail.open(log, fs::file_time_type::min());
    tail.poll(live);
    CHECK(live.perf.empty());
    p2e::writeFileAtomic(log, "P2E perf v=1 frame=60\nP2E perf v=1 fra");
    tail.poll(live);
    CHECK(live.perf.size() == 1);
    p2e::writeFileAtomic(log, "P2E perf v=1 frame=60\nP2E perf v=1 frame=120\n");
    tail.poll(live);
    CHECK(live.perf.size() == 2);
    p2e::writeFileAtomic(log, "P2E perf v=1 frame=7\n");
    tail.poll(live);
    CHECK(live.perf.size() == 1 && live.perf[0].get("frame") == 7u);
    // A log from before the launch belongs to another run.
    p2e::Capture stale;
    tail.open(log, fs::file_time_type::clock::now() + std::chrono::hours(1));
    tail.poll(stale);
    CHECK(stale.perf.empty());

    // A minimal 32-bit MIPS ELF with .text, .data and .bss section headers.
    std::string elf(52 + 4 * 40, '\0');
    const auto put = [&](std::size_t at, std::uint32_t v, int width) {
        for (int i = 0; i < width; i++) elf[at + i] = static_cast<char>(v >> (8 * i));
    };
    std::memcpy(elf.data(), "\x7f" "ELF\x01\x01\x01", 7);
    put(18, 8, 2);
    put(32, 52, 4);
    put(46, 40, 2);
    put(48, 4, 2);
    const std::uint32_t sections[3][3] = {{1, 6, 1000}, {1, 3, 200}, {8, 3, 3000}}; // type, flags, size
    for (int i = 0; i < 3; i++) {
        const std::size_t at = 52 + (i + 1) * 40;
        put(at + 4, sections[i][0], 4);
        put(at + 8, sections[i][1], 4);
        put(at + 20, sections[i][2], 4);
    }
    const auto footprint = p2e::elfFootprint(elf);
    CHECK(footprint && footprint->text == 1000 && footprint->data == 200 && footprint->bss == 3000);
    CHECK(!p2e::elfFootprint("not an elf") && !p2e::elfFootprint(elf.substr(0, 100)));
    std::size_t total = 0;
    for (const auto& e : p2e::eeLayout(footprint)) total += e.bytes;
    CHECK(total == p2e::kEeBytes);
    CHECK(!p2e::checkEeReserve(p2e::budgetPreset("2d"), *footprint));
    CHECK(p2e::checkEeReserve(p2e::budgetPreset("2d"), {0, 0, 31u * 1024 * 1024}));
}
