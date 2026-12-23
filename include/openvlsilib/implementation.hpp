#pragma once

#include "openvlsilib/core.hpp"
#include "openvlsilib/packages.hpp"
#include "openvlsilib/process.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace openvlsi {

const char *implementationStageName(ImplementationStage stage);
std::optional<ImplementationStage> parseImplementationStage(const std::string &text);
const char *implementationStatusName(ImplementationStatus status);
std::optional<ImplementationStatus> parseImplementationStatus(const std::string &text);
const char *implementationStageStatusName(ImplementationStageStatus status);
std::optional<ImplementationStageStatus> parseImplementationStageStatus(const std::string &text);
std::vector<ImplementationStage> implementationStages();

nlohmann::ordered_json implementationRunJson(const ImplementationRun &run);
ImplementationRun implementationRunFromJson(const nlohmann::ordered_json &document);
std::string serializeImplementationRun(const ImplementationRun &run);
ImplementationRun deserializeImplementationRun(const std::string &text);

// Stable filename stem for impl/<stem>.ovimpl and build/impl/<stem>/.
std::string implementationRunStem(const ImplementationRun &run);

struct ImplementationTool {
    std::string name;
    std::filesystem::path path;
    std::string source;
};

struct ImplementationToolchain {
    // The OpenROAD Tcl binary, only used to launch the interactive GUI and
    // timing reports. Physical stages run through openvlsiOpenRoad below.
    ImplementationTool openroad;
    // The C++ OpenROAD helper. It is required by the physical stages; the
    // Tcl backend is no longer a fallback.
    ImplementationTool openvlsiOpenRoad;
    ImplementationTool yosys;
    ImplementationTool klayout;

    bool ready() const;
    std::vector<std::string> missing() const;
};

ImplementationToolchain discoverImplementationToolchain();
nlohmann::ordered_json implementationToolchainJson(const ImplementationToolchain &toolchain);

// Discovers the C++ OpenROAD helper used for physical stages and ODB-backed
// previews/heat maps. Physical stages fail without it; returns an empty
// optional when unavailable.
std::optional<std::filesystem::path> findOpenRoadHelper();

// Resolved physical data for one package stack. Paths are absolute after
// resolution so generated scripts do not depend on the current directory.
struct ImplementationPlatform {
    std::string pdk;
    std::string stack;
    std::string engine = "openroad";
    std::string synthesis = "yosys";
    std::string site;
    std::filesystem::path techLef;
    std::filesystem::path cellLef;
    std::filesystem::path gds;
    // Optional KLayout LEF/DEF layer map. Without it the DEF reader assigns
    // sequential layer numbers that do not match the PDK's GDS numbering.
    std::filesystem::path gdsLayerMap;
    // Standard-cell GDS decks merged into the final stream. A package may
    // provide one merged file; ORFS platform fallbacks may provide one file
    // per standard-cell master.
    std::vector<std::filesystem::path> gdsFiles;
    std::map<std::string, std::vector<std::filesystem::path>> liberty;
    std::vector<std::string> ioHorizontalLayers;
    std::vector<std::string> ioVerticalLayers;
    std::string routingMinLayer;
    std::string routingMaxLayer;
    std::filesystem::path tapcellScript;
    std::filesystem::path pdnScript;
    std::filesystem::path rcScript;
    std::filesystem::path rcxRules;
    std::vector<std::string> fillCells;
};

// Resolves the package/stack implementation contract. Diagnostics are filled
// with actionable errors instead of throwing for missing optional data.
ImplementationPlatform resolveImplementationPlatform(const PackageSpec &package, const std::string &stack,
                                                     std::vector<Diagnostic> &diagnostics);
nlohmann::ordered_json implementationPlatformJson(const ImplementationPlatform &platform);

std::vector<Diagnostic> validateImplementationConfig(const Project &project, const ImplementationConfig &config);

