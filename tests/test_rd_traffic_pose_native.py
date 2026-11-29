#!/usr/bin/env python3
"""Direct original 68000 traffic placement and orientation vs production GBA pose.
Compare source sections away from junctions. Native tick/route selection remains
separate. No donor bytes emitted into the source tree by this test.
"""
import argparse,hashlib,json,random,struct,subprocess,tempfile
from pathlib import Path
from rd_native_cpu import CPU,signed,trunc
ROOT=Path(__file__).resolve().parents[1]
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
HOST=r'''
#include <stdio.h>
#include <math.h>
#include "rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
int main(void){int r,i,phase,dir,lane;while(scanf("%d %d %d %d %d",&r,&i,&phase,&dir,&lane)==5){
    rd_traffic_slot=r<2?0:r-1;
    RdTrafficState s={0};s.route=r;s.section=i;s.phase=phase;s.direction=dir;s.lane=lane;rd_traffic_pose(&s);
    printf("%d %d %d %d %d %d\n",s.x,s.y,s.z,s.yaw,s.pitch,s.bank);
}return 0;}
'''

def main(rom_path,data,count):
    rom=rom_path.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    maps=json.loads((data/'racedrivin_manifest.json').read_text())['maps']
    routes=[(m,s) for m in maps for s in m['source_sections']]
    rng=random.Random(0x6c36e);cases=[];expected=[];ins=0
    for k in range(count):
        r=k%4;m,route=routes[r];i=rng.randrange(2,len(route)-2);phase=rng.randrange(200);direction=rng.choice((-1,1));lane=rng.randrange(3)
        # Copy source records into actual RAM geometry format. Keep chosen
        # points away from endpoints; this verifies USA-region mirrored pose
        # arithmetic, including the late-section pitch blend, not junctions.
        c=CPU(rom);base=0xffcfd4;c.a[2]=0xff26ac;c.a[3]=base+20*(i+direction);c.a[4]=base+20*i;c.a[5]=0xff6000;c.d[4]=phase
        for j in range(i-2,i+3):
            v=struct.pack('>HhHHhHhhhH',*route[j]);off=base+20*j-0xff0000;c.ram[off:off+20]=v
        c.write(0xfff9d2,1,1);c.write(0xff4888,4,base+20*len(route));c.write(c.a[2]+18,1,lane);c.write(c.a[2]+20,1,direction)
        c.run(0x6c36e,0x6c79c,1200);ins+=c.count
        raw=[c.read(c.a[5]+j,2) for j in (8,10,12,16,14,18)]
        raw[1]=signed(raw[1],16)
        xyz=tuple((raw[j]-m['transform_origin'][j])*128 for j in range(3))
        angles=tuple(trunc(-signed(raw[j],16)*1024,1440) for j in range(3,6))
        # The sign inversion maps source model rotations into the GBA camera
        # convention. For yaw only, modulo 1024 identifies equivalent turns.
        expected.append(xyz+(angles[0]&1023,angles[1],angles[2]));cases.append((r,i,phase,direction,lane))
    with tempfile.TemporaryDirectory() as t:
        t=Path(t);(t/'host.c').write_text(HOST)
        subprocess.run(['cc','-O2','-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-I',str(ROOT/'src'),'-I',str(data),'-ffunction-sections','-fdata-sections',str(t/'host.c'),'-Wl,--gc-sections','-lm','-o',str(t/'host')],check=True)
        res=subprocess.run([str(t/'host')],input=''.join(' '.join(map(str,c))+'\n' for c in cases),text=True,capture_output=True,check=True)
    actual=[tuple(map(int,line.split())) for line in res.stdout.splitlines()];assert len(actual)==count
    bad=[(c,a,b) for c,a,b in zip(cases,actual,expected) if a!=b]
    for c,a,b in bad[:8]:print('Mismatch',c,'GBA',a,'native',b)
    print(f'{count-len(bad)}/{count} poses match; {ins:,} original 68000 instructions')
    assert not bad,f'{len(bad)} mismatched poses'
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--count',type=int,default=4000);a=p.parse_args();main(a.rom,a.data,a.count)
