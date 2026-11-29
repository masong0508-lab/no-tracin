"""Sanitize actual renderer clipping and fill routines, including negative X."""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class RendererClippingTests(unittest.TestCase):
    def test_signed_near_plane_and_negative_screen_edges(self):
        self.run_fixture("render_clipping_host.c", [])

    def test_projected_edges_survive_broad_frustum_culling(self):
        self.run_fixture("frustum_projection_host.c", [
            "-DWITH_VRD_SH2_SCENE", "-DWITH_PRESENTATION",
            "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
        ])

    def run_fixture(self, fixture, flags):
        compiler = shlex.split(os.environ.get("HOST_CC", "cc"))
        if not compiler or not shutil.which(compiler[0]):
            self.skipTest("Host C compiler not available")
        with tempfile.TemporaryDirectory(prefix="notracin-render-clip-") as directory:
            work = Path(directory)
            binary = work / "clip_test"
            cmd = compiler + [
                "-O2", "-std=c99", "-Wno-pointer-to-int-cast", "-fsanitize=shift",
                "-fno-sanitize-recover=shift", "-include", str(ROOT / "tests/host_gba.h"),
                "-I", str(ROOT / "src"), *flags, str(ROOT / "tests" / fixture),
                "-o", str(binary),
            ]
            result = subprocess.run(cmd, text=True, capture_output=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            result = subprocess.run([str(binary)], text=True, capture_output=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("PASS:", result.stdout)


if __name__ == "__main__":
    unittest.main()
