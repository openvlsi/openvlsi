#include "openvlsilib/implementation.hpp"
#include "openvlsilib/implementation_openroad_args.hpp"
#include "openvlsilib/packages.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

class ScopedEnvironment {
  public:
    ScopedEnvironment(const char *name, const std::string &value) : name_(name) {
        if (const auto *previous = std::getenv(name)) {
            previous_ = previous;
            hadPrevious_ = true;
        }
        setenv(name, value.c_str(), 1);
    }
    ~ScopedEnvironment() {
        if (hadPrevious_)
            setenv(name_.c_str(), previous_.c_str(), 1);
        else
            unsetenv(name_.c_str());
    }

  private:
    std::string name_;
    std::string previous_;
    bool hadPrevious_ = false;
};

void writeExecutable(const std::filesystem::path &path, const std::string &text) {
    std::ofstream(path) << text;
    std::filesystem::permissions(path, std::filesystem::perms::owner_all | std::filesystem::perms::group_read |
                                           std::filesystem::perms::group_exec | std::filesystem::perms::others_read |
                                           std::filesystem::perms::others_exec);
}

std::string readText(const std::filesystem::path &path) {
    std::ifstream input(path);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

std::vector<std::string> readArgv(const std::filesystem::path &path) {
    std::vector<std::string> arguments;
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line))
        arguments.push_back(line);
    return arguments;
}

std::size_t indexOf(const std::vector<std::string> &arguments, const std::string &option) {
    const auto found = std::find(arguments.begin(), arguments.end(), option);
    return found == arguments.end() ? std::string::npos : static_cast<std::size_t>(found - arguments.begin());
}

std::string valueAfter(const std::vector<std::string> &arguments, const std::string &option) {
    const auto index = indexOf(arguments, option);
    REQUIRE(index != std::string::npos);
    REQUIRE(index + 1 < arguments.size());
    return arguments[index + 1];
}

// Mirrors the Tcl quoting used for generated implementation scripts.
std::string tclQuoted(const std::string &value) {
    std::string result = "\"";
    for (const char character : value) {
        if (character == '\\' || character == '"' || character == '$' || character == '[' || character == ']')
            result.push_back('\\');
        result.push_back(character);
    }
    result.push_back('"');
    return result;
}

openvlsi::PackageSpec contractPackage(const std::filesystem::path &packageRoot) {
    openvlsi::PackageSpec package;
    package.name = "example.pdk";
    package.version = "1.0.0";
    package.root = packageRoot;
    openvlsi::PackagePdk pdk;
    pdk.id = "example.pdk";
    pdk.defaultStack = "base";
    pdk.implementation = openvlsi::PackagePdkImplementation{};
    openvlsi::PackagePdkStack stack;
    stack.id = "base";
    stack.implementation = openvlsi::PackagePdkStackImplementation{
        "example_site",
        "implementation/tech.lef",
        "implementation/cells.lef",
        "implementation/example.gds",
        {},
        {{"tt", {"implementation/tt.lib"}}},
        {"Metal2"},
        {"Metal3"},
        "Metal1",
        "Metal5",
        "implementation/tapcell.tcl",
        "implementation/pdn.tcl",
        "implementation/rc.tcl",
        {"FILL1"},
        "implementation/rcx.rules",
    };
    pdk.stacks.push_back(stack);
    package.pdk = pdk;
    return package;
}

openvlsi::ImplementationConfig contractConfig(const openvlsi::ObjectId sourceId) {
    openvlsi::ImplementationConfig config;
    config.name = "counter";
    config.top = "counter";
    config.pdk = "example.pdk";
    config.stack = "base";
    config.sourceCells = {sourceId};
    config.utilization = 0.45;
    config.aspectRatio = 1.25;
    config.dieArea = openvlsi::Rect{-5000, -2000, 100000, 80000};
    config.coreArea = openvlsi::Rect{0, 0, 80000, 60000};
    config.placementDensity = 0.6;
    config.timingDriven = true;
    config.routabilityDriven = true;
    config.ctsRootBuffer = "BUF_X4";
    config.ctsBuffers = {"BUF_X1", "BUF_X2"};
    config.routingMinLayer = "Metal2";
    config.routingMaxLayer = "Metal5";
    config.antennaRepair = false;
    config.threads = 3;
    config.pins = {{"clk", "bottom"}, {"a", "left"}, {"b", "left"}, {"c", "top"}};
    config.macros = {{"sram_core", 1000, 2000, "r90"}};
    return config;
}

