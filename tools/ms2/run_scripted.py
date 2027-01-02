#!/usr/bin/env python3
"""Launch real vanillara Debug sessions for scripted MS2 maps (gates R1-R3).

The runner copies the map into the game's data directory, writes a temporary
spawn.ini with IsSinglePlayer=Yes and a deterministic Seed, launches the Debug
executable with

    -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST -SPAWN --MS2-RUN=<ticks>

and optionally --MS2-TRACE=<file>, compares the exit code / trace / stdout with
an optional sidecar expectations file, and can compare a legacy baseline
observation against a recorded dfd6a58 baseline JSON.

R3 additions:
  * --save-at N --reload runs the map uninterrupted and then with a real save
    at tick N (--MS2-SAVE/--MS2-SAVE-AT) and reload (--MS2-LOAD) and requires
    the same action hash (engine rolling hash and Python raw trace hash) and
    the same simulation hash.
  * --peers 2 runs two real -LOCALHOST peers with separate spawn.ini files and
    requires identical action hashes; --peer2-map <altered map> requires both
    peers to reject the map before start with a map digest diagnostic.
  * Action hash: 64-bit FNV-1a over simulation trace lines (presentation queue
    and presentation action lines excluded), reported by the engine as
    "MS2 actionhash=<hex> tick=<n> exit=<n>".

Python 3 standard library only; runs offline.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_EXE = os.path.join("build", "vanillara-debug", "Debug", "vanillara.exe")
DEFAULT_FLAGS = ["-MINIMIZED", "-NOAUDIO", "-NOINTRO", "-LOCALHOST"]
DEFAULT_SEED = 1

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
ENGINE_HASH_RE = re.compile(r"^MS2 actionhash=(?P<hash>[0-9a-f]{16}) tick=(?P<tick>\d+) exit=(?P<exit>-?\d+)$")
SAVE_REPORT_RE = re.compile(r"^ms2: saved (?P<path>.+) at tick (?P<tick>\d+) ms2chunk=(?P<chunk>yes|no)$")
PRESENTATION_ACTIONS = ("Message", "PlaySound", "PlaySpeech", "PlayMusic", "RevealRegion", "RevealMap")
PRESENTATION_ENTRY_RE = re.compile(r" entry=Action\.\d+\.(?:%s) " % "|".join(PRESENTATION_ACTIONS))
ACTION_ENTRY_RE = re.compile(
    r"^tick=(?P<tick>\d+) action rule=(?P<rule>.+) entry=Action\.\d+\.(?P<type>\S+) "
    r"result=(?P<result>\S+)(?: reason=(?P<reason>.*))?$")
ACTION_HASH_OFFSET = 14695981039346656037
ACTION_HASH_PRIME = 1099511628211
ACTION_HASH_MASK = 0xFFFFFFFFFFFFFFFF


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


def simulation_trace_lines(text):
    """Raw simulation trace lines: presentation queue/action lines and summaries excluded."""
    lines = []
    for raw in text.splitlines():
        line = raw.rstrip("\r\n")
        if not line:
            continue
        if line.startswith("ms2 "):
            continue
        if " presentation kind=" in line:
            continue
        if PRESENTATION_ENTRY_RE.search(line):
            continue
        m = ACTION_ENTRY_RE.match(line)
        if m:
            canonical = "tick=%s action rule=%s type=%s result=%s" % (
                m.group("tick"), m.group("rule"), m.group("type"), m.group("result"))
            if m.group("reason") is not None:
                canonical += " reason=%s" % m.group("reason")
            lines.append(canonical)
            continue
        lines.append(line)
    return lines


def action_hash(text):
    """64-bit FNV-1a over the raw simulation trace lines, matching the engine hash."""
    value = ACTION_HASH_OFFSET
    for line in simulation_trace_lines(text):
        for byte in (line + "\n").encode("utf-8"):
            value ^= byte
            value = (value * ACTION_HASH_PRIME) & ACTION_HASH_MASK
    return "%016x" % value


def engine_action_hash(output):
    """Last MS2 action hash reported by the engine on stdout, or None."""
    found = None
    for line in output.splitlines():
        m = ENGINE_HASH_RE.match(line.strip())
        if m:
            found = {"hash": m.group("hash"), "tick": int(m.group("tick")), "exit": int(m.group("exit"))}
    return found


def saved_report(output):
    found = None
    for line in output.splitlines():
        m = SAVE_REPORT_RE.match(line.strip())
        if m:
            found = {"path": m.group("path"), "tick": int(m.group("tick")), "chunk": m.group("chunk")}
    return found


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


def check_result_expectations(expect, trace, problems):
    wanted_result = expect.get("expectResult")
    if not wanted_result:
        return
    if not trace["results"]:
        problems.append("no result record in trace, expected %s" % wanted_result)
        return
    last_result = trace["results"][-1]
    if last_result["result"] != wanted_result:
        problems.append("result %s at tick %d, expected %s" %
                        (last_result["result"], last_result["tick"], wanted_result))
    if "resultTick" in expect and last_result["tick"] != expect["resultTick"]:
        problems.append("result at tick %d, expected tick %d" %
                        (last_result["tick"], expect["resultTick"]))
    if len(trace["results"]) != 1:
        problems.append("%d result records, expected exactly one" % len(trace["results"]))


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


def single_player_spawn(map_name, seed):
    return ("[Settings]\r\nIsSinglePlayer=Yes\r\nScenario=%s\r\nSeed=%d\r\n" % (map_name, seed))


def run_game(exe, data, map_path, ticks, trace_path, timeout, observe_path=None, include_trace=True,
             seed=DEFAULT_SEED, extra_args=None, work_dir=None, map_name=None, spawn_text=None):
    """Run one real game process; returns (returncode, output, error)."""
    directory = work_dir if work_dir is not None else data
    os.makedirs(directory, exist_ok=True)
    if map_name is None:
        map_name = "ms2fx_%s.mpr" % uuid.uuid4().hex[:12]
    map_target = os.path.join(directory, map_name)
    spawn_path = os.path.join(directory, "spawn.ini")
    backup = None
    if os.path.exists(spawn_path):
        with open(spawn_path, "rb") as handle:
            backup = handle.read()
    shutil.copyfile(map_path, map_target)
    try:
        text = spawn_text if spawn_text is not None else single_player_spawn(map_name, seed)
        with open(spawn_path, "w", newline="\r\n", encoding="ascii") as handle:
            handle.write(text)
        command = [os.path.abspath(exe)] + DEFAULT_FLAGS + ["-SPAWN", "--MS2-RUN=%d" % ticks]
        if extra_args:
            command.extend(extra_args)
        if include_trace:
            command.append("--MS2-TRACE=%s" % os.path.abspath(trace_path))
        env = os.environ.copy()
        if observe_path is not None:
            env["VANILLARA_LEGACY_OBSERVE"] = os.path.abspath(observe_path)
        try:
            completed = subprocess.run(command, cwd=directory, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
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


def read_text(path):
    if not os.path.isfile(path):
        return ""
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return handle.read()


def read_observation(path):
    if not os.path.isfile(path):
        return []
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return [line.rstrip("\r\n") for line in handle if line.strip()]


def compare_observation(observation_lines, baseline, label, problems):
    if not observation_lines:
        problems.append("%s observation produced no lines" % label)
    digest = observation_sha256(observation_lines)
    transitions = observation_transitions(observation_lines)
    if digest != baseline.get("observationSha256"):
        problems.append("%s observation hash %s != baseline %s" %
                        (label, digest, baseline.get("observationSha256")))
    if transitions != baseline.get("transitions"):
        problems.append("%s observation transitions differ from baseline" % label)
    return digest, transitions


def run_uninterrupted(exe, data, map_path, ticks, timeout, expect, need_observe, args, temp_dir):
    trace_path = os.path.join(temp_dir, "trace.log")
    if os.path.exists(trace_path):
        os.remove(trace_path)
    observe_path = os.path.join(temp_dir, "legacy_observe.log") if need_observe else None
    code, output, error = run_game(exe, data, map_path, ticks, trace_path, timeout, observe_path,
                                   include_trace=args.record_baseline is None, seed=args.seed)
    trace_text = read_text(trace_path)
    trace = parse_trace(trace_text)
    return {"code": code, "output": output, "error": error, "trace_path": trace_path,
            "trace_text": trace_text, "trace": trace, "observe_path": observe_path,
            "sim_hash": simulation_hash(trace), "action_hash": action_hash(trace_text),
            "engine_hash": engine_action_hash(output)}


def report_problems(problems, output):
    for line in problems:
        print("FAIL %s" % line)
    if problems and output:
        tail = "\n".join("  game: " + line for line in output.splitlines()[-12:])
        print(tail)


def run_save_reload(exe, data, map_path, ticks, timeout, expect, baseline, args, temp_dir):
    problems = []
    save_path = os.path.join(temp_dir, "ms2save.sav")
    map_name = "ms2fx_%s.mpr" % uuid.uuid4().hex[:12]
    need_observe = baseline is not None or args.record_baseline is not None

    # 1. Uninterrupted reference run (all existing checks).
    main = run_uninterrupted(exe, data, map_path, ticks, timeout, expect, need_observe, args, temp_dir)
    if main["error"] is not None:
        problems.append("uninterrupted run: %s" % main["error"])
    if expect:
        if main["code"] != expect.get("exit", 0):
            problems.append("uninterrupted exit code %s, expected %d" % (main["code"], expect.get("exit", 0)))
        if expect.get("traceEmpty") and main["trace_text"].strip():
            problems.append("uninterrupted trace is not empty")
        check_trace_expectations(expect, main["trace"], main["output"], problems)
        check_result_expectations(expect, main["trace"], problems)
    if main["engine_hash"] is not None and main["engine_hash"]["hash"] != main["action_hash"]:
        problems.append("uninterrupted engine action hash %s != Python raw action hash %s" %
                        (main["engine_hash"]["hash"], main["action_hash"]))

    # 2. Save at tick N.
    save_at = args.save_at
    phase1_trace = os.path.join(temp_dir, "save_phase1.log")
    phase1_observe = os.path.join(temp_dir, "save_phase1_observe.log") if need_observe else None
    save_args = ["--MS2-SAVE=%s" % save_path, "--MS2-SAVE-AT=%d" % save_at]
    code1, out1, err1 = run_game(exe, data, map_path, save_at, phase1_trace, timeout, phase1_observe,
                                 include_trace=args.record_baseline is None, seed=args.seed, extra_args=save_args,
                                 map_name=map_name)
    if err1 is not None:
        problems.append("save phase: %s" % err1)
    if code1 != 0:
        problems.append("save phase exit code %s, expected 0" % code1)
    saved = saved_report(out1)
    if saved is None:
        problems.append("save phase did not report a save")
    else:
        if saved["tick"] != save_at:
            problems.append("save reported at tick %d, expected %d" % (saved["tick"], save_at))
        expected_chunk = "yes" if main["trace_text"].strip() else "no"
        if saved["chunk"] != expected_chunk:
            problems.append("save reported ms2chunk=%s, expected %s" % (saved["chunk"], expected_chunk))
    if not os.path.isfile(save_path):
        problems.append("save file was not written: %s" % save_path)

    # 3. Reload and continue to the total tick count (or require rejection on a changed map).
    phase2_trace = os.path.join(temp_dir, "save_phase2.log")
    phase2_observe = os.path.join(temp_dir, "save_phase2_observe.log") if need_observe else None
    reload_args = ["--MS2-LOAD=%s" % save_path]
    reload_map = os.path.abspath(args.reload_map) if args.reload_map else map_path
    code2, out2, err2 = run_game(exe, data, reload_map, ticks, phase2_trace, timeout, phase2_observe,
                                 include_trace=args.record_baseline is None, seed=args.seed, extra_args=reload_args,
                                 map_name=map_name)
    if err2 is not None:
        problems.append("reload phase: %s" % err2)
    if args.reload_map:
        if code2 == 0:
            problems.append("reload with changed map exited 0, expected rejection")
        if "error: MS2 save rejected" not in out2 or "map digest mismatch" not in out2:
            problems.append("reload with changed map did not print an MS2 save digest diagnostic")
        if "error: failed to load MS2 save" not in out2:
            problems.append("reload with changed map did not fail the load")
        if engine_action_hash(out2) is not None:
            problems.append("reload with changed map reported an action hash")
        if read_text(phase2_trace).strip():
            problems.append("reload with changed map wrote trace lines")
        if problems:
            report_problems(problems, out1 + out2)
            return 1
        print("map=%s saveAt=%d reloadMap=%s reload=rejected diagnostic=map-digest-mismatch exit=%s" %
              (safe_rel(map_path, ROOT), save_at, safe_rel(reload_map, ROOT), code2))
        print("OK")
        return 0
    if code2 != 0:
        problems.append("reload phase exit code %s, expected 0" % code2)
    if any(line.startswith("error:") for line in out2.splitlines()):
        problems.append("reload phase printed an error diagnostic")
    phase1_text = read_text(phase1_trace)
    phase2_text = read_text(phase2_trace)
    combined_text = phase1_text + phase2_text
    combined = parse_trace(combined_text)
    combined_sim_hash = simulation_hash(combined)
    combined_action_hash = action_hash(combined_text)
    if combined_sim_hash != main["sim_hash"]:
        problems.append("reload simulation hash %s != uninterrupted %s" % (combined_sim_hash, main["sim_hash"]))
    if combined_action_hash != main["action_hash"]:
        problems.append("reload action hash %s != uninterrupted %s" % (combined_action_hash, main["action_hash"]))
    engine2 = engine_action_hash(out2)
    if main["engine_hash"] is not None:
        if engine2 is None:
            problems.append("reload phase did not report an engine action hash")
        elif engine2["hash"] != main["engine_hash"]["hash"]:
            problems.append("reload engine action hash %s != uninterrupted %s" %
                            (engine2["hash"], main["engine_hash"]["hash"]))
    elif engine2 is not None:
        problems.append("reload phase unexpectedly reported an engine action hash for a legacy map")
    if expect:
        if expect.get("traceEmpty") and combined_text.strip():
            problems.append("reload combined trace is not empty")
        check_trace_expectations(expect, combined, out1 + out2, problems)
        check_result_expectations(expect, combined, problems)

    # 4. Legacy observation across save/reload.
    if need_observe:
        if args.record_baseline:
            lines = read_observation(main["observe_path"])
            digest = observation_sha256(lines)
            record = {
                "schema": "ms2-legacy-baseline",
                "schemaVersion": 1,
                "sourceCommit": "dfd6a581bd88977c9b1f0fae2af8ff9bdb5bb8b9",
                "map": safe_rel(map_path, ROOT),
                "runTicks": ticks,
                "observation": "VANILLARA_LEGACY_OBSERVE: one line per LogicClass::AI tick",
                "observationSha256": digest,
                "transitions": observation_transitions(lines),
            }
            with open(args.record_baseline, "w", encoding="utf-8", newline="\n") as handle:
                json.dump(record, handle, indent=2)
                handle.write("\n")
            print("recorded legacy baseline: %s (%d ticks, sha256=%s)" %
                  (args.record_baseline, ticks, digest))
        elif baseline is not None:
            if main["trace_text"].strip():
                problems.append("legacy baseline wrote %d MS2 trace line(s)" % len(main["trace_text"].splitlines()))
            if main["code"] is not None and main["code"] != 0:
                problems.append("legacy baseline exited %s" % main["code"])
            if any(DIAG_RE.search(line) for line in main["output"].splitlines()):
                problems.append("legacy baseline printed an MS2 diagnostic")
            compare_observation(read_observation(main["observe_path"]), baseline, "uninterrupted", problems)
            combined_obs = read_observation(phase1_observe) + read_observation(phase2_observe)
            compare_observation(combined_obs, baseline, "save/reload", problems)

    if problems:
        report_problems(problems, out1 + out2)
        return 1
    print("map=%s ticks=%d saveAt=%d exit=%s simHash=%s actionHash=%s reloadSimHash=%s reloadActionHash=%s" %
          (safe_rel(map_path, ROOT), ticks, save_at, main["code"], main["sim_hash"][:16],
           main["action_hash"], combined_sim_hash[:16], combined_action_hash))
    if main["engine_hash"] is not None:
        print("engineActionHash=%s reloadEngineActionHash=%s" %
              (main["engine_hash"]["hash"], engine2["hash"] if engine2 else "none"))
    print("OK")
    return 0


def free_udp_port():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]
    finally:
        sock.close()


def peer_spawn(name, side, color, port, host, other_name, other_side, other_color, other_port, map_name, seed):
    return ("[Settings]\r\n"
            "IsSinglePlayer=No\r\n"
            "Scenario=%s\r\n"
            "Name=%s\r\n"
            "Side=%d\r\n"
            "Color=%d\r\n"
            "Port=%d\r\n"
            "Host=%s\r\n"
            "Seed=%d\r\n"
            "GameSpeed=0\r\n"
            "Credits=10000\r\n"
            "[Other1]\r\n"
            "Name=%s\r\n"
            "Side=%d\r\n"
            "Color=%d\r\n"
            "Ip=127.0.0.1\r\n"
            "Port=%d\r\n" % (map_name, name, side, color, port, "Yes" if host else "No", seed,
                             other_name, other_side, other_color, other_port))


def run_peers(exe, data, map_path, ticks, timeout, expect, args, temp_dir):
    problems = []
    map_name = "ms2peer.mpr"
    peer2_map = os.path.abspath(args.peer2_map) if args.peer2_map else map_path
    port_a = free_udp_port()
    port_b = free_udp_port()
    while port_b == port_a:
        port_b = free_udp_port()
    peer_dirs = [os.path.join(temp_dir, "peer1"), os.path.join(temp_dir, "peer2")]
    spawns = [
        peer_spawn("Alpha", 0, 0, port_a, True, "Beta", 1, 1, port_b, map_name, args.seed),
        peer_spawn("Beta", 1, 1, port_b, False, "Alpha", 0, 0, port_a, map_name, args.seed),
    ]
    maps = [map_path, peer2_map]
    traces = [os.path.join(temp_dir, "peer1.log"), os.path.join(temp_dir, "peer2.log")]
    results = [None, None]

    def worker(index):
        results[index] = run_game(exe, data, maps[index], ticks, traces[index], timeout, None,
                                  include_trace=True, seed=args.seed, work_dir=peer_dirs[index],
                                  map_name=map_name, spawn_text=spawns[index])

    threads = [threading.Thread(target=worker, args=(i,)) for i in range(2)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join(timeout + 10)

    outputs = []
    for index in range(2):
        result = results[index]
        if result is None:
            problems.append("peer %d did not finish" % (index + 1))
            outputs.append("")
            continue
        code, output, error = result
        outputs.append(output)
        if error is not None:
            problems.append("peer %d: %s" % (index + 1, error))
        if code != 0 and not args.peer2_map:
            problems.append("peer %d exit code %s, expected 0" % (index + 1, code))

    if args.peer2_map:
        # Mismatched maps: both peers must reject before start with a digest diagnostic.
        for index in range(2):
            code, output, error = results[index] if results[index] is not None else (None, "", "no result")
            if code != 1:
                problems.append("mismatch peer %d exit code %s, expected 1" % (index + 1, code))
            if "error: map digest mismatch" not in output:
                problems.append("mismatch peer %d did not print a map digest mismatch diagnostic" % (index + 1))
            if "local=" not in output:
                problems.append("mismatch peer %d diagnostic lacks the local digest" % (index + 1))
            if engine_action_hash(output) is not None:
                problems.append("mismatch peer %d ran a scripted action hash" % (index + 1))
            trace_text = read_text(traces[index])
            if any(line.startswith("tick=") for line in trace_text.splitlines()):
                problems.append("mismatch peer %d simulated ticks before rejection" % (index + 1))
        if problems:
            report_problems(problems, "\n".join(outputs))
            return 1
        print("map=%s peers=2 mismatch=rejected exits=1,1 diagnostic=map-digest-mismatch" %
              safe_rel(map_path, ROOT))
        print("OK")
        return 0

    texts = [read_text(traces[0]), read_text(traces[1])]
    traces_parsed = [parse_trace(texts[0]), parse_trace(texts[1])]
    hashes = [engine_action_hash(outputs[0]), engine_action_hash(outputs[1])]
    raw_hashes = [action_hash(texts[0]), action_hash(texts[1])]
    sim_hashes = [simulation_hash(traces_parsed[0]), simulation_hash(traces_parsed[1])]
    for index in range(2):
        if hashes[index] is None:
            problems.append("peer %d did not report an engine action hash" % (index + 1))
        elif hashes[index]["hash"] != raw_hashes[index]:
            problems.append("peer %d engine action hash %s != Python raw action hash %s" %
                            (index + 1, hashes[index]["hash"], raw_hashes[index]))
        if not texts[index].strip():
            problems.append("peer %d wrote an empty trace" % (index + 1))
    if hashes[0] is not None and hashes[1] is not None and hashes[0]["hash"] != hashes[1]["hash"]:
        problems.append("peer action hashes differ: %s != %s" % (hashes[0]["hash"], hashes[1]["hash"]))
    if raw_hashes[0] != raw_hashes[1]:
        problems.append("peer raw action hashes differ: %s != %s" % (raw_hashes[0], raw_hashes[1]))
    if sim_hashes[0] != sim_hashes[1]:
        problems.append("peer simulation hashes differ: %s != %s" % (sim_hashes[0], sim_hashes[1]))
    if texts[0] != texts[1]:
        problems.append("peer traces differ")
    if expect:
        check_trace_expectations(expect, traces_parsed[0], outputs[0], problems)
        check_result_expectations(expect, traces_parsed[0], problems)
    if problems:
        report_problems(problems, "\n".join(outputs))
        return 1
    print("map=%s peers=2 ticks=%d exits=%s,%s actionHash=%s peerActionHash=%s simHash=%s" %
          (safe_rel(map_path, ROOT), ticks, results[0][0], results[1][0],
           hashes[0]["hash"] if hashes[0] else "none", hashes[1]["hash"] if hashes[1] else "none",
           sim_hashes[0][:16]))
    print("OK")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description="Run a real scripted MS2 map session")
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
    parser.add_argument("--seed", type=int, default=DEFAULT_SEED,
                        help="deterministic scenario random seed written to spawn.ini (default: 1)")
    parser.add_argument("--save-at", type=int, default=None,
                        help="tick boundary for a real MS2 save (use with --reload to compare)")
    parser.add_argument("--reload", action="store_true",
                        help="with --save-at: also run uninterrupted and reload, require equal action hashes")
    parser.add_argument("--peers", type=int, default=1, choices=[1, 2],
                        help="2 runs two real -LOCALHOST peers and compares action hashes")
    parser.add_argument("--peer2-map", default=None,
                        help="with --peers 2: map copy for peer 2; must be rejected before start")
    parser.add_argument("--reload-map", default=None,
                        help="with --save-at/--reload: reload the save with this map; must be rejected on digest")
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
    if args.peer2_map and not os.path.isfile(args.peer2_map):
        print("error: peer 2 map not found: %s" % args.peer2_map)
        return 2
    if args.reload_map and not os.path.isfile(args.reload_map):
        print("error: reload map not found: %s" % args.reload_map)
        return 2
    data = os.path.abspath(args.data) if args.data else default_data_dir(exe)
    if not os.path.isdir(data):
        print("error: game data directory not found: %s" % data)
        return 2
    if args.reload and args.save_at is None:
        print("error: --reload needs --save-at <tick>")
        return 2
    if args.peers == 2 and args.reload:
        print("error: --peers 2 cannot be combined with --reload")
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
        if args.peers == 2:
            return run_peers(exe, data, map_path, ticks, args.timeout, expect, args, temp_dir)
        if args.reload:
            return run_save_reload(exe, data, map_path, ticks, args.timeout, expect, baseline, args, temp_dir)

        external_trace = args.trace is not None
        trace_path = os.path.abspath(args.trace) if external_trace else os.path.join(temp_dir, "trace.log")
        if os.path.exists(trace_path):
            os.remove(trace_path)
        need_observe = baseline is not None or args.record_baseline is not None
        observe_path = os.path.join(temp_dir, "legacy_observe.log") if need_observe else None
        extra_args = []
        if args.save_at is not None:
            extra_args = ["--MS2-SAVE=%s" % os.path.join(temp_dir, "ms2save.sav"),
                          "--MS2-SAVE-AT=%d" % args.save_at]
        code, output, error = run_game(exe, data, map_path, ticks, trace_path, args.timeout, observe_path,
                                       include_trace=args.record_baseline is None, seed=args.seed,
                                       extra_args=extra_args)
        problems = []
        if error is not None:
            problems.append(error)
        trace_text = read_text(trace_path)
        trace = parse_trace(trace_text)
        if expect:
            expected_exit = expect.get("exit", 0)
            if code != expected_exit:
                problems.append("exit code %s, expected %d" % (code, expected_exit))
            if expect.get("traceEmpty"):
                if trace_text.strip():
                    problems.append("trace is not empty (%d line(s))" % len(trace_text.splitlines()))
            check_trace_expectations(expect, trace, output, problems)
            check_result_expectations(expect, trace, problems)
            sim_hash = simulation_hash(trace)
            free_map = expect.get("presentationFreeMap")
            if free_map:
                alt_path = os.path.join(os.path.dirname(map_path), free_map)
                if not os.path.isfile(alt_path):
                    problems.append("presentation-free map not found: %s" % alt_path)
                else:
                    alt_trace_path = os.path.join(temp_dir, "nopres_trace.log")
                    alt_code, alt_output, alt_error = run_game(exe, data, alt_path, ticks, alt_trace_path,
                                                                args.timeout, None, seed=args.seed)
                    if alt_error is not None:
                        problems.append("presentation-free run: %s" % alt_error)
                    elif alt_code != 0:
                        problems.append("presentation-free run exited %s" % alt_code)
                    else:
                        alt_text = read_text(alt_trace_path)
                        alt_trace = parse_trace(alt_text)
                        alt_hash = simulation_hash(alt_trace)
                        if alt_hash != sim_hash:
                            problems.append("simulation hash %s differs from presentation-free run %s" %
                                            (sim_hash, alt_hash))
                        if action_hash(alt_text) != action_hash(trace_text):
                            problems.append("action hash differs from presentation-free run")
                        if not trace["presentations"]:
                            problems.append("presentation queue is empty in the main run")
        else:
            sim_hash = simulation_hash(trace)

        raw_action_hash = action_hash(trace_text)
        engine_hash = engine_action_hash(output)
        if engine_hash is not None and engine_hash["hash"] != raw_action_hash:
            problems.append("engine action hash %s != Python raw action hash %s" %
                            (engine_hash["hash"], raw_action_hash))

        observation_lines = []
        if need_observe:
            observation_lines = read_observation(observe_path)
            if trace_text.strip():
                problems.append("legacy baseline wrote %d MS2 trace line(s)" % len(trace_text.splitlines()))
            if code is not None and code != 0:
                problems.append("legacy baseline exited %s" % code)
            if any(DIAG_RE.search(line) for line in output.splitlines()):
                problems.append("legacy baseline printed an MS2 diagnostic")
            if args.record_baseline:
                digest = observation_sha256(observation_lines)
                record = {
                    "schema": "ms2-legacy-baseline",
                    "schemaVersion": 1,
                    "sourceCommit": "dfd6a581bd88977c9b1f0fae2af8ff9bdb5bb8b9",
                    "map": safe_rel(map_path, ROOT),
                    "runTicks": ticks,
                    "observation": "VANILLARA_LEGACY_OBSERVE: one line per LogicClass::AI tick",
                    "observationSha256": digest,
                    "transitions": observation_transitions(observation_lines),
                }
                with open(args.record_baseline, "w", encoding="utf-8", newline="\n") as handle:
                    json.dump(record, handle, indent=2)
                    handle.write("\n")
                print("recorded legacy baseline: %s (%d ticks, sha256=%s)" %
                      (args.record_baseline, ticks, digest))
            elif baseline is not None:
                compare_observation(observation_lines, baseline, "legacy baseline", problems)

        report_problems(problems, output)
        if args.verbose or not problems:
            print("map=%s ticks=%d exit=%s fires=%d actions=%d skips=%d orders=%d commands=%d simHash=%s "
                  "actionHash=%s trace=%s" %
                  (safe_rel(map_path, ROOT), ticks, code,
                   len(trace["fires"]), len(trace["actions"]), len(trace["skips"]),
                   len(trace["orders"]), len(trace["commands"]), sim_hash[:16], raw_action_hash,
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
            return 1
        if expect.get("exit", 0) == 0 and code != 0:
            return 1
        print("OK")
        return 0
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
