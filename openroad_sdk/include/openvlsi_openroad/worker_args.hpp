#pragma once

#include "openvlsi_openroad/types.hpp"

#include <string>
#include <vector>

namespace openvlsi::openroad {

// Pure argument parsing for the openvlsi-openroad stage commands.
//
// The parser lives outside worker_main.cpp and depends only on types.hpp so
// the core library and the doctest suite can verify the helper's argument
// contract without building the pinned OpenROAD SDK. The command-line surface
// is unchanged: `openvlsi-openroad <stage> [options]`.
//
// Parse failures use exit code 2 (usage error). Runtime or engine failures in
// the helper use exit code 1.

inline constexpr int kWorkerUsageExitCode = 2;

struct StageArgsParseResult {
    bool ok = false;
    int exitCode = 0;
    StageJob job;
    // Message for stderr when ok is false.
    std::string error;
};

// Parses a stage name ("floorplan", "placement", "cts", "routing", "final").
// Returns false for unknown names.
bool parseWorkerStage(const std::string &text, Stage &stage);

// True when `side` is one of left, right, top, bottom.
bool validPinSide(const std::string &side);

// True for the OpenROAD macro orientations r0, r90, r180, r270, mx, my, mx90,
// and my90. Matching is case-insensitive; the stored value is not rewritten.
bool validMacroOrientation(const std::string &orientation);

// Parses `[stage, options...]`, i.e. argv without the program name.
//
// Relative file options are resolved against `--run-dir` and lexically
// normalized, matching the helper's historical behaviour. `--run-dir` itself
// is required and made absolute. Unknown stages/options, missing values,
// malformed numbers, invalid pin sides, and invalid macro orientations return
// ok=false with exitCode=2 and a diagnostic message.
StageArgsParseResult parseStageArgs(const std::vector<std::string> &args);

} // namespace openvlsi::openroad