openvlsi::Project contractProject() {
    openvlsi::Project project;
    project.identity = "openroad-contract";
    project.name = "openroad-contract";
    const auto sourceId = project.nextId();
    openvlsi::SchematicCell source;
    source.id = sourceId;
    source.name = "counter";
    source.pdk = "example.pdk";
    source.systemVerilogSchematic = true;
    source.systemVerilogText = "module counter(input clk, input a, input b, input c); endmodule\n";
    project.schematicCells.emplace(sourceId, source);
    return project;
}

} // namespace

TEST_CASE("generated floorplan script Tcl-quotes special paths, pin names, and macro names") {
    const auto root =
        std::filesystem::temp_directory_path() / "openvlsi-openroad-contract-test" / "work [dir] $v \"q\"";
    std::filesystem::remove_all(root);
    const auto packageRoot = root / "package";
    std::filesystem::create_directories(packageRoot / "implementation");
    for (const auto &name : {"tech.lef", "cells.lef", "tt.lib", "example.gds", "tapcell.tcl", "pdn.tcl", "rc.tcl",
                             "rcx.rules"})
        std::ofstream(packageRoot / "implementation" / name) << "# test data\n";

    const auto package = contractPackage(packageRoot);
    std::vector<openvlsi::Diagnostic> diagnostics;
    const auto platform = openvlsi::resolveImplementationPlatform(package, "base", diagnostics);
    REQUIRE(diagnostics.empty());

    auto project = contractProject();
    const auto sourceId = project.schematicCells.begin()->first;
    auto config = contractConfig(sourceId);
    config.pins = {{"clk", "bottom"}, {"a\"b\\c", "left"}, {"bus$[0]", "right"}, {"top[1]", "top"}};
    config.macros = {{"sram[0]$x", 2000, 3000, "r0"}, {"pll[1]", -1000, 5000, "mx90"}};
    const auto runId = openvlsi::createImplementationRun(project, config);
    auto &run = project.implementationRuns.at(runId);
    const auto preparation = openvlsi::prepareImplementationRun(project, run, platform, root);
    REQUIRE(preparation.ready);

    const auto script = readText(preparation.runDirectory / "scripts" / "01-floorplan.tcl");
    const auto runDirectory = preparation.runDirectory;
    const auto techLefLine = "read_lef " + tclQuoted(platform.techLef.generic_string()) + "\n";
    const auto cellLefLine = "read_lef " + tclQuoted(platform.cellLef.generic_string()) + "\n";
    CHECK(script.find(techLefLine) != std::string::npos);
    CHECK(script.find(cellLefLine) != std::string::npos);
    CHECK(platform.techLef.generic_string().find(' ') != std::string::npos);
    CHECK(script.find("read_verilog " +
                      tclQuoted((runDirectory / "synth" / "2_tech_map.v").generic_string()) + "\n") !=
          std::string::npos);
    CHECK(script.find("source " + tclQuoted(platform.tapcellScript.generic_string()) + "\n") != std::string::npos);
    CHECK(script.find("source " + tclQuoted(platform.pdnScript.generic_string()) + "\n") != std::string::npos);
    CHECK(script.find("write_def " + tclQuoted((runDirectory / "def" / "2_floorplan.def").generic_string()) +
                      "\n") != std::string::npos);

    // Pin constraints are emitted per side in left, right, top, bottom order
    // with each pin name Tcl-quoted and escaped for the Tcl list.
    const auto leftPin = tclQuoted("a\"b\\c");
    const auto rightPin = tclQuoted("bus$[0]");
    const auto topPin = tclQuoted("top[1]");
    const auto bottomPin = tclQuoted("clk");
    const auto leftRegion = script.find("set_io_pin_constraint -region left:* -pin_names [list " + leftPin + "]\n");
    const auto leftGroup = script.find("set_io_pin_constraint -group -order -pin_names [list " + leftPin + "]\n");
    const auto rightRegion =
        script.find("set_io_pin_constraint -region right:* -pin_names [list " + rightPin + "]\n");
    const auto topRegion = script.find("set_io_pin_constraint -region top:* -pin_names [list " + topPin + "]\n");
    const auto bottomRegion =
        script.find("set_io_pin_constraint -region bottom:* -pin_names [list " + bottomPin + "]\n");
    const auto placePins = script.find("place_pins -hor_layer \"Metal2\" -ver_layer \"Metal3\"\n");
    CHECK(leftRegion != std::string::npos);
    CHECK(leftGroup != std::string::npos);
    CHECK(rightRegion != std::string::npos);
    CHECK(topRegion != std::string::npos);
    CHECK(bottomRegion != std::string::npos);
    CHECK(placePins != std::string::npos);
    CHECK(leftRegion < leftGroup);
    CHECK(leftGroup < rightRegion);
    CHECK(rightRegion < topRegion);
    CHECK(topRegion < bottomRegion);
    CHECK(bottomRegion < placePins);

    // The macro cell name is Tcl-quoted too; its micron location uses the same
    // project-unit conversion as the native argument builder. Orientations are
    // emitted as canonical OpenROAD names so `mx90`/`my90` map to ODB
    // MXR90/MYR90 instead of silently defaulting to R0 in place_macro.
    const auto macroLine = "place_macro -macro_name " + tclQuoted("sram[0]$x") +
                           " -location [list 2 3] -orientation \"R0\" -exact\n";
    const auto secondMacroLine = "place_macro -macro_name " + tclQuoted("pll[1]") +
                                 " -location [list -1 5] -orientation \"MXR90\" -exact\n";
    const auto firstMacro = script.find(macroLine);
    const auto secondMacro = script.find(secondMacroLine);
    CHECK(firstMacro != std::string::npos);
    CHECK(secondMacro != std::string::npos);
    CHECK(placePins < firstMacro);
    CHECK(firstMacro < secondMacro);

    std::filesystem::remove_all(root);
}

