"""Use production counter with actual GBA video timing and hardware-clock wrap."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]

class PresentFpsTests(unittest.TestCase):
    def test_counter_counts_present_intervals_not_simulation_ticks(self):
        with tempfile.TemporaryDirectory() as d:
            out=Path(d)/'fps'
            subprocess.run(['cc','-std=c99','-O2','-Wall','-Wextra','-Werror','-I',str(ROOT/'src'),str(ROOT/'tests/present_fps_host.c'),'-o',str(out)],check=True)
            subprocess.run([str(out)],check=True)
    def test_both_game_loops_measure_actual_page_flips(self):
        main=(ROOT/'src/main.c').read_text()
        air=(ROOT/'src/airborne_play.c').read_text()
        self.assertIn('gameplay_fps_draw(4,149)',main)
        self.assertIn('gameplay_fps_draw(4,127)',air)
        self.assertIn('fps_meter_record(&gameplay_fps,cycles())',main)
        self.assertLess(main.index('REG_DISPCNT ^= PAGE_BIT;'),main.index('fps_meter_record(&gameplay_fps,cycles())'))
        self.assertIn('FULL + FPS',(ROOT/'src/menu.c').read_text())
