"""Check source-class persistence without ROM-derived data or an emulator."""
import pathlib,subprocess,tempfile,unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
class RaceClassRecords(unittest.TestCase):
    def test_three_class_record_banks(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td);h=(ROOT/'src/gba.h').read_text().replace('target("arm"), ','')
            (p/'gba_host.h').write_text(h)
            m=(ROOT/'src/menu.c').read_text().replace('#define SRAM ((volatile u8 *)0x0E000000)','extern volatile u8 test_sram[0x8000];\n#define SRAM test_sram')
            (p/'menu_host.c').write_text(m)
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-include',str(p/'gba_host.h'),'-I',str(ROOT/'src'),'-DWITH_VRD_32X_TRACKS','-DWITH_VRD_SH2_SCENE','-DWITH_VRD_STUNT_GARAGE','-DWITH_VRD_RACE_GARAGE',str(ROOT/'tests/race_class_records_host.c'),str(p/'menu_host.c'),'-Wl,--gc-sections','-o',str(p/'test')],check=True,capture_output=True)
            r=subprocess.run([str(p/'test')],check=True,capture_output=True,text=True)
            self.assertIn('PASS:',r.stdout)
if __name__=='__main__':unittest.main()
