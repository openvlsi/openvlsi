#include "openvlsilib/implementation.hpp"
#include "openvlsilib/implementation_openroad_args.hpp"
#include "openvlsilib/packages.hpp"
#include "openvlsi_openroad/worker_args.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::size_t indexOf(const std::vector<std::string> &args, const std::string &value) {
    const auto found = std::find(args.begin(), args.end(), value);
    return found == args.end() ? std::string::npos : static_cast<std::size_t>(found - args.begin());
}

double micronsOf(const openvlsi::DatabaseUnits &units, openvlsi::Coordinate value) {
    return units.toNanometers(value) / 1000.0;
}

bool closeTo(double value, double expected) { return std::abs(value - expected) < 1e-9; }

openvlsi::openroad::Stage workerStage(openvlsi::ImplementationStage stage) {
    switch (stage) {
    case openvlsi::ImplementationStage::floorplan:
        return openvlsi::openroad::Stage::floorplan;
    case openvlsi::ImplementationStage::placement:
        return openvlsi::openroad::Stage::placement;
    case openvlsi::ImplementationStage::cts:
        return openvlsi::openroad::Stage::cts;
    case openvlsi::ImplementationStage::routing:
        return openvlsi::openroad::Stage::routing;
    case openvlsi::ImplementationStage::final:
        return openvlsi::openroad::Stage::final;
    default:
        return openvlsi::openroad::Stage::floorplan;
    }
}

} // namespace

