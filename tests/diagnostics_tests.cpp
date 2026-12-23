#include "openvlsilib/diagnostics.hpp"
#include "openvlsilib/simulation.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

class DiagnosticsEnvironment {
  public:
    DiagnosticsEnvironment() = default;
    DiagnosticsEnvironment(const DiagnosticsEnvironment &) = delete;
    DiagnosticsEnvironment &operator=(const DiagnosticsEnvironment &) = delete;
    ~DiagnosticsEnvironment() { restore(); }

    void set(const std::string &name, const std::string &value) {
        remember(name);
        if (value.empty())
            unsetenv(name.c_str());
        else
            setenv(name.c_str(), value.c_str(), 1);
    }

    void clearToolOverrides() {
        for (const auto *name : {"OPENVLSI_IVERILOG",
                                 "OPENVLSI_VVP",
                                 "OPENVLSI_NGSPICE",
                                 "OPENVLSI_PYTHON",
                                 "OPENVLSI_YOSYS",
                                 "OPENVLSI_KLAYOUT",
                                 "OPENVLSI_OPENROAD_HELPER",
                                 "OPENVLSI_OPENROAD",
                                 "OPENVLSI_REPORT_RUNNER"})
            set(name, "");
    }

  private:
    void remember(const std::string &name) {
        if (saved_.find(name) != saved_.end())
            return;
        if (const char *value = std::getenv(name.c_str()))
            saved_[name] = std::string(value);
        else
            saved_[name] = std::nullopt;
    }

    void restore() {
        for (const auto &[name, value] : saved_) {
            if (value)
                setenv(name.c_str(), value->c_str(), 1);
            else
                unsetenv(name.c_str());
        }
    }

    std::map<std::string, std::optional<std::string>> saved_;
};

void writeDiagnosticsScript(const std::filesystem::path &path, const std::string &body) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << "#!/bin/sh\n" << body << "\n";
    std::filesystem::permissions(path, std::filesystem::perms::owner_all |
                                           std::filesystem::perms::group_read |
                                           std::filesystem::perms::group_exec |
                                           std::filesystem::perms::others_read |
                                           std::filesystem::perms::others_exec);
}

const openvlsi::ExternalTool *findExternalTool(const openvlsi::ExternalToolReport &report, const std::string &name) {
    for (const auto &tool : report.tools) {
        if (tool.name == name)
            return &tool;
    }
    return nullptr;
}

const openvlsi::ExternalCapability *findExternalCapability(const openvlsi::ExternalToolReport &report,
                                                           const std::string &name) {
    for (const auto &capability : report.capabilities) {
        if (capability.name == name)
            return &capability;
    }
    return nullptr;
}

bool containsText(const std::vector<std::string> &values, const std::string &text) {
    return std::any_of(values.begin(), values.end(),
                       [&](const std::string &value) { return value.find(text) != std::string::npos; });
}

} // namespace

