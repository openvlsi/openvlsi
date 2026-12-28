"""Minimal synchronous client for the OpenVLSI in-process UI test server."""

import json
import queue
import threading
import time
from pathlib import Path

import websocket


class UiTestError(RuntimeError):
    pass


_OUTPUT_EOF = object()


class _ProcessOutput:
    """Queue complete stdout lines without competing with the API client."""

    def __init__(self, stream):
        self._lines = queue.Queue()

        def read_lines():
            try:
                for line in stream:
                    self._lines.put(line)
            finally:
                self._lines.put(_OUTPUT_EOF)

        threading.Thread(target=read_lines, daemon=True).start()

    def read_line(self, timeout):
        try:
            line = self._lines.get(timeout=timeout)
        except queue.Empty:
            return ""
        if line is _OUTPUT_EOF:
            raise UiTestError("application closed its UI test output")
        return line


def _process_output(process):
    output = getattr(process, "_openvlsi_ui_test_output", None)
    if output is None:
        output = _ProcessOutput(process.stdout)
        process._openvlsi_ui_test_output = output
    return output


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
        self._process = None
        self._output = None
        self._next_id = 0

    @classmethod
    def from_stdio_process(cls, process, timeout=10.0):
        client = cls.__new__(cls)
        client._socket = None
        client._process = process
        client._output = _process_output(process)
        client._timeout = timeout
        client._write_lock = threading.Lock()
        client._next_id = 0
        return client

    def close(self):
        if self._socket is not None:
            self._socket.close()
        elif self._process.stdin and not self._process.stdin.closed:
            self._process.stdin.close()

    def command(self, command_name, **params):
        self._next_id += 1
        request_id = str(self._next_id)
        request = json.dumps(
            {"id": request_id, "command": command_name, "params": params},
            separators=(",", ":"),
        )
        if self._socket is not None:
            self._socket.send(request)
        else:
            with self._write_lock:
                self._process.stdin.write(request + "\n")
                self._process.stdin.flush()
        while True:
            if self._socket is not None:
                raw_message = self._socket.recv()
            else:
                raw_message = self._output.read_line(self._timeout)
                if not raw_message:
                    raise UiTestError(f"timed out waiting for {command_name} response")
            message = json.loads(raw_message)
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
    output = _process_output(process)
    deadline = time.time() + timeout
    while time.time() < deadline:
        if process.poll() is not None:
            raise UiTestError(f"application exited with {process.returncode}")
        line = output.read_line(min(0.25, max(0.0, deadline - time.time())))
        if not line:
            continue
        if "OPENVLSI_UI_TEST_READY" in line:
            return int(line.rsplit(maxsplit=1)[-1])
    raise UiTestError("timed out waiting for OPENVLSI_UI_TEST_READY")


def wait_for_stdio(process, timeout=20.0):
    """Waits until the app is ready for newline-delimited JSON on its pipes."""
    output = _process_output(process)
    deadline = time.time() + timeout
    while time.time() < deadline:
        if process.poll() is not None:
            raise UiTestError(f"application exited with {process.returncode}")
        line = output.read_line(min(0.25, max(0.0, deadline - time.time())))
        if "OPENVLSI_UI_TEST_READY stdio" in line:
            return
    raise UiTestError("timed out waiting for OPENVLSI_UI_TEST_READY stdio")
