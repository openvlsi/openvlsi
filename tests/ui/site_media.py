#!/usr/bin/env python3
"""Generate the landing-page feature videos for the OpenVLSI website.

The clips are recorded through the headless UI test server and encoded as
H.264 MP4 at 640x360, matching the website feature cards. Each clip also gets
a full-resolution JPG poster from a representative 1280x720 recorded frame.

Run from the repository root after building the GUI and CLI:

    python3 tests/ui/site_media.py

By default the assets are written to
``~/repositories/openvlsi-website/static/rsc/features``. Use ``--output`` to
write somewhere else, ``--projects-dir`` to retain/cache generated projects,
and ``--only`` to regenerate selected clips.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from docs_screenshots import run_cli, start_app, stop_app  # noqa: E402

FPS = 24
RECORD_WIDTH = 1280
RECORD_HEIGHT = 720
WIDTH = 640
HEIGHT = 360
CLIPS = (
    "schematic-capture",
    "hierarchical-layout",
    "simulation-analysis",
    "physical-design",
    "python-automation",
    "ai-assisted-design",
)


def wait(seconds=0.4):
    time.sleep(seconds)


def repo_root():
    return Path(__file__).resolve().parents[2]


def binary_paths():
    repo = repo_root()
    app = Path(
        os.environ.get("OPENVLSI_BIN", repo / "build/linux/x86_64/release/openvlsi")
    )
    cli = Path(
        os.environ.get("OPENVLSI_CLI", repo / "build/linux/x86_64/release/openvlsi-cli")
    )
    for binary in (app, cli):
        if not binary.is_file():
            raise SystemExit(f"missing binary: {binary}")
    return app, cli


def encode(frames, output, source_fps):
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise SystemExit("ffmpeg is required to encode landing-page videos")
    output.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            ffmpeg,
            "-y",
            "-hide_banner",
            "-loglevel",
            "error",
            "-framerate",
            f"{source_fps:.6f}",
            "-i",
            str(frames / "frame-%05d.png"),
            "-vf",
            f"fps={FPS},scale={WIDTH}:{HEIGHT}:flags=lanczos",
            "-c:v",
            "libx264",
            "-preset",
            "slow",
            "-crf",
            "18",
            "-pix_fmt",
            "yuv420p",
            "-profile:v",
            "main",
            "-level",
            "3.1",
            "-movflags",
            "+faststart",
            "-an",
            str(output),
        ],
        check=True,
    )


def save_poster(frame_path, output):
    output.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(frame_path) as image:
        frame = image.convert("RGB")
        if frame.size != (RECORD_WIDTH, RECORD_HEIGHT):
            frame = frame.resize((RECORD_WIDTH, RECORD_HEIGHT), Image.Resampling.LANCZOS)
        frame.save(
            output,
            "JPEG",
            quality=94,
            subsampling=0,
            optimize=True,
            progressive=True,
        )


def capture_clip(app, project, destination, prepare, action, poster_fraction, size=(RECORD_WIDTH, RECORD_HEIGHT)):
    process, client = start_app(app, project, 1)
    frames = Path(tempfile.mkdtemp(prefix="openvlsi-site-media-"))
    try:
        client.ui("window.resize", width=size[0], height=size[1])
        prepare(client)
        client.wait_idle(250)

        client.start_recording(
            target="root",
            path=frames,
            fps=FPS,
            max_duration_ms=30000,
        )
        try:
            action(client)
        finally:
            recording = client.stop_recording()
        client.wait_idle(150)
        if recording["frames"] < 2:
            raise RuntimeError(f"{destination.name}: recording produced too few frames")

        duration_ms = max(1, recording.get("duration_ms") or 1)
        source_fps = max(1.0, min(60.0, recording["frames"] * 1000.0 / duration_ms))
        encode(frames, destination, source_fps)
        frame_paths = recording.get("frame_paths") or []
        if not frame_paths:
            raise RuntimeError(f"{destination.name}: recording returned no frame paths")
        poster_index = min(
            len(frame_paths) - 1,
            max(0, round((len(frame_paths) - 1) * poster_fraction)),
        )
        save_poster(frame_paths[poster_index], destination.with_suffix(".jpg"))
        print(
            f"{destination.name}: {recording['frames']} frames at {source_fps:.1f} fps, "
            f"{recording.get('duration_ms', 0)} ms, {destination.stat().st_size} bytes, "
            f"poster {destination.with_suffix('.jpg').stat().st_size} bytes"
        )
    finally:
        stop_app(process, client)
        shutil.rmtree(frames, ignore_errors=True)


def hide_activity_dock(client):
    client.ui("window.dock", visible=False)


def show_simulation_graph(client, name):
    client.ui("documents.activate", text="A/MS Simulation")
    client.wait_idle(150)
    client.ui("simulation.select", name=name)
    client.wait_idle(250)
    bars = client.command(
        "find", selector=".QTabBar", limit=20, include_invisible=False
    )["widgets"]
    index = next(
        (
            candidate
            for candidate, widget in enumerate(bars)
            if widget["geometry"]["width"] < 300
        ),
        None,
    )
    if index is None:
        raise RuntimeError("simulation Properties/Graphs tab bar not found")
    client.command(
        "click", target=".QTabBar", index=index, x=110, y=15, include_invisible=False
    )
    client.wait_idle(250)


def prepare_inverter(cli, root):
    project = root / "inverter"
    run_cli(cli, "project-create", project, "CMOS inverter")
    run_cli(cli, "schematic-add-cell", project, "inv", "ihp-sg13g2")
    run_cli(
        cli,
        "schematic-add-component",
        project,
        "inv",
        "Pulse Voltage Source",
        "VIN",
        -350,
        75,
        "value=PULSE(0 1.2 1n 100p 100p 5n 10n)",
    )
    run_cli(
        cli,
        "schematic-add-component",
        project,
        "inv",
        "Voltage Source",
        "VDD",
        0,
        450,
        "value=1.2",
    )
    run_cli(
        cli, "schematic-add-component", project, "inv", "IHP PMOS 1.2V", "MP", 0, 220
    )
    run_cli(
        cli, "schematic-add-component", project, "inv", "IHP NMOS 1.2V", "MN", 0, -60
    )
    run_cli(cli, "schematic-add-component", project, "inv", "Ground", "GND", 0, -320)
    run_cli(cli, "schematic-add-component", project, "inv", "Output", "OUT", 350, 80)
    run_cli(cli, "schematic-add-net", project, "inv", "in", "VIN.+", "MP.G", "MN.G")
    run_cli(cli, "schematic-add-net", project, "inv", "out", "MP.D", "MN.D", "OUT.OUT")
    run_cli(cli, "schematic-add-net", project, "inv", "vdd", "VDD.+", "MP.S", "MP.B")
    run_cli(
        cli,
        "schematic-add-net",
        project,
        "inv",
        "0",
        "VDD.-",
        "MN.S",
        "MN.B",
        "GND.GND",
    )
    run_cli(cli, "schematic-validate", project, "inv")
    run_cli(
        cli,
        "simulation-add",
        project,
        "inv_tran",
        "inv",
        "transient",
        "10n",
        "5p",
        "v(in)",
        "v(out)",
    )
    run_cli(cli, "simulation-run", project, "inv_tran")
    info = json.loads(run_cli(cli, "schematic-info", project, "inv"))
    instances = {entry["name"]: entry["id"] for entry in info["instances"]}
    return project, instances


def prepare_ladder(cli, root):
    project = root / "ladder"
    run_cli(cli, "project-create", project, "RC ladder")
    run_cli(cli, "schematic-add-cell", project, "ladder", "generic")
    run_cli(
        cli,
        "schematic-add-component",
        project,
        "ladder",
        "Pulse Voltage Source",
        "V1",
        0,
        0,
        "value=PULSE(0 1 1n 1n 1n 10u 20u)",
    )
    for index in range(1, 5):
        y = 200 - (index - 1) * 100
        run_cli(
            cli,
            "schematic-add-component",
            project,
            "ladder",
            "Resistor",
            f"R{index}",
            index * 150,
            y,
            "resistance=10k",
        )
        run_cli(
            cli,
            "schematic-add-component",
            project,
            "ladder",
            "Capacitor",
            f"C{index}",
            index * 150,
            y - 150,
            "capacitance=1n",
        )
        run_cli(
            cli,
            "schematic-add-component",
            project,
            "ladder",
            "Ground",
            f"G{index}",
            index * 150,
            y - 250,
        )
    run_cli(cli, "schematic-add-net", project, "ladder", "in", "V1.+", "R1.1")
    for index in range(1, 4):
        run_cli(
            cli,
            "schematic-add-net",
            project,
            "ladder",
            f"n{index}",
            f"R{index}.2",
            f"C{index}.1",
            f"R{index + 1}.1",
        )
    run_cli(cli, "schematic-add-net", project, "ladder", "out", "R4.2", "C4.1")
    run_cli(
        cli,
        "schematic-add-net",
        project,
        "ladder",
        "gnd",
        "V1.-",
        "C1.2",
        "C2.2",
        "C3.2",
        "C4.2",
        "G1.GND",
        "G2.GND",
        "G3.GND",
        "G4.GND",
    )
    run_cli(cli, "schematic-validate", project, "ladder")
    run_cli(
        cli,
        "simulation-add",
        project,
        "ladder_tran",
        "ladder",
        "transient",
        "40u",
        "20n",
        "v(in)",
        "v(n1)",
        "v(n2)",
        "v(n3)",
        "v(out)",
    )
    run_cli(cli, "simulation-run", project, "ladder_tran")
    return project


def prepare_hierarchical_layout(cli, root):
    project = root / "layout"
    script = root / "inv_layout.py"
    script.write_text(
        """layout.plan(devices=2, rows=1, target_utilization=0.10, max_gap_um=40, require_composition=True)