TEST_CASE("external tool probe reports fake tools, versions, and capability roll-up") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-diagnostics-probe-test";
    std::filesystem::remove_all(root);
    const auto bin = root / "bin";
    std::filesystem::create_directories(bin);
    writeDiagnosticsScript(bin / "iverilog", "echo 'Icarus Verilog version 12.0 (fake)'");
    writeDiagnosticsScript(bin / "vvp", "echo 'Icarus Verilog runtime version 12.0 (fake)'");
    writeDiagnosticsScript(bin / "ngspice", "echo 'ngspice-42 (fake)'");
    writeDiagnosticsScript(bin / "python3", "echo 'Python 3.12.1 (fake)'");
    writeDiagnosticsScript(bin / "yosys", "echo 'Yosys 0.38 (fake)'");
    writeDiagnosticsScript(bin / "klayout", "echo 'KLayout 0.29.0 (fake)'");
    writeDiagnosticsScript(bin / "openroad", "echo 'OpenROAD v2.0 (fake)'");
    writeDiagnosticsScript(bin / "openvlsi-openroad", "echo 'openvlsi-openroad 1.2.3 (fake)'");
    const auto runner = root / "report_runner.py";
    std::ofstream(runner) << "print('runner')\n";

    DiagnosticsEnvironment environment;
    environment.clearToolOverrides();
    environment.set("PATH", bin.string());
    environment.set("OPENVLSI_REPORT_RUNNER", runner.string());
    environment.set("OPENVLSI_OPENROAD_HELPER", (bin / "openvlsi-openroad").string());

    const auto report = openvlsi::probeExternalTools(root / "openvlsi-cli");

    const auto *iverilog = findExternalTool(report, "iverilog");
    REQUIRE(iverilog != nullptr);
    CHECK(iverilog->found);
    CHECK(iverilog->path == (bin / "iverilog").string());
    CHECK(iverilog->version == "Icarus Verilog version 12.0 (fake)");
    CHECK(iverilog->purpose.find("Icarus") != std::string::npos);

    const auto *vvp = findExternalTool(report, "vvp");
    REQUIRE(vvp != nullptr);
    CHECK(vvp->found);
    CHECK(vvp->path == (bin / "vvp").string());
    CHECK(vvp->version.find("runtime") != std::string::npos);

    const auto *ngspice = findExternalTool(report, "ngspice");
    REQUIRE(ngspice != nullptr);
    CHECK(ngspice->found);
    CHECK(ngspice->version == "ngspice-42 (fake)");
    CHECK(findExternalTool(report, "ngspice-library") != nullptr);

    const auto *python = findExternalTool(report, "python");
    REQUIRE(python != nullptr);
    CHECK(python->found);
    CHECK(python->path == (bin / "python3").string());
    CHECK(python->version == "Python 3.12.1 (fake)");

    const auto *runnerTool = findExternalTool(report, "report-runner");
    REQUIRE(runnerTool != nullptr);
    CHECK(runnerTool->found);
    CHECK(runnerTool->path == runner.string());
    CHECK(runnerTool->version.empty());

    const auto *yosys = findExternalTool(report, "yosys");
    REQUIRE(yosys != nullptr);
    CHECK(yosys->found);
    CHECK(yosys->version == "Yosys 0.38 (fake)");
    const auto *klayout = findExternalTool(report, "klayout");
    REQUIRE(klayout != nullptr);
    CHECK(klayout->found);
    CHECK(klayout->version == "KLayout 0.29.0 (fake)");
    const auto *helper = findExternalTool(report, "openvlsi-openroad");
    REQUIRE(helper != nullptr);
    CHECK(helper->found);
    CHECK(helper->path == (bin / "openvlsi-openroad").string());
    CHECK(helper->version == "openvlsi-openroad 1.2.3 (fake)");
    const auto *openroad = findExternalTool(report, "openroad");
    REQUIRE(openroad != nullptr);
    CHECK(openroad->found);
    CHECK(openroad->version == "OpenROAD v2.0 (fake)");

    for (const auto *name : {"simulation_spice", "simulation_digital", "simulation_mixed", "implementation_openroad",
                             "implementation_synthesis", "layout_gds", "implementation_python"}) {
        const auto *capability = findExternalCapability(report, name);
        REQUIRE(capability != nullptr);
        CHECK(capability->ready);
        CHECK(capability->missing.empty());
    }
    CHECK(report.summary.find("spice simulation: ready") != std::string::npos);
    CHECK(report.summary.find("digital simulation: ready") != std::string::npos);
    CHECK(report.summary.find("Python/report runner: ready") != std::string::npos);
    CHECK(!containsText(report.warnings, "iverilog was not found"));
    CHECK(!containsText(report.blockedReasons, "simulation_digital"));

    const auto json = openvlsi::externalToolReportJson(report);
    REQUIRE(json.contains("tools"));
    CHECK(json.at("tools").is_array());
    CHECK(json.at("tools").size() == report.tools.size());
    CHECK(json.at("capabilities").is_object());
    CHECK(json.at("capabilities").at("simulation_digital").at("ready").get<bool>());
    CHECK(json.at("capabilities").at("simulation_digital").at("missing").empty());
    CHECK(json.at("warnings").is_array());
    CHECK(json.at("blocked_reasons").is_array());
    CHECK(!json.at("summary").get<std::string>().empty());

    std::filesystem::remove_all(root);
}

