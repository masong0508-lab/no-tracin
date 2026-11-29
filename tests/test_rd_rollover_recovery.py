"""Exercise source-road rollover recovery through car_step()."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
DATA = Path(os.environ.get("RD_DATA", ROOT.parent / "PrivateBuildData"))
CC = shutil.which(os.environ.get("HOST_CC", "cc"))


@unittest.skipUnless(CC and (DATA / "racedrivin_player_skin.h").is_file(),
                     "private owner data and host C compiler required")
class RdRolloverRecovery(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        work = Path(cls.enterClassContext(tempfile.TemporaryDirectory()))
        header = work / "gba_host.h"
        header.write_text((ROOT / "src/gba.h").read_text().replace('target("arm"), ', ""))
        cls.probe = work / "rollover"
        features = (
            "RD_SOURCE", "RD_MODELS", "RD_SCALE_PRECISION", "RD_SCENE_RUNTIME",
            "RD_CLASSIC", "RD_FINE_GRID",
        )
        modules = ("rd_surface", "rd_classic", "render", "car", "tune")
        subprocess.run([
            CC, "-O2", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
            "-Wno-pointer-to-int-cast", "-include", str(header),
            "-I", str(ROOT / "src"), "-I", str(DATA.resolve()),
            *(f"-DWITH_{feature}" for feature in features),
            str(ROOT / "tests/rd_rollover_recovery_host.c"),
            *(str(ROOT / "src" / f"{module}.c") for module in modules),
            "-o", str(cls.probe),
        ], check=True, timeout=60)

    def run_probe(self, scenario):
        result = subprocess.run([self.probe, scenario], capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        print(result.stdout, end="")

    def test_recover_after_settled_roof_landing(self):
        self.run_probe("recovery")

    def test_recover_with_brief_gaps_in_roof_contact(self):
        self.run_probe("intermittent")

    def test_wheel_supported_inversion_can_drive_out_of_loop(self):
        self.run_probe("loop")

    def test_airborne_inversion_does_not_trigger_recovery(self):
        self.run_probe("airborne")
