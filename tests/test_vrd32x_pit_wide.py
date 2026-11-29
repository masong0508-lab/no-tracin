"""Source pit-start evidence and exact frustum culling equivalence."""
import json, os, pathlib, shutil, subprocess, tempfile, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]

class PitWide(unittest.TestCase):
    @unittest.skipUnless(os.getenv('VR32X_ROM'),'requires private original 32X cartridge')
    def test_source_pit_branch_poses(self):
        import sys
        sys.path.insert(0,str(ROOT/'tools'))
        from build_vrd32x_pit import extract
        data=pathlib.Path(os.getenv('RD_DATA',ROOT.parent/'PrivateBuildData'))
        poses=extract(pathlib.Path(os.environ['VR32X_ROM']).read_bytes(),json.loads((data/'study-manifest.json').read_text()))
        self.assertEqual(len(poses),5)
        for i,p in enumerate(poses):
            self.assertEqual(p['slot'],i)
            self.assertEqual(p['source_attribute'],0x102)
            self.assertEqual(p['footprint_samples'],9)
            self.assertGreater(p['gba'][2],0)
    @unittest.skipUnless(shutil.which('cc'),'requires C compiler')
    def test_wide_cull_equivalence(self):
        with tempfile.TemporaryDirectory() as td:
            td=pathlib.Path(td); c=td/'probe.c';exe=td/'probe'
            c.write_text('''#include <stdint.h>\n#include <assert.h>\n#include <stdio.h>\ntypedef int32_t s32;typedef int16_t s16;\n#include "sintab.h"\n#include "vrd32x_group_cull.h"\nstatic uint32_t seed=3;static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed;}\nint main(void){unsigned rejected=0;for(int i=0;i<2000000;i++){s32 x=(s32)(rnd()%32767)-16383,z=(s32)(rnd()%32767)-16383,r=rnd()%800,far=400+rnd()%2001,a=rnd()%1024; s32 c=sintab[(a+256)&1023],s=sintab[a];s32 side=(x*c-z*s)>>14,depth=(x*s+z*c)>>14;if(side<0)side=-side;int old=depth>=-r&&depth<=far+r&&side*5<depth*4+r*7;int got=vrd32x_group_visible(x,z,r,far,c,s);assert(got==old);rejected+=!got;}printf("PASS 2000000 exact visibility comparisons, %u culled\\n",rejected);}\n''')
            subprocess.run(['cc','-O2','-I',str(ROOT/'src'),str(c),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
if __name__=='__main__':unittest.main()
