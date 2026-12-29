#!/usr/bin/env python3
"""Check that documented interface surfaces match the built tools and source.

The capability matrix (``docs/developer/capabilities.md``) and the user
reference docs name CLI commands, MCP tools, and Python bindings.  This test
keeps those names in sync with the implementation so new surfaces cannot land
without documentation and removed surfaces cannot linger in the docs:

* CLI: ``openvlsi-cli --help`` (or the ``printHelp`` source text) is compared
  with dispatched commands in ``src/openvlsi-cli/main.cpp`` and commands
  documented in ``docs/user/automation/cli.md`` plus its reference pages under
  ``docs/user/automation/cli/``. Capability-matrix CLI names must exist;
  glob tokens such as ``simulation-corner-*`` must match at least one command.
* MCP: ``openvlsi-mcp`` is spawned and asked for ``initialize`` and
  ``tools/list`` (or the ``tool_builder``/``customTool``/``.name`` assignments
  in ``src/openvlsi-mcp/main.cpp`` are parsed) and compared with the Tools
  table in ``docs/user/automation/mcp.md`` and the matrix MCP column.
* Python: ``openvlsipy.<name>`` and ``<Class>.<member>`` names referenced by
  the matrix Python column and ``docs/user/automation/python.md`` are resolved against
  the built ``openvlsipy`` module, or against ``src/openvlsipy/module.cpp``
  and ``python/openvlsipy_*.py`` when the optional bindings are not built.

When the CLI, MCP, or Python binaries are not built the affected check prints
a clear ``SKIP:`` line and falls back to static source parsing instead of
failing.  The matrix shape (columns and non-empty cells) is always verified.

Internal aliases and external references live in
``tests/docs_parity_allowlist.json`` with a reason per entry; unused entries
fail so the allowlist cannot silently rot.

Run directly (build discovery matches the other Python tests) or through
``xmake test``::

    python3 tests/docs_parity_test.py
"""

from __future__ import annotations

import ast
import json
import re
import subprocess
import threading
from pathlib import Path

from _support import (
    REPO_ROOT,
    build_executable,
    find_build_dir,
    import_openvlsipy,
    skip,
)

CAPABILITIES_DOC = REPO_ROOT / "docs/developer/capabilities.md"
CLI_DOC = REPO_ROOT / "docs/user/automation/cli.md"
CLI_DIR = REPO_ROOT / "docs/user/automation/cli"
CLI_DOCS = [CLI_DOC, *sorted(CLI_DIR.glob("*.md"))]
MCP_DOC = REPO_ROOT / "docs/user/automation/mcp.md"
PYTHON_DOC = REPO_ROOT / "docs/user/automation/python.md"
ALLOWLIST_PATH = REPO_ROOT / "tests/docs_parity_allowlist.json"
CLI_SOURCE = REPO_ROOT / "src/openvlsi-cli/main.cpp"
MCP_SOURCE = REPO_ROOT / "src/openvlsi-mcp/main.cpp"
PYTHON_MODULE_SOURCE = REPO_ROOT / "src/openvlsipy/module.cpp"
PYTHON_PCELLS = REPO_ROOT / "python/openvlsipy_pcells.py"
PYTHON_SIM = REPO_ROOT / "python/openvlsipy_sim.py"

EXPECTED_COLUMNS = ["Operation", "Core", "GUI", "CLI", "MCP", "Python"]
MCP_PLACEHOLDERS = {"—", "Core API"}
FILE_SUFFIXES = (".so", ".pyd", ".dylib", ".py", ".md", ".json", ".sh", ".txt")

failures: list[str] = []


def fail(message: str) -> None:
    failures.append(message)


class Row:
    def __init__(
        self, operation: str, cells: dict[str, str], tokens: dict[str, list[str]]
    ):
        self.operation = operation
        self.cells = cells
        self.tokens = tokens


# ---------------------------------------------------------------------------
# Capability matrix
# ---------------------------------------------------------------------------


