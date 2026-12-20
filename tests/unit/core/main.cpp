// p2e_tests [area]: runs one area, or all of them.
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>

#include "areas.hpp"
#include "harness.hpp"

namespace {

struct Area {
    const char* name;
    void (*run)(const fs::path&);
};

// CMakeLists.txt registers one ctest test per name: keep the two lists together.
const Area kAreas[] = {
    {"document", documentTests},   {"audio", audioTests},         {"platformer", platformerTests},
    {"firstperson", firstPersonTests}, {"gltf", gltfTests},       {"textures", textureTests},
    {"gameplay", gameplayTests},   {"sample", sampleTests},       {"prefabs", prefabTests},
    {"budgets", budgetTests},      {"telemetry", telemetryTests}, {"scale", scaleTests},
    {"streaming", streamingTests}, {"golden", goldenTests}, {"text", textTests},
    {"replay", replayTests}, {"roundtrip", roundTripTests},
    {"collision", collisionTests}, {"actors", actorTests}, {"skinning", skinningTests}, {"animation", animationTests},
    {"atlas", atlasTests},         {"sectors", sectorTests},     {"particles", particleTests},
    {"sky", skyTests},           {"decals", decalTests},   {"ui", uiTests}, {"vehicles", vehicleTests},
};

} // namespace

int main(int argc, char** argv)
{
    bool found = false;
    for (const Area& area : kAreas) {
        if (argc > 1 && std::strcmp(argv[1], area.name)) continue;
        found = true;
        const fs::path dir = fs::temp_directory_path() / ("p2e-test-" + p2e::idToString(p2e::newId()));
        try {
            fs::create_directories(dir);
            area.run(dir);
        } catch (const std::exception& e) {
            std::printf("FAIL %s threw: %s\n", area.name, e.what());
            checkState.failures++;
        }
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    if (!found) {
        std::printf("unknown area: %s\n", argv[1]);
        return 2;
    }
    return checkResult();
}
