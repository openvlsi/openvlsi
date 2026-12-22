#pragma once

#include "openvlsilib/core.hpp"

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace openvlsi {

// One external executable or shared library that OpenVLSI can use. The probe
// is filesystem-only except for a short, timeout-bounded version query on
// discovered executables.
struct ExternalTool {
    // Stable identifier such as "iverilog" or "openvlsi-openroad".
    std::string name;
    // Short human-readable purpose.
    std::string purpose;
    bool found = false;
    // Resolved executable or library path; empty when the tool was not found.
    std::string path;
    // Best-effort first line of the version output; empty when unknown.
    std::string version;
    // Capability identifiers this tool contributes to.
    std::vector<std::string> capabilities;
};

// Readiness of one workflow capability derived from the probed external tools.
struct ExternalCapability {
    std::string name;
    bool ready = false;
    // Tools that provide this capability.
    std::vector<std::string> tools;
    // Required tool names that were not found; empty when ready.
    std::vector<std::string> missing;
};

struct ExternalToolReport {
    std::vector<ExternalTool> tools;
    std::vector<ExternalCapability> capabilities;
    std::vector<std::string> warnings;
    std::vector<std::string> blockedReasons;
    // Human-readable one-line summary of capability readiness.
    std::string summary;
};

// Resolves a tool executable from its OPENVLSI_* override or PATH. Supported
// names match the entries returned by probeExternalTools.
std::optional<std::filesystem::path> resolveExternalToolExecutable(const std::string &name);

// Install guidance for a tool name, used by doctor warnings and missing-tool
// errors. Returns an empty string for unknown or optional tools.
std::string externalToolInstallHint(const std::string &name);

// Distinct "tool not found" error text naming the tool, install hint, and
// doctor entry points. Used before spawning an external process.
std::string missingExternalToolError(const std::string &tool, const std::string &installHint = {});

// Probes external tools and rolls them up into capability readiness. No Qt
// dependencies; shared by the CLI, MCP server, and tests.
ExternalToolReport probeExternalTools(const std::filesystem::path &executablePath);

// Serializes the shared doctor sections: tools, capabilities, warnings,
// blocked_reasons, and summary.
nlohmann::json externalToolReportJson(const ExternalToolReport &report);

// Collects non-generic PDK ids referenced by schematic, layout, and procedural
// cells of a project.
std::set<std::string> projectPdkIds(const Project &project);

// Result of validating the PDK ids a project or session depends on.
struct DoctorPdkChecks {
    nlohmann::json checks = nlohmann::json::array();
    bool ready = true;
    std::string missingSummary;
};

// Shared project PDK readiness checks used by CLI and MCP doctor commands.
DoctorPdkChecks checkDoctorPdks(const std::set<std::string> &pdkIds, bool probe);

// Complete base doctor report (external tools, capability readiness, PDKs,
// model/timing library scan, build info, ok). CLI and MCP add their own
// project/session checks but never duplicate the probe below.
struct DoctorReport {
    nlohmann::json json;
    ExternalToolReport external;
};

DoctorReport doctorReport(const std::filesystem::path &executablePath);

} // namespace openvlsi
