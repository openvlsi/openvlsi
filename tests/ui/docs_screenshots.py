#!/usr/bin/env python3
"""Capture the user-guide screenshots through the headless UI test server.

The app is driven into each documented state by the WebSocket test server, so
the images always match the current UI. Run from the repository root after
building the GUI and CLI:

    python3 tests/ui/docs_screenshots.py
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ui_client import UiClient, UiTestError, wait_for_server, wait_for_stdio  # noqa: E402

APP_BACKGROUND = (26, 26, 26)


def run_cli(cli, *args):
    result = subprocess.run([str(cli), *map(str, args)], capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(
            f"{' '.join(map(str, args))} failed:\n{result.stdout}\n{result.stderr}"
        )
    return result.stdout


def prepare_project(cli, root):
    project = root / "project"
    run_cli(cli, "project-create", project, "OpenVLSI tutorial")
    run_cli(cli, "schematic-add-cell", project, "rc_lowpass", "generic")
    run_cli(
        cli,
        "schematic-add-component",
        project,
        "rc_lowpass",
        "voltage source",
        "V1",
        0,
        0,
    )
    run_cli(
        cli, "schematic-add-component", project, "rc_lowpass", "resistor", "R1", 150, 0
    )
    run_cli(
        cli, "schematic-add-component", project, "rc_lowpass", "capacitor", "C1", 300, 0
    )
    run_cli(
        cli,
        "schematic-add-component",
        project,
        "rc_lowpass",
        "ground",
        "GND1",
        150,
        -100,
    )
    run_cli(cli, "schematic-add-net", project, "rc_lowpass", "in", "V1.+", "R1.1")
    run_cli(cli, "schematic-add-net", project, "rc_lowpass", "out", "R1.2", "C1.1")
    run_cli(
        cli, "schematic-add-net", project, "rc_lowpass", "0", "V1.-", "C1.2", "GND1.GND"
    )
    run_cli(
        cli,
        "schematic-set-parameter",
        project,
        "rc_lowpass",
        "V1",
        "value",
        "PULSE(0 1 1n 1n 1n 10n 20n)",
    )
    run_cli(
        cli, "schematic-set-parameter", project, "rc_lowpass", "R1", "resistance", "1k"
    )
    run_cli(
        cli, "schematic-set-parameter", project, "rc_lowpass", "C1", "capacitance", "1n"
    )
    run_cli(cli, "schematic-validate", project, "rc_lowpass")
    run_cli(cli, "layout-create-from-schematic", project, "rc_lowpass", "rc_planned")
    run_cli(
        cli,
        "simulation-add",
        project,
        "rc_tran",
        "rc_lowpass",
        "transient",
        "1u",
        "1n",
        "v(out)",
    )
    return project


def prepare_digital_project(cli, root):
    project = root / "digital"
    run_cli(cli, "project-create", project, "Digital tutorial")

    sources = {
        "counter": """module counter(
    input  logic       clk,
    input  logic       rst_n,
    output logic [3:0] q
);
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q <= 4'd0;
        else        q <= q + 1'b1;