ObjectId createImplementationRun(Project &project, ImplementationConfig config);
void removeImplementationRun(Project &project, ObjectId runId);
ImplementationRun *findImplementationRun(Project &project, ObjectId runId);
const ImplementationRun *findImplementationRun(const Project &project, ObjectId runId);
ImplementationRun *findImplementationRun(Project &project, const std::string &name);
const ImplementationRun *findImplementationRun(const Project &project, const std::string &name);

struct ImplementationPreparation {
    bool ready = false;
    std::filesystem::path runDirectory;
    std::filesystem::path manifestPath;
    std::vector<std::filesystem::path> scripts;
    std::vector<std::string> rtlFiles;
    std::vector<Diagnostic> diagnostics;
};

// Creates build/impl/<run>/ with config snapshots, copied RTL sources, a Yosys
// synthesis script, and one OpenROAD Tcl script per physical stage. This step
// does not execute any external tool.
ImplementationPreparation prepareImplementationRun(Project &project, ImplementationRun &run,
                                                   const ImplementationPlatform &platform,
                                                   const std::filesystem::path &projectRoot);

// Hash used to detect whether a run's inputs/configuration changed.
std::string implementationConfigHash(const ImplementationConfig &config);

// Applies edited configuration values and invalidates checkpoints from
// `invalidateFrom` onward. The config hash is refreshed so a subsequent stage
// run does not reset the whole run.
// Returns true when configuration changed and affected checkpoints were invalidated.
// When nothing changed and forceInvalidate is false, leaves checkpoints and hash untouched (returns false).
// Minimum invalidation stage is computed from the config diff in core (pins/macros/die changes require floorplan).
bool updateImplementationConfig(ImplementationRun &run, ImplementationConfig config,
                                ImplementationStage invalidateFrom, bool forceInvalidate = false);

// Relative path (from the run directory) of the generated driver script for a
// stage. Returns an empty string for the pseudo-stage `created`.
std::string implementationStageScriptRelativePath(ImplementationStage stage);
// Relative path (from the run directory) of the merged process log for a
// stage. Returns an empty string for the pseudo-stage `created`.
std::string implementationStageLogRelativePath(ImplementationStage stage);
// Technology mapping converts the generic synthesized netlist into a netlist
// built from standard cells. Export writes these run-relative files.
std::string implementationTechnologyMapScriptRelativePath();
std::string implementationTechnologyMapLogRelativePath();
std::string implementationMappedNetlistRelativePath();

// Top-level pin list resolved from a run's netlist/RTL sources. `ok` is false
// and `error` explains why when no source can be read or parsed, so callers can
// show a specific status instead of treating a failed read as an empty design.
struct ImplementationTopPins {
    bool ok = false;
    std::vector<std::string> pins;
    std::string error;
};

// Returns the top-level pin names of an implementation run. Reads the mapped
// netlist when present, then prepared RTL sources, then the configured
// `config.sources` and source cells. Multi-bit ports are flattened to name[0],
// name[1], ... in declaration order. Read and parse failures are returned in
// `error` rather than silently producing an empty pin list.
ImplementationTopPins implementationTopLevelPins(const Project &project, const ImplementationRun &run,
                                                 const std::filesystem::path &projectRoot);

// Memoization state for repeated top-level pin lookups (for example GUI
// refreshes). `key` covers every input the lookup reads: project root, run
// identity and directory, configured top module, mapped-netlist path with its
// modification time and size, the prepared rtl/ file list with modification
// times and sizes, configured source paths with modification times and sizes,
// and configured source-cell ids with a hash of their SystemVerilog text.
// Failed lookups are cached under the same key; any input change invalidates
// the entry. The cache is owned by one caller and is not shared between
// threads.
struct ImplementationTopPinsCache {
    std::string key;
    ImplementationTopPins result;
    // True when the most recent cached call returned `result` without reading
    // or parsing any source; false when it recomputed the result.
    bool hit = false;
};