TEST_CASE("fake helper records die-origin bounds, per-stage argument ordering, and stage failure") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-openroad-contract-exec-test";
    std::filesystem::remove_all(root);
    const auto packageRoot = root / "package";
    const auto binRoot = root / "bin";
    std::filesystem::create_directories(packageRoot / "implementation");
    std::filesystem::create_directories(binRoot);
    for (const auto &name : {"tech.lef", "cells.lef", "tt.lib", "example.gds", "tapcell.tcl", "pdn.tcl", "rc.tcl",
                             "rcx.rules"})
        std::ofstream(packageRoot / "implementation" / name) << "# test data\n";

    writeExecutable(binRoot / "yosys", R"(#!/bin/sh
if [ "$1" = "-V" ]; then
  echo "Fake Yosys 0.99"
  exit 0
fi
mkdir -p synth reports
printf 'module counter(input clk, input a, input b, input c); endmodule\n' > synth/1_synth.v
printf 'module counter(input clk, input a, input b, input c); endmodule\n' > synth/2_tech_map.v
if [ "$1" = "-s" ]; then
  case "$2" in
    *00-synth.ys)
      printf 'digraph G { a -> b }\n' > reports/synthesis-overview.dot
      printf 'digraph G { a -> b }\n' > reports/synthesis.dot
      ;;
    *00-elaborate.ys)
      printf 'digraph G { a -> b }\n' > reports/elaboration.dot
      ;;
  esac
fi
cat <<'STAT'
 Number of cells:                 12
 Number of wires:                 34
 Chip area for module '\counter':  56.75
STAT
exit 0
)");
    writeExecutable(binRoot / "dot", R"(#!/bin/sh
out=""
while [ $# -gt 0 ]; do
  case "$1" in
    -o) out="$2"; shift 2 ;;
    *) shift ;;
  esac
