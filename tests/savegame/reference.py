#!/usr/bin/env python3
"""Compares deterministic full simulation checksums of reference games with stored golden hashes.

The reference set has two Allied, two Soviet, two Counterstrike and two Aftermath missions, plus
skirmishes with 2 and 8 players. Each game runs for 600 frames in a fresh game folder. Every frame
is hashed over all full-state checksum sections except Map. The runner also checks that the session
has the expected number of real players and houses. A generated DUMPTYPES baseline is compared too.

Each reference game is also saved at five points, and every save is loaded both in a fresh
process and in a running process (during another mission). Every frame from the save point to
the end has to match the uninterrupted game, and the loaded game has to keep the true player
counts, including the real skirmish house counts.

    python tests/savegame/reference.py --exe build/test-game/Debug/vanillara.exe --data <folder with .mix files>

Use --generate to write the golden hashes and the sanitized type dump baseline.
"""

import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import subprocess
import sys

import run

HERE = os.path.dirname(os.path.abspath(__file__))
MANIFEST = os.path.join(HERE, "reference-games.json")
GOLDEN = os.path.join(HERE, "golden")
TYPES_BASELINE = os.path.join(HERE, "types-baseline.txt")
IGNORED_SECTIONS = {"Map"}
PATH_PATTERN = re.compile(r"(?i)(?:[a-z]:[\\/]|\\\\[a-z0-9]|/(?:users|home|root)/)")


def frame_hash(frame):
    names = sorted(name for name in frame if name not in IGNORED_SECTIONS)
    text = "".join(f"{name}={frame[name]}\n" for name in names)
    return hashlib.sha256(text.encode("ascii")).hexdigest()


def golden_path(entry):
    return os.path.join(GOLDEN, entry["id"] + ".txt")


def golden_text(report, frames):
    lines = []
    for frame in range(1, frames + 1):
        if frame not in report.frames:
            raise ValueError(f"frame {frame} missing: {report.end}")
        lines.append(f"{frame} {frame_hash(report.frames[frame])}\n")
    return "".join(lines)


def read_golden(path):
    result = {}
    with open(path, encoding="ascii") as file:
        for line in file:
            if line.strip():
                frame, digest = line.split()
                result[int(frame)] = digest
    return result


def check_players(report, entry):
    try:
        counts = {key: int(value) for key, value in report.players.items()}
    except ValueError:
        return [f"bad player report: {report.players}"]
    if not counts:
        return ["no player report"]
    problems = []
    expected = entry["players"]
    if entry["category"] == "skirmish":
        if counts.get("players") != expected:
            problems.append(f"{counts.get('players')} player houses instead of {expected}")
        if counts.get("human") != 1:
            problems.append(f"{counts.get('human')} human houses instead of 1")
        if counts.get("ai") != expected - 1:
            problems.append(f"{counts.get('ai')} computer players instead of {expected - 1}")
        if counts.get("session") != 1:
            problems.append(f"session has {counts.get('session')} human players instead of 1")
    elif counts.get("human") != expected:
        problems.append(f"{counts.get('human')} human houses instead of {expected}")
    if counts.get("active", 0) < expected:
        problems.append(f"{counts.get('active')} active houses instead of at least {expected}")
    return problems


def match_frames(report, expected, first, last):
    """Checks every frame from first to last inclusive against the uninterrupted golden hashes."""
    problems = []
    if report.end != f"{last} OK":
        problems.append(f"ended with '{report.end}' instead of '{last} OK'")
    missing = [frame for frame in range(first, last + 1) if frame not in report.frames]
    if missing:
        problems.append(f"missing {len(missing)} frames from {missing[0]}")
        return problems
    extra = sorted(frame for frame in report.frames if frame < first or frame > last)
    if extra:
        problems.append(f"unexpected frames {extra[:3]}")
    for frame in range(first, last + 1):
        actual = frame_hash(report.frames[frame])
        if actual != expected[frame]:
            problems.append(f"frame {frame} differs: {actual} != {expected[frame]}")
            break
    return problems