endmodule
""",
        "counter_tb": """`timescale 1ns/1ps
module counter_tb;
    logic clk = 1'b0;
    logic rst_n = 1'b0;
    logic [3:0] q;

    counter dut(.clk(clk), .rst_n(rst_n), .q(q));

    always #5 clk = ~clk;

    initial begin
        $dumpfile("counter.vcd");
        $dumpvars(0, counter_tb);
        #20 rst_n = 1'b1;
        #200 $finish;
    end
endmodule
""",
    }
    for name, text in sources.items():
        source = root / f"{name}.sv"
        source.write_text(text)
        run_cli(cli, "schematic-add-sv", project, name)
        run_cli(
            cli,
            "schematic-set-text",
            project,
            name,
            "--kind",
            "systemverilog",
            source,
        )

    run_cli(cli, "simulation-add", project, "counter_sim", "counter_tb", "digital")
    try:
        run_cli(cli, "simulation-run", project, "counter_sim")
    except RuntimeError as error:
        print(f"warning: digital simulation skipped: {error}", file=sys.stderr)

    try:
        run_cli(
            cli,
            "implementation-create",
            project,
            "counter_impl",
            "--top",
            "counter",
            "--pdk",
            "sky130",
            "--source-cell",
            "counter",
            "--utilization",
            "0.35",
            "--timing-driven",
        )
        run_cli(cli, "implementation-run", project, "counter_impl", "--to", "synthesis")
        run_cli(cli, "implementation-map", project, "counter_impl")
    except RuntimeError as error:
        print(f"warning: digital implementation flow skipped: {error}", file=sys.stderr)
    return project


def start_app(app, project, scale):
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_SCALE_FACTOR=str(scale))
    transport = env.get("OPENVLSI_UI_TEST_TRANSPORT", "websocket").lower()
    if transport not in {"websocket", "stdio"}:
        raise RuntimeError("OPENVLSI_UI_TEST_TRANSPORT must be 'websocket' or 'stdio'")
    arguments = [str(app)]
    if project is not None:
        arguments += ["--project", str(project)]
    arguments += ["--ui-test-stdio"] if transport == "stdio" else ["--ui-test-port", "0"]
    process = subprocess.Popen(
        arguments,
        env=env,
        stdin=subprocess.PIPE if transport == "stdio" else None,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE if transport == "stdio" else subprocess.STDOUT,
        text=True,
        bufsize=1,
    )
    if transport == "stdio":
        wait_for_stdio(process)
        client = UiClient.from_stdio_process(process)
    else:
        client = UiClient(wait_for_server(process))
    return process, client


def stop_app(process, client):
    try:
        if client is not None:
            client.command("quit")
            client.close()
    finally:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=10)


def capture_canvas(app, project, commands, destination):
    process, client = start_app(app, project, 2)
    try:
        for name, params in commands:
            client.command(name, **params)
        client.wait_idle(150)
        client.command("screenshot", **destination)
    finally:
        stop_app(process, client)


def capture_window(app, project, commands, destination):
    process, client = start_app(app, project, 1)
    try:
        for name, params in commands:
            try:
                client.command(name, **params)
            except UiTestError:
                if name != "click":
                    raise
                print(f"warning: optional click failed: {params}", file=sys.stderr)
            client.wait_idle(100)
        client.wait_idle(150)
        client.command("screenshot", target="root", path=str(destination))
    finally:
        stop_app(process, client)


def capture_dialog(app, project, action, title, destination):
    process, client = start_app(app, project, 1)
    try:
        client.ui("action.trigger", action=action)
        client.command(
            "wait", target=f"window={title}", condition="visible", timeout_ms=15000
        )
        client.wait_idle(100)
        client.command("screenshot", target=f"window={title}", path=str(destination))
        client.command("key", target=f"window={title}", key="Escape")
    finally:
        stop_app(process, client)


def composite(source):
    image = Image.open(source).convert("RGBA")
    background = Image.new("RGBA", image.size, (*APP_BACKGROUND, 255))
    return Image.alpha_composite(background, image).convert("RGB")


def main():
    repo = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        default=repo / "docs" / "_static" / "tutorials",
        help="directory that receives generated tutorial screenshots",
    )
    args = parser.parse_args()
    app = Path(
        os.environ.get("OPENVLSI_BIN", repo / "build/linux/x86_64/release/openvlsi")
    )
    cli = Path(
        os.environ.get("OPENVLSI_CLI", repo / "build/linux/x86_64/release/openvlsi-cli")
    )
    for binary in (app, cli):
        if not binary.is_file():
            raise SystemExit(f"missing binary: {binary}")

    output = args.output
    output.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="openvlsi-doc-shots-") as directory:
        root = Path(directory)
        project = prepare_project(cli, root)

        schematic = root / "schematic.png"
        layout = root / "layout.png"
        capture_canvas(
            app,
            project,
            [
                ("ui", {"command": "documents.activate", "text": "A/MS Schematic"}),
                ("ui", {"command": "schematic.frame"}),
            ],
            {"target": "@accessible:Schematic canvas", "path": str(schematic)},
        )
        capture_canvas(
            app,
            project,
            [
                ("ui", {"command": "documents.activate", "text": "Layout"}),
                ("ui", {"command": "layout.frame"}),
            ],
            {"target": "@accessible:Layout canvas", "path": str(layout)},
        )
        composite(schematic).save(output / "first-schematic.png", optimize=True)
        composite(layout).save(output / "first-layout.png", optimize=True)

        capture_window(
            app,
            project,
            [
                ("ui", {"command": "documents.activate", "text": "A/MS Schematic"}),
            ],
            output / "workspace.png",
        )
        capture_window(
            app,
            project,
            [
                ("ui", {"command": "documents.activate", "text": "Layout"}),
            ],
            output / "layout-workspace.png",
        )
        capture_window(
            app,
            project,
            [
                ("ui", {"command": "documents.activate", "text": "A/MS Simulation"}),
                ("ui", {"command": "simulation.select", "name": "rc_tran"}),
            ],
            output / "simulation-panel.png",
        )
        capture_dialog(
            app, None, "New Project", "Create Project", output / "project-create.png"
        )
        capture_dialog(
            app, project, "Place Device", "Device Library", output / "place-device.png"
        )
        capture_dialog(
            app,
            project,
            "Manage Packages",
            "Manage Packages",
            output / "package-manager.png",
        )

        info = run_cli(cli, "schematic-info", project, "rc_lowpass")
        instances = {
            entry["name"]: entry["id"] for entry in json.loads(info)["instances"]
        }
        run_cli(
            cli,
            "schematic-wrap",
            project,
            "rc_lowpass",
            instances["R1"],
            instances["C1"],
            "--name",
            "rc_core",
        )

        hierarchy = root / "hierarchy.png"
        capture_canvas(
            app,
            project,
            [
                ("ui", {"command": "documents.activate", "text": "A/MS Schematic"}),
                ("ui", {"command": "schematic.frame"}),
            ],
            {"target": "@accessible:Schematic canvas", "path": str(hierarchy)},
        )
        composite(hierarchy).save(output / "hierarchy.png", optimize=True)

        digital = prepare_digital_project(cli, root)
        capture_window(
            app,
            digital,
            [
                ("ui", {"command": "documents.activate", "text": "HDL Schematic"}),
            ],
            output / "hdl-workspace.png",
        )
        capture_window(
            app,
            digital,
            [
                ("ui", {"command": "documents.activate", "text": "Synthesis"}),
                ("click", {"target": "text=Show graph"}),
            ],
            output / "synthesis-workspace.png",
        )
        capture_window(
            app,
            digital,
            [
                ("ui", {"command": "documents.activate", "text": "Physical Design"}),
            ],
            output / "physical-design.png",
        )
        capture_window(
            app,
            digital,
            [
                (
                    "ui",
                    {"command": "documents.activate", "text": "Digital Testbenches"},
                ),
                (
                    "click",
                    {
                        "target": "@accessible:SystemVerilog testbench files",
                        "x": 60,
                        "y": 10,
                    },
                ),
            ],
            output / "testbench-workspace.png",
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
