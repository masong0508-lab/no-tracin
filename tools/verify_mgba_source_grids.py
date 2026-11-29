#!/usr/bin/env python3
"""Owner-private controller-only mGBA check of all 16 initial poses.

The default Formula Arcade grids use original X/Z/yaw.
Heights use the original BSP surfaces.
No writes to guest RAM or donor data. ABI layout is specific to this source build.
"""
import argparse,json,re
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from test_mgba_race_classes import choose,A
from verify_mgba_timing import symbols,s32

def check(a):
    sy=symbols(a.elf)
    text=(a.data/'vrd32x_grid_data.h').read_text().split('source_grid_absolute[5][16]=',1)[1]
    rows=[tuple(map(int,v)) for v in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(\d+)\}',text)]
    assert len(rows)==80
    results=[];a.out.mkdir(parents=True,exist_ok=True)
    for slot in range(5):
        e=Emulator(a.dll,a.rom)
        try:
            choose(e,sy,0,slot);e.run(24,A);e.run(120)
            assert e.read32(sy['g_race']+4)==slot+3
            absolute=e.read32(sy['source_absolute_grid'])
            assert absolute==1, (slot,absolute)
            c=sy['g_car'];r=sy['rivals']
            actual=[(s32(e.read32(c))>>8,s32(e.read32(c+8))>>8,s32(e.read32(c+4))>>8,e.read32(c+24)&65535)]
            for j in range(15):
                at=r+68*j
                actual.append((s32(e.read32(at+44)),s32(e.read32(at+52)),s32(e.read32(at+48))>>8,e.read32(at+56)&65535))
            if absolute:
                for j,(p,q) in enumerate(zip(actual,rows[slot*16:slot*16+16])):
                    assert p[:2]==q[:2] and p[3]==q[3] and abs(p[2]-q[2])<=4,(slot,j,p,q)
            assert e.errors==0
            e.capture(a.out/f'grid-{slot}.png')
            result=dict(slot=slot,absolute=bool(absolute),matched_source_poses=16 if absolute else 0,poses=actual,errors=e.errors)
            results.append(result);print(slot,result['matched_source_poses'],flush=True)
        finally:e.close()
    (a.out/'grids.json').write_text(json.dumps(results,indent=2)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path,required=True);check(p.parse_args())
