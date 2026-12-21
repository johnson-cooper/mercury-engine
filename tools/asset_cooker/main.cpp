// p2cook: command-line front end for the cooker.
//   p2cook new <folder> <name> [platformer|firstperson|gameplay|arena|rpg|racing|benchmark]
//   p2cook racetrack <project.p2proj>          rebuild a racing project's circuit
//   p2cook cook <project.p2proj> <out/GAME.PAK> [scene]
//   p2cook budget <project.p2proj> [scene]     exit 1 if something cannot fit
//   p2cook ps2yaml <project.p2proj> <staged.yaml> <out/ps2.yaml>   the build file of an export
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <string_view>

#include "budget.hpp"
#include "cook.hpp"
#include "package.hpp"
#include "staging.hpp"
#include "server_export.hpp"

namespace {

// argv[0] can be a bare name when the cooker is launched through PATH.
std::filesystem::path toolDirectory(const char* executable)
{
    namespace fs = std::filesystem;
    const fs::path invoked(executable);
    if (invoked.has_parent_path())
        return fs::canonical(invoked).parent_path();
    const char* path = std::getenv("PATH");
    std::string_view dirs = path ? path : "";
#ifdef _WIN32
    constexpr char separator = ';';
#else
    constexpr char separator = ':';
#endif
    for (;;) {
        const auto end = dirs.find(separator);
        auto candidate = fs::path(dirs.substr(0, end)) / invoked;
#ifdef _WIN32
        if (!candidate.has_extension()) candidate += ".exe";
#endif
        if (fs::is_regular_file(candidate)) return fs::canonical(candidate).parent_path();
        if (end == std::string_view::npos) break;
        dirs.remove_prefix(end + 1);
    }
    throw std::runtime_error("Could not locate p2cook's host tools.");
}

void printBudget(const p2e::BudgetReport& r)
{
    std::printf("GS textures  %7zu KiB + %zu KiB palettes of %u KiB (largest scene)\n", r.textureBytes / 1024, r.clutBytes / 1024, P2E_GS_TEXTURE_BYTES / 1024);
    if (r.sectorTextureBytes) std::printf("             %7zu KiB more for its sector slots\n", r.sectorTextureBytes / 1024);
    std::printf("SPU2 samples %7zu KiB of %u KiB\n", r.soundBytes / 1024, P2E_SPU_SAMPLE_BYTES / 1024);
    std::printf("Loaded data  %7zu KiB of %u KiB (resident and the largest scene)\n", r.loadedBytes / 1024, P2E_MAX_PAK_BYTES / 1024);
    std::printf("GAME.PAK     %7zu KiB, %zu KiB of it streamed\n", r.pakBytes / 1024, r.streamedBytes / 1024);
    std::printf("Scene arena  %7zu KiB of %u KiB\n", r.arenaBytes / 1024, P2E_ARENA_BYTES / 1024);
    if (r.particles)
        std::printf("Particles    %7u of %u in %u of %u emitters (the maxima of one scene)\n", r.particles, P2E_MAX_PARTICLES,
                    r.emitters, P2E_MAX_EMITTERS);
    std::printf("\nFirst frame of each scene (calculated):\n");
    for (const auto& s : r.scenes)
        std::printf("  %-36s %6u tris in view, %5u quads, %4u texture switches, %.1f screens of 2D\n", s.path.c_str(), s.visibleTriangles,
                    s.quads, s.textureSwitches, s.overdraw);
    for (const auto& s : r.scenes) {
        if (s.sectors.empty()) continue;
        std::printf("\nSectors of %s: %d slots of %zu KiB and %zu KiB of GS memory, beside %zu KiB resident,\n"
                    "%zu KiB of the scene and %zu KiB of its textures\n",
                    s.path.c_str(), s.sectorSlots, s.slotBytes / 1024, s.slotTextureBytes / 1024, r.residentBytes / 1024,
                    s.groupBytes / 1024, s.sceneTextureBytes / 1024);
        for (const auto& sector : s.sectors)
            std::printf("  %-36s %7zu KiB, %5zu KiB of textures\n", sector.name.c_str(), sector.bytes / 1024, sector.textureBytes / 1024);
    }
    for (const auto& d : r.diagnostics) {
        const char* kind = d.severity == p2e::Severity::Error ? "error" : d.severity == p2e::Severity::Warning ? "warning" : "advice";
        std::printf("%s: %s\n", kind, d.text.c_str());
    }
}

// A game folder, or with a name ending in .iso a disc image. The ELF is built by
// PS2Build and must contain this project's scripts; the editor does both.
void exportGame(const std::filesystem::path& projectFile, std::filesystem::path out, const std::filesystem::path& elf,
                const std::filesystem::path& unstrippedElf = {})
{
    const p2e::Project project = p2e::loadProject(projectFile);
    const p2e::CookResult r = p2e::cook(project, p2e::loadScene(project, ""), nullptr, "");
    for (const auto& w : r.warnings) std::fprintf(stderr, "warning: %s\n", w.c_str());
    for (const auto& b : r.blockers) std::fprintf(stderr, "error: %s\n", b.c_str());
    if (!r.blockers.empty()) throw std::runtime_error("The project exceeds PS2 limits; nothing was exported.");
    P2ePakHeader header;
    std::memcpy(&header, r.pak.data(), sizeof header);
    p2e::verifyExportElf(elf, header.version, header.required_modules);
    if (!unstrippedElf.empty()) p2e::verifyExportElf(unstrippedElf, header.version, header.required_modules);
    if (std::filesystem::is_directory(project.root / "scripts") && !r.behaviours.empty())
        std::printf("note: %s must have been built with the scripts of this project.\n", elf.string().c_str());

    std::string extension = out.extension().string();
    for (char& c : extension) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const bool iso = extension == ".iso";
    p2e::GamePackage game{elf, {}, project.name, p2e::findSdkNotices()};
    game.unstrippedElf = unstrippedElf;
    game.network = (project.features & p2e::kFeatureNetwork) != 0;
    if (game.network && std::filesystem::is_regular_file(project.root / "network.cfg"))
        game.networkFile = project.root / "network.cfg";
    if (game.notices.empty()) std::fprintf(stderr, "warning: PS2SDK license text not found; see LICENSES.TXT.\n");
    game.pak = iso ? std::filesystem::path(out).concat(".pak.tmp") : out / "GAME.PAK";
    if (game.pak.has_parent_path()) std::filesystem::create_directories(game.pak.parent_path());
    p2e::writeFileAtomic(game.pak, std::string(r.pak.begin(), r.pak.end()));
    if (iso) {
        p2e::exportIso(game, out);
        std::filesystem::remove(game.pak);
    } else {
        p2e::exportFolder(game, out);
    }
    std::printf("exported %s\n", out.string().c_str());
}

} // namespace

