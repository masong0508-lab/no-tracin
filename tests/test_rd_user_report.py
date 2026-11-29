"""Regressions for the native start, near-road budget and BIOS-less audio init."""
import os, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
class UserReport(unittest.TestCase):
    def run_host(self,name,flags=()):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);h=p/'gba_host.h';h.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''));exe=p/'probe'
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-include',str(h),'-I'+str(ROOT/'src'),'-I'+str(DATA),*flags,str(ROOT/'tests'/f'{name}.c'),'-lm','-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    @unittest.skipUnless((DATA/'racedrivin_roads.h').is_file(),'private source geometry needed')
    def test_native_spawn_and_near_road_priority(self):self.run_host('rd_user_report_host',('-DWITH_RD_SOURCE','-DWITH_RD_START_ALIGNMENT'))
    def test_audio_init_and_immediate_menu_tone(self):self.run_host('sound_start_host')
