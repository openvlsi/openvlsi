# Headless UI test server

OpenVLSI ships an optional in-process JSON/WebSocket server for headless UI
tests and AI-agent-driven verification. It is disabled by default.

## Starting it

```sh
QT_QPA_PLATFORM=offscreen ./build/linux/x86_64/release/openvlsi \
  --project /path/to/project.ovpro \
  --ui-test-port 0
```

`--ui-test-port 0` asks the OS for a free port. The application prints:

```
OPENVLSI_UI_TEST_READY <port>
```

A fixed port also works: `--ui-test-port 9000`. The server always binds to
`127.0.0.1`. Set `OPENVLSI_UI_TEST_TOKEN` to require `?token=...` on connect.
The same port can be supplied through `OPENVLSI_UI_TEST_PORT`.

On Unix-like systems, `--ui-test-stdio` enables a listener-free transport over
the application's standard input and output. It prints
`OPENVLSI_UI_TEST_READY stdio`, then reads and writes one JSON object per line.
This is useful in sandboxes that disallow local socket listeners. Keep the
application's standard output reserved for protocol messages; diagnostics go
to standard error.

The server is only built when Qt6 WebSockets and Qt6 Test are available.
Linux CI installs `qt6-websockets-dev` and runs the smoke test headless. macOS
framework builds need the `QtWebSockets` and `QtTest` frameworks; MSYS2 builds
need `mingw-w64-ucrt-x86_64-qt6-websockets`.

## Python client

`ui_client.py` is a small synchronous client:

```python
from ui_client import UiClient, wait_for_server

port = wait_for_server(process)
client = UiClient(port)
client.command("click", target="text=Select")
print(client.ui("layout.state"))
client.command("quit")
```

Screenshot scripts can use the pipe transport by setting
`OPENVLSI_UI_TEST_TRANSPORT=stdio`; the default remains WebSocket.

Install the client dependency with `pip install -r tests/ui/requirements.txt`.

## Protocol

Every request is a JSON object:

```json
{"id": "1", "command": "find", "params": {"selector": "@accessible:Save"}}
```

Every response is:

```json
{"id": "1", "ok": true, "result": {...}}
```

Errors use `{"ok": false, "error": {"code": "...", "message": "..."}}`.

### Generic commands

| Command | Purpose |
|---|---|
| `ping` | Server name/version |
| `tree` | Widget tree (`depth`, `include_invisible`) |
| `find` | Matching widgets (`selector`, `limit`, `depth`) |
| `describe` | One widget (`target`, `depth`) |
| `click` / `double_click` / `right_click` | Mouse input (`target`, `x`, `y`, `button`, `modifiers`, `move_ms`) |
| `type` | Type text (`target`, `text`, `clear`) |
| `key` | Press a key (`target`, `key`, `modifiers`) |
| `wheel` | Send a wheel event (`target`, `x`, `y`, `delta`, `modifiers`) |
| `property` / `set_property` | Read/write a widget property |
| `wait` | Wait for `exists`, `visible`, `hidden`, `enabled`, `disabled`, `text`, `property` |
| `wait_idle` | Settle pending events |
| `screenshot` | `QWidget::grab()` to a path or base64 PNG |
| `pointer` | Move the recording overlay pointer (`target`, `x`, `y`, `visible`, `move_ms`) |
| `record.start` / `record.stop` / `record.status` | Record widget frames as PNGs for GIF assembly |
| `actions` / `trigger` | List or trigger `QAction`s |
| `ui` | Application-specific command (below) |
| `quit` | Close the application |

Selectors: `#objectName`, `.ClassName`, `@accessible:Name` (or the shorthand
`@Name`), `text=Value`, `window=Title`, `path=a/b/c`. The default selector is an
object name. All commands accept `include_invisible` and an optional `index`
for duplicate matches.

### Application commands

