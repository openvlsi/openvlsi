#!/usr/bin/env python3
"""Generate short MP4 clips for the OpenVLSI user guide.

The clips are recorded through the headless UI test server and encoded as
H.264 MP4, which has the broadest browser support of the common web video
formats. Run from the repository root after building the GUI and CLI:

    python3 tests/ui/docs_media.py
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from docs_screenshots import prepare_project, run_cli, start_app, stop_app  # noqa: E402

FPS = 15
WIDTH = 1280
HEIGHT = 800


def wait(seconds=0.5):
    time.sleep(seconds)


def encode(frames, output):
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise SystemExit("ffmpeg is required to encode documentation videos")
    output.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            ffmpeg,
            "-y",
            "-hide_banner",
            "-loglevel",
            "error",
            "-framerate",
            str(FPS),
            "-i",
            str(frames / "frame-%05d.png"),
            "-vf",
            f"scale={WIDTH}:{HEIGHT}:flags=lanczos",
            "-c:v",
            "libx264",
            "-preset",
            "slow",
            "-crf",
            "24",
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


def capture_video(app, project, destination, prepare, action):
    process, client = start_app(app, project, 1)
    frames = Path(tempfile.mkdtemp(prefix="openvlsi-video-"))
    try:
        prepare(client)
        client.wait_idle(150)
        client.start_recording(
            target="root",
            path=frames,
            fps=FPS,
            max_duration_ms=20000,
        )
        try:
            action(client)
        finally:
            recording = client.stop_recording()
        client.wait_idle(100)
        if recording["frames"] < 2:
            raise RuntimeError(f"{destination.name}: recording produced too few frames")
        encode(frames, destination)
        print(
            f"{destination.name}: {recording['frames']} frames, {destination.stat().st_size} bytes"
        )
    finally:
        stop_app(process, client)
        shutil.rmtree(frames, ignore_errors=True)


def document_tab_bar_index(client):
    widgets = client.command(
        "find", selector=".QTabBar", limit=20, include_invisible=False
    )["widgets"]
    for index, widget in enumerate(widgets):
        if widget["global"]["y"] <= 30 and widget["geometry"]["width"] > 500:
            return index
    raise RuntimeError("document tab bar not found")


def click_document_tab(client, x, move_ms=450):
    client.command(
        "click",
        target=".QTabBar",
        index=document_tab_bar_index(client),
        x=x,
        y=16,
        move_ms=move_ms,
        include_invisible=False,
    )
    client.wait_idle(100)


def workspace_prepare(client):
    client.ui("documents.activate", text="A/MS Schematic")
    client.ui("schematic.frame")
    client.wait_idle(150)


def workspace_action(client):
    client.pointer(target="root", x=71, y=36, move_ms=0)
    wait(0.4)
    click_document_tab(client, 531, move_ms=450)
    wait(0.8)
    client.ui("layout.frame")
    wait(0.8)
    click_document_tab(client, 643, move_ms=450)
    wait(0.8)
    client.ui("simulation.select", name="rc_tran")
    wait(0.8)
    click_document_tab(client, 71, move_ms=450)
    wait(0.7)


def layout_prepare(client):
    client.ui("documents.activate", text="Layout")
    client.ui("layout.frame")
    client.wait_idle(150)


def layout_action(client):
    wait(0.4)
    for zoom in (0.2, 0.25, 0.3, 0.4, 0.5, 0.55):
        client.ui("layout.zoom", zoom=zoom, x=2100, y=1350)
        wait(0.08)
    wait(0.4)
    client.ui("layout.click_at", x=2100, y=1350)
    wait(0.6)
    for step in range(12):
        x = 2100 + (3600 - 2100) * step / 11
        client.ui("layout.zoom", zoom=0.55, x=x, y=1350)
        wait(0.06)
    wait(0.4)
    client.ui("layout.click_at", x=3600, y=1350)
    wait(0.6)
    for zoom in (0.5, 0.4, 0.3, 0.2, 0.17):
        client.ui("layout.zoom", zoom=zoom, x=2100, y=1350)
        wait(0.08)
    client.ui("layout.frame")
    wait(0.5)


def schematic_prepare(client):
    client.ui("documents.activate", text="A/MS Schematic")
    client.ui("schematic.frame")
    client.wait_idle(150)


def schematic_action(client, instances):
    wait(0.4)
    for zoom in (0.5, 0.75, 1.0, 1.5, 2.0):
        client.ui("schematic.zoom", zoom=zoom, x=150, y=0)
        wait(0.08)
    wait(0.4)
    client.ui("schematic.select_instance", id=instances["R1"])
    wait(0.6)
    client.ui("schematic.select_instance", id=instances["C1"])
    wait(0.6)
    for zoom in (1.5, 1.0, 0.7, 0.5):
        client.ui("schematic.zoom", zoom=zoom, x=150, y=0)
        wait(0.08)
    client.ui("schematic.frame")
    wait(0.5)


def main():
    repo = Path(__file__).resolve().parents[2]
    app = Path(
        os.environ.get("OPENVLSI_BIN", repo / "build/linux/x86_64/release/openvlsi")
    )
    cli = Path(
        os.environ.get("OPENVLSI_CLI", repo / "build/linux/x86_64/release/openvlsi-cli")
    )
    for binary in (app, cli):
        if not binary.is_file():
            raise SystemExit(f"missing binary: {binary}")

    output = repo / "docs" / "_static" / "tutorials"
    output.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="openvlsi-doc-video-") as directory:
        root = Path(directory)
        project = prepare_project(cli, root)
        info = run_cli(cli, "schematic-info", project, "rc_lowpass")
        instances = {
            entry["name"]: entry["id"] for entry in json.loads(info)["instances"]
        }

        capture_video(
            app,
            project,
            output / "workspace-demo.mp4",
            workspace_prepare,
            workspace_action,
        )
        capture_video(
            app,
            project,
            output / "layout-demo.mp4",
            layout_prepare,
            layout_action,
        )
        capture_video(
            app,
            project,
            output / "schematic-demo.mp4",
            schematic_prepare,
            lambda client: schematic_action(client, instances),
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
