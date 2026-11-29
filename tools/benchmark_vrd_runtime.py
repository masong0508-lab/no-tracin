#!/usr/bin/env python3
"""Controller-only matched full-detail Arcade profiles, all five slots."""
import argparse,json,statistics
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from test_mgba_race_classes import choose,A
from verify_mgba_timing import symbols,s32

def profile(rom,elf,dll):
    sy=symbols(elf);results=[]
    for slot in range(5):
        e=Emulator(dll,rom)
        try:
            choose(e,sy,0,slot);e.run(24,A);e.run(120)
            assert e.read32(sy['g_race']+4)==3+slot
            start=e.read32(sy['g_frames']);p0=s32(e.read32(sy['g_race']+12));last=start;data=[]
            for j in range(760):
                e.run(1,A);n=e.read32(sy['g_frames'])
                if n!=last and j>240:
                    v=[e.read32(sy['g_perf']+4*k) for k in range(9)]
                    data.append([v[0]]+[v[k]-v[k-1] for k in range(1,8)]+[v[8]])
                last=n
            row=dict(slot=slot,fps=round((last-start)*59.7275/760,4),progress_delta=s32(e.read32(sy['g_race']+12))-p0,far=e.read32(sy['r_far']),phase_cycles=[round(statistics.median([x[k] for x in data])) for k in range(9)],errors=e.errors)
            assert row['progress_delta']>0 and e.errors==0
            print(row,flush=True);results.append(row)
        finally:e.close()
    return results
if __name__=='__main__':
    p=argparse.ArgumentParser()
    for k in ('rom','elf','dll','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();a.out.write_text(json.dumps(profile(a.rom,a.elf,a.dll),indent=2)+'\n')
