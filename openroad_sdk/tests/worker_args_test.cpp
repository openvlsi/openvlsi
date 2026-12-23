// Fast, dependency-free contract test for the openvlsi-openroad stage
// argument parser. Runs under Bazel without the OpenROAD SDK
// (`bazel test //openvlsi_openroad:worker_args_test`) and mirrors the doctest
// coverage in tests/worker_args_tests.cpp so the helper's option surface stays
// verified in opt-in builds too.

#include "openvlsi_openroad/worker_args.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string &message) {
    if (!condition) {
        std::cerr << "worker_args_test: FAIL: " << message << "\n";
        ++failures;
    }
}

void checkClose(double value, double expected, const std::string &message) {
    const double difference = value > expected ? value - expected : expected - value;
    check(difference < 1e-9, message);
}

void expectRejected(const std::vector<std::string> &args, const std::string &fragment) {
    const auto parsed = openvlsi::openroad::parseStageArgs(args);
    check(!parsed.ok, "expected rejection: " + fragment);
    check(parsed.exitCode == openvlsi::openroad::kWorkerUsageExitCode, "rejection exit code 2: " + fragment);
    check(parsed.error.find(fragment) != std::string::npos, "error message mentions: " + fragment);
}

} // namespace

int main() {
    const std::vector<std::string> args = {
        "floorplan",
        "--run-dir", "/tmp/worker-args-bazel/run",
        "--top", "counter",
        "--pdk", "example.pdk",
        "--stack", "base",
        "--tech-lef", "tech.lef",
        "--cell-lef", "cells.lef",
        "--liberty", "tt.lib",
        "--verilog", "synth/2_tech_map.v",
        "--site", "unit",
        "--io-horizontal", "Metal2,Metal4",
        "--io-vertical", "Metal3",
        "--utilization", "0.45",
        "--aspect-ratio", "1.25",
        "--die-area", "-10", "-5", "90", "95",
        "--core-area", "0", "0", "50", "40",
        "--pin-placement", "left", "a",
        "--pin-placement", "right", "b",
        "--macro-placement", "sram_256x16", "12.5", "-3.25", "r0",
        "--macro-placement", "pll", "0", "0", "MX",
        "--threads", "4",
        "--output-def", "def/2_floorplan.def",
        "--metrics", "logs/01-floorplan.metrics.json",
        "--log", "logs/01-floorplan.log",
    };
    const auto parsed = openvlsi::openroad::parseStageArgs(args);
    check(parsed.ok, "valid floorplan arguments parse: " + parsed.error);
    check(parsed.exitCode == 0, "success exits 0");
    const auto &job = parsed.job;
    check(job.stage == openvlsi::openroad::Stage::floorplan, "stage name");
    check(job.run_dir == std::filesystem::path("/tmp/worker-args-bazel/run"), "run dir");
    check(job.top == "counter", "top");
    check(job.tech_lef == std::vector<std::filesystem::path>{"/tmp/worker-args-bazel/run/tech.lef"},
          "relative tech LEF resolves against run dir");
    check(job.options.pins.size() == 2 && job.options.pins[0].side == "left" && job.options.pins[0].pin == "a" &&
              job.options.pins[1].side == "right" && job.options.pins[1].pin == "b",
          "pin placement order");
    check(job.options.macros.size() == 2 && job.options.macros[0].cell == "sram_256x16" &&
              job.options.macros[1].orientation == "MX",
          "macro placement order and orientation");
    checkClose(job.options.macros[0].x, 12.5, "macro x");
    checkClose(job.options.macros[0].y, -3.25, "macro y");
    check(job.options.die_area.has_value() && job.options.die_area->x == -10.0 && job.options.die_area->y == -5.0 &&
              job.options.die_area->width == 100.0 && job.options.die_area->height == 100.0,
          "die area rect with negative origin");
    check(job.options.io_horizontal_layers == std::vector<std::string>{"Metal2", "Metal4"}, "io horizontal split");
    check(job.threads == 4, "threads");
    check(job.output_def == std::filesystem::path("/tmp/worker-args-bazel/run/def/2_floorplan.def"), "output def");

    // Every stage name is accepted.
    for (const auto *name : {"floorplan", "placement", "cts", "routing", "final"}) {
        const auto stage = openvlsi::openroad::parseStageArgs({name, "--run-dir", "/tmp/worker-args-bazel/run"});
        check(stage.ok, std::string("stage name accepted: ") + name);
    }

    expectRejected({}, "Missing stage name");
    expectRejected({"signoff", "--run-dir", "/tmp/run"}, "Unknown stage: signoff");
    expectRejected({"floorplan", "--run-dir", "/tmp/run", "--bogus"}, "Unknown option: --bogus");
    expectRejected({"floorplan", "--run-dir"}, "Missing value for --run-dir");
    expectRejected({"floorplan", "--run-dir", "/tmp/run", "--utilization", "abc"}, "Invalid number");
    expectRejected({"floorplan", "--run-dir", "/tmp/run", "--pin-placement", "middle", "a"}, "Invalid pin side");
    expectRejected({"floorplan", "--run-dir", "/tmp/run", "--macro-placement", "sram", "0", "0", "r45"},
                   "Invalid macro orientation");
    expectRejected({"floorplan", "--top", "counter"}, "--run-dir is required");

    // Case-insensitive macro orientations keep the stored value verbatim.
    const auto mixedCase = openvlsi::openroad::parseStageArgs(
        {"floorplan", "--run-dir", "/tmp/worker-args-bazel/run", "--macro-placement", "pll", "1", "2", "Mx90"});
    check(mixedCase.ok && mixedCase.job.options.macros.size() == 1 &&
              mixedCase.job.options.macros[0].orientation == "Mx90",
          "mixed-case macro orientation");

    if (failures != 0) {
        std::cerr << "worker_args_test: " << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "worker_args_test: PASS\n";
    return 0;
}
