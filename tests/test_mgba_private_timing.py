"""Exercise the paired RD idle clock and state checks without a private ROM."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import run_mgba_private_checks as checks


class IdleEmulator(checks.Emulator):
    """Read-only stand-in for the mGBA transport, using real telemetry decoding."""

    def __init__(self, ticks, *, start=1000, changed=None):
        self.ticks = ticks
        self.start = self.frame = start
        self.changed = changed or {}
        self.captures = []
        self.symbols = {"active": 0, "g_tracks": 0x08000000}

    def run(self, frames, keys=0, tag="-"):
        before = self.frame
        self.frame += frames
        if tag != "-":
            self.captures.append((before, self.frame, keys, tag))
        return {"frame_before": before, "frame_after": self.frame, "pcm": {}}

    def read(self, name, count=1, bits=32):
        tick = self.ticks[self.frame - self.start]
        values = {
            "g_race": [0, 8, *([0] * 6), tick, *([0] * 20)],
            "g_car": [tick, *([0] * 55)],
            "g_track": [self.symbols["g_tracks"] + 8 * 68],
            "g_frames": [self.frame],
            "g_opt": [0] * 16,
            "active": [0],
        }[name]
        for index, value in self.changed.get((self.frame, name), {}).items():
            values[index] = value
        if len(values) != count:
            raise AssertionError(f"Unexpected read of {count} {name} values")
        return values


class RDRaceIdleTiming(unittest.TestCase):
    def setUp(self):
        self.slower = [79, 80, 80, *([100] * 178), 260, 260]
        self.faster = [80, 80, *([100] * 179), 260, 260]

    def test_native_endpoints_survive_different_video_cadence(self):
        slower = checks.find_rd_idle_window(IdleEmulator(self.slower), 1000)
        faster = checks.find_rd_idle_window(IdleEmulator(self.faster), 1000)

        self.assertEqual((slower["entry"]["video_frame"], slower["exit"]["video_frame"]),
                         (1002, 1182))
        self.assertEqual((faster["entry"]["video_frame"], faster["exit"]["video_frame"]),
                         (1001, 1182))
        for timing in (slower, faster):
            self.assertEqual((timing["entry"]["race_tick"], timing["exit"]["race_tick"]), (80, 260))

    def test_first_tick_seen_once_is_skipped(self):
        with self.assertRaisesRegex(AssertionError, r"skipped.*80"):
            checks.find_rd_idle_window(IdleEmulator([79, 80, 81]), 1000)

    def test_missing_second_tick_is_skipped(self):
        with self.assertRaisesRegex(AssertionError, r"skipped.*260"):
            checks.find_rd_idle_window(IdleEmulator([80, 80, 259, 261]), 1000)

    def test_frozen_clock_times_out_at_budget(self):
        emu = IdleEmulator([79, 79, 79, 79])
        with self.assertRaisesRegex(AssertionError, r"Timed out.*80"):
            checks.find_rd_idle_window(emu, 1000, frame_budget=3)
        self.assertEqual(emu.frame, 1003)

    def test_clock_cannot_move_backward_between_checkpoints(self):
        with self.assertRaisesRegex(AssertionError, r"moved backward.*90.*89"):
            checks.find_rd_idle_window(IdleEmulator([80, 80, 90, 89]), 1000)

    def test_replay_uses_one_continuous_capture(self):
        timing = checks.find_rd_idle_window(IdleEmulator(self.slower), 1000)
        emu = IdleEmulator(self.slower)

        capture = checks.capture_rd_idle_window(emu, 1000, timing)

        self.assertEqual(emu.captures, [(1002, 1182, 0, "engine-idle")])
        self.assertEqual((capture["frame_before"], capture["frame_after"]), (1002, 1182))

    def test_replay_rejects_a_wrong_native_tick_at_the_same_frame(self):
        timing = checks.find_rd_idle_window(IdleEmulator(self.slower), 1000)
        emu = IdleEmulator(self.slower, changed={(1182, "g_race"): {8: 261}})

        with self.assertRaisesRegex(AssertionError, r"replay exit.*tick 261.*260"):
            checks.capture_rd_idle_window(emu, 1000, timing)

    def test_replay_rejects_change_in_a_car_word_outside_decoded_telemetry(self):
        timing = checks.find_rd_idle_window(IdleEmulator(self.slower), 1000)
        emu = IdleEmulator(self.slower, changed={(1002, "g_car"): {55: 1}})

        with self.assertRaisesRegex(AssertionError, r"replay entry.*car"):
            checks.capture_rd_idle_window(emu, 1000, timing)
        self.assertEqual(emu.captures, [])

    def test_sound_options_require_full_race_equality_at_entry(self):
        on = checks.find_rd_idle_window(IdleEmulator(self.slower), 1000)
        off = checks.find_rd_idle_window(
            IdleEmulator(self.faster, changed={(1001, "g_race"): {28: 1}}), 1000)

        with self.assertRaisesRegex(AssertionError, r"entry raw race states differ"):
            checks.require_matched_rd_idle_windows(on, off)

    def test_sound_options_require_full_car_equality_at_exit(self):
        on = checks.find_rd_idle_window(IdleEmulator(self.slower), 1000)
        off = checks.find_rd_idle_window(
            IdleEmulator(self.faster, changed={(1182, "g_car"): {55: 1}}), 1000)

        with self.assertRaisesRegex(AssertionError, r"exit raw car states differ"):
            checks.require_matched_rd_idle_windows(on, off)

    def test_unexpected_race_or_music_state_is_rejected(self):
        cases = [("g_race", 1, 3, "course"), ("g_race", 21, 2, "race state"),
                 ("active", 0, 1, "music"), ("g_car", 40, 1, "throttle")]
        for name, index, value, failure in cases:
            with self.subTest(name=name, index=index):
                emu = IdleEmulator(self.slower, changed={(1002, name): {index: value}})
                with self.assertRaisesRegex(AssertionError, failure):
                    checks.find_rd_idle_window(emu, 1000)


if __name__ == "__main__":
    unittest.main()
