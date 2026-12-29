#!/usr/bin/env python3
"""Opt-in OpenROAD SDK smoke test (RAK-22 / P4a).

This script is NOT part of the fast doctest suite. It drives the real
``openvlsi-openroad`` helper on a self-contained fixture and checks the
physical contract of the native floorplan/placement stages:

* configured pins land on the requested die sides in the requested order,
  including a nonzero/negative die origin (the RAK-8 origin fix);
* placement retains the floorplan pin locations;
* ``--with-macros``: configured macros are fixed at the requested
  location/orientation and retained by placement;
* an unknown pin (and, with ``--with-macros``, an unknown macro) fails the
  floorplan stage with the offending name.

The helper is resolved from ``--helper``, ``OPENVLSI_OPENROAD_HELPER``, the
xmake build directory, the pinned OpenROAD source cache, or ``PATH``. When no
helper is available the script exits with status 2 and explains how to build
one (``scripts/build-openvlsi-openroad.sh``).

Typical opt-in manual/nightly gate::

    python3 tests/openroad_sdk_smoke.py
    python3 tests/openroad_sdk_smoke.py --with-macros   # include fixed-macro scenario
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parent.parent

# Die: (-10, -5) to (90, 95) microns -> DBU 1000/um.
DIE_MICRONS = (-10, -5, 90, 95)
DIE_DBU = (-10000, -5000, 90000, 95000)
CORE_MICRONS = (0, 0, 80, 80)

# Requested pin placement, in requested order per side.
PIN_PLACEMENTS = [
    ("left", "a"),
    ("left", "b"),
    ("right", "c"),
    ("top", "d"),
    ("bottom", "clk"),
]

MACRO_CELL = "sram_256x16"
MACRO_LOCATION_MICRONS = (20, 20)
MACRO_ORIENTATION = "r0"
# DEF orientation for r0.
MACRO_DEF_ORIENTATION = "N"

TECH_LEF = """VERSION 5.8 ;
BUSBITCHARS "[]" ;
DIVIDERCHAR "/" ;
UNITS
  DATABASE MICRONS 1000 ;
END UNITS
MANUFACTURINGGRID 0.005 ;

LAYER metal1
  TYPE ROUTING ;
  DIRECTION HORIZONTAL ;
  PITCH 0.2 ;
  WIDTH 0.1 ;
  SPACING 0.1 ;
END metal1

LAYER metal2
  TYPE ROUTING ;
  DIRECTION VERTICAL ;
  PITCH 0.2 ;
  WIDTH 0.1 ;
  SPACING 0.1 ;
END metal2

LAYER via1
  TYPE CUT ;
  SPACING 0.1 ;
END via1

SITE unit
  CLASS CORE ;
  SYMMETRY Y ;
  SIZE 0.2 BY 1.4 ;
END unit

END LIBRARY
"""

CELLS_LEF = """VERSION 5.8 ;
BUSBITCHARS "[]" ;
DIVIDERCHAR "/" ;

MACRO INV_X1
  CLASS CORE ;
  ORIGIN 0 0 ;
  FOREIGN INV_X1 0 0 ;
  SIZE 0.6 BY 1.4 ;
  SYMMETRY X Y ;
  SITE unit ;
  PIN A
    DIRECTION INPUT ;
    USE SIGNAL ;
    PORT
      LAYER metal1 ;
        RECT 0.1 0.3 0.3 0.5 ;
    END
  END A
  PIN Y
    DIRECTION OUTPUT ;
    USE SIGNAL ;
    PORT
      LAYER metal1 ;
        RECT 0.3 0.9 0.5 1.1 ;
    END
  END Y
END INV_X1

MACRO BUF_X1
  CLASS CORE ;
  ORIGIN 0 0 ;
  FOREIGN BUF_X1 0 0 ;
  SIZE 0.6 BY 1.4 ;
  SYMMETRY X Y ;
  SITE unit ;
  PIN A
    DIRECTION INPUT ;
    USE SIGNAL ;
    PORT
      LAYER metal1 ;
        RECT 0.1 0.3 0.3 0.5 ;
    END
  END A
  PIN Y
    DIRECTION OUTPUT ;
    USE SIGNAL ;
    PORT
      LAYER metal1 ;
        RECT 0.3 0.9 0.5 1.1 ;
    END
  END Y