int main(int argc, char** argv)
{
    try {
        if ((argc == 4 || argc == 5) && !std::strcmp(argv[1], "new")) {
            if (argc == 4) p2e::createProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "platformer")) p2e::createPlatformerProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "firstperson")) p2e::createFirstPersonProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "gameplay")) p2e::createGameplayProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "benchmark")) p2e::createBenchmarkProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "arena")) p2e::createArenaProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "rpg")) p2e::createRpgProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "racing")) p2e::createRacingProject(argv[2], argv[3]);
            else throw std::runtime_error("Unknown template. Available: platformer, firstperson, gameplay, arena, rpg, racing, benchmark");
            return 0;
        }
        if (argc == 3 && !std::strcmp(argv[1], "racetrack")) {
            p2e::rebuildRacingTrack(argv[2]);
            return 0;
        }
        if ((argc == 4 || argc == 5) && !std::strcmp(argv[1], "cook")) {
            const p2e::Project project = p2e::loadProject(argv[2]);
            const std::string path = argc == 5 ? argv[4] : "";
            const p2e::CookResult r = p2e::cook(project, p2e::loadScene(project, path), nullptr, path);
            for (const auto& w : r.warnings) std::fprintf(stderr, "warning: %s\n", w.c_str());
            for (const auto& b : r.blockers) std::fprintf(stderr, "error: %s\n", b.c_str());
            if (!r.blockers.empty()) return 1;
            p2e::writeFileAtomic(argv[3], std::string(r.pak.begin(), r.pak.end()));
            for (const auto& a : r.assets) std::printf("%8zu  %s\n", a.bytes, a.name.c_str());
            std::printf("%8zu  total\n", r.pak.size());
            return 0;
        }
        if ((argc == 3 || argc == 4) && !std::strcmp(argv[1], "budget")) {
            const p2e::Project project = p2e::loadProject(argv[2]);
            const std::string path = argc == 4 ? argv[3] : "";
            const p2e::CookResult r = p2e::cook(project, p2e::loadScene(project, path), nullptr, path);
            for (const auto& w : r.warnings) std::printf("warning: %s\n", w.c_str());
            const p2e::BudgetReport report = p2e::analyzeBudget(project, r);
            printBudget(report);
            return report.fits() ? 0 : 1;
        }
        if (argc == 5 && !std::strcmp(argv[1], "ps2yaml")) {
            const p2e::Project project = p2e::loadProject(argv[2]);
            p2e::writeFileAtomic(argv[4], p2e::stagedBuildFile(p2e::readFile(argv[3]), project.features,
                                                                        (project.features & p2e::kFeatureNetwork) && p2e::networkRace(project)));
            return 0;
        }
        if (argc == 4 && !std::strcmp(argv[1], "export-server")) {
            p2e::exportServer(p2e::loadProject(argv[2]), argv[3], toolDirectory(argv[0]));
            std::printf("exported dedicated server to %s\n", argv[3]);
            return 0;
        }
        if ((argc == 6 || argc == 8) && !std::strcmp(argv[1], "export") && !std::strcmp(argv[4], "--elf") &&
            (argc == 6 || !std::strcmp(argv[6], "--unstripped"))) {
            exportGame(argv[2], argv[3], argv[5], argc == 8 ? std::filesystem::path(argv[7]) : std::filesystem::path());
            return 0;
        }
        std::fprintf(stderr, "usage: p2cook new <folder> <name> [platformer|firstperson|gameplay|arena|rpg|racing|benchmark]\n"
                             "       p2cook racetrack <project.p2proj>\n"
                             "       p2cook cook <project.p2proj> <GAME.PAK> [scene]\n"
                             "       p2cook budget <project.p2proj> [scene]\n"
                             "       p2cook export <project.p2proj> <folder or .iso> --elf <game.elf> [--unstripped <debug.elf>]\n"
                             "       p2cook export-server <project.p2proj> <folder>\n"
                             "       p2cook ps2yaml <project.p2proj> <staged.yaml> <ps2.yaml>\n"
                             "Export requires a prebuilt PS2 ELF with the matching PAK version, features and project scripts.\n");
        return 2;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
