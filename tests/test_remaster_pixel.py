"""Production rasterizer edge accuracy (not an emulator FPS measurement)."""
import subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class RemasterPixels(unittest.TestCase):
    def test_exact_pixel_edges_preserve_neighbours(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); header=p/'gba_host.h'
            header.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''))
            exe=p/'test'
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-Wno-pointer-to-int-cast','-DWITH_PRESENTATION','-include',str(header),'-I'+str(ROOT/'src'),str(ROOT/'tests/remaster_pixel_host.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
