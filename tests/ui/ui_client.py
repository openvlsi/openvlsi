"""Minimal synchronous client for the OpenVLSI in-process UI test server."""

import json
import time
from pathlib import Path

import websocket


class UiTestError(RuntimeError):
    pass


def frames_to_gif(frame_paths, output_path, fps=10, loop=0, optimize=True, max_width=None):
    """Assemble recorded PNG frames into an animated GIF with Pillow."""
    from PIL import Image

    paths = [Path(path) for path in frame_paths]
    if not paths:
        raise UiTestError("recording has no frames")
    frames = []
    for path in paths:
        with Image.open(path) as image:
            frame = image.convert("RGB")
            if max_width:
                frame.thumbnail((max_width, max_width), Image.Resampling.LANCZOS)
            frames.append(frame)
    output = Path(output_path)
    output.parent.mkdir(parents=True, exist_ok=True)
    duration = max(20, round(1000 / max(1, fps)))
    frames[0].save(
        output,
        save_all=True,
        append_images=frames[1:],
        duration=duration,
        loop=loop,
        optimize=optimize,
        disposal=2,
    )
    return output


class UiClient:
    def __init__(self, port, token=None, timeout=10.0):
        url = f"ws://127.0.0.1:{port}"
        if token:
            url += f"?token={token}"
        self._socket = websocket.create_connection(url, timeout=timeout)
        self._next_id = 0

    def close(self):
        self._socket.close()

    def command(self, command_name, **params):
        self._next_id += 1
        request_id = str(self._next_id)
        self._socket.send(
            json.dumps({"id": request_id, "command": command_name, "params": params})
        )
        while True:
            message = json.loads(self._socket.recv())
            if message.get("id") != request_id:
                continue
            if not message.get("ok"):
                error = message.get("error") or {}
                raise UiTestError(f"{command_name}: {error.get('message', message)}")
            return message.get("result")

    def ui(self, command, **params):
        params["command"] = command
        return self.command("ui", **params)

    def wait_idle(self, settle_ms=50):
        return self.command("wait_idle", settle_ms=settle_ms)

    def pointer(self, target="root", x=None, y=None, visible=True, move_ms=None):
        params = {"target": target, "visible": visible}
        if x is not None:
            params["x"] = x
        if y is not None:
            params["y"] = y
        if move_ms is not None:
            params["move_ms"] = move_ms
        return self.command("pointer", **params)

    def start_recording(
        self,
        target="root",
        path=None,
        fps=10,
        max_duration_ms=30000,
        overlay=True,
    ):
        params = {
            "target": target,
            "fps": fps,
            "max_duration_ms": max_duration_ms,
            "overlay": overlay,
        }
        if path is not None:
            params["path"] = str(path)
        return self.command("record.start", **params)

    def stop_recording(self):
        return self.command("record.stop")

    def recording_status(self):
        return self.command("record.status")

    def save_gif(self, recording, output_path, fps=None, loop=0, max_width=None):
        return frames_to_gif(
            recording.get("frame_paths", []),
            output_path,
            fps=fps or recording.get("fps", 10),
            loop=loop,
            max_width=max_width,
        )

    def record_gif(
        self,
        output_path,
        action,
        target="root",
        path=None,
        fps=10,
        max_duration_ms=30000,
        overlay=True,
        max_width=None,
    ):
        self.start_recording(
            target=target,
            path=path,
            fps=fps,
            max_duration_ms=max_duration_ms,
            overlay=overlay,
        )
        try:
            action()
        finally:
            recording = self.stop_recording()
        self.save_gif(recording, output_path, fps=fps, max_width=max_width)
        return recording


def wait_for_server(process, timeout=20.0):
    """Reads the child's stdout until the ready line and returns the port."""
    import queue
    import threading

    lines = queue.Queue()
    threading.Thread(target=lambda: [lines.put(line) for line in process.stdout], daemon=True).start()

    deadline = time.time() + timeout
    while time.time() < deadline:
        if process.poll() is not None:
            raise UiTestError(f"application exited with {process.returncode}")
        try:
            line = lines.get(timeout=0.25)
        except queue.Empty:
            continue
        if "OPENVLSI_UI_TEST_READY" in line:
            return int(line.rsplit(maxsplit=1)[-1])
    raise UiTestError("timed out waiting for OPENVLSI_UI_TEST_READY")
