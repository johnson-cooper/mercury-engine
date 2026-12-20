// The areas of p2e_tests. Each uses the directory it is given and may leave files there.
#pragma once

#include <filesystem>

void documentTests(const std::filesystem::path& dir);
void audioTests(const std::filesystem::path& dir);
void platformerTests(const std::filesystem::path& dir);
void actorTests(const std::filesystem::path& dir);
void firstPersonTests(const std::filesystem::path& dir);
void gltfTests(const std::filesystem::path& dir);
void textureTests(const std::filesystem::path& dir);
void gameplayTests(const std::filesystem::path& dir);
void sampleTests(const std::filesystem::path& dir);
void prefabTests(const std::filesystem::path& dir);
void budgetTests(const std::filesystem::path& dir);
void telemetryTests(const std::filesystem::path& dir);
void scaleTests(const std::filesystem::path& dir);
void streamingTests(const std::filesystem::path& dir);
void textTests(const std::filesystem::path& dir);
void goldenTests(const std::filesystem::path& dir);
void replayTests(const std::filesystem::path& dir);
void roundTripTests(const std::filesystem::path& dir);
void collisionTests(const std::filesystem::path& dir);
void skinningTests(const std::filesystem::path& dir);
void animationTests(const std::filesystem::path& dir);
void atlasTests(const std::filesystem::path& dir);
void sectorTests(const std::filesystem::path& dir);
void particleTests(const std::filesystem::path& dir);
void skyTests(const std::filesystem::path& dir);
void decalTests(const std::filesystem::path& dir);
void uiTests(const std::filesystem::path& dir);
void vehicleTests(const std::filesystem::path& dir);
