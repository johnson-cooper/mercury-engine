// The PS2Build file of an export.
#pragma once

#include <string>

namespace p2e {

// runtime/ps2/staged.yaml with the modules of disabled features left out
// (docs/BUILD_SYSTEM.md). `features` is a mask of Feature bits. Throws if the
// template no longer holds what has to change.
std::string stagedBuildFile(std::string yaml, unsigned features);

} // namespace p2e
