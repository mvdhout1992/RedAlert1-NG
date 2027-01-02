#!/usr/bin/env python3
"""Launch a real vanillara Debug session for one scripted R1/R2 map fixture.

The runner copies the map into the game's data directory, writes a temporary
spawn.ini with IsSinglePlayer=Yes, launches the Debug executable with

    -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST -SPAWN --MS2-RUN=<ticks>

and optionally --MS2-TRACE=<file>, compares the exit code / trace / stdout with
an optional sidecar expectations file, and can compare a legacy baseline
observation against a recorded dfd6a58 baseline JSON.

Python 3 standard library only; runs offline.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_EXE = os.path.join("build", "vanillara-debug", "Debug", "vanillara.exe")
DEFAULT_FLAGS = ["-MINIMIZED", "-NOAUDIO", "-NOINTRO", "-LOCALHOST"]

FIRE_RE = re.compile(r"^tick=(?P<tick>\d+) fired rule=(?P<rule>.+)$")
ACTION_RE = re.compile(r"^tick=(?P<tick>\d+) action rule=(?P<rule>.+) entry=(?P<entry>\S+) result=ok$")
SKIP_ACTION_RE = re.compile(
    r"^tick=(?P<tick>\d+) action rule=(?P<rule>.+) entry=(?P<entry>\S+) result=skipped reason=(?P<reason>.+)$")
SKIP_RE = re.compile(r"^tick=(?P<tick>\d+) skip rule=(?P<rule>.+) reason=(?P<reason>.+)$")
DIAG_RE = re.compile(r"(error|warning):")
TEAM_RE = re.compile(r"^tick=(?P<tick>\d+) team=(?P<team>\S+) instance=(?P<instance>\d+) members=(?P<members>\d+) started$")
ORDER_RE = re.compile(
    r"^tick=(?P<tick>\d+) team=(?P<team>\S+) step=(?P<step>\d+) order=(?P<sub>\d+):(?P<order>\S+) "
    r"result=(?P<result>\S+)(?: reason=(?P<reason>\S+))?(?: (?P<detail>.+))?$")
COMMAND_RE = re.compile(
    r"^tick=(?P<tick>\d+) command kind=(?P<kind>\S+) target=(?P<target>\S+) result=(?P<result>ok|skipped)"
    r"(?: reason=(?P<reason>\S+))?$")
PRES_RE = re.compile(
    r"^tick=(?P<tick>\d+) presentation kind=(?P<kind>\S+) houses=(?P<houses>\S*) detail=(?P<detail>\S+)$")
RESULT_RE = re.compile(r"^tick=(?P<tick>\d+) result=(?P<result>win|lose)$")
PRESENTATION_ACTIONS = ("Message", "PlaySound", "PlaySpeech", "PlayMusic", "RevealRegion", "RevealMap")


def default_data_dir(exe):
    exe_dir = os.path.dirname(os.path.abspath(exe))
    candidate = os.path.join(os.path.dirname(exe_dir), "share", "vanillara")
    if os.path.isdir(candidate):
        return candidate
    return os.path.join(ROOT, "build", "vanillara-debug", "share", "vanillara")


def parse_trace(text):
    fires, actions, skipped_actions, skips = [], [], [], []
    teams, orders, commands, presentations, results = [], [], [], [], []
    for raw in text.splitlines():
        line = raw.rstrip("\r\n")
        m = FIRE_RE.match(line)
        if m:
            fires.append({"tick": int(m.group("tick")), "rule": m.group("rule")})
            continue
        m = ACTION_RE.match(line)
        if m:
            actions.append({"tick": int(m.group("tick")), "rule": m.group("rule"), "entry": m.group("entry")})
            continue
        m = SKIP_ACTION_RE.match(line)
        if m:
            skipped_actions.append({
                "tick": int(m.group("tick")), "rule": m.group("rule"),
                "entry": m.group("entry"), "reason": m.group("reason")})
            continue
        m = SKIP_RE.match(line)
        if m:
            skips.append({"tick": int(m.group("tick")), "rule": m.group("rule"), "reason": m.group("reason")})
            continue
        m = TEAM_RE.match(line)
        if m:
            teams.append({"tick": int(m.group("tick")), "team": m.group("team"),
                          "instance": int(m.group("instance")), "members": int(m.group("members"))})
            continue
        m = ORDER_RE.match(line)
        if m:
            record = {"tick": int(m.group("tick")), "team": m.group("team"), "step": int(m.group("step")),
                      "sub": int(m.group("sub")), "order": m.group("order"), "result": m.group("result")}
            if m.group("reason") is not None:
                record["reason"] = m.group("reason")
            if m.group("detail") is not None:
                record["detail"] = m.group("detail")
            orders.append(record)
            continue
        m = COMMAND_RE.match(line)
        if m:
            record = {"tick": int(m.group("tick")), "kind": m.group("kind"), "target": m.group("target"),
                      "result": m.group("result")}
            if m.group("reason") is not None:
                record["reason"] = m.group("reason")
            commands.append(record)
            continue
        m = PRES_RE.match(line)
        if m:
            presentations.append({"tick": int(m.group("tick")), "kind": m.group("kind"),
                                  "houses": m.group("houses"), "detail": m.group("detail")})
            continue
        m = RESULT_RE.match(line)
        if m:
            results.append({"tick": int(m.group("tick")), "result": m.group("result")})
    return {"fires": fires, "actions": actions, "skipped_actions": skipped_actions, "skips": skips,
            "teams": teams, "orders": orders, "commands": commands, "presentations": presentations,
            "results": results}


def action_type(entry):
    return entry.rsplit(".", 1)[-1]


def simulation_records(trace):
    """Simulation-relevant records; presentation queue items and presentation actions are excluded."""
    records = []
    for rec in trace["fires"]:
        records.append("%d|fire|%s" % (rec["tick"], rec["rule"]))
    for rec in trace["actions"]:
        kind = action_type(rec["entry"])
        if kind in PRESENTATION_ACTIONS:
            continue
        records.append("%d|action|%s|%s" % (rec["tick"], rec["rule"], kind))
    for rec in trace["skipped_actions"]:
        kind = action_type(rec["entry"])
        if kind in PRESENTATION_ACTIONS:
            continue
        records.append("%d|skip-action|%s|%s|%s" % (rec["tick"], rec["rule"], kind, rec["reason"]))
    for rec in trace["teams"]:
        records.append("%d|team|%s|%d" % (rec["tick"], rec["team"], rec["members"]))
    for rec in trace["orders"]:
        records.append("%d|order|%s|%d|%s|%s|%s|%s" % (
            rec["tick"], rec["team"], rec["step"], rec["order"], rec["result"], rec.get("reason", ""),
            rec.get("detail", "")))
    for rec in trace["commands"]:
        records.append("%d|command|%s|%s|%s|%s" % (
            rec["tick"], rec["kind"], rec["target"], rec["result"], rec.get("reason", "")))
    for rec in trace["results"]:
        records.append("%d|result|%s" % (rec["tick"], rec["result"]))
    return records


def simulation_hash(trace):
    payload = "\n".join(simulation_records(trace)).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def subset_matches(record, spec):
    for key, value in spec.items():
        if record.get(key) != value:
            return False
    return True


def check_trace_expectations(expect, trace, output, problems):
    for rule, spec in expect.get("rules", {}).items():
        ticks = [f["tick"] for f in trace["fires"] if f["rule"] == rule]
        if "fires" in spec and len(ticks) != spec["fires"]:
            problems.append("rule %s fired %d times, expected %d (ticks %s)" %
                            (rule, len(ticks), spec["fires"], ticks))
        if "ticks" in spec and ticks != spec["ticks"]:
            problems.append("rule %s fired at ticks %s, expected %s" % (rule, ticks, spec["ticks"]))
        if spec.get("noActions") and any(a["rule"] == rule for a in trace["actions"]):
            problems.append("rule %s unexpectedly executed actions" % rule)
    if "firesExact" in expect:
        want = [(f["tick"], f["rule"]) for f in expect["firesExact"]]
        got = [(f["tick"], f["rule"]) for f in trace["fires"]]
        if got != want:
            problems.append("fired sequence %s, expected %s" % (got, want))
    for spec in expect.get("skips", []):
        if spec not in trace["skips"]:
            problems.append("missing skip record %s" % spec)
    if "skipsExact" in expect:
        if trace["skips"] != expect["skipsExact"]:
            problems.append("skip records %s, expected %s" % (trace["skips"], expect["skipsExact"]))
    for spec in expect.get("actions", []):
        if spec not in trace["actions"]:
            problems.append("missing action record %s" % spec)
    if "actionsExact" in expect:
        if trace["actions"] != expect["actionsExact"]:
            problems.append("action records differ from expected")
    for spec in expect.get("skippedActions", []):
        if spec not in trace["skipped_actions"]:
            problems.append("missing skipped action record %s" % spec)
    for rule in expect.get("forbidFired", []):
        if any(f["rule"] == rule for f in trace["fires"]):
            problems.append("rule %s must not fire" % rule)
    for token in expect.get("diagnosticsContain", []):
        if token not in output:
            problems.append("diagnostic output does not contain %r" % token)
    for key, trace_key in (("commands", "commands"), ("orders", "orders"), ("teamStarts", "teams"),
                           ("presentations", "presentations"), ("results", "results")):
        for spec in expect.get(key, []):
            if not any(subset_matches(rec, spec) for rec in trace[trace_key]):
                problems.append("missing %s record %s" % (key, spec))
    for spec in expect.get("forbidCommands", []):
        if any(subset_matches(rec, spec) for rec in trace["commands"]):
            problems.append("forbidden command record %s occurred" % spec)
    for spec in expect.get("forbidOrders", []):
        if any(subset_matches(rec, spec) for rec in trace["orders"]):
            problems.append("forbidden order record %s occurred" % spec)


def safe_rel(path, root):
    try:
        rel = os.path.relpath(path, root)
    except ValueError:
        return path
    if rel.startswith(".."):
        return path
    return rel.replace("\\", "/")


def observation_transitions(lines):
    transitions = []
    last = None
    for index, line in enumerate(lines):
        fields = {}
        for token in line.strip().split():
            key, _, value = token.partition("=")
            fields[key] = value
        state = tuple((k, v) for k, v in fields.items() if k != "frame")
        if index == 0 or state != last:
            transitions.append({"tick": index + 1, "frame": int(fields.get("frame", "0")), "line": line})
            last = state
    return transitions


def observation_sha256(lines):
    payload = "".join(line + "\n" for line in lines).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def run_game(exe, data, map_path, ticks, trace_path, timeout, observe_path=None, include_trace=True):
    os.makedirs(data, exist_ok=True)
    map_name = "ms2fx_%s.mpr" % uuid.uuid4().hex[:12]
    map_target = os.path.join(data, map_name)
    spawn_path = os.path.join(data, "spawn.ini")
    backup = None
    if os.path.exists(spawn_path):
        with open(spawn_path, "rb") as handle:
            backup = handle.read()
    shutil.copyfile(map_path, map_target)
    try:
        with open(spawn_path, "w", newline="\r\n", encoding="ascii") as handle:
            handle.write("[Settings]\nIsSinglePlayer=Yes\nScenario=%s\n" % map_name)
        command = [os.path.abspath(exe)] + DEFAULT_FLAGS + [
            "-SPAWN", "--MS2-RUN=%d" % ticks]
        if include_trace:
            command.append("--MS2-TRACE=%s" % os.path.abspath(trace_path))
        env = os.environ.copy()
        if observe_path is not None:
            env["VANILLARA_LEGACY_OBSERVE"] = os.path.abspath(observe_path)
        try:
            completed = subprocess.run(command, cwd=data, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT, timeout=timeout, env=env)
            output = completed.stdout.decode("utf-8", errors="replace")
            return completed.returncode, output, None
        except subprocess.TimeoutExpired as error:
            partial = error.stdout.decode("utf-8", errors="replace") if error.stdout else ""
            return None, partial, "timed out after %s seconds" % timeout
    finally:
        if os.path.exists(map_target):
            os.remove(map_target)
        if backup is None:
            if os.path.exists(spawn_path):
                os.remove(spawn_path)
        else:
            with open(spawn_path, "wb") as handle:
                handle.write(backup)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Run a real scripted MS2 R1 map session")
    parser.add_argument("--exe", default=os.path.join(ROOT, DEFAULT_EXE))
    parser.add_argument("--map", required=True)
    parser.add_argument("--trace", default=None, help="MS2 trace output path")
    parser.add_argument("--baseline", default=None, help="legacy baseline JSON to compare against")
    parser.add_argument("--record-baseline", default=None, help="write observed legacy baseline JSON")
    parser.add_argument("--ticks", type=int, default=None, help="simulation ticks to run")
    parser.add_argument("--expect", choices=["win", "lose"], default=None,
                        help="require the session to end with this MS2 result")
    parser.add_argument("--data", default=None, help="game data directory (default: build share)")
    parser.add_argument("--timeout", type=float, default=90.0)
    parser.add_argument("-v", "--verbose", action="store_true")
    args = parser.parse_args(argv)

    exe = os.path.abspath(args.exe)
    map_path = os.path.abspath(args.map)
    if not os.path.isfile(exe):
        print("error: executable not found: %s" % exe)
        return 2
    if not os.path.isfile(map_path):
        print("error: map not found: %s" % map_path)
        return 2
    data = os.path.abspath(args.data) if args.data else default_data_dir(exe)
    if not os.path.isdir(data):
        print("error: game data directory not found: %s" % data)
        return 2

    expect_path = os.path.splitext(map_path)[0] + ".expect.json"
    expect = {}
    if os.path.isfile(expect_path):
        with open(expect_path, "r", encoding="utf-8") as handle:
            expect = json.load(handle)

    if args.expect is not None:
        expect["expectResult"] = args.expect

    baseline = None
    if args.baseline:
        with open(args.baseline, "r", encoding="utf-8") as handle:
            baseline = json.load(handle)

    ticks = args.ticks
    if ticks is None:
        ticks = expect.get("runTicks")
    if ticks is None and baseline is not None:
        ticks = baseline.get("runTicks")
    if ticks is None:
        ticks = 100

    temp_dir = tempfile.mkdtemp(prefix="ms2r1_")
    try:
        external_trace = args.trace is not None
        trace_path = os.path.abspath(args.trace) if external_trace else os.path.join(temp_dir, "trace.log")
        if os.path.exists(trace_path):
            os.remove(trace_path)
        need_observe = baseline is not None or args.record_baseline is not None
        observe_path = os.path.join(temp_dir, "legacy_observe.log") if need_observe else None
        code, output, error = run_game(exe, data, map_path, ticks, trace_path, args.timeout, observe_path,
                                          include_trace=args.record_baseline is None)
        problems = []
        if error is not None:
            problems.append(error)
        trace_text = ""
        if os.path.isfile(trace_path):
            with open(trace_path, "r", encoding="utf-8", errors="replace") as handle:
                trace_text = handle.read()
        trace = parse_trace(trace_text)

        if expect:
            expected_exit = expect.get("exit", 0)
            if code != expected_exit:
                problems.append("exit code %s, expected %d" % (code, expected_exit))
            if expect.get("traceEmpty"):
                if trace_text.strip():
                    problems.append("trace is not empty (%d line(s))" % len(trace_text.splitlines()))
            check_trace_expectations(expect, trace, output, problems)
            wanted_result = expect.get("expectResult")
            if wanted_result:
                if not trace["results"]:
                    problems.append("no result record in trace, expected %s" % wanted_result)
                else:
                    last_result = trace["results"][-1]
                    if last_result["result"] != wanted_result:
                        problems.append("result %s at tick %d, expected %s" %
                                        (last_result["result"], last_result["tick"], wanted_result))
                    if "resultTick" in expect and last_result["tick"] != expect["resultTick"]:
                        problems.append("result at tick %d, expected tick %d" %
                                        (last_result["tick"], expect["resultTick"]))
                    if len(trace["results"]) != 1:
                        problems.append("%d result records, expected exactly one" % len(trace["results"]))
            sim_hash = simulation_hash(trace)
            free_map = expect.get("presentationFreeMap")
            if free_map:
                alt_path = os.path.join(os.path.dirname(map_path), free_map)
                if not os.path.isfile(alt_path):
                    problems.append("presentation-free map not found: %s" % alt_path)
                else:
                    alt_trace_path = os.path.join(temp_dir, "nopres_trace.log")
                    alt_code, alt_output, alt_error = run_game(exe, data, alt_path, ticks, alt_trace_path,
                                                                args.timeout, None)
                    if alt_error is not None:
                        problems.append("presentation-free run: %s" % alt_error)
                    elif alt_code != 0:
                        problems.append("presentation-free run exited %s" % alt_code)
                    else:
                        with open(alt_trace_path, "r", encoding="utf-8", errors="replace") as handle:
                            alt_trace = parse_trace(handle.read())
                        alt_hash = simulation_hash(alt_trace)
                        if alt_hash != sim_hash:
                            problems.append("simulation hash %s differs from presentation-free run %s" %
                                            (sim_hash, alt_hash))
                        if not trace["presentations"]:
                            problems.append("presentation queue is empty in the main run")
        else:
            sim_hash = simulation_hash(trace)

        observation_lines = []
        if need_observe:
            if os.path.isfile(observe_path):
                with open(observe_path, "r", encoding="utf-8", errors="replace") as handle:
                    observation_lines = [line.rstrip("\r\n") for line in handle if line.strip()]
            if not observation_lines:
                problems.append("legacy observation produced no lines")
            if trace_text.strip():
                problems.append("legacy baseline wrote %d MS2 trace line(s)" % len(trace_text.splitlines()))
            if code is not None and code != 0:
                problems.append("legacy baseline exited %s" % code)
            if any(DIAG_RE.search(line) for line in output.splitlines()):
                problems.append("legacy baseline printed an MS2 diagnostic")
            digest = observation_sha256(observation_lines)
            transitions = observation_transitions(observation_lines)
            if args.record_baseline:
                record = {
                    "schema": "ms2-legacy-baseline",
                    "schemaVersion": 1,
                    "sourceCommit": "dfd6a581bd88977c9b1f0fae2af8ff9bdb5bb8b9",
                    "map": safe_rel(map_path, ROOT),
                    "runTicks": ticks,
                    "observation": "VANILLARA_LEGACY_OBSERVE: one line per LogicClass::AI tick",
                    "observationSha256": digest,
                    "transitions": transitions,
                }
                with open(args.record_baseline, "w", encoding="utf-8", newline="\n") as handle:
                    json.dump(record, handle, indent=2)
                    handle.write("\n")
                print("recorded legacy baseline: %s (%d ticks, sha256=%s)" %
                      (args.record_baseline, ticks, digest))
            elif baseline is not None:
                if digest != baseline.get("observationSha256"):
                    problems.append("legacy observation hash %s != baseline %s" %
                                    (digest, baseline.get("observationSha256")))
                if transitions != baseline.get("transitions"):
                    problems.append("legacy observation transitions differ from baseline")

        for line in problems:
            print("FAIL %s" % line)
        if args.verbose or not problems:
            print("map=%s ticks=%d exit=%s fires=%d actions=%d skips=%d orders=%d commands=%d simHash=%s trace=%s" %
                  (safe_rel(map_path, ROOT), ticks, code,
                   len(trace["fires"]), len(trace["actions"]), len(trace["skips"]),
                   len(trace["orders"]), len(trace["commands"]), sim_hash[:16],
                   safe_rel(trace_path, ROOT) if external_trace else "<temp>"))
            if args.verbose:
                for rec in trace["fires"]:
                    print("  fire tick=%d rule=%s" % (rec["tick"], rec["rule"]))
                for rec in trace["skips"]:
                    print("  skip tick=%d rule=%s reason=%s" % (rec["tick"], rec["rule"], rec["reason"]))
                for rec in trace["skipped_actions"]:
                    print("  skipped-action tick=%d rule=%s entry=%s reason=%s" %
                          (rec["tick"], rec["rule"], rec["entry"], rec["reason"]))
            if need_observe and baseline is not None and not problems:
                print("  legacy baseline matches %s (sha256=%s, transitions=%d)" %
                      (safe_rel(os.path.abspath(args.baseline), ROOT),
                       baseline.get("observationSha256", "")[:16], len(baseline.get("transitions", []))))
            if code == 1 and not args.record_baseline:
                for line in output.splitlines():
                    if "error:" in line or "exceeds cap" in line:
                        print("  diagnostic: %s" % line.strip())
        if problems:
            if output:
                tail = "\n".join("  game: " + line for line in output.splitlines()[-12:])
                print(tail)
            return 1
        if expect.get("exit", 0) == 0 and code != 0:
            return 1
        print("OK")
        return 0
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
