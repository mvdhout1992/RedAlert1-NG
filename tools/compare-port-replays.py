#!/usr/bin/env python3
"""Compare the per-frame simulation CRCs of two VanillaRA builds.

Each build is started in its own fresh temporary directory, which is a copy of
a user-supplied test data directory (for example E:/ra-test-input-guide with a
map such as gputest.mpr and a fixed-seed, offline spawn.ini). Both games are
launched with exactly the same switches, including all switches required by
AGENTS.md, and are stopped after a limited number of seconds. The RECORD.BIN
replay of each game is read directly, also when the game was stopped before it
could finish the zip archive, and only the frame numbers and simulation CRCs
are compared. Header fields, scenario/spawn metadata and the other replay
fields are skipped.

Exit status: 0 when at least one common frame exists and all common frame CRCs
are equal; 1 on a CRC mismatch, an assertion, a launch failure, or no frames.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib

MAX_SECONDS = 30.0
LOCAL_SIGNATURE = 0x04034B50
CENTRAL_SIGNATURE = 0x02014B50
END_SIGNATURE = 0x06054B50
REPLAY_ENTRY = "replay.bin"
RECORD_NAME = "RECORD.BIN"
MIN_FRAMES = 64


class ToolError(Exception):
    pass


def read_ini_sections(path):
    """Minimal INI reader that keeps section names and entries as strings."""
    sections = {}
    current = None
    with open(path, "r", encoding="utf-8-sig", errors="replace") as handle:
        for raw in handle:
            line = raw.strip()
            if not line or line.startswith(";") or line.startswith("#"):
                continue
            if line.startswith("[") and line.endswith("]"):
                current = line[1:-1].strip().lower()
                sections.setdefault(current, {})
                continue
            if current is not None and "=" in line:
                key, value = line.split("=", 1)
                sections[current][key.strip().lower()] = value.strip()
    return sections


def validate_test_input(data_dir):
    data_dir = os.path.abspath(data_dir)
    if not os.path.isdir(data_dir):
        raise ToolError("test data directory does not exist: %s" % data_dir)
    spawn_path = os.path.join(data_dir, "spawn.ini")
    if not os.path.isfile(spawn_path):
        raise ToolError("spawn.ini is missing from %s" % data_dir)
    sections = read_ini_sections(spawn_path)
    settings = sections.get("settings")
    if settings is None:
        raise ToolError("spawn.ini has no [Settings] section")
    scenario = settings.get("scenario", "")
    if not scenario:
        raise ToolError("spawn.ini has no Settings/Scenario entry")
    if not os.path.isfile(os.path.join(data_dir, scenario)):
        raise ToolError("map named by spawn.ini is missing: %s" % scenario)
    for name in sections:
        if name.startswith("other"):
            raise ToolError("spawn.ini has a [%s] section; only an offline one-player skirmish is allowed" % name)
    player_count = settings.get("playercount")
    if player_count is not None:
        try:
            count = int(player_count)
        except ValueError:
            raise ToolError("spawn.ini has an invalid PlayerCount: %r" % player_count)
        if count != 1:
            raise ToolError("spawn.ini has PlayerCount=%d; only 1 offline player is allowed" % count)
    seed = settings.get("seed")
    if seed is None:
        raise ToolError("spawn.ini has no Settings/Seed; a fixed seed is required")
    try:
        seed_value = int(seed, 0)
    except ValueError:
        raise ToolError("spawn.ini has an invalid Seed: %r" % seed)
    if seed_value == 0:
        raise ToolError("spawn.ini has Seed=0; a non-zero fixed seed is required")
    if settings.get("issingleplayer", "false").lower() in ("yes", "true", "1"):
        raise ToolError("spawn.ini must describe a skirmish, not a single-player mission")
    return scenario


def extract_replay_bin(data):
    """Return (payload, is_finalized) for replay.bin in an ordinary or streaming zip."""
    pos = 0
    size = len(data)
    while pos + 30 <= size:
        (signature,) = struct.unpack_from("<I", data, pos)
        if signature in (CENTRAL_SIGNATURE, END_SIGNATURE):
            break
        if signature != LOCAL_SIGNATURE:
            raise ToolError("RECORD.BIN has a damaged zip local header at offset %d" % pos)
        (version, flags, method, mtime, mdate, crc, csize, usize, nlen, elen) = struct.unpack_from(
            "<HHHHHIIIHH", data, pos + 4
        )
        name_start = pos + 30
        data_start = name_start + nlen + elen
        if data_start > size:
            raise ToolError("RECORD.BIN has a truncated zip header at offset %d" % pos)
        name = data[name_start:name_start + nlen].decode("latin1", errors="replace")
        if name.lower() == REPLAY_ENTRY:
            if method == 0 and crc == 0 and csize == 0 and usize == 0:
                # Last streaming entry of a replay that was not finalized.
                next_signature = None
                if data_start + 4 <= size:
                    (next_signature,) = struct.unpack_from("<I", data, data_start)
                if next_signature in (LOCAL_SIGNATURE, CENTRAL_SIGNATURE, END_SIGNATURE):
                    return b"", False
                return data[data_start:], False
            if data_start + csize > size:
                return data[data_start:], False
            packed = data[data_start:data_start + csize]
            if method == 0:
                return packed, True
            if method == 8:
                try:
                    return zlib.decompress(packed, -15), True
                except zlib.error as exc:
                    raise ToolError("could not decompress replay.bin: %s" % exc)
            raise ToolError("unsupported zip method %d for replay.bin" % method)
        if csize == 0:
            # An empty streaming entry that is not replay.bin cannot be read further.
            return b"", False
        pos = data_start + csize
    raise ToolError("RECORD.BIN has no replay.bin entry")


def parse_replay_frames(data):
    """Return (frames, is_finalized, event_size). Frames are (frame_number, crc)."""
    payload, finalized = extract_replay_bin(data)
    if len(payload) < 16:
        raise ToolError("replay.bin is missing or too short")
    if payload[:4] != b"RARP":
        raise ToolError("replay.bin has no RARP header")
    version, event_size, player_size = struct.unpack_from("<III", payload, 4)
    if event_size < 1 or event_size > 4096:
        raise ToolError("replay.bin has an invalid EventSize: %d" % event_size)
    if version != 4:
        raise ToolError("unsupported replay version %d (expected 4)" % version)

    size = len(payload)
    best_frames = []
    best_end = -1
    # The scenario state between the header and the frames is not parsed. A
    # recorded game must start with frame 0 and have enough consecutive frames
    # to rule out a false match in the header.
    for start in range(16, size - 15):
        frame, crc, tactical, event_count = struct.unpack_from("<iIii", payload, start)
        if frame != 0 or event_count < 0 or event_count > 10000000:
            continue
        pos = start + 16 + event_count * event_size
        if pos > size:
            continue
        frames = [(frame, crc)]
        expected = 1
        while pos + 16 <= size:
            ff, cc, tt, ee = struct.unpack_from("<iIii", payload, pos)
            if ff != expected or ee < 0 or ee > 10000000:
                break
            next_pos = pos + 16 + ee * event_size
            if next_pos > size:
                break
            frames.append((ff, cc))
            pos = next_pos
            expected += 1
        if len(frames) > len(best_frames) or (len(frames) == len(best_frames) and pos > best_end):
            best_frames = frames
            best_end = pos
    if len(best_frames) < MIN_FRAMES:
        if not best_frames:
            raise ToolError("replay.bin contains no recorded frames starting at frame 0")
        raise ToolError("replay.bin contains only %d consecutive frame(s) starting at frame 0; at least %d are required"
                        % (len(best_frames), MIN_FRAMES))
    return best_frames, finalized, event_size


def find_assertion_file(run_dir):
    try:
        for name in os.listdir(run_dir):
            if name.lower() == "assert.txt":
                path = os.path.join(run_dir, name)
                if os.path.getsize(path) > 0:
                    return path
    except OSError:
        pass
    return None


def read_log_tail(path, limit=4000):
    try:
        with open(path, "rb") as handle:
            data = handle.read()
        if len(data) > limit:
            data = data[-limit:]
        return data.decode("utf-8", errors="replace")
    except OSError:
        return ""


def run_build(label, exe_path, data_dir, seconds, keep):
    exe_path = os.path.abspath(exe_path)
    if not os.path.isfile(exe_path):
        raise ToolError("%s executable not found: %s" % (label, exe_path))
    run_dir = tempfile.mkdtemp(prefix="ra-replay-%s-" % label.lower())
    logs = {}
    try:
        shutil.copytree(data_dir, run_dir, dirs_exist_ok=True)
        # A RECORD.BIN in the user's data directory is user data. Only a copy
        # lands in run_dir; remove that copy so the game cannot leave a stale
        # recording behind.
        for name in os.listdir(run_dir):
            if name.lower() == RECORD_NAME.lower():
                stale = os.path.join(run_dir, name)
                if os.path.isfile(stale) or os.path.islink(stale):
                    os.chmod(stale, 0o666)
                    os.remove(stale)
        # Run a copy of the executable from the temporary directory and point
        # its data and user paths at that directory, so the game cannot read
        # or write anything in the original build, data or user directories.
        local_exe = os.path.join(run_dir, os.path.basename(exe_path))
        try:
            shutil.copy2(exe_path, local_exe)
        except OSError as exc:
            raise ToolError("could not copy %s executable into the temporary directory: %s" % (label, exc))
        ini_path = os.path.join(run_dir, "REDALERT.INI")
        try:
            with open(ini_path, "r", encoding="utf-8-sig", errors="replace") as handle:
                lines = handle.readlines()
        except OSError:
            lines = []
        kept_lines = []
        skip_section = False
        for raw in lines:
            stripped = raw.strip()
            if stripped.startswith("[") and stripped.endswith("]"):
                skip_section = stripped[1:-1].strip().lower() == "paths"
            if not skip_section:
                kept_lines.append(raw)
        if kept_lines and not kept_lines[-1].endswith(("\n", "\r")):
            kept_lines.append("\n")
        kept_lines.append("[Paths]\n")
        kept_lines.append("DataPath=%s\n" % run_dir)
        kept_lines.append("UserPath=%s\n" % run_dir)
        with open(ini_path, "w", encoding="utf-8") as handle:
            handle.writelines(kept_lines)

        stdout_path = os.path.join(run_dir, "stdout.log")
        stderr_path = os.path.join(run_dir, "stderr.log")
        command = [
            local_exe,
            "-MINIMIZED",
            "-NOAUDIO",
            "-NOINTRO",
            "-LOCALHOST",
            "-SPAWN",
            "-XX",
        ]
        timed_out = False
        with open(stdout_path, "wb") as out_handle, open(stderr_path, "wb") as err_handle:
            try:
                proc = subprocess.Popen(command, cwd=run_dir, stdout=out_handle, stderr=err_handle)
            except OSError as exc:
                raise ToolError("could not start %s: %s" % (label, exc))
            deadline = time.monotonic() + seconds
            while proc.poll() is None and time.monotonic() < deadline:
                time.sleep(0.2)
            if proc.poll() is None:
                timed_out = True
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
            returncode = proc.returncode
        time.sleep(0.2)

        assert_path = find_assertion_file(run_dir)
        if assert_path is not None:
            content = read_log_tail(assert_path, 2000).strip()
            raise ToolError("%s failed an assertion:\n%s" % (label, content))
        if not timed_out and returncode != 0:
            detail = (read_log_tail(stderr_path) + read_log_tail(stdout_path)).strip()
            raise ToolError("%s exited with code %d before the time limit:\n%s" % (label, returncode, detail))
        record_path = os.path.join(run_dir, RECORD_NAME)
        if not os.path.isfile(record_path):
            files = sorted(os.listdir(run_dir))
            detail = read_log_tail(stderr_path).strip()
            raise ToolError("%s did not write %s (temp dir: %s; files: %s; stderr: %s)"
                            % (label, RECORD_NAME, run_dir, ", ".join(files), detail or "<empty>"))
        with open(record_path, "rb") as handle:
            replay_data = handle.read()
        frames, finalized, event_size = parse_replay_frames(replay_data)
        if not frames:
            raise ToolError("%s recorded no frames" % label)
        logs = {
            "run_dir": run_dir,
            "frames": frames,
            "finalized": finalized,
            "event_size": event_size,
            "timed_out": timed_out,
            "returncode": returncode,
        }
        return logs
    finally:
        if not keep:
            shutil.rmtree(run_dir, ignore_errors=True)


def compare_runs(first, second):
    a_frames = first["frames"]
    b_frames = second["frames"]
    a_map = {frame: crc for frame, crc in a_frames}
    b_map = {frame: crc for frame, crc in b_frames}
    common_numbers = sorted(set(a_map) & set(b_map))
    if not common_numbers:
        raise ToolError("the two replays have no frame number in common (first %d frames, second %d frames)"
                        % (len(a_frames), len(b_frames)))
    mismatches = []
    for number in common_numbers:
        if a_map[number] != b_map[number]:
            mismatches.append((number, a_map[number], b_map[number]))
            if len(mismatches) >= 10:
                break
    return common_numbers, mismatches


def summarize(label, info):
    frames = info["frames"]
    print("%s: %d frames, first frame %d, last frame %d, %s replay, EventSize %d%s" % (
        label,
        len(frames),
        frames[0][0],
        frames[-1][0],
        "finished" if info["finalized"] else "unfinalized",
        info["event_size"],
        " (stopped at time limit)" if info["timed_out"] else "",
    ))


def main(argv=None):
    parser = argparse.ArgumentParser(description="Compare per-frame simulation CRCs of two VanillaRA builds in an isolated offline skirmish.")
    parser.add_argument("build_a", help="path to the first vanillara.exe")
    parser.add_argument("build_b", help="path to the second vanillara.exe")
    parser.add_argument("--data-dir", required=True, help="test data directory with map and fixed-seed spawn.ini (example: E:/ra-test-input-guide)")
    parser.add_argument("--seconds", type=float, default=MAX_SECONDS, help="seconds to run each game (maximum %g, default %g)" % (MAX_SECONDS, MAX_SECONDS))
    parser.add_argument("--keep", action="store_true", help="keep the temporary game directories")
    args = parser.parse_args(argv)
    if args.seconds <= 0:
        raise ToolError("--seconds must be greater than 0")
    seconds = min(args.seconds, MAX_SECONDS)
    data_dir = os.path.abspath(args.data_dir)
    validate_test_input(data_dir)
    if not args.keep:
        # Reported only when directories are kept.
        pass
    a = None
    b = None
    try:
        a_dir = None
        # Run each build in its own fresh temporary copy.
        a = run_build("A", args.build_a, data_dir, seconds, args.keep)
        a_dir = a["run_dir"]
        print("Build A temp dir: %s" % a_dir)
        summarize("Build A", a)
        b = run_build("B", args.build_b, data_dir, seconds, args.keep)
        print("Build B temp dir: %s" % b["run_dir"])
        summarize("Build B", b)
        common, mismatches = compare_runs(a, b)
        if mismatches:
            print("FAIL: %d CRC mismatch(es) in %d common frames; first:" % (len(mismatches), len(common)))
            for number, crc_a, crc_b in mismatches:
                print("  frame %d: A=0x%08X B=0x%08X" % (number, crc_a, crc_b))
            return 1
        print("PASS: %d common frames have identical simulation CRCs" % len(common))
        return 0
    finally:
        if args.keep:
            for info in (a, b):
                if info is not None:
                    print("Kept temp dir: %s" % info["run_dir"])


if __name__ == "__main__":
    try:
        sys.exit(main())
    except ToolError as exc:
        print("ERROR: %s" % exc, file=sys.stderr)
        sys.exit(1)
