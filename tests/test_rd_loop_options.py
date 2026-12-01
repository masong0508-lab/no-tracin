"""Private source-course loop aid and actual map/Options/SRAM regressions."""
import itertools,json,os,re,shutil,subprocess,tempfile,unittest
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from tools.test_rd_native_loop_host import compile_probe
from tools.generate_rd_loop_aid_bounds import generate
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
CC=shutil.which(os.environ.get('HOST_CC','cc'))
@unittest.skipUnless(CC and (DATA/'racedrivin_player_skin.h').is_file(),'private owner data and host C compiler required')
class NativeLoopOptions(unittest.TestCase):
    def test_aid_bounds_match_source_manifest(self):
        manifest=json.loads((DATA/"racedrivin_manifest.json").read_text())
        self.assertEqual((DATA/"rd_loop_aid_bounds.h").read_text(),generate(manifest))
    def test_all_maps_live_options_and_sram(self):
        with tempfile.TemporaryDirectory() as td:
            td=Path(td);header=td/'gba_host.h';header.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''))
            flags=re.findall(r'-DWITH_\w+', (ROOT/'tools/build_sh2_gba_llvm.sh').read_text().split('FLAGS=')[1].splitlines()[0])
            # Mirror the full ROM build's generated ROM-only vertical bounds.
            subprocess.run(['python3',str(ROOT/'tools/build_vrd32x_vertical_bounds.py'),str(DATA/'vrd32x_sh2_scene_data.h'),str(td/'vrd32x_vertical_bounds.h')],check=True)
            subprocess.run(['python3',str(ROOT/'tools/build_rd_vertical_bounds.py'),str(DATA/'racedrivin_models.json'),str(td/'rd_vertical_bounds.h')],check=True)
            subprocess.run(['python3',str(ROOT/'tools/build_rd_native_skin_offsets.py'),'--models',str(DATA/'racedrivin_models.json'),'--skin',str(DATA/'racedrivin_player_skin.h'),'--out',str(td/'racedrivin_native_skin_offsets.h')],check=True,timeout=30)
            exe=td/'options';modules=('menu','vr_cheats','car','rd_surface','rd_classic','render','track','tune','vrd32x_study','vrd32x_sh2_scene','vrd32x_race','vrd32x_vehicle')
            subprocess.run([CC,'-O2','-D_GNU_SOURCE','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-include',str(header),'-I'+str(ROOT/'src'),'-I'+str(DATA),'-I'+str(td),*flags,'-Wl,--gc-sections',str(ROOT/'tests/rd_options_all_maps_host.c'),*[str(ROOT/'src'/f'{m}.c') for m in modules],'-o',str(exe)],check=True,timeout=60)
            result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=30)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr);self.assertIn('144 live options combinations; checksummed SRAM round-trip',result.stdout);self.assertIn('PASS no loop thrust on all three official start grids',result.stdout);self.assertEqual(result.stdout.count('PASS native rig map '),15);print(result.stdout,end='')
    def test_stock_power_with_aid_all_72_cases(self):
        witnesses=json.loads((ROOT/'tools/rd_loop_aid_witnesses.json').read_text())
        self.assertEqual({tuple(r[k] for k in ('handling','slot','model','motion')) for r in witnesses},set(itertools.product(range(4),range(2),range(3),range(3))))
        self.assertEqual(len(witnesses),72)
        with tempfile.TemporaryDirectory() as td:
            exe=compile_probe(DATA,Path(td))
            def check(r):
                env=dict(os.environ);env={k:v for k,v in env.items() if not k.startswith('LAB_') and k!='TRACE'}
                env.update(LOOP_AID='1',HANDLING=str(r['handling']),GRIP='38',LOOK=str(r['look']),BOOST_AT='99999',RUNUP='0',STEER_DAMP=str(r['damp']),STEER_DEADZONE=str(r['deadzone']))
                output=subprocess.check_output([str(exe),str(r['slot']),str(r['model']),str(r['motion']),'0','0'],env=env,text=True,timeout=30)
                v=dict(x.split('=',1) for x in output.split());return r,v
            with ThreadPoolExecutor(max_workers=4) as pool:
                for r,v in pool.map(check,witnesses):
                    with self.subTest(**r):
                        for k in ('apex','exit','all'):self.assertEqual(v[k],'1',v)
                        for k in ('wheels_off','crash_or_reset','boost','engine'):self.assertEqual(v[k],'0',v)
                        self.assertLess(float(v['error']),50,v);self.assertLess(float(v['jump']),16.25,v)
            print('PASS all 72 stock-engine/street-tyre assisted loops through car_step; no nitro or position writes after spawn')
if __name__=='__main__':unittest.main()
