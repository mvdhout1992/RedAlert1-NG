#!/usr/bin/env python3
"""Checks that a game loaded from a savegame continues like the game that was saved.

Needs a Debug build of the game with -DSAVEGAME_TEST=ON and the game data files:

    python tests/savegame/run.py --exe build/test-game/Debug/vanillara.exe --data <folder with the .mix files>

For every scenario the game is played without saving, and again with a save every so many frames. Each
save is then loaded in a new process, and also from within a running game. All of them have to give the
same game state in every frame.
"""

import argparse
import concurrent.futures
import os
import shutil
import struct
import subprocess
import sys
import time

# Differences in these sections do not affect the game.
IGNORED_SECTIONS = {"Map"}


def link(source, target):
    try:
        os.link(source, target)
    except OSError:
        shutil.copy2(source, target)


def remove(path):
    """A virus scanner can still have a program file open just after it ran."""
    for _ in range(50):
        try:
            os.remove(path)
            return
        except PermissionError:
            time.sleep(0.2)


class Runner:
    def __init__(self, args):
        self.args = args
        self.work = os.path.abspath(args.work)

    def folder(self, name):
        """A game folder of its own for each process, so that no user files are read or written."""
        path = os.path.join(self.work, name)
        shutil.rmtree(path, ignore_errors=True)
        os.makedirs(path, exist_ok=True)
        for entry in os.listdir(self.args.data):
            if entry.lower().endswith(".mix"):
                link(os.path.join(self.args.data, entry), os.path.join(path, entry))
        exe_folder = os.path.dirname(os.path.abspath(self.args.exe))
        for entry in os.listdir(exe_folder):
            if entry.lower().endswith((".exe", ".dll")):
                shutil.copy2(os.path.join(exe_folder, entry), path)
        for extra in self.args.extra:
            shutil.copy2(extra, path)
        with open(os.path.join(path, "redalert.ini"), "w") as file:
            file.write("[Video]\nWindowed=yes\nWindowWidth=640\nWindowHeight=400\n[Options]\nGameSpeed=0\n")
        return path

    def play(self, name, saves=(), files={}, arguments=(), **settings):
        path = self.folder(name)
        for save in saves:
            shutil.copy2(save, path)
        for file_name, text in files.items():
            with open(os.path.join(path, file_name), "w") as file:
                file.write(text)
        settings.setdefault("Seed", self.args.seed)
        settings["Report"] = "report.txt"
        with open(os.path.join(path, "test.ini"), "w") as file:
            file.write("[SaveTest]\n")
            for key, value in settings.items():
                file.write(f"{key}={value}\n")
        exe = os.path.join(path, os.path.basename(self.args.exe))
        command = [exe, "-MINIMIZED", "-NOAUDIO", "-NOINTRO", "-LOCALHOST", "-SAVETEST:test.ini", *arguments]
        code = "timeout"
        try:
            with open(os.path.join(path, "output.txt"), "w") as output:
                code = subprocess.run(
                    command, cwd=path, timeout=self.args.timeout, stdout=output, stderr=output
                ).returncode
        except subprocess.TimeoutExpired:
            pass
        for entry in os.listdir(path):
            if entry.lower().endswith((".mix", ".exe", ".dll")):
                remove(os.path.join(path, entry))
        return Report(path, code)


class Report:
    def __init__(self, path, code):
        self.path = path
        self.code = code
        self.frames = {}
        self.players = {}
        self.end = f"NO END (exit code {code})"
        self.after_load = None
        report = os.path.join(path, "report.txt")
        if not os.path.exists(report):
            return
        with open(report) as file:
            for line in file:
                parts = line.split()
                if parts[0] == "END":
                    self.end = " ".join(parts[1:])
                elif parts[0] == "LOADED":
                    self.frames = {}
                elif parts[0] == "PLAYERS":
                    self.players = dict(part.split("=") for part in parts[1:])
                elif line.endswith("\n"):
                    self.frames[int(parts[0])] = dict(part.split("=") for part in parts[1:])


def compare(reference, other, first):
    """Returns a list of problems. All frames from `first` on have to be the same."""
    expected = sorted(frame for frame in reference.frames if frame >= first)
    if not expected:
        return [f"the reference game has no frames from {first} on: {reference.end}"]
    for frame in expected:
        if frame not in other.frames:
            return [f"frame {frame} is missing: {other.end}"]
        left, right = reference.frames[frame], other.frames[frame]
        names = [name for name in left if left[name] != right.get(name) and name not in IGNORED_SECTIONS]
        if names:
            return [f"frame {frame} differs: {', '.join(names)}"]
    if reference.end != other.end:
        return [f"the game ends with '{other.end}' in place of '{reference.end}'"]
    return []


