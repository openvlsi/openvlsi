# Experimental plugins

Plugins extend OpenVLSI through a directory containing `plugin.toml`. The current
plugin manager tracks manifests, lifecycle state, and permission declarations
in-process; it is experimental and does not yet load third-party code into a
separate worker process.

## Manifest

```toml
[plugin]
name = "example-plugin"
version = "1.0.0"
openvlsi_target = "0.1.0"

capabilities = ["schematic-tools"]

[permissions]
read_project = true
mutate_project = false
execute_process = false
read_filesystem = false
write_filesystem = false
```

`name`, `version`, and `openvlsi_target` are required. `capabilities` is an
optional list of feature names. Permission defaults are intentionally read-only:
`read_project` defaults to `true`; `mutate_project`, `execute_process`,
`read_filesystem`, and `write_filesystem` default to `false` and must be granted
explicitly.

Missing required manifest fields or malformed TOML fail with
`plugin.manifest`. Discovering the same plugin name twice fails with
`plugin.lifecycle`.

## Lifecycle

Plugins move through these states:

```text
discovered -> initialized -> enabled <-> disabled -> unloaded
                  |
                  +---> failed
```

- `initialize` checks `openvlsi_target` against the running OpenVLSI version; a
  mismatch moves the plugin to `failed` with a version error.
- `enable` is accepted from `initialized` or `disabled`.
- `disable` requires an enabled plugin.
- `unload` requires the plugin to be disabled first.
- A disabled plugin can be re-enabled without re-initializing it.

Invalid transitions fail with `plugin.lifecycle`; look up the plugin record to
inspect its state and error text.

## Permission policy

Plugins must call validated application operations rather than mutating
serialized project data directly. Project mutation, process execution, and
filesystem access are behind explicit permission scopes. A future worker
boundary can reuse the same manifest and permission contract without changing
project-domain operations.

Plugin manifests are policy metadata, not a security sandbox or signature. Only
enable plugins from sources you trust.
