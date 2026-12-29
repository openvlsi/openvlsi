#!/usr/bin/env python3
"""Regenerate the README screenshot through the headless UI test server.

Builds a temporary pulse-source RC schematic like the original README image,
selects V1, switches the left panel to Devices, and captures the full window at
1920x1079. Run from the repository root after building the GUI and CLI:

    python3 tests/ui/readme_screenshot.py
"""

import argparse
import json
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from docs_screenshots import run_cli, start_app, stop_app  # noqa: E402


def prepare_project(cli: Path, root: Path) -> tuple[Path, int]:
    project_dir = root / "screenshot"
    run_cli(cli, "project-create", project_dir, "ice-project-9")
    run_cli(cli, "schematic-add-cell", project_dir, "Schematic01", "generic")
    run_cli(
        cli,
        "schematic-add-component",
        project_dir,
        "Schematic01",
        "Pulse Voltage Source",
        "V1",
        0,
        0,
    )
    run_cli(
        cli,
        "schematic-add-component",
        project_dir,
        "Schematic01",
        "Resistor",
        "R1",
        50,
        75,
        "resistance=1k",
    )
    run_cli(
        cli,
        "schematic-add-component",
        project_dir,
        "Schematic01",
        "Capacitor",
        "C1",
        135,
        75,
        "capacitance=50u",
    )
    run_cli(
        cli,
        "schematic-add-component",
        project_dir,
        "Schematic01",
        "Ground",
        "G1",
        0,
        -75,
    )
    run_cli(
        cli,
        "schematic-add-component",
        project_dir,
        "Schematic01",
        "Ground",
        "G2",
        185,
        -75,
    )
    run_cli(cli, "schematic-add-net", project_dir, "Schematic01", "N31", "V1.+", "R1.1")
    run_cli(cli, "schematic-add-net", project_dir, "Schematic01", "N32", "R1.2", "C1.1")
    run_cli(
        cli, "schematic-add-net", project_dir, "Schematic01", "N33", "C1.2", "G2.GND"
    )
    run_cli(
        cli, "schematic-add-net", project_dir, "Schematic01", "N30", "V1.-", "G1.GND"
    )
    run_cli(cli, "schematic-validate", project_dir, "Schematic01")
    info = json.loads(run_cli(cli, "schematic-info", project_dir, "Schematic01"))
    v1_id = next(entry["id"] for entry in info["instances"] if entry["name"] == "V1")
    return project_dir / "project.ovpro", v1_id


def main() -> int:
    repo = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        default=repo / ".github" / "screenshot_1.png",
        help="path for the generated screenshot",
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

    output = args.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="openvlsi-readme-shot-") as directory:
        project, v1_id = prepare_project(cli, Path(directory))
        process, client = start_app(app, project, 1)
        try:
            client.ui("window.resize", width=1920, height=1079)
            client.wait_idle(150)
            client.ui("documents.activate", text="A/MS Schematic")
            client.wait_idle(100)
            client.command(
                "click",
                target=".QTabBar",
                index=2,
                x=110,
                y=15,
                include_invisible=False,
            )
            client.wait_idle(150)
            client.ui("schematic.frame")
            client.ui("schematic.select_instance", id=v1_id)
            client.wait_idle(250)
            client.command("screenshot", target="root", path=str(output))
        finally:
            stop_app(process, client)
    print(f"wrote {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