mn = layout.device("nmos", name="MN", w="2u", l="0.13u", nets={"G": "IN", "D": "OUT", "S": "VSS", "B": "VSS"})
mp = layout.device("pmos", name="MP", w="4u", l="0.13u", nets={"G": "IN", "D": "OUT", "S": "VDD", "B": "VDD"})
row = layout.row(gap=layout.um(1.0), align="bottom")
row.add(mn)
row.add(mp)
layout.add(row, x=layout.um(1.0), y=layout.um(1.0))
layout.finish_placement()
""",
        encoding="utf-8",
    )
    run_cli(cli, "project-create", project, "Hierarchical layout")
    run_cli(cli, "layout-add-procedural", project, "inv", "ihp-sg13g2", script)
    run_cli(cli, "project-trust", project, "ihp-sg13g2", "trusted")
    run_cli(cli, "layout-regenerate", project, "inv", "180")

    ports = json.loads(run_cli(cli, "layout-list-ports", project, "inv (generated)"))
    for port in ports["ports"]:
        run_cli(
            cli,
            "layout-update-port",
            project,
            "inv (generated)",
            port["name"],
            "--hidden",
        )

    run_cli(cli, "layout-add-cell", project, "block", "ihp-sg13g2")
    for index in range(1, 5):
        x = ((index - 1) % 2) * 5000
        y = ((index - 1) // 2) * 6000
        run_cli(
            cli,
            "layout-add-instance",
            project,
            "block",
            "inv (generated)",
            f"I{index}",
            x,
            y,
        )
    return project


def prepare_physical_design(cli, root):
    project = root / "physical"
    source = root / "mac.sv"
    source.write_text(
        """module mac(
    input  logic        clk,
    input  logic        rst_n,
    input  logic [7:0]  a,
    input  logic [7:0]  b,
    output logic [15:0] y
);
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) y <= 16'd0;
        else        y <= y + (a * b);
