"""Host checks against the released cheat catalogue and actual race rules."""
import os, pathlib, re, shlex, shutil, subprocess, tempfile, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
from tools.audit_vr_genie import decode
class GenesisCheatTests(unittest.TestCase):
    def run_fixture(self,name,flags,files):
        cc=shlex.split(os.environ.get('HOST_CC','cc'))
        if not cc or not shutil.which(cc[0]):self.skipTest('host compiler unavailable')
        with tempfile.TemporaryDirectory() as d:
            d=pathlib.Path(d);header=d/'gba_host.h';header.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''));exe=d/'test'
            p=subprocess.run(cc+['-std=c99','-O2','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-fsanitize=shift,signed-integer-overflow','-fno-sanitize-recover=all','-include',str(header),'-I',str(ROOT/'src'),'-Wl,--gc-sections','-DWITH_GENESIS_CHEATS']+flags+[str(ROOT/'tests'/name),str(ROOT/'src/vr_cheats.c')]+[str(ROOT/'src'/x) for x in files]+['-o',str(exe)],capture_output=True,text=True,timeout=30)
            self.assertEqual(p.returncode,0,p.stdout+p.stderr)
            p=subprocess.run([str(exe)],capture_output=True,text=True,timeout=30);self.assertEqual(p.returncode,0,p.stdout+p.stderr);self.assertIn('PASS:',p.stdout);print(p.stdout.strip())
    def test_catalog_scope_and_drive_ratio(self):
        self.run_fixture('genesis_cheat_catalog_host.c',['-DWITH_VR_ORIGINAL_TRACKS','-DWITH_VRD_32X_TRACKS','-DWITH_RD_SOURCE'],[])
    def test_production_race_and_record_isolation(self):
        self.run_fixture('genesis_cheat_race_host.c',[],['car.c','softbody.c','tune.c','render.c'])
    def test_native_response_words(self):
        for code,divisor in zip(('3CLT-EAGT','0CLT-EAGT','XCLT-EAGT','TCLT-EAGT','NCLT-EAGT','ECLT-EAGT'),(200,176,152,128,96,32)):
            self.assertEqual(decode(code),(0x295d0,divisor))
        self.assertEqual(decode('AFDT-EABR'),(0x2472e,1))
        for invalid in ('BAD','AAAAAAAA','IIII-AAAA','AAAA-AAAAA'):
            with self.assertRaises(ValueError):decode(invalid)
    def test_catalog_matches_supplied_codes(self):
        source=(ROOT/'src/vr_cheats.c').read_text();codes=re.findall(r'\b[A-HJ-NPR-TV-Z0-9]{4}-[A-HJ-NPR-TV-Z0-9]{4}\b',source)
        self.assertEqual(len(codes),27);self.assertEqual(len(set(codes)),27)
        self.assertNotIn('C5NA-EA4E',codes);self.assertNotIn('RYBA-E61G',codes)
if __name__=='__main__':unittest.main()
