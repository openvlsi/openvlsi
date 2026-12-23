#!/usr/bin/env python3
"""Write build_info_config.hpp only when content changes (keeps incremental builds fast)."""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path


def git_commit() -> str:
    override = os.environ.get("OPENVLSI_BUILD_COMMIT", "").strip()
    if override:
        return override
    try:
        r = subprocess.run(
            ["git", "rev-parse", "--short=12", "HEAD"],
            capture_output=True,
            text=True,
            timeout=10,
        )
        sha = r.stdout.strip()
        if r.returncode == 0 and sha:
            return sha
    except Exception:
        pass
    return "unknown"


def main() -> int:
    if len(sys.argv) != 9:
        print(
            "usage: gen_build_info_header.py <out> <version> <commit> <time> <type> <gui> <python> <openroad>",
            file=sys.stderr,
        )
        return 2
    args = sys.argv[1:9]
    out = Path(args[0])
    version, commit, build_time, build_type, gui, py, oroad = args[1:8]
    if not commit:
        commit = git_commit()
    content = "\n".join(
        [
            "#pragma once",
            f'#define OPENVLSI_BUILD_VERSION_VALUE "{version}"',
            f'#define OPENVLSI_BUILD_COMMIT_VALUE "{commit}"',
            f'#define OPENVLSI_BUILD_TIME_VALUE "{build_time}"',
            f'#define OPENVLSI_BUILD_TYPE_VALUE "{build_type}"',
            f"#define OPENVLSI_BUILD_HAS_GUI_VALUE {1 if gui == '1' else 0}",
            f"#define OPENVLSI_BUILD_HAS_PYTHON_VALUE {1 if py == '1' else 0}",
            f"#define OPENVLSI_BUILD_HAS_OPENROAD_VALUE {1 if oroad == '1' else 0}",
            "",
        ]
    )
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.is_file() and out.read_text(encoding="utf-8") == content:
        return 0
    out.write_text(content, encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