TEST_CASE("openroad worker argument parser accepts every stage option") {
    const std::filesystem::path runDir = "/tmp/openvlsi-worker-args-test/run";
    const std::vector<std::string> args = {
        "floorplan",
        "--run-dir", runDir.string(),
        "--top", "counter",
        "--top", "counter_final",
        "--pdk", "example.pdk",
        "--stack", "base",
        "--corner", "tt",
        "--tech-lef", "tech.lef",
        "--tech-lef", "/abs/tech2.lef",
        "--cell-lef", "cells.lef",
        "--liberty", "libs/tt.lib",
        "--liberty", "libs/extra.lib",
        "--verilog", "synth/netlist.v",
        "--sdc", "constraints/top.sdc",
        "--input-db", "db/2_floorplan.odb",
        "--output-db", "db/2_floorplan.odb.out",
        "--output-def", "def/2_floorplan.def",
        "--output-verilog", "final/2_floorplan.v",
        "--output-sdc", "final/2_floorplan.sdc",
        "--output-spef", "final/2_floorplan.spef",
        "--output-drc", "reports/drc.rpt",
        "--metrics", "logs/01-floorplan.metrics.json",
        "--log", "logs/01-floorplan.log",
        "--tapcell-script", "scripts/tapcell.tcl",
        "--pdn-script", "scripts/pdn.tcl",
        "--utilization", "0.45",
        "--aspect-ratio", "1.25",
        "--core-space", "3.5",
        "--die-area", "-10", "-5", "90", "95",
        "--core-area", "0", "0", "50", "40",
        "--site", "unit",
        "--io-horizontal", "Metal2,Metal4",
        "--io-vertical", "Metal3",
        "--pin-placement", "left", "a",
        "--pin-placement", "right", "b",
        "--macro-placement", "sram_256x16", "12.5", "-3.25", "r0",
        "--macro-placement", "pll", "0", "0", "MX",
        "--placement-density", "0.6",
        "--timing-driven",
        "--routability-driven",
        "--cts-root-buffer", "BUF_X4",
        "--cts-buffers", "BUF_X1, BUF_X2",
        "--routing-min-layer", "Metal2",
        "--routing-max-layer", "Metal5",
        "--no-antenna-repair",
        "--fill-cell", "FILL1",
        "--fill-cell", "FILL2",
        "--extraction-model", "rules/rcx.txt",
        "--threads", "8",
    };

    const auto parsed = openvlsi::openroad::parseStageArgs(args);
    REQUIRE(parsed.ok);
    CHECK(parsed.exitCode == 0);
    const auto &job = parsed.job;
    CHECK(job.stage == openvlsi::openroad::Stage::floorplan);
    CHECK(job.run_dir == runDir.lexically_normal());
    CHECK(job.top == "counter_final");
    CHECK(job.pdk == "example.pdk");
    CHECK(job.stack == "base");
    CHECK(job.corner == "tt");
    REQUIRE(job.tech_lef.size() == 2);
    CHECK(job.tech_lef[0] == runDir / "tech.lef");
    CHECK(job.tech_lef[1] == std::filesystem::path("/abs/tech2.lef"));
    CHECK((job.cell_lef == std::vector<std::filesystem::path>{runDir / "cells.lef"}));
    CHECK((job.liberty ==
           std::vector<std::filesystem::path>{runDir / "libs" / "tt.lib", runDir / "libs" / "extra.lib"}));
    CHECK(job.verilog == runDir / "synth" / "netlist.v");
    CHECK(job.sdc == runDir / "constraints" / "top.sdc");
    CHECK(job.input_db == runDir / "db" / "2_floorplan.odb");
    CHECK(job.output_db == runDir / "db" / "2_floorplan.odb.out");
    CHECK(job.output_def == runDir / "def" / "2_floorplan.def");
    CHECK(job.output_verilog == runDir / "final" / "2_floorplan.v");
    CHECK(job.output_sdc == runDir / "final" / "2_floorplan.sdc");
    CHECK(job.output_spef == runDir / "final" / "2_floorplan.spef");
    CHECK(job.output_drc == runDir / "reports" / "drc.rpt");
    CHECK(job.metrics_file == runDir / "logs" / "01-floorplan.metrics.json");
    CHECK(job.log_file == runDir / "logs" / "01-floorplan.log");
    CHECK(job.tapcell_script == runDir / "scripts" / "tapcell.tcl");
    CHECK(job.pdn_script == runDir / "scripts" / "pdn.tcl");
    CHECK(job.threads == 8);

    CHECK(closeTo(job.options.utilization, 0.45));
    CHECK(closeTo(job.options.aspect_ratio, 1.25));
    CHECK(closeTo(job.options.core_space, 3.5));
    REQUIRE(job.options.die_area.has_value());
    CHECK(closeTo(job.options.die_area->x, -10.0));
    CHECK(closeTo(job.options.die_area->y, -5.0));
    CHECK(closeTo(job.options.die_area->width, 100.0));
    CHECK(closeTo(job.options.die_area->height, 100.0));
    REQUIRE(job.options.core_area.has_value());
    CHECK(closeTo(job.options.core_area->x, 0.0));
    CHECK(closeTo(job.options.core_area->y, 0.0));
    CHECK(closeTo(job.options.core_area->width, 50.0));
    CHECK(closeTo(job.options.core_area->height, 40.0));
    CHECK(job.options.site == "unit");
    CHECK((job.options.io_horizontal_layers == std::vector<std::string>{"Metal2", "Metal4"}));
    CHECK((job.options.io_vertical_layers == std::vector<std::string>{"Metal3"}));
    REQUIRE(job.options.pins.size() == 2);
    CHECK(job.options.pins[0].side == "left");
    CHECK(job.options.pins[0].pin == "a");
    CHECK(job.options.pins[1].side == "right");
    CHECK(job.options.pins[1].pin == "b");
    REQUIRE(job.options.macros.size() == 2);
    CHECK(job.options.macros[0].cell == "sram_256x16");
    CHECK(closeTo(job.options.macros[0].x, 12.5));
    CHECK(closeTo(job.options.macros[0].y, -3.25));
    CHECK(job.options.macros[0].orientation == "r0");
    CHECK(job.options.macros[1].cell == "pll");
    CHECK(job.options.macros[1].orientation == "MX");
    CHECK(closeTo(job.options.placement_density, 0.6));
    CHECK(job.options.timing_driven);
    CHECK(job.options.routability_driven);
    CHECK(job.options.cts_root_buffer == "BUF_X4");
    CHECK((job.options.cts_buffers == std::vector<std::string>{"BUF_X1", "BUF_X2"}));
    CHECK(job.options.routing_min_layer == "Metal2");
    CHECK(job.options.routing_max_layer == "Metal5");
    CHECK(!job.options.antenna_repair);
    CHECK((job.options.fill_cells == std::vector<std::string>{"FILL1", "FILL2"}));
    CHECK(job.options.extraction_model == "rules/rcx.txt");
}

