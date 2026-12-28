"""Shared helpers for the OpenVLSI Python test entry points.

The helpers remove hardcoded ``build/<host>/<arch>/release`` paths from the
tests and docs:

* :func:`require_build_dir` honors ``OPENVLSI_BUILD_DIR`` and otherwise looks
  for ``build/<host>/<arch>/{release,debug}`` directories, preferring
  ``release`` and a directory that contains the requested files.
* :func:`load_openvlsipy` adds the discovered build directory and ``python/``
  to ``sys.path`` and imports the optional compiled bindings.  When the
  bindings are not built it prints an explicit ``SKIP:`` line instead of an
  import traceback.
* :func:`missing_tools` and :func:`skip` report external-tool sections that do
  not run on the current host.
"""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import sys
from typing import Iterable, Sequence

REPO_ROOT = Path(__file__).resolve().parents[1]

# Paths added by load_openvlsipy(); used when a test spawns a Python child.
_OPENVLSIPY_PATHS: list[str] = []


def skip(label: str, reason: str) -> None:
    """Report a skipped test section with a single, greppable line."""
    print(f"SKIP: {label}: {reason}")


def _build_candidates() -> list[Path]:
    configured = os.environ.get("OPENVLSI_BUILD_DIR")
    if configured:
        path = Path(configured).expanduser()
        if not path.is_absolute():
            path = REPO_ROOT / path
        return [path]

    build_root = REPO_ROOT / "build"
    if not build_root.is_dir():
        return []
    candidates: list[Path] = []
    for host_dir in sorted(path for path in build_root.iterdir() if path.is_dir()):
        for arch_dir in sorted(path for path in host_dir.iterdir() if path.is_dir()):
            for mode in ("release", "debug"):
                candidate = arch_dir / mode
                if candidate.is_dir():
                    candidates.append(candidate)
    # Prefer release builds across host/arch roots, then debug builds.
    candidates.sort(key=lambda path: (0 if path.name == "release" else 1, str(path)))
    return candidates


def build_candidates() -> list[Path]:
    """Return candidate build directories in deterministic search order."""
    return _build_candidates()


def _required_present(candidate: Path, name: str) -> bool:
    if (candidate / name).exists():
        return True
    return os.name == "nt" and (candidate / (name + ".exe")).exists()


def build_executable(build_dir: Path, name: str) -> Path:
    """Return the built executable path, including ``.exe`` on Windows."""
    if os.name == "nt":
        candidate = build_dir / (name + ".exe")
        if candidate.exists():
            return candidate
    return build_dir / name


def find_build_dir(required: Sequence[str] = ()) -> Path | None:
    """Find a build directory that contains every name in ``required``."""
    for candidate in _build_candidates():
        if not candidate.is_dir():
            continue
        if all(_required_present(candidate, name) for name in required):
            return candidate
    return None


def require_build_dir(required: Sequence[str] = (), *, purpose: str = "", hint: str = "") -> Path:
    """Return a build directory with ``required`` files or exit with guidance."""
    found = find_build_dir(required)
    if found is not None:
        return found

    configured = os.environ.get("OPENVLSI_BUILD_DIR")
    required_text = ", ".join(required) if required else "a build directory"
    lines = [f"Could not find an OpenVLSI build directory containing: {required_text}."]
    if purpose:
        lines.append(purpose)
    if configured:
        configured_path = Path(configured).expanduser()
        if not configured_path.is_absolute():
            configured_path = REPO_ROOT / configured_path
        if configured_path.is_dir():
            lines.append(
                f"OPENVLSI_BUILD_DIR={configured!r} does not contain the required build output."
            )
        else:
            lines.append(f"OPENVLSI_BUILD_DIR={configured!r} is not a directory.")
    candidates = _build_candidates()
    if candidates:
        lines.append("Searched: " + ", ".join(str(path) for path in candidates))
    else:
        lines.append(
            f"No build/<host>/<arch>/{{release,debug}} directory exists under {REPO_ROOT / 'build'}."
        )
    targets = hint or (" ".join(required) if required else "doctest openvlsi-cli openvlsi-mcp")
    lines.append("Build the targets first, for example:")
    lines.append(f"  xmake f -m debug -y && xmake build -y {targets}")
    lines.append(
        "or point OPENVLSI_BUILD_DIR at the directory containing them, e.g. "
        "OPENVLSI_BUILD_DIR=build/<host>/<arch>/<mode>."
    )
    raise SystemExit("\n".join(lines))


