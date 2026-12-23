#pragma once

#include "openvlsilib/implementation.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace openvlsi {

// Builds the process argument vector passed to the openvlsi-openroad helper
// for one physical stage of an implementation run.
//
// `arguments.front()` is `helperPath`; the remaining entries are the helper's
// stage command line (`<stage> [options...]`, parsed by
// openroad_sdk/include/openvlsi_openroad/worker_args.hpp). File options are
// absolute paths under `runDirectory`, and repeatable options (pins, macros,
// liberty files, fill cells) keep configuration/platform order.
//
// The builder is deterministic and depends only on the run configuration, the
// resolved platform, project database units, the run directory, and the helper
// path. It is exposed so the doctest suite can round-trip core-generated
// arguments through the helper's pure argument parser without building the
// OpenROAD SDK; callers that want to execute stages should keep using
// executeImplementationRun.
std::vector<std::string> implementationOpenRoadStageArguments(const ImplementationRun &run,
                                                              const ImplementationPlatform &platform,
                                                              const DatabaseUnits &units,
                                                              const std::filesystem::path &runDirectory,
                                                              const std::filesystem::path &helperPath,
                                                              ImplementationStage stage);

} // namespace openvlsi