def parse_capabilities() -> list[Row]:
    rows: list[Row] = []
    table_lines = [
        line.strip()
        for line in CAPABILITIES_DOC.read_text(encoding="utf-8").splitlines()
        if line.strip().startswith("|")
    ]
    if not table_lines:
        fail("docs/developer/capabilities.md has no capability matrix table")
        return rows

    header = [cell.strip() for cell in table_lines[0].strip("|").split("|")]
    if header != EXPECTED_COLUMNS:
        fail(f"capabilities matrix columns must be {EXPECTED_COLUMNS}, found {header}")
    if len(table_lines) < 3:
        fail("capabilities matrix table has no data rows")

    for index, line in enumerate(table_lines[1:], start=2):
        cells = [cell.strip() for cell in line.strip("|").split("|")]
        if all(re.fullmatch(r":?-{3,}:?", cell) for cell in cells):
            continue
        if len(cells) != len(header):
            fail(
                f"capabilities matrix row {index} has {len(cells)} cells, "
                f"expected {len(header)}: {line!r}"
            )
            continue
        for column, cell in zip(header, cells):
            if not cell:
                fail(f"capabilities matrix row {index} has an empty {column} cell")
        operation = cells[0]
        cell_map = dict(zip(header, cells))
        token_map = {
            column: re.findall(r"`([^`]+)`", cell_map.get(column, ""))
            for column in ("CLI", "MCP", "Python")
        }
        if "MCP" in cell_map and not token_map["MCP"]:
            if cell_map["MCP"] not in MCP_PLACEHOLDERS:
                fail(
                    f"capabilities matrix row {operation!r} has an MCP cell without tools "
                    f"and without an explicit placeholder ({sorted(MCP_PLACEHOLDERS)}): "
                    f"{cell_map['MCP']!r}"
                )
        rows.append(Row(operation, cell_map, token_map))

    return rows


# ---------------------------------------------------------------------------
# Allowlist
# ---------------------------------------------------------------------------


def load_allowlist() -> dict[str, dict[str, str]]:
    raw = json.loads(ALLOWLIST_PATH.read_text(encoding="utf-8"))
    sections: dict[str, dict[str, str]] = {}
    for key in (
        "cli_undocumented_commands",
        "cli_external_executables",
        "mcp_undocumented_tools",
        "python_external_references",
    ):
        entries = {}
        for entry in raw.get(key, []):
            name = entry.get("name", "")
            reason = entry.get("reason", "")
            if not name or not reason:
                fail(
                    f"tests/docs_parity_allowlist.json entry in {key} needs name and reason"
                )
                continue
            entries[name] = reason
        sections[key] = entries
    return sections


def check_allowlist_usage(
    section: str, entries: dict[str, str], used: set[str], context: str
) -> None:
    stale = sorted(set(entries) - used)
    if stale:
        fail(
            f"tests/docs_parity_allowlist.json {section} entries are unused ({context}): "
            + ", ".join(stale)
        )


# ---------------------------------------------------------------------------
# CLI surface
# ---------------------------------------------------------------------------


def parse_help_commands(text: str) -> set[str]:
    commands: set[str] = set()
    for line in text.splitlines():
        match = re.match(r"^  ([a-z][a-z0-9-]*)(?: |$)", line)
        if match:
            commands.add(match.group(1))
    return commands


def decode_cpp_literal(literal: str) -> str:
    replacements = {"n": "\n", "t": "\t", '"': '"', "'": "'", "\\": "\\"}
    result: list[str] = []
    index = 0
    while index < len(literal):
        char = literal[index]
        if char == "\\" and index + 1 < len(literal):
            result.append(replacements.get(literal[index + 1], literal[index + 1]))
            index += 2
        else:
            result.append(char)
            index += 1
    return "".join(result)


def static_cli_help_commands() -> set[str]:
    source = CLI_SOURCE.read_text(encoding="utf-8")
    start = source.find("void printHelp()")
    if start < 0:
        raise RuntimeError("void printHelp() not found in src/openvlsi-cli/main.cpp")
    end = source.find("\n}", start)
    if end < 0:
        raise RuntimeError("end of printHelp() not found in src/openvlsi-cli/main.cpp")
    body = source[start:end]
    text = "".join(
        decode_cpp_literal(match.group(1))
        for match in re.finditer(r'"((?:[^"\\]|\\.)*)"', body)
    )
    return parse_help_commands(text)


def runtime_cli_help_commands(executable: Path) -> set[str]:
    process = subprocess.run(
        [str(executable), "--help"],
        cwd=str(REPO_ROOT),
        capture_output=True,
        text=True,
        timeout=60,
    )
    if process.returncode != 0:
        raise RuntimeError(
            f"exit code {process.returncode}: {process.stderr.strip()[:500]}"
        )
    commands = parse_help_commands(process.stdout)
    if not commands:
        raise RuntimeError("no commands found in --help output")
    return commands