def add_build_paths(build_dir: Path) -> list[str]:
    """Insert ``build_dir`` and ``python/`` on ``sys.path`` and return them."""
    added: list[str] = []
    for path in (build_dir, REPO_ROOT / "python"):
        entry = str(path)
        if entry not in sys.path:
            sys.path.insert(0, entry)
        if entry not in added:
            added.append(entry)
        if entry not in _OPENVLSIPY_PATHS:
            _OPENVLSIPY_PATHS.append(entry)
    return added


def openvlsipy_search_paths() -> list[str]:
    """Return the build/python entries used to import openvlsipy."""
    return list(_OPENVLSIPY_PATHS)


def _python_extension_present(build_dir: Path) -> bool:
    for pattern in ("openvlsipy*.so", "openvlsipy*.pyd", "openvlsipy*.dylib"):
        if any(build_dir.glob(pattern)):
            return True
    return False


def import_openvlsipy(label: str = "openvlsipy tests"):
    """Import openvlsipy using an existing PYTHONPATH or build discovery.

    Returns ``None`` (after printing a ``SKIP:`` line) when the optional
    compiled bindings are not available.
    """
    try:
        import openvlsipy  # type: ignore

        return openvlsipy
    except ImportError as error:
        first_error = error

    configured = os.environ.get("OPENVLSI_BUILD_DIR")
    candidates = _build_candidates()
    existing = [path for path in candidates if path.is_dir()]
    if configured and not existing:
        raise SystemExit(
            f"OPENVLSI_BUILD_DIR={configured!r} does not exist. Point it at the "
            "directory containing the built targets, for example "
            "build/<host>/<arch>/<mode>."
        )

    searched: list[Path] = []
    for candidate in existing:
        searched.append(candidate)
        add_build_paths(candidate)
        try:
            import openvlsipy  # type: ignore

            return openvlsipy
        except ImportError as error:
            first_error = error
            for entry in reversed(openvlsipy_search_paths()):
                if entry in sys.path:
                    sys.path.remove(entry)
    if searched:
        reason = (
            "compiled openvlsipy module not found in "
            + ", ".join(str(path) for path in searched)
            + f" ({first_error})"
        )
    else:
        reason = f"no build directory with openvlsipy was found ({first_error})"
    skip(label, reason + "; build the optional bindings with: xmake build -y openvlsipy")
    return None


def load_openvlsipy(label: str = "openvlsipy tests"):
    """Import openvlsipy for ``label`` and report a SKIP when it is missing."""
    return import_openvlsipy(label)


def missing_tools(names: Iterable[str]) -> list[str]:
    """Return the tool names that are not executable on PATH.

    The same executable names and override variables are defined by the shared
    diagnostics probe in ``src/openvlsilib/diagnostics.cpp`` (``toolOverrides``):
    ``OPENVLSI_IVERILOG``, ``OPENVLSI_VVP``, ``OPENVLSI_NGSPICE``,
    ``OPENVLSI_YOSYS``, ``OPENVLSI_KLAYOUT``, ``OPENVLSI_OPENROAD_HELPER`` and
    ``OPENVLSI_OPENROAD``. Keep the names identical on both sides. This guard
    only inspects ``PATH``, so override variables do not affect the SKIP logic.
    """
    return [name for name in names if shutil.which(name) is None]


def require_tools(label: str, names: Iterable[str]) -> bool:
    """Return True when every named external tool is available.

    Otherwise print a single ``SKIP: <label>: missing external tool(s): ...``
    line so the runner and CI logs identify the skipped coverage.
    """
    missing = missing_tools(names)
    if missing:
        skip(label, "missing external tool(s): " + ", ".join(missing))
        return False
    return True
