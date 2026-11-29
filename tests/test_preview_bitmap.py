"""Compare the optimized native thumbnail blit to the previous pixel writer."""
import pathlib, shutil, subprocess, tempfile, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
class PreviewBitmapTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('cc'), 'host C compiler required')
    def test_cached_blit_pixel_equivalence_and_clipping(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe=pathlib.Path(tmp)/'preview'
            subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'src'),str(ROOT/'tests/preview_bitmap_host.c'),'-o',str(exe)],check=True,timeout=30)
            output=subprocess.check_output([str(exe)],text=True,timeout=10)
            self.assertIn('PASS 576 packed thumbnail pixel/guard comparisons',output)
            print(output,end='')
if __name__=='__main__':unittest.main()
