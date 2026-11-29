#!/usr/bin/env python3
"""Capture real mGBA video/stereo PCM through controller-only private ROM tests.

Requires host cc, nm, llvm-objcopy, Pillow and matching libmGBA 0.10.5 headers.
The optional cow check also requires NumPy, SciPy, the private RD manifest and
the adjacent rd_cow_placements.h private build input.
Set MGBA_INCLUDE_DIR / MGBA_LIBRARY_DIR, then run, for example:
  python3 tools/run_mgba_private_checks.py --rom build/integrated/NoTracin_Original_SH2_Maps.gba \
    --elf build/integrated/notracin.elf --out Evidence/ContinuationAudio/integrated \
    --rd-manifest PrivateBuildData/racedrivin_manifest.json

The ELF and ROM must have identical payloads after the 192-byte GBA header.
All input uses mCore.setKeys. Telemetry is read-only. No user save, guest write,
emulator-state injection, or ctypes ABI offset is used. Outputs contain private
game captures and must remain private. This is a short emulator smoke check,
not a full course playthrough, human listening test, or hardware FPS measurement.
"""
from __future__ import annotations

import argparse
import array
import bisect
import hashlib
import json
import math
import os
from pathlib import Path
import re
import selectors
import shlex
import subprocess
import sys
import tempfile
import time
import wave

from PIL import Image

A, B, SELECT, START, RIGHT, LEFT, UP, DOWN, L = 1, 2, 4, 8, 16, 32, 64, 128, 512
ROOT = Path(__file__).resolve().parents[1]
RD_IDLE_TICKS = (80, 260)
RD_IDLE_PREFLIGHT_VIDEO_FRAMES = 600
RD_COW_RADIUS = 105
RD_COW_HEIGHT_TOLERANCE = 56
RD_COW_STAGE_RADIUS = 235
RD_COW_CAPTURE_RADIUS = RD_COW_RADIUS + 24
RD_COW_PREFIX_VIDEO_FRAMES = 3600
RD_COW_FINAL_VIDEO_FRAMES = 120


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_json(path: Path, value) -> None:
    path.write_text(json.dumps(value, indent=2) + "\n")


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def signed(value: int) -> int:
    return value - (1 << 32) if value & (1 << 31) else value


