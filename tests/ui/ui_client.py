"""Minimal synchronous client for the OpenVLSI in-process UI test server."""

import json
import time

import websocket


class UiTestError(RuntimeError):
    pass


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
