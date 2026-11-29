"""Host regression for original Race Drivin' scenery and traffic budgets."""
import os, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
@unittest.skipUnless((DATA/'racedrivin_models.h').is_file(),'private source geometry needed')
class SceneBudget(unittest.TestCase):
    def test_traffic_model_and_road_reservation(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); h=p/'gba_host.h'; h.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ','')); exe=p/'probe'
            subprocess.run(['python3',str(ROOT/'tools/build_rd_vertical_bounds.py'),str(DATA/'racedrivin_models.json'),str(p/'rd_vertical_bounds.h')],check=True)
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-Wno-pointer-to-int-cast','-include',str(h),'-I'+str(ROOT/'src'),'-I'+str(DATA),'-I'+str(p),'-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-DWITH_RD_PITCH_CULL','-DWITH_RD_SCALE_PRECISION','-DWITH_PRESENTATION','-DWITH_RD_SCENE_RUNTIME',str(ROOT/'tests/rd_traffic_render_budget_host.c'),'-lm','-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    def test_static_scene_single_visibility_pass(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); h=p/'gba_host.h'; h.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ','')); exe=p/'probe'
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-Wno-pointer-to-int-cast','-include',str(h),'-I'+str(ROOT/'src'),'-I'+str(DATA),'-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-DWITH_RD_RENDER_METADATA','-DWITH_RD_COVER_INDEX','-DWITH_PRESENTATION','-DWITH_RD_SCENE_RUNTIME',str(ROOT/'tests/rd_scene_collect_host.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