| `ui` command | Result |
|---|---|
| `project.info` | Project name/path and cell counts |
| `project.open` | Load a project (`path`) |
| `window.size` / `window.resize` | Read or set the main window size (`width`, `height`) |
| `window.dock` | Show or hide the Activity dock (`visible`, optional `height`) |
| `project.save` | Save the current project |
| `documents.list` / `documents.activate` | Inspect or switch top-level tabs |
| `layout.state` | Active cell counts, selection, tool, zoom/center, only-ports mode |
| `layout.select_shape` | Select a shape by id |
| `layout.click_at` | Click a layout coordinate (`x`, `y`) |
| `layout.lasso` | Run a lasso selection through layout-coordinate `points` |
| `layout.tool` | Switch tool (`select`, `lasso`, `move`, `rectangle`, `polygon`, `path`, `port`, `text`, ...) |
| `layout.fit` | Fit the canvas to its content |
| `layout.ports` | Top-level ports with geometry and connectivity |
| `layout.instances` | Placed instances |
| `layout.planned_devices` / `layout.planned_connections` | Planned objects and terminals |
| `layout.only_ports` | Toggle the only-ports layer mode (`enabled`) |
| `layout.open` | Open a layout or procedural layout by `name` |
| `layout.regenerate` | Regenerate the active procedural layout |
| `layout.compact_ports` | Replace port labels with spaces for clean screenshots |
| `properties.state` | Model details for the current selection |
| `schematic.state` | Active schematic counts and selected instances |
| `schematic.select_instance` / `schematic.clear_selection` | Change schematic selection |
| `schematic.click_at` | Click a schematic coordinate (`x`, `y`) |
| `schematic.frame` / `layout.frame` | Fit the whole scene, centered, with a small margin |
| `schematic.zoom` / `layout.zoom` | Set zoom and center (`zoom`, optional `x`, `y`) |
| `schematic.fit` | Fit the schematic to its content |
| `drc.state` / `simulation.state` | Active DRC/report and simulation view state |
| `simulation.wheel` / `simulation.reset_view` | Zoom the active graph (`delta`, optional `x`, `y`) or reset it |
| `simulation.cursor` / `simulation.clear_cursors` | Place/clear measurement cursors (`which`, optional `x`) |
| `agent.demo_transcript` | Fill the Agent tab with a deterministic demo transcript |
| `action.trigger` | Trigger an action by text or object name |

## Recorded GIFs

`record.start` captures a target widget at a configurable frame rate and writes
`frame-*.png` files under a temporary directory or an explicit `path`.
`record.stop` returns the frame list and timing metadata. The Python client can
assemble them with Pillow:

```python
client.start_recording(target="root", path="build/demo-frames", fps=10)
client.pointer(target="text=Select", x=20, y=10)
client.command("click", target="text=Select")
client.wait_idle(250)
recording = client.stop_recording()
client.save_gif(recording, "build/demo.gif", fps=10)
```

| `record.start` parameter | Default | Meaning |
| --- | --- | --- |
| `target` | `root` | Widget selector to capture, using the same syntax as `screenshot`. |
| `path` | temporary directory | Output directory for `frame-*.png`. |
| `fps` | `10` | Capture rate, clamped to 1–30. |
| `max_duration_ms` | `30000` | Safety limit; recording stops automatically but remains available to `record.stop`. |
| `overlay` | `true` | Draw the pointer arrow and click rings. |

Each click adds a short ring marker, and the last pointer position is drawn as
an arrow. Recorded clicks glide the pointer to the target over `move_ms`
(250 ms by default) before clicking; pass `move_ms=0` to jump immediately. Use
`pointer` to move the arrow without clicking. Set `overlay=False` to record
clean frames.

The server keeps the PNG frames; call `record.stop` before quitting. The
`record_gif(output, action)` client helper wraps start/stop and GIF assembly
around a callback. Pass `max_width` to downscale wide recordings before GIF
assembly.

## Tutorial screenshots

The User Guide tutorial images are captured through this server, so they stay
in sync with the real UI:

```sh
python3 tests/ui/docs_screenshots.py
```

The script builds temporary analog and digital tutorial projects, drives the
schematic, layout, simulation, HDL, synthesis, testbench, and physical-design
views into the documented states, captures the canvases at 2x scale and the
workspaces at 1x, and writes the images under `docs/_static/tutorials/`.

The README screenshot is regenerated from the same server:

```sh
python3 tests/ui/readme_screenshot.py
```

## Documentation videos

Short usage clips are generated from the same headless setup:

```sh
python3 tests/ui/docs_media.py
```

The script records the workspace tour, layout navigation, and schematic
navigation, then encodes them as 1280×800 H.264 MP4 files under
`docs/_static/tutorials/`. H.264 MP4 is used because it plays in every current
desktop and mobile browser without a fallback stack. It requires `ffmpeg` with
`libx264` on `PATH`.

## Website feature videos

The landing-page videos are generated from the same headless setup:

```sh
python3 tests/ui/site_media.py
```

By default the script writes the six feature MP4s and their JPG posters to
`~/repositories/openvlsi-website/static/rsc/features`. Each clip is recorded at
1280×720, encoded as 640×360 H.264 MP4, and paired with a poster frame. Pass
`--output` to choose another directory, `--projects-dir` to retain and reuse
generated projects, or `--only` to regenerate selected clips. The physical
design clip needs Yosys and OpenROAD; the simulation clips need ngspice and
Icarus Verilog.

## Smoke test

```sh
python3 tests/ui/smoke.py
```

The test creates a temporary project, starts the app offscreen, drives the
widgets and canvas, checks the project/canvas state, captures a screenshot,
records a short GIF with pointer/click overlays, and verifies a clean shutdown.