done
printf '<svg xmlns="http://www.w3.org/2000/svg"></svg>\n' > "$out"
exit 0
)");
    writeExecutable(binRoot / "openvlsi-openroad", R"(#!/bin/sh
if [ "$1" = "--version" ] || [ "$1" = "-version" ]; then
  echo "Fake openvlsi-openroad 9.99"
  exit 0
fi
stage="$1"
printf '%s\n' "$@" > "args-$stage.txt"
metrics=""
log=""
while [ $# -gt 0 ]; do
  case "$1" in
    --metrics) metrics="$2"; shift 2 ;;
    --log) log="$2"; shift 2 ;;
    *) shift ;;
  esac
done
if [ -n "$FAKE_OPENROAD_FAIL_STAGE" ] && [ "$stage" = "$FAKE_OPENROAD_FAIL_STAGE" ]; then
  echo "fake openroad stage $stage exploded" >&2
  if [ -n "$FAKE_OPENROAD_FAIL_JSON_ERROR" ]; then
    printf '{"success":false,"cancelled":false,"error":"%s","artifacts":[],"metrics":{},"tools":{}}\n' "$FAKE_OPENROAD_FAIL_JSON_ERROR"
    exit 1
  fi
  exit 3
fi
mkdir -p db def final reports logs
case "$stage" in
  floorplan) touch db/2_floorplan.odb def/2_floorplan.def final/2_floorplan.sdc ;;
  placement) touch db/3_place.odb def/3_place.def final/3_place.sdc ;;
  cts) touch db/4_cts.odb def/4_cts.def final/4_cts.sdc ;;
  routing) touch db/5_route.odb def/5_route.def final/5_route.sdc final/5_route.spef reports/route.guide reports/route_drc.rpt reports/antenna.rpt ;;
  final) touch db/6_final.odb def/6_final.def final/6_final.v final/6_final.spef final/6_final.sdc ;;
esac
if [ -n "$metrics" ]; then
  printf '{"design__die__area": 1000.0}\n' > "$metrics"
fi
if [ -n "$log" ]; then
  echo "fake openroad $stage ok" > "$log"
