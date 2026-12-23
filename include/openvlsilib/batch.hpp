#pragma once

#include "openvlsilib/core.hpp"

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace openvlsi {

struct BatchOperationResult {
    std::string op;
    bool ok = false;
    nlohmann::json result = nlohmann::json::object();
    std::string error;
    std::string code;
};

struct ProjectBatchResult {
    bool ok = false;
    bool dryRun = false;
    bool rolledBack = false;
    std::vector<BatchOperationResult> results;
    std::string error;
    std::string code;
    // Serialized result object for JSON interfaces.
    nlohmann::json toJson() const;
};

// Executes a batch described by either a JSON array [{"op": "...", "args": {...}}, ...] or an object
// {"label": "...", "operations": [...]}.
// Supported operations cover schematic, layout, simulation and net/instance CRUD over core operations
// (documented in batch.cpp and docs/user/automation/cli.md).
// All operations are applied to an in-memory candidate copy first; if any operation throws ProjectError or fails,
// NO session state and NO disk files are modified (results include completed steps and rolledBack=true).
// On full success with dryRun=false, applies once via session.execute(label, ...) without saving (caller saves).
ProjectBatchResult executeProjectBatch(ProjectSession &session, const nlohmann::json &batchSpec, bool dryRun = false);

// Cross-process undo/redo journal stored under <root>/build/.checkpoints/ (git-ignored with build/).
// pushProjectUndoCheckpoint snapshots the CURRENT on-disk project before a mutation is saved, clearing redo history.
// restorePreviousCheckpoint / restoreNextCheckpoint swap snapshots between undo and redo journals and atomically
// restore files into projectRoot (returning ok=false with error when no entry exists).
std::string pushProjectUndoCheckpoint(const std::filesystem::path &projectRoot, const std::string &label = {});

struct ProjectCheckpointResult {
    bool ok = false;
    std::string label;
    std::string error;
};

ProjectCheckpointResult restorePreviousCheckpoint(const std::filesystem::path &projectRoot);
ProjectCheckpointResult restoreNextCheckpoint(const std::filesystem::path &projectRoot);

} // namespace openvlsi