// Cached variant of implementationTopLevelPins(). A null cache behaves like
// the uncached call. The key is recomputed from filesystem metadata and
// in-memory source cells only, so a hit does not re-read or re-parse RTL.
ImplementationTopPins implementationTopLevelPins(const Project &project, const ImplementationRun &run,
                                                 const std::filesystem::path &projectRoot,
                                                 ImplementationTopPinsCache *cache);

// Builds a deterministic pin placement list from ordered GUI rows. Rows with
// an empty pin name or an empty/unknown side (Auto) are skipped; duplicate pins
// keep their first valid occurrence. Output is grouped by side in left, right,
// top, bottom order and preserves the row order within each side.
std::vector<ImplementationPinPlacement>
orderImplementationPinPlacements(const std::vector<ImplementationPinPlacement> &rows);

// Canonical persisted ordering for pin placements. Rows whose side is `left`,
// `right`, `top`, or `bottom` are grouped in that order; rows with any other
// side (including empty/Auto) follow in their original relative order. The
// order within each group is preserved. Unlike orderImplementationPinPlacements,
// which filters GUI rows by dropping unset, unknown-side, and duplicate rows,
// this keeps every row so validation still reports empty names, unknown sides,
// and duplicates, and so cross-side ordering alone never changes the result.
// Idempotent. Cross-side order is not significant; within-side order is the
// placement order.
std::vector<ImplementationPinPlacement>
canonicalizeImplementationPinPlacements(const std::vector<ImplementationPinPlacement> &rows);

// Semantic pin placement equality: both lists are canonicalized first, so the
// relative order of pins on different sides is ignored while each pin's side
// and the order of pins within each side are significant. Because
// canonicalization keeps every row, duplicate and unknown-side rows also take
// part in the comparison.
bool implementationPinPlacementsEqual(const std::vector<ImplementationPinPlacement> &left,
                                      const std::vector<ImplementationPinPlacement> &right);

// CLI merge semantics for `--pin`: when `clear` is true existing placements are
// removed first regardless of option order. Each update then changes the side
// of an existing placement in place (keeping its position within its side) or
// appends a new placement; repeated updates for the same pin are last-wins. The
// stored list is canonicalized with canonicalizeImplementationPinPlacements().
void applyImplementationPinUpdates(ImplementationConfig &config,
                                   const std::vector<ImplementationPinPlacement> &updates, bool clear);

// Full replacement semantics for MCP `pins` and GUI Apply: existing placements
// are discarded and the supplied list is stored in canonical order, preserving
// the supplied order within each side. Duplicate pins and unknown sides are
// retained so validateImplementationConfig() rejects them instead of silently
// rewriting the configuration.
void replaceImplementationPinPlacements(ImplementationConfig &config,
                                        const std::vector<ImplementationPinPlacement> &pins);

// Macro placement counterparts of the pin helpers. Macro placement order is
// significant exactly as supplied (floorplan fixes macro instances in
// configuration order), so no reordering is applied and duplicate or invalid
// entries are retained for validateImplementationConfig().
void applyImplementationMacroUpdates(ImplementationConfig &config,
                                     const std::vector<ImplementationMacroPlacement> &updates, bool clear);
void replaceImplementationMacros(ImplementationConfig &config,
                                 const std::vector<ImplementationMacroPlacement> &macros);

struct ImplementationProgress {
    ImplementationStage stage = ImplementationStage::created;
    ImplementationStageStatus status = ImplementationStageStatus::pending;
    std::string message;
};

// Callbacks let the CLI persist intermediate states and the GUI update its
// phase tabs without making openvlsilib depend on either frontend.
struct ImplementationExecutionOptions {
    ImplementationStage from = ImplementationStage::synthesis;
    ImplementationStage to = ImplementationStage::final;
    ProcessCancellation *cancellation = nullptr;
    std::function<void(const ImplementationProgress &)> progress;
    std::function<void(const std::string &)> log;
    // Invoked after every persisted state transition. The caller may save the
    // project so an interrupted run leaves recoverable stage checkpoints.
    std::function<void(const ImplementationRun &)> changed;
    // Rebuild the generated configuration, RTL snapshots, and stage scripts
    // before executing. Safe to leave enabled; scripts are deterministic.
    bool prepare = true;
    // Reset the requested stage and every later stage before running so stale
    // downstream checkpoints are not reported as current.
    bool resetDownstream = true;
};

