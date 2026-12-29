#!/usr/bin/env python3
"""Headless smoke test for the in-process OpenVLSI UI test server.

Run from the repository root after building the GUI:

    python3 tests/ui/smoke.py

The application is started with QT_QPA_PLATFORM=offscreen and a temporary
project; the test drives the real widgets and asserts on the project/canvas
state exposed by the ui.* commands.
"""

import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ui_client import (  # noqa: E402
    UiClient,
    UiTestError,
    frames_to_gif,
    wait_for_server,
)


def write_project(root: Path):
    layer = {
        "id": 1,
        "name": "M1",
        "number": 1,
        "datatype": 0,
        "color": "#ff002b",
        "pattern": -1,
    }
    project = {
        "format": "openvlsi-project",
        "schema_version": 3,
        "identity": "ui-smoke",
        "name": "ui-smoke",
        "grid": 5,
        "units": {"nanometers_per_unit": 1, "denominator": 1},
        "layers": [layer],
        "inventory": {
            "schematics": {"sch/TestSch.ovsch": 1},
            "layouts": {"lay/Test.ovlay": 1},
        },
    }
    shapes = []
    for index in range(6):
        shapes.append(
            {
                "id": index + 1,
                "layer": 1,
                "rectangle": {"x": index * 1000, "y": 0, "width": 800, "height": 600},
            }
        )
    ports = [
        {
            "id": 1,
            "name": "IN",
            "layer": 1,
            "rectangle": {"x": -500, "y": 200, "width": 600, "height": 200},
            "direction": "input",
            "side": "left",
            "label": "IN",
        },
        {
            "id": 2,
            "name": "OUT",
            "layer": 1,
            "rectangle": {"x": 6500, "y": 200, "width": 600, "height": 200},
            "direction": "output",
            "side": "right",
            "label": "OUT",
        },
    ]
    layout = {
        "format": "openvlsi-layout",
        "schema_version": 3,
        "id": 1,
        "name": "Test",
        "pdk": "generic",
        "shapes": shapes,
        "ports": ports,
    }
    schematic = {
        "format": "openvlsi-schematic",
        "schema_version": 3,
        "id": 1,
        "name": "TestSch",
        "pdk": "generic",
    }
    (root / "sch").mkdir(parents=True, exist_ok=True)
    (root / "lay").mkdir(parents=True, exist_ok=True)
    (root / "project.ovpro").write_text(json.dumps(project, indent=2) + "\n", encoding="utf-8")
    (root / "sch" / "TestSch.ovsch").write_text(
        json.dumps(schematic, indent=2) + "\n", encoding="utf-8"
    )
    (root / "lay" / "Test.ovlay").write_text(
        json.dumps(layout, indent=2) + "\n", encoding="utf-8"
    )
    return root / "project.ovpro"


