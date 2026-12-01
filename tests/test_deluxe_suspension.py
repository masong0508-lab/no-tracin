"""Run the production Deluxe suspension on synthetic roads without donor assets."""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DeluxeSuspensionTests(unittest.TestCase):
    extra_flags = ()
    @classmethod
    def setUpClass(cls):
        compiler = shlex.split(os.environ.get("HOST_CC", "cc"))
        if not compiler or not shutil.which(compiler[0]):
            raise unittest.SkipTest("Host C compiler unavailable")
        directory = tempfile.TemporaryDirectory(prefix="notracin-deluxe-suspension-")
        cls.addClassCleanup(directory.cleanup)
        cls.work = Path(directory.name)
        src = ROOT / "src"
        header = cls.work / "gba_host.h"
        header.write_text((src / "gba.h").read_text().replace('target("arm"), ', ""))
        cls.exe = cls.work / "deluxe_suspension"
        subprocess.run([
            *compiler, "-std=c99", "-O2", "-ffunction-sections", "-fdata-sections",
            "-Wno-pointer-to-int-cast", "-DWITH_VRD_32X_TRACKS", "-DWITH_VRD_SH2_SCENE",
            "-DWITH_VRD_SH2_VEHICLES", "-DWITH_VRD_RACE_GARAGE", "-DWITH_VRD_NATIVE_SCALE",
            "-DWITH_VRD_STUNT_GARAGE", *cls.extra_flags,
            "-include", str(header), "-I", str(src), "-Wl,--gc-sections",
            str(ROOT / "tests" / "deluxe_suspension_host.c"),
            *(str(src / name) for name in ("car.c", "render.c", "tune.c")), "-o", str(cls.exe),
        ], check=True, timeout=40)

    def run_case(self, case):
        result = subprocess.run([str(self.exe), case], cwd=self.work, capture_output=True,
                                text=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_pure_heave_has_equal_axle_loads(self):
        for case in ("compress", "steady", "extend"):
            with self.subTest(case=case):
                self.run_case(case)

    def test_signed_axle_forces_use_stock_coefficient(self):
        self.run_case("axle")

    def test_missing_or_torn_wheel_cannot_load_the_other_side(self):
        self.run_case("invalid")

    def test_height_step_and_support_boundaries(self):
        self.run_case("contact")

    def test_chassis_responds_to_signed_bank_and_grade(self):
        self.run_case("slopes")

    def test_native_lateral_tyres_round_mirrored_slip_equally(self):
        self.run_case("tyre")

    def test_reset_replays_the_same_input_and_wheel_loads(self):
        self.run_case("replay")

    def test_full_chassis_drive_matrix(self):
        result = subprocess.run([str(self.exe), "settle_drive"], cwd=self.work,
                                capture_output=True, text=True, timeout=40)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        rows = [tuple(map(int, line.split()[1:])) for line in result.stdout.splitlines()
                if line.startswith("DRIVE ")]
        self.assertEqual(len(rows), 120)
        self.assertEqual(len({row[:4] for row in rows}), 120)
        throttle = [tuple(map(int, line.split()[1:])) for line in result.stdout.splitlines()
                    if line.startswith("THROTTLE ")]
        self.assertEqual(len(throttle), 120)
        self.assertEqual({row[:4] for row in throttle}, {row[:4] for row in rows})
        # Keep both acceleration and post-braking endpoints, including worsening.
        print("\n" + self.__class__.__name__ + " chassis matrix:")
        for row in rows:
            print("DRIVE", *row)
        for row in throttle:
            print("THROTTLE", *row)


class BalancedDeluxeSuspensionTests(DeluxeSuspensionTests):
    # Re-run every original grade, contact, load and replay regression
    # with the actual candidate compiled into the native Deluxe path.
    extra_flags = ("-DWITH_VRD_BALANCED_SETTLE",)

    def test_partial_settle_converges_without_directional_bias(self):
        self.run_case("settle_partial")

    def test_full_settle_rounds_mirrored_angular_and_linear_motion(self):
        self.run_case("settle_full")

    def test_experimental_scope_and_atomic_fallback(self):
        self.run_case("settle_scope")

    def test_narrow_and_wide_paths_match_independent_reference(self):
        self.run_case("settle_equivalence")


class ConservativeDeluxeSuspensionTests(DeluxeSuspensionTests):
    extra_flags = ("-DWITH_VRD_BALANCED_SETTLE", "-DWITH_VRD_SETTLE_CONSERVE_FRAME")

    def test_partial_settle_converges_without_directional_bias(self):
        self.run_case("settle_partial")

    def test_experimental_scope_and_atomic_fallback(self):
        self.run_case("settle_scope")

    def test_frame_sum_and_reference_adjustment(self):
        self.run_case("settle_equivalence")

    def test_remainder_is_fair_over_complete_phase_cycle(self):
        self.run_case("settle_conservation")


class MirrorFrameDeluxeSuspensionTests(BalancedDeluxeSuspensionTests):
    # Keep the previously stronger balanced settling path; change only
    # frame reconstruction. All inherited tests and routes must still pass.
    extra_flags = ("-DWITH_VRD_BALANCED_SETTLE", "-DWITH_VRD_MIRROR_FRAME")

    def test_reflected_chassis_centroid_and_axes(self):
        result = subprocess.run([str(self.exe), "frame_mirror"], cwd=self.work,
                                capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("FRAME_MIRROR 2048", result.stdout)
        print(result.stdout, end="")


if __name__ == "__main__":
    unittest.main()
