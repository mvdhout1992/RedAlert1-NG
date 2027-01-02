#!/usr/bin/env python3
"""Run the M2 MS2 map validation corpus against a vanillara executable.

Every fixture in tests/ms2 is validated by launching

    vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST --validate-map <map.ini>

and comparing the exit code and the printed diagnostics with tests/ms2/manifest.json.
Positive fixtures must exit 0, error fixtures must exit 1, warning fixtures must
exit 0 with their warnings, and legacy fixtures (no [MS2] section) must exit 0
without any MS2 diagnostic.

Options:
    --exe PATH             executable to test (default: build/vanillara-debug/Debug/vanillara.exe)
    --data DIR             working directory for the game executable (default: the executable's directory)
    --legacy-warnings      only check legacy fixtures against the baseline warning list
    --timeout SECONDS      per-fixture time limit (default 30)
    -v, --verbose          list every fixture

Python 3 standard library only; runs offline.
"""

import argparse
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_EXE = os.path.join("build", "vanillara-debug", "Debug", "vanillara.exe")
CORPUS = os.path.join("tests", "ms2")

# Every error and warning class of design/map-scripting.md section 2.11 must be
# backed by at least one fixture in the manifest.
REQUIRED_ERROR_CLASSES = [
    "unknown-version", "duplicate-name", "unresolved-reference", "wrong-reference-kind",
    "missing-field", "extra-field", "bad-numeric-bounds", "empty-region", "out-of-map",
    "missing-waypoint", "tag-zero-objects", "tag-ambiguous-objects", "tag-cell-trigger",
    "unknown-house", "unknown-type", "unknown-sound", "unknown-speech", "unknown-theme",
    "unknown-movie", "unknown-special", "negated-edge", "unknown-objective-state",
    "terminal-objective-transition", "illegal-formation", "illegal-quarry", "goto-outside-set",
    "over-cap", "once-no-trigger", "malformed-section", "unindexed-body",
]
REQUIRED_WARNING_CLASSES = [
    "repeat-level-no-cooldown", "unreachable-rule", "rule-enables-self", "redundant-condition",
    "missing-for-house-groups", "visible-timer", "order-set-loop", "win-lose-mix",
]
DEFAULT_FLAGS = ["-MINIMIZED", "-NOAUDIO", "-NOINTRO", "-LOCALHOST"]

# "<path>: error: <Section>[/<Key>]: <reason>"
DIAG_RE = re.compile(r"^(?P<path>.+?): (?P<severity>error|warning): (?P<location>.+?): (?P<reason>.*)$")


def load_manifest(root):
    path = os.path.join(root, CORPUS, "manifest.json")
    with open(path, "r", encoding="utf-8") as handle:
        return json.load(handle)


def parse_diagnostics(text):
    """Return the diagnostics printed on stdout as manifest-shaped dictionaries."""
    found = []
    for line in text.splitlines():
        match = DIAG_RE.match(line.rstrip("\r"))
        if not match:
            continue
        location = match.group("location")
        section, _, key = location.partition("/")
        found.append({
            "severity": match.group("severity"),
            "section": section,
            "key": key,
            "reason": match.group("reason"),
        })
    return found


def format_diag(entry):
    location = "%s/%s" % (entry["section"], entry["key"]) if entry["key"] else entry["section"]
    return "%s: %s: %s" % (entry["severity"], location, entry["reason"])


def run_fixture(exe, flags, cwd, map_path, timeout):
    command = [exe] + list(flags) + ["--validate-map", map_path]
    try:
        completed = subprocess.run(command, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, timeout=timeout)
    except subprocess.TimeoutExpired:
        return None, "timed out after %s seconds" % timeout, ""
    except OSError as error:
        return None, "cannot run %s: %s" % (exe, error), ""
    output = completed.stdout.decode("utf-8", errors="replace")
    return completed.returncode, None, output


def compare_diagnostics(expected, actual):
    """Return a list of mismatch strings; reasons are matched as prefixes."""
    problems = []
    if len(expected) != len(actual):
        problems.append("expected %d diagnostic(s), got %d" % (len(expected), len(actual)))
    for index in range(min(len(expected), len(actual))):
        want, got = expected[index], actual[index]
        if want["severity"] != got["severity"] or want["section"] != got["section"]:
            problems.append("diagnostic %d: expected %s, got %s" % (index + 1, format_diag(want), format_diag(got)))
            continue
        got_loc = "%s/%s" % (got["section"], got["key"]) if got["key"] else got["section"]
        want_loc = "%s/%s" % (want["section"], want["key"]) if want["key"] else want["section"]
        if got_loc != want_loc:
            problems.append("diagnostic %d: expected at %s, got %s" % (index + 1, want_loc, got_loc))
            continue
        if not got["reason"].startswith(want["reason"]):
            problems.append("diagnostic %d: reason %r does not start with %r" % (index + 1, got["reason"], want["reason"]))
    return problems


def check_classes(manifest, failures):
    fixtures = {entry["file"]: entry for entry in manifest["fixtures"]}
    for key, required, expect_exit in (("errorClasses", REQUIRED_ERROR_CLASSES, 1),
                                       ("warningClasses", REQUIRED_WARNING_CLASSES, 0)):
        table = manifest.get(key, {})
        for name in required:
            files = table.get(name) or []
            if not files:
                failures.append("manifest: %s does not cover class %r" % (key, name))
                continue
            for rel in files:
                entry = fixtures.get(rel)
                if entry is None:
                    failures.append("manifest: %s class %r names unknown fixture %s" % (key, name, rel))
                elif name not in entry.get("classes", []) or entry.get("exit") != expect_exit:
                    failures.append("manifest: fixture %s does not match class %r" % (rel, name))
        for name in table:
            if name not in required:
                failures.append("manifest: unknown class %r in %s" % (name, key))


