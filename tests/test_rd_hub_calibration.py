"""Model-specific physical hub positions and source-backed launch smoke."""
import os
import pathlib
import shutil
import subprocess
import tempfile
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[1]
DATA=pathlib.Path(os.environ.get('RD_DATA', ROOT.parent/'PrivateBuildData')).resolve()
CC=shutil.which(os.environ.get('HOST_CC','cc'))

@unittest.skipUnless(CC and (DATA/'racedrivin_player_skin.h').is_file(), 'private generated model data and compiler required')
class RDHubCalibration(unittest.TestCase):
    def test_calibrated_hubs_and_native_spawn(self):
        with tempfile.TemporaryDirectory() as td:
            td=pathlib.Path(td)
            h=ROOT/'tests/host_gba.h'
            exe=td/'hub'
            subprocess.run(['python3',str(ROOT/'tools/build_rd_native_skin_offsets.py'),'--models',str(DATA/'racedrivin_models.json'),'--skin',str(DATA/'racedrivin_player_skin.h'),'--out',str(td/'racedrivin_native_skin_offsets.h')],check=True,timeout=30)
            flags=['WITH_RD_NATIVE_SKIN_OFFSETS','WITH_RD_SOURCE','WITH_RD_MODELS','WITH_RD_SCALE_PRECISION','WITH_RD_SCENE_RUNTIME','WITH_RD_CLASSIC','WITH_RD_FINE_GRID']
            subprocess.run([CC,'-O2','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-include',str(h),'-I',str(ROOT/'src'),'-I',str(DATA),'-I',str(td),*['-D'+flag for flag in flags],'-Wl,--gc-sections',str(ROOT/'tests/rd_hub_calibration_host.c'),*[str(ROOT/'src'/f'{name}.c') for name in ('rd_surface','rd_classic','render','car','tune')],'-o',str(exe)],check=True,timeout=40)
            result=subprocess.run([str(exe)],text=True,capture_output=True,timeout=30)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)
            self.assertEqual(result.stdout.count('grounded 60/60'),27)
            self.assertIn('PASS model-specific wheel centers, radii and custom chassis isolation',result.stdout)
            self.assertIn('PASS all 515 skin vertices and calibrated beam lengths at source half-scale',result.stdout)
            self.assertIn('PASS 32960 native skin vertex projections and outcodes identical to original arithmetic',result.stdout)
            print(result.stdout,end='')

if __name__=='__main__':unittest.main()