struct ImplementationExecutionResult {
    bool success = false;
    bool cancelled = false;
    ImplementationStage completedStage = ImplementationStage::created;
    std::vector<Diagnostic> diagnostics;
};

// Executes the generated Yosys/OpenROAD stage scripts synchronously. Tool
// versions, stage timestamps, artifacts, and OpenROAD metrics are recorded on
// the run. The caller owns persistence through `changed`.
ImplementationExecutionResult executeImplementationRun(Project &project, ImplementationRun &run,
                                                       const ImplementationPlatform &platform,
                                                       const std::filesystem::path &projectRoot,
                                                       const ImplementationExecutionOptions &options = {});

struct ImplementationMapResult {
    bool success = false;
    std::string error;
    std::filesystem::path netlist;
};

// Writes scripts/01-techmap.ys from the run's RTL snapshot and the platform
// Liberty files. Returns an empty path when the inputs are unavailable.
std::filesystem::path writeTechnologyMapScript(const ImplementationRun &run, const ImplementationPlatform &platform,
                                               const std::filesystem::path &projectRoot);

// Maps the generic synthesized netlist to the platform standard cells with
// Yosys (dfflibmap/abc) and records synth/2_tech_map.v on the run. An optional
// destination receives a copy of the mapped netlist.
ImplementationMapResult mapImplementationRun(ImplementationRun &run, const ImplementationPlatform &platform,
                                             const std::filesystem::path &projectRoot,
                                             const std::filesystem::path &destination = {},
                                             const std::function<void(const std::string &)> &log = {},
                                             ProcessCancellation *cancellation = nullptr);

// Returns the bounded tail of a stage log. Missing logs return an empty string.
std::string readImplementationLog(const ImplementationRun &run, const std::filesystem::path &projectRoot,
                                  ImplementationStage stage, std::size_t maximumBytes = 64 * 1024);

// Sends SIGTERM to the process recorded in build/impl/<run>/run.pid. Returns
// false and fills `error` when no process is recorded or signalling fails.
bool cancelImplementationRun(const ImplementationRun &run, const std::filesystem::path &projectRoot,
                             std::string &error);

struct ImplementationLayoutImport {
    ObjectId layout = 0;
    std::filesystem::path referencePath;
    std::vector<Diagnostic> diagnostics;
};

// Imports the final GDS/OASIS stream as a flattened, read-only digital device
// cell. When a final DEF checkpoint exists, its top-level pins and pin nets are
// copied onto the device so procedural and manual layouts can reference them.
// `replace` reuses the layout previously produced by this run instead of
// creating another cell.
ImplementationLayoutImport importImplementationLayout(Project &project, ImplementationRun &run,
                                                      const PackageSpec &package,
                                                      const std::filesystem::path &projectRoot,
                                                      const std::string &layoutName = {}, bool replace = false);

struct ImplementationGdsExport {
    bool success = false;
    std::filesystem::path path;
    std::filesystem::path logPath;
    std::filesystem::path defPath;
    std::vector<std::string> missingCells;
    std::vector<std::string> emptyCells;
    std::vector<Diagnostic> diagnostics;
    std::string error;
};

// Streams the newest physical checkpoint (final DEF when present) to GDSII.
// The DEF routing and standard-cell instances are merged with the platform's
// standard-cell GDS decks through KLayout. The default output is
// build/impl/<run>/final/6_final.gds. Missing KLayout or standard-cell GDS
// decks produce an explicit error instead of silently writing an incomplete
// abstract-only file.
ImplementationGdsExport exportImplementationGds(ImplementationRun &run, const ImplementationPlatform &platform,
                                                const std::filesystem::path &projectRoot,
                                                const std::filesystem::path &output = {});

} // namespace openvlsi
