"""Compare actual original static scenery and animation faces to the new culler."""
import os, pathlib, shutil, subprocess, tempfile, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
DATA=pathlib.Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
@unittest.skipUnless(shutil.which('cc') and (DATA/'vrd32x_sh2_scene_data.h').exists(),'private source mesh and host compiler required')
class PitchedCulling(unittest.TestCase):
    def test_all_five_courses_with_pitched_camera(self):
        with tempfile.TemporaryDirectory() as td:
            out=pathlib.Path(td);exe=out/'cull'
            subprocess.run(['python3',str(ROOT/'tools/build_vrd32x_vertical_bounds.py'),str(DATA/'vrd32x_sh2_scene_data.h'),str(out/'vrd32x_vertical_bounds.h')],check=True)
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-D__attribute__(x)=','-Wno-pointer-to-int-cast','-DWITH_VRD_WIDE_CULL','-DWITH_VRD_PITCH_CULL','-I'+str(ROOT/'src'),'-I'+str(DATA),'-I'+td,str(ROOT/'tests/vrd32x_pitched_cull_host.c'),str(ROOT/'src/render.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
