"""Exact native face contacts and indexed, world-representable landings."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
DATA = Path(os.environ.get("RD_DATA", ROOT / "PrivateBuildData")).resolve()


@unittest.skipUnless(shutil.which("cc"), "host C compiler required")
class AirborneContact(unittest.TestCase):
    def run_host(self, private):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            args = ["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=undefined", "-fno-sanitize-recover=all",
                    "-DWITH_AIRBORNE_PREVIEW", "-I" + str(ROOT / "src")]
            if private:
                args += ["-DCONTACT_PRIVATE", "-I" + str(DATA),
                         str(DATA / "airborne_geometry_data.c")]
            else:
                (work / "airborne_y_index.h").write_text(
                    "extern const AirYIndex air_y_indices[6];\n")
                args += ["-I" + str(work)]
            exe = work / "contacts"
            subprocess.run(args + [str(ROOT / "src/airborne_geometry.c"),
                                   str(ROOT / "tests/airborne_contact_host.c"),
                                   "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_synthetic(self):
        self.run_host(False)

    @unittest.skipUnless((DATA / "airborne_geometry_data.c").is_file() and
                         (DATA / "airborne_y_index.h").is_file(),
                         "private six-bank Airborne data required")
    def test_original_boundaries(self):
        self.run_host(True)


if __name__ == "__main__":
    unittest.main()