def legacy_runs(manifest, exe, flags, cwd, timeout, verbose):
    """Return (actual_warning_lines, failures) for every legacy fixture."""
    warnings = []
    failures = []
    for entry in manifest["fixtures"]:
        if not entry.get("legacy"):
            continue
        map_path = os.path.join(cwd_root[0], CORPUS, entry["file"].replace("/", os.sep))
        code, error, output = run_fixture(exe, flags, cwd, map_path, timeout)
        if error is not None:
            failures.append("%s: %s" % (entry["file"], error))
            continue
        if code != 0:
            failures.append("%s: legacy fixture exited %s" % (entry["file"], code))
        diagnostics = parse_diagnostics(output)
        for diag in diagnostics:
            if diag["severity"] == "warning":
                warnings.append(format_diag(diag))
        if diagnostics:
            failures.append("%s: legacy fixture printed %d MS2 diagnostic(s)" % (entry["file"], len(diagnostics)))
        if "legacy map" not in output:
            failures.append("%s: output does not report a legacy map" % entry["file"])
        if verbose:
            print("legacy   ok  %s" % entry["file"])
    return warnings, failures


cwd_root = [ROOT]


def main(argv=None):
    parser = argparse.ArgumentParser(description="Validate the M2 MS2 corpus with a vanillara executable")
    parser.add_argument("--exe", default=os.path.join(ROOT, DEFAULT_EXE), help="vanillara executable to test")
    parser.add_argument("--data", default=None, help="working directory for the executable (default: its own directory)")
    parser.add_argument("--root", default=ROOT, help="repository root (default: two levels above this script)")
    parser.add_argument("--legacy-warnings", action="store_true",
                        help="only report new warnings for legacy fixtures compared with the baseline list")
    parser.add_argument("--timeout", type=float, default=30.0, help="per-fixture time limit in seconds")
    parser.add_argument("-v", "--verbose", action="store_true", help="list every fixture")
    args = parser.parse_args(argv)

    global cwd_root
    cwd_root = [args.root]
    exe = os.path.abspath(args.exe)
    if not os.path.isfile(exe):
        print("error: executable not found: %s" % exe)
        print("Build it first with: cmake --build --preset vanillara-debug")
        return 2
    cwd = os.path.abspath(args.data) if args.data else os.path.dirname(exe)
    if not os.path.isdir(cwd):
        print("error: working directory not found: %s" % cwd)
        return 2

    manifest = load_manifest(args.root)
    flags = manifest.get("launchFlags", DEFAULT_FLAGS)
    for flag in DEFAULT_FLAGS:
        if flag not in flags:
            flags.append(flag)

    if args.legacy_warnings:
        warnings, failures = legacy_runs(manifest, exe, flags, cwd, args.timeout, args.verbose)
        baseline = list(manifest.get("legacyWarningBaseline", []))
        new = [w for w in warnings if w not in baseline]
        gone = [b for b in baseline if b not in warnings]
        for line in new:
            print("new legacy warning: %s" % line)
        for line in gone:
            print("baseline warning no longer reported: %s" % line)
        for line in failures:
            print("FAIL %s" % line)
        print("legacy warnings: %d reported, %d baseline, %d new" % (len(warnings), len(baseline), len(new)))
        return 1 if (new or gone or failures) else 0

    failures = []
    check_classes(manifest, failures)

    counts = {"positive": 0, "negative": 0, "warning": 0, "legacy": 0}
    for entry in manifest["fixtures"]:
        rel = entry["file"]
        if entry.get("legacy"):
            kind = "legacy"
        elif entry["exit"] == 1:
            kind = "negative"
        elif entry["diagnostics"]:
            kind = "warning"
        else:
            kind = "positive"
        counts[kind] += 1
        map_path = os.path.join(args.root, CORPUS, rel.replace("/", os.sep))
        if not os.path.isfile(map_path):
            failures.append("%s: fixture file is missing" % rel)
            continue
        code, error, output = run_fixture(exe, flags, cwd, map_path, args.timeout)
        problems = []
        if error is not None:
            problems.append(error)
        else:
            if code != entry["exit"]:
                problems.append("expected exit %d, got %d" % (entry["exit"], code))
            actual = parse_diagnostics(output)
            problems.extend(compare_diagnostics(entry["diagnostics"], actual))
            if kind == "positive" and not entry["diagnostics"] and actual:
                problems.append("positive fixture must not print diagnostics")
            if kind == "legacy" and ("legacy map" not in output):
                problems.append("legacy fixture output does not report a legacy map")
        if problems:
            for problem in problems:
                failures.append("%s: %s" % (rel, problem))
            if args.verbose:
                print("FAIL %-8s %s" % (kind, rel))
                tail = "\n".join("      " + line for line in output.splitlines()[-6:])
                if tail:
                    print(tail)
        elif args.verbose:
            print("ok   %-8s %s" % (kind, rel))

    for line in failures:
        print("FAIL %s" % line)
    total = len(manifest["fixtures"])
    print("%d/%d fixtures passed (%d positive, %d negative, %d warning, %d legacy), %d class(es) checked: "
          "%d error, %d warning"
          % (total - len({f.split(":", 1)[0] for f in failures if not f.startswith("manifest:")}), total,
             counts["positive"], counts["negative"], counts["warning"], counts["legacy"],
             len(REQUIRED_ERROR_CLASSES) + len(REQUIRED_WARNING_CLASSES),
             len(REQUIRED_ERROR_CLASSES), len(REQUIRED_WARNING_CLASSES)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