def static_cli_dispatch_commands() -> set[str]:
    source = CLI_SOURCE.read_text(encoding="utf-8")
    return {
        match
        for match in re.findall(r'command == "([^"]+)"', source)
        if re.fullmatch(r"[a-z][a-z0-9-]*", match)
    }


def documented_cli_commands() -> set[str]:
    commands: set[str] = set()
    for path in CLI_DOCS:
        for line in path.read_text(encoding="utf-8").splitlines():
            match = re.match(r"^\s*openvlsi-cli\s+([a-z][a-z0-9-]*)", line)
            if match:
                commands.add(match.group(1))
    return commands


def check_cli(rows: list[Row], allowlist: dict[str, dict[str, str]]) -> None:
    executable: Path | None = None
    build_dir = find_build_dir(("openvlsi-cli",))
    if build_dir is not None:
        executable = build_executable(build_dir, "openvlsi-cli")
        try:
            help_commands = runtime_cli_help_commands(executable)
            source_label = f"runtime ({executable})"
        except Exception as error:  # noqa: BLE001 - report and fall back to source
            fail(f"openvlsi-cli --help failed: {error}")
            skip(
                "docs parity CLI runtime check",
                "openvlsi-cli --help failed; using source",
            )
            help_commands = static_cli_help_commands()
            source_label = "static source"
    else:
        skip(
            "docs parity CLI runtime check",
            "openvlsi-cli not built; validating against src/openvlsi-cli/main.cpp",
        )
        help_commands = static_cli_help_commands()
        source_label = "static source"

    dispatch_commands = static_cli_dispatch_commands()
    doc_commands = documented_cli_commands()
    allowed_undocumented = set(allowlist["cli_undocumented_commands"])
    external_executables = set(allowlist["cli_external_executables"])

    if not dispatch_commands:
        fail("no dispatched commands parsed from src/openvlsi-cli/main.cpp")
    if not doc_commands:
        fail("no commands parsed from docs/user/automation/cli.md and reference pages")

    missing_docs = sorted(dispatch_commands - doc_commands - allowed_undocumented)
    if missing_docs:
        fail(
            "dispatched CLI commands missing from docs/user/automation/cli: "
            + ", ".join(missing_docs)
        )
    missing_help = sorted(dispatch_commands - help_commands - allowed_undocumented)
    if missing_help:
        fail(
            "dispatched CLI commands missing from openvlsi-cli --help: "
            + ", ".join(missing_help)
        )
    stale_docs = sorted(doc_commands - dispatch_commands)
    if stale_docs:
        fail(
            "docs/user/automation/cli documents commands that are not dispatched: "
            + ", ".join(stale_docs)
        )
    stale_help = sorted(help_commands - dispatch_commands)
    if stale_help:
        fail(
            "openvlsi-cli --help lists commands that are not dispatched: "
            + ", ".join(stale_help)
        )

    used_undocumented: set[str] = set()
    for name in allowed_undocumented:
        if name in dispatch_commands and (
            name not in help_commands or name not in doc_commands
        ):
            used_undocumented.add(name)
    check_allowlist_usage(
        "cli_undocumented_commands",
        allowlist["cli_undocumented_commands"],
        used_undocumented,
        "dispatched command must be missing from --help or docs/user/automation/cli.md",
    )

    used_external: set[str] = set()
    for row in rows:
        for token in row.tokens["CLI"]:
            command = token.strip()
            if command.startswith("openvlsi-cli "):
                parts = command.split()
                if len(parts) < 2:
                    fail(
                        f"capabilities row {row.operation!r} has malformed CLI token {token!r}"
                    )
                    continue
                command = parts[1]
            if command in external_executables:
                used_external.add(command)
                continue
            if "*" in command:
                prefix = command.split("*", 1)[0]
                if not any(existing.startswith(prefix) for existing in help_commands):
                    fail(
                        f"capabilities row {row.operation!r} CLI pattern {token!r} "
                        "matches no openvlsi-cli command"
                    )
                continue
            if command not in help_commands:
                fail(
                    f"capabilities row {row.operation!r} names CLI command {command!r} "
                    "which is not an openvlsi-cli command"
                )
    check_allowlist_usage(
        "cli_external_executables",
        allowlist["cli_external_executables"],
        used_external,
        "capabilities.md CLI column must reference the executable",
    )

    print(
        "docs parity CLI: "
        f"{len(help_commands)} help commands, {len(dispatch_commands)} dispatched, "
        f"{len(doc_commands)} documented in docs/user/automation/cli.md + {len(CLI_DOCS) - 1} reference pages "
        f"[{source_label}]; "
        f"allowlisted undoc={sorted(allowed_undocumented)}, external={sorted(external_executables)}"
    )


