# Automation

The CLI, Python API, MCP server, and agent tools are interfaces to the same
project model as the desktop application. Use them for batch runs, regression
scripts, CI, and agent workflows.

| Surface | Use it for | Start with |
| --- | --- | --- |
| **openvlsi-cli** | Headless commands and JSON output | {doc}`/user/automation/cli` |
| **openvlsipy** | Python project, layout, simulation, and verification API | {doc}`/user/automation/python` |
| **openvlsi-mcp** | Agent tools over the same operations | {doc}`/user/automation/mcp` |
| **Agent cookbook** | End-to-end recipes for agents | {doc}`/user/automation/agent-cookbook` |

## Tutorials

- {doc}`/user/automation/tutorials/headless` — create, simulate, and verify
  without the GUI.

## Common entry points

```sh
openvlsi-cli doctor ./project --probe
openvlsi-cli project-validate ./project
openvlsi-cli simulation-run ./project rc_tran
openvlsi-cli drc ./project rc_layout
```

See {doc}`/user/shared/packages` for installing PDKs and
{doc}`/user/reference/troubleshooting` for error codes.

```{toctree}
:maxdepth: 1
:hidden:

cli
python
mcp
agent-cookbook
```

```{toctree}
:maxdepth: 2
:hidden:

tutorials/index
```
