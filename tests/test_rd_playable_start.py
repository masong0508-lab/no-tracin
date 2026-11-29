"""Execute the actual post-intro Genesis start, not the loader camera pose."""
import hashlib,json,os,struct,subprocess,tempfile,unittest
from pathlib import Path
from rd_native_cpu import CPU,signed
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA', ROOT.parent/'PrivateBuildData')).resolve()
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'

def native_starts(rom, data):
    assert hashlib.sha256(rom).hexdigest()==SHA
    maps=json.loads((data/'racedrivin_manifest.json').read_text())['maps']
    out=[]
    for slot,m in enumerate(maps):
        # The loader initializes the section pointer separately from the
        # introductory camera coordinates at $ffc5cc..c5c8.
        c=CPU(rom);a=(0x738d6,0x77360,0x775a0)[slot]
        # 0x775a0 starts CLR.W; the other two start MOVE.W #3.
        c.run(a,a+(6 if slot==2 else 8),2)
        section=c.read(0xff48f4,2)
        assert section==([3,3,0][slot]),(slot,section)
        for side in (0,1):
            c=CPU(rom);c.a[3]=0xfff9d0;c.write(c.a[3],2,side)
            # Run the final player-start caller's argument pushes.
            c.run(0x68a92,0x68a9e,10)
            args=[c.read(c.a[7]+4*j,4) for j in range(3)]
            assert args==[0,1,1-side]
            c.a[6]=0xffef00;c.a[7]=0xffee80
            for j,arg in enumerate(args):c.write(c.a[6]+8+4*j,4,arg)
            c.write(0xff48f4,2,section)
            for j,r in enumerate(m['source_sections'][0]):
                off=0xffcfd4+20*j-0xff0000
                c.ram[off:off+20]=struct.pack('>HhHHhHhhhH',*r)
            # Start after the register-save prologue, stop before restore.
            # All geometry, arithmetic, helper calls and stores run from ROM.
            c.run(0x6bec6,0x6c1fc,1000)
            raw=[c.read(0xff489c+2*j,2) for j in range(3)]
            raw[1]=signed(raw[1],16)
            angles=[signed(c.read(a,2),16) for a in (0xff48da,0xff48dc,0xff48de)]
            q8=[(v-o)*128 for v,o in zip(raw,m['transform_origin'])]
            assert angles[1:]==[0,0]
            out.append(dict(slot=slot,side=side,section=section,raw=raw,angles=angles,q8=q8,heading=(angles[0]*65536//1440)&65535,instructions=c.count))
    return out

HOST=r'''
#include <stdio.h>
#include <math.h>
#include "rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
int main(void){for(int i=0;i<3;i++) {int x,y,z,h;rd_practice=0;rd_spawn(i,&x,&y,&z,&h);printf("%d %d %d %d\n",x,y,z,h);}return 0;}
'''
class PlayableStart(unittest.TestCase):
    @unittest.skipUnless(os.environ.get('RD_ROM') and (DATA/'racedrivin_roads.h').is_file(),'owner ROM and data required')
    def test_playable_start_matches_native_post_intro(self):
        rom=Path(os.environ['RD_ROM']).read_bytes()
        c=CPU(rom);c.write(0xff0002,1,255);c.run(0x712d0,0x712e4,20);c.run(0x7032a,0x70338,20)
        self.assertEqual(c.read(0xfff9d2,1),1);self.assertEqual(c.read(0xfff9d0,2),1)
        rows=native_starts(rom,DATA)
        expected=[((r['q8'][0]+128)//256,r['q8'][1],(r['q8'][2]+128)//256,r['heading']) for r in rows if r['side']==1]
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);(p/'host.c').write_text(HOST)
            subprocess.run(['cc','-O2','-DWITH_RD_SOURCE','-I'+str(ROOT/'src'),'-I'+str(DATA),'-ffunction-sections','-fdata-sections','-Wl,--gc-sections',str(p/'host.c'),'-lm','-o',str(p/'host')],check=True)
            actual=[tuple(map(int,l.split())) for l in subprocess.check_output([str(p/'host')],text=True).splitlines()]
        print('Native playable start rows:',rows)
        self.assertEqual(actual,expected)
