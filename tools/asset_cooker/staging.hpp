// The PS2Build file of an export.
#pragma once

#include <string>

#include "project.hpp"

namespace p2e {

// runtime/ps2/staged.yaml with the modules of disabled features left out
// (docs/BUILD_SYSTEM.md). `features` is a mask of Feature bits. Throws if the
// template no longer holds what has to change. `race` is a network client of the racing game: its
// sources replace the arena's (see networkRace).
std::string stagedBuildFile(std::string yaml, unsigned features, bool race = false);
// Whether the project's startup scene is a networked race (vehicles, all driven by a script): what the
// console's network client looks at to be the race's client rather than the arena's.
bool networkRace(const Project& project);

} // namespace p2e
