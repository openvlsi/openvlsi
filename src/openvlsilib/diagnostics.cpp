#include "openvlsilib/diagnostics.hpp"

#include "openvlsilib/implementation.hpp"
#include "openvlsilib/pdk.hpp"
#include "openvlsilib/platform.hpp"
#include "openvlsilib/process.hpp"
#include "openvlsilib/simulation.hpp"
#include "openvlsilib/simulation_report.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <utility>

namespace openvlsi {
namespace {

std::string joinStrings(const std::vector<std::string> &items, const std::string &separator) {
    std::string result;
    for (const auto &item : items) {
        if (!result.empty())
            result += separator;
        result += item;
    }
    return result;
}

std::string firstNonEmptyLine(const std::string &text) {
    std::size_t start = 0;
    while (start < text.size()) {
        const auto end = text.find('\n', start);
        auto line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        const auto first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = line.substr(first);
            constexpr std::size_t limit = 200;
            if (line.size() > limit)
                line.resize(limit);
            return line;
        }
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return {};
}

std::string queryToolVersion(const std::filesystem::path &executable, const char *argument) {
    if (executable.empty() || !argument)
        return {};
    ProcessOptions options;
    options.arguments = {executable.generic_string(), argument};
    options.timeoutSeconds = 5;
    options.logTailBytes = 4096;
    const auto result = runProcess(options);
    if (!result.started)
        return {};
    return firstNonEmptyLine(result.logTail);
}

std::optional<std::filesystem::path> resolveWithOverride(const std::string &name, const char *environmentName) {
    if (environmentName) {
        if (const char *value = std::getenv(environmentName); value && *value) {
            if (const auto found = findExecutableOnPath(value))
                return found;
        }
    }
    return findExecutableOnPath(name);
}

const std::map<std::string, const char *> &toolOverrides() {
    static const std::map<std::string, const char *> overrides = {
        {"iverilog", "OPENVLSI_IVERILOG"},
        {"vvp", "OPENVLSI_VVP"},
        {"ngspice", "OPENVLSI_NGSPICE"},
        {"yosys", "OPENVLSI_YOSYS"},
        {"klayout", "OPENVLSI_KLAYOUT"},
        {"openvlsi-openroad", "OPENVLSI_OPENROAD_HELPER"},
        {"openroad", "OPENVLSI_OPENROAD"},
    };
    return overrides;
}

bool implementationTool(const std::string &name) {
    return name == "yosys" || name == "klayout" || name == "openroad" || name == "openvlsi-openroad";
}

std::filesystem::path implementationToolPath(const ImplementationToolchain &toolchain, const std::string &name) {
    if (name == "yosys")
        return toolchain.yosys.path;
    if (name == "klayout")
        return toolchain.klayout.path;
    if (name == "openroad")
        return toolchain.openroad.path;
    if (name == "openvlsi-openroad")
        return toolchain.openvlsiOpenRoad.path;
    return {};
}

ExternalTool makeTool(const std::string &name, const std::string &purpose, const std::filesystem::path &path,
                      const std::filesystem::path &versionExecutable, const char *versionArgument,
                      std::vector<std::string> capabilities) {
    ExternalTool tool;
    tool.name = name;
    tool.purpose = purpose;
    tool.found = !path.empty();
    tool.path = tool.found ? path.generic_string() : std::string{};
    if (tool.found && !versionExecutable.empty())
        tool.version = queryToolVersion(versionExecutable, versionArgument);
    tool.capabilities = std::move(capabilities);
    return tool;
}

ExternalCapability makeCapability(const std::string &name, const std::vector<std::string> &tools,
                                  const std::vector<std::string> &missing) {
    ExternalCapability capability;
    capability.name = name;
    capability.tools = tools;
    capability.ready = missing.empty();
    capability.missing = missing;
    return capability;
}

const char *capabilityLabel(const std::string &name) {
    if (name == "simulation_spice")
        return "spice simulation";
    if (name == "simulation_digital")
        return "digital simulation";
    if (name == "simulation_mixed")
        return "mixed-signal simulation";
    if (name == "implementation_openroad")
        return "physical implementation";
    if (name == "implementation_synthesis")
        return "synthesis";
    if (name == "layout_gds")
        return "GDS/OASIS export";
    if (name == "implementation_python")
        return "Python/report runner";
    return "";
}

const ExternalTool *toolByName(const std::vector<ExternalTool> &tools, const std::string &name) {
    for (const auto &tool : tools) {
        if (tool.name == name)
            return &tool;
    }
    return nullptr;
}

bool toolFound(const std::vector<ExternalTool> &tools, const std::string &name) {
    const auto *tool = toolByName(tools, name);
    return tool && tool->found;
}

} // namespace

std::optional<std::filesystem::path> resolveExternalToolExecutable(const std::string &name) {
    if (name == "python") {
        const auto python = reportPythonExecutable();
        if (python.empty())
            return std::nullopt;
        return findExecutableOnPath(python);
    }
    if (name == "ngspice-library")
        return ngspiceLibraryPath();
    if (name == "report-runner") {
        const auto runner = reportRunnerScriptPath(currentExecutablePath());
        if (runner.empty())
            return std::nullopt;
        return runner;
    }
    if (implementationTool(name)) {
        const auto toolchain = discoverImplementationToolchain();
        const auto path = implementationToolPath(toolchain, name);
        if (path.empty())
            return std::nullopt;
        return path;
    }
    const auto overrideIterator = toolOverrides().find(name);
    return resolveWithOverride(name, overrideIterator == toolOverrides().end() ? nullptr : overrideIterator->second);
}

std::string externalToolInstallHint(const std::string &name) {
    if (name == "ngspice")
        return "install ngspice (command-line tool and shared library, for example: apt install ngspice) or set "
               "OPENVLSI_NGSPICE";
    if (name == "ngspice-library")
        return "install the ngspice shared library (libngspice)";
    if (name == "iverilog")
        return "install Icarus Verilog (for example: apt install iverilog) or set OPENVLSI_IVERILOG";
    if (name == "vvp")
        return "install Icarus Verilog (vvp ships with the iverilog package) or set OPENVLSI_VVP";
    if (name == "python")
        return "install Python 3 or set OPENVLSI_PYTHON";
    if (name == "report-runner")
        return "install assets/simulation/report_runner.py or set OPENVLSI_REPORT_RUNNER";
    if (name == "yosys")
        return "install Yosys or set OPENVLSI_YOSYS";
    if (name == "klayout")
        return "install KLayout or set OPENVLSI_KLAYOUT";
    if (name == "openvlsi-openroad")
        return "build the openvlsi-openroad helper or set OPENVLSI_OPENROAD_HELPER";
    if (name == "openroad")
        return "install OpenROAD (optional, for the interactive GUI and timing reports) or set OPENVLSI_OPENROAD";
    return {};
}

std::string missingExternalToolError(const std::string &tool, const std::string &installHint) {
    std::string message = tool + " was not found";
    if (!installHint.empty())
        message += "; " + installHint;
    message += ". Run openvlsi-cli doctor or the MCP openvlsi_doctor tool to check external tools.";
    return message;
}

ExternalToolReport probeExternalTools(const std::filesystem::path &executablePath) {
    ExternalToolReport report;
    const auto toolchain = discoverImplementationToolchain();
    const auto pythonName = reportPythonExecutable();
    const auto runnerPath = reportRunnerScriptPath(executablePath);
    const auto ngspiceLibrary = ngspiceLibraryPath();

    const auto iverilogPath = resolveWithOverride("iverilog", "OPENVLSI_IVERILOG");
    const auto vvpPath = resolveWithOverride("vvp", "OPENVLSI_VVP");
    const auto ngspicePath = resolveWithOverride("ngspice", "OPENVLSI_NGSPICE");
    const auto pythonPath =
        pythonName.empty() ? std::optional<std::filesystem::path>{} : findExecutableOnPath(pythonName);

    const std::vector<std::string> spiceCapabilities = {"simulation_spice", "simulation_mixed"};
    const std::vector<std::string> digitalCapabilities = {"simulation_digital", "simulation_mixed"};
    const auto addTool = [&report](const std::string &name, const std::string &purpose,
                                   const std::optional<std::filesystem::path> &path,
                                   const std::filesystem::path &versionExecutable, const char *versionArgument,
                                   std::vector<std::string> capabilities) {
        const auto resolved = path.value_or(std::filesystem::path{});
        report.tools.push_back(
            makeTool(name, purpose, resolved, versionExecutable, versionArgument, std::move(capabilities)));
    };

    const auto ngspiceVersion = ngspicePath.value_or(std::filesystem::path{});
    addTool("ngspice", "ngspice circuit simulator executable", ngspicePath, ngspiceVersion, "--version",
            spiceCapabilities);
    addTool("ngspice-library", "in-process ngspice shared library", ngspiceLibrary, {}, nullptr,
            spiceCapabilities);
    addTool("python", "Python 3 interpreter for openvlsipy and simulation reports", pythonPath,
            pythonPath.value_or(std::filesystem::path{}), "--version", {"implementation_python"});
    addTool("report-runner", "simulation report post-processing script",
            runnerPath.empty() ? std::optional<std::filesystem::path>{} : std::optional<std::filesystem::path>{
                                                                         runnerPath},
            {}, nullptr, {"implementation_python"});
    addTool("iverilog", "Icarus Verilog compiler for digital and mixed-signal simulation", iverilogPath,
            iverilogPath.value_or(std::filesystem::path{}), "-V", digitalCapabilities);
    addTool("vvp", "Icarus Verilog runtime simulator", vvpPath, vvpPath.value_or(std::filesystem::path{}), "-V",
            digitalCapabilities);
    addTool("yosys", "Yosys synthesis and technology mapping", toolchain.yosys.path, toolchain.yosys.path, "-V",
            {"implementation_synthesis"});
    addTool("klayout", "KLayout stream-out for GDS/OASIS export", toolchain.klayout.path, toolchain.klayout.path,
            "-v", {"layout_gds"});
    addTool("openvlsi-openroad", "OpenVLSI OpenROAD helper for physical implementation stages",
            toolchain.openvlsiOpenRoad.path, toolchain.openvlsiOpenRoad.path, "--version",
            {"implementation_openroad"});
    addTool("openroad", "OpenROAD executable (optional; interactive GUI and timing reports)", toolchain.openroad.path,
            toolchain.openroad.path, "-version", {});

    const auto missingNames = [&](const std::vector<std::string> &names) {
        std::vector<std::string> missing;
        for (const auto &name : names) {
            if (!toolFound(report.tools, name))
                missing.push_back(name);
        }
        return missing;
    };

    const bool spiceAvailable = toolFound(report.tools, "ngspice") || toolFound(report.tools, "ngspice-library");
    std::vector<std::string> spiceMissing;
    if (!spiceAvailable)
        spiceMissing.push_back("ngspice");
    report.capabilities.push_back(makeCapability("simulation_spice", {"ngspice", "ngspice-library"}, spiceMissing));

    const auto digitalMissing = missingNames({"iverilog", "vvp"});
    report.capabilities.push_back(makeCapability("simulation_digital", {"iverilog", "vvp"}, digitalMissing));

    auto mixedMissing = digitalMissing;
    if (!spiceAvailable)
        mixedMissing.push_back("ngspice");
    report.capabilities.push_back(
        makeCapability("simulation_mixed", {"ngspice", "iverilog", "vvp"}, mixedMissing));

    report.capabilities.push_back(
        makeCapability("implementation_openroad", {"openvlsi-openroad"}, missingNames({"openvlsi-openroad"})));
    report.capabilities.push_back(
        makeCapability("implementation_synthesis", {"yosys"}, missingNames({"yosys"})));
    report.capabilities.push_back(makeCapability("layout_gds", {"klayout"}, missingNames({"klayout"})));
    report.capabilities.push_back(makeCapability("implementation_python", {"python", "report-runner"},
                                                 missingNames({"python", "report-runner"})));

    const auto warnMissing = [&](const std::string &name, const std::string &subject = {}) {
        const auto hint = externalToolInstallHint(name);
        std::string message = (subject.empty() ? name : subject) + " was not found";
        if (!hint.empty())
            message += ": " + hint;
        report.warnings.push_back(std::move(message));
    };
    if (!toolFound(report.tools, "iverilog"))
        warnMissing("iverilog");
    if (!toolFound(report.tools, "vvp"))
        warnMissing("vvp");
    if (!toolFound(report.tools, "python"))
        warnMissing("python");
    if (!toolFound(report.tools, "report-runner"))
        warnMissing("report-runner");
    if (!toolFound(report.tools, "yosys"))
        warnMissing("yosys");
    if (!toolFound(report.tools, "klayout"))
        warnMissing("klayout");
    if (!toolFound(report.tools, "openvlsi-openroad"))
        warnMissing("openvlsi-openroad");
    if (!spiceAvailable)
        warnMissing("ngspice");
    if (!toolFound(report.tools, "openroad"))
        warnMissing("openroad");

    for (const auto &capability : report.capabilities) {
        if (!capability.ready) {
            report.blockedReasons.push_back(capability.name + " is blocked: missing " +
                                            joinStrings(capability.missing, ", "));
        }
    }

    std::vector<std::string> summaryParts;
    for (const auto &capability : report.capabilities) {
        std::string part = capabilityLabel(capability.name);
        if (part.empty())
            part = capability.name;
        if (capability.ready)
            part += ": ready";
        else
            part += ": blocked (missing " + joinStrings(capability.missing, ", ") + ")";
        summaryParts.push_back(std::move(part));
    }
    report.summary = joinStrings(summaryParts, "; ");
    return report;
}

nlohmann::json externalToolReportJson(const ExternalToolReport &report) {
    nlohmann::json output = nlohmann::json::object();
    nlohmann::json tools = nlohmann::json::array();
    for (const auto &tool : report.tools) {
        tools.push_back({{"name", tool.name},
                         {"purpose", tool.purpose},
                         {"found", tool.found},
                         {"path", tool.found && !tool.path.empty() ? nlohmann::json(tool.path)
                                                                   : nlohmann::json(nullptr)},
                         {"version", tool.version},
                         {"capabilities", tool.capabilities}});
    }
    output["tools"] = std::move(tools);
    nlohmann::json capabilities = nlohmann::json::object();
    for (const auto &capability : report.capabilities)
        capabilities[capability.name] = {{"ready", capability.ready}, {"missing", capability.missing}};
    output["capabilities"] = std::move(capabilities);
    output["warnings"] = report.warnings;
    output["blocked_reasons"] = report.blockedReasons;
    output["summary"] = report.summary;
    return output;
}

std::set<std::string> projectPdkIds(const Project &project) {
    std::set<std::string> ids;
    const auto collect = [&](const std::string &pdk) {
        if (!pdk.empty() && pdk != genericPdkId && pdk != "generic")
            ids.insert(pdk);
    };
    for (const auto &[_, cell] : project.schematicCells)
        collect(cell.pdk);
    for (const auto &[_, cell] : project.layoutCells)
        collect(cell.pdk);
    for (const auto &[_, cell] : project.proceduralLayouts)
        collect(cell.pdk);
    return ids;
}

DoctorPdkChecks checkDoctorPdks(const std::set<std::string> &pdkIds, bool probe) {
    DoctorPdkChecks result;
    const auto appendMissing = [&](const std::string &text) {
        if (!result.missingSummary.empty())
            result.missingSummary += "; ";
        result.missingSummary += text;
    };
    for (const auto &id : pdkIds) {
        const auto matches = findPdks(id);
        if (matches.empty()) {
            result.ready = false;
            appendMissing(id + ": PDK package not installed");
            result.checks.push_back(
                {{"id", id}, {"simulation_ready", false}, {"missing", {"PDK package not installed"}}});
            continue;
        }
        for (const auto &pdk : matches) {
            auto item = pdkInfoJson(pdk, false);
            result.ready = result.ready && pdk.simulationReady;
            if (probe) {
                const auto probeResult = probePdk(pdk);
                item["probe"] = {{"attempted", probeResult.attempted},
                                 {"ok", probeResult.ok},
                                 {"summary", probeResult.summary},
                                 {"log", probeResult.log}};
                result.ready = result.ready && probeResult.ok;
                if (!probeResult.ok && !probeResult.summary.empty())
                    appendMissing(id + ": " + probeResult.summary);
            }
            if (!pdk.simulationReady) {
                for (const auto &missing : pdk.missing)
                    appendMissing(id + ": " + missing);
            }
            result.checks.push_back(std::move(item));
        }
    }
    return result;
}

DoctorReport doctorReport(const std::filesystem::path &executablePath) {
    DoctorReport output;
    output.external = probeExternalTools(executablePath);
    const auto &external = output.external;

    const auto runner = reportRunnerScriptPath(executablePath);
    const auto python = reportPythonExecutable();
    const bool pythonAvailable = toolFound(external.tools, "python");
    const bool ngspiceExecutable = toolFound(external.tools, "ngspice");
    const bool ngspiceLibrary = toolFound(external.tools, "ngspice-library");

    const auto roots = defaultPdkRoots();
    const auto pdks = discoverPdks(roots);
    nlohmann::json pdkArray = nlohmann::json::array();
    nlohmann::json simulationLibraries = nlohmann::json::array();
    nlohmann::json readyPdks = nlohmann::json::array();
    bool pdksReady = false;
    bool allPdksReady = !pdks.empty();
    for (const auto &pdk : pdks) {
        pdkArray.push_back(pdkInfoJson(pdk, false));
        pdksReady = pdksReady || pdk.simulationReady;
        allPdksReady = allPdksReady && pdk.simulationReady;
        if (pdk.simulationReady)
            readyPdks.push_back(pdk.id);
        for (const auto &file : pdk.modelFiles) {
            simulationLibraries.push_back(
                {{"pdk", pdk.id}, {"version", pdk.version}, {"path", file.path.string()}, {"sections", file.sections}});
        }
    }

    std::vector<std::string> timingLibraries;
    for (const auto &root : roots) {
        std::error_code status;
        if (!std::filesystem::is_directory(root, status) || status)
            continue;
        for (std::filesystem::recursive_directory_iterator it(root, status), end; !status && it != end;
             it.increment(status)) {
            if (it.depth() > 8) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file())
                continue;
            const auto filename = it->path().filename().string();
            if (!filename.ends_with(".lib") && !filename.ends_with(".lib.gz"))
                continue;
            if (it->path().string().find("/implementation/common/lib/") == std::string::npos)
                continue;
            timingLibraries.push_back(it->path().string());
            if (timingLibraries.size() >= 50)
                break;
        }
        if (timingLibraries.size() >= 50)
            break;
    }

