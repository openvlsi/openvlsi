#!/usr/bin/env python3
"""Smoke-test the openvlsi-mcp schematic, simulation, and diagnostics tools.

The script discovers the build directory from ``OPENVLSI_BUILD_DIR`` or the
``build/<host>/<arch>/{release,debug}`` layout. Choose what to run with:

    python3 tests/mcp_tools_smoke.py --suite fast      # no external tools
    python3 tests/mcp_tools_smoke.py --suite external  # iverilog/vvp/ngspice sections
    python3 tests/mcp_tools_smoke.py --suite all       # fast + external (default)

External-tool sections report ``SKIP: <section>: missing external tool(s): ...``
instead of failing when iverilog, vvp, or ngspice is unavailable.
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from _support import build_executable, missing_tools, require_build_dir, skip

OPENVLSI_MCP: Path | None = None
OPENVLSI_CLI: Path | None = None


def configure_build_paths() -> None:
    """Resolve the built openvlsi-mcp/openvlsi-cli executables to exercise."""
    global OPENVLSI_MCP, OPENVLSI_CLI
    build_dir = require_build_dir(
        ("openvlsi-mcp", "openvlsi-cli"),
        purpose="The MCP smoke test drives openvlsi-mcp and openvlsi-cli from the same build directory.",
        hint="openvlsi-mcp openvlsi-cli",
    )
    OPENVLSI_MCP = build_executable(build_dir, "openvlsi-mcp")
    OPENVLSI_CLI = build_executable(build_dir, "openvlsi-cli")


class MCP:
    def __init__(
        self,
        project: Path | None = None,
        cwd: Path | None = None,
        env: dict[str, str] | None = None,
    ):
        command = [str(OPENVLSI_MCP)]
        if project is not None:
            command += ["--project", str(project)]
        self.process = subprocess.Popen(
            command,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            cwd=cwd,
            env=env,
        )
        self.next_id = 1
        self.call(
            "initialize",
            {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {"name": "mcp-tools-smoke", "version": "1"},
            },
        )

    def call(self, method: str, params: dict) -> dict:
        self.next_id += 1
        request = {
            "jsonrpc": "2.0",
            "id": self.next_id,
            "method": method,
            "params": params,
        }
        self.process.stdin.write(json.dumps(request) + "\n")
        self.process.stdin.flush()
        while True:
            line = self.process.stdout.readline()
            if not line:
                raise RuntimeError(
                    "openvlsi-mcp closed unexpectedly:\n" + self.process.stderr.read()
                )
            try:
                message = json.loads(line)
            except json.JSONDecodeError as error:
                raise RuntimeError(
                    f"Invalid JSON-RPC response for {method}: {error}: {line[:500]!r}"
                ) from error
            if message.get("id") != self.next_id:
                continue
            if "error" in message:
                raise RuntimeError(json.dumps(message["error"]))
            return message["result"]

    def tool(self, tool_name: str, **arguments) -> dict:
        result = self.call("tools/call", {"name": tool_name, "arguments": arguments})
        text = result["content"][0]["text"]
        if result.get("isError"):
            raise RuntimeError(text)
        try:
            return json.loads(text)
        except json.JSONDecodeError as error:
            raise RuntimeError(
                f"Invalid JSON from {tool_name}: {error}: {text[:500]!r}"
            ) from error

    def tool_error(self, tool_name: str, **arguments) -> str:
        """Call a tool that is expected to fail and return its error text."""
        result = self.call("tools/call", {"name": tool_name, "arguments": arguments})
        if not result.get("isError"):
            raise RuntimeError(f"{tool_name} unexpectedly succeeded")
        return result["content"][0]["text"]

    def close(self):
        self.process.terminate()
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.process.kill()


def _create_text_test(mcp):
    """Create the RC text schematic shared by the analog simulation checks."""
    text_cell = mcp.tool(
        "schematic_create_text",
        name="text_test",
        text="* rc\nV1 in 0 1\nR1 in out 1k\nC1 out 0 1p\n.tran 1n 1u\n.end\n",
    )
    mcp.tool(
        "schematic_set_text",
        schematic=text_cell["id"],
        text="* rc updated\nV1 in 0 1\nR1 in out 1k\nC1 out 0 1p\n.tran 1n 1u\n.end\n",
    )


def _create_digital_fixture(mcp):
    """Create the digital SystemVerilog fixture used by the external smoke suite."""
    sv_source = (
        "`timescale 1ns/1ps\n"
        "module sv_smoke_tb;\n"
        "    logic clk = 1'b0;\n"
        "    logic q = 1'b0;\n"
        "    always #5 clk = ~clk;\n"
        "    always_ff @(posedge clk) q <= ~q;\n"
        "    initial #40 $finish;\n"
        "endmodule\n"
    )
    sv_cell = mcp.tool(
        "schematic_create_systemverilog",
        name="sv_smoke",
        text=sv_source,
    )
    assert sv_cell["kind"] == "systemverilog", sv_cell
    sv_info = mcp.tool("schematic_info", schematic="sv_smoke")
    assert sv_info["systemverilog"] is True, sv_info
    assert "module sv_smoke_tb" in sv_info["source"], sv_info
    updated_sv = mcp.tool(
        "schematic_set_text",
        schematic="sv_smoke",
        kind="systemverilog",
        text=sv_source + "// updated through schematic_set_text\n",
    )
    assert updated_sv["kind"] == "systemverilog", updated_sv


def _run_digital_smoke(mcp):
    """Run digital simulation and VCD graph assertions (requires iverilog and vvp)."""
    mcp.tool(
        "simulation_create",
        name="sv_sim",
        schematic="sv_smoke",
    )
    dry_sim = mcp.tool("simulation_delete", simulation="sv_sim", dry_run=True)
    assert dry_sim["deleted"] is False and dry_sim["dry_run"] is True, dry_sim
    sv_run = mcp.tool("simulation_run", simulation="sv_sim")
    assert sv_run["state"] == "succeeded", sv_run
    assert sv_run["trace_count"] >= 2, sv_run
    sv_signals = set(sv_run["available_signals"])
    assert any(name == "clk" or name.endswith(".clk") for name in sv_signals), sv_run
    assert any(name == "q" or name.endswith(".q") for name in sv_signals), sv_run
    sv_graphs = mcp.tool("simulation_graph_list", simulation="sv_sim")
    assert sv_graphs and sv_graphs[0]["y_signals"], sv_graphs
    assert any(name.endswith(".clk") for name in sv_graphs[0]["y_signals"]), sv_graphs
    sv_stored = mcp.tool("simulation_result", simulation="sv_sim")
    assert sv_stored["state"] == "succeeded", sv_stored
    assert sv_stored["time_points"] > 1, sv_stored


def _create_mixed_fixtures(mcp):
    """Create the mixed-signal schematic hierarchy shared by the simulation checks."""
    mcp.tool(
        "schematic_create_systemverilog",
        name="bus_buffer",
        text=(
            "module bus_buffer(input logic [1:0] in, output logic [1:0] out);\n"
            "    assign out = in;\n"
            "endmodule\n"
        ),
    )
    mcp.tool("schematic_create", name="bus_top")
    bus_instance = mcp.tool(
        "schematic_add_hdl_instance",
        cell="bus_top",
        source_cell="bus_buffer",
        name="U1",
        x=0,
        y=0,
        bus_mode="flatten",
    )
    bus_pins = {pin["name"] for pin in bus_instance["pins"]}
    assert {"in[0]", "in[1]", "out[0]", "out[1]"}.issubset(bus_pins), bus_instance
    bus_ports = mcp.tool("schematic_hdl_ports", schematic="bus_buffer")
    assert bus_ports["ports"][0]["width"] == 2, bus_ports

    mixed_source = (
        "module mixed_buffer(input logic in, output logic out);\n"
        "    assign out = in;\n"
        "endmodule\n"
    )
    mcp.tool(
        "schematic_create_systemverilog",
        name="mixed_buffer",
        text=mixed_source,
    )
    mcp.tool("schematic_create", name="auto_symbol_top")
    auto_symbol = mcp.tool(
        "schematic_add_symbol",
        cell="auto_symbol_top",
        name="auto_buffer_symbol",
        source_cell="mixed_buffer",
    )
    assert {pin["name"] for pin in auto_symbol["pins"]} == {"in", "out"}, auto_symbol
    assert all(pin["width"] == 1 for pin in auto_symbol["pins"]), auto_symbol
    mcp.tool("schematic_create", name="mixed_top")
    mcp.tool(
        "schematic_add_hdl_instance",
        cell="mixed_top",
        source_cell="mixed_buffer",
        name="U1",
        x=0,
        y=0,
    )
    mcp.tool(
        "schematic_add_symbol",
        cell="mixed_top",
        name="Voltage Source",
        pins=[
            {"name": "+", "x": -100, "y": 0, "direction": "right"},
            {"name": "-", "x": 100, "y": 0, "direction": "right"},
        ],
    )
    mcp.tool(
        "schematic_add_instance",
        cell="mixed_top",
        symbol="Voltage Source",
        name="V1",
        x=0,
        y=0,
    )
    mcp.tool(
        "schematic_set_parameter",
        cell="mixed_top",
        instance="V1",
        name="value",
        value="PULSE(0 1 5n 1n 1n 20n 40n)",
    )
    mcp.tool(
        "schematic_add_symbol",
        cell="mixed_top",
        name="Resistor",
        pins=[
            {"name": "1", "x": -100, "y": 0, "direction": "right"},
            {"name": "2", "x": 100, "y": 0, "direction": "right"},
        ],
    )
    mcp.tool(
        "schematic_add_instance",
        cell="mixed_top",
        symbol="Resistor",
        name="R1",
        x=200,
        y=0,
    )
    mcp.tool(
        "schematic_set_parameter",
        cell="mixed_top",
        instance="R1",
        name="resistance",
        value="1k",
    )
    mcp.tool(
        "schematic_add_symbol",
        cell="mixed_top",
        name="Ground",
        pins=[{"name": "G", "x": 0, "y": 0, "direction": "right"}],
    )
    mcp.tool(
        "schematic_add_instance",
        cell="mixed_top",
        symbol="Ground",
        name="GND1",
        x=0,
        y=200,
    )
    mcp.tool(
        "schematic_add_net",
        cell="mixed_top",
        name="in",
        pins=["U1.in", "V1.+"],
    )
    mcp.tool(
        "schematic_add_net",
        cell="mixed_top",
        name="0",
        pins=["V1.-", "R1.2", "GND1.G"],
    )
    mcp.tool(
        "schematic_add_net",
        cell="mixed_top",
        name="out",
        pins=["U1.out", "R1.1"],
    )
    hdl_ports = mcp.tool("schematic_hdl_ports", schematic="mixed_buffer")
    assert hdl_ports["module"] == "mixed_buffer", hdl_ports
    assert {port["name"] for port in hdl_ports["ports"]} == {"in", "out"}, hdl_ports
    mixed_validation = mcp.tool("schematic_validate_hierarchy", schematic="mixed_top")
    assert mixed_validation["ok"] is True, mixed_validation
    assert mixed_validation["hdl_instances"][0]["instance"] == "U1", mixed_validation


def _run_mixed_smoke(mcp):
    """Run mixed-signal co-simulation assertions (requires iverilog, vvp, ngspice)."""
    mcp.tool(
        "simulation_create",
        name="mixed_sim",
        schematic="mixed_top",
        stop=20e-9,
        step=1e-9,
        signals="v(out)",
    )
    mixed_run = mcp.tool("simulation_run", simulation="mixed_sim")
    assert mixed_run["state"] == "succeeded", mixed_run
    assert mixed_run["analysis"] == "mixed", mixed_run
    mixed_signals = set(mixed_run["available_signals"])
    assert any(
        name == "U1.out" or name.endswith(".U1.out") for name in mixed_signals
    ), mixed_run
    assert any(name.lower() in {"v(out)", "out"} for name in mixed_signals), mixed_run
    sampled = mcp.tool(
        "simulation_trace",
        simulation="mixed_sim",
        signals=["U1.out"],
        max_points=16,
    )
    assert sampled["returned_points"] <= 16, sampled
    assert sampled["signals"][0]["name"].endswith("U1.out"), sampled
    mcp.tool(
        "simulation_create",
        name="mixed_bad_probe",
        schematic="mixed_top",
        stop=20e-9,
        step=1e-9,
        signals="v(U1.out)",
    )
    bad_probe = mcp.tool("simulation_run", simulation="mixed_bad_probe")
    assert bad_probe["state"] == "succeeded", bad_probe
    assert any("without v(" in hint for hint in bad_probe.get("hints", [])), bad_probe


def _run_analog_smoke(mcp):
    """Run ngspice analog simulation, measurement, experiment, and graph assertions."""
    mcp.tool(
        "simulation_create",
        name="rc_sim",
        schematic="text_test",
        analysis="tran",
        stop=1e-6,
        step=1e-9,
        signals="in,out",
    )
    run = mcp.tool("simulation_run", simulation="rc_sim")
    assert run["state"] == "succeeded", run
    assert run["trace_count"] >= 2, run
    assert "available_signals" in run and "netlist" in run
    stored = mcp.tool("simulation_result", simulation="rc_sim")
    assert stored["state"] == "succeeded", stored
    signals = mcp.tool("simulation_signals", simulation="rc_sim")
    assert {"in", "out"}.issubset(set(signals["available_signals"]))
    measured = mcp.tool("simulation_measure", simulation="rc_sim", signal="out")
    assert measured["measurements"], measured
    assert "zero_crossings" in measured["measurements"][0], measured
    assert "amplitude" in measured["measurements"][0], measured
    slew = mcp.tool(
        "simulation_measure",
        simulation="rc_sim",
        metric="slew_rate",
        signal="out",
    )
    assert slew["valid"] is True, slew
    configured = mcp.tool(
        "simulation_update",
        simulation="rc_sim",
        temperature=27,
        corners=[
            {"name": "tt", "temperature": 27},
            {"name": "ff", "temperature": 85, "source_overrides": {"V1": 1.1}},
        ],
        measurements=[
            {"name": "slew", "metric": "slew_rate", "signal": "out"},
        ],
    )
    assert len(configured["corners"]) == 2, configured
    experiment = mcp.tool(
        "simulation_experiment",
        simulation="rc_sim",
        timeout_ms=30000,
        store=False,
    )
    assert len(experiment["points"]) == 2, experiment
    assert experiment["points"][0]["state"] == "succeeded", experiment
    assert experiment["points"][0]["measurements"], experiment

    graphs = mcp.tool("simulation_graph_list", simulation="rc_sim")
    assert graphs, graphs
    graph_id = graphs[0]["id"]
    analyzed = mcp.tool(
        "simulation_graph_update",
        simulation="rc_sim",
        graph=graph_id,
        view="db",
        fft={"enabled": True, "window": "hann", "points": 512},
        derived_traces=[{"name": "slope", "expression": "derivative(out)"}],
        markers=[{"label": "M1", "signal": "out", "x": 1e-7, "y": 0.1}],
    )
    assert analyzed["view"] == "db", analyzed
    assert analyzed["fft"]["enabled"] is True, analyzed
    assert analyzed["derived_traces"][0]["name"] == "slope", analyzed
    assert analyzed["markers"][0]["label"] == "M1", analyzed

    runs = mcp.tool("simulation_runs", simulation="rc_sim")
    assert runs["runs"], runs
    overlaid = mcp.tool(
        "simulation_graph_update",
        simulation="rc_sim",
        graph=graph_id,
        overlays=[{"run_id": runs["runs"][0]["run_id"], "label": "tt"}],
    )
    assert overlaid["overlays"], overlaid

    waveform = mcp.tool(
        "simulation_waveform",
        simulation="rc_sim",
        signals="out",
        view="db",
        derived=[{"name": "slope", "expression": "derivative(out)"}],
        max_points=64,
    )
    names = [series["name"] for series in waveform["series"]]
    assert "slope" in names, waveform
    assert all(len(series["x"]) <= 65 for series in waveform["series"]), waveform
    spectrum = mcp.tool(
        "simulation_waveform",
        simulation="rc_sim",
        signals="out",
        fft={"enabled": True, "window": "hann", "points": 512},
    )
    assert spectrum["series"][0]["x_unit"] == "Hz", spectrum


def _run_fast_suite(mcp: MCP, project: Path, temporary: str) -> None:
    """Run checks that need only the built openvlsi-mcp/openvlsi-cli binaries.

    No iverilog, ngspice executable, PDK packages, yosys, klayout, the OpenROAD
    helper, or openvlsipy are required. Optional PDK checks run when a package
    repository is installed and report a SKIP when none is available.
    """
    tools = {tool["name"] for tool in mcp.call("tools/list", {})["tools"]}
    for required in {
        "openvlsi_doctor",
        "schematic_list",
        "schematic_info",
        "schematic_add_symbol",
        "schematic_add_pin",
        "schematic_add_net",
        "schematic_netlist",
        "schematic_wrap",
        "project_repair",
        "project_set_package_trust",
        "simulation_result",
        "simulation_signals",
        "simulation_measure",
        "simulation_corner_defaults",
        "simulation_experiment",
        "pdk_info",
        "pdk_build",
        "schematic_create_systemverilog",
        "schematic_hdl_ports",
        "schematic_add_hdl_instance",
        "schematic_set_parameter",
        "schematic_validate_hierarchy",
        "schematic_add_component",
        "schematic_list_symbols",
        "schematic_add_circuit",
        "schematic_validate",
        "schematic_set_cell_parameter",
        "schematic_remove_cell_parameter",
        "schematic_import_spice",
        "simulation_trace",
        "simulation_runs",
        "simulation_waveform",
        "openvlsi_help",
        "layout_add_instance",
        "layout_add_port",
        "layout_duplicate",
        "layout_array",
        "layout_arrange",
        "layout_bind_device",
        "layout_unbind_device",
        "layout_device_links",
        "layout_link_schematic",
        "layout_unlink_schematic",
        "layout_api",
        "layout_validate_script",
        "layout_create_procedural",
        "layout_regenerate",
        "layout_get_script",
        "layout_set_script",
        "layout_set_parameter",
        "layout_list_ports",
        "layout_update_port",
        "layout_remove_port",
        "layout_add_net",
        "layout_assign_port_net",
        "layout_info",
        "layout_connectivity",
        "layout_list",
        "layout_import_gds",
        "layout_import_lef",
        "layout_export_gds",
        "layout_export_lef",
        "layout_export_def",
        "layout_import_def",
        "pex_run",
        "implementation_create",
        "implementation_update",
        "implementation_list",
        "implementation_status",
        "implementation_top_level_pins",
        "implementation_toolchain",
        "implementation_prepare",
        "implementation_map",
        "implementation_run",
        "implementation_log",
        "implementation_cancel",
        "implementation_import_layout",
        "implementation_export_gds",
        "implementation_delete",
        "drc_run",
    }:
        if required not in tools:
            raise RuntimeError(f"Missing MCP tool: {required}")

    version = mcp.tool("openvlsi_version")
    assert version.get("commit"), version
    assert version.get("build_time"), version
    assert "project_repair" in version.get("features", []), version
    assert "pdk_build" in version.get("features", []), version
    assert "layout_pex" in version.get("features", []), version
    assert "pex_device_extraction" in version.get("features", []), version
    build_targets = version.get("build_targets")
    assert isinstance(build_targets, dict), version
    for target_name in ("gui", "python", "openroad"):
        assert isinstance(build_targets.get(target_name), bool), (
            target_name,
            build_targets,
        )

    pdks = mcp.tool("pdk_info").get("pdks", [])
    if pdks:
        pdk = pdks[0]
        package = pdk["package"]
        trusted = mcp.tool("project_set_package_trust", package=pdk["id"], trusted=True)
        assert package in trusted["trusted_packages"], trusted
        assert package in mcp.tool("project_summary")["trusted_packages"]
        untrusted = mcp.tool(
            "project_set_package_trust", package=pdk["id"], trusted=False
        )
        assert package not in untrusted["trusted_packages"], untrusted

        script = "layout.plan(devices=[], rows=1)\n"
        first_layout = mcp.tool(
            "layout_create_procedural",
            name="idempotent_layout",
            pdk=pdk["id"],
            script=script,
            regenerate=False,
        )
        second_layout = mcp.tool(
            "layout_create_procedural",
            name="idempotent_layout",
            pdk=pdk["id"],
            script=script + "# updated\n",
            regenerate=False,
        )
        assert first_layout["id"] == second_layout["id"], (
            first_layout,
            second_layout,
        )
        assert second_layout["updated"] is True, second_layout

        api = mcp.tool("layout_api", pdk=pdk["id"])
        assert api["api_version"] == 1, api
        assert any(item["name"] == "Layout" for item in api["classes"]), api
        assert api.get("devices", {}).get("names"), api
        detail = mcp.tool("layout_api", name="device")
        assert "device_name" in detail["method"]["signature"], detail
        assert detail["method"]["example"], detail
        method_names = {item["name"] for item in api["methods"]}
        device_name = next(
            name for name in api["devices"]["names"] if name not in method_names
        )
        device_detail = mcp.tool("layout_api", name=device_name, pdk=pdk["id"])
        assert "device" in device_detail or "devices" in device_detail, device_detail
        search = mcp.tool("layout_api", query="route")
        assert any(item["name"] == "route" for item in search["methods"]), search
        canonical = api["canonical_example"]
        validated = mcp.tool("layout_validate_script", script=canonical, pdk=pdk["id"])
        assert validated["ok"], validated
        bad_script = (
            'layout.plan(devices=["X1"], rows=1)\n'
            'X1 = layout.add("X1", "sg13_lv_nmos", w=20, l=0.13)\n'
            "layout.finish_placement()\n"
        )
        rejected = mcp.tool("layout_validate_script", script=bad_script, pdk=pdk["id"])
        codes = {item["code"] for item in rejected["diagnostics"]}
        assert "layout.api.device_constructor_misuse" in codes, rejected
        missing_finish = mcp.tool(
            "layout_validate_script",
            script=(
                'layout.plan(devices=["M1"], rows=1)\n'
                'M1 = layout.device("nmos", name="M1")\n'
                "layout.add(M1)\n"
            ),
            pdk=pdk["id"],
        )
        codes = {item["code"] for item in missing_finish["diagnostics"]}
        assert "layout.contract.missing_finish" in codes, missing_finish
    else:
        skip("optional PDK procedural layout checks", "no PDK packages installed")
    assert "polygon_device_extraction" in version.get("features", []), version
    assert "systemverilog_cells" in version.get("features", []), version
    assert "digital_hdl" in version.get("features", []), version
    assert "vcd_graphs" in version.get("features", []), version
    assert "hdl_hierarchy" in version.get("features", []), version
    assert "mixed_signal" in version.get("features", []), version
    assert "agent_authoring" in version.get("features", []), version
    assert "simulation_trace" in version.get("features", []), version
    assert "implementation_gds" in version.get("features", []), version
    assert "drc_gdscheck" in version.get("features", []), version
    assert "layout_references" in version.get("features", []), version
    assert "project_migrate" not in version.get("features", []), version

    # Keep the smoke test independent of optional PDK packages.
    mcp.tool("schematic_create", name="ring_test", pdk="generic")
    for symbol in ("inv1", "inv2"):
        mcp.tool(
            "schematic_add_symbol",
            cell="ring_test",
            name=symbol,
            pins=[
                {"name": "A", "x": 0, "y": 0, "direction": "left"},
                {"name": "Y", "x": 100, "y": 0, "direction": "right"},
            ],
        )
    mcp.tool(
        "schematic_add_instance",
        cell="ring_test",
        symbol="inv1",
        name="I1",
        x=0,
        y=0,
    )
    mcp.tool(
        "schematic_add_instance",
        cell="ring_test",
        symbol="inv2",
        name="I2",
        x=200,
        y=0,
    )
    mcp.tool("schematic_add_net", cell="ring_test", name="n1", pins=["I1.Y", "I2.A"])

    info = mcp.tool("schematic_info", schematic="ring_test")
    assert len(info["symbols"]) == 2
    assert len(info["instances"]) == 2
    assert len(info["nets"]) == 1
    assert info["symbols"][0]["pins"]
    mcp.tool("schematic_netlist", schematic="ring_test")
    wrapped = mcp.tool(
        "schematic_wrap",
        schematic="ring_test",
        instances="I1,I2",
        name="ring_wrapped",
    )
    assert wrapped["cell"], wrapped
    assert wrapped["instance"], wrapped
    wrapped_info = mcp.tool("schematic_info", schematic="ring_wrapped")
    assert len(wrapped_info["instances"]) == 2, wrapped_info
    assert len(wrapped_info["nets"]) == 1, wrapped_info

    mcp.tool("layout_create", name="pin_test")
    mcp.tool("layout_create", name="arrange_test")
    mcp.tool("layout_add_layer", name="Metal1", number=1)
    arrange_rect = mcp.tool(
        "layout_add_rectangle",
        cell="arrange_test",
        layer="Metal1",
        x=0,
        y=0,
        width=100,
        height=100,
    )
    arrange_rect2 = mcp.tool(
        "layout_add_rectangle",
        cell="arrange_test",
        layer="Metal1",
        x=300,
        y=50,
        width=50,
        height=50,
    )
    duplicate = mcp.tool(
        "layout_duplicate",
        cell="arrange_test",
        shapes=str(arrange_rect["id"]),
    )
    assert len(duplicate["shapes"]) == 1, duplicate
    array = mcp.tool(
        "layout_array",
        cell="arrange_test",
        shapes=str(arrange_rect["id"]),
        rows=2,
        columns=2,
        x_pitch=200,
        y_pitch=150,
    )
    assert len(array["shapes"]) == 3, array
    mcp.tool(
        "layout_arrange",
        cell="arrange_test",
        shapes=f"{arrange_rect['id']},{arrange_rect2['id']}",
        operation="left",
    )

    mcp.tool("schematic_create", name="bind_test")
    bind_component = mcp.tool(
        "schematic_add_component",
        cell="bind_test",
        type="resistor",
        name="R1",
        x=0,
        y=0,
    )
    bind_layout = mcp.tool(
        "layout_create_from_schematic",
        schematic="bind_test",
        name="bind_layout",
    )
    bind_links = mcp.tool("layout_device_links", cell="bind_layout")
    assert len(bind_links["links"]) == 1, bind_links
    first_link = bind_links["links"][0]
    mcp.tool(
        "layout_unbind_device",
        cell="bind_layout",
        device=str(first_link["layout_object"]),
    )
    assert not mcp.tool("layout_device_links", cell="bind_layout")["links"]
    mcp.tool(
        "layout_bind_device",
        cell="bind_layout",
        device=str(first_link["layout_object"]),
        schematic="bind_test",
        schematic_device=str(bind_component["instance"]),
    )
    assert len(mcp.tool("layout_device_links", cell="bind_layout")["links"]) == 1
    bind_report = mcp.tool(
        "lvs_run",
        layout="bind_layout",
        schematic="bind_test",
    )
    assert bind_report["schema_version"] == 2, bind_report
    assert bind_report["devices"], bind_report
    assert bind_report["devices"][0]["method"] == "linked", bind_report
    bind_layout_info = mcp.tool("layout_info", cell="bind_layout")
    assert bind_layout_info["schematic"] == "bind_test", bind_layout_info
    mcp.tool("layout_unlink_schematic", cell="bind_layout")
    assert mcp.tool("layout_info", cell="bind_layout")["schematic"] is None
    mcp.tool("layout_link_schematic", cell="bind_layout", schematic="bind_test")
    assert mcp.tool("layout_info", cell="bind_layout")["schematic"] == "bind_test"

    procedural = mcp.tool("layout_create_procedural", name="proc_test")
    assert procedural["generated"], procedural
    assert procedural["generated_cell"], procedural
    script_info = mcp.tool("layout_get_script", layout="proc_test")
    assert script_info["parameters"], script_info
    parameter_name = script_info["parameters"][0]["name"]
    parameter = mcp.tool(
        "layout_set_parameter",
        layout="proc_test",
        name=parameter_name,
        value="6",
    )
    assert parameter["needs_regeneration"] is True, parameter
    mcp.tool("layout_regenerate", layout="proc_test")
    script_info = mcp.tool("layout_get_script", layout="proc_test")
    assert script_info["needs_regeneration"] is False, script_info
    script = script_info["script"]
    assert "layout.layer" in script, script
    mcp.tool(
        "layout_set_script",
        layout="proc_test",
        script=script + "\nmetal1.rectangle(0, 0, 100, 100)\n",
    )
    procedural_info = mcp.tool("layout_info", cell="proc_test")
    assert procedural_info["procedural"] is True, procedural_info
    assert procedural_info["needs_regeneration"] is True, procedural_info
    regenerated = mcp.tool("layout_regenerate", layout="proc_test")
    assert regenerated["ok"] is True, regenerated
    procedural_info = mcp.tool("layout_info", cell="proc_test")
    assert procedural_info["needs_regeneration"] is False, procedural_info
    route_script = (
        'metal1 = layout.layer("Metal1", 1)\n'
        'metal1.rectangle(0, 0, 100, 100, net="A")\n'
        'metal1.rectangle(1000, 0, 100, 100, net="A")\n'
        "layout.route((0, 0, 100, 100), (1000, 0, 100, 100),\n"
        '             "Metal1", 50, net="A",\n'
        '             start_side="right", end_side="left")\n'
    )
    mcp.tool("layout_set_script", layout="proc_test", script=route_script)
    regenerated = mcp.tool("layout_regenerate", layout="proc_test")
    assert regenerated["ok"] is True, regenerated
    connectivity = mcp.tool(
        "layout_connectivity", cell=str(procedural["generated_cell"])
    )
    assert any(
        net["name"] == "A" and len(net["shapes"]) >= 3 for net in connectivity["nets"]
    ), connectivity
    mcp.tool("layout_add_layer", name="Metal1", number=8)
    mcp.tool("layout_add_net", cell="pin_test", name="VIN")
    mcp.tool(
        "layout_add_port",
        cell="pin_test",
        name="VIN",
        layer="Metal1",
        x=0,
        y=0,
        width=400,
        height=400,
        direction="input",
        side="left",
        net="VIN",
        label="VIN",
    )
    layouts = mcp.tool("layout_list", limit=1)
    assert len(layouts["layouts"]) == 1, layouts
    assert layouts["pagination"]["total"] >= 2, layouts
    dry_delete = mcp.tool("layout_delete", layout="pin_test", dry_run=True)
    assert dry_delete["deleted"] is False and dry_delete["dry_run"] is True, dry_delete
    ports = mcp.tool("layout_list_ports", cell="pin_test")["ports"]
    assert len(ports) == 1, ports
    assert ports[0]["direction"] == "input", ports
    info = mcp.tool("layout_info", cell="pin_test")
    assert info["ports"][0]["name"] == "VIN", info
    assert info["nets"][0]["name"] == "VIN", info
    mcp.tool(
        "layout_add_rectangle",
        cell="pin_test",
        layer="Metal1",
        x=0,
        y=0,
        width=2000,
        height=2000,
    )
    connectivity = mcp.tool("layout_connectivity", cell="pin_test")
    assert connectivity["nets"], connectivity
    pex = mcp.tool("pex_run", layout="pin_test")
    assert pex["schematic"], pex
    assert pex["nets"], pex
    assert "devices" in pex and not pex["devices"], pex
    assert pex["devices_from_layout"] is False, pex
    assert "RPEX1 VIN PEXRC1" in pex["source"], pex
    assert "CPEX1 PEXRC1 0" in pex["source"], pex
    exports = Path(temporary) / "exports"
    exports.mkdir()
    for tool_name, suffix, marker in (
        ("layout_export_gds", ".gds", None),
        ("layout_export_lef", ".lef", "PIN VIN"),
        ("layout_export_def", ".def", "VIN"),
    ):
        path = exports / ("pin_test" + suffix)
        mcp.tool(tool_name, cell="pin_test", path=str(path))
        assert path.is_file() and path.stat().st_size > 0, path
        if marker:
            assert marker in path.read_text(), (tool_name, path.read_text())
    imported_gds = mcp.tool(
        "layout_import_gds",
        path=str(exports / "pin_test.gds"),
        name_prefix="gds",
    )
    assert imported_gds["cells"], imported_gds
    imported_lef = mcp.tool(
        "layout_import_lef",
        path=str(exports / "pin_test.lef"),
        name_prefix="lef",
    )
    assert imported_lef["cells"], imported_lef
    mcp.tool(
        "layout_update_port",
        cell="pin_test",
        port="VIN",
        direction="power",
        side="right",
        visible=False,
    )
    updated = mcp.tool("layout_list_ports", cell="pin_test")["ports"][0]
    assert updated["direction"] == "power", updated
    assert updated["visible"] is False, updated
    mcp.tool("layout_assign_port_net", cell="pin_test", port="VIN", net=None)
    cleared = mcp.tool("layout_list_ports", cell="pin_test")["ports"][0]
    assert cleared["net"] is None, cleared
    mcp.tool("layout_remove_port", cell="pin_test", port="VIN")
    assert not mcp.tool("layout_list_ports", cell="pin_test")["ports"]

    # Regression: the advertised 'schematic' key must work without
    # also supplying the legacy 'cell' key.
    _create_text_test(mcp)
    kind_text = mcp.tool(
        "schematic_create",
        name="kind_text",
        kind="text",
        text="* kind text\nV1 in 0 1\nR1 in out 1k\nC1 out 0 1p\n.end\n",
    )
    assert kind_text["kind"] == "text", kind_text
    mcp.tool("schematic_create", name="convert_me")
    converted = mcp.tool(
        "schematic_set_text",
        schematic="convert_me",
        text="* converted\nV1 in 0 1\nR1 in out 1k\nC1 out 0 1p\n.end\n",
        convert=True,
    )
    assert converted["converted"] is True, converted

    _create_digital_fixture(mcp)
    sv_kind = mcp.tool(
        "schematic_create",
        name="sv_kind",
        kind="systemverilog",
        text="module sv_kind(input logic clk);\nendmodule\n",
    )
    assert sv_kind["kind"] == "systemverilog", sv_kind

    # External-tool digital simulation assertions run in the external suite.
    help_result = mcp.tool("openvlsi_help", topic="mixed-signal")
    assert "help" in help_result, help_result
    for topic in ("digital", "implementation", "verification"):
        topic_help = mcp.tool("openvlsi_help", topic=topic)
        assert "help" in topic_help, topic_help
    toolchain = mcp.tool("implementation_toolchain")
    assert (
        "openroad" in toolchain and "yosys" in toolchain and "klayout" in toolchain
    ), toolchain
    symbols = mcp.tool("schematic_list_symbols", query="resistor")
    assert any(symbol["name"] == "Resistor" for symbol in symbols["symbols"]), symbols

    mcp.tool("schematic_create", name="alias_symbols")
    alias_symbol = mcp.tool("schematic_add_symbol", cell="alias_symbols", name="RES")
    assert alias_symbol["artwork"] is True, alias_symbol
    assert {pin["name"] for pin in alias_symbol["pins"]} == {"1", "2"}, alias_symbol
    mcp.tool(
        "schematic_add_instance",
        cell="alias_symbols",
        symbol="RES",
        name="R1",
        x=0,
        y=0,
    )
    alias_validation = mcp.tool("schematic_validate", schematic="alias_symbols")
    assert alias_validation["ok"] is True, alias_validation

    mcp.tool("schematic_create", name="agent_rc")
    circuit = mcp.tool(
        "schematic_add_circuit",
        cell="agent_rc",
        components=[
            {
                "type": "resistor",
                "name": "R1",
                "parameters": {"resistance": "10k"},
            },
            {
                "type": "capacitor",
                "name": "C1",
                "parameters": {"capacitance": "1n"},
            },
            {
                "type": "voltage source",
                "name": "V1",
                "parameters": {"value": "PULSE(0 1 1n 1n 1n 10n 20n)"},
            },
        ],
        nets=[
            {"name": "out", "pins": ["R1.1", "C1.1", "V1.+"]},
            {"name": "0", "pins": ["R1.2", "C1.2", "V1.-"]},
        ],
    )
    assert len(circuit["components"]) == 3, circuit
    assert len(circuit["nets"]) == 2, circuit
    agent_validation = mcp.tool("schematic_validate", schematic="agent_rc")
    assert agent_validation["ok"] is True, agent_validation

    imported = mcp.tool(
        "schematic_import_spice",
        name="agent_import_rc",
        mode="drawn",
        source="* RC\nV1 in 0 PULSE(0 1 1n 1n 1n 10n 20n)\nR1 in out 1k\nC1 out 0 1n\n.end\n",
    )
    assert imported["mode"] == "drawn", imported
    dry_delete = mcp.tool("schematic_delete", schematic="agent_import_rc", dry_run=True)
    assert dry_delete["dry_run"] is True and dry_delete["blocked"] is False, dry_delete

    _create_mixed_fixtures(mcp)

    # External-tool mixed-signal simulation assertions run in the external suite.

    impl = mcp.tool(
        "implementation_create",
        name="sv_impl",
        top="sv_kind",
        pdk="sky130",
        source_cells=["sv_kind"],
        utilization=0.4,
        threads=2,
        pins=[
            {"pin": "clk", "side": "left"},
            {"pin": "bus[0]", "side": "right"},
        ],
    )
    assert impl["top"] == "sv_kind", impl
    impl_file = next((project / "impl").glob("sv_impl-*.ovimpl"))

    def stored_pins():
        payload = json.loads(impl_file.read_text())
        return payload["config"].get("pins", [])

    assert stored_pins() == [
        {"pin": "clk", "side": "left"},
        {"pin": "bus[0]", "side": "right"},
    ], stored_pins()
    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        pins=[{"pin": "done", "side": "top"}],
    )
    assert stored_pins() == [{"pin": "done", "side": "top"}], stored_pins()
    subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-update",
            str(project),
            "sv_impl",
            "--from",
            "floorplan",
            "--pin",
            "done,left",
            "--pin",
            "clk,bottom",
        ],
        check=True,
        capture_output=True,
    )
    assert stored_pins() == [
        {"pin": "done", "side": "left"},
        {"pin": "clk", "side": "bottom"},
    ], stored_pins()
    subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-update",
            str(project),
            "sv_impl",
            "--from",
            "floorplan",
            "--pin",
            "clk,left",
            "--clear-pins",
            "--pin",
            "done,top",
        ],
        check=True,
        capture_output=True,
    )
    assert stored_pins() == [
        {"pin": "clk", "side": "left"},
        {"pin": "done", "side": "top"},
    ], stored_pins()
    subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-update",
            str(project),
            "sv_impl",
            "--from",
            "floorplan",
            "--clear-pins",
        ],
        check=True,
        capture_output=True,
    )
    assert stored_pins() == [], stored_pins()
    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        pins=[{"pin": "clk", "side": "left"}],
    )
    assert stored_pins() == [{"pin": "clk", "side": "left"}], stored_pins()
    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        clear_pins=True,
        pins=[{"pin": "done", "side": "top"}],
    )
    assert stored_pins() == [{"pin": "done", "side": "top"}], stored_pins()
    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        clear_pins=True,
    )
    assert stored_pins() == [], stored_pins()

    # RAK-25 parity: MCP `pins` replaces the full list and stores placements in
    # canonical side order (left, right, top, bottom) preserving supplied order
    # within each side; cross-side order is normalized.
    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        pins=[
            {"pin": "done", "side": "top"},
            {"pin": "clk", "side": "left"},
            {"pin": "bus[0]", "side": "right"},
            {"pin": "bus[1]", "side": "left"},
        ],
    )
    assert stored_pins() == [
        {"pin": "clk", "side": "left"},
        {"pin": "bus[1]", "side": "left"},
        {"pin": "bus[0]", "side": "right"},
        {"pin": "done", "side": "top"},
    ], stored_pins()

    # CLI `--pin` merges into the stored pins, updates existing pins' sides in
    # place, and canonicalizes cross-side option order.
    subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-update",
            str(project),
            "sv_impl",
            "--from",
            "floorplan",
            "--pin",
            "done,left",
            "--pin",
            "clk,right",
        ],
        check=True,
        capture_output=True,
    )
    assert stored_pins() == [
        {"pin": "bus[1]", "side": "left"},
        {"pin": "done", "side": "left"},
        {"pin": "clk", "side": "right"},
        {"pin": "bus[0]", "side": "right"},
    ], stored_pins()

    # `--clear-pins` clears before queued pins regardless of option order, and
    # repeated `--pin` options for the same pin are last-wins.
    subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-update",
            str(project),
            "sv_impl",
            "--from",
            "floorplan",
            "--pin",
            "clk,left",
            "--clear-pins",
            "--pin",
            "done,top",
            "--pin",
            "clk,bottom",
            "--pin",
            "clk,left",
        ],
        check=True,
        capture_output=True,
    )
    assert stored_pins() == [
        {"pin": "clk", "side": "left"},
        {"pin": "done", "side": "top"},
    ], stored_pins()

    # MCP rejects duplicate pins and invalid sides without rewriting the run;
    # the CLI rejects invalid sides the same way.
    before_invalid = stored_pins()
    duplicate_pin_error = mcp.tool_error(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        pins=[
            {"pin": "clk", "side": "left"},
            {"pin": "clk", "side": "right"},
        ],
    )
    assert "Duplicate pin placement" in duplicate_pin_error, duplicate_pin_error
    assert stored_pins() == before_invalid, stored_pins()
    invalid_side_error = mcp.tool_error(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        pins=[{"pin": "clk", "side": "middle"}],
    )
    assert "Invalid pin placement side" in invalid_side_error, invalid_side_error
    assert stored_pins() == before_invalid, stored_pins()
    invalid_cli = subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-update",
            str(project),
            "sv_impl",
            "--from",
            "floorplan",
            "--pin",
            "clk,middle",
        ],
        capture_output=True,
        text=True,
    )
    assert invalid_cli.returncode != 0, invalid_cli
    assert "Invalid pin placement side" in (invalid_cli.stdout + invalid_cli.stderr), (
        invalid_cli
    )
    assert stored_pins() == before_invalid, stored_pins()

    # Macro parity: MCP `macros` replaces the full list in supplied order;
    # CLI `--macro` appends in option order with `--clear-macros` clearing
    # first regardless of position; invalid duplicates are rejected.
    def stored_macros():
        payload = json.loads(impl_file.read_text())
        return payload["config"].get("macros", [])

    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        macros=[
            {"cell": "sram_b", "x": 20, "y": 30},
            {"cell": "sram_a", "x": 10, "y": 40, "orientation": "r90"},
        ],
    )
    assert stored_macros() == [
        {"cell": "sram_b", "x": 20, "y": 30, "orientation": "r0"},
        {"cell": "sram_a", "x": 10, "y": 40, "orientation": "r90"},
    ], stored_macros()
    subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-update",
            str(project),
            "sv_impl",
            "--from",
            "floorplan",
            "--macro",
            "sram_c,50,60,mx",
            "--clear-macros",
            "--macro",
            "sram_d,70,80",
        ],
        check=True,
        capture_output=True,
    )
    assert stored_macros() == [
        {"cell": "sram_c", "x": 50, "y": 60, "orientation": "mx"},
        {"cell": "sram_d", "x": 70, "y": 80, "orientation": "r0"},
    ], stored_macros()
    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        clear_macros=True,
        macros=[{"cell": "sram_e", "x": 1, "y": 2, "orientation": "my"}],
    )
    assert stored_macros() == [
        {"cell": "sram_e", "x": 1, "y": 2, "orientation": "my"}
    ], stored_macros()
    mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        clear_macros=True,
    )
    assert stored_macros() == [], stored_macros()
    duplicate_macro_error = mcp.tool_error(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        macros=[
            {"cell": "sram_f", "x": 0, "y": 0},
            {"cell": "sram_f", "x": 10, "y": 10},
        ],
    )
    assert "Duplicate macro placement" in duplicate_macro_error, duplicate_macro_error
    assert stored_macros() == [], stored_macros()

    updated_impl = mcp.tool(
        "implementation_update",
        run="sv_impl",
        **{"from": "floorplan"},
        utilization=0.45,
        cts_enabled=False,
        timing_driven=True,
    )
    assert updated_impl["status"] == "pending", updated_impl
    deleted_impl = mcp.tool("implementation_delete", run="sv_impl")
    assert deleted_impl["deleted"] is True, deleted_impl

    # Read-only top-level pin resolution through MCP and CLI.
    pin_source = mcp.tool(
        "schematic_create_systemverilog",
        name="top_pins_sv",
        text="module top_pins_sv(input clk, input [1:0] bus, output done);\nendmodule\n",
    )
    mcp.tool(
        "implementation_create",
        name="top_pins_run",
        top="top_pins_sv",
        pdk="sky130",
        source_cells=[pin_source["id"]],
    )
    mcp.tool(
        "implementation_create",
        name="top_pins_missing",
        top="top_pins_sv",
        pdk="sky130",
        sources=["rtl/missing.sv"],
    )

    def _project_files():
        return {
            str(path.relative_to(project)): path.read_bytes()
            for path in sorted(project.rglob("*"))
            if path.is_file()
        }

    pins_before = _project_files()
    resolved_pins = mcp.tool("implementation_top_level_pins", run="top_pins_run")
    assert resolved_pins["ok"] is True, resolved_pins
    assert resolved_pins["pins"] == ["clk", "bus[0]", "bus[1]", "done"], resolved_pins
    assert resolved_pins["error"] == "", resolved_pins
    missing_pins = mcp.tool("implementation_top_level_pins", run="top_pins_missing")
    assert missing_pins["ok"] is False, missing_pins
    assert missing_pins["pins"] == [], missing_pins
    assert "does not exist" in missing_pins["error"], missing_pins
    cli_pins = subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-top-level-pins",
            str(project),
            "top_pins_run",
        ],
        check=True,
        capture_output=True,
        text=True,
    )
    cli_payload = json.loads(cli_pins.stdout)
    assert cli_payload["ok"] is True, cli_payload
    assert cli_payload["pins"] == resolved_pins["pins"], cli_payload
    assert cli_payload["error"] == "", cli_payload
    cli_missing = subprocess.run(
        [
            str(OPENVLSI_CLI),
            "implementation-top-level-pins",
            str(project),
            "top_pins_missing",
        ],
        check=True,
        capture_output=True,
        text=True,
    )
    missing_payload = json.loads(cli_missing.stdout)
    assert missing_payload["ok"] is False, missing_payload
    assert missing_payload["pins"] == [], missing_payload
    assert missing_payload["error"] == missing_pins["error"], missing_payload
    assert _project_files() == pins_before, "top-level pin lookup changed project files"
    mcp.tool("implementation_delete", run="top_pins_run")
    mcp.tool("implementation_delete", run="top_pins_missing")

    # External-tool analog simulation assertions run in the external suite.

    pdk = mcp.tool("pdk_info")
    assert "pdks" in pdk, pdk

    doctor = mcp.tool("openvlsi_doctor")
    assert "pdk_roots" in doctor
    assert "pdks" in doctor
    assert "simulation_model_libraries" in doctor
    assert "timing_libraries" in doctor
    assert "ngspice_executable_available" in doctor
    assert "report_runner_available" in doctor
    assert "build" in doctor and doctor["build"].get("commit"), doctor
    assert doctor["build"].get("build_targets") == build_targets, doctor["build"]
    expected_tools = {
        "ngspice",
        "ngspice-library",
        "python",
        "report-runner",
        "iverilog",
        "vvp",
        "yosys",
        "klayout",
        "openvlsi-openroad",
        "openroad",
    }
    assert isinstance(doctor.get("tools"), list), doctor
    tool_names = {entry["name"] for entry in doctor["tools"]}
    assert expected_tools.issubset(tool_names), tool_names
    for entry in doctor["tools"]:
        assert {"name", "purpose", "found", "path", "version", "capabilities"}.issubset(
            entry
        ), entry
        assert isinstance(entry["found"], bool), entry
        assert isinstance(entry["capabilities"], list), entry
        if entry["found"]:
            assert isinstance(entry["path"], str) and entry["path"], entry
    expected_capabilities = {
        "simulation_spice",
        "simulation_digital",
        "simulation_mixed",
        "implementation_openroad",
        "implementation_synthesis",
        "layout_gds",
        "implementation_python",
    }
    capabilities = doctor.get("capabilities")
    assert isinstance(capabilities, dict), capabilities
    assert expected_capabilities.issubset(set(capabilities)), capabilities
    for name in expected_capabilities:
        assert isinstance(capabilities[name]["ready"], bool), capabilities[name]
        assert isinstance(capabilities[name]["missing"], list), capabilities[name]
        assert capabilities[name]["ready"] == (
            len(capabilities[name]["missing"]) == 0
        ), (
            name,
            capabilities[name],
        )
    assert isinstance(doctor.get("warnings"), list), doctor
    assert isinstance(doctor.get("blocked_reasons"), list), doctor
    assert isinstance(doctor.get("summary"), str) and doctor["summary"], doctor

    cli_doctor = subprocess.run(
        [str(OPENVLSI_CLI), "doctor"], capture_output=True, text=True
    )
    cli_doctor_json = json.loads(cli_doctor.stdout)
    assert {entry["name"] for entry in cli_doctor_json["tools"]} == tool_names
    assert set(cli_doctor_json["capabilities"]) == set(capabilities)
    assert (
        cli_doctor_json["build"].get("build_targets")
        == doctor["build"]["build_targets"]
    )
    cli_doctor_text = subprocess.run(
        [str(OPENVLSI_CLI), "doctor", "--text"], capture_output=True, text=True
    )
    assert "OpenVLSI doctor" in cli_doctor_text.stdout, cli_doctor_text.stdout
    assert "Capabilities:" in cli_doctor_text.stdout, cli_doctor_text.stdout
    for name in expected_capabilities:
        cli_doctor_text = subprocess.run(
            [str(OPENVLSI_CLI), "doctor", "--require", name],
            capture_output=True,
            text=True,
        )
        expected_code = 0 if capabilities[name]["ready"] else 1
        assert cli_doctor_text.returncode == expected_code, (
            name,
            cli_doctor_text.returncode,
            expected_code,
            cli_doctor_text.stderr[:300],
        )
    cli_doctor_strict = subprocess.run(
        [str(OPENVLSI_CLI), "doctor", "--strict"], capture_output=True, text=True
    )
    all_ready = all(capabilities[name]["ready"] for name in expected_capabilities)
    expected_strict = 0 if cli_doctor_json.get("ok") and all_ready else 1
    assert cli_doctor_strict.returncode == expected_strict, (
        cli_doctor_strict.returncode,
        expected_strict,
        cli_doctor_strict.stdout[:400],
    )

    # Recovery: project_open(recover=true) is a non-destructive in-memory
    # salvage; project_repair backs up files and persists the repaired project.
    (project / "sch" / "broken.ovsch").write_text(
        '{"type":"text","pdk":"generic","text":"* broken"}'
    )
    reopened = mcp.tool("project_open", path=str(project), recover=True)
    assert reopened.get("skipped_files"), reopened
    assert (project / "sch" / "broken.ovsch").exists()

    (project / "sch" / "broken2.ovsch").write_text(
        '{"type":"text","pdk":"generic","text":"* broken again"}'
    )
    repaired = mcp.tool("project_repair")
    assert repaired.get("repaired") is True, repaired
    assert repaired.get("skipped_files"), repaired
    assert repaired.get("backup_directory"), repaired
    backup_dir = Path(repaired["backup_directory"])
    assert backup_dir.is_dir() and (backup_dir / "project.ovpro").is_file(), repaired
    assert not (project / "sch" / "broken2.ovsch").exists()

    # Project-aware model validation reports missing include files.
    mcp.tool(
        "schematic_create_text",
        name="bad_model",
        text='* bad model\n.include "/tmp/openvlsi-does-not-exist-model.lib"\n'
        "V1 in 0 1\nR1 in out 1k\nC1 out 0 1p\n.end\n",
    )
    mcp.tool("simulation_create", name="bad_sim", schematic="bad_model")
    bad_doctor = mcp.tool("openvlsi_doctor", simulation="bad_sim")
    assert bad_doctor["model_paths_ok"] is False, bad_doctor
    assert any(not check["exists"] for check in bad_doctor["model_checks"])

    # A drawn cell netlist must expose its subcircuit port order.
    mcp.tool("schematic_create", name="ports_test")
    mcp.tool(
        "schematic_add_component",
        cell="ports_test",
        symbol="Input",
        name="A",
        x=0,
        y=0,
    )
    mcp.tool(
        "schematic_add_component",
        cell="ports_test",
        symbol="Output",
        name="Y",
        x=200,
        y=0,
    )
    netlist = mcp.tool("schematic_netlist", schematic="ports_test")
    assert netlist["ports"] == ["A", "Y"], netlist
    parameter = mcp.tool(
        "schematic_set_cell_parameter",
        cell="ports_test",
        name="R",
        value="1k",
    )
    assert parameter["value"] == "1k", parameter
    info = mcp.tool("schematic_info", cell="ports_test")
    assert any(entry["name"] == "R" for entry in info["parameters"]), info
    paged_info = mcp.tool("schematic_info", cell="ports_test", limit=1)
    assert len(paged_info["parameters"]) <= 1, paged_info
    assert paged_info["pagination"]["parameters"]["total"] >= 1, paged_info
    removed = mcp.tool("schematic_remove_cell_parameter", cell="ports_test", name="R")
    assert removed["removed"] is True, removed

    mcp.tool("schematic_create", name="pin_test")
    pin = mcp.tool(
        "schematic_add_component",
        cell="pin_test",
        type="pin",
        name="P1",
        x=0,
        y=0,
    )
    assert pin["pins"], pin
    pin_netlist = mcp.tool("schematic_netlist", schematic="pin_test")
    assert pin_netlist["ports"] == ["P1"], pin_netlist

    # Net/instance editing tools: conflict handling, merge, update, removal.
    mcp.tool("schematic_create", name="edit_ops")
    for symbol_name in ("block_a", "block_b"):
        mcp.tool(
            "schematic_add_symbol",
            cell="edit_ops",
            name=symbol_name,
            pins=[
                {"name": "A", "x": 0, "y": 0, "direction": "left"},
                {"name": "Y", "x": 100, "y": 0, "direction": "right"},
                {"name": "Z", "x": 50, "y": 100, "direction": "up"},
            ],
        )
    mcp.tool(
        "schematic_add_instance",
        cell="edit_ops",
        symbol="block_a",
        name="R1",
        x=0,
        y=0,
        orientation="r90",
    )
    mcp.tool(
        "schematic_add_instance",
        cell="edit_ops",
        symbol="block_b",
        name="R2",
        x=200,
        y=0,
    )
    net_a = mcp.tool(
        "schematic_add_net", schematic="edit_ops", name="net_a", pins=["R1.A", "R2.A"]
    )
    net_b = mcp.tool(
        "schematic_add_net", schematic="edit_ops", name="net_b", pins=["R1.Y", "R2.Y"]
    )
    conflict = mcp.tool_error(
        "schematic_add_net",
        cell="edit_ops",
        name="net_conflict",
        pins=["R1.Y", "R1.A"],
    )
    assert "pin_conflict" in conflict or "already belong" in conflict, conflict
    renamed = mcp.tool(
        "schematic_update_net",
        schematic="edit_ops",
        net=net_a["id"],
        name="mid",
        remove_pins=["R2.A"],
        add_pins=["R1.Z"],
    )
    assert renamed["name"] == "mid" and len(renamed["pins"]) == 2, renamed
    merged = mcp.tool(
        "schematic_merge_nets",
        cell="edit_ops",
        source_net=net_b["id"],
        target_net=net_a["id"],
    )
    assert len(merged["pins"]) == 4, merged
    updated = mcp.tool(
        "schematic_update_instances",
        cell="edit_ops",
        instances=[{"instance": "R1", "x": 40, "y": 20, "orientation": "mx"}],
    )
    assert updated["instances"][0]["orientation"] == "mx", updated
    assert updated["instances"][0]["x"] == 40, updated
    removed_instances = mcp.tool(
        "schematic_remove_instances", cell="edit_ops", instances=["R2"]
    )
    assert removed_instances["removed_instances"], removed_instances
    removed_net = mcp.tool("schematic_remove_net", cell="edit_ops", net=net_a["id"])
    assert removed_net["removed"] == net_a["id"], removed_net
    edit_info = mcp.tool("schematic_info", schematic="edit_ops")
    assert len(edit_info["instances"]) == 1 and edit_info["nets"] == [], edit_info

    # CLI batch executor: dry-run, checkpointed save, undo, and redo.
    batch_spec = json.dumps(
        [{"op": "schematic_create_cell", "args": {"name": "batch_cell"}}]
    )
    dry_batch = subprocess.run(
        [str(OPENVLSI_CLI), "batch", str(project), "-", "--dry-run"],
        input=batch_spec,
        capture_output=True,
        text=True,
        check=True,
    )
    dry_json = json.loads(dry_batch.stdout)
    assert dry_json["ok"] is True and dry_json["dry_run"] is True, dry_json
    assert not any(
        cell["name"] == "batch_cell"
        for cell in mcp.tool("project_summary")["schematics"]
    )
    applied_batch = subprocess.run(
        [str(OPENVLSI_CLI), "batch", str(project), "-"],
        input=batch_spec,
        capture_output=True,
        text=True,
        check=True,
    )
    applied_json = json.loads(applied_batch.stdout)
    assert applied_json["ok"] is True and applied_json.get("checkpoint"), applied_json
    assert any(
        cell["name"] == "batch_cell"
        for cell in mcp.tool("project_summary")["schematics"]
    )
    subprocess.run(
        [str(OPENVLSI_CLI), "project-undo", str(project)],
        check=True,
        capture_output=True,
    )
    assert not any(
        cell["name"] == "batch_cell"
        for cell in mcp.tool("project_summary")["schematics"]
    )
    subprocess.run(
        [str(OPENVLSI_CLI), "project-redo", str(project)],
        check=True,
        capture_output=True,
    )
    assert any(
        cell["name"] == "batch_cell"
        for cell in mcp.tool("project_summary")["schematics"]
    )

    # A mutation whose automatic save fails must be reported and rolled
    # back instead of leaving the server unable to save anything.
    locked = [
        project,
        project / "sch",
        project / "lay",
        project / "sim",
        project / "impl",
    ]
    try:
        for path in locked:
            if path.is_dir():
                os.chmod(path, 0o555)
        error = mcp.tool_error(
            "schematic_add_component",
            cell="ring_test",
            symbol="Output",
            name="LOCKED",
        )
        assert "discarded" in error, error
        summary = mcp.tool("project_summary")
        assert summary.get("schematics") is not None, summary
    finally:
        for path in locked:
            if path.is_dir():
                os.chmod(path, 0o755)
    reloaded = mcp.tool("project_reload", discard=True)
    assert reloaded.get("schematics") is not None, reloaded

    # A server started without --project can discover and open the
    # project in its working directory.
    auto_mcp = MCP(cwd=project)
    try:
        status = auto_mcp.tool("project_summary")
        assert status["open"] is False, status
        assert status["candidates"], status
        opened = auto_mcp.tool("project_open")
        assert opened["open"] is True, opened
    finally:
        auto_mcp.close()

    paged_summary = mcp.tool("project_summary", limit=1)
    assert len(paged_summary["schematics"]) <= 1, paged_summary
    assert paged_summary["pagination"]["schematics"]["total"] >= 1, paged_summary
    chunk = mcp.call(
        "resources/read", {"uri": "openvlsi://project/json?offset=0&limit=64"}
    )
    chunk_data = json.loads(chunk["contents"][0]["text"])
    assert chunk_data["total_bytes"] > 0, chunk_data
    assert len(chunk_data["data"]) <= 64, chunk_data

    with tempfile.TemporaryDirectory(prefix="openvlsi-mcp-overwrite-") as tmp:
        overwrite_root = Path(tmp) / "guard"
        guard = MCP(cwd=Path(tmp))
        try:
            guard.tool("project_create", path=str(overwrite_root), name="first")
            guard.tool("schematic_create", name="keep", kind="drawn")
            error = guard.tool_error(
                "project_create", path=str(overwrite_root), name="second"
            )
            assert "already exists" in error, error
            overwritten = guard.tool(
                "project_create",
                path=str(overwrite_root),
                name="second",
                overwrite=True,
            )
            assert overwritten["name"] == "second", overwritten
            assert overwritten["schematics"] == [], overwritten
        finally:
            guard.close()


def _run_external_suite(mcp: MCP, *, create_fixtures: bool) -> None:
    """Run external-tool simulation checks, reporting SKIP for missing tools."""
    if create_fixtures:
        _create_text_test(mcp)
        _create_digital_fixture(mcp)
        _create_mixed_fixtures(mcp)

    missing = missing_tools(("iverilog", "vvp"))
    if missing:
        skip(
            "digital simulation smoke",
            "missing external tool(s): " + ", ".join(missing),
        )
    else:
        _run_digital_smoke(mcp)

    missing = missing_tools(("iverilog", "vvp", "ngspice"))
    if missing:
        skip(
            "mixed-signal simulation smoke",
            "missing external tool(s): " + ", ".join(missing),
        )
    else:
        _run_mixed_smoke(mcp)

    missing = missing_tools(("ngspice",))
    if missing:
        doctor = mcp.tool("openvlsi_doctor")
        if not doctor.get("ngspice_library_available"):
            skip(
                "analog simulation and analysis smoke",
                "missing external tool(s): ngspice executable and shared library unavailable",
            )
        else:
            _run_analog_smoke(mcp)
    else:
        _run_analog_smoke(mcp)

    # A server started with a restricted PATH reports the missing
    # tools and fails digital simulations with a tool-not-found error
    # instead of a compile error. This is a simulation-run check, so it
    # runs with the external-tool suite even though it needs no installed
    # tools itself.
    with tempfile.TemporaryDirectory(prefix="openvlsi-mcp-no-tools-") as no_tools_tmp:
        no_tools_root = Path(no_tools_tmp)
        no_tools_project = no_tools_root / "project"
        subprocess.run(
            [str(OPENVLSI_CLI), "project-create", str(no_tools_project), "No Tools"],
            check=True,
            capture_output=True,
        )
        empty_bin = no_tools_root / "empty-bin"
        empty_bin.mkdir()
        restricted_env = {
            key: value
            for key, value in os.environ.items()
            if key
            not in {
                "OPENVLSI_IVERILOG",
                "OPENVLSI_VVP",
                "OPENVLSI_NGSPICE",
                "OPENVLSI_PYTHON",
                "OPENVLSI_YOSYS",
                "OPENVLSI_KLAYOUT",
                "OPENVLSI_OPENROAD_HELPER",
                "OPENVLSI_OPENROAD",
                "OPENVLSI_REPORT_RUNNER",
            }
        }
        restricted_env["PATH"] = str(empty_bin)
        restricted = MCP(no_tools_project, env=restricted_env)
        try:
            restricted.tool(
                "schematic_create_systemverilog",
                name="sv_no_iverilog",
                text=(
                    "module sv_no_iverilog(input logic clk, output logic q);\n"
                    "    always_ff @(posedge clk) q <= ~q;\n"
                    "endmodule\n"
                ),
            )
            restricted.tool(
                "simulation_create",
                name="sv_no_iverilog_sim",
                schematic="sv_no_iverilog",
            )
            restricted_doctor = restricted.tool("openvlsi_doctor")
            restricted_caps = restricted_doctor["capabilities"]
            assert restricted_caps["simulation_digital"]["ready"] is False, (
                restricted_doctor
            )
            assert {"iverilog", "vvp"}.issubset(
                set(restricted_caps["simulation_digital"]["missing"])
            ), restricted_doctor
            assert any(
                "iverilog" in warning for warning in restricted_doctor["warnings"]
            ), restricted_doctor["warnings"]
            assert restricted_doctor["summary"], restricted_doctor
            failed_run = restricted.tool(
                "simulation_run", simulation="sv_no_iverilog_sim"
            )
            assert failed_run["state"] == "failed", failed_run
            error_text = failed_run.get("error", "")
            assert "iverilog was not found" in error_text, failed_run
            assert "OPENVLSI_IVERILOG" in error_text, failed_run
            assert "openvlsi_doctor" in error_text, failed_run
            assert "could not compile" not in error_text, failed_run
        finally:
            restricted.close()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--suite",
        choices=("fast", "external", "all"),
        default="all",
        help=(
            "fast runs checks that need no external tools; external runs the "
            "iverilog/vvp/ngspice simulation sections (missing tools report SKIP); "
            "all runs both (default)"
        ),
    )
    args = parser.parse_args(argv)
    run_fast = args.suite in ("fast", "all")
    run_external = args.suite in ("external", "all")

    configure_build_paths()
    cli_version = json.loads(subprocess.check_output([str(OPENVLSI_CLI), "--version"]))
    assert cli_version.get("commit"), cli_version
    assert cli_version.get("build_time"), cli_version
    assert "project_repair" in cli_version.get("features", []), cli_version
    cli_targets = cli_version.get("build_targets")
    assert isinstance(cli_targets, dict), cli_version
    for target_name in ("gui", "python", "openroad"):
        assert isinstance(cli_targets.get(target_name), bool), (
            target_name,
            cli_targets,
        )

    with tempfile.TemporaryDirectory(prefix="openvlsi-mcp-smoke-") as temporary:
        project = Path(temporary) / "project"
        subprocess.run(
            [str(OPENVLSI_CLI), "project-create", str(project), "MCP Smoke"],
            check=True,
            capture_output=True,
        )

        mcp = MCP(project)
        try:
            if run_fast:
                _run_fast_suite(mcp, project, temporary)
            if run_external:
                _run_external_suite(mcp, create_fixtures=not run_fast)
            else:
                skip(
                    "digital simulation smoke",
                    "excluded by --suite fast (requires iverilog and vvp)",
                )
                skip(
                    "mixed-signal simulation smoke",
                    "excluded by --suite fast (requires iverilog, vvp, and ngspice)",
                )
                skip(
                    "analog simulation and analysis smoke",
                    "excluded by --suite fast (requires ngspice)",
                )
            print("openvlsi-mcp tool smoke tests passed")
            return 0
        finally:
            mcp.close()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:
        print(f"openvlsi-mcp tool smoke tests failed: {error}", file=sys.stderr)
        sys.exit(1)
