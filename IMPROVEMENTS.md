# OpenVLSI Improvement Opportunities

**Focus:** user experience (UX), agent and automation workflows, data integrity, and developer experience (DevEx).

**Baseline:** merged `dev` at commit `f2205d8` (which merges `origin/main` `6c231b5` into `dev`) on 2026-12-23. File:line references refer to that committed `HEAD`; local line numbers may shift slightly as files evolve.

**Methodology:**
- Firsthand dogfooding by acting as an agent against locally built release binaries: MCP tools (both through an MCP client and over raw stdio JSON-RPC), `openvlsi-cli`, `openvlsi-pkg`, and the compiled `openvlsipy` module, including intentional error cases and concurrent-edit scenarios.
- Three parallel read-only source audits covering (a) agent/MCP/CLI/Python automation, (b) Qt GUI workflows, and (c) core reliability, concurrency, build, tests, and CI.
- Cross-checking against project contracts in `docs/project/vision.md`, `docs/project/roadmap.md`, `docs/developer/capabilities.md`, and existing tests. Findings below avoid reporting intentional design choices as bugs and call out patterns that already work.

**Priority and effort legend:**
- **P0 (Critical):** can lose, corrupt, or destroy user work; crashes or hangs a process; blocks core agent workflows; or silently reports a false engineering result (for example `success: true` without a GDS or validation "passing" on invalid data).
- **P1 (High):** major friction in daily user or agent workflows, broken parity between interfaces, or frequent false failures.
- **P2 (Medium):** polish, discoverability, or maintainability improvements that compound over time.
- **Effort:** `Low` (hours to ~1 day), `Med` (several days), `High` (multi-week or cross-cutting refactor).

---