TEST_CASE("external tool probe reports missing tools and blocked capabilities") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-diagnostics-missing-test";
    std::filesystem::remove_all(root);
    const auto emptyBin = root / "empty-bin";
    std::filesystem::create_directories(emptyBin);

    DiagnosticsEnvironment environment;
    environment.clearToolOverrides();
    environment.set("PATH", emptyBin.string());

    const auto report = openvlsi::probeExternalTools(root / "openvlsi-cli");

    const auto *iverilog = findExternalTool(report, "iverilog");
    REQUIRE(iverilog != nullptr);
    CHECK(!iverilog->found);
    CHECK(iverilog->path.empty());
    CHECK(iverilog->version.empty());
    const auto *vvp = findExternalTool(report, "vvp");
    REQUIRE(vvp != nullptr);
    CHECK(!vvp->found);
    const auto *python = findExternalTool(report, "python");
    REQUIRE(python != nullptr);
    CHECK(!python->found);

    const auto *digital = findExternalCapability(report, "simulation_digital");
    REQUIRE(digital != nullptr);
    CHECK(!digital->ready);
    CHECK((digital->missing == std::vector<std::string>{"iverilog", "vvp"}));
    const auto *mixed = findExternalCapability(report, "simulation_mixed");
    REQUIRE(mixed != nullptr);
    CHECK(!mixed->ready);
    CHECK(std::find(mixed->missing.begin(), mixed->missing.end(), "iverilog") != mixed->missing.end());
    CHECK(std::find(mixed->missing.begin(), mixed->missing.end(), "vvp") != mixed->missing.end());
    const auto *pythonCapability = findExternalCapability(report, "implementation_python");
    REQUIRE(pythonCapability != nullptr);
    CHECK(!pythonCapability->ready);
    CHECK(std::find(pythonCapability->missing.begin(), pythonCapability->missing.end(), "python") !=
          pythonCapability->missing.end());

    CHECK(containsText(report.warnings, "iverilog was not found"));
    CHECK(containsText(report.warnings, "install Icarus Verilog"));
    CHECK(std::find(report.blockedReasons.begin(), report.blockedReasons.end(),
                    "simulation_digital is blocked: missing iverilog, vvp") != report.blockedReasons.end());
    CHECK(report.summary.find("digital simulation: blocked (missing iverilog, vvp)") != std::string::npos);

    const auto doctor = openvlsi::doctorReport(root / "openvlsi-cli");
    const auto &json = doctor.json;
    for (const auto *field : {"build", "python", "python_available", "report_runner", "report_runner_available",
                              "ngspice_executable_available", "ngspice_library_available", "pdk_roots", "pdks",
                              "pdks_ready", "all_pdks_ready", "ready_pdks", "simulation_model_libraries",
                              "timing_libraries", "tools", "capabilities", "warnings", "blocked_reasons", "summary",
                              "ok"})
        CHECK(json.contains(field));
    CHECK(json.at("tools").is_array());
    const auto &buildTargets = json.at("build").at("build_targets");
    const auto buildInfo = openvlsi::buildInfo();
    CHECK(buildTargets.at("gui").is_boolean());
    CHECK(buildTargets.at("python").is_boolean());
    CHECK(buildTargets.at("openroad").is_boolean());
    CHECK(buildTargets.at("gui").get<bool>() == buildInfo.hasGui);
    CHECK(buildTargets.at("python").get<bool>() == buildInfo.hasPython);
    CHECK(buildTargets.at("openroad").get<bool>() == buildInfo.hasOpenroad);
    CHECK(json.at("capabilities").is_object());
    CHECK(json.at("capabilities").at("simulation_digital").at("ready").get<bool>() == false);
    const auto &missing = json.at("capabilities").at("simulation_digital").at("missing");
    CHECK(std::find(missing.begin(), missing.end(), "iverilog") != missing.end());
    CHECK(std::find(missing.begin(), missing.end(), "vvp") != missing.end());
    CHECK(json.at("ok").get<bool>() == false);
    bool iverilogPathNull = false;
    for (const auto &tool : json.at("tools")) {
        if (tool.value("name", "") == "iverilog")
            iverilogPathNull = tool.at("path").is_null();
    }
    CHECK(iverilogPathNull);

    std::filesystem::remove_all(root);
}