# ---------------------------------------------------------------------------
# MCP surface
# ---------------------------------------------------------------------------


def read_mcp_line(process: subprocess.Popen[str], timeout: float = 30.0) -> str:
    result: dict[str, object] = {}

    def reader() -> None:
        try:
            result["line"] = process.stdout.readline()
        except Exception as error:  # noqa: BLE001 - forwarded to caller
            result["error"] = error

    thread = threading.Thread(target=reader, daemon=True)
    thread.start()
    thread.join(timeout)
    if thread.is_alive():
        raise TimeoutError("timed out waiting for openvlsi-mcp response")
    if "error" in result:
        raise RuntimeError(str(result["error"]))
    return str(result.get("line", ""))


def mcp_rpc_call(
    process: subprocess.Popen[str], request_id: int, method: str, params: dict
) -> dict:
    request = {"jsonrpc": "2.0", "id": request_id, "method": method, "params": params}
    assert process.stdin is not None
    process.stdin.write(json.dumps(request) + "\n")
    process.stdin.flush()
    while True:
        line = read_mcp_line(process)
        if not line:
            code = process.poll()
            raise RuntimeError(f"openvlsi-mcp closed the connection (exit code {code})")
        try:
            message = json.loads(line)
        except json.JSONDecodeError as error:
            raise RuntimeError(f"invalid JSON-RPC line: {line[:300]!r}") from error
        if message.get("id") != request_id:
            continue
        if "error" in message:
            raise RuntimeError(json.dumps(message["error"]))
        return message["result"]


