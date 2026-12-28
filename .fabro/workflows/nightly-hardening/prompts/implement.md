You are the implementation stage of an autonomous Fabro workflow running in a
Docker sandbox on a checkout of `openvlsi/openvlsi`.

Workflow goal: {{ goal }}

Before changing anything:
1. Read `AGENTS.md` if present, plus `docs/developer/building.md` and
   `docs/user/automation/agent-cookbook.md`.
2. Inspect recent git history and the current worktree. The setup stage already
   ran `git submodule update --init --recursive` and built `openvlsi-cli` and
   `openvlsi-mcp` under `build/linux/x86_64/release/`.
3. Use the `openvlsi` MCP server tools (project, schematic, layout, simulation,
   DRC, LVS, PEX, implementation) or `openvlsi-cli` for OpenVLSI domain work.

Task:
- Pick ONE small, self-contained, high-value improvement that fits the goal and
  can be completed in this session: a bug fix with a regression test, missing
  test coverage, docs/code drift, or build/CI hygiene.
- Keep the change focused; do not refactor broadly or touch unrelated files.
- Add or update deterministic tests (C++ doctest, Python test, or
  `tests/mcp_tools_smoke.py`) where applicable.
- Use `OPENVLSI_ENABLE_OPENROAD=0` for builds and tests unless the change
  specifically requires the OpenROAD helper.
- Run the relevant build/tests before finishing. Do not push branches or open
  pull requests yourself; Fabro checkpoints the working branch and pushes it
  after the verification stage.

Finish with a concise summary of what changed and the verification commands and
results you observed. If no safe, valuable change is possible, say why and leave
the working tree clean.