END BUF_X1

MACRO sram_256x16
  CLASS BLOCK ;
  ORIGIN 0 0 ;
  FOREIGN sram_256x16 0 0 ;
  SIZE 4.0 BY 4.0 ;
  SYMMETRY X Y ;
  PIN CLK
    DIRECTION INPUT ;
    USE CLOCK ;
    PORT
      LAYER metal1 ;
        RECT 0.0 1.0 0.2 1.2 ;
    END
  END CLK
END sram_256x16

END LIBRARY
"""

LIBERTY = """library (smoke_lib) {
  delay_model : table_lookup ;
  time_unit : "1ns" ;
  voltage_unit : "1V" ;
  current_unit : "1mA" ;
  pulling_resistance_unit : "1kohm" ;
  leakage_power_unit : "1nW" ;
  capacitive_load_unit (1, pf) ;
  slew_lower_threshold_pct_rise : 20.0 ;
  slew_lower_threshold_pct_fall : 20.0 ;
  slew_upper_threshold_pct_rise : 80.0 ;
  slew_upper_threshold_pct_fall : 80.0 ;
  input_threshold_pct_rise : 50.0 ;
  input_threshold_pct_fall : 50.0 ;
  output_threshold_pct_rise : 50.0 ;
  output_threshold_pct_fall : 50.0 ;
  nom_process : 1.0 ;
  nom_temperature : 25.0 ;
  nom_voltage : 1.0 ;
  lu_table_template (delay_template) {
    variable_1 : input_net_transition ;
    variable_2 : total_output_net_capacitance ;
    index_1 ("0.01, 0.5") ;
    index_2 ("0.001, 0.05") ;
  }
  cell (INV_X1) {
    area : 0.84 ;
    cell_leakage_power : 0.01 ;
    pin (A) {
      direction : input ;
      capacitance : 0.002 ;
      rise_capacitance : 0.002 ;
      fall_capacitance : 0.002 ;
    }
    pin (Y) {
      direction : output ;
      function : "!A" ;
      max_capacitance : 0.1 ;
      timing () {
        related_pin : "A" ;
        timing_sense : negative_unate ;
        cell_rise (delay_template) {
          values ("0.02, 0.04", "0.05, 0.08") ;
        }
        cell_fall (delay_template) {
          values ("0.02, 0.04", "0.05, 0.08") ;
        }
        rise_transition (delay_template) {
          values ("0.01, 0.03", "0.04, 0.06") ;
        }
        fall_transition (delay_template) {
          values ("0.01, 0.03", "0.04, 0.06") ;
        }
      }
    }
  }
  cell (BUF_X1) {
    area : 0.84 ;
    cell_leakage_power : 0.01 ;
    pin (A) {
      direction : input ;
      capacitance : 0.002 ;
    }
    pin (Y) {
      direction : output ;
      function : "A" ;
      timing () {
        related_pin : "A" ;
        timing_sense : positive_unate ;
        cell_rise (delay_template) {
          values ("0.02, 0.04", "0.05, 0.08") ;
        }
        cell_fall (delay_template) {
          values ("0.02, 0.04", "0.05, 0.08") ;
        }
        rise_transition (delay_template) {
          values ("0.01, 0.03", "0.04, 0.06") ;
        }
        fall_transition (delay_template) {
          values ("0.01, 0.03", "0.04, 0.06") ;
        }
      }
    }
  }
  cell (sram_256x16) {
    area : 16.0 ;
    dont_use : true ;
    pin (CLK) {
      direction : input ;
      clock : true ;
      capacitance : 0.01 ;
    }
  }
}
"""

NETLIST = """module smoke_top (
  input clk,
  input a,
  input b,
  input d,
  input spare,
  output c
);
  wire n1;
  INV_X1 u_inv (.A(a), .Y(n1));
  BUF_X1 u_buf (.A(b), .Y(c));