TEST_CASE("openroad worker argument parser accepts all stage names") {
    for (const auto &[name, expected] :
         std::vector<std::pair<std::string, openvlsi::openroad::Stage>>{
             {"floorplan", openvlsi::openroad::Stage::floorplan},
             {"placement", openvlsi::openroad::Stage::placement},
             {"cts", openvlsi::openroad::Stage::cts},
             {"routing", openvlsi::openroad::Stage::routing},
             {"final", openvlsi::openroad::Stage::final}}) {
        const auto parsed = openvlsi::openroad::parseStageArgs({name, "--run-dir", "/tmp/openvlsi-run"});
        REQUIRE(parsed.ok);
        CHECK(parsed.job.stage == expected);
        CHECK(parsed.job.run_dir == std::filesystem::path("/tmp/openvlsi-run"));
    }
    // Repeated list options overwrite while repeatable per-item options accumulate.
    const auto overwritten = openvlsi::openroad::parseStageArgs(
        {"floorplan", "--run-dir", "/tmp/openvlsi-run", "--io-horizontal", "Metal2,Metal4", "--io-horizontal",
         "Metal6"});
    REQUIRE(overwritten.ok);
    CHECK((overwritten.job.options.io_horizontal_layers == std::vector<std::string>{"Metal6"}));
    // Defaults stay untouched when options are omitted.
    CHECK(overwritten.job.options.antenna_repair);
    CHECK(closeTo(overwritten.job.options.placement_density, 0.0));
}

TEST_CASE("openroad worker argument parser rejects invalid arguments with exit code 2") {
    const auto expectFailure = [](const std::vector<std::string> &args, const std::string &messageFragment) {
        const auto parsed = openvlsi::openroad::parseStageArgs(args);
        CHECK(!parsed.ok);
        CHECK(parsed.exitCode == 2);
        CHECK(parsed.error.find(messageFragment) != std::string::npos);
        return parsed;
    };

    expectFailure({}, "Missing stage name");
    expectFailure({"signoff", "--run-dir", "/tmp/openvlsi-run"}, "Unknown stage: signoff");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--bogus"}, "Unknown option: --bogus");
    expectFailure({"floorplan", "--run-dir"}, "Missing value for --run-dir");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--top"}, "Missing value for --top");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--utilization"}, "Missing value for --utilization");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--die-area", "1", "2", "3"},
                  "Missing value for --die-area");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--pin-placement", "left"},
                  "Missing value for --pin-placement");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--macro-placement", "sram", "0", "0"},
                  "Missing value for --macro-placement");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--threads"}, "Missing value for --threads");

    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--utilization", "abc"},
                  "Invalid number for --utilization: abc");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--aspect-ratio", "1.0x"},
                  "Invalid number for --aspect-ratio: 1.0x");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--die-area", "0", "0", "1", "x"},
                  "Invalid number for --die-area: x");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--threads", "many"},
                  "Invalid number for --threads: many");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--pin-placement", "middle", "a"},
                  "Invalid pin side: middle");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--pin-placement", "Left", "a"},
                  "Invalid pin side: Left");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--macro-placement", "sram", "0", "0", "r45"},
                  "Invalid macro orientation: r45");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--macro-placement", "sram", "x", "0", "r0"},
                  "Invalid number for --macro-placement: x");
    expectFailure({"floorplan", "--run-dir", "/tmp/openvlsi-run", "--macro-placement", "", "0", "0", "r0"},
                  "Empty macro cell name for --macro-placement");
    expectFailure({"floorplan", "--top", "counter"}, "--run-dir is required");

    // Macro orientations are accepted case-insensitively and kept verbatim.
    for (const auto orientation : {"R0", "r90", "R180", "r270", "MX", "my", "Mx90", "mY90"}) {
        const auto parsed = openvlsi::openroad::parseStageArgs(
            {"floorplan", "--run-dir", "/tmp/openvlsi-run", "--macro-placement", "sram", "1", "2", orientation});
        REQUIRE(parsed.ok);
        REQUIRE(parsed.job.options.macros.size() == 1);
        CHECK(parsed.job.options.macros[0].orientation == orientation);
    }
}