**Contents:**
- [Already Working Well — Build on These Patterns](#already-working-well--build-on-these-patterns)
- [Top 20 Highest-Leverage Improvements](#top-20-highest-leverage-improvements)
- [1. Data Integrity, Execution Correctness & Recovery](#1-data-integrity-execution-correctness--recovery) (DS-01 … DS-13)
- [2. Agent & MCP Workflows](#2-agent--mcp-workflows) (AG-01 … AG-16)
- [3. CLI and Package Manager UX](#3-cli-and-package-manager-ux) (CLI-01 … CLI-07)
- [4. Desktop GUI and Onboarding UX](#4-desktop-gui-and-onboarding-ux) (GUI-01 … GUI-14)
- [5. Python API (`openvlsipy`) UX](#5-python-api-openvlsipy-ux) (PY-01 … PY-06)
- [6. Build, Testing, and CI Developer Experience](#6-build-testing-and-ci-developer-experience) (BLD-01 … BLD-07)
- [7. Architecture, Code Health, and UI Test Safety](#7-architecture-code-health-and-ui-test-safety) (ARCH-01 … ARCH-03)
- [8. Suggested Rollout Plan and Roadmap Alignment](#8-suggested-rollout-plan-and-roadmap-alignment)
- [9. Roadmap Alignment](#9-roadmap-alignment)

---

## Already Working Well — Build on These Patterns

Several parts of OpenVLSI already implement the right pattern; many fixes below simply extend them consistently rather than inventing new machinery:

- **Atomic per-sidecar writes with revision guards and file locks:** `ProjectSaveLock` / `ProjectReadLock` and `sourceRevision_` / `project.changed` optimistic concurrency already exist (`src/openvlsilib/core.cpp:1750-1805`, `2238-2246`).
- **Atomic batch schematic creation:** `schematic_add_circuit` rolls back cleanly when a batch fails (verified live: two valid components plus an invalid net left 0 instances and 0 nets, and nothing dirty on disk). Generalize this transaction boundary to multi-step agent plans.
- **Rich structured diagnostics where adopted:** `layout_validate_script` returns `{code, line, column, message, suggestion, severity}` plus a summary object, and `simulation_run` / `schematic_validate` already emit `hints` and `suggested_calls` in several paths.
- **Live API introspection for procedural layouts:** `layout_api` and `describeProceduralLayoutApi` give agents an on-demand machine-readable API manifest without dumping the whole manual into prompts.
- **GUI async pattern for implementation stages:** `ImplementationUiController` already runs stage commands with async `QProcess`, `busy()` overlap guards, and Jobs-tab cancellation (`src/openvlsi/implementation_ui.cpp:2784-2875`), and `QtMessageSink` safely posts log messages to the GUI thread with `Qt::QueuedConnection`.
- **Signal alias normalization already solved in Python:** `python/openvlsipy_sim.py` has `_normalize_signal` and `_AliasDict` (`n1` ↔ `v(n1)`) — a proven model for a shared C++ helper.
- **SPICE quantity parsing already exists in core:** `openvlsi::parseSpiceQuantity` (`src/openvlsilib/pdk.cpp:65`) parses SI/SPICE suffixes, ready to power GUI fields and CLI parsing.
- **Schema pattern for array-or-string parameters already exists:** `implementation_create` patches its JSON schema to `"type": ["array", "string"]` (`src/openvlsi-mcp/main.cpp:6116-6151`) — apply that same pattern to the remaining list parameters.
- **User-configurable keyboard shortcuts:** `ShortcutRegistry` with a settings dialog (`src/openvlsi/shortcuts.cpp:65-312`) and existing cross-probing (DRC/LVS double-click to object, schematic ↔ layout context links, Properties hyperlinks) are solid foundations.
- **Name-level documentation parity gate:** `tests/docs_parity_test.py` and `docs/developer/capabilities.md` already keep CLI/MCP/Python command *names* in sync in CI. Several recommendations below extend this from name parity to schema, example, and semantic parity.

---

## Top 20 Highest-Leverage Improvements

Ordered roughly by value-per-effort and risk reduction, not strict dependency order. Full details and citations are in the sections below.

| ID | Improvement | Area | Priority | Effort |
| --- | --- | --- | --- | --- |
| DS-03 | Prompt to Save / Discard / Cancel on New, Open, Close Project, Exit, and window close | GUI data safety | P0 | Low |
| DS-01 | Treat only `error`-severity diagnostics as fatal in load/save/execute (warnings are currently fatal) | Core / data safety | P0 | Low |
| DS-02 | Catch exceptions from GUI schematic deletion and route through shared dependency-aware deletion | GUI data safety | P0 | Low |
| DS-11 | Stop `runProcess` timeouts from also setting `cancelled` (and check `timedOut` first) | Core / processes | P0 | Low |
| DS-10 | Never wipe completed simulation results on timeout; stop blocking forever after cancel | Core / simulation | P0 | Med |
| AG-12 | Wrap `readResource` in exception handling and replace raw byte slicing of project JSON | MCP stability | P0 | Low-Med |
| AG-04 | Fix MCP `inputSchema` mismatches (11 array params, nullable `net`, integer IDs, required booleans) | MCP contracts | P1 | Low |
| CLI-01 | Exit `1` when `schematic-validate`, `project-validate`, or `layout-review` fail | CLI contracts | P1 | Low |
| AG-07 | Unify `is_error`, `ok`/`passed`, and error `code` semantics (especially `drc_run` and failed runs) | MCP / error model | P1 | Low-Med |
| AG-06 | Normalize `v(out)` ↔ `out` signal matching everywhere and accept case-insensitive names with candidate hints | Agent lookup | P1 | Low-Med |
| AG-05 | Accept both `cell` and `schematic` (and `layout`/`cell`) aliases or standardize target parameter names | MCP schemas | P1 | Low-Med |
| AG-01 | Attach `openvlsi-mcp` automatically to the in-GUI ACP agent session | Built-in agent UX | P0 | Med |
| CLI-04 | Fix `doctor` `--require`/`--strict` interaction and unknown-flag parsing; expose gates in MCP `openvlsi_doctor` | CLI / doctor | P1 | Low |
| GUI-09 | Fix `SimulationPlot` `Shift+click` resetting zoom instead of placing Cursor B, and marker trace selection | Waveform UX | P1 | Low |
| GUI-11 | Replace raw spinboxes/`.toDouble()` with one SI-aware quantity field backed by `parseSpiceQuantity` | GUI data entry | P1 | Med |
| PY-04 | Add `nb::arg` names, prose docstrings, and `.pyi` stubs to `openvlsipy` (keyword calls currently fail on `arg`) | Python UX | P1 | Low-Med |
| BLD-02 | Isolate build fingerprint macros from public compile flags and default `commit` from `git rev-parse` | Build speed / versioning | P1 | Low-Med |
| BLD-06 | Pass `OPENVLSI_BUILD_DIR` from `xmake test` and stop preferring stale `release` binaries / site-packages in tests | Test reliability | P1 | Low-Med |
| AG-09 / AG-10 | Add `simulation_list`/`simulation_info` to MCP and return real shape IDs/`planned_devices` from `layout_info` | MCP completeness | P1 | Low-Med |
| DS-04 | Make `recover` read-only salvage and move backups to non-ignored `.openvlsi/recovery/` with atomic `project_repair` | Recovery safety | P0 | Med |

---

## 1. Data Integrity, Execution Correctness & Recovery

These items protect user designs and ensure that reported states ("saved", "valid", "succeeded", "cancelled", "repaired") are true. Both human users and autonomous agents suffer when these invariants break, but agents are especially vulnerable because they trust tool status fields programmatically.

### DS-01 — Validation warnings are treated as fatal on load, save, and every `execute()` transaction
`P0` · **Effort:** Low · **Tags:** Core, MCP, Python, data integrity

**Evidence**
- `Project::validate()` emits `Severity::warning` diagnostics: `layout.schematic_link.stale` (`src/openvlsilib/core.cpp:271-272`), `layout.device_link.stale` (`:291-293`, `:301-303`), and `layout.device_link.duplicate` (`:313-316`, `:325-327`).
- Five core/UI call sites reject *any* non-empty `validate()` result without checking `severity`:
  - `projectFromJson` (`core.cpp:1656-1658`) — reached by `Project::load` (`:2752`), `Project::deserialize` (`:1671`), and even `recover=true`.
  - `Project::save` (`core.cpp:2233-2235`) and `Project::saveCellFile` (`core.cpp:2374-2376`).
  - `ProjectSession::execute` (`core.cpp:2828-2833`), which rolls back and rethrows on any warning.
  - GUI `mergeExternalProject` (`src/openvlsi/app_window.cpp:2677`, check inside it).
- `bindLayoutDevice` intentionally allows two layout devices to reference the same schematic instance (`src/openvlsilib/operations.cpp:2371-2377`), and `tests/lvs_tests.cpp:168-174` constructs that exact state to test `layout.device_link.duplicate` — but only by calling `bindLayoutDevice` directly on `Project`, bypassing `ProjectSession`. Via GUI promote/bind, CLI `layout-bind-device` (`src/openvlsi-cli/main.cpp:3370-3374`), and MCP `layout_bind_device` (`src/openvlsi-mcp/main.cpp:4616-4618`), it runs inside `session.execute` and is rolled back.
- `openvlsipy` bypasses `session.execute` (`src/openvlsipy/module.cpp:227`), so Python can create warning states in memory that `project.save()` then refuses to write. `removeSchematicCell` (`operations.cpp:3276-3280`) clears `layout.schematicCell` but leaves `instance`/`plannedDevice`/`port.schematicInstance` links on layouts (unlike `removeSchematicCascade`, `src/openvlsilib/agent_api.cpp:647-662`), generating `layout.device_link.stale` warnings and then failing `save()`.
- `hasErrors(const std::vector<Diagnostic>&)` already exists, but only as a private helper in `src/openvlsilib/implementation_openroad.cpp:48`. Meanwhile `project_validate` (MCP `src/openvlsi-mcp/main.cpp:2657`) and `project-validate` (CLI `src/openvlsi-cli/main.cpp:1655-1656`) set `valid` from `diagnostics.empty()`, while `schematic_validate` computes `ok` from `severity == error` (`main.cpp:3658`).

**Impact**
- Any project saved by an older build, by Python bindings, or by an interrupted state with a warning on disk **cannot be loaded at all** (even `project_open(recover=true)` fails).
- If a session ever holds two independent warnings (for example a stale link on layout A and a duplicate binding on layout B), fixing either one via `execute()` leaves the other warning, so `validate()` is still non-empty and the fix rolls back. The project becomes **uneditable and unsaveable** via MCP and GUI transactions, `project_undo` also fails to save, and `project_repair` (which only quarantines malformed JSON files) cannot rescue it.
- Promoting an ambiguous LVS match into a layout device binding fails through all normal interfaces despite being a state core explicitly models.

**Recommendation**
- Promote `hasErrors` into `core.hpp` and gate `projectFromJson`, `save`, `saveCellFile`, `ProjectSession::execute`, and GUI `mergeExternalProject` on `severity == error` only. Keep warnings in result `warnings` arrays and `diagnostics`.
- Standardize `project_validate` / `project-validate` on `{valid: <no error-severity diagnostics>, has_warnings: <bool>, diagnostics: [...]}`, matching `schematic_validate`.
- Make `removeSchematicCell` clear or rebind all `schematicInstance` fields on layouts (matching `removeSchematicCascade`), and add `doctest` regression tests proving (1) warning-only projects load, save, bind, delete, and undo cleanly, and (2) a project with two warnings can fix one and then the other.

---

### DS-02 — Deleting a schematic in the GUI can throw an uncaught exception through Qt and crash the application
`P0` · **Effort:** Low · **Tags:** GUI, crash, data safety

**Evidence**
- `DocumentWindow::removeSchematic` (`src/openvlsi/app_window.cpp:6683-6705` on `HEAD`) checks only simulations referencing the cell, then runs `project_->execute("remove schematic", ...)` erasing `schematicCells` directly — bypassing `planSchematicDeletion` / `removeSchematicCell` / `removeSchematicCascade` used by CLI/MCP, so hierarchical symbol dependencies and layout links are not handled or offered as cascade choices.
- `ProjectSession::execute` catches `...`, rolls back, and **rethrows** (`core.cpp:2826-2835`). `removeSchematic` has **no `try/catch`**, and `src/openvlsi/main.cpp:85` calls `return app.exec();` with no top-level exception handler.
- Similar GUI `project_->execute` calls elsewhere can surface `ProjectError` to modal popups, or pop modal dialogs from background watcher callbacks.

**Impact**
- Deleting a schematic that is instanced by a hierarchical symbol or linked to a layout can make `validate()` fail inside `execute`, throw `ProjectError` out of a Qt slot, call `std::terminate()`, and abort the entire GUI — losing all unsaved work across every open document — instead of showing the dependency dialog.

**Recommendation**
- Route GUI schematic deletion through the same `planSchematicDeletion` (with `dry_run`/dependency preview dialog offering cascade vs cancel) and `removeSchematicCell` / `removeSchematicCascade` operations used by MCP and CLI.
- Wrap slot-level `execute` calls in `try/catch (const openvlsi::ProjectError &)` reporting into Messages/status bar and a non-modal notification, and add a defensive top-level exception guard around `app.exec()` event delivery paths where exceptions are known to be possible. Never silently swallow — log and report with code.

---

### DS-03 — Unsaved work is silently discarded on New/Open/Close Project, Exit, and window close
`P0` · **Effort:** Low · **Tags:** GUI, data safety

**Evidence**
- `confirmDiscardCurrentProject` exists (`src/openvlsi/app_window.cpp:1417`) but is called **only** in the GDS/OASIS import path. `openProjectPath` (`app_window.cpp:2201`), `createProject` (`:2150`), and `closeProject` (`:3096`, bound to `Ctrl+W`) reset or replace `project_` without checking dirty state.
- There is **no `closeEvent` override** anywhere in `src/openvlsi`. File → Exit calls `close()`, and closing the window with `Alt+F4` or the title-bar X lets `app.exec()` return on last-window-closed. `aboutToQuit` only saves report text; open dirty schematics, layouts, icon-editor edits, and simulation/report edits are dropped without a prompt.
- In `src/openvlsi/main.cpp:57-61`, startup `setProjectPath` catches `ProjectError` and only shows `"Unable to load project"`, discarding the specific error message.

**Impact**
- A user wiring a schematic for 20 minutes who presses `Ctrl+O` to inspect another project, `Ctrl+W`, or `Alt+F4` loses all edits instantly with zero prompt.

**Recommendation**
- Override `DocumentWindow::closeEvent` to call `confirmDiscardCurrentProject`, and call it at the top of `openProjectPath`, `createProject` (before any overwrite), and `closeProject`.
- Make the dialog explicitly offer **Save All / Discard / Cancel** (not just Yes/No) and check `project_->dirty()`, `reportDirty_`, icon-editor dirtiness, and open text/procedural editor buffers (flushing debounce timers first).
- Show the real `ProjectError::what()` text when startup project load fails. Add UI smoke coverage for dirty-close-cancel and dirty-open-discard paths.

---

### DS-04 — `recover=true` and `project_repair` can delete user files and artwork, fail on the errors that recommend them, and leave inventory inconsistent
`P0` · **Effort:** Med · **Tags:** Core, recovery, data safety

**Evidence** (all in `src/openvlsilib/core.cpp` unless noted)
- **Self-defeating hint:** `recoveryHint()` (`"Open with recovery=true or run 'openvlsi-cli project-repair'"`, `:1807-1809`) is appended to `project.ovpro` JSON/format/schema errors (`:2525-2534`) and inventory structure/path errors (`:2553-2565`), yet those branches throw **without checking `options.recover`**. `project-repair` (`src/openvlsi-cli/main.cpp:1784-1795`) simply calls `Project::load(recover=true)` and fails identically.
- **Quarantine granularity:** the per-file `try/catch` (`:2618-2628`) wraps only `readJsonFile` and `format`/`schema_version` checks (`:2670-2722`). Object deserialization (`.at()` missing keys, wrong field types, duplicate IDs in `insertUnique` at `:1170-1173`) and cross-object `validate()` run later inside `projectFromJson(full)` at `:2752`, **outside** any per-file quarantine. A valid-JSON `.ovsch` missing `"name"` or containing two shapes with `"id": 1` cannot be recovered.
- **Failed quarantine still reported and then deleted:** `quarantine` (`:2571-2595`) is `void`; on failure (both rename and copy fallback fail) it still executes `report->quarantinedFiles.push_back(target.string())` with a nonexistent target path and leaves the source file in `sch/`/`lay/`. `project_repair` then calls `session.save`, whose `pruneDirectory` (`core.cpp:1984-1994`, deleting at `:1992`) **deletes the un-quarantined file**.
- **Artwork loss and git-ignored backups:** quarantined `.ovsch` files are moved into git-ignored `build/recovery/` (`:2575-2583`), breaking their relative `"artwork/<file>.svg"` reference (`:1942`, `:1971`), and `session.save` prunes `sch/artwork/*.svg` using `referencedArtwork` of surviving cells only (`:2362`, `:2288`) — **deleting SVG files referenced by quarantined schematics**. `project.ovpro` is never backed up before overwrite.
- **Lock and partial-persistence bugs:** `Project::load` holds only shared `ProjectReadLock` (`LOCK_SH`, `:2520`) while `recover=true` renames/deletes files. MCP `project_open(recover=true)` and `--recover` startup (`src/openvlsi-mcp/main.cpp:2574-2587`, `:2017-2022`) move sidecars **without saving the repaired `project.ovpro`** (unlike `project_reload(recover=true)` at `:2629-2631`), leaving `project.ovpro` inventory pointing at moved files so subsequent strict opens fail with `project.inventory.missing`.
- **Crash-window false positives:** `save` writes sidecars before `project.ovpro` (`core.cpp:2352-2357`). After a crash between those steps, valid new sidecars trigger `project.inventory.extra` (`:2607-2611`) and get quarantined away instead of adopted.

**Impact**
- Following OpenVLSI's own error message (`project-repair`) on a corrupt `.ovpro` fails with the same error. Copying a backup `.ovsch` into `sch/` for safekeeping or recovering from a crash between sidecar and manifest writes can cause files and shared SVG artwork to be moved into git-ignored folders or pruned outright.

**Recommendation**
- Separate **non-mutating salvage** from **repair persistence**: `Project::load` should never move or delete files. Deserialize each sidecar independently inside its own try/catch (field types, required keys, internal duplicate IDs) into `(path, id, document, per-file diagnostics)`, plus cross-document duplicate-ID handling that rejects only the colliding sidecar.
- Implement `project_repair` (and `project_open(recover=true, persist=true)` explicitly) under exclusive `ProjectSaveLock` with a dry-run plan first. Before any write, write a complete timestamped backup under `<root>/.openvlsi/recovery/<timestamp>/` (not `build/`, not git-ignored) containing `project.ovpro.orig`, copies of rejected sidecars, **their referenced SVG artwork**, and a `manifest.json` explaining each exclusion. Only after backup verification, atomically write sidecar changes and `project.ovpro`.
- Distinguish **extra but valid sidecars** (offer to adopt non-colliding ones from an interrupted save) from **corrupt sidecars**.
- Until `.ovpro` corruption itself has a salvage path (e.g., rebuilding inventory from valid sidecars), stop attaching `recoveryHint()` to unrecoverable errors — or implement sidecar inventory reconstruction in `project_repair` (strongly preferred and quite feasible given the inventory maps paths to IDs).

---

### DS-05 — GUI external-change handling drops non-cell agent edits, keeps stale revisions and undo baselines, and dead-ends saving with `project.changed`
`P0` · **Effort:** Med · **Tags:** Human-agent co-editing, GUI, concurrency

**Evidence** (in `src/openvlsi/app_window.cpp` on `HEAD` unless noted)
- **Watcher gaps:** the watcher registers only `sch/*.ovsch`, `lay/*.ovlay`, `sim/*.ovsim`, and `project.ovpro` (`:2619-2623`). It omits `impl/*.ovimpl`, `sch/artwork/*.svg` (both hashed by core `projectRevision` at `src/openvlsilib/core.cpp:1719-1722`), and `scripts/*.py`. Editing an implementation run in GUI or an SVG artwork via CLI/MCP does not trigger reload, yet changes the revision hash and later blocks `save`.
- **Merge drops non-cell state:** `mergeExternalProject` (`app_window.cpp:2677`) starts from `merged = project_->project()` and merges only `schematicCells`, `layoutCells`, and `proceduralLayouts`. External changes to `simulations` (even though `sim/*.ovsim` is watched), `implementationRuns`, `layers`, `packageDependencies`, `trustedPackages`, `reports`, `grid`, `units`, and `name` are never copied from disk.
- **Stale `sourceRevision_` and diverged undo:** it applies the result via direct assignment `project_->project() = std::move(merged)` (`:2914`), never calling `adoptSourceRevisionFrom` (used in `core.cpp` for session transitions). The merged project keeps the old `sourceRevision_`, then clears `projectDiskChangePending_` and shows `"Project files refreshed from disk"`. Because it bypasses `ProjectSession` history APIs, `historyStates_` still holds pre-merge snapshots — pressing Undo reverts externally merged cells in memory.
- **Next save fails into a dead-end modal:** the next `Ctrl+S` (or pre-run auto-save, which calls `project_->save` directly without `prepareProjectSave`) compares stale `sourceRevision_` against disk and throws `project.changed` (`core.cpp:2239-2246`). GUI catches it and shows a modal critical error telling the user to reload the project; reload with local changes discards them, and `project.changed` is never handled with a merge option.
- **Clean auto-reload side effects:** when GUI is not dirty, auto-reload calls `setProject`, which can pop modal missing-package dialogs (`installMissingPackages` at `app_window.cpp:2092`) from a background debounce timer and resets undo histories on every agent save.
- **Per-file save guarded by whole project:** `Project::saveCellFile` checks whole-tree `projectRevision` (`core.cpp:2382-2388`), so an external change to `sim/*.ovsim` blocks saving an unchanged-on-disk schematic cell via `saveCurrentFile` (`app_window.cpp:2429`) with a critical popup.

**Impact (concrete human + agent scenario)**
User is editing layout placement in the GUI while asking an MCP agent to adjust a simulation, add a PDK layer setup, or tune a run's floorplan pins. GUI briefly says "Project files refreshed from disk", but the simulation and layer changes are missing from GUI memory; next `Ctrl+S` raises a critical `project.changed` dialog telling them to reload (which discards their layout work). Conversely, `project_undo` in GUI can resurrect pre-merge cells over the agent's edits.

**Recommendation**
- Do 3-way merges per **section and sidecar** (baseline vs local vs disk for `simulations`, `implementationRuns`, `layers`, `packageDependencies`, and scalar settings, using the same per-object baseline-signature approach already used for cells). On clean adopt, call `adoptSourceRevisionFrom(disk)` and rebase `ProjectSession` history baselines so Undo undoes local user edits, never replaying stale pre-merge snapshots over external edits.
- Watch `impl/`, `sch/artwork/`, and `scripts/` as well. Never show modal dialogs from background watcher debounces — coalesce external updates silently when clean and post a non-blocking status/notification.
- Catch `project.changed` explicitly in save paths and present a modeless/actionable choice: **Merge external changes and save** (run 3-way merge against fresh disk and retry), **Overwrite anyway** (explicit force with backup saved first), or **Cancel save**. Never instruct blind reload as the only remedy.
- Guard `saveCellFile` with per-sidecar revision hashes stored in the `.ovpro` inventory so saving cell A only conflicts if cell A (or shared metadata it touches) changed externally.

---

### DS-06 — Save/lock edge cases disable the revision guard on new projects or proceed unlocked
`P1` · **Effort:** Med · **Tags:** Core, persistence, concurrency

**Evidence**
- **New GUI projects lose their saved revision token:** `createProject` saves a local `project` object (populating its `sourceRevision_`), discards it, and creates a fresh `makeNewProject(name)` with an **empty `sourceRevision_`** (`src/openvlsi/app_window.cpp:2150` body) before calling `setProject`. `Project::save` only enforces the revision check `if (!sourceRevision_.empty() ...)` (`src/openvlsilib/core.cpp:2239`). Until the first GUI save, GUI auto-save (`setBeforeRun` saving directly) can overwrite external changes or `pruneDirectory` sidecars (such as `.ovsim` files just created by an agent).
- **Lock failures are silent:** `ProjectLock` proceeds without a lock if `open` fails, `flock` fails (non-EINTR), or `LockFileEx` fails (return value ignored) (`core.cpp:1753-1770`), and stores the lock file inside disposable `build/` (`:1755`) — deleting or recreating `build/` breaks inode-based locking semantics while another process holds the old inode.
- **Non-atomic fallback and temp collisions:** `writeTextFileAtomically` uses a fixed `path + ".tmp"` (`:1859-1860`) and on rename failure falls back to `remove(path)` then `rename` (`:1871-1874` — a non-atomic gap on Windows, with no `fsync` of file or directory). Multi-sidecar saves write files sequentially before `project.ovpro`; an ENOSPC or permission error on sidecar N leaves a torn mix of new sidecars and an old inventory.

**Recommendation**
- Pass the saved `project` object to `setProject` in `createProject` (as MCP `project_create` already does). Enforce `sourceRevision_` checks whenever the project has been saved.
- Move lock files to `<root>/.openvlsi-save.lock` and **throw `ProjectError("project.lock", ...)` when lock acquisition fails** rather than writing unlocked.
- Write unique temp files in the target directory (`.tmp.<pid>.<counter>`), flush + `fsync` files and parent directory, rename sidecars first and `.ovpro` as the commit point, and on failure clean up temps and report precisely which sidecars were or were not updated.

---

### DS-07 — Simulation scripts (`scripts/*.py`) are outside revision checks and undo, so GUI autosave silently overwrites agent edits
`P1` · **Effort:** Med · **Tags:** Human-agent co-editing, scripts, concurrency

**Evidence**
- `ProjectReport` stores only `{id, name, path}` in JSON (`include/openvlsilib/core.hpp:654-660`); script text lives in `scripts/*.py` (`src/openvlsilib/simulation_report.cpp:256-267`).
- `projectRevision` (`core.cpp:1705-1723`), GUI `projectWatcher_` (`app_window.cpp:2619-2623`), and MCP `projectStateStamp` (`src/openvlsi-mcp/main.cpp:1966-1990`) all ignore `scripts/`.
- GUI autosaves the open report script via a **600 ms timer** on `textChanged` (`app_window.cpp:10363-10364` `reportSaveTimer_`), on script switch, and on quit, writing with `QSaveFile` and **never checking whether the `.py` file changed on disk since it was loaded**.
- MCP `simulation_script_write` writes the `.py` file directly via `writeProjectReportSource` (`main.cpp:3328-3334`) — outside `session.execute`, with no expected-hash precondition and no undo snapshot.

**Impact**
User has a script open in the GUI (maybe just clicked a different line or typed a comment) and an agent updates it via `simulation_script_write`. MCP returns success; within 600 ms (or on focus change/quit) the GUI writes its stale buffer back over the file. The agent's edit vanishes without a conflict warning, and neither undo nor `projectRevision` has a copy.

**Recommendation**
- Include `scripts/*.py` in the project change fingerprint and GUI watcher (or watch `scripts/` specifically for script editor conflicts).
- Give GUI report buffers a `lastLoadedHash` and check disk before overwriting: if disk changed and local buffer is clean, reload; if both changed, present a 3-way conflict prompt instead of overwriting.
- Add a shared core `saveProjectReportSource(path, source, expectedHash)` using `ProjectSaveLock` + hash precondition, used by both MCP `simulation_script_write` (supporting `expected_hash` or `force`) and GUI saves, with undoable script text snapshots.

---

### DS-08 — MCP session state can be left dirty after failures, purge/undo resurrect deleted files, and long-run conflicts discard results
`P0` · **Effort:** Med · **Tags:** MCP, transactions, undo, consistency

**Evidence** (in `src/openvlsi-mcp/main.cpp` unless noted)
- **Dirty leak on exception after `execute`:** `OpenVLSIMcpServer::call` runs `callInternal` (`:2323`) *before* its auto-save block (`:2324-2328`). Any tool that commits `session.execute` (setting `dirty_ = true`) and then throws (during filesystem cleanup or result serialization) unwinds `call()` immediately; `callTool` catches and returns `is_error: true`. The in-memory session stays **dirty and mutated**, and a later unrelated successful call silently auto-saves **both** the failed mutation and the new one.
- **Poisoned dirty session on save failure:** the save catch only handles `openvlsi::ProjectError` (`:2329-2341`) and its rollback `Project::load` catch ignores `std::exception` (`:2337-2339`), which can leave the session dirty — and `call()` checks `session_->dirty()` after `callInternal` for **read-only tools too**, so subsequent read calls keep trying to save and failing. Also, if `Project::save` failed mid-way after writing earlier sidecars (`core.cpp:2355-2357`), those sidecars are already on disk, yet the error says `"Mutation could not be saved and was discarded"`.
- **Non-transactional side effects and dangling undo:**
  - `simulation_script_delete(purge=true)` erases metadata inside `session.execute` (`:3368`) and deletes the `.py` file afterward (`:3370-3373`); if deletion fails it throws after commit, leaving the dirty in-memory metadata deletion that a later call saves. If deletion succeeds, `project_undo` restores the `simulation_scripts` metadata entry pointing to a permanently deleted `.py` file. Same pattern for `implementation_delete(purge=true)` deleting `build/impl/<run>` (`:5251-5258`).
  - `simulation_script_write` never goes through `session.execute` (`:3333`), so it is not undoable.
- **`implementation_run` bypasses `session.execute` and loses status on conflicts:** it mutates `run.config.timeoutSeconds` directly via `session.project()` (`:5073`, `:5083-5084`) and calls `session.markDirty()` (`:5103`) without pushing a history entry (if `executeImplementationRun` throws, `run` is mutated with `dirty_ == false`). During the run, `options.changed` swallows `project.changed` exceptions (`:5094-5099`); on final save failure `call()` replaces the session with disk state (`:2335`), **discarding all run stage/metric updates** even though `build/impl/` artifacts were produced.
- **Weak external-change fingerprint and silent undo loss:** `projectStateStamp` (`:1966-1990`) takes `max(last_write_time)` over `.ovpro` and recursive `sch`, `lay`, `sim` — omitting `impl/*.ovimpl` and `scripts/`, and using max mtime misses edits to older files. Any detected change calls `session_->replaceProject(...)` (`:2314-2321`), which resets `historyStates_` to a single entry (`core.cpp:2770-2772`) and wipes undo/redo. `project_undo` then returns just `{"changed": false}` (`main.cpp:2658-2661`) with no explanation. `readResource` (`:6265-6321`) never runs the freshness check at all, so resources serve stale data.

**Recommendation**
- Wrap `callInternal` in an **RAII transaction guard**: capture pre-call undo/dirty state (or reload from last-saved snapshot) and roll back in memory if `callInternal` throws or returns an `is_error`/domain-failure result after partial mutation. Only auto-save after the whole handler succeeds cleanly. Catch `std::exception` (not just `ProjectError`) in the save handler and guarantee the session is never left dirty on failure.
- Track non-undoable per-invocation overrides (such as `timeout_seconds`) in `ImplementationExecutionOptions` rather than mutating `run.config`. Store run-stage progress/status separately from **design undo history** (running a job should not create design Undo entries), and on `project.changed` during a run, reload config from disk and reconcile only stage status/artifact fields rather than discarding them.
- Make `project_undo` / `project_redo` return `{changed, history_position, dirty, undone_label, reason?}` (`reason: "history_reset_by_external_reload"` when history was cleared), and include an optional `expected_history_position` guard.
- Replace `projectStateStamp` with core's `projectRevision` (export it from `core.hpp` instead of keeping it file-private in `core.cpp`) extended to cover `scripts/` via a file-list + size + mtime/hash map, use the same freshness check in `readResource` (reloading when clean and attaching `reloaded_from_disk: true`), and avoid wiping undo on external reload when local design state can be rebased.
- For destructive `purge`, move targets to a project trash/quarantine folder instead of `remove_all` so undo can genuinely restore them (or mark `purge_undoable: false` and refuse metadata-only undo resurrection with a clear error). Never leave the in-memory session different from disk after a thrown exception.

---

### DS-09 — `schematic_add_net` allows duplicate and cross-net pin conflicts, making SPICE differ from `schematic_info`
`P0` · **Effort:** Low-Med · **Tags:** Schematic model, agent safety

**Evidence**
- `addNet` (`src/openvlsilib/operations.cpp:1124-1144`) checks `pins.size() < 2` **before** deduplicating (so `pins: ["R1.1", "R1.1"]` passes and creates a one-pin net) and never checks whether any pin already belongs to another net. It simply appends a new `Net`.
- `Project::validate()` only verifies that referenced pins exist (`src/openvlsilib/core.cpp:231-239`) — it does not flag duplicate pins within a net or one pin assigned to multiple nets.
- The SPICE netlist generator fills `pinToNode[pinId] = node` in a loop over `cell.nets`, overwriting earlier entries (`operations.cpp:2589-2597`, `:2870-2878`). A pin listed on both `vdd` and `n1` in `schematic_info` is connected **only to the higher-ID net in simulation**.
- Incremental wiring with `schematic_add_net` to create a T-junction or extend a net therefore silently steals pins instead of merging nets (or failing with guidance). (Compounded by missing net-edit tools — see AG-08.)

**Impact**
An agent builds a schematic incrementally with `schematic_add_net`, later wires one already-connected pin to another net, and gets a circuit that simulates differently from the net connectivity `schematic_info` reports — leading to wrong circuit conclusions and hours of debugging.

**Recommendation**
- In `addNet`, deduplicate `pins` before checking `>= 2`, and check overlaps against `cell.nets`. Default to throwing `ProjectError("schematic.net.pin_conflict", ...)` naming the conflicting net(s) and pins; support an explicit `merge: true` (or `net=<existing id/name>`) option that merges nets or appends pins atomically inside one `execute`.
- Add `Project::validate()` error diagnostics (`schematic.net.duplicate_pin`, `schematic.net.multi_assign`) so malformed pin assignments can never be silently netlisted.

---

### DS-10 — Simulation timeouts wipe valid completed results, never interrupt ngspice or `vvp`, and use a 6× shorter GUI timeout
`P0` · **Effort:** Med · **Tags:** Simulation, timeouts, cancellation

**Evidence** (in `src/openvlsilib/simulation.cpp` unless noted)
- **Results destroyed after completion:** `runAdapterWithTimeout` (`:1366-1382`) starts `std::async`, calls `future.wait_for(timeout)` (even when `timeout <= 0`, contradicting its own no-wall-timeout branch at `:1362`), then on timeout calls `token->cancel()` and **blocks on `future.get()`** (`:1374`). If the worker finishes with `succeeded` — even while producing valid data — lines `:1375-1380` overwrite it to `timed_out` and **`clear()` all `traces`, `scalars`, and `measurements`**.
- **GUI uses 10 s and a throwaway runner on the UI thread:** `runSimulation` calls `openvlsi::SimulationRunner().run(...)` synchronously on a temporary runner with timeout `10s` (or `120s` mixed) (`src/openvlsi/app_window.cpp:11942`). CLI, MCP, and Python default to 60 s (`src/openvlsi-cli/main.cpp:4539-4540`, `src/openvlsi-mcp/main.cpp:2762`, `src/openvlsipy/module.cpp:1374-1376`), and the temporary runner's `cancel()` (`simulation.cpp:1424-1428`) can never be called.
- **ngspice never interrupts mid-run:** `collectStatus` always returns `0` (`simulation.cpp:109-113`) and `token.cancelled()` is checked only *before* the blocking `ngSpice_Command` call (`:949` vs `:956`). A long `tran` runs to completion after timeout/cancel, blocking `future.get()` (and the frozen GUI) indefinitely. A global `ngspiceMutex` (`:38`, `:730`) serializes all simulations, so later simulations also time out behind the stuck one and get their results wiped.
- **Icarus ignores cancel until exit:** `runProcess` calls for compile and `vvp` pass no `ProcessCancellation` (`:1261`, `:1286`); `token.cancelled()` is checked only after processes exit (`:1262`, `:1287`), compile timeout is forced to at least 30 s (`:1260`), and `MixedSignalSimulator` inherits this (`mixed_sim.cpp:538-545`). `runAsync` overwrites `activeToken_` so `cancel()` only cancels the latest run (`:1414-1416`).
- **Windows locale mutation is global:** `ScopedNumericLocale` uses global `std::setlocale(LC_NUMERIC, "C")` on `_WIN32` (`:48-51`, restore `:59-61`), changing formatting for all threads despite its comment otherwise.

**Impact**
A Sky130/GF180 transient that legitimately takes 12 seconds in the GUI freezes the window for 12 s, finishes ngspice cleanly, and then **deletes all waveforms and reports "simulation timed out"**. If ngspice genuinely hangs, the GUI freezes forever and future runs queue behind it.

**Recommendation**
- Make GUI simulations use a persistent runner/job on a worker thread with `ProcessCancellation`/cancel tokens, Jobs-tab Cancel, and a configurable default timeout matching CLI/MCP (60 s+). Remove the 10 s GUI-only default.
- Fix `runAdapterWithTimeout`: when `timeout <= 0`, `future.get()` directly; never overwrite or clear results that finished — if a result finishes after the soft deadline, either return the data with `late_completion: true` / `deadline_exceeded` metadata or keep a strict hard-timeout mode that kills a real worker process. Never block on `future.get()` after reporting a timeout.
- Unify simulation `CancellationToken` and `process.hpp` `ProcessCancellation` (one shared atomic cancellation source) and pass it into every `runProcess` call in Icarus and mixed-signal backends.
- Run `libngspice` inside a **dedicated worker process** (instead of in-process global mutex + blocking C API calls) so timeouts/cancellation cleanly terminate the process group, free the queue immediately, and isolate segfaults/OSDI crashes from the GUI and MCP server.
- On Windows use `_configthreadlocale(_ENABLE_PER_THREAD_LOCALE)` or locale-specific `_strtod_l`/`_sprintf_l` rather than global `setlocale`.

---

### DS-11 — `runProcess` labels its own timeout `cancelled`, hangs on pipe-holding grandchildren, and risks post-`fork` deadlock
`P0` · **Effort:** Low-Med · **Tags:** Processes, timeouts, POSIX

**Evidence** (in `src/openvlsilib/process.cpp` unless noted)
- **Timeout also sets `cancelled`:** on POSIX timeout, `runProcess` sets `result.timedOut = true` and sends `SIGTERM` (`:539-545`). When the child exits from that signal, `:592-593` sets `if (!result.cancelled && (signal == SIGTERM || signal == SIGINT)) result.cancelled = true` **without checking `!result.timedOut`**, even though the comment says this branch is for externally signalled processes.
- **Callers check `cancelled` first:**
  - `src/openvlsilib/implementation_openroad.cpp:1109-1124` checks `processResult.cancelled` before `!processResult.succeeded()`, marking the stage and whole run `cancelled` with `"Implementation run cancelled during ..."` instead of `failed`/timeout and skipping `stageFailureMessage`.
  - `src/openvlsilib/drc.cpp:673-680` checks `result.process.cancelled` (`:677`) before `result.process.timedOut` (`:679`), reporting `"DRC was cancelled"` on timeout.
- **Pipe loop ignores direct child exit:** `while (!eof)` (`process.cpp:516-552`) exits only on pipe EOF and never calls `waitpid(..., WNOHANG)` inside the loop (`waitpid` only starts at `:556`). If the direct child exits quickly leaving a background grandchild holding stdout open, `runProcess` blocks until `timeoutSeconds` — which defaults to `0` (no timeout, `include/openvlsilib/process.hpp:34-35`, `process.cpp:509-510`) — **forever**. Children that call `setsid()` escape `kill(-pid, ...)`.
- **Async-signal-unsafe child setup:** between `fork()` (`:439`) and `execvp` (`:477`), the child runs `setenv` (`:466`), `std::vector<char*>` heap allocation (`:472-475`), and C++ string operations inside a multithreaded host (MCP server threads, GUI threads) — a classic malloc/env lock deadlock risk if another thread held a lock at `fork()`.

**Impact**
Agents setting `timeout_seconds` get told the user "cancelled" the run (and MCP `cancelled: true`), causing pointless retries or false blame. Tools that spawn helper daemons can hang an MCP call indefinitely after the main tool already exited.

**Recommendation**
- Guard `:592` with `!result.timedOut` (and only treat external signals as cancellation when no timeout fired), and check `timedOut` before `cancelled` in `implementation_openroad.cpp` and `drc.cpp`.
- In the POSIX loop, poll both pipe readability and `waitpid(pid, ..., WNOHANG)`; once the direct child is reaped, drain buffered output with a short bounded grace (e.g., 200 ms), close the pipe, and return. Use `prctl(PR_SET_PDEATHSIG, SIGKILL)` in the child (or a small subreaper / cgroup on Linux) so grandchildren cannot outlive a dead helper.
- Replace manual `fork` + `setenv` + C++ vectors with `posix_spawn` / `posix_spawnp` using `posix_spawn_file_actions_t` and a precomputed `envp` built **before** spawn.

---

### DS-12 — Cancellation and process-tree cleanup leak running tools in mapping, GUI teardown, git, and report runs
`P1` · **Effort:** Med · **Tags:** Processes, cancellation, orphan processes

**Evidence**
- **Uncancellable windows in RTL-to-GDS:** `mapImplementationRun` runs Yosys with `nullptr` cancellation and no `onStarted` pid callback (`src/openvlsilib/implementation_openroad.cpp:769`, `:809`) and can run up to `config.timeoutSeconds` (default 3600 s). During `executeImplementationRun`, floorplan auto-runs mapping before the floorplan `run.pid` is written after the previous stage's `run.pid` was removed — `cancelImplementationRun` relies solely on `run.pid` and fails with `"No implementation process is recorded"` (`:1207`, `:1214`). `exportImplementationGds` (KLayout) likewise passes no cancellation to `runProcess` (`src/openvlsilib/implementation.cpp:2060`).
- **`cancelImplementationRun` PID safety and escalation:** it is POSIX-only (`"Cancelling a running implementation is not supported"` on Windows, `implementation_openroad.cpp` after `:1207`) even though `runProcess` uses a Windows Job Object; verifies identity via `/proc/<pid>/cmdline` substring match — absent on macOS (verification skipped) and unsafe against stale PID reuse after a crash; sends only `SIGTERM` with no `SIGKILL` escalation yet MCP `implementation_cancel` immediately returns `{"cancelled": true}` (`src/openvlsi-mcp/main.cpp:5153-5158`).
- **GUI kills the wrapper with SIGKILL:** GUI runs `openvlsi-cli implementation-run` under `QProcess` (`src/openvlsi/implementation_ui.cpp:2800-2872`). Teardown calls `cancel()` then immediately deletes the controller (`src/openvlsi/app_window.cpp` destructor) and `~ImplementationUiController` calls `process->kill()` + `waitForFinished(1000)` (`implementation_ui.cpp:2026-2033`). `QProcess::kill()` sends SIGKILL to `openvlsi-cli`, bypassing its SIGINT/SIGTERM graceful cancellation and orphaning inner Yosys/OpenROAD process groups.
- **Windows Job assignment race:** `CreateProcessW` is called without `CREATE_SUSPENDED` (`process.cpp:299-301`) and assigned to the Job Object afterward (`:313-320`), letting fast-spawning grandchildren escape the Job.
- **Git and report scripts:** `PackageManager` `git clone`/`pull`/`submodule` calls never set `timeoutSeconds` or cancellation (`src/openvlsilib/packages.cpp:495-505`, `:540-550`, `:697-707`, `:723-732`). GUI `runSelectedReport` runs `QProcess` synchronously on the UI thread with `waitForFinished(30000)` and kills only the Python PID (`app_window.cpp:10583` region). MCP `runProjectReport` also passes no cancellation and misassigns `result.stdoutText = process.logTail` (merged stdout+stderr) and `result.stderrText = process.error` (exit/timeout status text, not stderr) (`src/openvlsilib/simulation_report.cpp:356-374`).
- **Temp directories leak on exceptions:** Icarus (`simulation.cpp:1178-1192`) and procedural runner temp dirs (`src/openvlsilib/procedural_layout.cpp:170-187` area) use manual cleanup calls skipped if parsing throws; stems use `random_device` without exclusive-create retry.

**Recommendation**
- Introduce an in-process **ProcessRegistry** (or OS job handles on Windows / `pidfd` on Linux) recording live child PID + start-time identity from `onStarted` for every spawned helper — including `mapImplementationRun` and KLayout — so cancellation always targets verified live process groups and never stale PIDs.
- Implement cancellation uniformly via a shared cancellation flag (so all `runProcess` users honor it and escalate from `SIGTERM` to `SIGKILL` on process group after a grace period) and make `implementation_cancel` report whether the process has actually exited. On Windows implement `cancelImplementationRun` via Job Object termination.
- In GUI teardown, run `cancel()` with a bounded graceful timeout before destroying `QProcess`, start `QProcess` children in their own process group (`QProcess::setChildProcessModifier` on POSIX) or suspended Job assignment on Windows, and kill the group rather than only the wrapper. Use `CREATE_SUSPENDED` on Windows `runProcess` before `AssignProcessToJobObject`.
- Put bounded timeouts (e.g., 60–120 s), `GIT_TERMINAL_PROMPT=0`, and `GIT_SSH_COMMAND="ssh -o BatchMode=yes -o ConnectTimeout=10"` on all git `ProcessOptions`. Capture stdout and stderr separately in `runProcess` (or rename report fields to `outputText`/`statusText` honestly), and wrap temporary directories in an RAII guard that removes them on scope exit.

---

### DS-13 — Silent-success fallbacks report `succeeded` / `success: true` for wrong or missing deliverables
`P1` · **Effort:** Med · **Tags:** Result truthfulness, simulation, DRC, OpenROAD

**Evidence**
- **Icarus missing probes returns ALL traces:** `filterVcdTraces` (`src/openvlsilib/simulation.cpp:400-433`) returns the full `data.traces` list when none of `wanted` matched, adding only a text warning (`:426-429`). The caller's `if (result.traces.empty())` error (`:1335`) becomes dead code and sets `JobState::succeeded` (`:1342`).
- **ngspice silently drops missing vectors:** `fetchComplexVector`/`fetchRealVector` failures do a bare `continue` with nothing appended to `result.warnings` (`simulation.cpp:1091-1092`, `:1101-1102`); if at least one vector exists it reports `JobState::succeeded` (`:1127`). This is the exact opposite failure behavior from Icarus.
- **Mixed-signal non-convergence is `succeeded`:** `MixedSignalSimulator` warns about non-convergence (`src/openvlsilib/mixed_sim.cpp:653-655`) and still sets `JobState::succeeded` (`:704`).
- **RTL-to-GDS `success: true` with no GDS:** `executeImplementationRun` states in a comment that a final RTL-to-GDS run is only useful when the routed DEF is streamed to a real GDS (`src/openvlsilib/implementation_openroad.cpp:1164` comment), yet when `exportImplementationGds` fails (for example KLayout missing), it pushes a warning diagnostic, marks the final stage `succeeded`, sets `run.status = succeeded`, **clears `run.lastError`**, and sets `result.success = true` (`implementation_openroad.cpp:1165-1198` region on `HEAD`). MCP `implementation_run` returns `"success": true`.
- **DRC severity guessed from prose:** when `<severity>` is missing in KLayout `.lyrdb`, parser guesses severity by searching rule text for `"recommended"`, `"advisory"`, or `"warning"` (`src/openvlsilib/drc.cpp:758`, `:764-769`) — phrases like `"warning-free"` can misclassify severity without surfacing a parser warning.

**Impact**
- An agent probes `clk` on a VCD where the signal is `tb.dut.clk` (or misspelled): Icarus reports `state: "succeeded"` and returns unrelated traces, which the agent plots or measures believing it is `clk`. Meanwhile the same typo in ngspice silently disappears from results.
- An agent runs `implementation_run` through `final` on a host without KLayout and gets `success: true`, then tells the user a GDS was produced when none exists. Non-converged mixed-signal results get treated as valid waveforms.

**Recommendation**
- Never substitute unrequested traces on a probe miss. Adopt one explicit probe policy across all simulators: requested signals that are missing are always returned structurally in `SimulationResult.missing_signals` (and in CLI/MCP `missing_signals`), and surface either `state: "failed"` for explicit probes (or an explicit `succeeded_partial` state with `missing_signals` and `partial: true` — never bare `succeeded` without flagging missing data). Fix `filterVcdTraces` and ngspice to use the identical helper.
- Treat mixed-signal non-convergence as non-clean (`state: "failed"` with reason, or `converged: false` + `partial: true` field that agents and MCP surface explicitly) rather than unqualified `succeeded`.
- Make GDS output a gate for `final` completion: for runs targeting `final`, if GDS streaming fails, set `run.lastError`, final status diagnostic, and `result.success = false` (or introduce an explicit `completed_without_gds` status that is clearly distinct from `succeeded` and mapped to `success: false` for full RTL-to-GDS runs). Never clear `lastError` on a run that failed a deliverable step.
- Add `Diagnostic` severity `info` support consistently (core `Diagnostic` currently only models `error`/`warning` while verification emits `info`) and warn when `.lyrdb` severity is inferred rather than explicit.
---

## 2. Agent & MCP Workflows

OpenVLSI's vision puts agents on the same core model as the GUI, and `AGENTS.md` explicitly directs agents to MCP tools and OpenVLSI help. The findings below come from actually driving the tools that way: several documented happy-path flows fail on the first or second call when a schema-validating MCP client or `isError` gate is involved.

### AG-01 — The built-in ACP agent in the GUI is launched with zero OpenVLSI MCP tools
`P0` · **Effort:** Med · **Tags:** In-GUI agent, ACP, MCP

**Evidence**
- `createAcpSession` sets `params["mcpServers"] = nlohmann::json::array();` unconditionally (`src/openvlsi/app_widgets.cpp:272`), and the session load/resume path also passes an empty array (`:1767`). Other new-session paths funnel into `createAcpSession`.
- The `mcpServers_` table in the Agent panel is populated once in the constructor with static `"None"` and `"—"` items (`app_widgets.cpp:426-445`) and is never updated. No code in `src/openvlsi/` references `openvlsi-mcp`.
- The GUI launches the ACP agent with `cwd` set to the project root (`app_widgets.cpp:1553`), where project `AGENTS.md` (`src/openvlsilib/core.cpp:2028-2082`) forbids hand-editing project sidecars and instructs the agent to call MCP tools (`project_summary`, `schematic_create`, `simulation_run`, ...).
- `ActivityPanel::setProjectPath` (`app_widgets.cpp:1042`) changes the stored path without re-binding an already-running ACP session's working directory or MCP `--project` argument.

**Impact**
A user opens the built-in Agent tab in OpenVLSI, selects their ACP agent (for example `opencode`), and asks it to build or simulate a circuit. The agent has **none** of OpenVLSI's 118 MCP tools unless the user manually configured `openvlsi-mcp` in an external global config file. `AGENTS.md` simultaneously tells it to call MCP tools and not to edit project files — leaving it confused, falling back to shell commands against `openvlsi-cli` (which may not even be on the GUI's `PATH`), or trying to edit files it is forbidden to touch. Meanwhile the side panel shows a hardcoded `"None"` MCP table that gives no hint of this.

**Recommendation**
- In `createAcpSession` (and the `session/load` payload), resolve `openvlsi-mcp` next to the running GUI binary (`std::filesystem` sibling of `QCoreApplication::applicationFilePath()`, falling back to `PATH`) and pass an ACP stdio MCP server entry: `{"name": "openvlsi", "command": <abs path>, "args": ["--project", <projectRoot>], "env": []}` (plus a second entry or per-session `--project` when project changes require restart).
- Populate `mcpServers_` with real configured server entries and live session status (connected / failed with error text, tool count reported after initialization).
- On `setProjectPath`, if an ACP session is open for a different project root, either start a fresh session bound to the new project or show a clear banner explaining that the current agent session is still attached to the previous project, with a one-click "Switch agent to this project" action.

---

### AG-02 — Agent permission prompts hide what is being approved, and prompts carry no live design context
`P1` · **Effort:** Med · **Tags:** In-GUI agent, permissions, context

**Evidence**
- `ActivityPanel::handleAgentPermission` (`src/openvlsi/app_widgets.cpp:2545-2611`) reads only `toolCall.title` and `options` — ignoring `toolCall.rawInput` (shell command, file path, MCP arguments), `toolCall.kind`, `toolCall.locations`, and the already-cached `session.toolCalls` (`AgentToolUpdate` with `command`, `kind`, and `invocations` `{name, arguments}` in `src/openvlsi/agent_transcript.hpp` and `app_widgets.cpp:1087-1146`).
- It pops a **modal `QMessageBox`** saying `"The agent requests permission:\n\n< title >"` with agent-supplied buttons while a pool thread blocks in `future.wait_for` (`:2576-2610`). Pending permission waits are not tied to session disconnect/cancellation.
- `sendPrompt` sends only `{"type": "text", "text": userText}` (`app_widgets.cpp:2068-2071`). `ActivityPanel` receives `projectPath_` only — never the active schematic/layout cell or selected objects — even though `DocumentWindow` already computes this exact state for `project.info`, `layout.state`, and `schematic.state` (`app_window.cpp:1766`, `:1817`, `:1928` on `HEAD`).

**Impact**
- Once MCP tools are connected (AG-01), users approving actions see `"Edit file"` or `"Run command"` without the command, diff, or MCP arguments — training users to click "Allow always" blindly, which defeats approval safety.
- Users say "make this filter higher Q" or "widen these two transistors", and the agent has no idea which cell or which selected instances the user means, so it burns turns asking or edits the wrong cell.

**Recommendation**
- Render permission requests **inline in the transcript tool card** (`AgentTranscriptView::updateToolCall`) instead of modal popups, merging `toolCall` `rawInput`/`locations` with cached `AgentToolUpdate` fields to show exact commands, target file paths/diffs, and MCP tool names + argument JSON (collapsed beyond a readable limit with expand button). Cancel outstanding permission futures if the ACP session closes, disconnects, or is cancelled.
- Add an OpenVLSI permission policy layer in front of ACP permission forwarding: auto-approve allowlisted read-only OpenVLSI MCP tools (paired with `readOnlyHint` annotations, see AG-14) and offer "Auto-approve OpenVLSI edits in this session" / "Auto-approve read-only tools" toggles in the Agent panel header, plus an auditable permission log.
- Add `ActivityPanel::setProjectContext(...)` (fed by factoring out the non-UI logic behind `project.info`/`schematic.state`/`layout.state` in `app_window.cpp` so production and UI-test paths share it): project name, active schematic/layout cell names + IDs, selected instance/shape IDs + names, and viewport center. Attach a small structured context block (or ACP resource block) at prompt send time, refreshed per turn rather than only at session creation.

---

### AG-03 — Long MCP tools block the single-threaded server for hours, ignore client cancellation, and can run with no timeout
`P0` · **Effort:** Med-High · **Tags:** MCP server, async jobs, cancellation

**Evidence**
- The bundled `mcp_server::run()` loop handles each JSON-RPC line **synchronously on one thread** (`third_party/agentsdk-cpp/src/agentsdk/mcp/mcp_server.cpp:155-174`, `tools/call` at `:335-363`). While a tool runs, the server cannot answer `ping`, `tools/list`, other tool calls, or `implementation_cancel`.
- Client cancellation notifications are explicitly discarded: `handle_notification_msg` has `(void)params;` and comment `"Progress and cancellation notifications from the client are accepted and ignored"` (`mcp_server.cpp:604-627`). Stdin EOF from a crashed/timed-out client is also not noticed until the running tool returns.
- `implementation_run` calls `openvlsi::executeImplementationRun` synchronously (`src/openvlsi-mcp/main.cpp:5101-5102`) with default per-stage `timeoutSeconds = 3600` (`include/openvlsilib/core.hpp:471`) across 6 default stages (`main.cpp:5086-5087`) — up to **~6 hours** of blocking — and **never sets `options.cancellation`** (`:5085-5100`). Unlike CLI `implementation-run` (which wires `ProcessCancellation` and SIGINT/SIGTERM at `src/openvlsi-cli/main.cpp:3739-3754`), an MCP caller has no way to stop it. `implementation_cancel` (`main.cpp:5153-5159`) is documented and exposed as a tool, but **cannot be dispatched on the same MCP connection while `implementation_run` is blocking** — only a separate OS process running `openvlsi-cli implementation-cancel` can interrupt it.
- `simulation_experiment` passes `{}` (no progress callback) to `runSimulationExperiment` (`main.cpp:2905-2906`) even though `Experiment::run` computes progress (`src/openvlsilib/simulation.cpp:1545-1553`) and `agentsdk::mcp::mcp_server::notify_progress` exists. Its timeout is per point (default 60 s), so corners × sweeps × hundreds of Monte Carlo samples block the server for hours.
- `drc_run` defaults `timeout_seconds` to `0` (`main.cpp:5270`), and `runProcess` treats `timeoutSeconds <= 0` as **no timeout** (`src/openvlsilib/process.cpp:329-330`, `:509-510`). A hung KLayout/gdscheck run hangs the entire MCP server permanently. `simulation_run` (`main.cpp:2750+`) and `layout_regenerate` (`:4225+`) are likewise synchronous per call.
- Combined with stale-binary drift (see AG-15 and BLD-02), agents also receive no MCP progress notifications despite `ProgressToken` support in MCP clients.

**Impact**
An agent starts `implementation_run`, notices a bad clock constraint 20 seconds later, and calls `implementation_cancel` or the MCP client cancels the request: nothing happens. The run continues for up to an hour per stage; if the client disconnects, OpenROAD keeps running in the background. A `drc_run` against a bad deck can wedge the MCP server until someone kills the process.

**Recommendation**
- Run long subprocess-backed tools (`implementation_run`, `simulation_run`, `simulation_experiment`, `drc_run`, `layout_regenerate`, `lvs_run`, `pex_run`, `pdk_build`) on **worker threads via an asynchronous job manager**, returning a job/run handle immediately (or a progress-streaming call while still pumping incoming MCP messages on the I/O loop). Serialize access to `ProjectSession` with a mutex so concurrent reads/mutations never race on `project_`.
- Wire `notifications/cancelled` (by request ID / `_meta.progressToken`) and tool-level `cancel_job`/`implementation_cancel` calls into per-job `openvlsi::ProcessCancellation` objects stored in a thread-safe map keyed by run/job ID — pass `options.cancellation` into every `executeImplementationRun` call, matching CLI's signal handling.
- Emit `notifications/progress` (`notify_progress`) for stage transitions, simulation point `k/N`, and layout regeneration stages. Support `notifications/progress` cancellation and stop child process groups when stdin reaches EOF (client process died).
- Give `drc_run` a finite default timeout (e.g., 300 s, overridable explicitly) and make `simulation_experiment` accept an overall `max_total_time_ms` budget in addition to per-point timeout.

---

### AG-04 — MCP `inputSchema` definitions contradict what the handlers and docs accept
`P1` · **Effort:** Low · **Tags:** MCP schemas, JSON Schema, contracts

**Evidence** (all in `src/openvlsi-mcp/main.cpp` unless noted)

The bundled server does **not** validate `inputSchema` server-side (`third_party/agentsdk-cpp/src/agentsdk/mcp/mcp_server.cpp:344-358` passes parsed arguments straight to the handler). Schemas are contracts used by **clients** — so schema-validating clients (such as OpenCode's MCP client) reject arguments the C++ handler would happily accept, while OpenVLSI's own smoke tests (which invoke handlers or pass strings) never catch it.

Concrete mismatches verified live and in source:

| Tool parameter(s) | Schema type / requirement | What handler & docs actually do |
| --- | --- | --- |
| `signals` on `simulation_create` (`:5433`), `simulation_update` (`:5462`), `simulation_trace` (`:5504`), `simulation_waveform` (`:5580`); `y_signals` on `simulation_graph_create` (`:5533`) and `simulation_graph_update` (`:5556`) | `"type": "string"` | `parseSignalListValue` (`:1645-1661`) explicitly accepts **string or array of strings**. `simulation_trace` description itself says `"Optional comma-separated or array of signal names"`, and `docs/user/automation/agent-cookbook.md:49,259` passes `signals=["v(out)"]`. Live client call with `signals: ["v(out)"]` is rejected by schema validation (`Expected string`). |
| `instances` on `schematic_wrap` (`:5657`); `shapes` on `layout_duplicate`/`layout_array`/`layout_arrange` (`:5972,5979,5988`) | `"type": "string"` | Handlers parse via `parseSignalListValue` (`:1523`), accepting arrays of strings. For `shapes`/`instances` of object IDs, array branch also rejects non-string entries (`entry.is_string()` at `:1650`), so `[12, 14]` fails too. |
| `trusted` on `project_set_package_trust` (`:5355`) | Listed in `"required"` (`.with_boolean_param(..., true)` passes `required=true`) | Handler defaults `optionalBoolean(arguments, "trusted", true)` (`:2645`). Only 1 of 118 tools requires a boolean, by mistake. |
| `net` on `layout_assign_port_net` (`:5955`) and `layout_update_port` (`:5934`) | `"type": "string"` | Handlers check `is_null()` to clear net assignment (`:4549`, `:4503`). Schema-validating clients reject `null`. Passing `"none"` (CLI convention `net\|none`) looks for a net literally named `"none"`. |
| `net` on `layout_add_port` (`:5917` schema, `:4445` handler) | Description says `"Optional layout net name or id"`, schema `"type": "string"` | Handler uses `optionalString` which throws `"Argument must be a string: net"` on an integer ID. |
| `cell` / `source_cell` on `schematic_add_symbol` (`:5709,5711`), `schematic_add_net` (`:5731`), `schematic_add_instance` (`:5747`), `layout_add_*` (`:5890` etc.) | `"type": "string"` | `lookupByIdOrName` (`:236-248`) accepts integer IDs too — schemas should be `["string", "integer"]` (the codebase already does this via raw schema patch for `io_horizontal_layers`/`cts_buffers` at `:6116-6151`). |
| `artwork` in `symbolJson` (`:424`) vs `schematic_add_symbol` (`:5710`) | `symbolJson` returns `"artwork": bool` | `schematic_add_symbol` expects `artwork` to be an SVG string — an agent cannot read a symbol from `schematic_info` and recreate it with `schematic_add_symbol` without type confusion. |
| `text` field across schematic tools | `schematic_info`, `schematic_list`, `project_summary` return `"text": cell.textSchematic` which is a **`bool`** (`include/openvlsilib/core.hpp:134`) alongside `"source"` (`main.cpp:771-773,3525`); CLI repeats this (`src/openvlsi-cli/main.cpp:814,1015`) | `schematic_create*` and `schematic_set_text` return `"text": <source string>` (`main.cpp:3448,3457,3478,3490,3513`). Calling `result["text"]` changes from `bool` to `string` depending on which tool you just called. |

**Impact**
Agents following the official agent cookbook (`signals=["v(out)"]`) get immediate validation failures from their MCP client. Agents using natural JSON types (integer IDs, `null` to clear, string arrays) hit random rejections. Round-tripping a symbol or schematic JSON through read → edit tools breaks on field types (`text` bool vs string, `artwork` bool vs SVG string).

**Recommendation**
- Add a single `normalizeToolSchemas()` pass at the end of `listTools()` (or a proper `with_string_or_array_param` builder helper in agentsdk/OpenVLSI) that:
  - Sets `{"type": ["string", "array"], "items": {"type": "string"}}` for all `parseSignalListValue` parameters, and for ID lists (`shapes`, `instances`) sets `"items": {"type": ["string", "integer"]}` while making `parseSignalListValue` (or a dedicated `idListValue`) accept and stringify integer array elements.
  - Fixes `project_set_package_trust` `trusted` to `required = false`.
  - Sets nullable `net` schemas to `{"type": ["string", "integer", "null"]}` and makes handlers treat both `null` and `"none"` as clear, and accept integer net IDs on `layout_add_port` via a shared `optionalIdOrString` reader.
  - Sets `"type": ["string", "integer"]` on every parameter passed to `lookupByIdOrName`.
- Standardize JSON shapes across read and create tools: use `"kind": "drawn" | "text" | "systemverilog"` (or `is_text: bool` + `is_systemverilog: bool`) for the type flag and reserve `"source"` (or `"text"` — pick one and document it) consistently for source text everywhere, in both MCP and CLI serializers. Return `has_artwork: bool` from `symbolJson` and support `include_artwork: true` returning `artwork_svg` (string) so round-trips are lossless without bloating default `schematic_info` responses.
- Add CI tests that run arguments extracted from `tools/list` descriptions/examples through a real JSON Schema validator against the published `inputSchema` (see AG-16).

---

### AG-05 — Target object parameter names are split between `cell`, `schematic`, `layout`, and `name` across sibling tools
`P1` · **Effort:** Low-Med · **Tags:** MCP schemas, ergonomics

**Evidence**
Every `*_create` tool uses `name` for the new cell's name, and the reference parameter for an existing cell changes name across sibling tools in the same domain (verified by scanning all `tool_builder` schemas in `src/openvlsi-mcp/main.cpp`):

| Domain | Tools taking `schematic` | Tools taking `cell` |
| --- | --- | --- |
| `schematic_*` | `schematic_info`, `schematic_validate`, `schematic_delete`, `schematic_netlist`, `schematic_hdl_ports`, `schematic_validate_hierarchy`, `schematic_wrap` | `schematic_add_component`, `schematic_add_circuit`, `schematic_add_instance`, `schematic_add_pin`, `schematic_add_net`, `schematic_set_parameter`, `schematic_set_cell_parameter`, `schematic_remove_cell_parameter`, `schematic_add_hdl_instance`, `schematic_add_spice_instance` |

Similarly for layout tools:
- `layout_regenerate`, `layout_review`, `layout_get_script`, `layout_set_script`, `layout_set_parameter`, `layout_delete` take **`layout`**.
- `layout_info`, `layout_add_layer`, `layout_add_rectangle`, `layout_add_polygon`, `layout_add_text`, `layout_add_port`, `layout_update_port`, `layout_remove_port`, `layout_list_ports`, `layout_add_net`, `layout_assign_port_net`, `layout_duplicate`, `layout_array`, `layout_arrange`, `layout_bind_device`, `layout_unbind_device`, `layout_device_links`, `layout_connectivity`, `layout_export_gds` take **`cell`**.

Even adjacent steps in one cookbook flow switch names: `schematic_create(name="rc")` → `schematic_add_circuit(cell="rc")` → `schematic_validate(schematic="rc")` → `schematic_info(schematic="rc")`. In live dogfooding, calling `schematic_info(cell="...")` after `schematic_add_circuit(cell="...")` immediately failed at the MCP client boundary with `schematic: Missing key` (`Expected input: { schematic: string; ... }`).

**Impact**
LLMs strongly generalize parameter names from the immediately preceding tool call. Having `cell=` in creation/edit tools and `schematic=`/`layout=` in info/regenerate tools guarantees frequent avoidable schema rejections and retry loops — wasting turns and tokens on the most common operations.

**Recommendation**
- Accept **both** target parameter aliases in every schematic (`cell` and `schematic`) and layout (`layout` and `cell`) tool:
  - In the schema, stop marking only one spelling as strictly required (or emit an `anyOf: [{required: ["schematic"]}, {required: ["cell"]}]` where supported, or simply make both optional in JSON Schema and validate in a shared resolver that throws a clear error `"Pass 'schematic' (alias 'cell')"` naming both). Note: keeping one strictly required in JSON Schema defeats alias support because clients reject before calling the handler.
  - Implement shared helpers `resolveSchematicTarget(arguments)` and `resolveLayoutTarget(arguments)` that read primary then alias and error if both are present and disagree.
- Document one canonical name (`schematic` and `layout`, or `cell` consistently) in descriptions while documenting the accepted alias in the same sentence (e.g., `"Target schematic cell name or id (alias: 'cell')"`). Mirror the aliases in CLI named flags (`--schematic`/`--cell`) where applicable.

---

### AG-06 — Object and signal lookups are inconsistent on case and `v(...)`, drop partial matches silently, and lack candidates on miss
`P1` · **Effort:** Low-Med · **Tags:** Lookup ergonomics, signals, errors

**Evidence**
- **Object lookup is case-sensitive and digit-shadowed:** `lookupByIdOrName` (`src/openvlsi-mcp/main.cpp:236-267`) compares `entry.name == name` case-sensitively (`:261`) even though `Project::validate` enforces case-insensitive name uniqueness (`src/openvlsilib/core.cpp:163-170`, `:211-213`). An all-digit string is treated as an ID *before* checking names (`:251-259`), shadowing a cell literally named `"123"`. On a miss it throws `ToolError("Unknown " + kind + ": " + name)` (`:264`) with **no available candidates, close-match suggestions, or list-tool `suggested_calls`** (contrast `pdk_info`, which lists all available PDKs on an unknown PDK at `:2384-2385`).
- **`v(out)` fails in `simulation_trace` and `simulation_measure`, but works in `simulation_waveform`:**
  - `simulation_trace` matches `traceName == candidate || traceName.ends_with("." + candidate)` on raw lowercase strings (`main.cpp:2953-2956`). Live verified: stored trace `"out"` returns data for `signals="out"` but `signals="v(out)"` fails with `No stored trace matched... Available signals: ["out"]`, while `simulation_waveform(signals="v(out)")` succeeds for the same run. This violates `docs/user/analog/simulation.md` which states trace names accept a bare node or `v(node)`, and contradicts `simulation-add`/`AGENTS.md` telling users to specify capture probes as `v(out)`.
  - Non-metric `simulation_measure` compares `trace.name != selected` — case-sensitive and no `v()` unwrapping (`main.cpp:3045`); metric `simulation_measure` calls `findTrace` in `src/openvlsilib/measure.cpp:19-27` which only lowercases without unwrapping `v(...)`. Asking `simulation_measure(metric="gain", signal="out", input="in")` fails on traces stored as `v(out)`.
  - `python/openvlsipy_sim.py:26-31` and `:406-433` already implement `_normalize_signal` / `_AliasDict` (`n1` ↔ `v(n1)`) — this behavior just never reached the C++ MCP paths.
- **Silent partial drops and inconsistent trace outputs:**
  - `simulation_trace` only errors when `selected.empty()` (`main.cpp:2962`); if 2 of 5 requested signals match, it returns those 2 with **no `unmatched_signals` field** (`:3004-3012`), leaving the agent unaware 3 probes were dropped.
  - Return shapes differ: `simulation_trace` returns `{time: [...], signals: [{name, values: [...]}]}`, while `simulation_waveform` returns `{series: [{x: [...], y: [...]}]}`.
  - `max_points` means different things: `simulation_trace` with `max_points=5` returned 5 points (`returned_points: 5`), while `simulation_waveform` with `max_points=5` returned 6 points (`points: 6`, intervals vs samples).

**Recommendation**
- Put `normalizeSignalName` / `signalNamesMatch` (case-insensitive, trimming whitespace, unwrapping outer `v(...)`/`i(...)` symmetrically on stored names and query names) and `resolveObjectByIdOrName` (priority: exact string name → exact ID → case-insensitive name) in `openvlsilib` core, and use them in `lookupByIdOrName`, `measure.cpp` `findTrace`, MCP `simulation_trace`, MCP `simulation_measure`, and CLI trace/measure commands. Add an explicit ambiguity error listing matching candidate trace names if unwrapping maps to two different traces.
- Standardize "not found" errors across all lookups to include structured fields: `code: "not_found"` (or `schematic.not_found` etc.), `requested`, `available` (up to ~50 `{id, name}` pairs), and `suggestions` (close matches via case-fold prefix/Levenshtein) plus a `suggested_calls` entry to the appropriate list/info tool.
- Always return `requested_signals` and `unmatched_signals` from `simulation_trace` (and `simulation_measure`), never silently dropping missing probes. Align waveform sampling outputs around one shape (keep legacy fields for compatibility if desired, or standardize on `series: [{name, signal_type, x, y}]` with shared `time` for `simulation_trace`) and make `max_points` strictly bound the number of returned samples in both.

---

### AG-07 — `is_error`, `ok`/`passed`, and error `code` semantics are inconsistent across MCP tools
`P1` · **Effort:** Low-Med · **Tags:** MCP errors, `isError`, conventions

**Evidence** (in `src/openvlsi-mcp/main.cpp` unless noted)
- **Missing `code` on most errors:** `callTool` (`:6235-6245`) returns `ProjectError` as `{"error": error.what(), "code": error.code()}`, but `ToolError` and `std::exception` as `{"error": "<msg>"}` with **no `code`**. Most parameter validation in MCP throws `ToolError`. Worse, `implementation_update` validates with structured `Diagnostic{code, message}` and then throws `ToolError(diagnostic.message)` (`:4977-4978`), explicitly **dropping `diagnostic.code`** (`implementation.pin`, `implementation.macro`) that `docs/user/automation/mcp.md` promises agents will receive (`mcp.md:483` area).
- **Operational failures return `is_error: false`** (returning JSON normally instead of an error result or error flag):
  - `simulation_run` when `state` is `failed`/`timed_out` (`:2787-2861` — has good `hints`/`suggested_calls`, but no error indication).
  - `simulation_script_run` when `ok` is false (`:3349-3357`).
  - `implementation_run` when `success` is false (`:5110-5117`) and `implementation_map` (`:5050-5053`).
  - `layout_create_procedural` when generation fails (`generated: false`, `:4205-4220`) — **and it auto-saves the failing script to disk** because `session.execute` dirtied the session and `call()` saves it. Contrast `layout_regenerate` on the same failure, which throws `ToolError` (`:4230-4233`) with `is_error: true` and rolls back via `session.execute`! Two tools running the same generator behave oppositely on failure.
  - Blocked deletions (`schematic_delete` `{deleted: false, blocked: true}` `:3413-3421`, `layout_delete` `:4149-4156`) return `is_error: false`, whereas CLI `schematic-remove` exits `1` on `plan.blocked()` (`src/openvlsi-cli/main.cpp:2405`).
- **DRC cleanliness and failure reporting are misleading:**
  - When the DRC engine runs cleanly and **finds violations**, `result.ok` is `true` (`src/openvlsilib/drc.cpp:717-726` sets `ok = true` whenever a report is produced) and MCP returns top-level `"ok": true` (`main.cpp:5280`) — while omitting the `counts` summary CLI `drc` returns (`src/openvlsi-cli/main.cpp:1746-1752`). An agent checking `if result["ok"]` concludes the layout is DRC-clean when it has violations.
  - When the DRC engine itself fails or times out, MCP builds a rich response containing `log`/`report`/`gds` paths, `process_exit_code`, `process_timed_out`, and partial violations (`:5279-5294`), and then **throws it all away** by throwing `ToolError` with just the error string (`:5295-5296`) — discarding the exact log path and partial diagnostics needed to fix a broken deck.
- **Unlabeled side effects:** `lvs_run` and `drc_run` are read-only verification, while `pex_run` (`:4909-4939`) wraps `runPex` in `session.execute` and **creates or updates and saves a `<layout> PEX` text schematic** in the project. Their descriptions (`:6067-6068` vs `:6073-6094`) do not highlight this mutation difference.
- **Minor `is_error` / help shape leaks:** `openvlsi_help` with an unknown topic returns `{"error": "Unknown help topic...", "topics": [...]}` with `is_error: false` (`:1003`), and injects session fields `"project_open"` and `"project_path"` into help payloads (`:2365-2368`). For default topic, the response body is keyed `"help"` while `"topic"` says `"overview"`.

**Impact**
Agents and MCP clients that trust `isError` (the standard MCP signal for tool execution failure) treat failed simulations, failed place-and-route runs, failed scripts, and failed layouts as successes. Agents checking `drc_run.ok` ship layouts with DRC violations or lose DRC logs when the deck crashes. Callers cannot branch on error codes because they are dropped.

**Recommendation**
Document and enforce one result contract across MCP and CLI:

1. **Completed inspection / verification queries** (`schematic_validate`, `project_validate`, `layout_review`, `lvs_run`, `drc_run`, `simulation_measure`) return `is_error: false` and always include:
   - `ok` (or `passed`/`matched` consistently — pick `ok` as clean/satisfied, plus domain alias `passed`/`matched` if desired) computed from **cleanliness**: `drc_run` → `ok = (violation_count == 0)`; `lvs_run` → `ok` reflects match cleanliness; include `counts` everywhere.
   - Full `report`/`log`/`gds` paths and partial results. If the external engine itself fails or times out, return `ok: false` plus `engine_error`/`error`, `timed_out`, `process_exit_code`, and `log` paths (do **not** throw away the payload; if `is_error: true` is also set for engine crashes, keep the full structured object in the text/structured content).
2. **Execution failures** (`simulation_run` non-`succeeded`, `implementation_run` `success == false`, `simulation_script_run` non-zero exit, `layout_regenerate` and `layout_create_procedural` generation failure, blocked destructive deletes) return `is_error: true` **with the complete structured JSON payload preserved** (`error`, `code`, `state`/`status`, `log` path/tail, `hints`, `suggested_calls`, and `blocked` details). Make `layout_create_procedural` roll back failed script writes just like `layout_regenerate` (validate/generate first inside `execute` and throw on `!run.ok`, or stage script then commit only on success).
3. **Error model hygiene:** give `ToolError` an optional `code` field (and a constructor from `Diagnostic` preserving `diagnostic.code`); map `nlohmann::json::exception` and `std::invalid_argument` to `code: "invalid_arguments"`; include `code` in every error payload (`{"error": message, "code": code, ...optional diagnostics/suggested_calls}`). Extend `Diagnostic` (`core.hpp`) with optional `remedy`/`suggestion`, `field`/`stage`, and `info` severity so callers can programmatically act on diagnostics rather than parsing English strings.
4. **Explicit side-effect labels:** start `lvs_run` and `drc_run` descriptions with `"Read-only: ..."`, `pex_run` with `"Writes/updates schematic '<layout> PEX' in the project: ..."`, and make `project_undo`/`project_redo` descriptions state that changes are auto-saved to disk. For `openvlsi_help`, return `{topic, found: false, topics: [...]}` without a top-level `"error"` key (or `is_error: true`), keep session state out of help payloads, and key the overview topic body consistently with its topic name.

---

### AG-08 — No tools to fix a single net or instance, no `orientation` on placement, and divergent creation helpers
`P1` · **Effort:** Med · **Tags:** Schematic CRUD, agent autonomy

**Evidence**
- Across all MCP tools (`src/openvlsi-mcp/main.cpp` `listTools`) and all CLI commands (`src/openvlsi-cli/main.cpp`), there is **no operation to**:
  - delete a net,
  - add/remove pins on an existing net (only creating a whole new net via `schematic_add_net` — which conflicts on existing pins per DS-09),
  - delete an individual placed instance (only `schematic_delete` of an entire cell, or `project_undo` if the placement was the literal last transaction),
  - move (`x`, `y`), mirror, or rotate an existing placed instance.
- Placement tools omit `orientation` entirely even though `SchematicInstance` has `orientation` and `schematic_info` returns it (`main.cpp:762`): `schematic_add_component` (`main.cpp:3560-3567`, schema `:5637-5640`), `schematic_add_instance` (`:3979-3995`, schema `:5745-5753`), `schematic_add_circuit` component spec (`:5644` schema area), and Python `SchematicBuilder.instance`/`component` (`src/openvlsipy/module.cpp:945-949`). An agent placing a PMOS/NMOS current mirror cannot orient devices symmetrically without hand-editing files it is told never to touch.
- Equivalent creation entry points diverge internally:
  - `schematic_create(kind="text")` calls `openvlsi::applyPdkDefaultGrid(project, pdk)` (`main.cpp:3454`) as does `schematic_create_systemverilog` (`:3475`), but `schematic_create_text` (`:3480-3491`) **omits `applyPdkDefaultGrid`** — producing a different grid for the same PDK depending on which name the agent chose.
  - `callInternal` handles an unlisted alias `schematic_add_systemverilog` (`:3465`) that is absent from `listTools` — dead for conforming clients.
  - `layout_add_rectangle` has no `name` parameter (`main.cpp:4404-4413`, schema `:5888-5896`), so rectangles are anonymous and hard to address later by stable name selectors.

**Impact**
An agent that misplaces one component, connects one pin to the wrong net, or needs to rotate a pair for matching has no recovery path except deleting and redrawing an entire schematic cell (losing manual placement and parameter overrides on unaffected components) or calling `project_undo` repeatedly and hoping nothing else happened in between. This directly undermines safe, incremental agent editing.

**Recommendation**
- Add core operations in `src/openvlsilib/operations.cpp` (exposed across MCP, CLI, and `openvlsipy` with parity docs updated per `AGENTS.md`):
  - `schematic_update_net` (params: `net`, optional `name`, `add_pins`, `remove_pins`, plus `merge_with` for merging two nets; cleans up empty `<2`-pin nets explicitly or via validation option) and `schematic_remove_net` (`net`).
  - `schematic_remove_instances` (`instances`: array of names or IDs, `dry_run`) with clean removal of their pins from nets and cleanup of empty nets and net-label anchors.
  - `schematic_update_instances` (`updates: [{instance, x?, y?, orientation?}]` — batch, single undoable transaction) and `orientation` on `schematic_add_component`, `schematic_add_instance`, and `schematic_add_circuit` items (reusing core `parseOrientation`).
- Route `schematic_create_text`, `schematic_create_systemverilog`, and `schematic_create(kind=...)` through one shared internal creation helper applying identical PDK grid/layer setup and validation. Remove the unlisted `schematic_add_systemverilog` handler alias (or list/document it in the allowlist if intended). Add optional `name` to `layout_add_rectangle` / `layout_add_polygon` / `layout_add_text` and return `{id, name}` on creation so shapes can be referenced stably.

---

### AG-09 — MCP has no `simulation_list` or `simulation_info` — agents cannot read back simulation settings
`P1` · **Effort:** Low-Med · **Tags:** MCP completeness, discoverability

**Evidence**
- MCP exposes `schematic_list` + `schematic_info`, `layout_list` + `layout_info`, and `simulation_graph_list` + `simulation_graph_info`, but **no `simulation_list` or `simulation_info`/`simulation_get`** (verified against `tools/list` on the freshly built 118-tool server — calling `simulation_list` returns `Unknown tool`, and `simulation_info` does not exist either). CLI has `simulation-list` (`src/openvlsi-cli/main.cpp` `--help`).
- `project_summary().simulations` entries only include `{analysis, graphs, id, name, schematic, simulator}` — omitting `stop`, `step`, `start`, capture signals, AC/DC/noise settings, temperature, model section, corners, sweeps, Monte Carlo, measurements, and timeout.

**Impact**
After calling `simulation_create` or `simulation_update`, a pure-MCP agent **has no way to verify what settings are actually stored** before running. To inspect configuration it must either leave MCP and spawn `openvlsi-cli simulation-list` via a shell, or read `sim/*.ovsim` JSON directly (the workflow `AGENTS.md` discourages). Agents naturally guess `simulation_list` / `simulation_info` by symmetry with every other domain and hit `Unknown tool`.

**Recommendation**
- Factor the simulation JSON serializer used by CLI `simulation-list` into a shared core/interface serializer and expose MCP `simulation_list` (optional `schematic` filter, paginated) and `simulation_info` (`simulation` name or ID, returning full analysis configuration, capture signals, graph summary, corners/sweeps/MC/measurement counts or full config on request, and latest run status).
- Include key timing/analysis fields (`analysis`, `stop`, `step`, `signals`) in `project_summary` simulation entries so agents can often skip a second call.

---

### AG-10 — MCP `layout_info` returns shape counts instead of shape IDs and omits planned devices
`P1` · **Effort:** Low-Med · **Tags:** MCP layout, parity, pagination

**Evidence**
- MCP `layout_info` for a static layout cell (`src/openvlsi-mcp/main.cpp:4772-4828`) emits `"shapes": cell.shapes.size()` (an integer count, `:4825`) and omits `planned_devices` entirely. Its schema has no `offset`/`limit`/`include` options (`:6019-6022`).
- For a procedural layout, `layout_info` returns the **entire Python script text** plus `layout_quality`, `layout_plan`, `layout_review` (`:4748-4770`), duplicating `layout_get_script` (`:4245-4266`).
- Meanwhile CLI `layout-info` returns full `shapes` objects with `id`, `layer`, `rectangle`/`polygon`/bounds (`src/openvlsi-cli/main.cpp:1114-1150`) and full `planned_devices` with `id` and `name` (`:1184-1194`).
- Yet MCP `layout_duplicate`, `layout_array`, `layout_arrange` require `shapes` IDs/selectors (`main.cpp:4568-4606`) and `layout_bind_device` requires a `device` ID or name (`:4607-4621`). Because `layout_add_rectangle` does not accept `name` (AG-08), shapes are addressable only by ID — which `layout_info` never reveals.

**Impact**
An MCP agent creates or imports layout geometry and then tries to duplicate, array, align, or bind a device. `layout_info` tells it only that `"shapes": 12` exist — no IDs. Its only MCP recourse is reading the entire `openvlsi://project/json` resource or shelling out to `openvlsi-cli layout-info`.

**Recommendation**
- Share one `layoutInfoJson` serializer between CLI and MCP (extending CLI's serializer to accept paging/options) and return in MCP `layout_info`:
  - paged `shapes` array (`id`, `name`, `layer`, `layer_name`, bounds/`rectangle`, type) with explicit `shapes_offset`/`shapes_limit` or `section=shapes` + `offset`/`limit` (avoid one offset applied to multiple collections — see AG-13), plus `shapes_total` and `has_more`,
  - `planned_devices` (`id`, `name`, `x`, `y`, `width`, `height`, `model`/`device`, `schematic_instance` binding),
  - for procedural layouts: return `generated_cell` id/name, `layout_quality`, `layout_plan`, `layout_review` (with compact review summary by default and `include_details=true` for full blobs), and **do not include full `script` by default** (`include_script=false` default; `layout_get_script` already serves that need).

---

### AG-11 — Simulation runs store wrong metadata for experiment corners and pollute design undo / project files
`P1` · **Effort:** Med · **Tags:** Simulation metadata, reproducibility, undo

**Evidence**
- **`simulation_run` drops directives:** `SimulationRunContext context` is built without `context.directives` (`src/openvlsi-mcp/main.cpp:2775-2786`), which `simulation_store.cpp` writes into run metadata (`src/openvlsilib/simulation_store.cpp:135`). CLI `simulation-run` sets `context.directives = simulation.directives` (`src/openvlsi-cli/main.cpp:4572`) and MCP `simulation_experiment` sets it (`main.cpp:2924`) — only MCP `simulation_run` omits it.
- **`simulation_experiment` writes the base netlist into every variant's stored run:** each variant calls `simulationRequestForItem` on the **unmodified base `simulation`** (`main.cpp:2913`) and stores `context.request = request` (`:2923`). `Experiment::run` actually applies per-variant corner/sweep/MC overrides onto its own `request` copy (`src/openvlsilib/simulation.cpp:1451-1478`, `:1511-1545`) and then discards it because `ExperimentPoint` has no `request` field (`include/openvlsilib/simulation.hpp:207-214` stores only `variant`, `corner`, `sample`, `parameters`, `result`). `writeSimulationRun` persists `context.request.netlist`, `analysis`, `stop`, `step` (`simulation_store.cpp:126-137`). Also `Experiment::run` initializes `applied = sweep` (`simulation.cpp:1520`) and never merges `corner.parameters` into `point.parameters` (`:1544`).
- **Running a simulation adds an undo entry and rewrites `project.ovpro`:** on success, MCP `simulation_run` calls `session.execute("mcp populate simulation signals", ...)` to cache signals (`main.cpp:2767-2773`), pushing an undo snapshot and marking dirty, which triggers `call()` to save `project.ovpro` to disk. CLI `simulation-run` likewise saves the project to cache signals (`src/openvlsi-cli/main.cpp:4555-4560`).

**Impact**
- An agent runs TT/FF/SS corners with `simulation_experiment` and later inspects a stored corner run via `simulation_waveform(run_id=...)` or `openvlsipy.sim.load_latest(...)`: the stored `metadata.request.netlist`, `model_section`, and `temperature` describe the **nominal TT base netlist**, not the FF corner that generated the traces. Debugging corner behavior against the recorded netlist leads to wrong conclusions, and corner `.param` values are missing from `point.parameters` when comparing sweeps.
- An agent edits a resistor value, runs `simulation_run` to check it, dislikes the result, and calls `project_undo`: it **undoes the invisible `"mcp populate simulation signals"` entry** instead of the resistor edit — and rewrites `project.ovpro` on disk behind the GUI user's back.

**Recommendation**
- Add `SimulationRequest request` (fully resolved per-variant request including applied netlist/corner parameters) to `ExperimentPoint`, populate `point.request = request` at the exact point `runner.run(request, ...)` is called in `Experiment::run`, merge `corner.parameters` into `point.parameters` (before sweep/MC overrides so precedence is recorded accurately), and use `point.request` for `context.request` in `simulation_experiment`. Set `context.directives = simulation.directives` in MCP `simulation_run` (or read from the resolved request).
- Keep cached `captureSignals` out of design undo: store signal-cache metadata on the stored run artifact / simulation sidecar without `session.execute` or, if written in `.ovsim`, write it via a non-history metadata update that does not advance `historyPosition_` and does not force a full `.ovpro` rewrite. `simulation_run` and `simulation_experiment` should not create design undo entries.

---

### AG-12 — Reading `openvlsi://project/json` with byte paging can crash the MCP server process and returns non-JSON fragments
`P0` · **Effort:** Low-Med · **Tags:** MCP resources, crash safety

**Evidence** (in `src/openvlsi-mcp/main.cpp` unless noted)
- `openvlsi://project/json` without query parameters returns `session_->project().serialize()` **in full with no size limit** (`:6296`).
- With `?offset=&limit=`, it slices raw serialized text via `serialized.substr(offset, limit)` and puts it in `"data"` (`:6287-6294`):
  - A byte-range substring of JSON is **not valid JSON** on its own (cuts strings/arrays in half), so agents cannot `json.loads` it; they must concatenate arbitrary string chunks manually.
  - Byte offsets can land **inside a multi-byte UTF-8 character** (non-ASCII names, descriptions, SPICE strings). Passing that invalid UTF-8 substring to `dump(2)` with default `error_handler_t::strict` throws `nlohmann::json::type_error`.
- `readResource` only wraps `pageFromUri` in try/catch (`:6272-6276`), not the resource body (`:6277-6313`), and the bundled `mcp_server` invokes resource handlers **without try/catch** (`third_party/agentsdk-cpp/src/agentsdk/mcp/mcp_server.cpp:453`, loop at `:155-174`). An escaping exception unwinds all the way to `main()`'s top-level catch and **terminates the MCP server process with exit code 3** (`main.cpp:6378-6380`).
- `readResource` also handles `openvlsi://project/reports` (`:6300` condition) that `listResources` never advertises (`:6247-6263`), and `openvlsi://project/validation` / `summary` / `json` return `RESOURCE_NOT_FOUND` with `"No project is open"` (`:6267`) when no project is open (conflating "no project open" with "resource URI does not exist").

**Impact**
An agent probing a documented MCP resource to avoid a large tool call can either blow up its context window with an unbounded full-project dump or — by paging at an offset that lands mid-UTF-8 character — **kill its own MCP server connection mid-task**. Even valid byte slices return broken half-JSON strings an LLM cannot reliably stitch and parse.

**Recommendation**
- Wrap the **entire body of `readResource`** in `try { ... } catch (const std::exception &e) { return mcp_error{INTERNAL_ERROR, e.what(), std::nullopt}; }` (and apply the same defensive wrapper around tool/resource handlers at the server boundary in `agentsdk-cpp` or a local subclass hook so no handler exception can ever escape the protocol loop).
- Eliminate raw byte-offset slicing of serialized JSON. Either:
  - remove `openvlsi://project/json` full-dump and replace it with structured, item-paged resources advertised via MCP `resourceTemplates` (for example `openvlsi://project/schematics`, `openvlsi://schematic/{name}`, `openvlsi://layout/{name}` with `?offset=&limit=` paging over JSON **items**, returning valid JSON envelopes `{items: [...], total, next_offset}`), or
  - if text chunks are retained for bulk transport, base64/raw UTF-8-safe boundary slicing that never splits code points and clearly labels `content_type: "application/json-chunk"` — though item-paged JSON resources are far better for LLMs.
- Advertise `openvlsi://project/reports` in `listResources` (or remove its special branch) and return a distinct error code/message (`-32001` or JSON error content with `"code": "no_project_open"`, `suggested_calls: [project_open]`) when a project-scoped resource is read before a project is opened.

---

### AG-13 — MCP payloads bloat context windows; `max_points` ceilings and pagination semantics are inconsistent
`P1` · **Effort:** Low-Med · **Tags:** Context efficiency, MCP responses

**Evidence** (in `src/openvlsi-mcp/main.cpp` unless noted)
- **Pretty-printing overhead:** every tool result is serialized with `value.dump(2)` (`:2003-2005`), adding roughly 30–50% whitespace/token overhead on numeric arrays and nested objects compared with compact `dump(-1)`. (Note: raw JSON-RPC resource text and errors also use `dump(2)` in places.)
- **Redundant signal names and heavy defaults in `simulation_run` / `simulation_result`:** `resultJson` (`:1008-1042`) includes `trace_details` (9 statistics per trace) and repeats every trace name in `available_signals`; `simulation_run` then also adds `analog_signals` and `digital_signals` repeating every trace name a third time (`:2809-2819`), plus the full `netlist` array (`:2794`) and full `graphs` definitions (`:2820-2826`). `simulation_result` uses the same `resultJson` with no `signals` filter (`:2868`).
- **Misleading `simulation_signals`:** its description says `"List available signals and trace sizes"` (`:5507-5510`), but it returns full `trace_details` statistics plus another duplicate `available_signals` list (`:2874-2880`), not point counts alone.
- **Unbounded / excessive sample counts:** `simulation_trace` allows `max_points` up to **100,000 per signal** (`:2947-2948`) and defaults to 2,000 points across up to 8 signals (`:2962-2967`) — ~18,000 floats (~180 KB pretty-printed) for one default trace call. `simulation_waveform` applies `std::max<int64_t>(2, max_points)` with **no upper cap** (`:3254`).
- **Multi-collection paging and repeated payloads:**
  - `schematic_info` defaults `limit=0` (unlimited) and applies **one** `offset`/`limit` across four independent collections (`parameters`, `symbols`, `instances`, `nets`) while returning four separate `pagination` `next_offset` values (`:778-788`, `:526-537`) — so an agent cannot follow one `next_offset` without skipping items in the other three collections — and re-sends the full cell `source` string on **every page** (`:773`).
  - `schematic_list` has no pagination (`:3519-3531`); CLI `project-info` and `schematic-info` likewise return unbounded collections (`src/openvlsi-cli/main.cpp:795-880`, `:1010-1062`).
  - `project_create` and `project_open` responses include a large `pagination` object even when `limit=0` (unpaginated) and empty collections (verified live — dozens of zero-valued pagination fields in an empty project response).

**Impact**
A single simulation or cell-inspection call can push tens of kilobytes of redundant, pretty-printed data into an LLM's context window, crowding out reasoning and causing context compaction on long design sessions. Multi-collection offsets cannot be paged reliably without skipping data.

**Recommendation**
- Use compact serialization `dump(-1)` for MCP tool JSON text payloads (MCP transports JSON-RPC already, so whitespace formatting buys nothing for clients that parse or LLMs that read).
- Return **compact summaries by default with opt-in detail flags** (documented in each tool's description):
  - `simulation_run` default: `state`, `simulation`, `schematic`, `run_id`, `analysis`, `time_points`, `scalars`, `measurements`, `error`, `warnings`, `hints`, `suggested_calls`, `stored`, `pdk_setup` summary, and one deduplicated `signals` list (or `signal_count` + `signals_preview` with `simulation_signals` to list all). Omit full `netlist` unless `include_netlist=true` and omit `trace_details`/`graphs` details unless `include_stats=true`/`include_graphs=true` (keep lightweight `graph_ids`/`graph_names`).
  - `simulation_result` and `simulation_trace`: accept `signals` filter (string or array per AG-04) and align `simulation_signals` with its description (`{name, points, signal_type}` with optional `include_stats=true`).
  - Cap `max_points` on both `simulation_trace` and `simulation_waveform` at a sane ceiling (e.g., 10,000 samples per trace) and enforce it in both; keep `decimated: true` metadata.
- Make pagination collection-scoped and cursor-consistent: use `section=` (`parameters` | `symbols` | `instances` | `nets` | `all`) on `schematic_info` so `offset`/`limit` applies to one list at a time when paged, return a single unambiguous `next_offset`/`has_more`, omit `source` on subsequent pages (`include_source` default true on first/unpaged call, false on `offset>0` pages), and omit the verbose `pagination` block entirely when unpaginated (`limit==0`). Add `limit`/`offset` to `schematic_list`, `simulation_list` (AG-09), CLI `project-info`, and CLI `schematic-info` with compact default summaries.

---

### AG-14 — Zero MCP tool annotations (`readOnlyHint`/`destructiveHint`), no `outputSchema`, and empty `prompts`
`P1` · **Effort:** Low-Med · **Tags:** MCP spec features, approvals, ergonomics

**Evidence**
- Probing `tools/list` on the freshly built `openvlsi-mcp` binary (`118` tools):
  - **0 of 118 tools** declare MCP `annotations` (`readOnlyHint`, `destructiveHint`, `idempotentHint`, `openWorldHint`).
  - **0 of 118 tools** declare `outputSchema` or return `structuredContent`.
- Descriptions are very short (`schematic_delete` ~65 chars, `project_undo` 31 chars, `simulation_trace` 53 chars) and omit parameter constraints, units, return shapes, and side effects that an LLM needs inline without opening a doc page.
- `capabilities` advertises `tools`, `resources`, and `logging`, but `prompts/list` returns `{"prompts": []}` (`src/openvlsi-mcp/main.cpp` prompt handler and capabilities setup around `:2052`, `:2078-2079`). `docs/project/roadmap.md:204` explicitly lists **prompts** in MCP scope, and `helpJson` (`main.cpp:803-991`) already contains written, structured workflow guides for `project`, `schematic`, `analog-layout`, `digital`, `implementation`, `verification`, `simulation`, `pdk`, `mixed-signal` — but `openvlsi_help`'s `topic` parameter description omits `analog-layout` and `all` (`:5391-5394`).

**Impact**
- MCP clients (Claude Desktop/Code, Cursor, OpenCode, etc.) rely on `readOnlyHint` and `destructiveHint` to power **auto-approval rules**. With 0 annotations, clients either ask permission for harmless reads like `project_summary`, `pdk_info`, and `schematic_info` (annoying prompt fatigue) or users turn off approvals wholesale — which also auto-approves `schematic_delete(cascade=true)`, `implementation_delete(purge=true)`, and `project_repair`. This directly works against `docs/project/roadmap.md:211` ("Destructive agent changes require the configured approval policy") and vision Safe automation (`docs/project/vision.md:57-62`).
- Without `outputSchema`/`structuredContent`, clients and agent frameworks cannot validate tool outputs or give models typed result contracts, and must parse text blobs whose shapes vary (AG-07, AG-13).
- Users cannot invoke curated OpenVLSI workflow templates as slash/prompt commands in MCP clients, despite all the content already existing in `helpJson`.

**Recommendation**
- Add an explicit annotations table applied in `listTools()` (easier to audit in one place than scattered across 118 builders):
  - `readOnlyHint: true, destructiveHint: false, idempotentHint: true` for pure inspection (`project_summary`, `schematic_info`, `layout_info`, `pdk_info`, `openvlsi_doctor`, `openvlsi_version`, `openvlsi_help`, `simulation_result`, `simulation_trace`, `simulation_waveform`, `simulation_measure`, `lvs_run` (read-only), `drc_run` (read-only, `openWorldHint: true` where external processes/network involved), `layout_list`, `schematic_list`, `simulation_runs`, etc.).
  - `readOnlyHint: false, destructiveHint: false` (or `idempotentHint: true` where truly idempotent) for additive/parameter updates (`schematic_add_component`, `simulation_update`, ...).
  - `readOnlyHint: false, destructiveHint: true` for deletes, cascades, purges, repair, and overwrites (`schematic_delete`, `layout_delete`, `simulation_delete`, `implementation_delete`, `schematic_remove*` equivalent, `project_repair`, `project_open(overwrite=true)`).
- Add concise `outputSchema` definitions (and `structuredContent` alongside text content for compatibility) for the top ~20 high-traffic tools first (`project_summary`, `schematic_info`, `schematic_validate`, `simulation_run`, `simulation_trace`, `layout_info`, `layout_review`, `implementation_status`, `drc_run`, `lvs_run`, `openvlsi_doctor`, `openvlsi_version`), expanding over time.
- Expand tool descriptions from 30–60 character labels into 2–4 crisp sentences covering required target identifier (`cell` vs alias per AG-05), units (database units vs microns), whether it mutates/saves, and what the result contains. Descriptions are prime real estate — LLMs read them on every session even when they never read docs.
- Expose `helpJson` workflow topics as **MCP prompts** (`analog-layout-workflow`, `digital-rtl-to-gds`, `simulation-debugging`, `schematic-from-spice`, `project-workflow`) with small argument schemas (e.g., `pdk`, `goal`) and put them in `capabilities.prompts`. Add `"enum"` of all supported topics to `openvlsi_help`'s `topic` parameter including `analog-layout` and `all`.

---

### AG-15 — Project `AGENTS.md` is huge, stale forever, and contains wrong feature tokens and orphan-script traps
`P1` · **Effort:** Low-Med · **Tags:** `AGENTS.md`, agent onboarding, context

**Evidence**
- **Never refreshed despite begin/end markers:** `ensureAgentsFile` (`src/openvlsilib/core.cpp:2204-2213`) returns immediately if `AGENTS.md` already exists, even though it is called on every save (`core.cpp:2350`) and wraps its template in `<!-- OpenVLSI generated guidance: begin --> ... <!-- end -->` markers (`core.cpp:2018`, `:2200`). Nothing ever parses those markers, and the template itself states `"This AGENTS.md was generated when the project was created and is not rewritten automatically"`. The template has clearly evolved (it was updated for flattened sidecars and external artwork), but existing projects keep obsolete instructions forever.
- **False rebuild-stop condition:** the feature-check paragraph (`core.cpp:2033-2038`) tells agents to check `openvlsi_version` features and `"stop and ask the user to rebuild and restart OpenVLSI"` if any are missing — and includes the plain-words phrase **`text-schematic support`** alongside backticked feature tokens, while the actual feature token is **`text_schematic`**. An LLM treating `text-schematic support` as a feature string finds it absent and halts on a false positive.
- **Feature list is overloaded and inconsistent:**
  - MCP `openvlsi_version` appends singular tool names (`simulation_measure`, `simulation_experiment`, `pdk_info`, `layout_api`, ...) onto `buildJson`'s plural feature flags (`simulation_measurements`, `simulation_experiments`, `waveform_analysis`, ...), producing near-duplicate pairs (`simulation_experiments` AND `simulation_experiment` both present) and **duplicating `waveform_analysis`** (`main.cpp:2354` re-adds a flag already present — verified live on the fresh build: 59 entries, 58 unique).
  - MCP `openvlsi_version` returns 59 `features` while `openvlsi-cli --version` returns a different 52-item list (missing 6 tool tokens appended by MCP), yet `AGENTS.md` tells agents `openvlsi_version` OR `openvlsi-cli --version` can be used interchangeably.
- **Context bloat and conflicting workflow advice:** the generated `AGENTS.md` is **~13.9 KB / 1,815 words** (roughly 2,500+ tokens auto-injected into every agent session opened in that project folder). Much of it duplicates what `openvlsi_help` already serves on demand. It also contains conflicting guidance: step 6 tells agents to prefer Python simulation scripts for sweeps/corners even though built-in `simulation_update(corners/sweeps/monte_carlo)` and `simulation_experiment` exist specifically for that.
- **Mixed CLI/MCP names cause `Unknown tool` errors and orphan scripts:**
  - Primary steps use MCP names (`simulation_create`, `simulation_measure`) while step 6 suddenly says `"simulation-add + simulation-run"` and `"script-add / script-write / script-run"` (`core.cpp:2098-2106`) — **CLI subcommand names**, not MCP tools. The string `"simulation_script"` never appears in `AGENTS.md` guidance at all, so MCP tools `simulation_script_create`, `simulation_script_write`, `simulation_script_run` (`src/openvlsi-mcp/main.cpp:5595-5615`) are never named. An MCP agent trying `script-add` gets `Unknown tool`.
  - Worse, an agent that writes `scripts/my_analysis.py` directly with its file-writing tool creates an **orphan script**: script metadata lives in `project.ovpro` under `simulation_scripts` (`core.cpp:1028-1030`, `:1649`) and is only registered by `createProjectReport` / `script-add` (`src/openvlsilib/simulation_report.cpp:223-245`). `simulation_script_list` iterates registered metadata (`main.cpp:3314-3317`), so the orphan script never appears in the GUI, `simulation_script_list`, or `simulation_script_run` — even though AGENTS.md only forbade editing `.ovsch`/`.ovlay` files, not `scripts/`.
- **Missing connection/bootstrap info:** neither `AGENTS.md` nor MCP `instructions` (`main.cpp:2056-2063`) tells a shell-only agent how to start/connect to `openvlsi-mcp --project <project-dir>` over stdio or where to find sibling binaries when not on `PATH`. MCP `instructions` says scripts live under `scripts/` without saying they must be registered via tools. (Also `openvlsi_help` with `topic="overview"` returns its main block under key `"help"` while reporting `"topic": "overview"` and embedding `"project_open"` — AG-07.)

**Impact**
Every new session in an OpenVLSI project pays ~2,500 tokens of stale or conflicting instructions, and agents following them literally can (a) halt falsely for `text-schematic support`, (b) call CLI names as MCP tools, or (c) create invisible orphan Python scripts by writing `scripts/*.py` directly.

**Recommendation**
- Shrink the managed `AGENTS.md` block to **~150–250 words** of durable, non-redundant rules:
  - directory map and "never hand-edit `project.ovpro` or `*.ovsch`/`*.ovlay`/`*.ovimpl`/`*.ovsim`; use `openvlsi-mcp` or `openvlsi-cli`";
  - validate and doctor entry points (`schematic_validate`/`schematic-validate`, `project_validate`, `openvlsi-cli doctor --require <cap>`);
  - explicit script rule: `"Create and edit simulation scripts ONLY via simulation_script_create/write (MCP) or openvlsi-cli script-add/script-write — never write scripts/*.py directly, because project.ovpro must register script metadata."`;
  - pointer to live on-demand guidance: `"Run openvlsi_help(topic=...) (or openvlsi_help(topic='all') to list topics) for current tool names and recipes instead of relying on memorized tool lists."` Move flow-by-flow recipes into `openvlsi_help` topics and MCP prompts (AG-14), maintained in one place.
- Separate namespaces explicitly everywhere CLI and MCP are mentioned (`MCP: simulation_create` vs `CLI equivalent: openvlsi-cli simulation-add ...`) and list `simulation_script_*` names in `openvlsi_help` `simulation` topic too.
- Fix feature reporting: dedupe `features`, keep `feature_flags` (capability-area flags, shared identically between CLI and MCP `buildInfo`) separate from interface/tool availability (agents should check `tools/list` or `openvlsi-cli --help` for tool availability, not fuzzy `features` strings). Update `AGENTS.md` guidance to not demand a 10-item `features` string checklist at all — checking `project_summary` and `openvlsi_doctor` is more useful.
- Implement **sentinel-bounded refresh** with a version tag: in `ensureAgentsFile`, if `AGENTS.md` exists **and** contains both begin/end sentinels, replace only the marked block (preserving all user text above/below it) and update `"the marked block between these markers is refreshed on save; text outside it is yours"`; leave files without sentinels untouched. Add an explicit `openvlsi-cli project-refresh-agents` command (or flag on `project-create`) to force-update cleanly.
- Add to MCP `instructions` a brief mention of project `AGENTS.md` and the script-registration rule, and add a short `"Using with agents"` block in `AGENTS.md` explaining stdio launch (`openvlsi-mcp --project /abs/path/to/project` JSON-RPC on stdin/stdout) and sibling binary lookup next to `openvlsi-cli`.
- Add a unit/contract test verifying that every feature flag named in generated guidance exists in the shared `buildInfo` flags set.

---

### AG-16 — Parity and contract tests check names only, letting schema, example, and semantic drift ship green
`P1` · **Effort:** Low-Med · **Tags:** Testing, CI, parity

**Evidence**
- `tests/docs_parity_test.py` compares command/tool **name sets** (`printHelp`/`dispatch` vs docs for CLI; `tools/list` vs `## Tools` table for MCP; symbol existence for Python). It never checks:
  - MCP `inputSchema` validity against examples or handler types (AG-04 — cookbook `signals=["v(out)"]` and 11 array params pass parity today while failing real clients).
  - Python **code → doc** completeness: for Python it checks only that names *mentioned in docs* exist. On the current build, **21 of 37 callable `Project` methods** are not referenced in `docs/user/automation/python.md` (`create_text_schematic_cell`, `create_systemverilog_cell`, `edit_schematic_cell`, `schematic_netlist`, `run_implementation`, `import_implementation_layout`, `update_simulation`, `validate`, ...).
  - Flags in CLI `printHelp` vs flags parsed by code (AG-16 / CLI-03 — `docs_parity_test.py` docstring says it checks commands, not flags).
  - `openvlsi-pkg` commands at all, or `Package discovery, install, and lockfiles` row in the matrix (currently lists `Core API` even though `openvlsi-pkg` CLI exists — see CLI-07).
  - Exit codes and `is_error` conventions (validation commands exiting 0 on failure, CLI-01; `drc_run` returning `ok:true` with violations, AG-07).
  - Equivalent model changes across interfaces for the same operation (`docs/project/roadmap.md:82` acceptance criterion: "produce equivalent model changes for the same operation").
- MCP smoke tests in `tests/mcp_tools_smoke.py` bypass client-side schema validation (calling JSON-RPC `tools/call` directly, which the bundled server also does not validate against `inputSchema` — `mcp_server.cpp:344-358`), so they pass string arguments even when clients reject arrays.

**Recommendation**
Extend CI (without making tests brittle) with:
1. **Schema contract test** (in `tests/mcp_tools_smoke.py` or a new `tests/mcp_schema_contract_test.py` run by `xmake test`):
   - Validate every tool's `inputSchema` itself (valid JSON Schema draft subset).
   - Run a lightweight JSON Schema validator (or Python `jsonschema` if installed, with a minimal built-in validator fallback for `type`/`required`/`properties`/`items`/`enum`/`anyOf`) on: (a) all examples in `openvlsi_help` topics, (b) MCP example calls extracted from `docs/user/automation/agent-cookbook.md` blocks, and (c) boundary arguments like string arrays, integer IDs, and `null` for documented nullable fields — asserting schema and handler behavior agree.
   - Assert all `ToolError`/domain error payloads include a `code`, and assert documented error codes (`implementation.pin`, `implementation.macro`, `project.changed`) appear in responses when triggering those errors.
2. **Exit-code and `is_error` table-driven tests:** for a small matrix of failing cases (`schematic-validate` invalid schematic, `project-validate` error diagnostics, `layout-review` failing review, `drc` violations, `simulation-run` ngspice failure), assert CLI exit codes and MCP `is_error`/`ok` match the documented contract (CLI-01, CLI-02, AG-07).
3. **Cross-interface semantic equivalence tests:** execute equivalent operations (create circuit with params/orientation, update implementation pins/macros, regenerate procedural layout, run and load trace) through CLI subprocess, MCP `tools/call`, and Python API on fresh projects, then compare canonical serialized sidecars (ignoring timestamps/IDs where intended) and `config_hash`. This is the strongest guarantee of `roadmap.md:82`.
4. **Code → doc coverage:** extend `docs_parity_test.py` to check documented presence of public `openvlsipy` module functions and non-dunder `Project`/builder methods against `src/openvlsipy/module.cpp` (with an explicit allowlist + reasons for internal helpers such as `next_id`), add flag-name checks for non-`...` flags parsed in CLI, and cover `openvlsi-pkg` (or unified `openvlsi-cli package-*` commands once CLI-07 lands).
---

## 3. CLI and Package Manager UX

`openvlsi-cli` is both a user tool and the fallback agents use when MCP is not connected. Today its error streams, exit codes, flags, and package subcommands behave like several different tools glued together.

### CLI-01 — `schematic-validate`, `project-validate`, and `layout-review` exit `0` even when they fail
`P1` · **Effort:** Low · **Tags:** CLI, exit codes, CI gates

**Evidence** (in `src/openvlsi-cli/main.cpp`)
- `schematic-validate` prints `{"ok": ok, ...}` and unconditionally `return 0;` (`:2123-2125`).
- `project-validate` prints `{"valid": diagnostics.empty(), ...}` and unconditionally `return 0;` (`:1655-1656`) — where `valid` is also false on mere warnings (see DS-01).
- `layout-review` prints `passed` and unconditionally `return 0;` (`:2953-2962`). Project `AGENTS.md` explicitly instructs agents to `"Reject the layout if the review fails"` after calling `layout-review` (`src/openvlsilib/core.cpp` guidance).
- Compare commands that correctly return non-zero on domain failure: `lvs`/`lvs-auto` (`main.cpp:1666`, `:1679`), `drc` (`:1752`), `pdk-build` (`:1622`), `implementation-run` (`:3770`), `implementation-map` (`:3819`), and `schematic-remove` when blocked (`:2405`) all return exit **1** with clean JSON on stdout and no trailing plain-text error on stderr. Validation commands are the odd ones out in their own codebase.
- `layout-review` also parses numeric flags with raw `std::stod` (`main.cpp:2913`) instead of the file's `parseDouble` helper (`:91`): `--min-utilization abc` throws `std::invalid_argument` caught by `main`'s generic `catch (const std::exception&)` → exit **3** `error[internal]: stod` (`:5352-5354`), misclassifying a bad user argument as an internal crash.
- `layout-review` CLI drops the actual/target numbers from failure strings (`"utilization is below review target"`, `:2941`, `:2945`) that MCP `layout_review` includes (`src/openvlsi-mcp/main.cpp:4713-4723`), and only accepts procedural layouts via `resolveProceduralLayout` (`cli/main.cpp:2894`), whereas MCP handles static cells with a structured `{available: false, ...}` response (`main.cpp:4671-4678`).

**Impact**
Shell scripts, CI jobs, and agent loops using `openvlsi-cli schematic-validate ... && ...` or `subprocess.run(..., check=True)` treat invalid schematics and failed layout reviews as passing gates — directly contradicting `AGENTS.md` instructions. Malformed numeric arguments produce exit 3 "internal: stod" noise.

**Recommendation**
- Return exit **1** from `schematic-validate` when `!ok`, `project-validate` when `!valid` (with `valid` defined as no error-severity diagnostics plus separate `has_warnings`), and `layout-review` when `!passed`.
- Document the exit-code contract in `--help` and `docs/user/automation/cli.md`: `0` = check passed / operation succeeded, `1` = domain check failed or operation failed (structured JSON result on stdout), `2` = command-line usage / argument error, `3` = internal error.
- Parse `layout-review` numbers with `parseDouble` (or `parseDoublePrefix` with SI support), throw `argumentError` (exit 2) on malformed input, and move review issue formatting + static-cell handling into a shared core review helper so CLI and MCP emit identical numeric issue messages and `available: false` semantics.

---

### CLI-02 — Failure output streams and JSON contracts vary by command; errors are plain text; routine saves log to stderr
`P1` · **Effort:** Low-Med · **Tags:** CLI, JSON output, agents

**Evidence**
- `docs/project/roadmap.md:33` (Foundation acceptance criteria) explicitly requires: **"A failing command returns a structured error and nonzero exit status."**
- Today there are **three incompatible failure shapes** for CLI consumers:
  1. Exit `1` with clean JSON on stdout (`lvs`, `drc`, `implementation-run`, `schematic-remove` blocked).
  2. JSON on stdout **plus** a second plain-text `error[code]: ...` on stderr and exit `2` (`simulation-run` at `src/openvlsi-cli/main.cpp:4605-4607`, `simulate`/`simulate-netlist` at `:5342-5344`, `script-run` at `:5181-5195` — they call `printJson` and then `throw openvlsi::ProjectError(...)`, caught at `:5349-5355`).
  3. Exit `2`, **empty stdout**, plain-text `error[cli.arguments]: ...` on stderr — used for both genuine CLI misuse and domain lookup failures. Live verified: `openvlsi-cli schematic-validate demo nonexistent` returned exit 2 with `error[cli.arguments]: Unknown schematic: nonexistent` (domain not-found labeled `cli.arguments`), while `pdk-build` on a failing build exits `1`.
- `std::invalid_argument` / `std::out_of_range` from numeric conversions fall into the generic `std::exception` catch and exit **3** (`error[internal]: stod`, `main.cpp:5352-5354`).
- There is **no global `--json` / `--errors=json`** flag to request structured error envelopes on exception paths (`main.cpp:5349-5355`).
- Every mutating CLI command logs `[timestamp] [openvlsi-cli] [info] Saved project ...` to stderr via spdlog on every save (verified live on `project-create` and `schematic-add-cell`). Agents frequently run shell commands with `2>&1` to capture output — which interleaves log lines with stdout JSON and breaks `json.loads` on merged streams.
- `script-run --json` (`main.cpp:5165` vs `:5181`) prints JSON in **both** branches — the flag actually toggles full graph series arrays vs point-count summaries, which neither its name nor `printHelp` (`:1472`) explains.

**Impact**
Python wrappers and coding agents have to write bespoke parsers per command family to understand failure output, and piping `2>&1` silently breaks JSON parsing. This is a direct gap against the roadmap's Foundation acceptance criterion.

**Recommendation**
- Standardize on **one stream and one JSON shape**: human-readable text on stderr only when a TTY is attached (or with explicit `--plain`), and machine JSON on **stdout** for every machine-oriented command outcome. For commands that already `printJson` a rich failure summary (`simulation-run`, `simulate`, `script-run`), return `1` immediately after printing JSON with `code`/`error` fields included in that JSON object instead of throwing a second text error.
- Add a global flag (`--json` / `--errors=json`, accepted anywhere on the command line before dispatch) that serializes exception failures as `{"ok": false, "error": {"code": error.code(), "message": error.what()}}` (and consider making structured errors the default in non-TTY stdout or stderr with a documented contract). Route `std::invalid_argument` / `std::out_of_range` from option parsing to `argumentError` (exit 2, `code: "cli.arguments"`), reserving exit 3 for genuine internal bugs.
- Separate **domain validation failures** (exit 1, e.g. `schematic.not_found`, `schematic.pin.unconnected`) from **CLI syntax errors** (exit 2, `cli.arguments`). Never label `Unknown schematic` as `cli.arguments` when the CLI syntax was correct.
- Lower the per-command `"Saved project"` spdlog message from `info` to `debug` (or emit only with `--verbose`), keeping stderr quiet on success for scripts that merge streams.
- Rename/document `script-run`'s flag as `--full-graphs` (keeping `--json` as a documented backward-compatible alias).

---

### CLI-03 — `--help` omits real flags, positional arguments are sniffed heuristically, and `-` stdin support is inconsistent
`P1` · **Effort:** Low-Med · **Tags:** CLI discoverability, stdin, flags

**Evidence** (in `src/openvlsi-cli/main.cpp`)
- **Flags implemented in code but absent from `printHelp`** (agents read `--help` as ground truth, and `docs_parity_test.py` only checks command names, not flags):
  - `drc --engine klayout|gdscheck` and `drc --deck <path>` — parsed at `:1722-1725` and mentioned in the runtime usage error at `:1698-1699`, omitted from `printHelp` (`:1421-1422`). An agent reading `--help` concludes `drc` cannot select KLayout.
  - `schematic-add-hdl-instance --bus-mode scalar|flatten` — parsed at `:2215-2218`, missing from both `printHelp` (`:1346-1347`) and its own `expectArguments` usage string (`:2203-2205`).
  - Port options `[port options]` in `printHelp` (`:1368-1370`) hide the actual flags (`--direction`, `--side`, `--net`, `--label`, `--layer`, `--visible`, `--hidden`, `--locked`, `--unlocked` — parsed at `:3115-3117` and `:3187-3203`).
  - Several simulation flags are collapsed to literal `...` (`simulation-corner-add`, `simulation-monte-carlo`, `simulation-measure-add` at `:1441-1442`, `:1441`, `:1435`) where LLMs cannot expand them reliably.
- **Positional sniffing heuristics:**
  - `schematic-add-text` and `schematic-add-sv` guess whether positional `args[3]` is a PDK name or a source file by checking `std::filesystem::is_regular_file(args[3])` (`:1823-1835`, `:1928-1933`) — fragile if cwd contains a file with the same name or a relative path is mistyped (a non-existent source file gets silently treated as a PDK name!). `schematic-add-sv` has **no `--pdk` / `--file` named alternatives** at all (`schematic-add-text` has both).
  - `simulation-run` and `simulate` detect an output path positionally by checking `.extension() == ".json"` on `args.back()` (`:4533`, `:5245`) — brittle argument positions, and `simulation-run` lacks `--output` / `--timeout` named flags even though `simulation-experiment` has `--output` (`:1433`).
- **Inconsistent `-` stdin support:** `schematic-set-text` (`:1907`), `script-write` (`:5133`), and `schematic-import-spice` (`:2149`) treat `-` as stdin via `readStdin()`. But `readTextFile` (`:723-728`) opens a literal file path, so `schematic-add-text ... --file -` and `schematic-add-sv ... -` fail with `"Unable to read file: -"`, and `simulate-netlist -` tries `std::ifstream` on a file named `"-"` (`:5282`).

**Recommendation**
- Expand `printHelp` to enumerate the real flags for `drc`, `schematic-add-hdl-instance`, `layout-add-port`/`layout-update-port` (`--help` on a specific subcommand such as `openvlsi-cli help <command>` or `openvlsi-cli <command> --help` is a great companion so `--help` output stays readable while every subcommand has complete flag docs), and add a flag-parity check to `tests/docs_parity_test.py` (compare `--[a-z][a-z0-9-]+` tokens parsed in each command branch against tokens in that command's help section).
- Prefer explicit named flags everywhere while keeping positional forms for backward compatibility: add `--pdk` / `--file` to `schematic-add-sv` and `--output` / `--timeout` (ms) to `simulation-run`, `simulate`, `simulate-netlist`. Avoid `is_regular_file` sniffing when named flags are given; when falling back to legacy positional args and the candidate file does not exist, emit an explicit hint that positional 3 is `[pdk]` and to use `--file <path>` for a source file.
- Make `readTextFile` handle `path == "-"` by returning `readStdin()` universally (fixing `schematic-add-text`, `schematic-add-sv`, and all other callers in one place) and handle `"-"` in `simulate-netlist`.

---

### CLI-04 — `doctor` `--require`/`--strict` flag interactions silently weaken gates, and text mode misreads tool versions
`P1` · **Effort:** Low · **Tags:** CLI doctor, readiness gates

**Evidence** (in `src/openvlsi-cli/main.cpp` and `src/openvlsilib/diagnostics.cpp`)
- **Unknown flags treated as project path:** in `doctor` argument parsing, any unrecognized argument falls into `else if (!projectPath) projectPath = args[index];` (`main.cpp:1527`). Verified live: `openvlsi-cli doctor --bogus-flag` fails with `error[project.format]: Unable to load project metadata '--bogus-flag/project.ovpro'...` and exit 2 instead of reporting an unknown option.
- **`--require` silently disables `--strict` and project PDK health:** when `requiredCapabilities` is non-empty, `doctor` returns inside the `--require` block (`main.cpp:1550-1557`) **before** `if (!report.value("ok", false))` (`:1559`) and `if (strict)` (`:1561-1565`). So `openvlsi-cli doctor --require simulation_spice --strict` silently ignores `--strict`, and `--require X` on a project whose PDK is not simulation-ready (`ok: false` set at `main.cpp:1249-1251`) exits `0` if capability `X` happens to be ready.
- **Hidden capability names and inconsistent exit codes:** valid `--require` names are the keys of `report["capabilities"]` (`simulation_spice`, `simulation_digital`, `simulation_mixed`, `implementation_openroad`, `implementation_synthesis`, `layout_gds`, `implementation_python`, `:1534`), none of which appear in `--help` (`:1319` shows only `--require <capability>`). Passing an unready known capability exits `1` (`:1555`), while passing an unknown capability name throws `argumentError` → exit `2` with plain stderr (`:1543`) — verified live with `doctor --require simulation` (agents naturally guess `simulation`, `ngspice`, or `python`).
- **MCP `openvlsi_doctor` lacks gating:** MCP `openvlsi_doctor` (`src/openvlsi-mcp/main.cpp:2226-2308`, schema `:5397-5405`) has no `require` or `strict` parameters and its description omits the top-level `ok` field even though the code flips `ok` to `false` on missing models/PDKs (`:2287`, `:2301`).
- **Text-mode version strings broken:** `queryToolVersion` returns `firstNonEmptyLine(result.logTail)` (`diagnostics.cpp:51-62`) — for `ngspice --version` the first non-empty line is literally an asterisk banner border (`******`; the real version is on line 2 as `** ngspice-47 : ...`), so `doctor --text` prints `ngspice ... ******` (verified live). The text formatter also hard-truncates long version strings via `line.resize(limit)` (`diagnostics.cpp:40-41`), cutting Yosys's version mid-flag (`... -march=x86-64 ... -f`).

**Impact**
CI and agent preflight scripts using `--require X --strict` believe strict checking is active when it is skipped. Agents must guess capability names blind and parse plain stderr on exit 2. Human users running `doctor --text` see garbage version info for ngspice.

**Recommendation**
- Reject unknown `--...` tokens in `doctor` before positional fallback (`argumentError("Unknown doctor option ...")`), list the exact 7 capability names in `--help` and `cli.md`, and keep exit codes consistent: `1` for any unmet requirement (including unknown capability requirement if treated as failed requirement — or document exit 2 for unknown name consistently, but never mix silently; recommend exit 1 for unmet and include valid names in the JSON error) with structured `{"ok": false, "unmet": [...], ...}` JSON on stdout.
- Define explicit flag composition: `--strict` always enforces its full readiness meaning and `--require` adds named capabilities to the required set (or reject `--require` + `--strict` with an explicit usage error — never silently ignore `--strict`). When a project path is explicitly passed, also honor project PDK readiness (or provide `--require-pdk`).
- Add `require` (string or string array — using `parseSignalListValue` style parsing with matching `["string","array"]` schema!) and `strict` parameters to MCP `openvlsi_doctor`, returning `{ok, unmet_requirements: [...], ...report}` without throwing away `tools`/`capabilities`, and mention `ok` in the description.
- In `queryToolVersion`, skip pure-decoration lines (lines consisting only of `*`, `-`, `=`, spaces) and strip common leading `** ` comment prefixes so ngspice reports `"ngspice-47 : Circuit level simulation program"` instead of `"******"`; in `doctor --text`, wrap long version strings onto an indented continuation line or truncate with a clean ellipsis after word boundaries rather than mid-token.

---

### CLI-05 — CLI lacks transactional multi-step execution, dry runs, and working cross-process undo
`P1` · **Effort:** Med · **Tags:** Agent automation, transactions, undo

**Evidence**
- `openvlsi-cli` has **no `project-undo`, `project-redo`, or `project-reload`** commands (verified live: `openvlsi-cli project-undo demo` → `Unknown command: project-undo`, exit 2), even though MCP exposes `project_undo`, `project_redo`, and `project_reload`.
- Undo history in `ProjectSession` (`historyStates_`, `core.cpp:2796-2847`) is **in-memory only** — `save` persists no undo state. Because CLI is a one-shot process (`load` → mutate → `save` → exit), every CLI mutation is committed immediately to disk and any undo history dies when the process exits.
- Consequently, an agent using shell CLI commands for a multi-step operation (create cell → add 10 components → add nets → add simulation) that fails at step 7 **leaves the first 6 steps persisted on disk**. Only `delete`/`remove` commands offer `--dry-run`.
- Both `docs/project/vision.md:57-62` (Safe automation: "validation, preview or dry-run behavior where appropriate, undoable changes") and `docs/project/roadmap.md:206` ("transactional agent operations, dry runs, previews, and audit events") call for transactional/dry-run automation. Core already has `ProjectSession::execute` transaction rollback and `schematic_add_circuit` demonstrates clean multi-item rollback (verified in DS/AG dogfooding).

**Recommendation**
- Add a core batch executor and expose it consistently:
  - **`openvlsi-cli batch <project> <ops.json|-> [--dry-run] [--transaction <name>]`**: accepts a JSON array of operations (`{"op": "schematic-add-component", "args": {...}}` or named operations using a shared core operation registry — see ARCH-01) executed inside **one** `ProjectSession` transaction (or a transaction per step when `--no-transaction` is explicitly requested). On first error, roll back **all** steps and leave disk untouched; on success, commit once and write sidecars once. With `--dry-run`, execute and validate on an in-memory clone, return the resulting diff/summary and validation diagnostics, and write nothing to disk.
  - Expose the same operation as MCP `project_apply` / `agent_batch` (`operations`, `dry_run`) returning `{ok, applied, rolled_back, results, summary}` so MCP agents also get multi-tool atomic planning without hand-rolling undo loops.
- Return a `checkpoint` or `revision` token (saved project revision hash + monotonic checkpoint ID) from mutating operations, persist lightweight undo/checkpoint snapshots (or store a compact before-image journal for sidecars — sidecars are small separate JSON files now, making per-file before-image snapshots very cheap to store under `build/checkpoints/` or `.openvlsi/checkpoints/`), and add `openvlsi-cli project-undo` / `project-redo` (restoring from those persisted sidecar checkpoints safely under lock and updating `.ovpro` atomically). Even without full cross-process undo stacks, sidecar before-image snapshots make undo after a one-shot CLI process straightforward because the project is now split into per-cell files.

---

### CLI-06 — Implementation config-patch and invalidation rules diverge across CLI, MCP, and GUI
`P1` · **Effort:** Med · **Tags:** Parity, RTL-to-GDS automation

**Evidence**
Note: CLI `--pin` **merging** vs MCP `pins` **replacing** is an intentional, documented difference (`docs/user/automation/cli.md:380-390`, `docs/user/automation/mcp.md` `pins` section) and is *not* listed as a bug. The divergences below are undocumented traps or bugs:

- **CLI `--macro` appends duplicates instead of upserting:** `applyImplementationMacroOptions` calls `applyImplementationMacroUpdates` (`src/openvlsi-cli/main.cpp:578-581`, `:636-648`) which appends to `config.macros` without replacing an existing entry for the same `cell` (`src/openvlsilib/implementation.cpp:1101-1106`). On `implementation-update`, `config` starts as a copy of the run's existing macros, and `validateImplementationConfig` rejects duplicate macro `cell`s (`implementation.cpp:1401-1408`). Thus moving macro `sram` via `implementation-update p r --macro sram,1000,2000` fails with "Duplicate macro placement for cell" unless `--clear-macros` and all other macros are re-listed. Meanwhile `--pin` in the same file **does** upsert by pin name (`implementation.cpp:1085-1092`).
- **CLI `--source` / `--source-cell` are append-only with no clear option:** `--source` does `config.sources.emplace_back` (`src/openvlsi-cli/main.cpp:598-599`) and `--source-cell` does `push_back` (`:600-601`), with no `--clear-sources` or `--clear-source-cells` (unlike `--clear-pins`, `--clear-macros`, `--clear-die-area`). MCP `sources`/`source_cells` clear then replace (`src/openvlsi-mcp/main.cpp:1695-1717`; passing `sources: []` empties them), and Python exposes replacing properties (`src/openvlsipy/module.cpp:658-659`). A CLI user who adds a wrong `.v` path cannot remove it without recreating the run — and Yosys then sees duplicate modules.
- **No-op updates wipe checkpoints in CLI and MCP, but not GUI:** GUI compares `implementationConfigHash` and returns without touching checkpoints when nothing changed. CLI `implementation-update` (`cli/main.cpp:3607-3617`) and MCP `implementation_update` (`main.cpp:4975-4984`) unconditionally call `updateImplementationConfig` (`src/openvlsilib/implementation_openroad.cpp:686-720`), which resets stages from `invalidateFrom` (default `elaboration`) to `pending`, clears `artifacts`, and resets `run.resultLayout = 0` (`:718`).
- **Minimum invalidation stage for pins/macros is computed only in GUI:** GUI promotes `invalidateFrom` to `floorplan` when pins changed. Core `updateImplementationConfig` (`implementation_openroad.cpp:693-715`) trusts the caller's `invalidateFrom` blindly:
  - `implementation_update` with changed `pins` and `from: "placement"` leaves `floorplan` marked `succeeded` even though floorplan applies pin constraints (`core.hpp:410` stage order has `floorplan` before `placement`).
  - Omitting `from` uses default `elaboration` — needlessly invalidating synthesis on a pin-only edit, forcing docs to repeatedly remind agents to manually pass `from="floorplan"`.
- **Invalid timeout overrides bypass validation:** `implementation-run --timeout 0` (`cli/main.cpp:3717`) and MCP `timeout_seconds <= 0` (`main.cpp:5083`) bypass `validateImplementationConfig` (`timeoutSeconds < 1` check at `implementation.cpp:1393-1394`) and silently fall back to 3600 s.

**Recommendation**
- Move config-patch semantics into one core function `applyImplementationConfigPatch(ImplementationConfig&, const ImplementationConfigPatch&)` using explicit tri-state patch fields (unset / set / clear):
  - CLI `--macro` upserts by `macro.cell` to match `--pin` (add `--replace-macros` for explicit whole-list replacement, and document both).
  - Add `--clear-sources` and `--clear-source-cells` (or `--replace-sources`) to CLI `implementation-update` and document how `sources`/`source_cells` combine with `--clear-*`.
- Move both **`implementationConfigHash` no-op detection** and **`diffInvalidationStage(oldConfig, newConfig)` minimum-stage computation** inside core `updateImplementationConfig`:
  - compute minimum invalidation stage from what actually changed (`top`/`sources`/`sourceCells`/`sdc` → synthesis/elaboration appropriately; `pins`/`macros`/`dieArea`/`coreArea` → `floorplan`), taking `min(requestedFrom, computedMin)` only in stage order; never leave an upstream stage `succeeded` with stale constraints.
  - if new config equals old config (canonical hash comparison), do not invalidate any checkpoints and return `changed: false` in CLI/MCP (unless explicit `force_invalidate: true` is passed to force a clean re-run). Document `force_invalidate` for users who want to rerun without editing settings.
- Run `validateImplementationConfig` on effective per-invocation timeout overrides too (or reject non-positive timeouts with a clear error instead of silently substituting 3600 s), and return `{changed: bool, invalidated_from: stage, ...}` from update tools.

---

### CLI-07 — `openvlsi-pkg` CLI is bare, inconsistent in format, missing from parity checks, and split from GUI package settings
`P1` · **Effort:** Med · **Tags:** Package manager, PDK onboarding, parity

**Evidence**
- **`openvlsi-pkg` is minimal and format-inconsistent** (`src/openvlsi-pkg/main.cpp`, 84 lines total):
  - `--help` prints a single line: `Usage: openvlsi-pkg <manifest|hash|install|resolve|verify|pdk-build> ...` (`:11-14`) with no argument syntax. Wrong argument counts for known subcommands throw a generic `"Invalid package-manager command or arguments"`.
  - Output formats mix plain text and JSON: `manifest` prints plain lines (`<name> <version>`, `capability: ...` `:20-22`), `install` prints `installed X in Y` (`:46`), `resolve` prints `wrote openvlsi.lock` (`:68`), while `pdk-build` prints JSON (`:30-36`).
  - Positional `<repository>` **flips meaning** between commands: destination local install directory in `install <repository> <name> <version> <git-url> [revision]` (`:43-47`) versus source package-index repository in `resolve` (`:49-50`) and `verify` (`:71-72`). `resolve` also requires positional `<openvlsi-version>` (`argv[3]`, `:66`) that users must look up manually.
  - There is no `openvlsi-pkg list` / `search` / `info` and no `openvlsi-pkg install <name>[@version]` that installs from a default index into the default user package root — to install a named PDK from the terminal you must supply its repository path, package name, version, and git URL by hand.
- **Duplication and missing parity coverage:**
  - `pdk-build` is implemented twice with identical JSON in `openvlsi-pkg` (`main.cpp:25-38`) and `openvlsi-cli pdk-build` (`src/openvlsi-cli/main.cpp:1611-1623`).
  - `openvlsi-pkg` is absent from `tests/docs_parity_test.py` and from `docs/developer/capabilities.md` columns (`Operation, Core, GUI, CLI, MCP, Python`). The matrix row `Package discovery, install, and lockfiles` lists CLI = `Core API` — stale even though both `openvlsi-pkg` and `openvlsi-cli pdk-build` exist.
- **Package root configuration split between Qt GUI and core:** GUI package directory and index path settings are stored in Qt `QSettings` (`packages/localRepository`, `packages/indexDirectory` in `src/openvlsi/package_ui.cpp:252-264`), while core PDK/package discovery (`src/openvlsilib/pdk.cpp:575-586`) only reads environment variables `OPENVLSI_PACKAGE_ROOT` / `OPENVLSI_PACKAGE_ROOTS` or defaults to `~/.openvlsi/packages`. A user who sets a custom package repository folder in the GUI installs a PDK there and sees it in the GUI, while external `openvlsi-mcp` (launched by an agent without GUI env vars) and `openvlsi-cli` report the PDK missing. Default index URL is also hardcoded in GUI-only `package_ui.cpp:250` (`"https://github.com/ldapx/ice-packages.git"` — reachable today, but legacy `ice-` repo name under a personal account rather than a central OpenVLSI config).
- **Lockfile disconnected from project lifecycle:** `openvlsi-pkg resolve` writes `openvlsi.lock` in cwd, but project dependencies live in `project.ovpro` `package_dependencies` and `Project::save`/load validation does not verify lockfile hashes or pin versions. `docs/developer/architecture.md` itself notes project lockfile recording is still future work, and `docs/user/shared/packages.md` notes project trust `"does not pin a package version; use the package index and lockfile when you need version/hash pinning"` — yet there is no CLI workflow tying a project's dependencies to a lockfile inside the project directory.
- **Git error messages drop root causes:** `installGitPackage` / `cloneIndex` / `updateIndex` failures throw `ProjectError` with only `"Git clone failed for: <url>"` or `"Unable to clone package index"` without appending git's stderr/`logTail` (`src/openvlsilib/packages.cpp:551-554`, `:708-710`, `:733-734`), hiding auth, offline, proxy, or merge-conflict reasons.

**Recommendation**
- Consolidate package operations onto `openvlsilib` core services and expose them through **consistent JSON commands** (either extend `openvlsi-cli` with `package-list`, `package-search`, `package-info`, `package-install`, `package-uninstall`, `package-update`, `package-resolve`, `package-verify`, `package-lock` while keeping `openvlsi-pkg` as a thin JSON-compatible alias, or make `openvlsi-pkg` fully JSON, complete in `--help`, and included in `docs_parity_test.py` and `capabilities.md` — unifying into `openvlsi-cli package-*` reduces executable sprawl and gets MCP/parity infrastructure for free).
- Provide `package-search [query]` and `package-install <name>[@version] [--project <dir>] [--index <url-or-path>]` defaulting to the configured index and user package root, with `--project` also recording the dependency (and pinned hash) in `project.ovpro` so project dependencies and installed packages cannot silently drift. Add `package-resolve <project>` writing `openvlsi.lock` **inside the project root** and verifying it on `project-validate` / `Project::validate` (`package.lock.mismatch` warning or error when installed hashes differ).
- Move package roots and default index URL into **one shared core configuration** (for example `~/.config/openvlsi/config.toml` or `~/.openvlsi/config.toml`, overridable by `OPENVLSI_PACKAGE_ROOT(S)` and a `--package-root` flag with clearly documented precedence) read by GUI, `openvlsi-cli`, `openvlsi-mcp`, and `openvlsipy`. Migrate/sync GUI `QSettings` package paths to it, and move the default index URL constant into `openvlsilib` (pointing at the canonical organization index URL once decided, with legacy URL fallback).
- Append `logTail` (last few KB of stderr) to thrown git `ProjectError` messages across `packages.cpp` so agents and users see why `git` failed immediately. Update the capability matrix `Package discovery, install, and lockfiles` row to name the real CLI/MCP surfaces.
---

## 4. Desktop GUI and Onboarding UX

The GUI has strong bones (a single core model, configurable shortcuts, cross-probing, and async implementation stages), but many everyday paths still run heavy work synchronously on the UI thread, hide diagnostics behind modals or placeholders, or lose state. Data-loss items (`DS-02`, `DS-03`, `DS-05`) and undo mechanics (`GUI-08`) directly affect GUI users as much as reliability.

### GUI-01 — Simulations, experiments, LVS, PEX, and report runs freeze the GUI without progress, cancel, or re-entry guards
`P1` · **Effort:** Med · **Tags:** GUI responsiveness, simulations, experiments

**Evidence** (in `src/openvlsi/app_window.cpp` on `HEAD` unless noted)
- **`runSimulation` runs synchronously on the Qt GUI thread:** it calls `openvlsi::SimulationRunner().run(request, timeout, cb)` directly (`:11942`) with a hardcoded 10 s timeout (120 s mixed — and `DS-10` shows that timeout then wipes the finished waveforms).
  - Progress callback only calls `logMessage` → spdlog `QtMessageSink` → `Qt::QueuedConnection` (`src/openvlsi/app_widgets.cpp` `QtMessageSink`), so progress messages sit in the Qt event queue and appear **only after the run finishes**.
  - No `ActivityPanel::startJob` entry is created for simulations (Jobs integration exists for implementation runs via `startJob` at `app_window.cpp:10297` on `HEAD`), no Cancel button exists, and `simulationRunButton_` is never disabled during the run.
  - The Run button lives on the Properties page, which `runSimulation` immediately hides by switching to the Graphs tab — whose toolbar has no Run/Cancel controls. Global `F6` has **no running/re-entrancy guard**, so an impatient user pressing `F6` again queues another full freeze.
  - Status bar always says `"Simulation finished"` or `"Simulation stored: …"` (`:12023-12024`) even when `result.state` is `failed` or `timed_out`.
  - On rerun with existing populated signals, only `graphTabs_->currentWidget()` gets `setResult`, skipping `applySimulationResultToGraphTabs` (`:12019` area) — so **other open graph tabs keep displaying old waveforms** from a previous parameter set.
- **Experiment / corners / Monte Carlo modal blocks indefinitely:** `src/openvlsi/simulation_experiment_ui.cpp:516-530` disables only `runButton_`, pumps `QApplication::processEvents()` once, and calls `runSimulationExperiment` synchronously on the GUI thread with `{}` progress callback (`:524`) and 60 s **per-point** timeout. Monte Carlo sample count allows up to **100,000** (`:212`) multiplied by corners × sweeps — thousands of simulations with a frozen modal dialog whose Close/OK buttons appear dead. Results table (`:563-585`) never displays `point.result.error` for failed points, showing `"failed"` with no reason.
- **LVS and PEX are synchronous on the GUI thread too:** `openvlsi::runLvs` called directly (`app_window.cpp:12807`) and `openvlsi::runPex` inside `project_->execute` (`:12888`), with no running guards.

**Impact**
Clicking Run on a medium analog or mixed-signal schematic beachballs the entire window, shows no Jobs progress, cannot be cancelled, lies in the status bar on failure, and leaves stale traces in non-active tabs. Experiment sweeps can freeze the modal window for hours.

**Recommendation**
- Run simulations, LVS, and PEX via a persistent `SimulationRunner`/worker job (or `QProcess` calling `openvlsi-cli simulation-run` — sharing one execution path with CLI also fixes metadata drift) on a worker thread with `ProcessCancellation` and queued `QMetaObject::invokeMethod` progress callbacks.
- Register every run in the **Jobs** tab (`ActivityPanel::startJob`) with a working **Cancel** action, turn the Run button into Cancel while active, guard `runSimulation`/`runLvs`/`runPex`/global `F6` with `if (simulationRunning_) return;`, and expose Run/Cancel controls on the Graphs tab as well as Properties.
- On completion, always refresh all graph tabs (`applySimulationResultToGraphTabs`) and set honest status bar text (`"Simulation succeeded"` vs `"Simulation failed — see Messages"`).
- Run `runSimulationExperiment` asynchronously with its `progress` callback driving a modal progress bar (`"Point k/N: <variant>"`), wire Cancel to a cancellation flag checked between points (and into simulation cancel), make Close act as Cancel-and-wait while running, and add an **Error / summary** column (or tooltip + double-click to open log) populated from `point.result.error`.

---

### GUI-02 — PCell previews and procedural layout regeneration block the UI and hide their own output
`P1` · **Effort:** Med · **Tags:** Layout devices, procedural layouts, iteration loop

**Evidence**
- **PCell generation spawns synchronous Python on the UI thread:**
  - `src/openvlsi/layout_devices.cpp:565-584` runs `QProcess` with `waitForStarted(5000)` and `waitForFinished(60000)` — up to 60 s blocking per call.
  - It runs on list selection changes: Placement dialog `updateSelection` (`layout_devices.cpp:716-717`, `:879-891`) and side Devices panel `notifySelection` (`:980-984`, `:1156-1165` → `ensureDeviceGeometry` `:1137-1154`). Pressing Down-arrow through 10 PCells spawns 10 Python processes that import PDK libraries on every keystroke.
  - **Dialog parameters don't drive the preview:** the Placement dialog's `parameters_` table (`layout_devices.cpp:699-705`) has **no `itemChanged` connection** — `updateSelection` uses defaults/`initialValue` (`:884-888`), so editing `width` in the dialog never updates the preview before placing the device.
  - Side-panel generator failure (`ensureDeviceGeometry` returning false at `:1147-1148`) is ignored by `notifySelection` — **silent failure with zero feedback**.
  - Properties panel parameter edits also spawn synchronous Python with `WaitCursorGuard` (`app_window.cpp:9290` and `:9370` on `HEAD`), and on failure pop a modal warning and revert the user's input (`refreshLayoutProperties`), with no pre-validation of values.
- **Procedural layout editor is a blind script box:**
  - GUI `regenerateProceduralLayout` (`app_window.cpp:3921-3944` on `HEAD`) runs `openvlsi::regenerateProceduralLayout` synchronously on the GUI thread inside `project_->execute` (default timeout 60 s, no cancellation token in core `runProcess` at `src/openvlsilib/procedural_layout.cpp:1430` on `HEAD`).
  - Core populates `run.log`, `layoutQuality`, `layoutPlan`, and `layoutReview` (`procedural_layout.cpp:1431` on `HEAD`), but GUI `regenerateProceduralLayout` **never reads `run.log` or the quality/review objects** — Python `print()` debugging and layout reports vanish. Failures go to `qWarning()` and a modal `QMessageBox::critical` rather than the Messages tab.
  - `ProceduralLayoutEditor` (`src/openvlsi/procedural_layout.cpp:19-70`) is just a Regenerate button, a parameters table, and a `QPlainTextEdit` — no runner console and no canvas preview. After regeneration succeeds, the view stack stays on the script page (`app_window.cpp:4219` on `HEAD` region) so users must hunt down the generated child cell in Hierarchy to see whether their edit did anything.

**Impact**
Iterating on a PCell or procedural layout — OpenVLSI's flagship automation strength — has a slow, frustrating loop: UI stalls per click or per character, preview ignores parameter edits, `print()` output is invisible, and checking geometry requires tree hunting.

**Recommendation**
- Run PCell geometry generation asynchronously in a worker (or a **persistent Python worker process** that imports PDK libraries once and serves generation requests over JSON-RPC/stdin — cutting per-run interpreter + import startup from seconds to milliseconds), keyed by `(device, paramsHash)` with cancellation/debouncing (300–500 ms) of superseded requests and a `"Generating…"` placeholder in the preview.
- Wire the Placement dialog `parameters_` `itemChanged` (with debounce) to parameter-preview refresh and pass edited parameter values into `generateLayoutDeviceGeometry`; validate values before spawning Python. Surface generator stderr/traceback inline in a small preview footer label or Messages tab instead of modal popups or silent reverts. Cache generated geometry per `(device, paramsHash)` so flipping back through list items is instant.
- Rebuild `ProceduralLayoutEditor` as a **splitter workspace**: script editor + parameters on one side, live generated-cell layout preview on the other (reuse existing layout preview/render components), and a collapsible **Runner output** console below showing `run.log`, Python tracebacks, and `layout_review`/`layout_quality` summary badges.
- Run regeneration asynchronously (background `QProcess`/thread with `ProcessCancellation` and Jobs Cancel), append full errors/logs to the Messages tab, and either show the live preview alongside code or switch the preview pane to the newly generated cell automatically.

---

### GUI-03 — Timing reports, run import, `dot` graphs, DEF previews, and GDS/OASIS dialogs block the UI with modal chains
`P1` · **Effort:** Med · **Tags:** RTL-to-GDS GUI, GDS/OASIS, responsiveness

**Evidence**
- **Timing report (`openroad` STA):** callback (`src/openvlsi/app_window.cpp:14754` on `HEAD`) calls `timingReport` synchronously → `src/openvlsi/implementation_ui.cpp:2699-2708` runs `openroad` via a stack `QProcess` with `waitForFinished(180000)` — **up to 3 minutes** on the GUI thread with only a wait cursor and no Cancel.
- **Import final as device:** click handler (`implementation_ui.cpp:3098-3109`) calls `importLayout` synchronously → `:2741-2749` `waitForFinished(120000)` (2 min) on the GUI thread, plus synchronous project save beforehand.
- **Show Run Graph (`graphviz dot`):** `ImplementationPage::showRunGraph` runs `runGraph(..., true)` twice on the GUI thread (`implementation_ui.cpp:4950-4951`); `runGraph` (`:1861-1867`) runs `dot` synchronously with `waitForFinished(60000 / 300000)` — up to 5 min each.
- **Stage preview DEF fallback:** `requestStagePreview` runs `stagePreview(stage)` inline on the GUI thread whenever ODB/helper is unavailable (`implementation_ui.cpp:2294-2296` — always on builds without the OpenROAD helper, which includes official release builds per `BLD-04`), synchronously importing DEF and parsing route guides (`:2227-2241`) and sometimes blocking `waitForFinished(120000)` (`:2161-2166`).
- **GDS/OASIS import and export modal chains:**
  - Import (`app_window.cpp:3048` region on `HEAD`) chains four modal dialogs: file picker → `QInputDialog::getInt` raw port-label layer number (`-1` to `65535` spinbox with no layer names) → `QInputDialog::getText` top cell → modal warning listing all warnings; runs `importStream` synchronously on the GUI thread and **replaces the entire project** (`setProject`, clearing `projectPath_`) instead of offering to import into the current project.
  - Export (`app_window.cpp:3089` region on `HEAD`) chains save-file dialog → Yes/No modal `Flatten instance hierarchy…?` → synchronous `exportStream` on GUI thread. It exports `activeLayoutId_` falling back to `layoutCells.begin()` with no top-cell selector — so with an active procedural layout it can silently export whichever layout cell happens to be first in the map instead of what the user is looking at.

**Recommendation**
- Move `timingReport` and `importLayout` onto the existing async `QProcess` + Jobs + `busy()` pattern already proven in `ImplementationUiController` (`implementation_ui.cpp:2784-2875`), with Cancel and buttons disabled in flight.
- Run `dot` asynchronously on a background process/thread with caching keyed by run graph inputs and reasonable timeout (e.g., 30 s), and run DEF fallback parsing/stage-model building in `QThreadPool` with generation-token invalidation so stale results never overwrite newer selections.
- Replace `QInputDialog` chains with single `LayoutImportDialog` / `LayoutExportDialog` forms:
  - **Import:** top-cell combo pre-populated by a fast GDS/OASIS header scan, port-label layer combo showing discovered layer numbers/names, option `"Import into current project"` vs `"Create new project"`, and an inline collapsible warnings summary box (no trailing warning popup).
  - **Export:** explicit top-cell selector defaulting to the active layout or active procedural's `generatedCell`, flatten checkbox in the same dialog, and async export with progress and Cancel.

---

### GUI-04 — Package Manager clones all submodules without timeout on the GUI thread and hides git errors
`P1` · **Effort:** Med · **Tags:** Package manager UX, first-run onboarding

**Evidence**
- `PackageManagerDialog` schedules `refreshIndex(true)` via `QTimer::singleShot(0)` automatically on first open when no index exists (`src/openvlsi/package_ui.cpp:458-463`) — **inside modal `dialog.exec()`**.
- `refreshIndex` (`package_ui.cpp:487-510`) calls `PackageManager::cloneIndex` and `updateIndex` synchronously on the GUI thread after one `processEvents(ExcludeUserInputEvents)`. `installRepository` (`:764-776`) and `MissingPackagesDialog::installAll` (`:186-211`) likewise run git installs synchronously.
- Core `cloneIndex` runs `git clone --depth 1 --recurse-submodules --shallow-submodules` (`src/openvlsilib/packages.cpp:698`) and `updateIndex` runs `git pull` + `git submodule update --init --recursive` (`:729`). With `--recurse-submodules` on an index whose submodules are package repos (such as full PDKs with model/submodule payloads), refreshing the index tries to fetch **every package repository**, not just index metadata.
- Those `runProcess` calls have default `timeoutSeconds = 0` = **no timeout** (`include/openvlsilib/process.hpp:34-35`) and no cancellation. On a stalled connection, opening Project → Manage Packages hangs forever with a dead dialog.
- On failure, thrown errors discard git stderr (`"Git clone failed for: <url>"`, `"Unable to clone package index: <url>"` — `packages.cpp:551-554`, `:708-710`, `:733-734`; cross-ref CLI-07).
- Project open itself can run package installation synchronously: `ensureProjectPackages` → `installMissingPackages` (`app_window.cpp:2092` on `HEAD`, invoked from `setProject`) runs on the UI thread when a project declares missing packages.

**Impact**
A brand-new user's first click into Package Manager freezes the app while cloning a recursive tree of PDK repositories with no progress bar, no Cancel, no timeout, and — on failure — an opaque message with no git reason.

**Recommendation**
- Clone index metadata shallowly **without `--recurse-submodules`** during `refreshIndex` (`git clone --depth 1 --filter=blob:none` or plain shallow clone of the index listing), and fetch package repositories/submodules **lazily only when a specific package is installed**. Ensure `installGitPackage` itself does clone with `--recurse-submodules` when package contents live in submodules.
- Run all index refreshes, installs, and missing-project-package installations asynchronously (`QProcess` git with `--progress` or worker `runProcess` with bounded timeout and `ProcessCancellation`), stream git progress into a log/status pane in `PackageManagerDialog`, disable actions while a task runs, and wire a Cancel button that actually kills the git process group.
- Append `logTail` (git stderr) to every thrown git `ProjectError` (`packages.cpp`) so offline/auth/proxy failures are self-explanatory.
- **First-run PDK onboarding polish:** on first launch with zero installed PDKs, show an inviting Startup view card — `"No PDK packages installed yet"` with buttons to browse/install the curated open PDKs (`sky130`, `ihp.sg13g2`, `gf180mcu`) with one click and track download/verification progress, followed by automatic `doctor`/`pdk-info --probe` verification. Today new users land on a schematic palette of generic transistors that fail in ngspice (see GUI-05) unless they already know they must install a PDK package first.

---

### GUI-05 — Inspector "Diagnostics" tab is a hardcoded placeholder and Validate Project misses schematic faults
`P1` · **Effort:** Low-Med · **Tags:** Diagnostics, schematic validation, onboarding

**Evidence**
- `DiagnosticsPanel` (`src/openvlsi/app_widgets.cpp:186-193`, `src/openvlsi/app_widgets.hpp:49-52`) builds a static `QListWidget` containing the single literal string **`"No diagnostics"`** and has **no methods or member pointers to update its content**. It is permanently added to the main right-hand Inspector dock (`src/openvlsi/app_window.cpp:14727` on `HEAD` `new DiagnosticsPanel`).
- `Project > Validate Project` (`app_window.cpp:14682` on `HEAD` region) calls only `project_->project().validate()` — which checks structural/schema invariants (IDs, names, duplicate names, symbol refs, grid) and is *not* electrical/connectivity validation. On success it shows a brief status-bar message; on failure it pops a modal `QMessageBox::warning` truncated to the first 10 message strings with no object IDs or click-to-navigate.
- Core already has the electrical/connectivity checker `openvlsi::validateSchematic` (`include/openvlsilib/agent_api.hpp:65`, implemented in `src/openvlsilib/agent_api.cpp:470-551`): checks missing R/C/L/source values, missing transistor/diode `model`/`subckt`, duplicate net names, single-pin nets, and unconnected pins. It is used by `schematic_validate` for agents/CLI — and **never called from `src/openvlsi` GUI code at all** (verified: zero matches for `validateSchematic` in `src/openvlsi`).
- Related onboarding trap: the generic `NMOS` symbol declares no `model` parameter (`symbols/nmos.toml`), netlist generation emits bare model name `NMOS` (`src/openvlsilib/operations.cpp:3026-3047`), and simulation setup skips PDK model lines for the generic PDK (`src/openvlsilib/simulation.cpp:1648`) — so a new user placing a generic NMOS and pressing `F6` gets an opaque ngspice undefined-model failure instead of an upfront explanation that generic transistors need a real PDK or explicit model.

**Impact**
A user can wire a schematic with unconnected pins, single-pin nets, and missing values, click Validate Project, see "passed" and a Diagnostics panel permanently saying "No diagnostics", and then hit a failed ngspice run. Agents get `schematic_validate` diagnostics that GUI users never see — an interface experience gap in the opposite direction.

**Recommendation**
- Back `DiagnosticsPanel` with a real model (`QTreeView`/`QTableWidget` over a small view-model) aggregating:
  - `Project::validate()` diagnostics (structural),
  - `openvlsi::validateSchematic` per project schematic cell (with cell filter: active cell vs all schematics, run on project change / debounced timer rather than only on demand),
  - latest run/simulation parser diagnostics and DRC/LVS summary links.
  Show severity icons, a count badge on the tab label (e.g., `Diagnostics (3)`), and double-click (or single-click action button) to open the schematic and select/highlight the offending `instanceId`/`netId` on canvas.
- Run a fast pre-run preflight before `runSimulation` (and `simulation-run` GUI action) that surfaces blocking errors (unconnected essential pins, missing values/models) with a clear inline list and a **"Run anyway"** override for warnings. When the schematic uses `generic` PDK transistors with no model value, show a specific hint with a one-click action to install/select a real PDK package or set a device model.

---

### GUI-06 — Clicking a pin disconnects it and deletes nets; wires have no live preview and tiny hit targets
`P1` · **Effort:** Med · **Tags:** Schematic canvas, wiring ergonomics

**Evidence**
- **Release-to-disconnect behavior:** `mousePressEvent` on a pin sets `wireStart_ = item` (`src/openvlsi/schematic_canvas.cpp:524`). On `mouseReleaseEvent` (`:752-759`), `connected_` is called **only** when the release target `end` is a `"pin"` and `end != wireStart_`; otherwise (`end == wireStart_` — i.e., a plain click on a pin! — or releasing on empty canvas, a wire, or a label) it calls `disconnected_(wireStart_->data(1).toULongLong())` (`:758`).
- `disconnected_` in `DocumentWindow` (`src/openvlsi/app_window.cpp`, `"disconnect pin"` handler) runs `project_->execute` removing the pin from every net **and deleting any net left with fewer than 2 pins** — silently, with no prompt or status explanation.
- **No wire preview or click-to-wire:** during `wireStart_`, `mouseMoveEvent` only highlights candidate pins (`schematic_canvas.cpp:601`) — no rubber-band line from the start pin to the cursor is drawn, and there is no click-to-start → click-waypoint → click-to-finish wiring mode.
- **Tiny pin hit area when zoomed out:** pins are `QGraphicsEllipseItem(QRectF(-5, -5, 10, 10))` (`app_window.cpp:13864` on `HEAD`) with a non-cosmetic pen, hidden until the cursor is within a `12/zoom` scene radius, and `mousePressEvent` hit-tests via `itemAt(event->pos())` against the 10-scene-unit ellipse. At `zoom = 0.2`, the clickable ellipse is only **2 screen pixels wide** even when pin dots become visible.

**Impact**
Clicking a pin just to inspect it, or starting a wire and releasing on empty space to reposition or cancel, **disconnects the pin and can delete half a net** — one of the most destructive-feeling canvas interactions possible. Users zoomed out to see a circuit cannot click the tiny pins without zooming way back in.

**Recommendation**
- Implement an explicit, forgiving wiring state machine:
  - Press on pin starts a potential connection and draws a **live rubber-band / grid-jogged wire preview** to the cursor (custom `QGraphicsPathItem` in overlay Z-order, cosmetic 2 px pen).
  - Releasing on another pin completes `connected_`.
  - Releasing on empty canvas **never disconnects** — either places a wire stub/vertex for click-click wiring (Esc or clicking empty space again finishes/cancels cleanly) or cancels the pending wire. Never call `disconnected_` from a failed wire drag.
  - Only disconnect pins via an explicit action: context menu `"Disconnect Pin"`, selecting a pin/net and pressing Delete, or dragging a pin off a net with a clear modifier — all undoable and announced in the status bar / Messages.
- Give pins a screen-space hit area: custom `QGraphicsItem` subclass overriding `shape()` with a minimum ~12–16 screen-pixel radius (`std::max(sceneRadius, 8.0 / zoom_)`) or explicit pin-first proximity hit-testing before `itemAt` in `mousePressEvent`, plus `Qt::cosmetic` pen width. Support Esc at window level to cancel an in-progress wire drag.

---

### GUI-07 — `Ctrl+S` per-file save leaves project dirty and does nothing on Simulation or Implementation pages
`P1` · **Effort:** Low · **Tags:** GUI save model, dirty state

**Evidence**
- `saveCurrentFile()` (`src/openvlsi/app_window.cpp:2429` on `HEAD`) saves a single cell sidecar via `project_->project().saveCellFile(id)` and updates `savedSchematicSignatures_`/`savedLayoutSignatures_`, which clears the tab's `●` modified marker — **but never clears `ProjectSession::dirty_`** (only `ProjectSession::save` resets `dirty_ = false`, `src/openvlsilib/core.cpp:2859-2862`).
- `saveCurrentFile()` returns early with only a transient status-bar toast (`"No file is selected. Use File > Save Whole Project..."`) when the active page is Simulation Properties/Graphs (unless a report editor has focus) or Implementation — even though edits on the Simulation form call `project_->execute` and mark the project dirty.

**Impact**
Users press `Ctrl+S`, see the tab dot disappear, and believe everything is saved — yet `project_->dirty()` is still true (so watcher auto-reload takes the conflict-merge path instead of clean adoption and project close still warns or discards inconsistently). Pressing `Ctrl+S` after changing a simulation's stop time silently writes nothing to disk.

**Recommendation**
- Reconcile dirty state with reality: recompute project dirty status from unsaved changes across all sections (compare saved file signatures/baselines for schematics, layouts, simulations, layers/settings, scripts, and open editor buffers) or maintain per-section saved baselines in `ProjectSession` so `saveCellFile` clears the saved portion and `dirty()` reflects remaining dirty sections rather than one sticky boolean.
- Make `Ctrl+S` context-aware: on Simulation pages, commit pending form edits (`commitSimulationProperties()`) and save the active simulation's `.ovsim` sidecar (extend sidecar save support) or save the whole project; on Graphs/Implementation pages, save active dirty sidecars or whole project. Show a brief, non-modal `"Saved <cell>"` confirmation rather than refusing.

---

### GUI-08 — Undo/redo mixes parallel label-guessed stacks with `ProjectSession`, misroutes edits, wipes history, and grows unbounded
`P1` · **Effort:** Med (core path) / High (full diff-based history) · **Tags:** Undo/redo, data integrity, GUI state

**Evidence** (in `src/openvlsi/app_window.cpp` on `HEAD` unless noted)
- **Two competing histories:** GUI maintains parallel `SectionHistoryEntry` stacks storing full `openvlsi::Project` deep copies (`:12929` `struct SectionHistoryEntry`, unbounded `schematicHistory_` and `layoutHistory_` — unlike `ProjectSession`'s 256 cap at `src/openvlsilib/core.cpp:2801`). `historyScope` (`app_window.cpp:12934`) guesses which stack an entry belongs to by matching **English substrings in the label text** (`"layout"`, `"layer"`, `"pin"`, `"label"`, `"parameter"`, `"mov"`, `"delet"`, `"connect"`, `"pdk technology"`).
- **Concrete misroutes verified in source:**
  - `"add graph marker"` / `"clear graph markers"` (mutating `project.simulations`) match no keywords → `scope = 0`, consumed past by `syncSectionHistories` without entering either stack — so pressing section Undo **undoes an unrelated older schematic edit** instead of the marker.
  - `"rename graph label"` mutates `simulations` graph `signalLabels`, but contains `"label"` → classified as schematic scope; `restoreSectionHistory` restores only `schematicCells`, so `signalLabels` are never restored even though the history position moves.
  - `"activate PDK technology"` (mutating `packageDependencies`, `layers`, `grid`, and schematic cells) matches `"pdk technology"` → restores only `schematicCells`, leaving PDK layers, dependencies, and grid behind — a partially applied undo.
  - Anything on Simulation, Implementation, or Startup tabs is treated as layout scope by `undoCurrentSection` (around `:13014`).
- **Undo wipes global history and dirties clean state:** `restoreSectionHistory` (`:12987`) restores partial fields into a `Project` and calls `project_->replaceProject(std::move(restored))` with default `markDirty = true` — which resets `historyStates_` to one entry and clears labels (`core.cpp:2770-2772`) and sets `dirty_ = true`. One section Undo destroys global redo/undo, and undoing back to the exact saved state still marks the project modified.
- **Text edits bypass history and desync positions:** `onProceduralScriptEdited` (`:3955`), `onTextSchematicEdited` (`:3970`), and `setOnHdlTextEdited` (`:16038`) write directly into `project_` and call `markDirty()` without `project_->execute` — so `ProjectSession::undo` decrements `historyPosition_` without an entry for the script edit and restores an older snapshot (losing script text or reverting the wrong thing).
- **Performance and memory cost:** `ProjectSession::commitTransaction` deep-copies the full `Project` into `historyStates_` (`core.cpp:2796`, up to 256 copies — gigabytes on large PDK layouts) and compares `project_.serialize() != transactionSnapshot_->serialize()` (`:2792`), serializing the entire project JSON twice on every transaction (e.g., every drag commit). GUI section stacks have **no cap at all**.
- **Redo and History panel UX:** menu Redo is hardcoded `Ctrl+Y` with no `Ctrl+Shift+Z` / `QKeySequence::Redo`, and `ShortcutRegistry` supports only one sequence per action (`src/openvlsi/shortcuts.cpp:76,125-127`). History panel lists only entries `1..position`, hiding redoable future entries after an Undo, and parameter edits push one full-project entry per keystroke commit without coalescing.

**Recommendation**
- Use **one** authoritative undo stack in `ProjectSession` and present "Schematic", "Layout", and "Global" history panels as **filtered views over that single stack** (jumping to an earlier entry replays undo/redo of intervening commands in order — never `replaceProject` wiping history). Delete `SectionHistory` deep-copy stacks and `historyScope` label heuristics entirely.
- Make `ProjectSession` history memory-safe and fast: store per-transaction **before/after deltas or changed-sidecar snapshots** (`std::shared_ptr<const ...>` persistent shared pointers for unchanged cells so a full snapshot copies pointers, not deep cell maps — cheap and minimally invasive in C++!), and replace double full-JSON `serialize()` comparison with a transaction dirty flag set by mutating helpers. Cap stack depth at ~100 entries.
- Route script and HDL text edits through `ProjectSession` transactions with **time/coalescing grouping** (one history entry per typing burst, e.g., 500–800 ms pause or focus-out, committed via `beginTransaction`/`commitTransaction`), and coalesce consecutive parameter edits to the same `(instanceId, parameter)` within a short window. Undo must restore dirty state relative to the saved revision (track saved `historyPosition_` or content hash so undoing back to saved state sets `dirty_ = false`).
- Support multiple shortcuts per `QAction` (`setShortcuts` with both `QKeySequence::Redo` and `Ctrl+Shift+Z`), dynamic menu titles `"Undo <label>"` / `"Redo <label>"` with proper enabled states, and greyed-out future items in the History panel.

---

### GUI-09 — `SimulationPlot` `Shift+click` for Cursor B resets zoom instead (dead code), and markers snap to trace #0
`P1` · **Effort:** Low · **Tags:** Waveforms, plot interaction bug

**Evidence** (all in `src/openvlsi/simulation_plot.cpp`)
- Shift+left-press branch (`:404-409`) sets `boxZooming_ = true` and `boxZoomRect_ = QRectF(position, position)` and returns **without setting `dragStart_` and without setting `dragging_ = true`**.
- Box-zoom move computes `boxZoomRect_ = QRectF(dragStart_, position).normalized()` using the **stale `dragStart_`** from an earlier pan (or default `(0, 0)`).
- On release (`:471-474`), `if (boxZooming_) { applyBoxZoom(); return; }` executes **before** the cursor-placement branch. In `applyBoxZoom` (`:621-628`), a rectangle narrower than 5 px calls `resetView()`. Therefore:
  - Shift+clicking to set Cursor B **zooms the plot back out to full view**, and
  - `cursorB_ = value` at `:480-481` is **unreachable dead code**, contradicting both the plot tooltip (`:214-215` area) and header documentation (`src/openvlsi/simulation_plot.hpp:69-70`: `"Plain clicks set cursor A, Shift+click sets cursor B"`). (Right-click menu `"Set Cursor B Here"` is the only working way today.)
- `placeMarker` (`:592-611`) loops over `prepared_.traces` and `break`s on the first non-empty trace — so `"Add Marker Here"` **always attaches the marker to trace #0** regardless of cursor position or which trace the user clicked near.

**Impact**
Users trying to measure a switching edge with cursors A/B per the tooltip get their zoom reset every time they Shift+click, making two-cursor measurements nearly unusable. Shift+drag box-zoom draws rectangles from random old positions. Markers on multi-trace plots land on the wrong signal.

**Recommendation**
- Track gesture intent explicitly: on Shift+left-press set `dragStart_ = position` and a `pressModifiers_ = event->modifiers()` member and `pressMoved_ = false`; set `pressMoved_ = true` once movement exceeds the 4–5 px threshold.
- On release: if `pressModifiers_.testFlag(Qt::ShiftModifier)` and `!pressMoved_`, place Cursor B at `xAtPosition(position.x())` (keep zoom unchanged). Only call `applyBoxZoom()` for an actual Shift+drag (`pressMoved_ == true`). Add a UI/doctest interaction test via the UI test server (`simulation.cursor` state exists) or a small `QTest` for `simulation_plot` verifying Shift+click sets `cursorB` and `hasZoom()` is unchanged.
- In `placeMarker`, choose the visible trace minimizing `|yAtPosition(position.y()) - interpolatedValueAt(trace, x)|` and set the marker's `signal` and interpolated `y` from that trace (preferring a trace actually hit within a pixel tolerance, falling back to nearest).

---

### GUI-10 — Waveform plots lack CSV/image export, legend toggling, full readout, and cross-probing to schematic
`P1` · **Effort:** Med · **Tags:** Waveforms, analysis workflow

**Evidence**
- **No export anywhere:** `SimulationPlot` context menu (`src/openvlsi/simulation_plot.cpp:535-590`) offers only Reset Zoom, cursors, Marker mode, Add/Clear Markers, and Copy Cursor Readout. Graph toolbar buttons in `DocumentWindow` offer Add/Delete/Edit Graph, Grid, Waveform Analysis, Load VCD — no export action. Users cannot export CSV data for external analysis or PNG/SVG for design reviews (only external screenshots).
- **Legend chips only rename on double-click:** single-clicking a legend chip does nothing (`simulation_plot.cpp:358-363` double-click → Rename; `mousePressEvent` returns early outside `inTraceArea` at `:387-389`) — no way to hide a noisy trace, solo one signal, or highlight a trace by clicking its label.
- **Cursor readout hides most signals:** readout box caps at `maximum = cursorA_ && cursorB_ ? 4 : 6` traces (`simulation_plot.cpp:1449`) and prints `"+N more traces"` (`:1474-1475`) with no expand/scroll option, and formats numbers with `'g'` 6 significant digits (`:674`) rather than SI-suffixed values (`1.23 µs`, `45.2 mV`) or a clear scientific notation choice.
- **No waveform → schematic cross-probing:** `SimulationPlot` callbacks only cover label rename, Y rename, markers, and status text (`src/openvlsi/simulation_plot.hpp:53-62`). Clicking a trace `v(out)` or `i(v1)` or its legend entry never highlights the corresponding net or source on the schematic — even though OpenVLSI already highlights schematic nets on click/hover and cross-probes DRC/LVS.
- **FFT axis labels ignore units:** FFT Y-axis label is generic `"Magnitude"` or `"Magnitude (dB)"` (`simulation_plot.cpp:1033-1041`) even when mixing voltage and current traces (no `dBV`, `dBA`, reference level note, or V²/Hz density distinction for FFT of transient vs noise spectra).

**Recommendation**
- Add **Export CSV…**, **Export PNG…**, **Export SVG…**, and **Copy Image** to both the plot context menu and the graph toolbar/menu:
  - CSV: header with X column label/unit and one column per visible (or selected) trace in current view or raw SI values (option checkbox), rows decimated or full stored samples with option for cursor range only.
  - PNG/SVG: render via `QPainter` onto `QImage` / `QSvgGenerator` using the existing plot drawing routine (`QImage`/`grab` fast path for PNG).
- Make single-click on a legend chip toggle trace visibility (greyed-out chip style when hidden; Ctrl/Cmd+click or Shift+click for solo/highlight; double-click still renames or move rename to context menu so single/double don't conflict).
- Make cursor readout scrollable or collapsible per trace (pin hovered/selected traces at top, show all visible traces on expand) and format values with unit-aware SI suffixes (reuse unit formatting helper) with time unit on X readout (`t = 1.250 µs`).
- Add `setTraceActivatedCallback(std::function<void(const std::string &signal)>)` on `SimulationPlot`; in `DocumentWindow`, parse `v(node)` / bare node / `i(instance)` and highlight the matching net or symbol on `schematicCanvas_` (opening the relevant schematic cell tab without stealing keyboard focus on single click).
- Derive FFT/magnitude Y labels from trace units (voltage → `dBV` or `V`, current → `dBA` or `A`, mixed/derived → explicit label noting mixed units, with reference level `1 V` / `1 A` stated in tooltip) and label noise density axes as `V/√Hz` or `A/√Hz` when analysis is noise.

---

### GUI-11 — Numeric fields reject SI suffixes, silently round tiny values to zero, and revert invalid text without feedback
`P1` · **Effort:** Med · **Tags:** Data entry, units, forms

**Evidence**
- **Simulation stop/step spinboxes lose sub-nanosecond precision:** `stopTime_`/`stepTime_` are `QDoubleSpinBox` with `setRange(1e-12, 1e9)` and `setDecimals(9)` (`src/openvlsi/app_window.cpp:15548-15554` on `HEAD`). A transient `step = 1e-10` (100 ps) displays as `0.000000000` and on `editingFinished` re-parses to `0` and clamps to minimum `1e-12` — silently corrupting the value. Arrow step is always `1e-9`. Initial defaults are `stop = 1.0` (s) and `step = 0.01` (s) — unrealistic for IC transients (only HDL paths override defaults). `QDoubleSpinBox` also rejects `"10n"`, `"1u"`, `"100p"` input, and stop/step remain enabled on AC/DC/OP/noise/TF analyses where they are irrelevant or confusingly labeled.
- **Experiment and frequency spinboxes:** `src/openvlsi/simulation_experiment_ui.cpp:36-42,115-141` use fixed decimals such as 9 decimals on Hz AC/noise start/stop (`1 GHz` renders as `1000000000.000000000` with arrow step `1e-9 Hz`) and 15 decimals on `dcStep_` (`0.1` renders as `0.100000000000000`).
- **Plain `.toDouble()` rejects SPICE suffixes with modal popups:**
  - Sweep values `valueText.toDouble(&ok)` (`simulation_experiment_ui.cpp:426-435`) — `"0.5u, 1u, 2u"` sweep on transistor width fails with a modal warning.
  - Corner supply/parameter map `parseNumberMap` uses `.toDouble` (`simulation_experiment_ui.cpp:64-84`) — `kp=2u` or current `iload=1u` fails.
  - Graph axis limits use `toDouble(&ok)` (`app_window.cpp:11022` on `HEAD` region) — entering `1m` for `1 ms` limit pops a modal warning.
  - Marker X/Y table uses `.toDouble` (`src/openvlsi/waveform_analysis_ui.cpp:318-329`) and formats values in `precision(12)` scientific notation (`:46-50`), forcing users to re-type raw seconds.
- **Layout fields silently revert invalid text:** `properties_panel.cpp:889-897,964-970,1000-1006` uses `.toInt()` and resets widget text on invalid input with zero explanation; typed rectangle size regex accepts only unsigned integers `([0-9]{1,9})` (`src/openvlsi/layout_canvas.cpp:3852-3867`), rejecting negative offsets and decimal values.
- **Hardcoded DBU status label:** status bar label `new QLabel("DBU: 1 nm")` (`app_window.cpp:17599` on `HEAD`) is a literal with no member pointer — never updated when `project.units` says otherwise — and `Grid:` displays raw integer `project.grid` without units.
- Core already has **`openvlsi::parseSpiceQuantity`** (`src/openvlsilib/pdk.cpp:65`) for suffix parsing and a quantity formatter helper, neither wired into these widgets.

**Impact**
High-speed designers typing `100p` or `1e-10` can end up simulating with `1e-12` step without realizing it. Sweeps over PDK device widths (`0.5u, 1u`) throw modal errors. Users typing `0.5` or `2u` in layout fields see values silently snap back with no reason why.

**Recommendation**
- Build one reusable **`QuantityLineEdit`** (`QLineEdit` + validator + `setQuantity(double siOrDbu)`/`quantity()`):
  - parses via `openvlsi::parseSpiceQuantity` (`1u`, `10n`, `1k`, `10Meg`, `1m`, `100p`, scientific notation, and plain numbers),
  - formats on focus-out with clean SI suffixes (`1.00 µs` or `1u` consistently — pick engineering notation like `1u` for engineers, tooltip showing exact value in base units), and on focus-in shows a clean editable number (`1e-6` or `1u`) rather than 19-decimal noise,
  - marks invalid input with a red border and inline tooltip **as you type** — never popping modal warnings on commit or silently reverting without explanation.
- Use `QuantityLineEdit` (or unit-aware `QAbstractSpinBox` subclass accepting suffixes) for transient times/steps, AC/DC/noise fields, sweeps, corner parameter maps, graph limits, and marker coordinates. Choose step-arrow increments relative to current magnitude (or powers of ten) and give IC transient defaults sensible orders of magnitude (`stop` e.g. `10u` or from schematic context, `step` = `stop/1000`). Enable/show only the fields relevant to the selected analysis type (disable/hide stop/step on AC/OP/DC where not applicable).
- For layout fields, accept integer DBU or explicit unit strings (`10 nm`, `0.5 um`) converted via `project.units`, validate inline with a tooltip explaining valid range/grid, and make typed rectangle creation accept signed numbers where offsets are meant to be signed. Update the status bar DBU label from `project.units` (with member pointer) and show grid in nm/µm next to raw DBU.

---

### GUI-12 — Signal-pick mode gets stuck on Esc and drops silently on Space/P; global `P` hijacks list type-ahead; tooltips show stale shortcuts
`P2` · **Effort:** Low-Med · **Tags:** Tool modes, keyboard shortcuts

**Evidence**
- **Signal-pick Esc broken outside canvas:** `pickSimulationSignal` disables `toolEscapeShortcut_` (`src/openvlsi/app_window.cpp:10114-10115` on `HEAD`), which is the `Qt::WindowShortcut` Esc handler. Canvas `keyPressEvent` handles Esc for pick mode only while `schematicCanvas_` has focus (`src/openvlsi/schematic_canvas.cpp:824-831` area). If the user clicks Hierarchy, Symbols, or Properties and presses Esc, nothing happens.
- **Mode switches drop pick mode without firing its cancel callback:** `setPlaceSymbolMode(true)` / `setCommentMode(true)` set `signalPickMode_ = false` (`schematic_canvas.cpp:186-223`) and `setSignalPickMode(false)` never calls `signalPickCancelled_`. So pressing `Space` (select tool, `app_window.cpp:14863` on `HEAD` `selectSchematicTool`), `P` (place symbol), or Comment exits pick mode **silently** without running `cancelSimulationSignalPick()` — leaving the user on the Schematic page with no feedback. Clicking empty canvas during pick only emits `QApplication::beep()` with no status hint.
- **Global `P` hijacks type-ahead in lists:** `Place Device` shortcut is registered with `ShortcutScope::global` (`app_window.cpp:14572` on `HEAD` `"P"` in `addCommand`), which maps to `Qt::WindowShortcut` (`src/openvlsi/shortcuts.cpp:77-78`). Pressing `P` while focused in Hierarchy (`QTreeWidget`), Devices list, or a table fires Place Device (opening the symbol dialog) instead of jumping to items starting with `"P"`. Because global scope claims `P`, users also cannot assign `P` to a schematic-scoped action in the Keyboard Shortcuts dialog (`shortcuts.cpp:113-117`).
- **Rebinding shortcuts leaves stale tooltip text:** `ShortcutRegistry::setShortcut` only calls `action->setShortcut(sequence)` (`shortcuts.cpp:125-127`), while toolbar tooltips hardcode strings like `"(P)"`, `"(Shift+C)"`, `"(F)"`, `"(Shift+R)"` (`app_window.cpp` `placeSymbolTool` area ~`17065` and surrounding setup on `HEAD`).

**Recommendation**
- Centralize schematic tool mode transitions in `DocumentWindow` (`setActiveSchematicToolMode(Select | Place | Comment | SignalPick)`): all entry points (`Space`, `P`, Esc, Comment button, ribbon) call it, and switching away from `SignalPick` always invokes the proper cancel callback (`signalPickCancelled_`) and restores UI state cleanly.
- Keep window-level Esc active for signal pick (and active wire drawing) routed to cancel-pick/cancel-wire rather than disabling `toolEscapeShortcut_` — only let inline `QLineEdit` widgets consume Esc first when editing text. Show a **persistent status-bar mode indicator** (`Mode: Select signals (Esc to cancel)`) instead of a temporary `showMessage` toast that other messages overwrite, and show a status message (not just a beep) when clicking empty space in pick mode.
- Scope `P` Place Device to `ShortcutScope::schematic` on `schematicCanvas_` (consistent with the other single-letter device keys `R`, `X`, `C`), freeing `P` for list type-ahead everywhere else. Register `placeSymbolTool` in `ShortcutRegistry` with its canonical shortcut so the Shortcuts dialog shows its true scope and binding.
- Have `ShortcutRegistry` store base tooltip text and automatically append/update `(Shortcut)` in `toolTip()`/`statusTip()` whenever `setShortcut` runs (or update tooltips on a `shortcutsChanged` signal) so tooltips never lie after rebinding.

---

### GUI-13 — Tab switches share one viewport so target cells look blank, and layer visibility toggles pollute undo/dirty state
`P2` · **Effort:** Low-Med · **Tags:** Canvas navigation, layer panel

**Evidence**
- **One shared viewport across schematic tabs:** `SchematicCanvasImpl` holds a single `zoom_`, `centerScene_`, and `viewInitialized_` (`src/openvlsi/schematic_canvas.cpp:1355-1357`), fitting only once on `showEvent`. `activateSchematicTab` (`src/openvlsi/app_window.cpp:4027` on `HEAD`) calls `refreshSchematic()` (rebuilding scene items) without restoring a per-cell view or calling `fitToContent()` (`fitToContent` runs only from explicit Fit action `F` or UI test command).
- **Layout tabs similar:** `activateLayoutTab` (`app_window.cpp:4232` on `HEAD`) leaves `layoutViewInitialized_` true after first layout, so switching between two layout cells far apart in coordinates keeps the previous cell's zoom/pan and shows empty space.
- **Layer visibility changes pollute design undo and dirty flag:** layer visibility, group visibility, `"show only drawing layers"`, and show/hide-all run `project_->execute("toggle layer visibility", …)` (`app_window.cpp:15356` on `HEAD` and surrounding group handlers). These serialize `layer.visible` and set `dirty_ = true` (`core.cpp` `commitTransaction`), pushing full undo snapshots.

**Impact**
Opening `Schematic02` whose components are at `(2000, -1500)` after viewing `Schematic01` near the origin displays a seemingly **blank schematic** until the user happens to press `F` (undiscoverable to newcomers). Toggling layer eye icons to inspect geometry makes `Ctrl+Z` undo "hide layer" instead of the last wire edit and marks design files modified.

**Recommendation**
- Cache per-cell view state (`QHash<ObjectId, ViewState>` of `{zoom, centerScene}` for schematics and view transform for layouts): save on tab leave, restore on `activateSchematicTab`/`activateLayoutTab`, and call `fitToContent()` on first open of a cell with no saved viewport (even if `viewInitialized_` is true from a previously closed tab). Also fit on first open of a newly created project cell once items exist.
- Move layer visibility / only-drawing / solo-layer state to **view-only state** (canvas/panel state, optionally persisted in view-settings or `.ovlay` view metadata outside design history) so toggling an eye icon updates rendering immediately (`refreshLayout()` without `project_->execute`) and never creates design Undo entries or marks the project modified.

---

### GUI-14 — Startup links point to GitHub instead of published site/docs, and startup load errors hide details
`P2` · **Effort:** Low · **Tags:** First-run UX, links, polish

**Evidence**
- Startup view community links (`src/openvlsi/app_widgets.cpp:3438-3441` on `HEAD`, rendered at `:3542-3545`):
  - `"Manual"` → `https://github.com/openvlsi/openvlsi/tree/main/docs` (a raw GitHub directory listing rather than the published Sphinx documentation site `https://docs.openvlsi.org/` linked in README badges).
  - `"Website"` → `https://github.com/openvlsi/openvlsi` (the GitHub repository rather than `https://openvlsi.org/`).
  - URL constants are scattered as file-local `constexpr` strings rather than one shared product-URLs header (note `kDonationUrl` points to a personal sponsor page — verify that is still the intended destination).
- Startup command-line `--project` load failure (`src/openvlsi/main.cpp:57-61`) catches `ProjectError` and calls `window->showMessage("Unable to load project")` — dropping `error.what()` (which names the exact corrupt file, inventory mismatch, or missing package hint).

**Recommendation**
- Centralize canonical URLs in one small header (e.g., `src/openvlsilib/product_urls.hpp` or `src/openvlsi/brand.hpp`): `kWebsiteUrl = "https://openvlsi.org/"`, `kDocsUrl = "https://docs.openvlsi.org/"`, `kRepoUrl = "https://github.com/openvlsi/openvlsi"`, `kPackagesIndexUrl` (shared with package manager per CLI-07). Point Startup `"Manual"` to `kDocsUrl` (optionally linking directly to getting-started: `https://docs.openvlsi.org/user/start/getting-started.html`) and `"Website"` to `kWebsiteUrl`. Also point GUI Help → Documentation/manual menu items to `kDocsUrl` (search `tree/main/docs` to catch all occurrences).
- Pass `QString::fromStdString(error.what())` into the startup load-failure dialog/status message (with `error.code()`) so users see why their project failed to open.

---

## 5. Python API (`openvlsipy`) UX

Python bindings exist and cover layout builders, implementation runs, LVS/PEX/DRC helpers, and simulation metrics, but interactive discovery and basic error handling are rough for both humans and agents writing Python scripts or notebooks.

### PY-01 — `openvlsipy` silently drops `sim` and `pcells` when `python/` is not on `PYTHONPATH`
`P1` · **Effort:** Low-Med · **Tags:** Python packaging, imports

**Evidence**
- `openvlsipy` is built as a bare extension file `openvlsipy.so` (not a package). At the end of `NB_MODULE`, it calls `nb::module_::import_("openvlsipy_pcells")` and `nb::module_::import_("openvlsipy_sim")` — **top-level module imports** — inside a try/catch that **swallows `nb::python_error`** (`src/openvlsipy/module.cpp:1842-1857` area).
- Verified live: with **only** `build/linux/x86_64/release` on `PYTHONPATH`, `import openvlsipy` succeeds but `hasattr(openvlsipy, "sim")` is `False` and `hasattr(openvlsipy, "pcells")` is `False`, so documented `from openvlsipy import sim` and `from openvlsipy import pcells` raise `ImportError`.
- Tests never catch this because `tests/_support.py` `add_build_paths` always adds **both** `build_dir` and `REPO_ROOT / "python"` to `sys.path` (`tests/_support.py:127-138`).
- Docs mention the `python/` `PYTHONPATH` caveat for `pcells` (`docs/user/automation/python.md:114-116`) but omit it for `sim` (`:313-315` claims `openvlsipy.sim` is available when the extension is built).

**Impact**
Users or agents who add only the build output directory to `PYTHONPATH` (the natural assumption when `import openvlsipy` works) find `openvlsipy.sim` missing at call time with no explanation, while `import openvlsipy` succeeded silently.

**Recommendation**
- Ship a real Python package `openvlsipy/` containing the extension (renamed `openvlsipy/_openvlsipy.so` or `_core.so`) plus bundled `sim.py` and `pcells.py`, with `openvlsipy/__init__.py` doing `from ._core import *` and `from . import sim, pcells`. Ensure xmake `add_installfiles`/packaging and build-tree staging copy `sim.py`/`pcells.py` alongside the extension so one `PYTHONPATH` entry (build output dir or installed package dir) works.
- Alternatively or additionally, embed the pure-Python helper sources as string literals compiled into `module.cpp` and register them via `PyModule_Create` / `nb::module_` submodules (`openvlsipy.sim`, `openvlsipy.pcells` with `sys.modules["openvlsipy.sim"]` registered) so there is **no filesystem `PYTHONPATH` dependency at all**.
- Never silently swallow import errors on helpers shipped as part of the module — if an internal helper fails to import due to a real bug, raise/warn loudly with the underlying `ImportError` text. Update `tests/_support.py` and docs to test the realistic single-path import (and add a CI test that imports from a clean directory with only the build output path on `sys.path`).

---

### PY-02 — Python exceptions lose `ProjectError.code`, and `Project.validate()` returns an inverted-sense `int`
`P1` · **Effort:** Low-Med · **Tags:** Python exceptions, error codes, `validate()`

**Evidence**
- `src/openvlsipy/module.cpp` never calls `nb::register_exception` for `ProjectError` (nor registers any custom exception). Core `ProjectError` (`include/openvlsilib/core.hpp:27-34`) carries a structured `code()` separate from `what()`, but Python callers receive a plain `RuntimeError` with **no `code` attribute** — verified live: `p.schematic_cell("missing")` raises `RuntimeError('Schematic does not exist: missing')` with `getattr(e, "code", None) == None`.
- `Project.validate` is bound as a lambda returning `project.validate().size()` — an **`int` count of diagnostics including warnings** (`module.cpp:1555-1556`, with `Project.diagnostics` bound separately). Verified live: `type(p.validate())` is `int` and clean projects return `0`. Thus `if p.validate():` executes when the project is **invalid or has warnings** and skips when clean — the exact opposite of Python's `validate() -> bool` convention — and warnings (non-fatal after DS-01 is fixed) count as invalid.
- Mixed error conventions across sibling methods: `run_implementation` returns a result struct with `.success` on stage failure while `import_implementation_layout` throws. `implementation_top_level_pins` requires numeric `ObjectId` (`module.cpp:1545-1553`) whereas `implementation_run(name)` accepts a name (`:1488-1495`).

**Impact**
Python agents cannot write idiomatic recovery code such as `except openvlsipy.ProjectError as e: if e.code == "project.changed": ...` — they must regex English message strings. Scripts checking `if not p.validate(): abort()` or `if p.validate(): print("ok")` invert pass/fail behavior. Once DS-01 makes warnings non-fatal on save, `p.validate() > 0` would be true on perfectly saveable projects with advisory warnings.

**Recommendation**
- Register `openvlsipy.ProjectError` (subclassing `RuntimeError` for backward compatibility) via `nb::register_exception<openvlsi::ProjectError>(...)` plus a custom `nb::exception_translator` (or wrapper exception type) that attaches a read-only `.code` string attribute (and `.diagnostics` list where available) to the Python exception instance. Export it in `__all__` and document common codes (`project.changed`, `schematic.cell`, `implementation.pin`).
- Fix validation API ergonomics: bind `is_valid()` returning `bool` (true when there are **no error-severity diagnostics**, matching DS-01), keep `diagnostics()` returning the full list of `Diagnostic` objects (with `.severity`, `.code`, `.message` properties), and either change `validate()` to return `bool` (clearly documented breaking pre-1.0 change — note `docs/project/vision.md` explicitly allows breaking changes pre-user) or deprecate `validate()` pointing to `is_valid()`/`diagnostics()`. Never return a raw count from a method named `validate`.
- Standardize lookup inputs to accept `str | int` (name or ID via `findImplementationRun` etc.) for `run_implementation`, `implementation_top_level_pins`, `import_implementation_layout`, and document error behavior (throws `ProjectError` vs returns result struct) in docstrings.

---

### PY-03 — Python remove methods can corrupt references, and handle-vs-copy semantics are inconsistent
`P1` · **Effort:** Low · **Tags:** Python API consistency, safety

**Evidence** (in `src/openvlsipy/module.cpp` and `src/openvlsilib/operations.cpp`)
- `Project.remove_layout_cell` (`module.cpp:1481`) is a raw `project.layoutCells.erase(id) != 0` — bypassing core `removeLayoutItem` (`operations.cpp` ~`3288+`) which checks parent instance references, library/read-only cells, and procedural ownership. Deleting an instantiated layout cell via Python leaves dangling `instance.cell` IDs → `validate()` reports `layout.instance.cell` **errors** → subsequent `project.save()` throws. Deleting a generated layout cell directly leaves an orphan `proceduralLayouts` entry.
- `Project.remove_schematic_cell` (`module.cpp:1306-1310` → `removeSchematicCell` `operations.cpp:3276-3284`) fails to clear layout `instance`/`plannedDevice`/`port.schematicInstance` fields (unlike `removeSchematicCascade` at `agent_api.cpp:647-662`) — cross-ref DS-01.
- Handle vs copy semantics differ across similar-looking methods:
  - `create_layout_cell`, `edit_layout_cell`, `create_layout_from_schematic` return a live `LayoutBuilder` handle mutating the project in place (`module.cpp:88-90`).
  - `layout_cell(name)` and `layout_cell_by_id(id)` (`module.cpp:1250-1252`, via `findLayoutCell` `:407-418`) return a **detached `LayoutCell` data copy by value** (and `None` on missing).
  - `schematic_cell(name)` (`:1261-1274`) returns a `SchematicCell` copy but **throws** on missing; `simulation(name)` returns a `SimulationItem` copy and requires `update_simulation` to persist edits (`:1332-1355`).

**Impact**
In a notebook or agent script, `p.remove_layout_cell(id)` returns `True` (success!) and silently breaks parent hierarchy so `p.save()` fails later. `c = p.layout_cell("top"); c.width = ...` (or attribute edit) modifies a temporary copy that is never written back, with no indication in the signature-only docstring that it is a snapshot copy.

**Recommendation**
- Route `remove_layout_cell` through core `removeLayoutItem` (returning `False` when absent and raising `ProjectError` with code `layout.referenced` when referenced — with optional `cascade` using the core cascade planner if available), never raw `erase`. Clear `schematicInstance` links in `removeSchematicCell` (per DS-01).
- Establish and document clear naming for snapshot vs live-handle APIs:
  - `get_layout_cell(name_or_id) -> LayoutCell | None` (snapshot copy, never raises on miss) and `get_schematic_cell(name_or_id) -> SchematicCell | None` (snapshot) vs `edit_layout_cell(name_or_id) -> LayoutBuilder` (live handle raising `ProjectError` if missing); keep `layout_cell`/`layout_cell_by_id`/`schematic_cell` working as documented aliases initially.
  - Document on `Project` that properties and `*_cell` accessors return snapshots unless `edit_*`/`LayoutBuilder` is used.

---

### PY-04 — Zero prose docstrings, positional-only `arg` parameters, and no `.pyi` type stubs
`P1` · **Effort:** Low-Med · **Tags:** Python ergonomics, docstrings, type stubs

**Evidence** (measured live on the freshly built `openvlsipy.so`)
- **No prose docstrings anywhere:**
  - 18 of 18 module functions have only nanobind signature strings, zero prose.
  - **81 of 81 classes** have `__doc__` empty/None (`ImplementationConfig`, `DatabaseUnits`, `Diagnostic`, `LayoutBuilder`, `LvsOptions`, etc.).
  - **584 of 584 class methods/properties** have only signature strings — e.g. `LayoutBuilder.arrange` docstring is literally `'arrange(self, shapes: collections.abc.Sequence[int], operation: str) -> None'`, giving no clue which `operation` strings are valid, that `shapes` are integer shape IDs, or what exceptions it raises.
- **Unnamed positional-only `arg` parameters break keyword calls:** `.def` lambdas missing `nb::arg(...)` produce signatures such as:
  - `new_project(arg: str, /) -> openvlsipy.Project`
  - `create_project(arg0: str, arg1: str, /) -> openvlsipy.Project`
  - `Project.save(self, arg: str | os.PathLike, /) -> None`
  - 14 core `Project`/module methods affected (`new_project`, `create_project`, `load_project`, `Project.deserialize`, `Project.load`, `Project.layout_cell`, `layout_cell_by_id`, `schematic_cell`, `schematic_cell_by_id`, `simulation`, `remove_layout_cell`, `remove_schematic_cell`, `remove_simulation`, `Project.save`).
  - Live verified: `openvlsipy.new_project(name="x")` fails with `new_project(): incompatible function arguments`, and `project.save(path=...)` likewise fails.
- **No `.pyi` stubs generated:** `find build -name "*.pyi"` returns nothing and `python/` only contains `openvlsipy_pcells.py` and `openvlsipy_sim.py`. IDEs, `pyright`/`mypy`, and agent code-intelligence tools get zero typed autocomplete or inline documentation.

**Impact**
Both humans and coding agents rely heavily on `help()`, IPython `?`, hover docs, and type stubs to discover an unfamiliar API without running code. Keyword-style calls (`project.save(path=...)`) that work in almost every Python library fail here, and parameters like `operation` must be guessed by trial and error.

**Recommendation**
- Add `nb::arg("...")` names (with `nb::arg("...").none(false)` / defaults as appropriate) to **every** `.def` / `.def_rw` / constructor binding in `src/openvlsipy/module.cpp` — eliminate every `arg`/`arg0` signature. Add a CI doctest/pytest assertion scanning `dir(openvlsipy)` and class members' `__doc__` to fail if any public callable signature contains `(arg` or `self, arg`.
- Add concise, structured nanobind docstrings (`"Summary.\n\nParameters:\n  ...\nReturns:\n  ...\nRaises:\n  ProjectError: ..."`) on public classes and methods stating: units (**database units (nm/integer DBU)** vs microns vs SI seconds — e.g. `LayoutBuilder.rectangle` coordinates in dbu vs procedural script `layout.um()`), valid string enum values (e.g. `operation` options), whether it mutates in place or returns a copy, auto-save behavior (none — explicit `save()`), and examples on core workflows (`new_project`/`load_project` → schematic/layout → `save`).
- Generate **`.pyi` stub files** with `nanobind`'s stub generator (`python -m nanobind.stubgen -m openvlsipy -o ...` via an xmake task, e.g. `xmake stubs`) into the staged package directory (`build/.../openvlsipy/`) and include them in packages — giving instant IDE/type-checker autocomplete and signatures. Combine with the package layout in PY-01 so `openvlsipy/__init__.pyi` sits right next to `_core` and `sim.pyi`/`pcells.pyi` are alongside the Python files.

---

### PY-05 — Agents have no compact introspection manifest for `openvlsipy` like `layout_api`
`P2` · **Effort:** Low-Med · **Tags:** Python introspection, agent workflows

**Evidence**
- Procedural layout scripts have a dedicated live introspection API (`layout_api` MCP tool and `describeProceduralLayoutApi`, `src/openvlsi-mcp/main.cpp:2416-2465` area) that agents query cheaply (`layout_api(name="device")`) instead of reading whole files.
- `openvlsipy` itself has only `module.doc()` set and signature-only docstrings (PY-04), so an agent exploring `openvlsipy` must either run many `dir()`/`inspect.signature()` Python round-trips or read `docs/user/automation/python.md` — which itself omits many bound methods (21 of 37 `Project` methods unreferenced, see PY-06).
- Minor `python/openvlsipy_sim.py` ergonomics: `RunMetrics.summary(self, run=None)` oddly accepts a `run` override parameter that replaces `self.run` (`python/openvlsipy_sim.py:571-588`), and `SimulationRun.measurements` is a raw `list[dict]` where failed entries only carry `valid: False` (`:513` area).

**Recommendation**
- Expose `openvlsipy.describe_api()` (and/or `layout_api` with `surface="python"`) returning a compact JSON manifest generated from the same binding metadata table used to register functions/classes (grouped by domain: project, schematic, layout builder, implementation, verification, sim metrics, pcells): method signature, parameter names/defaults/types, return type, units, and a one-line summary. Let agents query one category at a time (e.g., `openvlsipy.describe_api("implementation")`) to keep responses small.
- Drop or clearly document the redundant `run=None` override in `RunMetrics.summary()`, and document `SimulationRun.measurements` dict schema (including checking `m.get("valid", False)`) or expose a typed `MeasurementResult` helper.

---

### PY-06 — `openvlsipy` bindings and capability matrix lag behind core workflows, and parity tests miss it
`P1` · **Effort:** Med · **Tags:** Python parity, capability matrix

**Evidence**
- `docs/developer/capabilities.md` has **17 of 36 rows** with Python cell = `Core API` (meaning not exposed in Python beyond generic `Project` methods). Some are genuine binding gaps — including GDS/OASIS import/export (`layout-import-gds`/`layout-export-gds` exist in CLI/MCP), corners/sweeps/Monte Carlo (`simulation-corner-*`, `simulation_experiment`), high-level schematic component/circuit authoring (`schematic_add_component`/`schematic_add_circuit` equivalents), and PDK inspection/OSDI build.
- Several `Core API` cells look **stale relative to existing bindings**:
  - `SPICE analyses` row lists Python = `Core API` even though `Project.run_simulation`, `Project.create_simulation`, and `Project.update_simulation` are bound in `module.cpp` (and `run_simulation` is referenced in `automation/python.md`).
  - `Schematic validation` lists `Core API` while `Project.validate` / `validateSchematic` exist (with semantics caveats in PY-02/DS-01), and `Declarative measurements` / `Stored waveform sampling` list `Core API` while `openvlsipy.sim` computes waveform metrics and stored runs are loadable via `sim.load_latest`.
- **Docs blind spot:** 21 of 37 callable `Project` methods are not referenced in `docs/user/automation/python.md`, and `docs_parity_test.py` checks only doc→code names for Python (AG-16), so bound methods and matrix cells can drift out of date without any CI failure.

**Impact**
Python users scripting workflows or agents writing Python automation discover they can draw layouts and import run layouts, but cannot run a corner sweep, import/export GDS, or author a component schematic cleanly in Python without shelling out to `openvlsi-cli` — undermining `docs/project/vision.md`'s promise that all interfaces converge on the same core operations.

**Recommendation**
- Prioritize thin nanobind wrappers over the **shared core `openvlsilib` operations** (not re-implementations) for the high-value missing workflows: schematic component/circuit batch authoring (`add_component`, `add_circuit` reusing `schematic_add_circuit` core parser), schematic connectivity validation returning structured diagnostics, GDS/OASIS/LEF/DEF import/export, and experiment runs (`run_experiment` wrapping `runSimulationExperiment` returning point results/measurements).
- Clean up and update the Python column of `docs/developer/capabilities.md` in the same change: replace stale `Core API` cells with the real bound method names (`openvlsipy.Project.run_simulation`, etc.), and for genuine gaps either bind them or document the exact intended Python entry point (including `openvlsipy.sim` where it is the supported path — `docs_parity_test.py` already resolves `openvlsipy.sim.*` names via `PYTHON_SIM`).
- Enforce Python code→doc parity in `tests/docs_parity_test.py` (per AG-16) so new bindings must appear in `docs/user/automation/python.md` and the matrix.

---

## 6. Build, Testing, and CI Developer Experience

Several build/test behaviors directly waste developer and agent time: builds rebuilding the whole tree after editing one test file, `xmake build` silently switching target sets, official release binaries lacking the OpenROAD helper the docs say they bundle, and tests running stale release binaries or site-packages against new source.

### BLD-01 — `OPENVLSI_*` build toggles are re-read as env vars on every xmake invocation instead of cached options
`P1` · **Effort:** Low-Med · **Tags:** xmake, build configuration

**Evidence** (in `xmake.lua` on `HEAD` unless noted)
- Toggles are read via `env_bool` (`os.getenv`) in root script scope: `enable_openroad` (`:126`, default `is_linux`), `build_gui` (`:127`, default true), and `build_python` (`python_toggle` ~`:371`). They also get **mutated in script scope** when Qt or Python is not found (`:355-359`, `:373-380`), and `build_defines` includes `OPENVLSI_BUILD_HAS_GUI/PYTHON/OPENROAD` (`:378-380` area) added **publicly** to `openvlsilib` (`:465`). Target definitions, `add_requires` package lists, `add_deps("openvlsi-openroad")`, and `xpack_targets` all depend on live env values.
- How xmake behaves internally: `xmake build` runs the config task, which loads cached settings; when `recheck` is false it **skips `install_packages()`**, and then `project.load_targets` re-executes `xmake.lua` fresh with the **current process environment**.
- Therefore:
  - Running `OPENVLSI_ENABLE_OPENROAD=0 OPENVLSI_BUILD_GUI=0 OPENVLSI_BUILD_PYTHON=0 xmake f -m debug` (exactly what `AGENTS.md` tells agents to `export`), then running plain `xmake build` or `xmake test` in a fresh shell without those exports flips `enable_openroad` back to `true` on Linux: the phony `openvlsi-openroad` target reappears and `openvlsi`/`openvlsi-cli`/`openvlsi-mcp` gain `add_deps("openvlsi-openroad")` — triggering the **Bazel OpenROAD SDK build** whenever the helper binary is not already in that build dir's targetdir. Qt `pkgconfig::` packages also re-enter target rules after package installation was skipped, and `OPENVLSI_BUILD_HAS_*` public defines flip → recompiling `openvlsilib` and all consumers. Runtime `buildInfo()` reports `hasOpenroad=true`/`hasGui=true` from a build configured with them off.
  - Reverse case (`xmake f` default then `OPENVLSI_BUILD_GUI=0 xmake build openvlsi`) fails with target not found, or plain `xmake build` silently builds a reduced target set leaving stale binaries in `build/`.
- **Scripts bake in the fragility:**
  - `scripts/check-build-fingerprint.sh` exports `OPENVLSI_ENABLE_OPENROAD=0 OPENVLSI_BUILD_GUI=0 OPENVLSI_BUILD_PYTHON=0` and runs `xmake f -y -m release` **directly in the repository's active build dir without backing up/restoring `.xmake` config** — clobbering a developer's debug/GUI configuration.
  - CI's `"Verify build fingerprint"` step runs that script, and the subsequent `"Build"` step builds `openvlsi` with `OPENVLSI_BUILD_GUI` unset — relying on the non-cached env flip to re-enable GUI after fingerprint check configured `GUI=0`.
  - `run_fast_tests` (`task("test")` at `xmake.lua:709` on `HEAD`) spawns nested `xmake build` and Python `os.exec` calls without explicitly forwarding configured builddir/mode.
  - Docs institutionalize the footgun (`docs/developer/building.md` says to pass toggles to the build command as well as configure), and `AGENTS.md` uses `export OPENVLSI_...` which disappears between separate non-interactive agent shell invocations.

**Recommendation**
- Declare real xmake options: `option("openroad")`, `option("gui")`, `option("python")` (with tri-state auto default via `set_default(..., {auto = true})` or cached detection) and read them via `get_config("openroad")`/`has_config("gui")`/`has_config("python")` so values are **persisted in `.xmake` cache across `xmake f`, `xmake build`, `xmake run`, `xmake test`, and `xmake pack`** and visible in `xmake f --help`.
- Keep `OPENVLSI_ENABLE_OPENROAD` / `OPENVLSI_BUILD_GUI` / `OPENVLSI_BUILD_PYTHON` env vars only as **initial defaults for first configure** (or explicit `xmake f --openroad=false ...` equivalents documented in `AGENTS.md`/`README.md`), not re-read to mutate target topology on every build. Never silently downgrade an explicit `--python=true` or `OPENVLSI_BUILD_PYTHON=1` to false (see BLD-03).
- Fix `scripts/check-build-fingerprint.sh` to configure in an **isolated temporary builddir** (`xmake f -y -m release -o <mktemp dir>`) so it never touches the developer's `.xmake` state. Update `preflight.sh`, CI workflows, and `AGENTS.md` to use `xmake f --openroad=false --gui=false --python=false` (and pass them again only when intentionally reconfiguring, which cached options make unnecessary on plain `xmake build`).
- In `xmake test*` tasks, pass `targetdir` / `OPENVLSI_BUILD_DIR` and `-m` matching the active config to nested `xmake build` and `os.exec` calls (also fixes BLD-06).

---

### BLD-02 — Public fingerprint defines force full-tree rebuilds on any source/test edit, and `commit` is `"unknown"` even in releases
`P1` · **Effort:** Low-Med · **Tags:** Build times, versioning, stale MCP detection

**Evidence** (in `xmake.lua` on `HEAD` unless noted)
- `build_time` is derived from the **maximum file mtime** across `xmake.lua`, `src/**.cpp`, `src/**.hpp`, `include/**.hpp`, **and `tests/**.cpp`** (`:140-169`).
- `build_defines` carries `OPENVLSI_BUILD_COMMIT`, `OPENVLSI_BUILD_TIME`, `OPENVLSI_BUILD_TYPE` (`:178` onwards) plus `OPENVLSI_BUILD_HAS_GUI/PYTHON/OPENROAD`, and is added with **`add_defines(build_defines, {public = true})` on `openvlsilib`** (`:465`) — propagating to every TU of `openvlsilib` and every target linking it.
- Yet those macros are consumed in just one function `buildInfo()` (`src/openvlsilib/core.cpp:2880-2906`) and `#if` checks in one test (`tests/core_tests.cpp:4074-4088`). Changing `-D` flags changes xmake's per-object compile command signature, so **editing a single `tests/*.cpp` file bumps `build_time` and recompiles all of `openvlsilib`, `openvlsi`, `openvlsi-cli`, `openvlsi-mcp`, `doctest`, and `openvlsipy`** instead of compiling one test object and relinking.
- `build_commit` defaults to literal `"unknown"` (`xmake.lua:138`: `os.getenv("OPENVLSI_BUILD_COMMIT") or "unknown"`) — xmake **never runs `git rev-parse`**. Neither `release.yml` nor `ci.yml` sets `OPENVLSI_BUILD_COMMIT` (zero matches under `.github/`). Both local developer binaries and official release binaries report `"commit": "unknown"` (verified live via `openvlsi-cli --version` and MCP `openvlsi_version` on fresh build) and MCP server version `"0.1.0+unknown"` (`src/openvlsi-mcp/main.cpp` ~`:2048`). That defeats the build fingerprint's stated purpose of letting MCP clients detect a stale server (`xmake.lua` comment, `docs/user/automation/mcp.md` fingerprint section).
- Version `"0.1.0"` is hardcoded twice: `xmake.lua:2` `set_version("0.1.0")` and `src/openvlsilib/core.cpp:2878` `std::string version() { return "0.1.0"; }` — while `set_basename` uses `$(version)` (`xmake.lua` bottom), so package archive filenames and runtime `version()`/`openvlsi_version` can drift apart.

**Recommendation**
- Isolate build-time values in a **generated config header or a single tiny TU** (or both):
  - Generate `build_info_config.hpp` with `add_configfiles`/`set_configvar` (commit, timestamp, `HAS_GUI`/`HAS_PYTHON`/`HAS_OPENROAD` booleans, version string) and include it **only** in `src/openvlsilib/build_info.cpp` (or `core.cpp`) implementing `buildInfo()` and `version()` — **remove them from public `add_defines` entirely**.
  - Update `tests/core_tests.cpp` to assert `openvlsi::buildInfo()` fields (`info.hasGui`, etc.) instead of private `#ifdef` macros.
  - Exclude `tests/**` from library `build_time` mtime scanning (use `src/` + `include/` + `xmake.lua` or commit timestamp), and only rewrite the generated header when its content actually changes (xmake's configfile writer already compares content — keeping macros out of compiler command lines is the key win).
- Compute `build_commit` automatically at configure time from `git rev-parse --short=12 HEAD` (appending `-dirty` when `git status --porcelain` is non-empty if you want local staleness detection; commit hash alone is stable across no-op builds) with `OPENVLSI_BUILD_COMMIT` env override taking precedence for reproducible packaging. Fallback to `"unknown"` only when git or `.git` is absent (tarball builds).
- Set `OPENVLSI_BUILD_COMMIT` / version from `${{ github.sha }}` and tag in `release.yml`, plus `SOURCE_DATE_EPOCH` from the commit timestamp for reproducible release builds.
- Make `version()` return the same string configured by xmake via the generated header (single source of truth from `set_version` or a version header), eliminating the hardcoded duplicate `"0.1.0"`.

---

### BLD-03 — Python bindings hardcode Python 3.14 `site-packages`, silently ignore explicit `=1`, and never build in CI or releases
`P1` · **Effort:** Med · **Tags:** Python bindings build, CI coverage

**Evidence** (in `xmake.lua` on `HEAD` unless noted)
- **Hardcoded interpreter and `site-packages` paths:** `python_version` defaults to `"3.14"` (`:362`), `python_include` defaults to `/usr/include/python3.14` (`:363`), `python_lib` to `python3.14`, and `nanobind_root` to `/usr/lib/python3.14/site-packages/nanobind` (`:367`). `has_python` only checks those exact directories.
  - Debian/Ubuntu install pip packages under `dist-packages` (`/usr/lib/python3/dist-packages` or `/usr/local/lib/python3.X/dist-packages`), and Ubuntu 24.04's system Python is **3.12**. Even with `python3-dev` and `pip install nanobind` installed, `has_python` is false unless the user manually overrides several env vars.
  - xmake never queries the Python interpreter (`sysconfig.get_path('include')`, `sysconfig.get_config_var('LDLIBRARY')`, `import nanobind; print(nanobind.__path__[0])`) or xrepo's `python`/`nanobind` packages.
- **`robin_map` path assumed without checking:** `nb_combined.cpp` and `ext/robin_map/include` are assumed inside `nanobind_root` (`xmake.lua:643` area on `HEAD`) — `ext/robin_map/include` is added without an existence check and emits a configure warning (`includedir '.../nanobind/ext/robin_map/include' not found` — observed live on this machine on every build!). A git-cloned nanobind without `--recursive` submodules fails later at C++ compile on missing robin_map headers instead of failing at configure with a clear message.
- **Explicit `OPENVLSI_BUILD_PYTHON=1` is silently downgraded:** when headers aren't found at the guessed path, `if not has_python and (build_python ...)` sets `build_python = false` with only a warning (`:373-380`). The user explicitly asked for Python and gets a configuration "success" without it — followed by `xmake build openvlsipy` failing with `target not found`. `scripts/preflight.sh` disagrees: it treats explicit `OPENVLSI_BUILD_PYTHON=1` missing deps as an error under `--strict` (`scripts/preflight.sh:316-350`).
- **Dependencies and CI coverage:**
  - `scripts/install-deps-linux.sh` `build_packages` contains **no `python3-dev`**, `python3-pip`, or nanobind — so running the canonical dependency installer never sets up Python bindings.
  - `.github/workflows/ci.yml` never builds `openvlsipy` (`Build` step target list is `doctest openvlsi openvlsi-cli openvlsi-pkg openvlsi-mcp` with zero `openvlsipy` occurrences in `ci.yml`).
  - `.github/workflows/release.yml` sets `OPENVLSI_BUILD_PYTHON: "0"` on all release builds (Linux, macOS, Windows) — official releases ship no `openvlsipy` at all.
  - Python binding tests (`tests/openvlsipy_smoke.py`, `tests/openvlsipy_api_tests.py`, `tests/package_pcells_test.py`) only run in `xmake test-python` (`task("test-python")` at `xmake.lua:724` on `HEAD`), which neither `xmake test` nor CI runs (and they would `SKIP` if module isn't built).
  - CI's `openvlsipy_sim_tests.py` imports pure-Python `openvlsipy_sim`, not the compiled C++ extension. `docs_parity_test.py` falls back to static regex parsing of `module.cpp` when `import openvlsipy` fails — so compile breaks or wrong argument types in 1,857 lines of C++ bindings can merge to `main` with all CI green.

**Impact**
`src/openvlsipy/module.cpp` and Python-facing features can break at compile time or signature level without CI noticing; users following README/build docs on Ubuntu 24.04 don't get Python bindings by default and explicit `=1` requests silently fail to produce a target.

**Recommendation**
- Detect Python and nanobind via the selected interpreter (`OPENVLSI_PYTHON` env/option defaulting to `python3` on `PATH`): query `sysconfig` for `include`, `LIBDIR`, `LDLIBRARY`, and run `import nanobind; print(nanobind.__file__)` / `nanobind.include_dir()` to find headers and `src/nb_combined.cpp`. Or use xrepo `add_requires("python 3.x")` + `add_requires("nanobind")` with `{system = false}` so nanobind + robin_map come from source reproducibly across all OSes. Verify `nb_combined.cpp` and robin_map headers at configure time with a clear error.
- Honor explicit opt-in strictly: explicit `--python=true` / `OPENVLSI_BUILD_PYTHON=1` with missing prerequisites must **`raise(...)` at configure time** with exact package/install instructions; only auto/default mode may skip with an info/warning note. Align `preflight.sh` with identical logic, and add `python3-dev` (plus documented `pip install nanobind` or distro nanobind package) to `install-deps-linux.sh` (or a `--with-python` flag).
- Add a CI job on Ubuntu that installs Python dev + nanobind, explicitly configures Python ON (`xmake f --python=true --openroad=false --gui=false`), builds `openvlsipy`, and runs `openvlsipy_smoke.py` and `openvlsipy_api_tests.py` (and `docs_parity_test.py` with built bindings so runtime signature checks run). Also consider shipping `openvlsipy` wheel/packages for at least Linux in releases once CI covers it.

---

### BLD-04 — OpenROAD helper never rebuilds on source edits (`-r` broken), races in shared cache, and is missing from packages contrary to docs
`P1` · **Effort:** Med-High · **Tags:** OpenROAD helper, build, packaging, CI

**Evidence**
- **`xmake build -r openvlsi-openroad` does NOT rebuild:** the phony target `target("openvlsi-openroad")` (`xmake.lua:443` on `HEAD`) has `on_build` returning early whenever `target:targetdir()/openvlsi-openroad` exists — without checking for rebuild (`-r`) despite its own comment and `docs/developer/building.md` promising `xmake build -r openvlsi-openroad` forces a rebuild. Because existence alone short-circuits, **editing `openroad_sdk/**` sources, `scripts/openroad-sdk-pins.env`, or `scripts/build-openvlsi-openroad.sh` never rebuilds the helper** — stale helper binaries are silently linked/executed by `openvlsi-cli` and `openvlsi`.
- **Wrong default output dir for `openroad-sdk` task:** `task("openroad-sdk")` (`xmake.lua:758` on `HEAD`) runs `scripts/build-openvlsi-openroad.sh` without `--output-dir`; the script's default output dir is hardcoded `$root/build/linux/x86_64/release` (`scripts/build-openvlsi-openroad.sh:39`) — so debug builds, arm64 builds, or custom builddirs put the helper somewhere the active binaries never look.
- **Shared cache races and non-atomic helper install:**
  - Source checkout cache lives in shared per-user `$HOME/.cache/openvlsi/openroad-sdk/...` (`build-openvlsi-openroad.sh`); `run_source_build` runs `rm -rf "$sdk_target"; cp -r "$root/openroad_sdk" "$sdk_target"` into that shared source tree and runs `bazel build` inside it with **no `flock`**. Two concurrent builds (debug + release, two git worktrees with different `openroad_sdk` edits) or `--refresh` delete/overwrite sources out from under a running Bazel build.
  - `install_helper` does `rm -f` destination then `cp` (`build-openvlsi-openroad.sh:117-125`) on a ~120 MB executable — leaving a window with a missing or half-copied binary that concurrent `doctor` / `implementation-run` / GUI preview processes can exec and fail with `ENOENT` or exec format error.
- **Official releases omit the helper and bake `hasOpenroad = false`, contradicting user docs:** `release.yml` builds Linux, macOS, and Windows with `OPENVLSI_ENABLE_OPENROAD: "0"`, baking `OPENVLSI_BUILD_HAS_OPENROAD=0` (`buildInfo().hasOpenroad == false`). Yet `docs/user/digital/index.md:34-36` states: `"Release builds bundle it as openvlsi-openroad; builds configured with OPENVLSI_ENABLE_OPENROAD=0 show the tabs but cannot run the physical stages."` Even local `xmake pack` with OpenROAD enabled omits the helper: `xpack_targets` (`xmake.lua:768` on `HEAD`) lists only `openvlsi`, `openvlsi-cli`, `openvlsi-mcp`, `openvlsi-pkg`, `openvlsi-openroad` is `phony` (installs nothing), and `add_installfiles` never installs the helper executable.
- **CI never compiles or runs the OpenROAD path:** `.github/workflows/ci.yml` sets `OPENVLSI_ENABLE_OPENROAD: "0"` on every step. Only pure `worker_args.cpp` argument parser unit tests run without the SDK; `implementation_openroad.cpp` stage execution, `openroad_sdk` C++ engine code, and ODB preview paths are never compiled or exercised in PR CI.

**Impact**
Developers editing `openroad_sdk` test against a stale helper and misdiagnose failures; parallel builds corrupt each other's OpenROAD source checkout; users downloading official releases cannot run RTL-to-GDS at all despite docs saying OpenROAD is bundled (and release builds show `build_targets.openroad = false`); helper-affecting changes can merge without ever being compiled by CI.

**Recommendation**
- Make helper build dependency-tracked with a stamp file: write a build-input hash/stamp (hash of `openroad_sdk/**` contents + `scripts/openroad-sdk-pins.env` + `build-openvlsi-openroad.sh` + arch/mode) next to the helper binary and rebuild whenever missing or mismatched; honor `-r` rebuild explicitly (or drop phony shortcut when rebuild flag is set) so documented `xmake build -r openvlsi-openroad` works.
- Pass `--output-dir target:targetdir()` in `task("openroad-sdk")` and remove or clearly override the script's hardcoded `linux/x86_64/release` default so helper location always matches the active target directory.
- Serialize cache builds with `flock` on a per-pin lock file under `$cache_root`, build in a per-build-hash staging directory (or git worktree/copy per build config rather than `rm -rf` + `cp` into a shared mutable tree), and install atomically via `cp .../.openvlsi-openroad.tmp.$$ && mv -f` on the same filesystem.
- Align releases with docs truthfully — two valid options:
  - bundle a prebuilt `openvlsi-openroad` per platform into xpack/install files (`add_installfiles` or package task copying the built helper into `bin/`/`libexec/`) and enable `build_targets.openroad` accordingly in release builds, or
  - if bundling is too heavy for all platforms, support **downloading a pinned prebuilt helper on demand** (or `xmake build openvlsi-openroad` post-install command clearly documented) and fix `docs/user/digital/index.md` and `build_targets` reporting so GUI tabs explain accurately how to enable physical stages.
- Add a scheduled (nightly) and opt-in PR label/manual CI job on Linux with cached Bazel output that builds `openvlsi-openroad` and runs `tests/openroad_sdk_smoke.py` plus a small RTL-to-GDS smoke run (per `docs/developer/building.md` opt-in smoke section which already defines this gate).

---

### BLD-05 — pkg-config scanning, `OPENVLSI_QT_PREFIX`, `simdjson`, and `preflight.sh` disagree with `xmake f` resolution
`P1` · **Effort:** Low-Med · **Tags:** Dependencies, preflight, pkg-config

**Evidence** (in `xmake.lua` and `scripts/` on `HEAD`)
- **Custom `.pc` scan vs `pkgconfig::` package rule:**
  - `pkg_search_dirs` / `pkg_available` does its own filesystem scan including `OPENVLSI_PKG_CONFIG_DIR` and returns `"pkgconfig::<name>"` strings passed to `add_requires("pkgconfig::...")`.
  - xmake's `pkgconfig::` package rule resolves them by invoking the `pkg-config` binary — which knows `PKG_CONFIG_PATH` and `PKG_CONFIG_LIBDIR` but **not** OpenVLSI's custom `OPENVLSI_PKG_CONFIG_DIR`.
  - `scripts/preflight.sh` explicitly exports `PKG_CONFIG_PATH` with `OPENVLSI_PKG_CONFIG_DIR` prepended (`preflight.sh:190-197`), so **`preflight.sh --strict` passes and `xmake f` then fails** to resolve the very packages preflight just confirmed!
- **Architecture-cross contamination and missing `Requires:` check:** Linux scan hardcodes `/usr/lib/x86_64-linux-gnu/pkgconfig` and globs `/usr/lib/*/pkgconfig` regardless of target arch — on cross-builds or multiarch systems it can pick up i386 or aarch64 `.pc` files for `has_qt`/`find_pkg`, and file existence alone does not verify `Requires:` dependencies are installed (which `pkg-config --exists` does).
- **`OPENVLSI_QT_PREFIX` only supports macOS `.framework` bundles in xmake:** `OPENVLSI_QT_PREFIX` is only consulted in the `elseif build_gui` branch when `.pc` files weren't found and looks for `prefix/lib/QtCore.framework/Headers`. On Linux with official Qt installed to `/opt/Qt/6.8/gcc_64`, setting `OPENVLSI_QT_PREFIX=/opt/Qt/6.8/gcc_64` does not search `$QT_PREFIX/lib/pkgconfig` in either `xmake.lua` or `preflight.sh` — GUI is silently skipped.
- **`simdjson` preflight/installer requires system package that build refuses to use:** `xmake.lua` appends source-built `"simdjson"` (`:302` on `HEAD`) and forces `{system = false}` on `add_requires` (never linking distro `simdjson`), yet `preflight.sh` requires a `simdjson` `pkg-config` module and fails `--strict` without it, and `scripts/install-deps-linux.sh` installs `libsimdjson-dev` (enforced by `scripts/check-deps-linux.sh`).
- **UI test dependencies invisible to preflight:** `has_ui_test` requires both `Qt6WebSockets` and `Qt6Test` (`xmake.lua:311` on `HEAD`), and silently disables `ui_test_server.cpp` when either is absent with **no configure warning** (warning only covers missing Qt Widgets/Svg). `preflight.sh` only checks `Qt6Widgets`, `Qt6Svg`, `Qt6SvgWidgets`, and `install-deps-linux.sh` `package_for` maps `Qt6WebSockets` (added in our merge) but has no `Qt6Test` entry (`qt6-base-dev` provides Qt6Test).

**Recommendation**
- Unify on one pkg-config environment across preflight and xmake: in `xmake.lua` before `add_requires`, explicitly build and export `PKG_CONFIG_PATH` via `os.setenvs({PKG_CONFIG_PATH = ...})` including `OPENVLSI_PKG_CONFIG_DIR`, `PKG_CONFIG_PATH`, `OPENVLSI_QT_PREFIX/lib/pkgconfig`, and `OPENVLSI_QT_PREFIX/lib/<arch>` (or replace manual `.pc` file scanning with actual `${PKG_CONFIG}` invocations so `Requires:` closure is checked identically). Remove host-arch-hardcoded `/usr/lib/*` guesses or filter them to target arch.
- Support `OPENVLSI_QT_PREFIX` on Linux and Windows too: prepend `OPENVLSI_QT_PREFIX/lib/pkgconfig` (and `lib64/pkgconfig` or CMake `bin`/`lib/cmake` fallback as appropriate) to pkg-config search paths in both `xmake.lua` and `preflight.sh`, keeping macOS `.framework` as a fallback.
- Remove `simdjson` from required system pkg-config checks in `preflight.sh` (or mark optional) since the build always compiles source `simdjson` — optionally drop `libsimdjson-dev` from `build_packages` and from `scripts/check-deps-linux.sh` doc patterns to reduce unnecessary system deps.
- Add `Qt6WebSockets` and `Qt6Test` checks to `preflight.sh` (informational for UI tests, `Qt6Test` mapped to `qt6-base-dev` in `package_for`), print an explicit configure warning in `xmake.lua` when `build_gui` is on but `has_ui_test` is false (naming the missing module), and make `main.cpp` exit 1 if `--ui-test-port` was requested but UI test support wasn't compiled (see BLD-06).

---

### BLD-06 — Tests run stale `release` binaries or site-packages `openvlsipy`; UI smoke hardcodes paths and hangs 20s when server absent
`P1` · **Effort:** Low-Med · **Tags:** Tests, false failures, build discovery

**Evidence**
- **`_support.py` searches all host/arch directories and prefers stale `release` over fresh `debug`:** `_build_candidates` (`tests/_support.py:36-56`) iterates every directory under `build/` lexicographically (any host OS, any arch) and orders `release` before `debug` explicitly. `find_build_dir` only checks file `.exists()`, never mtime freshness or current xmake configuration.
- **`xmake test` does not tell Python tests what it just built:** `run_fast_tests` (`task("test")` at `xmake.lua:709` on `HEAD`) runs nested `xmake build` and Python `os.exec` without setting `OPENVLSI_BUILD_DIR` or passing the active `-m` mode to nested builds.
  - **Observed firsthand during this sync:** right after merging `main`, running `python3 tests/docs_parity_test.py` failed with 7 false parity failures because it executed **pre-merge stale release** `openvlsi-cli` and `openvlsi-mcp` (missing `implementation-top-level-pins`) and stale `openvlsipy.so` against updated source and docs — passing immediately once rebuilt. Likewise `build/linux/x86_64/release/` still contains pre-rename `ice`/`ice-cli`/`icepy.so` binaries alongside current `openvlsi*` binaries, and candidate globbing could pick wrong artifacts on multi-host/shared `build/` folders.
- **CLI and MCP binaries can come from different build dirs in parity test:** `docs_parity_test.py` calls `find_build_dir(("openvlsi-cli",))` and `find_build_dir(("openvlsi-mcp",))` separately — one can come from `release` and one from `debug`. When a found binary fails to execute (e.g., wrong-arch `Exec format error`), `docs_parity_test.py` calls `fail(...)` *before* falling back to static source parsing, recording a failure even though static fallback succeeded.
- **`import_openvlsipy` prefers globally installed module over the build tree:** it tries plain `import openvlsipy` from site-packages/`PYTHONPATH` first (`tests/_support.py:159-162`) before consulting `OPENVLSI_BUILD_DIR` (`:166`) — tests can validate an unrelated installed `openvlsipy` instead of the C++ code just compiled.
- **UI test paths and server-absent hang:**
  - `tests/ui/smoke.py:112-116`, `tests/ui/docs_media.py:197-200`, and `tests/ui/docs_screenshots.py:252-255` hardcode default binary path `build/linux/x86_64/release/openvlsi` — ignoring `OPENVLSI_BUILD_DIR`, debug mode, macOS `.app`, Windows `.exe`, and non-x86_64 architectures (and not using `_support`).
  - If `ui_test_server` wasn't compiled in (missing `Qt6WebSockets` or `Qt6Test` — silently omitted without configure warning per BLD-05), launching with `--ui-test-port` only prints `"UI test server is not available in this build"` to stderr in `main.cpp` `#else` branch and **still enters `app.exec()`** — launching a permanent GUI process instead of exiting non-zero. `smoke.py` then blocks its full ~20 s `wait_for_server` timeout before failing with a generic `timed out waiting for OPENVLSI_UI_TEST_READY`.

**Impact**
Agents following `AGENTS.md` (`xmake f -m debug` + build debug targets, then run tests) run tests against old `release/` binaries and see baffling "undocumented command" parity errors that disappear after a full release rebuild. Python API tests can pass against an unrelated pip-installed `openvlsipy` while the local extension is broken. UI smoke on non-default setups fails after long hangs.

**Recommendation**
- In `xmake.lua` `test`, `test-fast`, `test-external`, and `test-python` tasks, set `OPENVLSI_BUILD_DIR` explicitly to the active target output directory (`target:targetdir()` or computed build dir from xmake config) and pass `-m <active_mode>` on every nested `xmake build`/`xmake run`/`xmake test` invocation (or `os.exec` with `{envs = ...}`).
- In `tests/_support.py`:
  - filter candidates by current host (`sys.platform`) and normalized machine arch, prefer `OPENVLSI_BUILD_DIR` / xmake's active configured mode over `release` vs `debug` alphabetical preference, and resolve **one shared build dir** per test session for all executables (`find_build_dir` on the shared root rather than independent per-executable walks).
  - in `import_openvlsipy`, prepend `OPENVLSI_BUILD_DIR` and candidate build dirs to `sys.path` **before** trying to import `openvlsipy`, only falling back to site-packages when explicitly allowed — never silently test an installed package instead of the repo build.
  - in `docs_parity_test.py`, only call `fail()` on runtime invocation failure if static fallback also fails or runtime binary truly ran and returned wrong commands — an `OSError` exec format error should cleanly `skip` runtime and use static source without recording a failure.
- Use `_support.find_build_dir`/`require_build_dir` in `tests/ui/smoke.py`, `docs_media.py`, and `docs_screenshots.py` to locate `openvlsi` on all platforms/modes (handling `.app/Contents/MacOS/openvlsi` and `.exe`).
- In `src/openvlsi/main.cpp` `#else` branch: when `uiTestRequested` and `!OPENVLSI_HAVE_UI_TEST_SERVER`, print the error and **`return 1`** immediately instead of falling through to `app.exec()` (same if server start fails). Emit an explicit configure warning in `xmake.lua` when `build_gui` is true and `has_ui_test` is false so developers know UI tests won't be available.

---

### BLD-07 — PR CI is Ubuntu-only and default-mode; macOS, Windows, and debug-mode code paths are only tested at release tags
`P2` · **Effort:** Low-Med · **Tags:** CI matrix, cross-platform

**Evidence**
- `.github/workflows/ci.yml` runs only on `ubuntu-24.04` with default (release) xmake mode and `OPENVLSI_ENABLE_OPENROAD: "0"` on every step, and never builds Python bindings (BLD-03).
- macOS and Windows builds exist only in `.github/workflows/release.yml`, whose triggers are `v*` tags and manual `workflow_dispatch` — not `pull_request`. Platform-specific code is substantial and growing:
  - `src/openvlsilib/process.cpp` `_WIN32` Job Objects / pipe handling vs POSIX process groups,
  - `src/openvlsilib/core.cpp` `LockFileEx` vs `flock` and Windows rename semantics (DS-06),
  - `src/openvlsilib/simulation.cpp` global `setlocale` on Windows vs `uselocale` on POSIX (DS-10),
  - macOS `.framework` linking and `OPENVLSI_QT_PREFIX` handling in `xmake.lua` (BLD-05),
  - Windows-only `cancelImplementationRun` unsupported branch (DS-12).
- Bugs in those paths are first compiled on a release tag, after PRs have already merged.

**Recommendation**
- Add a lightweight PR matrix with compile-focused legs (keep runtimes reasonable using xmake package caching and bounded `-j` per runner):
  - `macos-14` (Apple Silicon, Qt from `brew`/cache or Qt SDK) headless + GUI compile,
  - `windows-latest` (MSYS2 UCRT64, matching release.yml setup) headless + GUI compile,
  - `ubuntu-24.04` **debug-mode** leg (`xmake f -m debug --gui=...`) running `xmake test` with `OPENVLSI_BUILD_DIR` set by tasks — which would immediately expose stale-release-preference bugs (BLD-06).
- Combine with BLD-03 (Linux Python bindings job) so PR CI compiles every C++ target in the repo on at least one platform and compiles GUI on all three OSes before merge.

---

## 7. Architecture, Code Health, and UI Test Safety

These structural improvements make the workflow and reliability fixes above stick permanently instead of re-diverging six months later.

### ARCH-01 — Interface entry points re-implement domain logic instead of converging on shared `openvlsilib` operations
`P1` · **Effort:** High (do incrementally, domain by domain) · **Tags:** Core-first architecture, parity drift

**Evidence**
- Project vision states the core promise explicitly: *"a design operation should not have separate implementations for each interface... `openvlsi`, `openvlsi-cli`, and `openvlsi-mcp` executables, Python bindings, and plugins should converge on the same validated `openvlsilib` operation"* (`docs/project/vision.md:14-21`).
- In practice, domain and orchestration logic lives inside interface executables and widgets:
  - `src/openvlsi/app_window.cpp` is **17,852 lines** on `HEAD`, `src/openvlsi-mcp/main.cpp` is **6,386 lines**, `src/openvlsi-cli/main.cpp` is **5,356 lines**, and `src/openvlsipy/module.cpp` is **1,857 lines**.
  - Concrete drift caused directly by logic living in interface layers (all documented above):
    - Trace name matching implemented separately inside MCP `simulation_trace` (`main.cpp:2950-2960`), MCP `simulation_measure` (`:3045`), core `measure.cpp` `findTrace` (`measure.cpp:19-27`), and Python `_normalize_signal` — yielding three different behaviors on `v(out)`.
    - `layout-info` JSON serializer written twice — full shape/planned-device data in CLI, shape-count-only in MCP (AG-10).
    - Implementation config patch logic in CLI (`--macro` append duplicates) vs MCP (`replace`) vs GUI (pin-invalidation promotion done in `app_window` instead of core `updateImplementationConfig`) (CLI-06).
    - Object lookup (`lookupByIdOrName` case rules) existing only in MCP (`main.cpp:236-267`) with different semantics from Python/core lookups (AG-06).
    - Schematic deletion implemented differently in GUI (`schematicCells.erase` directly in slot, `app_window.cpp:6683`) vs CLI/MCP (`removeSchematicCell`/cascade planner) (DS-02).

**Impact**
Every new feature or bug fix must be written and debugged three to five times. Parity tests checking command *names* give false confidence while behavior diverges underneath. Bugs like `simulation_trace` failing on `v(out)` or `--macro` duplicate append are natural symptoms of duplicated business logic, not isolated typos.

**Recommendation**
- Introduce a shared **core operation registry** in `openvlsilib` (build on the existing `operations.cpp` and `agent_api.cpp` foundations rather than starting from scratch): each operation defines `{name, category, input JSON schema/validator, execute(Project&, args) -> json result or throws ProjectError(code, msg)}` for headless-safe operations that don't inherently need Qt.
- Migrate domain operations onto it domain by domain (start with schematic CRUD/wiring/validation and trace/signal lookup — highest agent traffic and proven drift above), so CLI, MCP, Python, and GUI `execute` paths call the **same C++ function and JSON serializer**:
  - CLI parses flags → fills operation args JSON → runs core op → prints JSON result with standard exit code.
  - MCP wraps same args JSON directly (no re-validation drift) → runs same core op → returns result with standard `is_error` mapping.
  - Python calls the same C++ function binding with `py::dict` or typed `nb::arg` forwarding.
  - GUI `ProjectSession::execute` lambdas delegate to the same core functions instead of open-coding `erase`/`insert`.
- Co-locate serializers (`schematicInfoJson`, `layoutInfoJson`, `simulationInfoJson`, `projectSummaryJson`) in one `openvlsilib` JSON-formatting module parameterized by `{detail, includeSource, offset, limit}` so CLI and MCP responses never disagree on shape IDs, `text` vs `source` types, or review messages.

---

### ARCH-02 — UI test command dispatcher lives mostly unguarded in production GUI code, and the UI WebSocket server is unauthenticated by default
`P1` · **Effort:** Med · **Tags:** Security, test architecture, `app_window.cpp`

**Evidence** (only committed `HEAD` state cited here)
- **Test command surface compiled into release GUI:** `DocumentWindow::handleUiCommand` (`src/openvlsi/app_window.cpp:1590` on `HEAD`) contains 29 `if (command == ...)` branches in lines 1590–2120, with only **two** `#ifdef OPENVLSI_HAVE_UI_TEST_SERVER` blocks in that range — most handlers are compiled into production `openvlsi` binaries even when UI test server support isn't built, and `handleUiCommand` is exposed on the public `AppWindow` interface (`src/openvlsi/app_window.hpp`). Test commands trigger actions (`action.trigger`), open/save projects, and manipulate GUI state directly inside the main window class.
- **Unauthenticated localhost WebSocket server by default:** `src/openvlsi/main.cpp:71` starts `UiTestServer` with token `qEnvironmentVariable("OPENVLSI_UI_TEST_TOKEN")`, which is **empty unless explicitly set**. `UiTestServer` listens on `QHostAddress::LocalHost` (`src/openvlsi/ui_test_server.cpp:651`) and `acceptConnection` checks the token **only if `!token_.isEmpty()`** (`ui_test_server.cpp:687-694`). On loopback with empty token, `websocket://127.0.0.1:<port>` accepts any client.
  - Through the UI test commands any local process can enumerate and read widget text, synthesize clicks/keys, take screenshots, trigger actions, open or save projects against the developer's open session.
  - When built without `OPENVLSI_HAVE_UI_TEST_SERVER`, `--ui-test-port` still falls through to `app.exec()` (BLD-06), and `xmake.lua` silently drops `ui_test_server.cpp` when `Qt6WebSockets`/`Qt6Test` are absent with no warning — leading to confusing partial test surfaces.

**Impact**
- Screenshot/test-driving code paths are interwoven into a 17,852-line production window class and vary depending on which optional Qt packages happened to be installed at build time, making behavior non-deterministic across developer machines and CI.
- On a shared workstation, multi-user machine, or CI runner, passing `--ui-test-port` without manually exporting `OPENVLSI_UI_TEST_TOKEN` opens an unauthenticated remote-control port to any local user/process able to connect to loopback — who can read on-screen project data or drive saves/opens. Loopback is not a security boundary between users or sandboxed containers sharing a network namespace.

**Recommendation**
- Extract `handleUiCommand` and all test command handlers out of `DocumentWindow` and `AppWindow` into a dedicated test bridge (`src/openvlsi/testing/ui_test_bridge.cpp` + narrow callback/interface struct) compiled behind a dedicated xmake `option("ui_tests")` (enabled for dev/CI test builds, disabled in official release packaging via `--ui_tests=false` or default off in `release` when packaging — while CI explicitly enables it for UI smoke).
- Require authentication unconditionally whenever `UiTestServer` runs: if `OPENVLSI_UI_TEST_TOKEN` is not provided, generate a cryptographically random token per launch (e.g., 128-bit from `QRandomGenerator::system()`), print `OPENVLSI_UI_TEST_READY <port> <token>` on stdout (and/or write it to a `0600` file in the test's temp dir), and update `tests/ui/ui_client.py` (`wait_for_server`) to read the token from the ready line (backward-compatible fallback for a separate `<token>` argument or token file) and send it in the WebSocket query string automatically. Never skip the token check when a token is required for server start.
- Also make `main.cpp` return exit code 1 immediately when UI testing is requested but unsupported by the build (BLD-06), and emit a configure warning when `has_ui_test` is false on GUI builds (BLD-05).

---

### ARCH-03 — `DocumentWindow` god object makes workflows untestable without launching Qt and hard to change safely
`P2` · **Effort:** High (incremental extraction) · **Tags:** Maintainability, testability

**Evidence**
- `src/openvlsi/app_window.cpp` on `HEAD` is **17,852 lines** combining project open/save/watcher/3-way merge, external process orchestration (DRC via inline `QProcess`, implementation stages, reports), report text editing and 600 ms autosave, undo history stacks, menu/shortcut construction, layout cross-probing, and the UI command bridge.
- Business workflows that caused P0 bugs above — `mergeExternalProject` conflict logic, section undo mapping, `confirmDiscardCurrentProject` policy, simulation form commit/save — are private methods on a QWidget subclass, so they cannot be unit-tested in `doctest` (headless, fast, non-GUI per `docs/project/roadmap.md:31` and `:85`). Only the HTTP/WebSocket UI test server can exercise them today, which is slower and requires a running event loop and offscreen QPA.

**Recommendation**
- Extract cohesive, **Qt-light or Qt-independent controllers** incrementally behind signals/callback interfaces:
  1. **`ProjectDocumentController`** — open/create/save/saveCell/watcher/3-way merge/`sourceRevision_` adoption/`project.changed` conflict resolution (pure `openvlsilib` + small state structs; emits signals for "external change merged", "conflict needs user decision", "missing packages"). Unit-test concurrent GUI-agent edit scenarios directly in `doctest` with zero GUI launch!
  2. **`SimulationJobController`** — simulation/experiment run state machine (running flag, progress forwarding, cancel, graph refresh requests) shared by buttons, `F6`, and menus.
  3. **`VerificationController`** — DRC/LVS/PEX job lifecycle and log/report state.
  4. **`ReportEditorController`** — script buffer baselines, expected-hash save conflict checks, undoable text transactions (replacing blind 600 ms timer overwrite).
- Keep `DocumentWindow` as composition and Qt view binding. Each extraction pays for itself immediately by enabling fast `doctest` regression tests for the exact concurrency/data-loss bugs listed in Sections 1 and 4.

---

## 8. Suggested Rollout Plan and Roadmap Alignment

### Wave 1 — High-impact, low-risk fixes (first 1–2 weeks)

Most of these are isolated, low-effort changes that immediately stop data loss, crashes, false "pass" gates, and broken first agent calls:

| Group | Items | Why ship first |
| --- | --- | --- |
| Stop silent data loss and crashes | DS-03 (`closeEvent` + discard prompts), DS-02 (GUI delete try/catch + shared cascade plan), DS-01 (warnings non-fatal via shared `hasErrors`), DS-06 (`createProject` revision guard + fail-closed locks) | Protects user designs from unrecoverable loss and makes warning-bearing projects openable/editable again. |
| Fix lying status and broken timeout labels | DS-11 (`!result.timedOut` guard + check `timedOut` before `cancelled`), DS-10 (never clear completed traces on timeout + `timeout<=0` guard + remove GUI 10s default), CLI-01 (validation exit codes), AG-07 (`drc_run` cleanliness `ok`/`counts` and don't discard DRC log/violations on engine error) | Restores trust in `succeeded`/`failed`/`cancelled`/`ok` signals that both agents and CI scripts rely on. |
| Unblock standard agent calls | AG-04 (schema array/null/int-ID/boolean fixes), AG-05 (`cell`/`schematic`/`layout` aliases in schema+handler), AG-06 (shared `v(out)` normalization + candidates on not-found + `unmatched_signals`), AG-07 (`ToolError` codes & preserve `Diagnostic.code`), AG-12 (`readResource` try/catch & safe resource paging) | Eliminates the "second tool call fails" wall for agents using official cookbook examples or natural JSON types; stops resource-triggered server crashes. |
| Small high-visibility UX & Python fixes | GUI-09 (`Shift+click` Cursor B + nearest-trace markers), CLI-04 (`doctor` flag composition, capability names in help, `******` version fix), GUI-14 (Manual/Website URLs + startup error detail), PY-04 (`nb::arg` names — mechanical across `module.cpp`), PY-02 (`ProjectError.code` exception translator + `is_valid()` bool) | Fixes user-visible papercuts and broken `new_project(name=...)` / `save(path=...)` keyword calls in hours. |
| Build/test hygiene quick wins | BLD-06 (`xmake test` exports `OPENVLSI_BUILD_DIR` & mode; build-tree-first `openvlsipy` import; UI tests use `_support`; non-test UI server exit 1), BLD-02 (private build fingerprint header/TU + automatic `git rev-parse` commit), ARCH-02 (auto-generated UI test token + exit 1 unsupported) | Stops false parity failures and full-library rebuilds on test edits; fixes `commit: "unknown"` fingerprint drift and closes default unauthenticated loopback control. |

Add AG-16 contract tests alongside Wave 1 fixes (test-first on the bug you are fixing: cookbook examples vs `inputSchema`, validation exit codes, `v(out)` trace lookup, warnings non-fatal save/undo) so none of these regress.

### Wave 2 — Workflow-defining improvements (next 1–3 months)

1. **Agent interface contracts and execution model:**
   - AG-01 + AG-02: attach `openvlsi-mcp` to in-GUI ACP sessions; add inline permission cards showing exact commands/args/diffs, live selection/active-cell context per prompt, and read-only auto-approval backed by AG-14 `readOnlyHint`/`destructiveHint` annotations + starter `outputSchema`s and `helpJson` MCP prompts.
   - AG-03: async job manager for long MCP tools with real cancellation (`notifications/cancelled`, `implementation_cancel` on same connection, stdin EOF cleanup), finite default timeouts (especially `drc_run`), and MCP progress notifications; AG-11: fix experiment stored-run metadata (`ExperimentPoint.request`) and remove `simulation_run` from design undo.
   - AG-08 + DS-09 + AG-09 + AG-10: complete schematic instance/net edit tools (`schematic_update_net`, `schematic_remove_net`, `schematic_remove_instances`, `schematic_update_instances`, `orientation`) with pin-conflict checks; add `simulation_list`/`simulation_info` and full `layout_info` shape IDs/planned devices; tidy compact response defaults (`dump(-1)`, `include_*` flags, section-based paging — AG-13).
   - AG-15: slim, versioned, sentinel-refreshed project `AGENTS.md` without orphan-script traps or bogus feature tokens, separated from `feature_flags` vs tool lists.
2. **Human + agent co-editing and recovery:**
   - DS-05 (full-section 3-way merge, `adoptSourceRevisionFrom`, baseline rebase, `project.changed` merge dialog, wider watcher), DS-07 (script hash-checked saves and shared script revision tracking), DS-08 (MCP RAII transaction rollback, shared `projectRevision` fingerprint, non-undoable job-status separation, purge trash/quarantine).
   - DS-04 (read-only salvage, per-sidecar full deserialization quarantine, `.openvlsi/recovery/` backups including artwork and `.ovpro.orig`, exclusive repair lock + atomic manifest publish).
   - DS-12 (process registry for live child tracking, cancellable mapping/KLayout, graceful teardown without orphaning Yosys/OpenROAD, git timeouts).
3. **Core UX loops in GUI and Python:**
   - GUI-01 + DS-10 (async simulations/LVS/PEX/experiments in Jobs with cancel and progress; worker-process isolation for `libngspice` so hangs and crashes can't freeze the GUI), GUI-02 (persistent PCell worker + parameter-wired debounced preview + procedural editor with inline `run.log` console and live preview).
   - GUI-05 (real live Diagnostics panel wired to `validateSchematic` with click-to-navigate + pre-run preflight), GUI-06 (rubber-band wire preview, never disconnect on background release, screen-space pin hit area), GUI-11 (`QuantityLineEdit` using `parseSpiceQuantity`), GUI-07 (`Ctrl+S` dirty/save consistency), GUI-03 (async timing/import/`dot`/GDS with single import/export options dialogs), GUI-04 (non-recursive shallow index clone, async git with Cancel + stderr logs, first-run PDK onboarding card).
   - CLI-02 + CLI-03 (one CLI JSON/exit-code contract, global structured error flag, quiet stderr saves, complete `--help` flags, universal `-` stdin and named `--output`/`--timeout`/`--pdk` flags), CLI-06 (core config patch/upsert + diff-based minimum invalidation + no-op hash skip in core), CLI-07 (JSON package CLI / `openvlsi-cli package-*` + shared core package config file + project lockfile integration + git `logTail` errors).
   - PY-01 (real `openvlsipy` package or embedded submodules so `sim`/`pcells` always import), PY-03 (safe `removeLayoutItem`-backed remove + snapshot/handle naming), PY-04 remaining (docstrings + `.pyi` stubs via `nanobind.stubgen`), PY-06 (bind high-value missing operations & fix stale matrix `Core API` cells).
   - BLD-01 (cached xmake `option`s + isolated `check-build-fingerprint.sh`), BLD-03 (Python sysconfig/nanobind discovery, explicit `=1` fails configure, CI Python bindings job), BLD-04 (helper hash-stamp rebuilds honoring `-r`, flock cache, atomic helper install, package/docs alignment, opt-in OpenROAD CI smoke), BLD-05 (shared `PKG_CONFIG_PATH` export, `QT_PREFIX/lib/pkgconfig`, remove unused system `simdjson` gate, UI-test preflight checks).

### Wave 3 — Structural convergence (ongoing, incremental)

- ARCH-01: shared `openvlsilib` operation registry + shared JSON serializers for CLI, MCP, Python, and GUI; retire interface-specific business logic.
- GUI-08: single command/transaction-based undo with pointer-shared/delta snapshots (replacing full-`Project` deep copies, double serialization, and label heuristics).
- CLI-05: `batch` transactional executor with `--dry-run` and persisted sidecar checkpoints for cross-process CLI undo.
- ARCH-03 + ARCH-02: extract `ProjectDocumentController` / `SimulationJobController` / `ReportEditorController` out of `DocumentWindow` with headless `doctest` coverage; finish separating UI test bridge behind `ui_tests` option.
- BLD-07 + ARCH-01 equivalence suites: cross-platform PR compile matrix (macOS, Windows) and Linux debug leg; cross-interface model-equivalence tests.

---

## 9. Roadmap Alignment

Nearly all recommendations above fulfill acceptance criteria and principles **already written** in `docs/project/vision.md` and `docs/project/roadmap.md` — they close gaps in existing commitments rather than adding new scope:

| Roadmap / Vision commitment | Where it is stated | Relevant improvement IDs |
| --- | --- | --- |
| *"A failing command returns a structured error and nonzero exit status."* | `docs/project/roadmap.md:33` (Foundation acceptance criteria) | CLI-01, CLI-02, AG-07 |
| *"Invalid references and off-grid data are rejected with actionable diagnostics."* and *"Undo/redo restores exact model state."* | `docs/project/roadmap.md:58-60` | DS-01, DS-02, DS-09, GUI-05, GUI-08 |
| *"Selection and cross-probing by stable object ID"*, *"produce equivalent model changes for the same operation"* | `docs/project/roadmap.md:73,82` and `vision.md:14-21` | AG-06, AG-08, AG-10, CLI-06, PY-06, ARCH-01, AG-16 |
| GUI can start without a project and *"reports configuration errors clearly"* | `docs/project/roadmap.md:34` | GUI-04, GUI-05, GUI-14, BLD-05 |
| MCP *"resource, prompt, progress, cancellation, and error contracts"* and *"transactional agent operations, dry runs, previews, and audit events"* | `docs/project/roadmap.md:204,206` (Extensions and AI interfaces scope) | AG-03, AG-07, AG-12, AG-13, AG-14, CLI-05, DS-08 |
| *"Destructive agent changes require the configured approval policy"* and *"Agent operations are undoable and attributable to a session"* | `docs/project/roadmap.md:211-212` | AG-14 (`readOnlyHint`/`destructiveHint`), AG-02, DS-08, CLI-05 |
| *"MCP and ACP failures do not corrupt the project database."* | `docs/project/roadmap.md:214` | DS-04, DS-06, DS-08, DS-01 |
| Safe automation: *"scoped permissions, validation, preview or dry-run behavior where appropriate, undoable changes, and auditable results"* | `docs/project/vision.md:57-62` | AG-02, AG-07, AG-14, CLI-05, DS-05 |
| Project reproducibility and exact dependencies | `docs/project/vision.md:37-42,85` and `docs/project/roadmap.md:39` | BLD-02 (real commit + version fingerprint), DS-05 / DS-06 (`core.cpp` revision guard correctness), CLI-07 (project lockfile & hashes) |

**Respecting deferred scope:** `docs/project/roadmap.md:234-245` intentionally defers full analog optimization loops, Monte Carlo/yield optimization, complete DRC/LVS/PEX engine rewrites, broad plugin ecosystems, community package repositories, machine-learning-assisted design, and fully autonomous AI layout editing. None of the improvements above depend on those deferred items. The highest return right now comes from making the **existing vertical slice trustworthy, non-blocking, and self-consistent across GUI, CLI, MCP, and Python** — so when a human or an agent creates a schematic, simulates it, lays it out, and verifies it, every step does what OpenVLSI's own docs and status fields already say it does.
