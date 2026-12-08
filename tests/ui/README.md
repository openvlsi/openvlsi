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
| `click` / `double_click` / `right_click` | Mouse input (`target`, `x`, `y`, `button`, `modifiers`) |
| `type` | Type text (`target`, `text`, `clear`) |
| `key` | Press a key (`target`, `key`, `modifiers`) |
| `property` / `set_property` | Read/write a widget property |
| `wait` | Wait for `exists`, `visible`, `hidden`, `enabled`, `disabled`, `text`, `property` |
| `wait_idle` | Settle pending events |
| `screenshot` | `QWidget::grab()` to a path or base64 PNG |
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
| `project.save` | Save the current project |
| `documents.list` / `documents.activate` | Inspect or switch top-level tabs |
| `layout.state` | Active cell counts, selection, tool, zoom/center, only-ports mode |
| `layout.select_shape` | Select a shape by id |
| `layout.click_at` | Click a layout coordinate (`x`, `y`) |
| `layout.tool` | Switch tool (`select`, `move`, `rectangle`, `polygon`, `path`, `port`, `text`, ...) |
| `layout.fit` | Fit the canvas to its content |
| `layout.ports` | Top-level ports with geometry and connectivity |
| `layout.instances` | Placed instances |
| `layout.planned_devices` / `layout.planned_connections` | Planned objects and terminals |
| `layout.only_ports` | Toggle the only-ports layer mode (`enabled`) |
| `properties.state` | Model details for the current selection |
| `schematic.state` | Active schematic counts and selected instances |
| `schematic.select_instance` / `schematic.clear_selection` | Change schematic selection |
| `schematic.click_at` | Click a schematic coordinate (`x`, `y`) |
| `schematic.frame` / `layout.frame` | Fit the whole scene, centered, with a small margin |
| `schematic.zoom` / `layout.zoom` | Set zoom and center (`zoom`, optional `x`, `y`) |
| `schematic.fit` | Fit the schematic to its content |
| `drc.state` / `simulation.state` | Active DRC/report and simulation view state |
| `action.trigger` | Trigger an action by text or object name |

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

## Smoke test

```sh
python3 tests/ui/smoke.py
```

The test creates a temporary project, starts the app offscreen, drives the
widgets and canvas, checks the project/canvas state, captures a screenshot and
verifies a clean shutdown.
