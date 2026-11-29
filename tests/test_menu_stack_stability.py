"""Regression checks for imported menu fast path and GBA stack reservation."""
import pathlib, re, unittest, shutil, subprocess, tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]

class MenuStackStability(unittest.TestCase):
    def test_imported_menu_has_bounded_work_and_cached_thumbnail(self):
        src=(ROOT/'src/main.c').read_text()
        frame=src.split('static void scene_frame(s32 t)',1)[1].split('static u16 pressed_keys',1)[0]
        # Imported menu must return before the live world renderer. The
        # private 32X map cache only accepts exactly 102x68, not 102x58.
        self.assertRegex(frame,r'(?s)g_track\s*>=\s*g_tracks\s*\+\s*TRACKS_PER_SET.*?return;.*?world_draw\(')
        self.assertRegex(src,r'track_map\(page,\s*\*sel,\s*10,\s*map_y,\s*102,\s*68,')
        self.assertNotIn('set==TRACK_SET_VRD?58:68',src)
    @unittest.skipUnless(shutil.which('cc'), 'host C compiler required')
    def test_live_imported_backdrop_does_not_draw_world(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp=pathlib.Path(tmp)
            header=tmp/'gba_host.h'
            header.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''))
            flags=re.findall(r'-DWITH_\w+', (ROOT/'tools/build_sh2_gba_llvm.sh').read_text().split('FLAGS=')[1].splitlines()[0])
            exe=tmp/'preview'
            subprocess.run(['cc','-O2','-D_GNU_SOURCE','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-include',str(header),'-I'+str(ROOT/'src'),*flags,'-Wl,--gc-sections',str(ROOT/'tests/menu_preview_host.c'),'-o',str(exe)],check=True,timeout=30)
            result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=10)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)
            self.assertIn('PASS 16 imported-course back-page draws, zero 3D calls',result.stdout)
            print(result.stdout,end='')
    def test_system_stack_separate_from_work_ram(self):
        ld=(ROOT/'gba.ld').read_text(); startup=(ROOT/'src/crt0.s').read_text()
        self.assertRegex(ld,r'ewram\s*:\s*ORIGIN\s*=\s*0x02000000,\s*LENGTH\s*=\s*252K')
        self.assertRegex(ld,r'__stack_bottom\s*=\s*0x0203[Ff]000')
        self.assertRegex(ld,r'__stack_top\s*=\s*0x02040000')
        self.assertIn('=__stack_top',startup)
        self.assertNotIn('=0x03007F00',startup)
        self.assertIn('ASSERT(__ewram_end <= __stack_bottom',ld)
if __name__=='__main__':unittest.main()