TEST_CASE("external tool overrides resolve fake tools without PATH") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-diagnostics-override-test";
    std::filesystem::remove_all(root);
    const auto emptyBin = root / "empty-bin";
    const auto tools = root / "tools";
    std::filesystem::create_directories(emptyBin);
    std::filesystem::create_directories(tools);
    const std::filesystem::path names[] = {"iverilog", "vvp", "ngspice", "python", "yosys", "klayout",
                                           "openroad", "openvlsi-openroad"};
    for (const auto &name : names)
        writeDiagnosticsScript(tools / name, "echo 'fake " + name.string() + " 1.0'");
    const auto runner = root / "report_runner.py";
    std::ofstream(runner) << "print('runner')\n";

    DiagnosticsEnvironment environment;
    environment.clearToolOverrides();
    environment.set("PATH", emptyBin.string());
    environment.set("OPENVLSI_IVERILOG", (tools / "iverilog").string());
    environment.set("OPENVLSI_VVP", (tools / "vvp").string());
    environment.set("OPENVLSI_NGSPICE", (tools / "ngspice").string());
    environment.set("OPENVLSI_PYTHON", (tools / "python").string());
    environment.set("OPENVLSI_YOSYS", (tools / "yosys").string());
    environment.set("OPENVLSI_KLAYOUT", (tools / "klayout").string());
    environment.set("OPENVLSI_OPENROAD_HELPER", (tools / "openvlsi-openroad").string());
    environment.set("OPENVLSI_OPENROAD", (tools / "openroad").string());
    environment.set("OPENVLSI_REPORT_RUNNER", runner.string());

    const auto resolved = openvlsi::resolveExternalToolExecutable("iverilog");
    REQUIRE(resolved.has_value());
    CHECK(resolved->string() == (tools / "iverilog").string());

    const auto report = openvlsi::probeExternalTools(root / "openvlsi-cli");
    for (const auto &name : names) {
        const auto *tool = findExternalTool(report, name);
        REQUIRE(tool != nullptr);
        CHECK(tool->found);
        CHECK(tool->path == (tools / name).string());
        CHECK(!tool->version.empty());
    }
    const auto *digital = findExternalCapability(report, "simulation_digital");
    REQUIRE(digital != nullptr);
    CHECK(digital->ready);
    const auto *synthesis = findExternalCapability(report, "implementation_synthesis");
    REQUIRE(synthesis != nullptr);
    CHECK(synthesis->ready);
    const auto *layout = findExternalCapability(report, "layout_gds");
    REQUIRE(layout != nullptr);
    CHECK(layout->ready);
    const auto *implementation = findExternalCapability(report, "implementation_openroad");
    REQUIRE(implementation != nullptr);
    CHECK(implementation->ready);
    const auto *python = findExternalCapability(report, "implementation_python");
    REQUIRE(python != nullptr);
    CHECK(python->ready);

    std::filesystem::remove_all(root);
}

TEST_CASE("digital simulation reports missing iverilog before spawning") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-diagnostics-iv-missing-test";
    std::filesystem::remove_all(root);
    const auto emptyBin = root / "empty-bin";
    std::filesystem::create_directories(emptyBin);

    DiagnosticsEnvironment environment;
    environment.clearToolOverrides();
    environment.set("PATH", emptyBin.string());

    openvlsi::SimulationRequest request;
    request.analysis = "digital";
    request.simulator = "iverilog";
    request.netlist = {"module top(input logic clk, output logic q);", "assign q = clk;", "endmodule"};
    const openvlsi::CancellationToken token;
    const auto result = openvlsi::IcarusVerilogSimulator().run(request, token, {});
    CHECK(result.state == openvlsi::JobState::failed);
    CHECK(result.error.find("iverilog was not found") != std::string::npos);
    CHECK(result.error.find("OPENVLSI_IVERILOG") != std::string::npos);
    CHECK(result.error.find("openvlsi_doctor") != std::string::npos);
    CHECK(result.error.find("could not compile") == std::string::npos);
    CHECK(result.traces.empty());

    std::filesystem::remove_all(root);
}

TEST_CASE("digital simulation reports missing vvp before running iverilog") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-diagnostics-vvp-missing-test";
    std::filesystem::remove_all(root);
    const auto bin = root / "bin";
    const auto marker = bin / "iverilog-ran";
    writeDiagnosticsScript(bin / "iverilog", ": > '" + marker.string() + "'");

    DiagnosticsEnvironment environment;
    environment.clearToolOverrides();
    environment.set("PATH", bin.string());

    openvlsi::SimulationRequest request;
    request.analysis = "digital";
    request.simulator = "iverilog";
    request.netlist = {"module top(input logic clk, output logic q);", "assign q = clk;", "endmodule"};
    const openvlsi::CancellationToken token;
    const auto result = openvlsi::IcarusVerilogSimulator().run(request, token, {});
    CHECK(result.state == openvlsi::JobState::failed);
    CHECK(result.error.find("vvp was not found") != std::string::npos);
    CHECK(result.error.find("OPENVLSI_VVP") != std::string::npos);
    CHECK(result.error.find("could not compile") == std::string::npos);
    CHECK(!std::filesystem::exists(marker));

    std::filesystem::remove_all(root);
}
