#!/usr/bin/env python3
"""Validate P058 probe output (build/probe33-attempt34.txt by default)."""
import argparse
import re
import sys

EXPECTED_BOUNDS = {
    ("action46-before", 90): (32, 32, 64, 64),
    ("action46-after", 90): (10, 8, 40, 30),
    ("action46-before", 270): (10, 8, 40, 30),
    ("action46-after", 270): (32, 32, 64, 64),
}
RESTORED_BOUNDS = (32, 32, 64, 64)
SMALL_BOUNDS = (10, 8, 40, 30)
MCV12_POS = (14208, 11136)
SNAP_ORDER = [
    ("action46-before", 90), ("action46-after", 90),
    ("action46-before", 270), ("action46-after", 270),
    ("frame380", 380),
]


def fail(message):
    raise ValueError(message)


def parse(path):
    snaps = {}
    order = []
    cur = None
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for lineno, line in enumerate(handle, 1):
            line = line.rstrip("\r\n")
            if line.startswith("SNAP "):
                match = re.fullmatch(r"SNAP (\S+) frame=(\d+)", line)
                if not match:
                    fail("%s:%d malformed SNAP line" % (path, lineno))
                key = (match.group(1), int(match.group(2)))
                if key in snaps:
                    fail("%s:%d duplicate snapshot %r" % (path, lineno, key))
                cur = {"map": None, "U": {}, "I": {}, "B": {}, "H": {}}
                snaps[key] = cur
                order.append(key)
            elif cur is None:
                if line.strip():
                    fail("%s:%d data before first SNAP" % (path, lineno))
            elif line.startswith("MAP "):
                match = re.fullmatch(r"MAP x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+)", line)
                if not match:
                    fail("%s:%d malformed MAP line" % (path, lineno))
                cur["map"] = tuple(int(v) for v in match.groups())
            elif line[:2] in ("U ", "I ", "B ", "H "):
                kind = line[0]
                fields = dict(re.findall(r"([A-Za-z]+)=([^\s]+)", line[2:]))
                if kind in ("U", "I", "B"):
                    try:
                        identity = (kind, fields["id"], fields["owner"], fields["type"])
                        pos = (int(fields["x"]), int(fields["y"]))
                    except (KeyError, ValueError):
                        fail("%s:%d malformed %s line" % (path, lineno, kind))
                    if identity in cur[kind]:
                        fail("%s:%d duplicate identity %r" % (path, lineno, identity))
                    cur[kind][identity] = pos
                else:
                    try:
                        cur["H"][fields["house"]] = fields
                    except KeyError:
                        fail("%s:%d malformed H line" % (path, lineno))
    return snaps, order


def by_owner(snap, kind, owner):
    return {k: v for k, v in snap[kind].items() if k[2] == owner}


def in_rect(pos, bounds):
    x, y, w, h = bounds
    cell = (pos[0] // 256, pos[1] // 256)
    return x <= cell[0] < x + w and y <= cell[1] < y + h


def check(path):
    snaps, order = parse(path)
    for key in SNAP_ORDER:
        if key not in snaps:
            fail("missing snapshot %r" % (key,))
    if order != SNAP_ORDER:
        fail("snapshot order/set is %r, expected %r" % (order, SNAP_ORDER))
    for key, bounds in EXPECTED_BOUNDS.items():
        if snaps[key]["map"] != bounds:
            fail("%r bounds %r != expected %r" % (key, snaps[key]["map"], bounds))
    if snaps[("frame380", 380)]["map"] != RESTORED_BOUNDS:
        fail("frame380 bounds %r != restored %r" % (snaps[("frame380", 380)]["map"], RESTORED_BOUNDS))

    for frame in (90, 270):
        before = snaps[("action46-before", frame)]
        after = snaps[("action46-after", frame)]
        for kind in ("U", "I"):
            if before[kind] != after[kind]:
                fail("owner 12+13 %s identity/position changed across action at frame %d" % (kind, frame))
        if len(before["U"]) != 12 or len(before["I"]) != 4:
            fail("expected 12 units + 4 infantry at frame %d, got %d + %d" % (frame, len(before["U"]), len(before["I"])))

    base = snaps[("action46-before", 90)]
    base12 = {kind: by_owner(base, kind, "12") for kind in ("U", "I")}
    if len(base12["U"]) != 6 or len(base12["I"]) != 2:
        fail("expected 6 owner-12 units + 2 infantry, got %d + %d" % (len(base12["U"]), len(base12["I"])))
    for key in SNAP_ORDER:
        for kind in ("U", "I"):
            if by_owner(snaps[key], kind, "12") != base12[kind]:
                fail("owner 12 %s not retained in snapshot %r" % (kind, key))
            if len(by_owner(snaps[key], kind, "12")) != len(base12[kind]):
                fail("owner 12 %s count changed in snapshot %r" % (kind, key))
    for identity, pos in base12["U"].items():
        if identity[3] == "MCV" and pos != MCV12_POS:
            fail("owner 12 MCV %r at %r, expected %r" % (identity[1], pos, MCV12_POS))

    for frame in (90, 270):
        mcv = by_owner(snaps[("action46-after", frame)], "U", "13")
        mcv = [pos for k, pos in mcv.items() if k[3] == "MCV"]
        if len(mcv) != 1:
            fail("expected one owner-13 MCV at frame %d" % frame)
        if in_rect(mcv[0], SMALL_BOUNDS) or not in_rect(mcv[0], RESTORED_BOUNDS):
            fail("owner-13 MCV at %r not outside small/inside original at frame %d" % (mcv[0], frame))
    mcv270 = [pos for k, pos in by_owner(snaps[("action46-after", 270)], "U", "13").items() if k[3] == "MCV"]
    facts = [pos for k, pos in by_owner(snaps[("frame380", 380)], "B", "13").items() if k[3] == "FACT"]
    if len(facts) != 1 or facts[0] != mcv270[0]:
        fail("frame380 owner-13 FACT %r not at moved MCV cell %r" % (facts, mcv270))
    print("P058 probe OK: 4 bounds, 12+4 identities across action pairs, owner-12 guards retained, FACT at MCV cell")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", nargs="?", default="build/probe33-attempt34.txt")
    args = parser.parse_args(argv)
    try:
        check(args.fixture)
    except (OSError, ValueError) as exc:
        print("P058 probe FAIL: %s" % exc, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