    nlohmann::json pdkRoots = nlohmann::json::array();
    for (const auto &root : roots)
        pdkRoots.push_back(root.string());

    auto warnings = external.warnings;
    auto blockedReasons = external.blockedReasons;
    if (pdks.empty()) {
        warnings.push_back("No OpenVLSI PDK packages were found: install a PDK package to enable PDK-based "
                           "simulation and physical implementation.");
        blockedReasons.push_back("pdk: no OpenVLSI PDK packages are installed; PDK-dependent simulation and "
                                 "implementation are blocked");
    } else {
        for (const auto &pdk : pdks) {
            if (pdk.simulationReady)
                continue;
            std::string message = "PDK '" + pdk.id + "' is not simulation-ready";
            if (!pdk.missing.empty())
                message += ": " + joinStrings(pdk.missing, "; ");
            warnings.push_back(std::move(message));
        }
    }

    const auto info = buildInfo();
    nlohmann::json build = {{"version", info.version},
                            {"commit", info.commit},
                            {"build_time", info.buildTime},
                            {"build_type", info.buildType},
                            {"executable", executablePath.string()},
                            {"build_targets",
                             {{"gui", info.hasGui}, {"python", info.hasPython}, {"openroad", info.hasOpenroad}}},
                            {"features", info.features}};

    nlohmann::json reportRunner =
        runner.empty() ? nlohmann::json(nullptr) : nlohmann::json(runner.string());
    nlohmann::json json = {{"build", std::move(build)},
                           {"report_runner", std::move(reportRunner)},
                           {"report_runner_available", !runner.empty()},
                           {"python", python},
                           {"python_available", pythonAvailable},
                           {"ngspice_executable_available", ngspiceExecutable},
                           {"ngspice_library_available", ngspiceLibrary},
                           {"pdk_roots", std::move(pdkRoots)},
                           {"pdks", std::move(pdkArray)},
                           {"pdks_ready", pdksReady},
                           {"all_pdks_ready", allPdksReady},
                           {"ready_pdks", std::move(readyPdks)},
                           {"simulation_model_libraries", std::move(simulationLibraries)},
                           {"timing_libraries", timingLibraries}};
    auto toolSections = externalToolReportJson(external);
    json.merge_patch(toolSections);
    json["warnings"] = std::move(warnings);
    json["blocked_reasons"] = std::move(blockedReasons);
    json["ok"] = !runner.empty() && pythonAvailable && (ngspiceExecutable || ngspiceLibrary);
    output.json = std::move(json);
    return output;
}

} // namespace openvlsi
