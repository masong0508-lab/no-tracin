"""Verify native 68000 traffic initialization/reset against production state."""
import hashlib, os, struct, subprocess, tempfile, unittest
from pathlib import Path
from rd_native_cpu import CPU
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
HOST=r'''
#include <stdio.h>
#include <math.h>
#include "rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
int main(void){rd_traffic_begin(0,1);for(int i=0;i<rd_traffic_active_count;i++){RdTrafficState*s=rd_traffic_state+i;printf("%d %d %d %d %d %d %d %d\n",s->route,s->section,s->phase,s->counter,s->limit,s->inc,s->direction,s->lane);}return 0;}
'''
class NativeReset(unittest.TestCase):
    @unittest.skipUnless(os.environ.get('RD_ROM') and (DATA/'racedrivin_scene_runtime.h').exists(),'owner donor and geometry required')
    def test_native_traffic_limits_and_reset(self):
        rom=Path(os.environ['RD_ROM']).read_bytes();self.assertEqual(hashlib.sha256(rom).hexdigest(),'bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5')
        expected=[];instructions=0
        for i in range(12):
            t=struct.unpack_from('>BBBBhbbBBBBH',rom,0x4b136+14*i);c=CPU(rom);c.a[2]=0xff26ac;c.write(0xff4904,4,0xffe000);c.write(c.a[2]+8,4,0xff6000)
            for off,v,size in [(12,t[0],1),(13,t[1],1),(14,t[2],1),(15,t[3],1),(16,t[4],2),(18,t[5],1),(20,t[6],1),(21,t[7],1),(22,t[8],1),(24,t[9],1),(25,t[10],1),(26,t[11],2)]:c.write(c.a[2]+off,size,v)
            # Execute the original initializer after object lookup, then the
            # original reset before object update. No unsupported op skipped.
            c.run(0x6c23c,0x6c274);c.run(0x6c84e,0x6c890);instructions+=c.count
            a=c.a[2];r=c.read(a+13,1);base=0xffe000 if r else 0xffcfd4;section=(c.read(a,4)-base)//20
            direction=c.read(a+20,1);direction=direction-256 if direction>=128 else direction
            expected.append((r,section,c.read(a+16,2),c.read(a+23,1),c.read(a+22,1),c.read(a+21,1),direction,c.read(a+18,1)))
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);(p/'host.c').write_text(HOST)
            subprocess.run(['cc','-O2','-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-I'+str(ROOT/'src'),'-I'+str(DATA),'-ffunction-sections','-fdata-sections','-Wl,--gc-sections',str(p/'host.c'),'-lm','-o',str(p/'host')],check=True)
            out=subprocess.check_output([str(p/'host')],text=True)
        actual=[tuple(map(int,l.split())) for l in out.splitlines()];self.assertEqual(actual,expected)
        print(f'PASS all 12 traffic records match source reset route, section, phase, counter, speed limit, increment, direction, lane ({instructions} 68000 instructions)')
    @unittest.skipUnless((DATA/'racedrivin_roads.h').exists(),'owner road geometry required')
    def test_every_road_centroid_under_pressure(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);subprocess.run(['cc','-O2','-DWITH_RD_SOURCE','-I'+str(ROOT/'src'),'-I'+str(DATA),'-ffunction-sections','-fdata-sections','-Wl,--gc-sections',str(ROOT/'tests/rd_nearest_road_host.c'),'-lm','-o',str(p/'host')],check=True);subprocess.run([str(p/'host')],check=True)
