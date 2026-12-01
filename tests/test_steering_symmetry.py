"""Run the production chassis and ground steering on a level test course."""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class SteeringSymmetryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shlex.split(os.environ.get("HOST_CC", "cc"))
        if not compiler or not shutil.which(compiler[0]):
            raise unittest.SkipTest("Host C compiler unavailable")
        directory = tempfile.TemporaryDirectory(prefix="notracin-steering-")
        cls.addClassCleanup(directory.cleanup)
        work = Path(directory.name)
        host_header = work / "gba_host.h"
        host_header.write_text((ROOT / "src/gba.h").read_text().replace('target("arm"), ', ""))
        cls.exe = work / "steering"
        subprocess.run([
            *compiler, "-std=c99", "-O2", "-ffunction-sections", "-fdata-sections",
            "-Wno-pointer-to-int-cast", "-fsanitize=shift,signed-integer-overflow,integer-divide-by-zero",
            "-fno-sanitize-recover=all", "-include", str(host_header), "-I", str(ROOT / "src"),
            "-Wl,--gc-sections", str(ROOT / "tests/steering_symmetry_host.c"),
            *(str(ROOT / "src" / name) for name in ("car.c", "softbody.c", "render.c", "tune.c")),
            "-o", str(cls.exe),
        ], check=True, timeout=40)

    def test_softbody_straight_and_mirrored_steering(self):
        subprocess.run([str(self.exe), "softbody"], check=True, timeout=20)

    def test_opposing_steering_cancels(self):
        subprocess.run([str(self.exe), "opposed"], check=True, timeout=20)

    def test_shift_interval_direction_and_idle(self):
        subprocess.run([str(self.exe), "shift"], check=True, timeout=20)

    def test_ground_yaw_settles_after_release(self):
        subprocess.run([str(self.exe), "release"], check=True, timeout=20)


if __name__ == "__main__":
    unittest.main()