def runtime_mcp_tools(executable: Path) -> set[str]:
    process = subprocess.Popen(
        [str(executable)],
        cwd=str(REPO_ROOT),
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        mcp_rpc_call(
            process,
            1,
            "initialize",
            {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {"name": "docs-parity-test", "version": "1"},
            },
        )
        result = mcp_rpc_call(process, 2, "tools/list", {})
        tools = {tool["name"] for tool in result.get("tools", [])}
        if not tools:
            raise RuntimeError("tools/list returned no tools")
        return tools
    finally:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()


def static_mcp_tools() -> set[str]:
    source = MCP_SOURCE.read_text(encoding="utf-8")
    start = source.find("std::vector<agentsdk::mcp::tool> tools;")
    end = source.find("return tools;", start)
    if start < 0 or end < 0:
        raise RuntimeError("MCP tool list block not found in src/openvlsi-mcp/main.cpp")
    region = source[start:end]
    names = set(re.findall(r'tool_builder\(\s*"([A-Za-z0-9_]+)"', region))
    names |= set(re.findall(r'customTool\(\s*"([A-Za-z0-9_]+)"', region))
    names |= set(re.findall(r'\.name\s*=\s*"([A-Za-z0-9_]+)"', region))
    return names


def documented_mcp_tools() -> set[str]:
    text = MCP_DOC.read_text(encoding="utf-8")
    if "## Tools" not in text:
        fail("docs/user/automation/mcp.md has no ## Tools section")
        return set()
    section = text.split("## Tools", 1)[1].split("\n## ", 1)[0]
    tools: set[str] = set()
    for line in section.splitlines():
        line = line.strip()
        if not line.startswith("|"):
            continue
        cells = [cell.strip() for cell in line.strip("|").split("|")]
        if not cells or re.fullmatch(r":?-{3,}:?", cells[0]) or cells[0] == "Tool":
            continue
        tools.update(re.findall(r"`([A-Za-z0-9_]+)`", cells[0]))
    return tools


def check_mcp(rows: list[Row], allowlist: dict[str, dict[str, str]]) -> None:
    build_dir = find_build_dir(("openvlsi-mcp",))
    if build_dir is not None:
        executable = build_executable(build_dir, "openvlsi-mcp")
        try:
            tools = runtime_mcp_tools(executable)
            source_label = f"runtime ({executable})"
        except Exception as error:  # noqa: BLE001 - report and fall back to source
            fail(f"openvlsi-mcp tools/list failed: {error}")
            skip(
                "docs parity MCP runtime check",
                "openvlsi-mcp tools/list failed; using source",
            )
            tools = static_mcp_tools()
            source_label = "static source"
    else:
        skip(
            "docs parity MCP runtime check",
            "openvlsi-mcp not built; validating against src/openvlsi-mcp/main.cpp",
        )
        tools = static_mcp_tools()
        source_label = "static source"

    if not tools:
        fail("no MCP tools parsed from src/openvlsi-mcp/main.cpp")
    documented = documented_mcp_tools()
    allowed_undocumented = set(allowlist["mcp_undocumented_tools"])

    missing_docs = sorted(tools - documented - allowed_undocumented)
    if missing_docs:
        fail(
            "MCP tools missing from docs/user/automation/mcp.md: "
            + ", ".join(missing_docs)
        )
    documented_not_running = sorted(documented - tools)
    if documented_not_running:
        fail(
            "docs/user/automation/mcp.md names tools the server does not expose: "
            + ", ".join(documented_not_running)
        )

    used_undocumented: set[str] = set()
    for name in allowed_undocumented:
        if name in tools and name not in documented:
            used_undocumented.add(name)
    check_allowlist_usage(
        "mcp_undocumented_tools",
        allowlist["mcp_undocumented_tools"],
        used_undocumented,
        "tool must be served but undocumented in docs/user/automation/mcp.md",
    )

    for row in rows:
        for token in row.tokens["MCP"]:
            if token not in tools:
                fail(
                    f"capabilities row {row.operation!r} names MCP tool {token!r} "
                    "which openvlsi-mcp does not expose"
                )

    print(
        "docs parity MCP: "
        f"{len(tools)} tools, {len(documented)} documented in docs/user/automation/mcp.md "
        f"[{source_label}]; allowlisted undoc={sorted(allowed_undocumented)}"
    )


# ---------------------------------------------------------------------------
# Python surface
# ---------------------------------------------------------------------------


def top_level_python_names(path: Path) -> set[str]:
    tree = ast.parse(path.read_text(encoding="utf-8"))
    names: set[str] = set()
    for node in tree.body:
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            names.add(node.name)
        elif isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name):
                    names.add(target.id)
                    if target.id == "__all__" and isinstance(
                        node.value, (ast.List, ast.Tuple)
                    ):
                        for element in node.value.elts:
                            if isinstance(element, ast.Constant) and isinstance(
                                element.value, str
                            ):
                                names.add(element.value)
    return names


class PythonSurface:
    def __init__(
        self,
        module_members: set[str],
        classes: dict[str, set[str]],
        submodules: dict[str, set[str]],
        label: str,
    ):
        self.module_members = module_members
        self.classes = classes
        self.submodules = submodules
        self.label = label

    def resolve(self, token: str) -> bool | None:
        """Resolve a documented name; None means it is not a Python reference."""
        token = token.strip()
        token = token.split("(", 1)[0].strip()
        if not token or token.endswith(FILE_SUFFIXES):
            return None
        if token.startswith("openvlsipy."):
            chain = token.split(".")[1:]
            root = chain[0]
            if root not in self.module_members:
                return False
            if len(chain) == 1:
                return True
            if root in self.submodules:
                return chain[1] in self.submodules[root]
            if root in self.classes:
                return chain[1] in self.classes[root]
            return False
        if "." in token:
            cls, member = token.split(".", 1)
            if cls in self.classes:
                return member in self.classes[cls]
            return None
        return token in self.module_members


def static_python_surface() -> PythonSurface:
    source = PYTHON_MODULE_SOURCE.read_text(encoding="utf-8")
    classes: dict[str, set[str]] = {}
    for part in re.split(r"(?=nb::class_<)", source):
        match = re.match(r'nb::class_<[^>]+>\(module,\s*"([A-Za-z0-9_]+)"', part)
        if not match:
            continue
        members = set(
            re.findall(
                r'\.(?:def|def_rw|def_prop_ro|def_prop_wo|def_static)\(\s*"([A-Za-z0-9_]+)"',
                part,
            )
        )
        classes[match.group(1)] = members
    functions = set(re.findall(r'module\.def\(\s*"([A-Za-z0-9_]+)"', source))
    attributes = set(re.findall(r'module\.attr\(\s*"([A-Za-z0-9_]+)"', source))
    module_members = functions | set(classes) | attributes
    submodules = {
        "pcells": top_level_python_names(PYTHON_PCELLS),
        "sim": top_level_python_names(PYTHON_SIM),
    }
    return PythonSurface(
        module_members, classes, submodules, "static source (src/openvlsipy/module.cpp)"
    )