def test_scenario(runner, entry, args, manifest):
    frames = manifest["frames"]
    settings = {"EndFrame": frames, "Orders": "yes", "Rich": "yes"}
    if "skirmish_players" in entry:
        settings["SkirmishPlayers"] = entry["skirmish_players"]
    report = runner.play(entry["id"], Scenario=entry["scenario"], **settings)
    problems = check_players(report, entry)
    expected_end = f"{frames} OK"
    if report.end != expected_end:
        problems.append(f"ended with '{report.end}' instead of '{expected_end}'")
    if not problems and sorted(report.frames) != list(range(1, frames + 1)):
        problems.append(f"{len(report.frames)} frames instead of {frames}")
    path = golden_path(entry)
    if problems:
        return entry["id"], problems, f"players={report.players} end={report.end}"
    if args.generate:
        os.makedirs(GOLDEN, exist_ok=True)
        with open(path, "w", encoding="ascii", newline="\n") as file:
            file.write(golden_text(report, frames))
        return entry["id"], [], f"generated {frames} frames, players={report.players}"
    if not os.path.exists(path):
        return entry["id"], [f"missing golden file {os.path.relpath(path)}"], ""
    expected = read_golden(path)
    if sorted(expected) != list(range(1, frames + 1)):
        return entry["id"], [f"golden has {len(expected)} frames instead of {frames}"], ""
    for frame in range(1, frames + 1):
        actual = frame_hash(report.frames[frame])
        if actual != expected[frame]:
            problems.append(f"frame {frame} differs: {actual} != {expected[frame]}")
            break
    if problems:
        return entry["id"], problems, f"players={report.players}"

    count = args.points
    every = frames // (count + 1) if count > 0 else 0
    points = list(range(every, frames, every)) if every > 0 else []
    if len(points) != count:
        return entry["id"], [f"cannot place {count} save points in {frames} frames"], ""
    save_settings = dict(settings, SaveEvery=every, SavePrefix="point")
    saving = runner.play(entry["id"] + "-saving", Scenario=entry["scenario"], **save_settings)
    save_problems = check_players(saving, entry)
    save_problems += [f"saving: {problem}" for problem in match_frames(saving, expected, 1, frames)]
    for point in points:
        save = os.path.join(saving.path, f"point{point}.sav")
        if not os.path.exists(save):
            save_problems.append(f"fresh load frame {point}: save file missing ({saving.end})")
            save_problems.append(f"running load frame {point}: save file missing ({saving.end})")
            continue
        load_common = {"EndFrame": frames, "Orders": "yes", "Rich": "yes"}
        fresh = runner.play(
            f"{entry['id']}-load{point}", [save], LoadAtStart=f"point{point}.sav", **load_common
        )
        fresh_problems = check_players(fresh, entry) + match_frames(fresh, expected, point, frames)
        if fresh_problems:
            save_problems.append(f"fresh load frame {point}: " + "; ".join(fresh_problems))
        first = args.first if args.first.upper() != entry["scenario"].upper() else args.first_alt
        running = runner.play(
            f"{entry['id']}-reload{point}",
            [save],
            FirstScenario=first,
            LoadName=f"point{point}.sav",
            LoadFrame=60,
            **load_common,
        )
        running_problems = check_players(running, entry) + match_frames(running, expected, point, frames)
        if running_problems:
            save_problems.append(f"running load frame {point}: " + "; ".join(running_problems))
    problems += save_problems
    detail = f"{frames} frames match, saves {','.join(str(p) for p in points)} fresh+running, players={report.players}"
    return entry["id"], problems, detail


def sanitize_types(text, args, runner):
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    secret_paths = [args.data, args.work, os.path.expanduser("~"), os.path.dirname(HERE), os.getcwd()]
    for secret in sorted({os.path.abspath(item) for item in secret_paths if item}, key=len, reverse=True):
        for variant in {secret, secret.replace("\\", "/"), secret.replace("/", "\\")}:
            text = re.sub(re.escape(variant), "<path>", text, flags=re.IGNORECASE)
    match = PATH_PATTERN.search(text)
    if match:
        raise ValueError(f"private path left in type dump near: {text[max(0, match.start() - 40):match.end() + 40]!r}")
    return text


def test_types(runner, args):
    path = runner.folder("dump-types")
    exe = os.path.join(path, os.path.basename(args.exe))
    command = [exe, "-MINIMIZED", "-NOAUDIO", "-NOINTRO", "-LOCALHOST", "-DUMPTYPES"]
    try:
        result = subprocess.run(command, cwd=path, timeout=args.timeout, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    except subprocess.TimeoutExpired:
        return "types", ["timeout while writing the type dump"]
    if result.returncode != 0:
        return "types", [f"exit code {result.returncode}: {result.stdout[-300:]!r}"]
    dump = os.path.join(path, "TYPES.TXT")
    if not os.path.exists(dump):
        return "types", ["TYPES.TXT was not written"]
    with open(dump, "rb") as file:
        text = file.read().decode("utf-8", "replace")
    try:
        text = sanitize_types(text, args, runner)
    except ValueError as error:
        return "types", [str(error)]
    if not text.strip():
        return "types", ["empty type dump"]
    if args.generate:
        with open(TYPES_BASELINE, "w", encoding="utf-8", newline="\n") as file:
            file.write(text)
        return "types", [], f"generated baseline, {len(text.splitlines())} lines"
    if not os.path.exists(TYPES_BASELINE):
        return "types", [f"missing baseline {os.path.relpath(TYPES_BASELINE)}"]
    with open(TYPES_BASELINE, encoding="utf-8") as file:
        expected = file.read().replace("\r\n", "\n").replace("\r", "\n")
    if text != expected:
        left, right = expected.splitlines(), text.splitlines()
        line = next((i for i, (a, b) in enumerate(zip(left, right), 1) if a != b), min(len(left), len(right)) + 1)
        return "types", [f"differs at line {line}: {left[line - 1] if line <= len(left) else '<eof>'!r} != "
                         f"{right[line - 1] if line <= len(right) else '<eof>'!r}"]
    return "types", [], f"baseline matches, {len(text.splitlines())} lines"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--data", required=True)
    parser.add_argument("--work", default="build/reference")
    parser.add_argument("--extra", nargs="*", default=[])
    parser.add_argument("--timeout", type=int, default=600)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--points", type=int, default=5, help="number of saves in each reference game")
    parser.add_argument("--first", default="SCG05EA.INI", help="mission played before a running-process load")
    parser.add_argument("--first-alt", default="SCG01EA.INI", help="mission used when --first is the scenario itself")
    parser.add_argument("--generate", action="store_true", help="write golden hashes and the type baseline")
    args = parser.parse_args()
    with open(MANIFEST, encoding="utf-8") as file:
        manifest = json.load(file)
    args.seed = manifest["seed"]
    runner = run.Runner(args)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        jobs = [pool.submit(test_scenario, runner, entry, args, manifest) for entry in manifest["scenarios"]]
        jobs.append(pool.submit(lambda: test_types(runner, args)))
        for job in jobs:
            name, problems, detail = job.result()
            print("FAIL" if problems else "ok  ", name, *problems, detail, sep="  ", flush=True)
            failed += bool(problems)
    print(f"reference: {len(manifest['scenarios']) + 1 - failed} passed, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