def race_telemetry(words: list[int]) -> dict:
    return {name: signed(words[offset // 4]) for name, offset in {
        "mode": 0, "track": 4, "progress": 12, "laps_completed": 24,
        "total_steps": 32, "time_left": 72, "position": 80, "state": 84,
    }.items()}


def read_symbols(path: Path) -> tuple[dict, dict]:
    addresses, sizes = {}, {}
    for line in subprocess.check_output(["nm", "-S", "--defined-only", str(path)], text=True).splitlines():
        fields = line.split()
        if len(fields) == 4:
            address, size, _, name = fields
            addresses[name], sizes[name] = int(address, 16), int(size, 16)
    for name, size in {"g_car": 224, "g_race": 116, "g_tracks": 11 * 68, "g_frames": 4}.items():
        require(sizes.get(name) == size, f"Unexpected {name} layout: {sizes.get(name)} != {size}")
    require(sizes.get("g_opt", 0) >= 16, "Missing g_opt options")
    return addresses, sizes


def pcm_stats(path: Path) -> dict:
    with wave.open(str(path), "rb") as wav:
        require(wav.getnchannels() == 2 and wav.getsampwidth() == 2, "Require stereo signed-16 PCM")
        frames, rate = wav.getnframes(), wav.getframerate()
        data = array.array("h", wav.readframes(frames))
    if sys.byteorder != "little":
        data.byteswap()
    require(frames > 0, "Empty PCM capture")
    channels = [data[::2], data[1::2]]
    rows = []
    for samples in channels:
        mean = sum(samples) / frames
        mean_square = sum(value * value for value in samples) / frames
        rows.append({
            "mean": round(mean, 6), "rms": round(math.sqrt(mean_square), 6),
            "ac_rms": round(math.sqrt(max(0, mean_square - mean * mean)), 6),
            "peak": max(abs(value) for value in samples),
            "nonzero_samples": sum(value != 0 for value in samples),
            "clipped_samples": sum(value in (-32768, 32767) for value in samples),
        })
    difference_square = sum((left - right) ** 2 for left, right in zip(*channels)) / frames
    return {
        "file": path.name, "sha256": sha(path), "sample_rate": rate,
        "frames": frames, "duration_seconds": round(frames / rate, 6),
        "channels": rows, "different_stereo_frames": sum(left != right for left, right in zip(*channels)),
        "stereo_difference_rms": round(math.sqrt(difference_square), 6),
    }


def has_signal(stats: dict, stereo: bool = False) -> None:
    # One PCM LSB distinguishes a varying signal from silence or a DC bias.
    require(all(channel["ac_rms"] > 1 for channel in stats["channels"]), f"No varying PCM: {stats}")
    require(all(channel["clipped_samples"] == 0 for channel in stats["channels"]), f"Clipped PCM: {stats}")
    if stereo:
        require(stats["stereo_difference_rms"] > 1, "Stereo output has identical channels")


def is_silent(stats: dict) -> None:
    require(all(channel["peak"] <= 1 for channel in stats["channels"]), f"Expected settled silence: {stats}")


class Emulator:
    def __init__(self, executable: Path, rom: Path, out: Path, symbols: dict):
        out.mkdir(parents=True, exist_ok=True)
        self.out, self.symbols = out, symbols
        self.commands = (out / "commands.txt").open("w")
        self.responses = (out / "responses.jsonl").open("w")
        self.log = (out / "mgba.stderr.log").open("w")
        self.launch = [str(executable), str(rom), str(out), "48000"]
        (out / "replay-command.txt").write_text(shlex.join(self.launch) + " < " + shlex.quote(str(out / "commands.txt")) + "\n")
        self.proc = subprocess.Popen(self.launch, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=self.log, text=True, bufsize=1)
        self.selector = selectors.DefaultSelector()
        self.selector.register(self.proc.stdout, selectors.EVENT_READ)
        self.ready = self.receive()
        require(self.ready.get("version") == "0.10.5", "This capture suite is validated for mGBA 0.10.5")
        require(self.ready["host_volume"] == 256 and not self.ready["host_mute"], "Host mixer is muted")

    def receive(self) -> dict:
        if not self.selector.select(45):
            self.proc.kill()
            raise TimeoutError("mGBA did not respond within 45 seconds; see its stderr log")
        line = self.proc.stdout.readline()
        if not line:
            raise RuntimeError(f"mGBA capture exited: {self.proc.poll()}; see {self.out / 'mgba.stderr.log'}")
        result = json.loads(line)
        self.responses.write(json.dumps(result) + "\n")
        self.responses.flush()
        return result

    def command(self, text: str) -> dict:
        self.commands.write(text + "\n")
        self.commands.flush()
        self.proc.stdin.write(text + "\n")
        self.proc.stdin.flush()
        return self.receive()

    def read(self, name: str, count: int = 1, bits: int = 32) -> list[int]:
        return self.command(f"read {self.symbols[name]:x} {bits} {count}")["values"]

    def telemetry(self, *, include_raw: bool = False) -> dict:
        race = self.read("g_race", 29)
        car = self.read("g_car", 56)
        track = self.read("g_track")[0]
        preview = (track - self.symbols["g_tracks"]) // 68
        result = {
            "rendered_frames": self.read("g_frames")[0],
            "preview_track": preview if 0 <= preview < 11 else None,
            "sound_option": self.read("g_opt", 16, 8)[12],
            "race": race_telemetry(race),
            "car": {name: signed(car[offset // 4]) for name, offset in {
                "x": 0, "y": 4, "z": 8, "vx": 12, "vy": 16, "vz": 20,
                "heading": 24, "mode": 56, "rpm": 136, "gear": 140, "throttle": 160,
            }.items()},
        }
        for symbol in ("active", "selected", "auto_request"):
            if symbol in self.symbols:
                result["music_" + symbol] = self.read(symbol, bits=8)[0]
        if include_raw:
            result.update(raw_car=car, raw_race=race)
        return result

    def run(self, frames: int, keys: int = 0, tag: str = "-") -> dict:
        result = self.command(f"run {frames} {keys} {tag}")
        require(result["frame_after"] - result["frame_before"] == frames, "Emulator video-frame counter mismatch")
        require(result["errors"] == 0 and result["game_errors"] == 0, f"mGBA reported an error: {result}")
        # The initial emulated VBlank is a partial frame; subsequent sampling
        # may lag the video boundary by an audio scheduling quantum.
        expected = frames * self.ready["sample_rate"] * self.ready["frame_cycles"] / self.ready["frequency"]
        require(abs(result["pcm_frames"] - expected) < 1024, "PCM sample count/rate mismatch")
        if tag != "-":
            ppm, png = self.out / f"{tag}.ppm", self.out / f"{tag}.png"
            with Image.open(ppm) as frame:
                frame.save(png)
            result["pcm"] = pcm_stats(self.out / f"{tag}.wav")
            require(result["pcm"]["frames"] == result["pcm_frames"], "WAV sample count mismatch")
            result["video"] = {"file": png.name, "sha256": sha(png)}
            result["telemetry"] = self.telemetry()
            write_json(self.out / f"{tag}.json", result)
        return result

    def tap(self, key: int) -> dict:
        self.run(20, key)
        return self.run(65)

    def tap_option(self, key: int) -> None:
        # Options polls every VBlank and repeats held D-pad inputs.
        self.run(4, key)
        self.run(81)

    def close(self) -> None:
        if self.proc.poll() is None:
            self.commands.write("quit\n")
            self.commands.flush()
            self.proc.stdin.write("quit\n")
            self.proc.stdin.flush()
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.selector.close()
        self.proc.stdin.close()
        self.proc.stdout.close()
        self.commands.close()
        self.responses.close()
        self.log.close()


def menu_checks(executable: Path, rom: Path, out: Path, sy: dict) -> dict:
    emulator = Emulator(executable, rom, out / "menus", sy)
    captures = {}
    try:
        captures["title"] = emulator.run(180, tag="title-from-reset")
        has_signal(captures["title"]["pcm"])
        emulator.run(120)
        captures["title_finished"] = emulator.run(90, tag="title-cue-finished")
        is_silent(captures["title_finished"]["pcm"])
        emulator.tap(START)
        captures["menu"] = emulator.run(180, tag="mode-menu-stereo")
        has_signal(captures["menu"]["pcm"], stereo=True)
        require(captures["menu"]["telemetry"]["music_auto_request"] == 160, "Unexpected mode-select music cue")

        # Reproduce the stale helper's UP, UP path before using the corrected
        # OPTIONS5 path. In the current eight-entry mode menu, UP2 opens RECORDS6.
        before = emulator.read("g_opt", 16, 8)
        emulator.tap(UP)
        emulator.tap(UP)
        emulator.tap(A)
        emulator.tap(DOWN)
        emulator.tap(LEFT)
        captures["legacy_records"] = emulator.run(30, tag="legacy-up-two-records")
        after = emulator.read("g_opt", 16, 8)
        require(before == after and after[14] == 1, "Legacy path reproduction changed options unexpectedly")
        legacy = {"old_path": "UP UP A DOWN LEFT", "actual_menu": "RECORDS (index 6)",
                  "handling_option_after": after[14], "old_fixture_expected": 0,
                  "old_fixture_would_fail": True, "production_change_needed": False}
        emulator.tap(B)  # mode selection remains 6
        emulator.tap(UP)  # OPTIONS5
        emulator.tap(A)
        emulator.tap(L)  # DRIVE0 -> SYSTEM3; SOUND is row zero
        require(emulator.read("g_opt", 16, 8)[12] == 0, "SOUND did not start ON")
        emulator.tap_option(RIGHT)
        require(emulator.read("g_opt", 16, 8)[12] == 1, "Did not select NO ENGINE")
        emulator.run(120)
        captures["no_engine_menu"] = emulator.run(180, tag="options-no-engine-music")
        has_signal(captures["no_engine_menu"]["pcm"], stereo=True)
        emulator.tap_option(RIGHT)
        require(emulator.read("g_opt", 16, 8)[12] == 2, "Did not select SOUND OFF")
        emulator.run(120)  # discard the emulated analogue-filter tail
        captures["muted"] = emulator.run(180, tag="options-sound-off")
        is_silent(captures["muted"]["pcm"])
        emulator.tap_option(RIGHT)
        require(emulator.read("g_opt", 16, 8)[12] == 0, "Did not restore SOUND ON")
        emulator.run(120)
        captures["unmuted"] = emulator.run(180, tag="options-sound-restored")
        has_signal(captures["unmuted"]["pcm"], stereo=True)
        return {"result": "passed", "emulator": emulator.ready, "legacy_navigation_reproduction": legacy,
                "captures": captures}
    finally:
        emulator.close()


def select_gameplay_course(emulator: Emulator, track: int, sound: int, option_presses: int) -> None:
    emulator.run(180)
    emulator.tap(START)
    for _ in range(3):
        emulator.tap(UP)  # ARCADE0 -> OPTIONS5
    emulator.tap(A)
    emulator.tap(L)  # DRIVE0 -> SYSTEM3
    for change in range(option_presses):
        emulator.tap_option(RIGHT if change < sound else 0)
    require(emulator.read("g_opt", 16, 8)[12] == sound, "SOUND controller selection failed")
    emulator.tap(B)
    for _ in range(3):
        emulator.tap(DOWN)  # OPTIONS5 -> ARCADE0
    emulator.tap(A)
    require(emulator.telemetry()["preview_track"] == 3, "Default course is not Deluxe3")
    if track == 8:
        emulator.tap(L)  # Deluxe group -> Race Drivin' group, first course8
    require(emulator.telemetry()["preview_track"] == track, "Wrong controller-selected course")


def enter_gameplay_course(emulator: Emulator, track: int, sound: int, preview_tag: str) -> tuple[dict, int]:
    # Match the sound-option timelines by visiting the real options menu for both.
    select_gameplay_course(emulator, track, sound, option_presses=1)
    preview = emulator.run(60, tag=preview_tag)
    entered = emulator.tap(A)
    require(emulator.telemetry()["race"]["track"] == track, "Wrong race course")
    return preview, entered["frame_after"]


def require_rd_idle_course(race: dict, frame: int) -> None:
    require(race["track"] == 8, f"Wrong RD idle course {race['track']} at video frame {frame}")
    require(race["state"] == 0, f"Unexpected RD idle race state {race['state']} at video frame {frame}")


def rd_idle_checkpoint(emulator: Emulator, frame: int) -> dict:
    state = emulator.telemetry(include_raw=True)
    require_rd_idle_course(state["race"], frame)
    require(state.get("music_active") == 0, f"RD idle control contaminated by music at video frame {frame}")
    require(state["car"]["throttle"] == 0, f"Unexpected RD idle throttle at video frame {frame}")
    return {"video_frame": frame, "race_tick": state["race"]["total_steps"],
            **{name: state[name] for name in ("car", "race", "raw_car", "raw_race")}}


def find_rd_idle_window(emulator: Emulator, course_entry_frame: int,
                        frame_budget: int = RD_IDLE_PREFLIGHT_VIDEO_FRAMES) -> dict:
    require("active" in emulator.symbols, "Missing RD idle music telemetry")
    timing = {"course_entry_video_frame": course_entry_frame}
    frame, previous_tick = course_entry_frame, None
    endpoint, target = "entry", RD_IDLE_TICKS[0]
    for elapsed in range(frame_budget + 1):
        if elapsed:
            frame = emulator.run(1)["frame_after"]
        race = race_telemetry(emulator.read("g_race", 29))
        require_rd_idle_course(race, frame)
        require(emulator.read("active", bits=8)[0] == 0,
                f"RD idle control contaminated by music at video frame {frame}")
        tick = race["total_steps"]
        require(previous_tick is None or tick >= previous_tick,
                f"RD idle clock moved backward from {previous_tick} to {tick} at video frame {frame}")
        require(tick <= target,
                f"RD idle preflight skipped a stable tick {target}: saw {tick} at video frame {frame}")
        # Require two successive VBlanks at the predetermined tick. This avoids
        # picking the boundaries by comparing state, which is the test result.
        if tick == previous_tick == target:
            timing[endpoint] = rd_idle_checkpoint(emulator, frame)
            if endpoint == "exit":
                return timing
            endpoint, target = "exit", RD_IDLE_TICKS[1]
        previous_tick = tick
    raise AssertionError(f"Timed out waiting for stable RD idle tick {target} after {frame_budget} video frames")


def verify_rd_idle_replay(emulator: Emulator, frame: int, expected: dict, endpoint: str) -> None:
    actual = rd_idle_checkpoint(emulator, frame)
    require(frame == expected["video_frame"],
            f"RD idle replay {endpoint} reached video frame {frame}, expected {expected['video_frame']}")
    require(actual["race_tick"] == expected["race_tick"],
            f"RD idle replay {endpoint} reached tick {actual['race_tick']}, expected {expected['race_tick']}")
    for block in ("car", "race"):
        require(actual[f"raw_{block}"] == expected[f"raw_{block}"],
                f"RD idle replay {endpoint} raw {block} differs from preflight at tick {actual['race_tick']}")


def capture_rd_idle_window(emulator: Emulator, course_entry_frame: int, timing: dict) -> dict:
    require(course_entry_frame == timing["course_entry_video_frame"],
            "RD idle replay course-entry video frame differs from preflight")
    entry, exit = timing["entry"], timing["exit"]
    duration = exit["video_frame"] - entry["video_frame"]
    require(duration >= 180, f"RD idle capture too short: {duration} video frames, require at least 180")
    wait = entry["video_frame"] - course_entry_frame
    frame = emulator.run(wait)["frame_after"]
    verify_rd_idle_replay(emulator, frame, entry, "entry")
    idle = emulator.run(duration, tag="engine-idle")
    require(idle["frame_before"] == frame, "RD idle capture start differs from verified entry")
    verify_rd_idle_replay(emulator, idle["frame_after"], exit, "exit")
    return idle


def require_matched_rd_idle_windows(on: dict, off: dict) -> None:
    for endpoint in ("entry", "exit"):
        for field, label in (("car", "car"), ("race", "race"), ("raw_car", "raw car"), ("raw_race", "raw race")):
            require(on[endpoint][field] == off[endpoint][field], f"RD idle control {endpoint} {label} states differ")


def replay_checks(emulator: Emulator) -> dict:
    emulator.run(20)
    emulator.tap(L | SELECT)
    playing = emulator.run(120, tag="replay-playing")
    emulator.tap(A)
    emulator.run(120)
    paused = emulator.run(90, tag="replay-paused")
    emulator.tap(A)
    resumed = emulator.run(80, tag="replay-resumed")
    emulator.tap(B)
    live = emulator.run(80, tag="replay-exited")

    playback_state = playing["telemetry"]
    for capture in (playing, paused, resumed):
        state = capture["telemetry"]
        require(state["race"] == playback_state["race"] and state["car"] == playback_state["car"],
                "Replay changed live race or car state")
        require(state["music_active"] == 0, "Replay audio contaminated by music")
    require(live["telemetry"]["race"]["total_steps"] > playback_state["race"]["total_steps"],
            "Live physics did not resume on B")
    has_signal(playing["pcm"])
    is_silent(paused["pcm"])
    has_signal(resumed["pcm"])
    return {"playing": playing, "paused": paused, "resumed": resumed, "exited": live}


def gameplay(executable: Path, rom: Path, out: Path, sy: dict, track: int, no_engine: bool) -> dict:
    suffix = "no-engine" if no_engine else "sound-on"
    run_dir = out / f"track-{track}-{suffix}"
    if track == 8:
        preflight = Emulator(executable, rom, run_dir / "idle-preflight", sy)
        try:
            _, course_entry_frame = enter_gameplay_course(preflight, track, int(no_engine), "-")
            idle_timing = find_rd_idle_window(preflight, course_entry_frame)
            write_json(preflight.out / "checkpoints.json", idle_timing)
        finally:
            preflight.close()

    emulator = Emulator(executable, rom, run_dir, sy)
    try:
        preview, course_entry_frame = enter_gameplay_course(emulator, track, int(no_engine), "course-preview")
        if track == 8:
            idle = capture_rd_idle_window(emulator, course_entry_frame, idle_timing)
        else:
            emulator.run(240)  # finish countdown and starting jingle
            idle = emulator.run(180, tag="engine-idle")
        before = emulator.telemetry()
        drive = emulator.run(300, A, tag="accelerating")
        after = drive["telemetry"]
        require(after["race"]["track"] == track and after["race"]["state"] == 0, "Race left expected course/state")
        require(after["rendered_frames"] > before["rendered_frames"] + 10, "Displayed frames stalled")
        require(after["race"]["total_steps"] > before["race"]["total_steps"], "Physics did not advance")
        require((after["car"]["x"], after["car"]["z"]) != (before["car"]["x"], before["car"]["z"]), "Car did not move")
        require(after["car"]["rpm"] > 0, "Engine telemetry did not update")
        if not no_engine:
            has_signal(idle["pcm"])
            has_signal(drive["pcm"])
        if track == 8:
            require(idle["telemetry"]["music_active"] == 0, "RD engine control contaminated by music")
            if no_engine:
                is_silent(idle["pcm"])
        fps = (after["rendered_frames"] - before["rendered_frames"]) * emulator.ready["frequency"] / (300 * emulator.ready["frame_cycles"])
        result = {"result": "passed", "track_id": track, "sound_option": int(no_engine),
                  "preview": preview, "idle": idle, "driving_before": before, "driving_after": after,
                  "driving_capture": drive, "driving_video_frames": 300,
                  "displayed_frames_per_emulated_second": round(fps, 6),
                  "progress_delta": after["race"]["progress"] - before["race"]["progress"]}
        if track == 8:
            result["idle_timing"] = idle_timing
            if not no_engine:
                result["replay"] = replay_checks(emulator)
        return result
    finally:
        emulator.close()


def rd_cow_position(placements: Path) -> tuple[int, int, int]:
    rows = re.findall(r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*\}",
                      placements.read_text())
    selected = [tuple(map(int, row[1:])) for row in rows if int(row[0]) == 0]
    require(len(selected) == 1, "Require one original Speed & Stunt cow placement")
    return selected[0]


def rd_cow_path(manifest: Path) -> tuple[list[tuple[float, float]], list[float]]:
    speed_and_stunt = json.loads(manifest.read_text())["maps"][0]
    require(speed_and_stunt["name"] == "Speed & Stunt", "Unexpected private RD map order")
    main, stunt = speed_and_stunt["source_sections"]
    origin = speed_and_stunt["transform_origin"]
    # Follow the source start's half of the straight to clear native traffic,
    # then use the original centre of the stunt fork for the cow approach.
    points = []
    for sections, first_edge_weight in ((main[3:12], 0.75), (stunt[:6], 0.5)):
        for section in sections:
            points.append(tuple(
                (first_edge_weight * section[axis] + (1 - first_edge_weight) * section[axis + 3]
                 - origin[axis]) / 2 for axis in (0, 2)
            ))
    distances = [0.0]
    for start, end in zip(points, points[1:]):
        distances.append(distances[-1] + math.dist(start, end))
    return points, distances


def rd_cow_target(x: float, z: float, points: list, distances: list) -> tuple[float, float]:
    closest = (math.inf, 0.0)
    for i, ((px, pz), (qx, qz)) in enumerate(zip(points, points[1:])):
        dx, dz = qx - px, qz - pz
        fraction = max(0, min(1, ((x - px) * dx + (z - pz) * dz) / (dx * dx + dz * dz)))
        error = math.hypot(x - px - fraction * dx, z - pz - fraction * dz)
        if error < closest[0]:
            closest = error, distances[i] + fraction * (distances[i + 1] - distances[i])
    ahead = min(distances[-1], closest[1] + 135)
    segment = min(bisect.bisect_right(distances, ahead) - 1, len(points) - 2)
    fraction = (ahead - distances[segment]) / (distances[segment + 1] - distances[segment])
    return tuple(p + fraction * (q - p) for p, q in zip(points[segment], points[segment + 1]))


def rd_cow_observation(emulator: Emulator, position: tuple[int, int, int], reset: int, sound: int) -> tuple[dict, dict]:
    state = emulator.telemetry(include_raw=True)
    car, race = state["car"], state["race"]
    current_reset = emulator.read("rd_reset_serial")[0]
    require(current_reset == reset and car["mode"] != 3, "Car reset or crashed during cow approach")
    require(race["track"] == 8 and race["state"] == 0, "Unexpected cow course or race state")
    require(state.get("music_active") == 0, "Cow recording contaminated by soundtrack")
    require(state["sound_option"] == sound, f"Cow SOUND option is {state['sound_option']}, expected {sound}")
    q8 = [car[axis] for axis in ("x", "y", "z")]
    x, y, z = (axis / 256 - origin for axis, origin in zip(q8, position))
    dx, dy, dz = ((axis >> 8) - origin for axis, origin in zip(q8, position))
    distance, height = math.hypot(x, z), abs(y)
    observation = {"position_q8": q8, "velocity_q8": [car[axis] for axis in ("vx", "vy", "vz")],
                   "heading": car["heading"], "mode": car["mode"], "race_tick": race["total_steps"],
                   "cow_distance": distance, "height_difference": height,
                   "inside_native": dx * dx + dz * dz <= RD_COW_RADIUS ** 2 and abs(dy) <= RD_COW_HEIGHT_TOLERANCE,
                   "inside_q8": distance <= RD_COW_RADIUS and height <= RD_COW_HEIGHT_TOLERANCE,
                   "cow_active": emulator.read("cow_active", bits=8)[0], "reset": current_reset}
    return state, observation


def require_rd_cow_stage(sample: dict) -> None:
    require(not sample["cow_active"], "Cow started before the capture window")
    require(sample["cow_distance"] <= RD_COW_STAGE_RADIUS, "Cow stage is beyond the staging radius")
    require(not (sample["inside_native"] or sample["inside_q8"]), "Cow stage is already inside the trigger")


def rd_cow_stage(emulator: Emulator, path: tuple, position: tuple[int, int, int], reset: int,
                 drive_start: int, heading_before: int, trace: list,
                 frame_budget: int = RD_COW_PREFIX_VIDEO_FRAMES) -> dict:
    frame = drive_start
    while True:
        state, sample = rd_cow_observation(emulator, position, reset, sound=1)
        require(not sample["cow_active"], "Cow started before the capture window")
        if sample["cow_distance"] <= RD_COW_STAGE_RADIUS:
            require_rd_cow_stage(sample)
            return {**sample, "video_frame": frame, "raw_car": state["raw_car"], "raw_race": state["raw_race"]}
        require(frame + 4 <= drive_start + frame_budget,
                f"Could not stage the Speed & Stunt cow approach within {frame_budget} video frames")
        # Both sessions use the same NO ENGINE feedback controller up to the pause.
        x, _, z = (axis / 256 for axis in sample["position_q8"])
        vx, _, vz = (axis / 256 for axis in sample["velocity_q8"])
        heading = sample["heading"]
        tx, tz = rd_cow_target(x, z, *path)
        wanted = round(math.atan2(tx - x, tz - z) * 65536 / math.tau)
        change = (heading - heading_before + 32768) % 65536 - 32768
        steer = (wanted - heading + 32768) % 65536 - 32768 - 2 * change
        speed = math.hypot(vx, vz)
        keys = (A if speed < 4.5 else B if speed > 5 else 0) | (RIGHT if steer > 450 else LEFT if steer < -450 else 0)
        trace.append({**sample, "phase": "prefix", "frame": frame - drive_start, "video_frame": frame, "keys": keys})
        heading_before = heading
        frame = emulator.run(4, keys)["frame_after"]


def rd_cow_pause_options(emulator: Emulator, position: tuple[int, int, int], reset: int, sound: int) -> dict:
    paused = emulator.tap(START)
    before, sample = rd_cow_observation(emulator, position, reset, sound=1)
    require_rd_cow_stage(sample)
    for _ in range(3):
        emulator.tap_option(DOWN)  # RESUME0 -> OPTIONS3
    emulator.tap(A)
    emulator.tap(L)  # DRIVE0 -> SYSTEM3; SOUND is row zero
    emulator.tap_option(RIGHT if sound == 2 else 0)
    emulator.tap(B)  # back to the pause menu, still frozen
    after, after_sample = rd_cow_observation(emulator, position, reset, sound)
    require_rd_cow_stage(after_sample)
    for block in ("car", "race"):
        require(before[f"raw_{block}"] == after[f"raw_{block}"], f"Cow Options changed frozen {block} state")
    return {**sample, "video_frame": paused["frame_after"], "raw_car": before["raw_car"], "raw_race": before["raw_race"]}


def rd_cow_final_approach(emulator: Emulator, position: tuple[int, int, int], reset: int, sound: int,
                          drive_start: int, resume_frame: int, trace: list,
                          frame_budget: int = RD_COW_FINAL_VIDEO_FRAMES) -> tuple[list[dict], dict]:
    clips = []
    frame = resume_frame
    while True:
        _, sample = rd_cow_observation(emulator, position, reset, sound)
        sample.update(frame=frame - drive_start, video_frame=frame)
        # The native trigger uses integer coordinates. Check both it and the Q8 geometry.
        if sample["inside_native"] and sample["inside_q8"]:
            require(clips, "Car crossed the cow trigger before capture began")
            require(sample["cow_active"] == int(sound == 1), "Cow playback state disagrees with SOUND setting")
            return clips, sample
        if not clips:
            require(not sample["cow_active"], "Cow started before the capture window")
        capture = clips or (sample["cow_distance"] <= RD_COW_CAPTURE_RADIUS
                            and sample["height_difference"] < RD_COW_HEIGHT_TOLERANCE)
        frames = 1 if capture else 4
        require(frame + frames <= resume_frame + frame_budget,
                f"Final cow approach did not reach the trigger within {frame_budget} video frames")
        trace.append({**sample, "phase": "final", "keys": A})
        tag = f"cow-approach-{len(clips):03}" if capture else "-"
        result = emulator.run(frames, A, tag=tag)
        if capture:
            clips.append(result)
        frame = result["frame_after"]


def rd_cow_drive(executable: Path, rom: Path, out: Path, sy: dict, path: tuple,
                position: tuple[int, int, int], sound: int) -> dict:
    emulator = Emulator(executable, rom, out / f"cow-sound-{sound}", sy)
    trace = []
    try:
        select_gameplay_course(emulator, 8, 1, option_presses=2)
        emulator.tap(A)
        emulator.run(240)
        drive_start = emulator.run(180)["frame_after"]
        start = emulator.telemetry()
        reset = emulator.read("rd_reset_serial")[0]
        selected = rd_cow_stage(emulator, path, position, reset, drive_start, start["car"]["heading"], trace)
        frozen = rd_cow_pause_options(emulator, position, reset, sound)
        resume = emulator.run(4, B)["frame_after"]
        staging = {"selected": selected, "frozen": frozen, "drive_start_video_frame": drive_start,
                   "resume_video_frame": resume}
        write_json(emulator.out / "staging.json", staging)
        approach_clips, entry = rd_cow_final_approach(emulator, position, reset, sound, drive_start, resume, trace)

        approach = approach_clips[-1]
        playback = emulator.run(120, tag="cow-playback")
        clips = [*approach_clips, playback]
        require(all(before["frame_after"] == after["frame_before"] for before, after in zip(clips, clips[1:])),
                "Cow PCM clips are not contiguous")
        _, finished = rd_cow_observation(emulator, position, reset, sound)
        require(not finished["cow_active"], "Cow sample did not stop")
        require(approach["telemetry"]["music_active"] == playback["telemetry"]["music_active"] == 0,
                "Cow recording contaminated by soundtrack")
        if sound == 1:
            has_signal(playback["pcm"])
        else:
            for clip in approach_clips:
                is_silent(clip["pcm"])
            is_silent(playback["pcm"])
        return {"sound": sound, "start": start, "staging": staging, "entry": entry,
                "approach": approach, "playback": playback,
                "approach_clips": [clip["pcm"]["file"] for clip in approach_clips],
                "trace_file": str(emulator.out / "route-trace.json"), "drive_frames": entry["frame"],
                "entry_distance": round(entry["cow_distance"], 3),
                "entry_height_difference": round(entry["height_difference"], 3),
                "cow_active_after_entry": entry["cow_active"], "reset_serial": reset}
    finally:
        emulator.close()
        write_json(emulator.out / "route-trace.json", trace)


def rd_cow_match(reference: bytes, out: Path, approach_clips: list[str]) -> dict:
    import numpy as np
    from scipy.signal import correlate, resample_poly

    chunks = []
    for filename in (*approach_clips, "cow-playback.wav"):
        with wave.open(str(out / filename), "rb") as wav:
            require(wav.getframerate() == 48000, "Unexpected cow capture sample rate")
            chunks.append(np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2").reshape(-1, 2))
    capture = np.concatenate(chunks)
    expected = resample_poly(np.frombuffer(reference, dtype=np.int8).astype(float), 375, 128)
    # Avoid the very beginning and end, where the host resampler and the
    # GBA's emulated analog filter are most sensitive to transient handling.
    witness = expected[5000:35000]
    witness -= witness.mean()
    correlations = []
    for channel in capture.T:
        index = int(np.argmax(correlate(channel.astype(float), witness, mode="valid")))
        observed = channel[index:index + len(witness)]
        matches = float(np.corrcoef(witness, observed)[0, 1])
        require(matches >= 0.95, f"Captured PCM differs from linked cow sample: {matches}")
        correlations.append({"pearson_r": round(matches, 6), "capture_offset": index})
    return {"resampled_reference_range": [5000, 35000], "reference_rate": 16384,
            "reference_sha256": hashlib.sha256(reference).hexdigest(), "channels": correlations}


def rd_cow_checks(executable: Path, rom: Path, out: Path, sy: dict, manifest: Path,
                  position: tuple[int, int, int], reference: bytes) -> dict:
    path = rd_cow_path(manifest)
    with_cow = rd_cow_drive(executable, rom, out, sy, path, position, sound=1)
    muted = rd_cow_drive(executable, rom, out, sy, path, position, sound=2)
    active_trace = json.loads(Path(with_cow["trace_file"]).read_text())
    muted_trace = json.loads(Path(muted["trace_file"]).read_text())
    require(with_cow["start"]["car"] == muted["start"]["car"], "Cow control initial car states differ")
    require(with_cow["reset_serial"] == muted["reset_serial"], "Cow control reset serials differ")
    require(with_cow["staging"] == muted["staging"], "Cow control selected or frozen staging states differ")
    require([row for row in active_trace if row["phase"] == "prefix"] ==
            [row for row in muted_trace if row["phase"] == "prefix"], "Cow control prefix trajectories differ")
    active_entry = with_cow["approach"]["telemetry"]["car"]
    muted_entry = muted["approach"]["telemetry"]["car"]
    entry_difference = math.dist([active_entry[k] for k in ("x", "y", "z")],
                                 [muted_entry[k] for k in ("x", "y", "z")]) / 256
    require(entry_difference <= 5, "Cow control entry positions are over five world units apart")
    # Compare only common video frames when the final capture segments differ.
    active_by_frame = {row["video_frame"]: row["position_q8"] for row in active_trace}
    muted_by_frame = {row["video_frame"]: row["position_q8"] for row in muted_trace}
    max_difference = max(math.dist(active_by_frame[frame], muted_by_frame[frame]) / 256
                         for frame in active_by_frame.keys() & muted_by_frame.keys())
    comparison = rd_cow_match(reference, out / "cow-sound-1", with_cow["approach_clips"])
    return {"result": "passed", "placements_examined": 1, "matched_approach": True,
            "matched_staged_car_and_race_state": True,
            "cow_placement": {"track": 8, "position": position, "radius": RD_COW_RADIUS,
                              "height_tolerance": RD_COW_HEIGHT_TOLERANCE},
            "trajectory_comparison": {"exact_pre_entry_trace_match": active_trace == muted_trace,
                                      "no_engine_samples": len(active_trace), "sound_off_samples": len(muted_trace),
                                      "max_shared_frame_separation": round(max_difference, 6),
                                      "entry_position_separation": round(entry_difference, 6)},
            "no_engine": with_cow, "sound_off": muted, "linked_waveform_match": comparison}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--elf", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--include", type=Path, default=os.environ.get("MGBA_INCLUDE_DIR"))
    parser.add_argument("--lib", type=Path, default=os.environ.get("MGBA_LIBRARY_DIR"))
    parser.add_argument("--rd-manifest", type=Path, help="Enable the Speed & Stunt cow drive using this private manifest")
    args = parser.parse_args()
    require(args.include is not None and args.lib is not None, "Set MGBA_INCLUDE_DIR and MGBA_LIBRARY_DIR or pass --include/--lib")
    for name in ("rom", "elf", "out", "include", "lib"):
        setattr(args, name, getattr(args, name).resolve())
    args.out.mkdir(parents=True, exist_ok=True)
    require(not (args.out / "results.json").exists(), "Choose a fresh --out directory; preserve existing evidence")
    addresses, sizes = read_symbols(args.elf)
    with tempfile.TemporaryDirectory(prefix="notracin-mgba-") as temp:
        raw = Path(temp) / "payload.bin"
        objcopy = ["llvm-objcopy", "-O", "binary", str(args.elf), str(raw)]
        subprocess.run(objcopy, check=True)
        elf_payload, rom_payload = raw.read_bytes(), args.rom.read_bytes()
        require(elf_payload[192:] == rom_payload[192:], "ROM does not match ELF payload")
    if args.rd_manifest is not None:
        cow_placements = args.rd_manifest.with_name("rd_cow_placements.h")
        cow_position = rd_cow_position(cow_placements)
        cow_offset = addresses["rd_cow_pcm"] - 0x08000000
        cow_size = sizes["rd_cow_pcm"] - 32768  # linked trailing silence guard
        require(0 <= cow_offset and cow_size > 12000 and cow_offset + cow_size <= len(rom_payload),
                "Invalid linked original cow sample")
        cow_reference = rom_payload[cow_offset:cow_offset + cow_size]
    source = ROOT / "tools" / "mgba_capture.c"
    executable = args.out / "mgba_capture"
    build = [os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
             "-I", str(args.include), str(source), "-L", str(args.lib),
             "-Wl,-rpath," + str(args.lib), "-lmgba", "-o", str(executable)]
    subprocess.run(build, check=True)
    identity = {
        "rom": str(args.rom), "rom_size": args.rom.stat().st_size, "rom_sha256": sha(args.rom),
        "elf": str(args.elf), "elf_sha256": sha(args.elf), "elf_rom_payload_match_after_header": True,
        "git_head_at_capture": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        "capture_source_sha256": sha(source), "runner_sha256": sha(Path(__file__)),
        "capture_executable_sha256": sha(executable), "libmgba_sha256": sha(args.lib / "libmgba.so"),
        "header_sha256": {name: sha(args.include / "mgba" / "core" / name) for name in ("core.h", "config.h", "blip_buf.h")},
        "compiler": subprocess.check_output([build[0], "--version"], text=True).splitlines()[0],
        "commands": {"invocation": shlex.join([sys.executable, str(Path(__file__).resolve()), *sys.argv[1:]]),
                     "payload_check": shlex.join(objcopy), "compile": shlex.join(build)},
        "telemetry_symbol_addresses": addresses,
        "telemetry_layout_bytes": {name: sizes[name] for name in ("g_car", "g_race", "g_tracks", "g_opt")},
        "controller_only": True, "guest_memory_writes": False, "user_save_autoload": False,
    }
    if args.rd_manifest is not None:
        identity["rd_manifest_sha256"] = sha(args.rd_manifest)
        identity["rd_cow_placements_sha256"] = sha(cow_placements)
    write_json(args.out / "identity.json", identity)
    result = {"status": "running", "identity": identity, "limitations": [
        "No human audible listening, physical GBA test, or full race completion.",
        "Only Deluxe course3 and Race Drivin' course8 are exercised in this mGBA pass.",
        "Engine isolation uses RD idle with source music inactive and the real NO ENGINE option.",
        "Deluxe gameplay PCM contains music and engine/effects; its components are not separated.",
        "Replay audio covers RD manual review and pause/resume on one course.",
        "Reported displayed frames per emulated second are not physical hardware FPS.",
    ]}
    if args.rd_manifest is None:
        result["limitations"].append("Cow proximity audio requires --rd-manifest and was skipped.")
    else:
        result["limitations"].append("Cow proximity audio covers one Speed & Stunt placement; Super Stunt placements were untested.")
    started = time.monotonic()
    try:
        result["menus"] = menu_checks(executable, args.rom, args.out, addresses)
        print("PASS title/menu stereo, finished title, stale-navigation reproduction, mute/unmute", flush=True)
        result["gameplay"] = []
        for track, no_engine in ((3, False), (8, False), (8, True)):
            row = gameplay(executable, args.rom, args.out, addresses, track, no_engine)
            result["gameplay"].append(row)
            print(f"PASS track{track} sound={row['sound_option']} progress_delta={row['progress_delta']} fps={row['displayed_frames_per_emulated_second']}", flush=True)
            write_json(args.out / "results.json", result)
        on, off = result["gameplay"][1:]
        require(on["idle"]["telemetry"]["car"] == off["idle"]["telemetry"]["car"], "RD idle control car states differ")
        require(on["idle"]["telemetry"]["race"] == off["idle"]["telemetry"]["race"], "RD idle control race states differ")
        require_matched_rd_idle_windows(on["idle_timing"], off["idle_timing"])
        result["rd_engine_isolation"] = {"matched_idle_car_and_race_state": True,
            "matched_full_car_and_race_at_both_endpoints": True, "race_ticks": list(RD_IDLE_TICKS),
            "video_frame_intervals": {
                name: [row["idle"]["frame_before"], row["idle"]["frame_after"]]
                for name, row in (("sound_on", on), ("no_engine", off))},
            "music_active": False, "sound_on_pcm": on["idle"]["pcm"], "no_engine_pcm": off["idle"]["pcm"],
            "result": "varying PCM with engine ON; silence with NO ENGINE through the controller menu"}
        print("PASS matched Race Drivin' idle engine and manual replay pause/resume", flush=True)
        if args.rd_manifest is not None:
            result["rd_cow"] = rd_cow_checks(executable, args.rom, args.out, addresses, args.rd_manifest,
                                            cow_position, cow_reference)
            print("PASS Speed & Stunt cow waveform and matched SOUND OFF approach", flush=True)
        result["status"] = "passed"
    except BaseException as exc:
        result["status"] = "failed"
        result["failure"] = f"{type(exc).__name__}: {exc}"
        raise
    finally:
        result["wall_seconds"] = round(time.monotonic() - started, 3)
        write_json(args.out / "results.json", result)
    print(f"PASS evidence: {args.out / 'results.json'}", flush=True)


if __name__ == "__main__":
    main()