TEST_CASE("implementation stage arguments round-trip through the worker parser") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-worker-roundtrip-test";
    std::filesystem::remove_all(root);
    const auto packageRoot = root / "package";
    const auto runDir = root / "build" / "impl" / "counter";
    const auto helper = root / "bin" / "openvlsi-openroad";
    std::filesystem::create_directories(packageRoot / "implementation");
    std::filesystem::create_directories(runDir / "constraints");
    std::filesystem::create_directories(runDir / "final");
    for (const auto &name :
         {"tech.lef", "cells.lef", "tt.lib", "example.gds", "tapcell.tcl", "pdn.tcl", "rc.tcl", "rcx.txt"})
        std::ofstream(packageRoot / "implementation" / name) << "# test data\n";
    std::ofstream(runDir / "constraints" / "top.sdc") << "# test data\n";
    for (const auto &name : {"2_floorplan.sdc", "3_place.sdc", "4_cts.sdc", "5_route.sdc"})
        std::ofstream(runDir / "final" / name) << "# test data\n";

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
        "Metal2",
        "Metal5",
        "implementation/tapcell.tcl",
        "implementation/pdn.tcl",
        "implementation/rc.tcl",
        {"FILL1", "FILL2"},
        "implementation/rcx.txt",
    };
    pdk.stacks.push_back(stack);
    package.pdk = pdk;

    std::vector<openvlsi::Diagnostic> diagnostics;
    const auto platform = openvlsi::resolveImplementationPlatform(package, "base", diagnostics);
    REQUIRE(diagnostics.empty());
    REQUIRE(platform.techLef == packageRoot / "implementation" / "tech.lef");

    openvlsi::Project project;
    project.identity = "roundtrip";
    project.name = "roundtrip";
    // 1 database unit = 0.5 nm, so 2000 units = 1 micron.
    project.units = openvlsi::DatabaseUnits{500, 1000};

    openvlsi::ImplementationRun run;
    run.id = 1;
    run.name = "counter";
    run.directory = "build/impl/counter";
    auto &config = run.config;
    config.name = "counter";
    config.top = "counter";
    config.pdk = "example.pdk";
    config.stack = "base";
    config.corner = "tt";
    config.utilization = 0.45;
    config.aspectRatio = 1.25;
    config.dieArea = openvlsi::Rect{-4000, -2000, 100000, 80000};
    config.coreArea = openvlsi::Rect{0, 0, 80000, 60000};
    config.ioHorizontalLayers = {"Metal6", "Metal7"};
    config.placementDensity = 0.6;
    config.timingDriven = true;
    config.routabilityDriven = true;
    config.ctsRootBuffer = "BUF_X4";
    config.ctsBuffers = {"BUF_X1", "BUF_X2"};
    config.routingMinLayer = "Metal3";
    config.routingMaxLayer = "Metal6";
    config.antennaRepair = false;
    config.threads = 4;
    config.pins = {{"clk", "bottom"}, {"a", "left"}, {"b", "left"}, {"c", "top"}, {"bus$[0]", "right"}};
    config.macros = {{"sram_256x16", 4000, -3000, "r0"}, {"pll", -1000, 6000, "MY"}};

    const auto parseRoundTrip = [&](openvlsi::ImplementationStage stage) {
        const auto argv =
            openvlsi::implementationOpenRoadStageArguments(run, platform, project.units, runDir, helper, stage);
        REQUIRE(argv.size() > 2);
        CHECK(argv.front() == helper.generic_string());
        CHECK(argv[1] == openvlsi::implementationStageName(stage));
        const std::vector<std::string> stageArgv(argv.begin() + 1, argv.end());
        const auto parsed = openvlsi::openroad::parseStageArgs(stageArgv);
        REQUIRE(parsed.ok);
        CHECK(parsed.exitCode == 0);
        const auto &job = parsed.job;
        CHECK(job.stage == workerStage(stage));
        CHECK(job.run_dir == runDir.lexically_normal());
        CHECK(job.top == "counter");
        CHECK(job.pdk == "example.pdk");
        CHECK(job.stack == "base");
        CHECK((job.liberty == std::vector<std::filesystem::path>{packageRoot / "implementation" / "tt.lib"}));
        CHECK(job.threads == 4);
        // The helper has never taken a --corner flag from core.
        CHECK(job.corner.empty());
        return std::make_pair(argv, job);
    };

    // Floorplan: pins and macros are forwarded in configuration order, die and
    // core areas convert from database units to microns with a negative origin,
    // and configuration overrides win over platform defaults.
    {
        const auto [argv, job] = parseRoundTrip(openvlsi::ImplementationStage::floorplan);
        CHECK(job.output_db == runDir / "db" / "2_floorplan.odb");
        CHECK(job.output_def == runDir / "def" / "2_floorplan.def");
        CHECK(job.output_sdc == runDir / "final" / "2_floorplan.sdc");
        CHECK(job.sdc == runDir / "constraints" / "top.sdc");
        CHECK(job.metrics_file == runDir / "logs" / "01-floorplan.metrics.json");
        CHECK(job.log_file == runDir / "logs" / "01-floorplan.log");
        CHECK((job.tech_lef == std::vector<std::filesystem::path>{platform.techLef}));
        CHECK((job.cell_lef == std::vector<std::filesystem::path>{platform.cellLef}));
        CHECK(job.verilog == runDir / "synth" / "2_tech_map.v");
        CHECK(job.tapcell_script == platform.tapcellScript);
        CHECK(job.pdn_script == platform.pdnScript);
        CHECK(job.options.site == "example_site");
        CHECK((job.options.io_horizontal_layers == std::vector<std::string>{"Metal6", "Metal7"}));
        CHECK((job.options.io_vertical_layers == std::vector<std::string>{"Metal3"}));
        CHECK(closeTo(job.options.utilization, 0.45));
        CHECK(closeTo(job.options.aspect_ratio, 1.25));
        REQUIRE(job.options.die_area.has_value());
        CHECK(closeTo(job.options.die_area->x, micronsOf(project.units, -4000)));
        CHECK(closeTo(job.options.die_area->y, micronsOf(project.units, -2000)));
        CHECK(closeTo(job.options.die_area->width, micronsOf(project.units, 100000)));
        CHECK(closeTo(job.options.die_area->height, micronsOf(project.units, 80000)));
        REQUIRE(job.options.core_area.has_value());
        CHECK(closeTo(job.options.core_area->x, 0.0));
        CHECK(closeTo(job.options.core_area->y, 0.0));
        CHECK(closeTo(job.options.core_area->width, micronsOf(project.units, 80000)));
        CHECK(closeTo(job.options.core_area->height, micronsOf(project.units, 60000)));
        REQUIRE(job.options.pins.size() == config.pins.size());
        for (std::size_t index = 0; index < config.pins.size(); ++index) {
            CHECK(job.options.pins[index].pin == config.pins[index].pin);
            CHECK(job.options.pins[index].side == config.pins[index].side);
        }
        REQUIRE(job.options.macros.size() == config.macros.size());
        for (std::size_t index = 0; index < config.macros.size(); ++index) {
            CHECK(job.options.macros[index].cell == config.macros[index].cell);
            CHECK(closeTo(job.options.macros[index].x, micronsOf(project.units, config.macros[index].x)));
            CHECK(closeTo(job.options.macros[index].y, micronsOf(project.units, config.macros[index].y)));
            CHECK(job.options.macros[index].orientation == config.macros[index].orientation);
        }
        // Pins and macros never leak into the other options.
        CHECK(closeTo(job.options.placement_density, 0.0));
        CHECK(!job.options.timing_driven);
        CHECK(!job.options.routability_driven);
        CHECK(job.options.cts_root_buffer.empty());
        CHECK(job.options.routing_min_layer.empty());
        CHECK(job.options.fill_cells.empty());
        CHECK(job.options.extraction_model.empty());
        CHECK(job.options.antenna_repair);
        // Per-stage argument ordering: options before stage file lists, pins
        // after die/core bounds, macros after pins, and output files last.
        const auto pinIndex = indexOf(argv, "--pin-placement");
        const auto macroIndex = indexOf(argv, "--macro-placement");
        CHECK(indexOf(argv, "--run-dir") < indexOf(argv, "--top"));
        CHECK(indexOf(argv, "--tech-lef") < indexOf(argv, "--verilog"));
        CHECK(indexOf(argv, "--die-area") < indexOf(argv, "--pin-placement"));
        CHECK(pinIndex < macroIndex);
        CHECK(macroIndex < indexOf(argv, "--input-db") || indexOf(argv, "--input-db") == std::string::npos);
        CHECK(indexOf(argv, "--output-def") < indexOf(argv, "--metrics"));
        CHECK(indexOf(argv, "--metrics") < indexOf(argv, "--log"));
    }

    // Placement applies only placement policy and reads the floorplan checkpoint.
    {
        const auto [argv, job] = parseRoundTrip(openvlsi::ImplementationStage::placement);
        CHECK(job.input_db == runDir / "db" / "2_floorplan.odb");
        CHECK(job.sdc == runDir / "final" / "2_floorplan.sdc");
        CHECK(job.output_db == runDir / "db" / "3_place.odb");
        CHECK(job.output_def == runDir / "def" / "3_place.def");
        CHECK(job.output_sdc == runDir / "final" / "3_place.sdc");
        CHECK(job.metrics_file == runDir / "logs" / "02-placement.metrics.json");
        CHECK(closeTo(job.options.placement_density, 0.6));
        CHECK(job.options.timing_driven);
        CHECK(job.options.routability_driven);
        CHECK(job.options.pins.empty());
        CHECK(job.options.macros.empty());
        CHECK(job.options.cts_root_buffer.empty());
        CHECK(job.options.fill_cells.empty());
        CHECK(job.options.extraction_model.empty());
        CHECK(job.tech_lef.empty());
        CHECK(job.cell_lef.empty());
        CHECK(job.verilog.empty());
        CHECK(job.tapcell_script.empty());
        CHECK(job.pdn_script.empty());
        CHECK(job.output_verilog.empty());
        CHECK(job.output_spef.empty());
        CHECK(job.output_drc.empty());
        CHECK(indexOf(argv, "--pin-placement") == std::string::npos);
        CHECK(indexOf(argv, "--macro-placement") == std::string::npos);
        CHECK(indexOf(argv, "--die-area") == std::string::npos);
    }

    // CTS adds only its buffer options and uses the placement checkpoint.
    {
        const auto [argv, job] = parseRoundTrip(openvlsi::ImplementationStage::cts);
        CHECK(job.input_db == runDir / "db" / "3_place.odb");
        CHECK(job.sdc == runDir / "final" / "3_place.sdc");
        CHECK(job.output_db == runDir / "db" / "4_cts.odb");
        CHECK(job.output_def == runDir / "def" / "4_cts.def");
        CHECK(job.output_sdc == runDir / "final" / "4_cts.sdc");
        CHECK(job.metrics_file == runDir / "logs" / "03-cts.metrics.json");
        CHECK(job.options.cts_root_buffer == "BUF_X4");
        CHECK((job.options.cts_buffers == std::vector<std::string>{"BUF_X1", "BUF_X2"}));
        CHECK(closeTo(job.options.placement_density, 0.0));
        CHECK(indexOf(argv, "--placement-density") == std::string::npos);
    }

    // Routing forwards layer policy and fill cells, and reads the CTS checkpoint.
    {
        const auto [argv, job] = parseRoundTrip(openvlsi::ImplementationStage::routing);
        CHECK(job.input_db == runDir / "db" / "4_cts.odb");
        CHECK(job.sdc == runDir / "final" / "4_cts.sdc");
        CHECK(job.output_db == runDir / "db" / "5_route.odb");
        CHECK(job.output_def == runDir / "def" / "5_route.def");
        CHECK(job.output_sdc == runDir / "final" / "5_route.sdc");
        CHECK(job.output_drc == runDir / "reports" / "route_drc.rpt");
        CHECK(job.metrics_file == runDir / "logs" / "04-route.metrics.json");
        CHECK(job.options.routing_min_layer == "Metal3");
        CHECK(job.options.routing_max_layer == "Metal6");
        CHECK((job.options.fill_cells == std::vector<std::string>{"FILL1", "FILL2"}));
        CHECK(!job.options.antenna_repair);
        CHECK(indexOf(argv, "--no-antenna-repair") != std::string::npos);
        CHECK(job.options.cts_root_buffer.empty());
        CHECK(job.options.cts_buffers.empty());
    }

    // Final stage forwards outputs, extraction model, and reads the routed DB.
    {
        const auto [argv, job] = parseRoundTrip(openvlsi::ImplementationStage::final);
        CHECK(job.input_db == runDir / "db" / "5_route.odb");
        CHECK(job.sdc == runDir / "final" / "5_route.sdc");
        CHECK(job.output_db == runDir / "db" / "6_final.odb");
        CHECK(job.output_def == runDir / "def" / "6_final.def");
        CHECK(job.output_verilog == runDir / "final" / "6_final.v");
        CHECK(job.output_sdc == runDir / "final" / "6_final.sdc");
        CHECK(job.output_spef == runDir / "final" / "6_final.spef");
        CHECK(job.metrics_file == runDir / "logs" / "05-final.metrics.json");
        CHECK(job.options.extraction_model == platform.rcxRules.generic_string());
        CHECK(indexOf(argv, "--extraction-model") != std::string::npos);
        CHECK(indexOf(argv, "--no-antenna-repair") == std::string::npos);
        CHECK(job.options.fill_cells.empty());
        CHECK(job.options.routing_min_layer.empty());
    }

    // Platform defaults fill in when the configuration leaves policy empty, and
    // disabling CTS makes routing read the placement checkpoint.
    {
        auto fallback = run;
        fallback.config.ctsEnabled = false;
        fallback.config.site.clear();
        fallback.config.ioHorizontalLayers.clear();
        fallback.config.routingMinLayer.clear();
        fallback.config.routingMaxLayer.clear();
        const auto routingArgv = openvlsi::implementationOpenRoadStageArguments(
            fallback, platform, project.units, runDir, helper, openvlsi::ImplementationStage::routing);
        const auto parsedRouting =
            openvlsi::openroad::parseStageArgs({routingArgv.begin() + 1, routingArgv.end()});
        REQUIRE(parsedRouting.ok);
        CHECK(parsedRouting.job.input_db == runDir / "db" / "3_place.odb");
        CHECK(parsedRouting.job.sdc == runDir / "final" / "3_place.sdc");
        CHECK(parsedRouting.job.options.routing_min_layer == "Metal2");
        CHECK(parsedRouting.job.options.routing_max_layer == "Metal5");

        const auto floorplanArgv = openvlsi::implementationOpenRoadStageArguments(
            fallback, platform, project.units, runDir, helper, openvlsi::ImplementationStage::floorplan);
        const auto parsedFloorplan =
            openvlsi::openroad::parseStageArgs({floorplanArgv.begin() + 1, floorplanArgv.end()});
        REQUIRE(parsedFloorplan.ok);
        CHECK(parsedFloorplan.job.options.site == "example_site");
        CHECK((parsedFloorplan.job.options.io_horizontal_layers == std::vector<std::string>{"Metal2"}));
        CHECK((parsedFloorplan.job.options.io_vertical_layers == std::vector<std::string>{"Metal3"}));
        CHECK(parsedFloorplan.job.options.fill_cells.empty());
        // Without an extraction rule deck the final stage falls back to the
        // platform RC script.
        auto rcFallbackPlatform = platform;
        rcFallbackPlatform.rcxRules.clear();
        const auto finalArgv = openvlsi::implementationOpenRoadStageArguments(
            fallback, rcFallbackPlatform, project.units, runDir, helper, openvlsi::ImplementationStage::final);
        const auto parsedFinal = openvlsi::openroad::parseStageArgs({finalArgv.begin() + 1, finalArgv.end()});
        REQUIRE(parsedFinal.ok);
        CHECK(parsedFinal.job.options.extraction_model == platform.rcScript.generic_string());
        CHECK(indexOf(finalArgv, "--no-antenna-repair") == std::string::npos);
    }

    // Missing optional input SDC is omitted from the argument list, matching
    // the historical behaviour where the helper only receives existing files.
    {
        std::filesystem::remove(runDir / "final" / "2_floorplan.sdc");
        const auto argv = openvlsi::implementationOpenRoadStageArguments(
            run, platform, project.units, runDir, helper, openvlsi::ImplementationStage::placement);
        const auto parsed = openvlsi::openroad::parseStageArgs({argv.begin() + 1, argv.end()});
        REQUIRE(parsed.ok);
        CHECK(parsed.job.sdc.empty());
    }

    std::filesystem::remove_all(root);
}
