#!/usr/bin/env python3
"""P058 timed map-resize regression helper (standard library only).

Generates isolated on/off fixtures from a data directory, leaves the source
untouched, and reuses tools/compare-port-replays.py for deterministic
candidate self comparisons plus an enabled-vs-disabled per-frame CRC check.
"""
import argparse
import importlib.util
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
COMPARE = os.path.join(HERE, "compare-port-replays.py")
RESIZE_LINE = "ResizePlayableMap=yes"
# Timed sml trigger fires at frame 90; big restores at frame 270 (observed by
# temporary diagnostics, attempt 31). CRC divergence must start in [90, 270).
TRIGGER_FRAME = 90
RESTORE_FRAME = 270
TRIG_LINES = [
    "sml=0,12,0,0,13,-1,1,0,-1,0,46,-1,-1,505939978,0,-1,-1,0",
    "big=0,12,0,0,13,-1,3,0,-1,0,46,-1,-1,1077944352,0,-1,-1,0",
]


class ToolError(Exception):
    pass


def load_compare():
    spec = importlib.util.spec_from_file_location("compare_port_replays", COMPARE)
    if spec is None or spec.loader is None:
        raise ToolError("could not load %s" % COMPARE)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def newline_of(lines):
    for line in lines:
        if line.endswith("\r\n"):
            return "\r\n"
        if line.endswith("\n"):
            return "\n"
        if line.endswith("\r"):
            return "\r"
    return "\n"


def section_bounds(lines, name):
    target = "[%s]" % name.lower()
    starts = [i for i, line in enumerate(lines) if line.strip().lower() == target]
    if len(starts) > 1:
        raise ToolError("duplicate [%s] section" % name)
    if not starts:
        return None
    start = starts[0]
    end = len(lines)
    for i in range(start + 1, len(lines)):
        s = lines[i].strip()
        if s.startswith("[") and s.endswith("]"):
            end = i
            break
    return start, end


def insert_entries(lines, start, end, entries, nl):
    pos = end
    while pos > start + 1 and lines[pos - 1].strip() == "":
        pos -= 1
    out = list(lines[:pos])
    if out and not out[-1].endswith(("\n", "\r")):
        out[-1] += nl
    out.extend(entry + nl for entry in entries)
    out.extend(lines[pos:])
    return out


def add_trigs(lines, nl):
    bounds = section_bounds(lines, "Trigs")
    if bounds is not None:
        start, end = bounds
        for i in range(start + 1, end):
            s = lines[i].strip()
            if not s or s[0] in ";#" or "=" not in s:
                continue
            key = s.split("=", 1)[0].strip().lower()
            if key in ("sml", "big"):
                raise ToolError("source map already defines [Trigs] %s; refusing conflict" % key)
        return insert_entries(lines, start, end, TRIG_LINES, nl)
    out = list(lines)
    if out and not out[-1].endswith(("\n", "\r")):
        out[-1] += nl
    if out and out[-1].strip() != "":
        out.append(nl)
    out.append("[Trigs]" + nl)
    out.extend(entry + nl for entry in TRIG_LINES)
    return out


def build_map_text(source_text, enabled):
    lines = source_text.splitlines(keepends=True)
    nl = newline_of(lines)
    bounds = section_bounds(lines, "Basic")
    if bounds is None:
        raise ToolError("source map has no [Basic] section")
    start, end = bounds
    for i in range(start + 1, end):
        s = lines[i].strip()
        if not s or s[0] in ";#" or "=" not in s:
            continue
        if s.split("=", 1)[0].strip().lower() == "resizeplayablemap":
            raise ToolError("source map [Basic] already has ResizePlayableMap; refusing conflict")
    out = list(lines)
    if enabled:
        out = insert_entries(out, start, end, [RESIZE_LINE], nl)
    out = add_trigs(out, nl)
    return "".join(out)


def check_reference(path):
    with open(path, "r", encoding="utf-8", errors="surrogateescape", newline="") as handle:
        stripped = [line.strip() for line in handle.read().splitlines()]
    for entry in [RESIZE_LINE] + TRIG_LINES:
        if entry not in stripped:
            raise ToolError("reference map does not contain exact line: %s" % entry)


def read_text(path):
    with open(path, "r", encoding="utf-8", errors="surrogateescape", newline="") as handle:
        return handle.read()


def write_text(path, text):
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as handle:
        handle.write(text)


def is_within(path, root):
    path = os.path.normcase(os.path.realpath(path))
    root = os.path.normcase(os.path.realpath(root))
    try:
        return os.path.commonpath([root, path]) == root
    except ValueError:
        return False


def safe_scenario_path(data_dir, scenario):
    if os.path.isabs(scenario) or os.path.splitdrive(scenario)[0]:
        raise ToolError("spawn.ini Scenario must be a relative path: %s" % scenario)
    parts = [p for p in re.split(r"[\\/]+", scenario) if p]
    if not parts or any(p == ".." for p in parts):
        raise ToolError("spawn.ini Scenario escapes the data directory: %s" % scenario)
    map_path = os.path.join(data_dir, *parts)
    if not is_within(map_path, data_dir) or not os.path.isfile(map_path):
        raise ToolError("map named by spawn.ini is missing or outside data dir: %s" % map_path)
    return map_path, os.path.join(*parts)