def read_dump(path):
    blocks = {}
    with open(path, "rb") as file:
        data = file.read()
    position = 0
    while position < len(data):
        name = data[position : position + 16].split(b"\0")[0].decode()
        frame, number, size = struct.unpack_from("<3i", data, position + 16)
        position += 28
        blocks[(frame, name, number)] = data[position : position + size]
        position += size
    return blocks


def print_dump_differences(left_path, right_path, limit):
    left, right = read_dump(left_path), read_dump(right_path)
    shown = 0
    for key in sorted(set(left) | set(right)):
        if key not in left or key not in right:
            print(key, "only in", "first" if key in left else "second")
            shown += 1
        elif left[key] != right[key]:
            a, b = left[key], right[key]
            offsets = [i for i in range(min(len(a), len(b))) if a[i] != b[i]]
            for word in sorted({offset // 4 * 4 for offset in offsets})[:12]:
                print(key, f"+{word}", a[word : word + 4].hex(), b[word : word + 4].hex())
            shown += 1
        if shown >= limit:
            break


def test_scenario(runner, scenario, rich):
    args = runner.args
    base = os.path.splitext(scenario)[0]
    common = {"EndFrame": args.frames, "Orders": "yes", "Rich": "yes" if rich else "no"}
    results = []

    reference = runner.play(f"{base}-plain", Scenario=scenario, **common)
    if not reference.frames or reference.end.startswith("NO END"):
        return [(f"{base}: play", [f"the game did not run: {reference.end}"])]
    again = runner.play(f"{base}-again", Scenario=scenario, **common)
    results.append((f"{base}: play twice", compare(reference, again, 0)))

    # Rules and other settings of a match may not stay behind for the next one.
    for first in args.before:
        after = runner.play(f"{base}-after", Scenario=scenario, FirstScenario=first, LoadFrame=100, **common)
        results.append((f"{base}: start after {os.path.splitext(first)[0]}", compare(reference, after, 1)))

    every = args.frames // (args.points + 1)
    # A skirmish game can't be saved.
    if base.upper().startswith("SCM"):
        return results
    saving = runner.play(f"{base}-saving", Scenario=scenario, SaveEvery=every, SavePrefix="point", **common)
    results.append((f"{base}: saving does not change the game", compare(reference, saving, 0)))

    for point in range(every, args.frames, every):
        save = os.path.join(saving.path, f"point{point}.sav")
        if not os.path.exists(save):
            continue
        loaded = runner.play(f"{base}-load{point}", [save], LoadAtStart=f"point{point}.sav", **common)
        results.append((f"{base}: load frame {point} in a new process", compare(reference, loaded, point)))
        loaded = runner.play(
            f"{base}-reload{point}",
            [save],
            FirstScenario=args.first,
            LoadName=f"point{point}.sav",
            LoadFrame=60,
            **common,
        )
        results.append((f"{base}: load frame {point} during another mission", compare(reference, loaded, point)))
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", help="vanillara.exe built with SAVEGAME_TEST")
    parser.add_argument("--data", help="folder with the .mix files")
    parser.add_argument("--work", default="build/savetest", help="folder for the test games")
    parser.add_argument("--extra", nargs="*", default=[], help="more files for the game folders, such as maps")
    parser.add_argument("--first", default="SCG05EA.INI", help="mission that is played before a load")
    parser.add_argument(
        "--before",
        nargs="*",
        default=["SCU35EA.INI", "SCU42EA.INI", "SCA01EA.INI", "SCM01EA.INI"],
        help="matches that are played before the scenario starts",
    )
    parser.add_argument("--frames", type=int, default=3000)
    parser.add_argument("--points", type=int, default=5, help="number of saves in a game")
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--timeout", type=int, default=600)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--diff", nargs=2, metavar="DUMP", help="only compare two state dumps")
    parser.add_argument("--limit", type=int, default=60)
    parser.add_argument("scenarios", nargs="*", default=["SCG01EA.INI", "SCG05EA.INI", "SCU05EA.INI", "SCM01EA.INI"])
    args = parser.parse_args()

    if args.diff:
        print_dump_differences(args.diff[0], args.diff[1], args.limit)
        return 0
    if not args.exe or not args.data:
        parser.error("--exe and --data are required")

    runner = Runner(args)
    failed = passed = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for results in pool.map(lambda name: test_scenario(runner, name, True), args.scenarios):
            for name, problems in results:
                print("FAIL" if problems else "ok  ", name, *problems, sep="  ", flush=True)
                failed += bool(problems)
                passed += not problems
    print(f"{passed} passed, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
