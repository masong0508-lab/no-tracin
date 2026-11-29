"""Focused source-backed Airborne physics/render regressions."""
import os, pathlib, shutil, subprocess, tempfile, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
DATA=pathlib.Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
@unittest.skipUnless(shutil.which('cc') and (DATA/'airborne_staging_cache.h').exists(),'private Airborne data and C compiler required')
class AirborneStability(unittest.TestCase):
    def test_native_collision_and_cached_mesh(self):
        with tempfile.TemporaryDirectory() as td:
            exe=pathlib.Path(td)/'air'
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-D__attribute__(x)=','-fsanitize=undefined','-fno-sanitize-recover=all','-DWITH_AIRBORNE_PREVIEW','-DWITH_VRD_NATIVE_SCALE','-I'+str(ROOT/'src'),'-I'+str(DATA),str(ROOT/'tests/airborne_stability_host.c'),str(ROOT/'src/render.c'),str(ROOT/'src/airborne_geometry.c'),str(DATA/'airborne_geometry_data.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
if __name__=='__main__':unittest.main()