def make_fixtures(compare, data_dir, out_dir, reference_map):
    data_dir = os.path.abspath(data_dir)
    out_dir = os.path.abspath(out_dir)
    if not os.path.isdir(data_dir):
        raise ToolError("data directory does not exist: %s" % data_dir)
    if reference_map is not None:
        check_reference(reference_map)
    scenario = compare.validate_test_input(data_dir)
    map_path, scenario_rel = safe_scenario_path(data_dir, scenario)
    if is_within(out_dir, data_dir) or is_within(data_dir, out_dir):
        raise ToolError("output directory must not overlap the source data directory (nested or equal): %s" % out_dir)
    if os.path.exists(out_dir) and (not os.path.isdir(out_dir) or os.listdir(out_dir)):
        raise ToolError("output directory already exists and is not empty; refusing conflict: %s" % out_dir)
    source_text = read_text(map_path)
    on_text = build_map_text(source_text, True)
    off_text = build_map_text(source_text, False)
    def ignore_record(directory, names):
        return [n for n in names if n.lower() == "record.bin"]
    os.makedirs(out_dir, exist_ok=True)
    dirs = {}
    try:
        for name, text in (("on", on_text), ("off", off_text)):
            dest = os.path.join(out_dir, name)
            shutil.copytree(data_dir, dest, ignore=ignore_record)
            if not is_within(dest, out_dir):
                raise ToolError("fixture directory escaped the output directory: %s" % dest)
            write_text(os.path.join(dest, scenario_rel), text)
            dirs[name] = dest
    except Exception:
        for dest in dirs.values():
            shutil.rmtree(dest, ignore_errors=True)
        for name in ("on", "off"):
            shutil.rmtree(os.path.join(out_dir, name), ignore_errors=True)
        raise
    return dirs, scenario


def self_compare(exe, fixture_dir, seconds, log_path):
    cmd = [sys.executable, COMPARE, exe, exe, "--data-dir", fixture_dir, "--seconds", str(seconds)]
    with open(log_path, "w", encoding="utf-8", errors="replace") as log:
        proc = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT)
    text = read_text(log_path)
    if proc.returncode != 0 or "PASS:" not in text:
        tail = "\n".join(text.strip().splitlines()[-12:])
        raise ToolError("self comparison failed (exit %d); log: %s\n%s" % (proc.returncode, log_path, tail))
    pass_lines = [line for line in text.splitlines() if line.startswith("PASS:")]
    return pass_lines[-1] if pass_lines else "PASS"


def divergence(compare, exe, on_dir, off_dir, seconds):
    on = compare.run_build("p058-on", exe, on_dir, seconds, False)
    off = compare.run_build("p058-off", exe, off_dir, seconds, False)
    common, mismatches = compare.compare_runs(on, off)
    if not common:
        raise ToolError("enabled and disabled fixtures have no common frames")
    if common[0] >= TRIGGER_FRAME:
        raise ToolError("common frames do not cover pre-%d gameplay (first common frame %d)" % (TRIGGER_FRAME, common[0]))
    if common[-1] <= RESTORE_FRAME:
        raise ToolError("common frames do not cover post-%d gameplay (last common frame %d); use a longer --seconds" % (RESTORE_FRAME, common[-1]))
    if len(common) != common[-1] - common[0] + 1:
        raise ToolError("common frames are not contiguous (%d frames from %d to %d)" % (len(common), common[0], common[-1]))
    if not mismatches:
        raise ToolError("enabled and disabled fixtures produced identical CRCs on %d common frames" % len(common))
    first = mismatches[0][0]
    if first < TRIGGER_FRAME:
        raise ToolError("enabled/disabled CRCs already differ at frame %d, before trigger frame %d" % (first, TRIGGER_FRAME))
    if first >= RESTORE_FRAME:
        raise ToolError("first enabled/disabled CRC difference is at frame %d, not before restore frame %d" % (first, RESTORE_FRAME))
    return len(common), first, len(mismatches)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Generate isolated P058 on/off map fixtures and run timed-trigger replay CRC regression.")
    parser.add_argument("--data-dir", required=True, help="source test data directory such as build/port-test (read-only)")
    parser.add_argument("--exe", default=os.path.join("build", "vanillara-debug", "Debug", "vanillara.exe"), help="candidate executable (default: Debug build)")
    parser.add_argument("--out-dir", default=os.path.join("build", "p058-fixtures"), help="new/empty output directory for isolated fixtures")
    parser.add_argument("--seconds", type=float, default=12.0, help="seconds per game run (default 12)")
    parser.add_argument("--reference-map", default=None, help="optional build/resize28/gputest.mpr to verify exact embedded lines")
    args = parser.parse_args(argv)
    try:
        if args.seconds <= 0:
            raise ToolError("--seconds must be greater than zero")
        exe = os.path.abspath(args.exe)
        if not os.path.isfile(exe):
            raise ToolError("executable not found: %s" % exe)
        compare = load_compare()
        print("Generating fixtures from %s" % os.path.abspath(args.data_dir))
        dirs, scenario = make_fixtures(compare, args.data_dir, args.out_dir, args.reference_map)
        print("Map: %s" % scenario)
        for name in ("on", "off"):
            print("  %s fixture: %s" % (name, dirs[name]))
        for name in ("on", "off"):
            log_path = os.path.join(os.path.abspath(args.out_dir), "self-%s.log" % name)
            print("Self comparison (%s): candidate vs candidate" % name)
            print("  " + self_compare(exe, dirs[name], args.seconds, log_path))
        print("Enabled vs disabled per-frame CRC comparison")
        common_count, first_frame, mismatch_count = divergence(compare, exe, dirs["on"], dirs["off"], args.seconds)
        print("PASS: on/off differ on at least %d of %d common frame(s); first differing frame %d" % (mismatch_count, common_count, first_frame))
        return 0
    except Exception as exc:
        print("ERROR: %s" % exc, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
