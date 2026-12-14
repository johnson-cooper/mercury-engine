// p2cook: command-line front end for the cooker.
//   p2cook new <folder> <name> [platformer|firstperson]
//   p2cook cook <project.p2proj> <out/GAME.PAK>
#include <cstdio>
#include <cstring>
#include <exception>
#include <stdexcept>

#include "cook.hpp"

int main(int argc, char** argv)
{
    try {
        if ((argc == 4 || argc == 5) && !std::strcmp(argv[1], "new")) {
            if (argc == 4) p2e::createProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "platformer")) p2e::createPlatformerProject(argv[2], argv[3]);
            else if (!std::strcmp(argv[4], "firstperson")) p2e::createFirstPersonProject(argv[2], argv[3]);
            else throw std::runtime_error("Unknown template. Available: platformer, firstperson");
            return 0;
        }
        if (argc == 4 && !std::strcmp(argv[1], "cook")) {
            const p2e::Project project = p2e::loadProject(argv[2]);
            const p2e::CookResult r = p2e::cook(project, p2e::loadScene(project));
            for (const auto& w : r.warnings) std::fprintf(stderr, "warning: %s\n", w.c_str());
            for (const auto& b : r.blockers) std::fprintf(stderr, "error: %s\n", b.c_str());
            if (!r.blockers.empty()) return 1;
            p2e::writeFileAtomic(argv[3], std::string(r.pak.begin(), r.pak.end()));
            for (const auto& a : r.assets) std::printf("%8zu  %s\n", a.bytes, a.name.c_str());
            std::printf("%8zu  total\n", r.pak.size());
            return 0;
        }
        std::fprintf(stderr, "usage: p2cook new <folder> <name> [platformer|firstperson] | p2cook cook <project.p2proj> <GAME.PAK>\n");
        return 2;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