fi
echo "fake openroad $stage ok"
exit 0
)");

    ScopedEnvironment yosys("OPENVLSI_YOSYS", (binRoot / "yosys").string());
    ScopedEnvironment openroad("OPENVLSI_OPENROAD_HELPER", (binRoot / "openvlsi-openroad").string());
    ScopedEnvironment graphviz("OPENVLSI_DOT", (binRoot / "dot").string());

    const auto package = contractPackage(packageRoot);
    auto project = contractProject();
    const auto sourceId = project.schematicCells.begin()->first;
    const auto runId = openvlsi::createImplementationRun(project, contractConfig(sourceId));
    auto &run = project.implementationRuns.at(runId);
    std::vector<openvlsi::Diagnostic> diagnostics;
    const auto platform = openvlsi::resolveImplementationPlatform(package, "base", diagnostics);
    REQUIRE(diagnostics.empty());

    openvlsi::ImplementationExecutionOptions options;
    const auto result = openvlsi::executeImplementationRun(project, run, platform, root, options);
    REQUIRE(result.success);
    const auto runDirectory = root / run.directory;

    // Floorplan argv: negative die origin bounds, canonical side-ordered pins
    // (left, right, top, bottom) inside configuration-ordered macros, and a
    // stable per-stage option ordering.
    const auto floorplan = readArgv(runDirectory / "args-floorplan.txt");
    REQUIRE(floorplan.size() > 4);
    // The fake helper records "$@" (argv without the program name), so the
    // first recorded line is the stage command.
    CHECK(floorplan[0] == "floorplan");
    CHECK(valueAfter(floorplan, "--run-dir") == runDirectory.string());
    CHECK(valueAfter(floorplan, "--top") == "counter");
    CHECK(valueAfter(floorplan, "--pdk") == "example.pdk");
    CHECK(valueAfter(floorplan, "--stack") == "base");
    CHECK(valueAfter(floorplan, "--threads") == "3");
    CHECK(valueAfter(floorplan, "--site") == "example_site");
    CHECK(valueAfter(floorplan, "--utilization") == "0.450000");
    CHECK(valueAfter(floorplan, "--aspect-ratio") == "1.250000");
    const auto dieIndex = indexOf(floorplan, "--die-area");
    REQUIRE(dieIndex != std::string::npos && dieIndex + 4 < floorplan.size());
    CHECK(floorplan[dieIndex + 1] == "-5.000000");
    CHECK(floorplan[dieIndex + 2] == "-2.000000");
    CHECK(floorplan[dieIndex + 3] == "95.000000");
    CHECK(floorplan[dieIndex + 4] == "78.000000");
    const auto coreIndex = indexOf(floorplan, "--core-area");
    REQUIRE(coreIndex != std::string::npos && coreIndex + 4 < floorplan.size());
    CHECK(floorplan[coreIndex + 1] == "0.000000");
    CHECK(floorplan[coreIndex + 2] == "0.000000");
    CHECK(floorplan[coreIndex + 3] == "80.000000");
    CHECK(floorplan[coreIndex + 4] == "60.000000");

    std::vector<std::pair<std::string, std::string>> recordedPins;
    for (std::size_t index = 0; index < floorplan.size(); ++index) {
        if (floorplan[index] == "--pin-placement" && index + 2 < floorplan.size()) {
            recordedPins.emplace_back(floorplan[index + 1], floorplan[index + 2]);
            index += 2;
        }
    }
    REQUIRE(recordedPins.size() == 4);
    CHECK(recordedPins[0].first == "left");
    CHECK(recordedPins[0].second == "a");
    CHECK(recordedPins[1].first == "left");
    CHECK(recordedPins[1].second == "b");
    CHECK(recordedPins[2].first == "top");
    CHECK(recordedPins[2].second == "c");
    CHECK(recordedPins[3].first == "bottom");
    CHECK(recordedPins[3].second == "clk");
    const auto macroIndex = indexOf(floorplan, "--macro-placement");
    REQUIRE(macroIndex != std::string::npos && macroIndex + 4 < floorplan.size());
    CHECK(floorplan[macroIndex + 1] == "sram_core");
    CHECK(floorplan[macroIndex + 2] == "1.000000");
    CHECK(floorplan[macroIndex + 3] == "2.000000");
    CHECK(floorplan[macroIndex + 4] == "r90");

    CHECK(indexOf(floorplan, "--run-dir") < indexOf(floorplan, "--top"));
    CHECK(indexOf(floorplan, "--top") < indexOf(floorplan, "--pdk"));
    CHECK(indexOf(floorplan, "--stack") < indexOf(floorplan, "--liberty"));
    CHECK(indexOf(floorplan, "--threads") < indexOf(floorplan, "--tech-lef"));
    CHECK(indexOf(floorplan, "--cell-lef") < indexOf(floorplan, "--verilog"));
    CHECK(indexOf(floorplan, "--verilog") < indexOf(floorplan, "--site"));
    CHECK(indexOf(floorplan, "--io-vertical") < indexOf(floorplan, "--utilization"));
    CHECK(indexOf(floorplan, "--aspect-ratio") < dieIndex);
    CHECK(dieIndex < coreIndex);
    CHECK(coreIndex < indexOf(floorplan, "--pin-placement"));
    CHECK(indexOf(floorplan, "--pin-placement") < macroIndex);
    CHECK(macroIndex < indexOf(floorplan, "--output-db"));
    CHECK(indexOf(floorplan, "--output-def") < indexOf(floorplan, "--metrics"));
    CHECK(indexOf(floorplan, "--metrics") < indexOf(floorplan, "--log"));

    // Placement and later stages never receive floorplan-only arguments.
    const auto placement = readArgv(runDirectory / "args-placement.txt");
    CHECK(placement[0] == "placement");
    CHECK(indexOf(placement, "--pin-placement") == std::string::npos);
    CHECK(indexOf(placement, "--macro-placement") == std::string::npos);
    CHECK(indexOf(placement, "--die-area") == std::string::npos);
    CHECK(indexOf(placement, "--tech-lef") == std::string::npos);
    CHECK(valueAfter(placement, "--placement-density") == "0.600000");
    CHECK(indexOf(placement, "--timing-driven") != std::string::npos);
    CHECK(indexOf(placement, "--routability-driven") != std::string::npos);
    CHECK(valueAfter(placement, "--input-db") == (runDirectory / "db" / "2_floorplan.odb").string());
    CHECK(valueAfter(placement, "--sdc") == (runDirectory / "final" / "2_floorplan.sdc").string());
    CHECK(indexOf(placement, "--input-db") < indexOf(placement, "--sdc"));
    CHECK(indexOf(placement, "--sdc") < indexOf(placement, "--output-db"));

    const auto cts = readArgv(runDirectory / "args-cts.txt");
    CHECK(valueAfter(cts, "--cts-root-buffer") == "BUF_X4");
    CHECK(valueAfter(cts, "--cts-buffers") == "BUF_X1,BUF_X2");

    const auto routing = readArgv(runDirectory / "args-routing.txt");
    CHECK(valueAfter(routing, "--routing-min-layer") == "Metal2");
    CHECK(valueAfter(routing, "--routing-max-layer") == "Metal5");
    CHECK(valueAfter(routing, "--fill-cell") == "FILL1");
    CHECK(indexOf(routing, "--routing-max-layer") < indexOf(routing, "--fill-cell"));
    CHECK(indexOf(routing, "--fill-cell") < indexOf(routing, "--no-antenna-repair"));
    CHECK(indexOf(routing, "--cts-root-buffer") == std::string::npos);

    const auto finalArgs = readArgv(runDirectory / "args-final.txt");
    CHECK(valueAfter(finalArgs, "--extraction-model") == platform.rcxRules.generic_string());
    CHECK(indexOf(finalArgs, "--extraction-model") < indexOf(finalArgs, "--input-db"));
    CHECK(valueAfter(finalArgs, "--output-verilog") == (runDirectory / "final" / "6_final.v").string());
    CHECK(valueAfter(finalArgs, "--output-spef") == (runDirectory / "final" / "6_final.spef").string());

    // A nonzero helper exit fails the stage, keeps the stderr text in the log
    // and stage error, clears stale success artifacts, and leaves later stages
    // pending.
    REQUIRE(run.stages.at(openvlsi::ImplementationStage::routing).artifacts.size() > 0);
    setenv("FAKE_OPENROAD_FAIL_STAGE", "routing", 1);
    setenv("FAKE_OPENROAD_FAIL_JSON_ERROR", "IO horizontal layer 'outline' is not defined in the technology", 1);
    openvlsi::ImplementationExecutionOptions failure;
    failure.from = openvlsi::ImplementationStage::routing;
    failure.to = openvlsi::ImplementationStage::final;
    const auto failed = openvlsi::executeImplementationRun(project, run, platform, root, failure);
    unsetenv("FAKE_OPENROAD_FAIL_STAGE");
    unsetenv("FAKE_OPENROAD_FAIL_JSON_ERROR");
    CHECK(!failed.success);
    CHECK(run.status == openvlsi::ImplementationStatus::failed);
    CHECK(run.currentStage == openvlsi::ImplementationStage::routing);
    CHECK(run.stages.at(openvlsi::ImplementationStage::placement).status ==
          openvlsi::ImplementationStageStatus::succeeded);
    const auto &routingState = run.stages.at(openvlsi::ImplementationStage::routing);
    CHECK(routingState.status == openvlsi::ImplementationStageStatus::failed);
    CHECK(routingState.artifacts.empty());
    CHECK(routingState.error.rfind("Routing failed: IO horizontal layer 'outline' is not defined in the technology",
                                   0) == 0);
    CHECK(routingState.error.find("fake openroad stage routing exploded") != std::string::npos);
    CHECK(run.lastError.find("fake openroad stage routing exploded") != std::string::npos);
    CHECK(readText(runDirectory / "logs" / "cpp-routing.log")
              .find("fake openroad stage routing exploded") != std::string::npos);
    CHECK(run.stages.at(openvlsi::ImplementationStage::final).status == openvlsi::ImplementationStageStatus::pending);
    CHECK(run.stages.at(openvlsi::ImplementationStage::final).artifacts.empty());
    CHECK(run.stages.at(openvlsi::ImplementationStage::cts).status == openvlsi::ImplementationStageStatus::succeeded);

    std::filesystem::remove_all(root);
}
