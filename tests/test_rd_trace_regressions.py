"""Exercise the real renderer and clock changes in the source build."""
import os, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA', ROOT.parent/'PrivateBuildData')).resolve()
class TraceRegressions(unittest.TestCase):
    def run_host(self,name,flags=()):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);h=p/'gba_host.h';h.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''));exe=p/'probe'
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-Wno-pointer-to-int-cast','-include',str(h),'-I'+str(ROOT/'src'),'-I'+str(DATA),*flags,str(ROOT/'tests'/f'{name}.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    def test_cockpit_inverse_and_hardware_clock(self):self.run_host('rd_camera_trace_host')
    @unittest.skipUnless((DATA/'racedrivin_materials.h').is_file(),'private material data required')
    def test_short_range_road_not_dropped_by_average_depth(self):self.run_host('rd_short_range_host',('-DWITH_RD_SCENE_RUNTIME','-DWITH_VRD_SH2_SCENE'))

    @unittest.skipUnless((DATA/'source_music_index.h').is_file(),'private audio data required')
    def test_original_cow_and_independent_rearm(self):self.run_host('rd_cow_audio_host',('-DWITH_RD_SOURCE','-DWITH_SOURCE_MUSIC','-DWITH_RD_ORIGINAL_COW'))