def main():
    repo = Path(__file__).resolve().parents[2]
    binary = Path(
        os.environ.get("OPENVLSI_BIN", repo / "build/linux/x86_64/release/openvlsi")
    )
    if not binary.is_file():
        raise SystemExit(f"OpenVLSI binary not found: {binary}")

    with tempfile.TemporaryDirectory(prefix="openvlsi-ui-") as directory:
        root = Path(directory)
        project = write_project(root)
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
        process = subprocess.Popen(
            [str(binary), "--project", str(project), "--ui-test-port", "0"],
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        client = None
        try:
            port = wait_for_server(process)
            client = UiClient(port)

            assert client.command("ping")["name"] == "openvlsi-ui-test"
            info = client.ui("project.info")
            assert info["layoutCells"] == 1, info
            assert info["activeLayout"] == 1, info

            tabs = client.ui("documents.list")["tabs"]
            assert any(tab["text"] == "Layout" for tab in tabs), tabs
            client.ui("documents.activate", text="Layout")
            client.wait_idle()

            state = client.ui("layout.state")
            assert state["shapes"] == 6, state
            assert state["ports"] == 2, state
            opened = client.ui("layout.open", name="Test")
            assert opened["id"] == 1, opened
            assert client.ui("layout.state")["name"] == "Test"

            matches = client.command("find", selector="text=Select", limit=10, include_invisible=False)
            assert matches["count"] >= 1, matches
            client.command("click", target="text=Select", include_invisible=False)
            assert client.ui("layout.state")["tool"] == "select"

            client.ui("layout.select_shape", id=1)
            state = client.ui("layout.state")
            assert state["selection"] == [1], state

            client.ui("layout.click_at", x=1400, y=300)
            state = client.ui("layout.state")
            assert state["selection"] == [2], state

            details = client.ui("properties.state")
            assert details["selection"] and details["selection"][0]["kind"] == "rectangle", details
            ports = client.ui("layout.ports")
            assert len(ports["ports"]) == 2, ports
            assert client.ui("layout.instances")["instances"] == []
            assert client.ui("layout.planned_devices")["plannedDevices"] == []
            assert client.ui("layout.planned_connections")["plannedConnections"] == []

            state = client.ui("layout.only_ports", enabled=True)
            assert state["onlyPorts"] is True, state
            state = client.ui("layout.only_ports", enabled=False)
            assert state["onlyPorts"] is False, state

            schematic = client.ui("schematic.state")
            assert schematic["id"] == 1 and schematic["instances"] == 0, schematic
            client.ui("schematic.clear_selection")
            client.ui("schematic.fit")
            assert client.ui("drc.state")["drcLayout"] == 0
            assert client.ui("simulation.state")["activeSimulation"] == 0

            screenshot = root / "state.png"
            client.command("screenshot", target="root", path=str(screenshot))
            assert screenshot.is_file() and screenshot.stat().st_size > 1000

            recording = client.start_recording(
                target="root",
                path=root / "recording",
                fps=8,
                max_duration_ms=3000,
            )
            assert recording["directory"] and recording["fps"] == 8, recording
            assert client.recording_status()["active"] is True
            client.pointer(target="@accessible:Layout canvas", x=120, y=80, move_ms=0)
            client.command("click", target="@accessible:Layout canvas", x=120, y=80, move_ms=200)
            client.ui("layout.select_shape", id=1)
            client.wait_idle(250)
            recording = client.stop_recording()
            assert recording["frames"] >= 2, recording
            assert recording["width"] > 0 and recording["height"] > 0, recording
            frame_paths = [Path(path) for path in recording["frame_paths"]]
            assert frame_paths and all(path.is_file() for path in frame_paths)
            gif = root / "recording.gif"
            frames_to_gif(frame_paths, gif, fps=recording["fps"], max_width=320)
            assert gif.is_file() and gif.stat().st_size > 500
            with Image.open(gif) as image:
                assert image.width <= 320, image.size

            client.ui("layout.tool", name="rectangle")
            assert client.ui("layout.state")["tool"] == "rectangle"
            client.ui("layout.tool", name="select")

            lasso = client.ui(
                "layout.lasso",
                points=[
                    {"x": 2900, "y": -300},
                    {"x": 4900, "y": -300},
                    {"x": 4900, "y": 900},
                    {"x": 2900, "y": 900},
                ],
            )
            assert lasso["tool"] == "lasso", lasso
            assert sorted(lasso["selection"]) == [4, 5], lasso
            client.ui("layout.tool", name="select")
            assert client.ui("layout.state")["tool"] == "select"

            client.ui("window.resize", width=1200, height=700)
            assert client.ui("window.size") == {"width": 1200, "height": 700}
            client.ui("window.dock", visible=False)
            client.ui("window.dock", visible=True, height=260)

            client.ui("project.save")
            assert project.is_file()

            client.command("quit")
            client = None
            assert process.wait(timeout=10) == 0
            print("[pass] OpenVLSI UI test server smoke")
        except (
            UiTestError,
            AssertionError,
            OSError,
            subprocess.TimeoutExpired,
        ) as error:
            print(f"[fail] {error}", file=sys.stderr)
            return 1
        finally:
            if client is not None:
                client.close()
            if process.poll() is None:
                process.kill()
                process.wait(timeout=10)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
