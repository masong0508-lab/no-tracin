"""Source-scene camera ray broad phase and obstruction witnesses."""
import os, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
class RDCameraOcclusion(unittest.TestCase):
    @unittest.skipUnless((DATA/'racedrivin_models.json').is_file(),'private source geometry required')
    def test_source_camera_rays(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);h=p/'gba_host.h';h.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''));exe=p/'probe'
            subprocess.run(['python3',str(ROOT/'tools/build_rd_vertical_bounds.py'),str(DATA/'racedrivin_models.json'),str(p/'rd_vertical_bounds.h')],check=True)
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-fsanitize=undefined','-fno-sanitize-recover=all','-include',str(h),'-I'+str(ROOT/'src'),'-I'+str(DATA),'-I'+str(p),'-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-DWITH_RD_SCENE_RUNTIME','-DWITH_RD_PITCH_CULL',str(ROOT/'tests/rd_camera_occlusion_host.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
