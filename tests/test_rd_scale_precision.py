"""Source placement and render/traffic scale regressions, private source data only."""
import json, os, math, pathlib, subprocess, tempfile, unittest, sys
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from tools.build_rd_scale_precision import placement_residuals, wheel_phase_coeffs, generate
from tools.build_rd_player_skin import build_skin, REST
ROOT=pathlib.Path(__file__).resolve().parents[1]
DATA=pathlib.Path(os.environ.get('RD_DATA', ROOT.parent/'PrivateBuildData')).resolve()
class RDScalePrecision(unittest.TestCase):
    @unittest.skipUnless(os.environ.get('RD_ROM'), 'original donor required')
    def test_source_half_coordinates(self):
        rom=pathlib.Path(os.environ['RD_ROM']).read_bytes()
        bank=json.loads((DATA/'racedrivin_models.json').read_text())
        rows=placement_residuals(rom,bank)
        count=odd=0
        for slot,instances in enumerate(rows):
            self.assertEqual(len(instances),len(bank['maps'][slot]['instances']))
            for masks,instance in zip(instances,bank['maps'][slot]['instances']):
                for maskset,vertices in zip(masks,(instance['vertices'],instance['far_vertices'])):
                    self.assertEqual(len(maskset),len(vertices))
                    for bits in maskset:
                        self.assertTrue(0<=bits<8);count+=3;odd+=bits.bit_count()
        self.assertGreater(odd,1000)
        with tempfile.TemporaryDirectory() as t:
            out=pathlib.Path(t)/'precision.h';generate(rom,bank,out)
            self.assertEqual(out.read_bytes(),(DATA/'racedrivin_scale_precision.h').read_bytes())
        print(f'{count} source near/far coordinate components, {odd} fractional halves retained')
    @unittest.skipUnless((DATA/'racedrivin_models.json').is_file(),'private source model bank required')
    def test_wheel_phase_calibration(self):
        bank=json.loads((DATA/'racedrivin_models.json').read_text())
        for mid,coeffs in zip(bank['player_model_ids'],wheel_phase_coeffs(bank)):
            skin=build_skin(bank['models'][mid-1])
            for w,coeff in enumerate(coeffs):
                p=REST[18+w][1]*256+skin['pivots'][w][1]
                radius=(p-min(v['coords'][1] for v in skin['vertices'] if v['wheel']==w))/256
                self.assertLess(abs(coeff/4096*(2*math.pi*radius*256)-4096),2)
    @unittest.skipUnless((DATA/'racedrivin_player_skin.h').is_file(),'private source model bank required')
    def test_player_clearance_runtime(self):
        self.run_host('rd_player_clearance_host', ['WITH_RD_SOURCE','WITH_RD_MODELS','WITH_RD_SCENE_RUNTIME','WITH_RD_SCALE_PRECISION'])
    def test_fractional_transform_runtime(self):
        self.run_host('rd_fractional_transform_host',['WITH_RD_MODELS','WITH_VRD_SH2_SCENE','WITH_RD_SCALE_PRECISION'])
    def run_host(self,name,flags):
        with tempfile.TemporaryDirectory() as t:
            exe=pathlib.Path(t)/name
            # Exercise fortified libc without erasing its always-inline attributes.
            # Only GBA-specific code/data placement is disabled for these host tests.
            subprocess.run(['cc','-O2','-D_FORTIFY_SOURCE=3','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-include',str(ROOT/'tests/host_gba.h'),'-I',str(ROOT/'src'),'-I',str(DATA),*['-D'+f for f in flags],str(ROOT/'tests'/(name+'.c')),'-lm','-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
if __name__=='__main__':unittest.main()