def runtime_python_surface(module) -> PythonSurface:
    module_members = {name for name in dir(module) if not name.startswith("_")}
    classes: dict[str, set[str]] = {}
    for name in module_members:
        value = getattr(module, name)
        if isinstance(value, type):
            classes[name] = {
                member for member in dir(value) if not member.startswith("_")
            }
    submodules: dict[str, set[str]] = {}
    for name, path in (("pcells", PYTHON_PCELLS), ("sim", PYTHON_SIM)):
        value = getattr(module, name, None)
        if value is None:
            submodules[name] = top_level_python_names(path)
        else:
            submodules[name] = {
                member for member in dir(value) if not member.startswith("_")
            }
    module_file = getattr(module, "__file__", "compiled extension")
    return PythonSurface(
        module_members, classes, submodules, f"built module ({module_file})"
    )


def strip_fenced_blocks(text: str) -> str:
    output: list[str] = []
    in_fence = False
    for line in text.splitlines():
        if line.strip().startswith("```"):
            in_fence = not in_fence
            continue
        if not in_fence:
            output.append(line)
    return "\n".join(output)


def documented_python_references(class_names: set[str]) -> set[str]:
    body = strip_fenced_blocks(PYTHON_DOC.read_text(encoding="utf-8"))
    tokens = re.findall(r"`([^`\n]+)`", body)
    references: set[str] = set()
    for token in tokens:
        references.update(
            match.group(0)
            for match in re.finditer(
                r"\bopenvlsipy(?:\.[A-Za-z_][A-Za-z0-9_]*)+", token
            )
        )
        for class_name in class_names:
            references.update(
                match.group(0)
                for match in re.finditer(
                    rf"\b{re.escape(class_name)}(\.[A-Za-z_][A-Za-z0-9_]*)+", token
                )
            )
    return references


def check_python(rows: list[Row], allowlist: dict[str, dict[str, str]]) -> None:
    module = import_openvlsipy("docs parity Python built module")
    if module is not None:
        surface = runtime_python_surface(module)
    else:
        surface = static_python_surface()
    allowed_external = set(allowlist["python_external_references"])

    used_external: set[str] = set()
    resolved = 0

    # Every backticked name in the matrix Python column must resolve (or be an
    # allowlisted external package reference).
    for row in rows:
        for token in row.tokens["Python"]:
            if token in allowed_external:
                used_external.add(token)
                continue
            result = surface.resolve(token)
            if result is True:
                resolved += 1
            elif result is None:
                fail(
                    f"capabilities row {row.operation!r}: Python column token {token!r} "
                    "is not a recognized Python reference"
                )
            else:
                fail(
                    f"capabilities row {row.operation!r}: Python name {token!r} "
                    f"does not exist in {surface.label}"
                )

    # Qualified references in the user API guide are checked when they resolve
    # to the module or a binding class; non-identifier tokens (file names) are
    # ignored.
    for token in sorted(documented_python_references(set(surface.classes))):
        if token in allowed_external:
            used_external.add(token)
            continue
        result = surface.resolve(token)
        if result is True:
            resolved += 1
        elif result is False:
            fail(
                f"docs/user/automation/python.md: Python name {token!r} does not exist in {surface.label}"
            )

    check_allowlist_usage(
        "python_external_references",
        allowlist["python_external_references"],
        used_external,
        "matrix or docs/user/automation/python.md must reference the name",
    )

    print(
        "docs parity Python: "
        f"{resolved} documented names resolved, {len(used_external)} external allowlisted, "
        f"{len(surface.classes)} classes [{surface.label}]"
    )


def main() -> int:
    rows = parse_capabilities()
    allowlist = load_allowlist()
    check_cli(rows, allowlist)
    check_mcp(rows, allowlist)
    check_python(rows, allowlist)

    if failures:
        for message in failures:
            print(f"FAIL: {message}")
        print(f"docs parity: {len(failures)} failure(s)")
        return 1
    print(f"docs parity: PASS ({len(rows)} capability rows)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