endmodule
"""

MACRO_NETLIST = """module smoke_top (
  input clk,
  input a,
  input b,
  input d,
  input spare,
  output c
);
  wire n1;
  INV_X1 u_inv (.A(a), .Y(n1));
  BUF_X1 u_buf (.A(b), .Y(c));
  sram_256x16 u_sram (.CLK(clk));
endmodule
"""


class SmokeFailure(RuntimeError):
    pass


def find_helper(explicit: str | None) -> Path:
    candidates: list[Path] = []
    configured = explicit or os.environ.get("OPENVLSI_OPENROAD_HELPER")
    if configured:
        candidates.append(Path(configured))
    for pattern in ("openvlsi-openroad", "openvlsi-openroad.exe"):
        candidates.extend(sorted((REPO_ROOT / "build").glob(f"*/**/{pattern}")))
    cache = Path.home() / ".cache" / "openvlsi" / "openroad-sdk"
    if cache.is_dir():
        for pattern in ("openvlsi-openroad", "openvlsi-openroad.exe"):
            candidates.extend(sorted(cache.glob(f"OpenROAD-*/bazel-bin/openvlsi_openroad/{pattern}")))
    on_path = shutil.which("openvlsi-openroad")
    if on_path:
        candidates.append(Path(on_path))
    for candidate in candidates:
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return candidate
    print(
        "openroad_sdk_smoke: no openvlsi-openroad helper found.\n"
        "Build one with scripts/build-openvlsi-openroad.sh (requires bazelisk/bazel and the\n"
        "pinned OpenROAD/OpenSTA sources), or point OPENVLSI_OPENROAD_HELPER / --helper at an\n"
        "existing binary.",
        file=sys.stderr,
    )
    raise SystemExit(2)


def write_fixtures(fixture: Path) -> None:
    fixture.mkdir(parents=True, exist_ok=True)
    (fixture / "tech.lef").write_text(TECH_LEF)
    (fixture / "cells.lef").write_text(CELLS_LEF)
    (fixture / "smoke_lib.lib").write_text(LIBERTY)
    (fixture / "smoke_top.v").write_text(NETLIST)
    (fixture / "smoke_macro.v").write_text(MACRO_NETLIST)


def run_helper(helper: Path, arguments: list[str], expect_success: bool = True) -> tuple[int, str, str]:
    command = [str(helper), *arguments]
    print("+", " ".join(command))
    completed = subprocess.run(command, capture_output=True, text=True)
    output = completed.stdout.strip()
    if completed.stderr.strip():
        print(completed.stderr.strip())
    if output:
        # The helper prints one JSON result line; surface only the summary to
        # keep logs short but still surface the error text on failure.
        try:
            payload = json.loads(output.splitlines()[-1])
            print(
                "  success={} cancelled={} error={!r}".format(
                    payload.get("success"), payload.get("cancelled"), payload.get("error", "")
                )
            )
        except json.JSONDecodeError:
            print("  stdout:", output)
    if expect_success and completed.returncode != 0:
        raise SmokeFailure(f"helper failed with exit code {completed.returncode}: {output}")
    if not expect_success and completed.returncode == 0:
        raise SmokeFailure(f"helper unexpectedly succeeded: {output}")
    return completed.returncode, completed.stdout, completed.stderr


def floorplan_arguments(
    fixture: Path,
    run_dir: Path,
    netlist: str,
    pin_placements: list[tuple[str, str]],
    macros: list[tuple[str, float, float, str]] | None = None,
) -> list[str]:
    arguments = [
        "floorplan",
        "--run-dir", str(run_dir),
        "--top", "smoke_top",
        "--tech-lef", str(fixture / "tech.lef"),
        "--cell-lef", str(fixture / "cells.lef"),
        "--liberty", str(fixture / "smoke_lib.lib"),
        "--verilog", str(fixture / netlist),
        "--site", "unit",
        "--io-horizontal", "metal1",
        "--io-vertical", "metal2",
        "--utilization", "0.5",
        "--aspect-ratio", "1.0",
        "--die-area", *[str(value) for value in DIE_MICRONS],
        "--core-area", *[str(value) for value in CORE_MICRONS],
        "--output-db", str(run_dir / "db" / "2_floorplan.odb"),
        "--output-def", str(run_dir / "def" / "2_floorplan.def"),
        "--output-sdc", str(run_dir / "final" / "2_floorplan.sdc"),
        "--metrics", str(run_dir / "logs" / "01-floorplan.metrics.json"),
        "--log", str(run_dir / "logs" / "01-floorplan.log"),
        "--threads", "1",
    ]
    for side, pin in pin_placements:
        arguments.extend(["--pin-placement", side, pin])
    for cell, x, y, orientation in macros or []:
        arguments.extend(["--macro-placement", cell, str(x), str(y), orientation])
    return arguments


def placement_arguments(fixture: Path, run_dir: Path) -> list[str]:
    return [
        "placement",
        "--run-dir", str(run_dir),
        "--top", "smoke_top",
        "--liberty", str(fixture / "smoke_lib.lib"),
        "--input-db", str(run_dir / "db" / "2_floorplan.odb"),
        "--sdc", str(run_dir / "final" / "2_floorplan.sdc"),
        "--placement-density", "0.6",
        "--output-db", str(run_dir / "db" / "3_place.odb"),
        "--output-def", str(run_dir / "def" / "3_place.def"),
        "--output-sdc", str(run_dir / "final" / "3_place.sdc"),
        "--metrics", str(run_dir / "logs" / "02-placement.metrics.json"),
        "--log", str(run_dir / "logs" / "02-placement.log"),
        "--threads", "1",
    ]


def parse_def(
    path: Path,
) -> tuple[tuple[int, int, int, int], dict[str, tuple[int, int]], dict[str, tuple[str, str, int, int]]]:
    """Returns (diearea, pins{name: (x, y)}, components{name: (status, orient, x, y)})."""
    text = path.read_text()
    die_match = re.search(r"DIEAREA\s*\(\s*(-?\d+)\s+(-?\d+)\s*\)\s*\(\s*(-?\d+)\s+(-?\d+)\s*\)", text)
    if not die_match:
        raise SmokeFailure(f"{path}: no DIEAREA found")
    die = tuple(int(die_match.group(index)) for index in range(1, 5))

    pins: dict[str, tuple[int, int]] = {}
    pins_header = re.search(r"\nPINS\s+(\d+)\s*;", text)
    if not pins_header:
        raise SmokeFailure(f"{path}: no PINS section found")
    pins_body = text[pins_header.end():]
    pins_end = pins_body.find("END PINS")
    if pins_end < 0:
        raise SmokeFailure(f"{path}: unterminated PINS section")
    for statement in pins_body[:pins_end].split(";"):
        statement = statement.strip()
        if not statement.startswith("- "):
            continue
        tokens = statement.split()
        name = tokens[1]
        placement = re.search(r"\+\s*(PLACED|FIXED|COVER)\s*\(\s*(-?\d+)\s+(-?\d+)\s*\)", statement)
        if not placement:
            raise SmokeFailure(f"{path}: pin '{name}' has no placement: {statement}")
        pins[name] = (int(placement.group(2)), int(placement.group(3)))

    components: dict[str, tuple[str, str, int, int]] = {}
    components_header = re.search(r"\nCOMPONENTS\s+(\d+)\s*;", text)
    if components_header:
        components_body = text[components_header.end():]
        components_end = components_body.find("END COMPONENTS")
        if components_end < 0:
            raise SmokeFailure(f"{path}: unterminated COMPONENTS section")
        for statement in components_body[:components_end].split(";"):
            statement = statement.strip()
            if not statement.startswith("- "):
                continue
            tokens = statement.split()
            name = tokens[1]
            placement = re.search(
                r"\+\s*(PLACED|FIXED|COVER)\s*\(\s*(-?\d+)\s+(-?\d+)\s*\)\s+(\S+)", statement
            )
            if not placement:
                continue
            components[name] = (
                placement.group(1),
                placement.group(4),
                int(placement.group(2)),
                int(placement.group(3)),
            )
    return die, pins, components


def expected_dbu(microns: float) -> int:
    return int(round(microns * 1000))


def check_floorplan_def(
    path: Path,
    pin_placements: list[tuple[str, str]],
    unconfigured_pins: list[str],
    die_expected: tuple[int, int, int, int],
) -> dict[str, tuple[int, int]]:
    die, pins, _components = parse_def(path)
    if die != die_expected:
        raise SmokeFailure(f"{path}: DIEAREA {die} != expected {die_expected}")
    expected_pins = [pin for _side, pin in pin_placements]
    missing = [pin for pin in [*expected_pins, *unconfigured_pins] if pin not in pins]
    if missing:
        raise SmokeFailure(f"{path}: top-level pins missing from PINS: {missing} (found {sorted(pins)})")

    die_xmin, die_ymin, die_xmax, die_ymax = die
    expected_by_side: dict[str, list[str]] = {}
    for side, pin in pin_placements:
        expected_by_side.setdefault(side, []).append(pin)

    observed_by_side: dict[str, list[tuple[int, str]]] = {}
    for pin in expected_pins:
        x, y = pins[pin]
        edges = {
            "left": x == die_xmin,
            "right": x == die_xmax,
            "bottom": y == die_ymin,
            "top": y == die_ymax,
        }
        matched = [side for side, on_edge in edges.items() if on_edge]
        if len(matched) != 1:
            raise SmokeFailure(
                f"{path}: pin '{pin}' at ({x}, {y}) is not on exactly one die edge of {die} (matched {matched})"
            )
        side = matched[0]
        # Order pins by their coordinate along the edge: y for left/right,
        # x for top/bottom. OpenROAD's -group -order places them ascending.
        along = y if side in ("left", "right") else x
        observed_by_side.setdefault(side, []).append((along, pin))

    for side, expected_order in expected_by_side.items():
        observed = sorted(observed_by_side.get(side, []))
        observed_order = [pin for _along, pin in observed]
        if observed_order != expected_order:
            raise SmokeFailure(
                f"{path}: {side} pin order {observed_order} != configured order {expected_order} "
                f"(coordinates {observed}); pins may be on the wrong side"
            )
        if len({along for along, _pin in observed}) != len(observed):
            raise SmokeFailure(f"{path}: {side} pins share an edge coordinate: {observed}")
    for side, observed in observed_by_side.items():
        if side not in expected_by_side:
            raise SmokeFailure(f"{path}: pins {observed} placed on unconfigured side '{side}'")
    return pins


def expect_floorplan_failure(helper: Path, arguments: list[str], offending: str, label: str) -> None:
    print(f"-- checking unknown {label} failure")
    _code, stdout, stderr = run_helper(helper, arguments, expect_success=False)
    combined = stdout + "\n" + stderr
    if offending not in combined:
        raise SmokeFailure(f"unknown {label} failure did not name '{offending}': {combined}")
    if '"success":false' not in stdout.replace(" ", ""):
        raise SmokeFailure(f"unknown {label} failure did not report success=false: {stdout}")


def run_pin_scenario(helper: Path, fixture: Path, work: Path) -> None:
    run_dir = work / "pins-run"
    print("== floorplan (pins, nonzero/negative die origin)")
    run_helper(helper, floorplan_arguments(fixture, run_dir, "smoke_top.v", PIN_PLACEMENTS))
    for relative in ("db/2_floorplan.odb", "def/2_floorplan.def", "final/2_floorplan.sdc"):
        if not (run_dir / relative).is_file():
            raise SmokeFailure(f"floorplan did not produce {relative}")
    floorplan_pins = check_floorplan_def(
        run_dir / "def" / "2_floorplan.def",
        PIN_PLACEMENTS,
        ["spare"],
        DIE_DBU,
    )

    print("== placement (pins retained)")
    run_helper(helper, placement_arguments(fixture, run_dir))
    for relative in ("db/3_place.odb", "def/3_place.def", "final/3_place.sdc"):
        if not (run_dir / relative).is_file():
            raise SmokeFailure(f"placement did not produce {relative}")
    _die, placement_pins, _components = parse_def(run_dir / "def" / "3_place.def")
    for pin, position in floorplan_pins.items():
        if pin not in placement_pins:
            raise SmokeFailure(f"3_place.def lost pin '{pin}'")
        if placement_pins[pin] != position:
            raise SmokeFailure(
                f"3_place.def moved pin '{pin}' from {position} to {placement_pins[pin]}"
            )

    print("== floorplan rejects an unknown configured pin")
    unknown_arguments = floorplan_arguments(fixture, work / "pins-unknown-run", "smoke_top.v", PIN_PLACEMENTS)
    unknown_arguments.extend(["--pin-placement", "left", "no_such_pin"])
    expect_floorplan_failure(helper, unknown_arguments, "no_such_pin", "pin")


def check_macro_component(path: Path, expected_status: str) -> None:
    _die, _pins, components = parse_def(path)
    if "u_sram" not in components:
        raise SmokeFailure(f"{path}: macro instance 'u_sram' is missing from COMPONENTS")
    status, orientation, x, y = components["u_sram"]
    expected_position = (expected_dbu(MACRO_LOCATION_MICRONS[0]), expected_dbu(MACRO_LOCATION_MICRONS[1]))
    if status != expected_status or (x, y) != expected_position or orientation != MACRO_DEF_ORIENTATION:
        raise SmokeFailure(
            f"{path}: u_sram is {status} ({x}, {y}) {orientation}; expected {expected_status} "
            f"{expected_position} {MACRO_DEF_ORIENTATION}"
        )


def run_macro_scenario(helper: Path, fixture: Path, work: Path) -> None:
    run_dir = work / "macros-run"
    macros = [(MACRO_CELL, MACRO_LOCATION_MICRONS[0], MACRO_LOCATION_MICRONS[1], MACRO_ORIENTATION)]
    print("== floorplan (fixed macro placement)")
    run_helper(helper, floorplan_arguments(fixture, run_dir, "smoke_macro.v", PIN_PLACEMENTS, macros))
    check_floorplan_def(run_dir / "def" / "2_floorplan.def", PIN_PLACEMENTS, ["spare"], DIE_DBU)
    check_macro_component(run_dir / "def" / "2_floorplan.def", "FIXED")

    print("== placement (fixed macro retained)")
    run_helper(helper, placement_arguments(fixture, run_dir))
    check_macro_component(run_dir / "def" / "3_place.def", "FIXED")

    print("== floorplan rejects an unknown configured macro")
    unknown_arguments = floorplan_arguments(
        fixture, work / "macros-unknown-run", "smoke_macro.v", PIN_PLACEMENTS, [("ghost_macro", 20.0, 20.0, "r0")]
    )
    expect_floorplan_failure(helper, unknown_arguments, "ghost_macro", "macro")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0] if __doc__ else "OpenROAD SDK smoke test")
    parser.add_argument("--helper", help="path to the openvlsi-openroad helper binary")
    parser.add_argument(
        "--with-macros",
        action="store_true",
        help="also run the fixed-macro floorplan/placement scenario",
    )
    parser.add_argument("--work-dir", help="keep the run directory at this path instead of a temp directory")
    args = parser.parse_args()

    helper = find_helper(args.helper)
    print(f"openroad_sdk_smoke: helper {helper}")
    version = subprocess.run([str(helper), "--version"], capture_output=True, text=True)
    if version.returncode != 0:
        print(f"openroad_sdk_smoke: helper --version failed: {version.stderr.strip()}", file=sys.stderr)
        return 2
    print(f"openroad_sdk_smoke: {version.stdout.strip()}")

    if args.work_dir:
        work = Path(args.work_dir).resolve()
        if work.exists():
            shutil.rmtree(work)
        work.mkdir(parents=True)
    else:
        work = Path(tempfile.mkdtemp(prefix="openvlsi-openroad-smoke-"))
    fixture = work / "fixture"
    write_fixtures(fixture)
    try:
        run_pin_scenario(helper, fixture, work)
        if args.with_macros:
            run_macro_scenario(helper, fixture, work)
        else:
            print(
                "SKIP: macro placement scenario not run; pass --with-macros to check "
                "fixed-macro floorplan and placement"
            )
    except SmokeFailure as error:
        print(f"openroad_sdk_smoke: FAIL: {error}", file=sys.stderr)
        print(f"openroad_sdk_smoke: work directory kept at {work}", file=sys.stderr)
        return 1
    print(f"openroad_sdk_smoke: PASS (work directory {work})")
    if not args.work_dir:
        shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
