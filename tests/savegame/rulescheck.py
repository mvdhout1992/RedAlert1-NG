#!/usr/bin/env python3
"""Checks that a network game refuses different rules, map or theater files before the first frame.

Every case plays a real two-player localhost spawn game from the same data. The matching case has to run
normally. In the changed cases one player has another active rules file, another map file, MPLAYER.INI or
THEATERS.INI / theater INI file; both players have to stop with frame 0 and the mismatch message.

    python tests/savegame/rulescheck.py --exe build/test-game/Debug/vanillara.exe --data <folder with .mix files>
"""

import argparse
import concurrent.futures
import os
import re
import sys

import network
import run


def play_all(runner, scenario, extras, frames, base_port):
    options = argparse.Namespace(seed=1234, computers=0, aftermath=False, players=len(extras))
    with concurrent.futures.ThreadPoolExecutor(len(extras)) as pool:
        games = []
        for player, files in enumerate(extras):
            all_files = {"SPAWN.INI": network.settings_for(player, scenario, base_port, options)}
            all_files.update(files)
            games.append(
                pool.submit(
                    runner.play,
                    f"{scenario.split('.')[0]}-{base_port}-player{player}",
                    files=all_files,
                    arguments=["-SPAWN"],
                    EndFrame=frames,
                    Clicks="yes",
                )
            )
        return [game.result() for game in games]


def output_of(report):
    path = os.path.join(report.path, "output.txt")
    return open(path, errors="replace").read() if os.path.exists(path) else ""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--data", required=True)
    parser.add_argument("--work", default="build/rulescheck")
    parser.add_argument("--extra", nargs="*", default=[])
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    runner = run.Runner(args)
    data = args.data
    rules = open(os.path.join(data, "rules.ini"), errors="replace").read()
    changed_rules, count = re.subn(r"(?m)^([A-Za-z0-9_]+=)No\b", r"\1Yes", rules, count=1)
    if not count:
        changed_rules = rules + "\n; rulescheck changed rule\n"
    map_text = open(os.path.join(data, "spawnmap.ini"), errors="replace").read()
    mplayer = "[MultiPlayer]\nAftermath=0\n"
    theaters = "[Theaters]\n0=TEMPERATE\n"
    theater_ini = "[TEMPERATE]\nName=Temperate\n"
    renamed_options = argparse.Namespace(seed=1234, computers=0, aftermath=False, players=2)
    renamed_settings = network.settings_for(1, "DOWNLOAD.TMP", 22260, renamed_options)
    cases = [
        ("matching-2p", "SCM01EA.INI", [{}, {}], True),
        ("matching-files-2p", "SCM01EA.INI", [{"MPLAYER.INI": mplayer, "THEATERS.INI": theaters, "TEMPERAT.INI": theater_ini}] * 2, True),
        ("changed-rule", "SCM01EA.INI", [{}, {"RULES.INI": changed_rules}], False),
        ("changed-map", "spawnmap.ini", [{"spawnmap.ini": map_text}, {"spawnmap.ini": map_text + "\n; rulescheck changed map\n"}], False),
        ("changed-mplayer", "SCM01EA.INI", [{}, {"MPLAYER.INI": mplayer}], False),
        ("changed-theater", "SCM01EA.INI", [{}, {"THEATERS.INI": theaters, "TEMPERAT.INI": theater_ini}], False),
        ("matching-renamed-map-2p", "spawnmap.ini", [{"spawnmap.ini": map_text}, {"DOWNLOAD.TMP": map_text, "SPAWN.INI": renamed_settings}], "handshake"),
    ]
    failed = 0
    for index, (name, scenario, extras, should_match) in enumerate(cases):
        frames = 120 if should_match else 60
        if name == "matching-renamed-map-2p":
            frames = 20
        reports = play_all(runner, scenario, extras, frames, 22200 + index * 10)
        problems = []
        if should_match == "handshake":
            # Different scenario names make the in-game checksums legitimately differ; only the
            # pre-frame match checksum has to accept the identical map bytes under both names.
            for report in reports:
                if len(report.frames) < frames:
                    problems.append(f"only {len(report.frames)} frames were played: {report.end}")
                if "mismatch" in (report.end + output_of(report)).lower():
                    problems.append("unexpected mismatch: " + report.end)
        elif should_match:
            count, problems = network.compare(reports)
            if count < frames // 2:
                problems.append(f"only {count} frames were played: " + ", ".join(r.end for r in reports))
            for report in reports:
                if "mismatch" in (report.end + output_of(report)).lower():
                    problems.append("unexpected mismatch: " + report.end)
        else:
            mismatched = 0
            messages = 0
            for report in reports:
                output = output_of(report)
                if report.frames:
                    problems.append(f"played {len(report.frames)} frames before refusing: end='{report.end}'")
                if report.end.startswith("0 MISMATCH"):
                    mismatched += 1
                    if "rules or map do not match the other players" in output:
                        messages += 1
                else:
                    problems.append(f"unexpected end without mismatch: end='{report.end}'")
            if mismatched != len(reports):
                problems.append("not every player refused with MISMATCH before frame 1")
            if messages != len(reports):
                problems.append("clear mismatch message missing from every player output")
        summary = ", ".join(report.end for report in reports)
        print("FAIL" if problems else "ok  ", name, f"({summary})", *problems, sep="  ", flush=True)
        failed += bool(problems)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
