"""Exercise the controlled cow approach against a read-only emulator fixture."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import run_mgba_private_checks as checks


class CowEmulator(checks.Emulator):
    def __init__(self, positions, *, active=False, switch_sound=True, changed=None):
        self.positions = positions
        self.active = active
        self.switch_sound = switch_sound
        self.changed = changed
        self.sound = 1
        self.frame = 1000
        self.runs = []
        self.symbols = {"active": 0, "g_tracks": 0x08000000}

    def run(self, frames, keys=0, tag="-"):
        before = self.frame
        self.frame += frames
        self.runs.append((before, frames, keys, tag))
        if self.switch_sound and keys == checks.RIGHT and frames == 4:
            self.sound = 2
        return {"frame_before": before, "frame_after": self.frame, "pcm": {"file": f"{tag}.wav"}}

    def read(self, name, count=1, bits=32):
        x = round(self.positions.get(self.frame, self.positions[1000]) * 256)
        values = {
            "g_car": [x, *([0] * 55)],
            "g_race": [0, 8, *([0] * 6), 700, *([0] * 20)],
            "g_track": [self.symbols["g_tracks"] + 8 * 68],
            "g_frames": [self.frame],
            "g_opt": [*([0] * 12), self.sound, *([0] * 3)],
            "active": [0],
            "cow_active": [int(self.active)],
            "rd_reset_serial": [1],
        }[name]
        if self.changed is not None and self.sound == 2 and name == self.changed:
            values[-1] = 1
        if len(values) != count:
            raise AssertionError(f"Unexpected read of {count} {name} values")
        return values


class CowHarness(unittest.TestCase):
    position = (0, 0, 0)
    path = ([(300, 0), (150, 0)], [0, 150])

    def test_prefix_stages_at_first_sample_within_range(self):
        emu = CowEmulator({1000: 250, 1004: 234, 1008: 220})
        staged = checks.rd_cow_stage(emu, self.path, self.position, 1, 1000, 0, [])
        self.assertEqual(staged["video_frame"], 1004)
        self.assertEqual(staged["cow_distance"], 234)

    def test_prefix_cannot_exceed_frame_budget(self):
        emu = CowEmulator({1000: 250})
        with self.assertRaisesRegex(AssertionError, r"stage.*8 video frames"):
            checks.rd_cow_stage(emu, self.path, self.position, 1, 1000, 0, [], frame_budget=8)
        self.assertEqual(emu.frame, 1008)

    def test_prefix_rejects_staging_inside_the_native_trigger(self):
        # Native whole-coordinate radius is 105 even though the Q8 radius exceeds 105.
        emu = CowEmulator({1000: 105.5})
        with self.assertRaisesRegex(AssertionError, r"stage.*inside.*trigger"):
            checks.rd_cow_stage(emu, self.path, self.position, 1, 1000, 0, [])

    def test_prefix_rejects_early_cow_activity(self):
        emu = CowEmulator({1000: 250}, active=True)
        with self.assertRaisesRegex(AssertionError, r"Cow started before"):
            checks.rd_cow_stage(emu, self.path, self.position, 1, 1000, 0, [])

    def test_pause_rejects_wrong_sound_option(self):
        emu = CowEmulator({1000: 225}, switch_sound=False)
        with self.assertRaisesRegex(AssertionError, r"SOUND.*expected 2"):
            checks.rd_cow_pause_options(emu, self.position, 1, 2)

    def test_pause_rejects_change_outside_exposed_telemetry(self):
        for block, label in (("g_car", "car"), ("g_race", "race")):
            with self.subTest(block=block):
                emu = CowEmulator({1000: 225}, changed=block)
                with self.assertRaisesRegex(AssertionError, rf"Options changed.*{label}"):
                    checks.rd_cow_pause_options(emu, self.position, 1, 2)

    def test_final_approach_uses_fixed_input_and_counts_mixed_duration_steps(self):
        emu = CowEmulator({1000: 130, 1004: 125, 1005: 110, 1006: 104})
        emu.sound = 2
        trace = []
        clips, entry = checks.rd_cow_final_approach(emu, self.position, 1, 2, 900, 1000, trace)

        self.assertEqual(emu.runs, [(1000, 4, checks.A, "-"),
                                    (1004, 1, checks.A, "cow-approach-000"),
                                    (1005, 1, checks.A, "cow-approach-001")])
        self.assertEqual([(clip["frame_before"], clip["frame_after"]) for clip in clips],
                         [(1004, 1005), (1005, 1006)])
        self.assertEqual([row["frame"] for row in trace], [100, 104, 105])
        self.assertEqual((entry["video_frame"], entry["frame"]), (1006, 106))

    def test_final_approach_rejects_missed_entry(self):
        emu = CowEmulator({1000: 130})
        with self.assertRaisesRegex(AssertionError, r"did not reach.*8 video frames"):
            checks.rd_cow_final_approach(emu, self.position, 1, 1, 900, 1000, [], frame_budget=8)
        self.assertEqual(emu.frame, 1008)


if __name__ == "__main__":
    unittest.main()
