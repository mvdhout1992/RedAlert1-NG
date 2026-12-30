#!/usr/bin/env python3
"""Checks that a replay gives the same game as the one that was recorded.

    python tests/savegame/replay.py --exe build/RelWithDebInfo/vanillara.exe --data <folder with the .mix files>

Scenarios with a name that starts with SCM are played as a skirmish game. The state of every frame has to be
the same, and so does the checksum in the replay.
"""

import argparse
import os
import struct
import sys

import run


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--data", required=True)
    parser.add_argument("--work", default="build/replaytest")
    parser.add_argument("--extra", nargs="*", default=[])
    parser.add_argument("--frames", type=int, default=3000)
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--timeout", type=int, default=600)
    parser.add_argument("scenarios", nargs="*", default=["SCG01EA.INI", "SCU05EA.INI", "SCM01EA.INI"])
    args = parser.parse_args()

    runner = run.Runner(args)
    failed = 0
    for scenario in args.scenarios:
        base = os.path.splitext(scenario)[0]
        settings = {"Scenario": scenario, "EndFrame": args.frames}

        recorded = runner.play(f"{base}-record", arguments=["-XX"], **settings)
        replay = os.path.join(recorded.path, "RECORD.BIN")
        if not os.path.exists(replay):
            print("FAIL", f"{base}: no replay was written: {recorded.end}", sep="  ")
            failed += 1
            continue

        # Change the checksum of one frame. The game has to report that, but not for a replay with the old
        # version number, which had another checksum.
        with open(replay, "rb") as file:
            data = bytearray(file.read())
        position = data.rfind(struct.pack("<i", args.frames // 2))
        data[position + 4] ^= 0xFF
        changed = os.path.join(runner.work, "changed", "RECORD.BIN")
        old = os.path.join(runner.work, "old", "RECORD.BIN")
        for path, version in ((changed, 2), (old, 1)):
            os.makedirs(os.path.dirname(path), exist_ok=True)
            struct.pack_into("<I", data, 4, version)
            with open(path, "wb") as file:
                file.write(data)

        for name, source, is_reported in (
            ("replay", replay, False),
            ("replay with a wrong checksum", changed, True),
            ("replay with a wrong checksum and the old version", old, False),
        ):
            played = runner.play(f"{base}-play", [source], arguments=["-XY"], **settings)
            problems = run.compare(recorded, played, 1)
            with open(os.path.join(played.path, "output.txt"), errors="replace") as file:
                if ("out of sync" in file.read()) != is_reported:
                    problems.append("the difference was not reported" if is_reported else "a difference was reported")
            print("FAIL" if problems else "ok  ", f"{base}: {name}", *problems, sep="  ", flush=True)
            failed += bool(problems)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