endmodule
""",
        encoding="utf-8",
    )
    run_cli(cli, "project-create", project, "Physical design")
    run_cli(cli, "schematic-add-sv", project, "mac")
    run_cli(
        cli, "schematic-set-text", project, "mac", "--kind", "systemverilog", source
    )
    run_cli(
        cli,
        "implementation-create",
        project,
        "mac_impl",
        "--top",
        "mac",
        "--pdk",
        "gf180mcuA",
        "--source-cell",
        "mac",
        "--utilization",
        "0.35",
    )
    run_cli(
        cli,
        "implementation-run",
        project,
        "mac_impl",
        "--to",
        "routing",
        "--timeout",
        "900",
    )
    run_cli(cli, "implementation-export-gds", project, "mac_impl")
    run_cli(
        cli, "implementation-import", project, "mac_impl", "--layout-name", "mac_layout"
    )
    return project


def project_is_ready(kind, project):
    if kind in ("inverter", "ladder"):
        return (project / "project.ovpro").is_file()
    if kind == "layout":
        return (project / "lay" / "block.ovlay").is_file()
    if kind == "physical":
        return (project / "lay" / "mac_layout.ovlay").is_file()
    return False


def ensure_project(kind, cli, projects_dir):
    project = projects_dir / kind
    if project_is_ready(kind, project):
        if kind == "inverter":
            info = json.loads(run_cli(cli, "schematic-info", project, "inv"))
            instances = {entry["name"]: entry["id"] for entry in info["instances"]}
            return project, instances
        return project, None
    if project.exists():
        shutil.rmtree(project)
    if kind == "inverter":
        return prepare_inverter(cli, project.parent)
    if kind == "ladder":
        return prepare_ladder(cli, project.parent), None
    if kind == "layout":
        return prepare_hierarchical_layout(cli, project.parent), None
    if kind == "physical":
        return prepare_physical_design(cli, project.parent), None
    raise ValueError(kind)


def schematic_clip(app, project, instances, destination):
    ids = instances or {}

    def prepare(client):
        hide_activity_dock(client)
        client.ui("documents.activate", text="A/MS Schematic")
        client.ui("schematic.frame")
        client.wait_idle(150)

    def action(client):
        client.pointer(target="root", x=690, y=330, move_ms=0)
        wait(0.6)
        for zoom in (0.55, 0.70, 0.85, 1.0):
            client.ui("schematic.zoom", zoom=zoom, x=0, y=80)
            wait(0.16)
        wait(0.5)
        if "MP" in ids:
            client.ui("schematic.select_instance", id=ids["MP"])
            wait(1.0)
        if "MN" in ids:
            client.ui("schematic.select_instance", id=ids["MN"])
            wait(1.0)
        for zoom in (0.85, 0.70, 0.55, 0.45):
            client.ui("schematic.zoom", zoom=zoom, x=0, y=80)
            wait(0.14)
        client.ui("schematic.frame")
        wait(0.8)

    capture_clip(app, project, destination, prepare, action, poster_fraction=0.62)


def layout_clip(app, project, destination):
    def prepare(client):
        hide_activity_dock(client)
        client.ui("documents.activate", text="Layout")
        client.ui("layout.open", name="block")
        client.ui("layout.frame")
        client.wait_idle(150)

    def action(client):
        client.pointer(target="root", x=700, y=330, move_ms=0)
        wait(0.5)
        for zoom in (0.065, 0.075, 0.085, 0.10):
            client.ui("layout.zoom", zoom=zoom, x=2500, y=2800)
            wait(0.16)
        wait(0.5)
        for step in range(14):
            x = 1400 + (4400 - 1400) * step / 13
            y = 1600 + (4200 - 1600) * step / 13
            client.ui("layout.zoom", zoom=0.10, x=x, y=y)
            wait(0.08)
        wait(0.5)
        for zoom in (0.09, 0.08, 0.07):
            client.ui("layout.zoom", zoom=zoom, x=3000, y=3000)
            wait(0.14)
        client.ui("layout.frame")
        wait(0.8)

    capture_clip(app, project, destination, prepare, action, poster_fraction=0.92)


def simulation_clip(app, project, destination):
    def prepare(client):
        show_simulation_graph(client, "ladder_tran")
        hide_activity_dock(client)
        client.wait_idle(200)

    def action(client):
        client.pointer(target="root", x=930, y=330, move_ms=0)
        wait(0.8)
        for _ in range(4):
            client.ui("simulation.wheel", delta=120, x=650, y=300)
            wait(0.18)
        wait(0.5)
        client.ui("simulation.cursor", which=0, x=5e-6)
        wait(0.5)
        client.ui("simulation.cursor", which=1, x=15e-6)
        wait(1.1)
        client.ui("simulation.reset_view")
        wait(0.6)
        client.ui("simulation.clear_cursors")
        wait(0.35)
        client.ui("simulation.wheel", delta=-120, x=900, y=330)
        wait(0.6)

    capture_clip(app, project, destination, prepare, action, poster_fraction=0.58)


def physical_clip(app, project, destination):
    def show_device_and_routing_layers(client):
        bars = client.command(
            "find", selector=".QTabBar", limit=20, include_invisible=False
        )["widgets"]
        layer_tab = next(
            (
                index
                for index, widget in enumerate(bars)
                if 180 <= widget["geometry"]["width"] < 300
            ),
            None,
        )
        if layer_tab is None:
            raise RuntimeError("layout Layers tab not found")
        client.command(
            "click", target=".QTabBar", index=layer_tab, x=115, y=15, include_invisible=False
        )
        client.wait_idle(100)

        hide_all = client.command(
            "find", selector="@accessible:Hide all layers", limit=1, include_invisible=False
        )["widgets"]
        if hide_all:
            client.command("click", target="@accessible:Hide all layers", include_invisible=False)
        else:
            client.command("click", target="@accessible:Show all layers", include_invisible=False)
            client.wait_idle(50)
            client.command("click", target="@accessible:Hide all layers", include_invisible=False)

        # Keep the front-end device layers visible, then scroll to enable a
        # representative lower routing layer. Rows outside the initial viewport
        # require scrolling before they can be clicked.
        layer_tree = "@accessible:Layer visibility"
        for row_y in (70, 90, 150, 230, 310, 330, 350):
            client.command(
                "click", target=layer_tree, x=8, y=row_y, include_invisible=False
            )
        client.command(
            "wheel", target=layer_tree, x=150, y=320, delta=-1200, include_invisible=False
        )
        client.wait_idle(100)
        client.command("click", target=layer_tree, x=8, y=150, include_invisible=False)  # Via1
        client.command("click", target=layer_tree, x=28, y=190, include_invisible=False)  # Metal2 drawing

    def prepare(client):
        hide_activity_dock(client)
        client.ui("documents.activate", text="Layout")
        client.ui("layout.open", name="mac_layout")
        client.wait_idle(250)
        client.ui("layout.frame")
        show_device_and_routing_layers(client)
        client.ui("layout.zoom", zoom=0.005, x=90000, y=86500)
        client.wait_idle(200)
        # Show the completed run and its metrics briefly, then return to Layout
        # for the cell and routing geometry that the stage preview does not draw.
        client.ui("documents.activate", text="Physical Design")
        client.wait_idle(200)
        client.command(
            "click", target=".QTreeWidget", index=0, x=80, y=30, include_invisible=False
        )
        client.wait_idle(200)
        client.command(
            "click", target=".QTabBar", index=1, x=115, y=15, include_invisible=False
        )

    def action(client):
        wait(1.2)
        client.ui("documents.activate", text="Layout")
        client.wait_idle(150)
        client.pointer(target="root", x=700, y=330, move_ms=0)
        wait(0.8)
        for zoom in (0.008, 0.012):
            client.ui("layout.zoom", zoom=zoom, x=90000, y=86500)
            wait(0.4)
        wait(0.8)
        client.ui("layout.zoom", zoom=0.008, x=96000, y=90000)
        wait(0.45)
        client.ui("layout.zoom", zoom=0.005, x=90000, y=86500)
        wait(0.8)

    capture_clip(
        app, project, destination, prepare, action, poster_fraction=0.88, size=(960, 540)
    )


def python_clip(app, project, destination):
    def prepare(client):
        hide_activity_dock(client)
        client.ui("documents.activate", text="Layout")
        client.wait_idle(200)

    def action(client):
        wait(0.6)
        client.pointer(target="root", x=700, y=330, move_ms=0)
        wait(0.3)
        client.command(
            "click", target="text=Regenerate layout", include_invisible=False
        )
        wait(0.6)
        client.ui("layout.compact_ports")
        client.ui("layout.open", name="inv (generated)")
        client.ui("layout.frame")
        wait(0.4)
        for zoom in (0.10, 0.12, 0.14, 0.16):
            client.ui("layout.zoom", zoom=zoom, x=3000, y=2800)
            wait(0.16)
        wait(0.5)
        for zoom in (0.14, 0.12, 0.10, 0.08):
            client.ui("layout.zoom", zoom=zoom, x=3000, y=2800)
            wait(0.14)
        client.ui("layout.frame")
        wait(0.8)

    capture_clip(app, project, destination, prepare, action, poster_fraction=0.78)


def ai_clip(app, project, destination):
    def prepare(client):
        client.ui("window.dock", visible=True, height=320)
        client.ui("agent.demo_transcript")
        client.ui("documents.activate", text="A/MS Schematic")
        client.ui("schematic.frame")
        client.ui("schematic.zoom", zoom=0.65, x=0, y=80)
        client.wait_idle(200)

    def action(client):
        wait(1.8)
        client.pointer(target="root", x=780, y=360, move_ms=0)
        wait(1.4)
        show_simulation_graph(client, "inv_tran")
        client.ui("window.dock", visible=False)
        client.wait_idle(250)
        for _ in range(3):
            client.ui("simulation.wheel", delta=120, x=650, y=280)
            wait(0.18)
        wait(0.5)
        client.ui("simulation.cursor", which=0, x=1.2e-9)
        wait(0.45)
        client.ui("simulation.cursor", which=1, x=6.2e-9)
        wait(1.0)
        client.ui("simulation.reset_view")
        wait(0.7)

    capture_clip(app, project, destination, prepare, action, poster_fraction=0.28)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        default=Path.home()
        / "repositories"
        / "openvlsi-website"
        / "static"
        / "rsc"
        / "features",
        help="directory that receives the MP4 and JPG assets",
    )
    parser.add_argument(
        "--projects-dir",
        type=Path,
        default=None,
        help="retain generated projects in this directory and reuse them when present",
    )
    parser.add_argument(
        "--only",
        default="",
        help="comma-separated clip names to regenerate",
    )
    args = parser.parse_args()

    selected = {name.strip() for name in args.only.split(",") if name.strip()} or set(
        CLIPS
    )
    unknown = selected.difference(CLIPS)
    if unknown:
        raise SystemExit(f"unknown clip(s): {', '.join(sorted(unknown))}")

    app, cli = binary_paths()
    projects_dir = args.projects_dir or Path(
        tempfile.mkdtemp(prefix="openvlsi-site-projects-")
    )
    projects_dir.mkdir(parents=True, exist_ok=True)
    args.output.mkdir(parents=True, exist_ok=True)

    try:
        inverter, instances = ensure_project("inverter", cli, projects_dir)
        ladder = (
            ensure_project("ladder", cli, projects_dir)[0]
            if "simulation-analysis" in selected
            else None
        )
        layout = (
            ensure_project("layout", cli, projects_dir)[0]
            if {"hierarchical-layout", "python-automation"}.intersection(selected)
            else None
        )
        physical = (
            ensure_project("physical", cli, projects_dir)[0]
            if "physical-design" in selected
            else None
        )

        if "schematic-capture" in selected:
            schematic_clip(
                app, inverter, instances, args.output / "schematic-capture.mp4"
            )
        if "hierarchical-layout" in selected:
            layout_clip(app, layout, args.output / "hierarchical-layout.mp4")
        if "simulation-analysis" in selected:
            simulation_clip(app, ladder, args.output / "simulation-analysis.mp4")
        if "physical-design" in selected:
            physical_clip(app, physical, args.output / "physical-design.mp4")
        if "python-automation" in selected:
            python_clip(app, layout, args.output / "python-automation.mp4")
        if "ai-assisted-design" in selected:
            ai_clip(app, inverter, args.output / "ai-assisted-design.mp4")
    finally:
        if args.projects_dir is None:
            shutil.rmtree(projects_dir, ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
