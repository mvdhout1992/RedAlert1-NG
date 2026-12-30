#!/usr/bin/env python3
"""Checks that the checksum of the game is the same for all players of a network game.

Starts a game for every player on this computer. The players give different orders, and select, group and
scroll differently. Every section of the checksum has to stay the same in every frame.

    python tests/savegame/network.py --exe build/test-game/Debug/vanillara.exe --data <folder with the .mix files>
"""

import argparse
import concurrent.futures
import os
import sys

import run

GAME_SETTINGS = """[Settings]
Name=Player{number}
Side={side}
Color={number}
Scenario={scenario}
Seed={seed}
GameID=1
Port={port}
GameSpeed=0
Bases=Yes
Credits=10000
OreRegenerates=Yes
Crates=Yes
UnitCount=10
AIPlayers={computers}
TechLevel=10
Aftermath={aftermath}
NetworkVersionProtocol=0
FrameSendRate=2
"""

OTHER_SETTINGS = """
[Other{index}]
Name=Player{number}
Side={side}
Color={number}
Ip=127.0.0.1
Port={port}
"""

SIDES = [2, 0, 4, 3, 5, 6, 1, 7]


def settings_for(player, scenario, base_port, args):
    text = GAME_SETTINGS.format(
        number=player,
        side=SIDES[player],
        scenario=scenario,
        seed=args.seed,
        port=base_port + player,
        computers=args.computers,
        aftermath="Yes" if args.aftermath else "No",
    )
    others = [number for number in range(args.players) if number != player]
    for index, number in enumerate(others, 1):
        text += OTHER_SETTINGS.format(index=index, number=number, side=SIDES[number], port=base_port + number)
    return text


def compare(reports):
    """Compares the checksums of frames that all players have. Returns the number of frames and the problems."""
    frames = sorted(set.intersection(*(set(report.frames) for report in reports)))
    problems = []
    differing = {}
    for frame in frames:
        first = reports[0].frames[frame]
        for report in reports[1:]:
            for name, value in first.items():
                if name.startswith("sync") and report.frames[frame][name] != value:
                    differing.setdefault(name, frame)
    if differing:
        problems.append("differs: " + ", ".join(f"{name} from frame {frame}" for name, frame in differing.items()))
    return len(frames), problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--data", required=True)
    parser.add_argument("--work", default="build/networktest")
    parser.add_argument("--extra", nargs="*", default=[])
    parser.add_argument("--players", type=int, default=2)
    parser.add_argument("--computers", type=int, default=2)
    parser.add_argument("--aftermath", action="store_true")
    parser.add_argument("--frames", type=int, default=3000)
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--port", type=int, default=21234)
    parser.add_argument("--timeout", type=int, default=900)
    parser.add_argument("--dump", nargs=2, type=int, metavar=("FROM", "TO"), help="also write the whole state")
    parser.add_argument("scenarios", nargs="*", default=["SCM01EA.INI"])
    args = parser.parse_args()

    runner = run.Runner(args)
    failed = 0
    for scenario in args.scenarios:
        base = os.path.splitext(scenario)[0]
        extra = {}
        if args.dump:
            extra = {"Dump": "state.bin", "DumpFrom": args.dump[0], "DumpTo": args.dump[1]}
        with concurrent.futures.ThreadPoolExecutor(args.players) as pool:
            games = [
                pool.submit(
                    runner.play,
                    f"{base}-player{player}",
                    files={"SPAWN.INI": settings_for(player, scenario, args.port, args)},
                    arguments=["-SPAWN"],
                    EndFrame=args.frames,
                    Clicks="yes",
                    **extra,
                )
                for player in range(args.players)
            ]
            reports = [game.result() for game in games]
        count, problems = compare(reports)
        if count < args.frames // 2:
            problems.append(f"only {count} frames were played: " + ", ".join(report.end for report in reports))
        print("FAIL" if problems else "ok  ", f"{base}: {args.players} players, {count} frames", *problems, sep="  ")
        failed += bool(problems)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
