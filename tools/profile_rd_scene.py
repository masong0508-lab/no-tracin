#!/usr/bin/env python3
"""Controller-only scene phase profiling; no guest-memory writes."""
import argparse, json, math, statistics, hashlib
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import tap,A,START,RIGHT,byte

def main():
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--preset',type=int,default=3);p.add_argument('--slots',type=int,nargs='+',default=[0,1,2]);p.add_argument('--frames',type=int,default=480);a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    sy=symbols(a.elf);rows=[]
    for slot in a.slots:
        e=Emulator(a.dll,a.rom)
        try:
            e.run(180);tap(e,START)
            if a.preset:
                tap(e,64);tap(e,64);tap(e,A)
                for _ in range(3):e.tap(128)
                for _ in range(a.preset):e.tap(RIGHT)
                assert byte(e,sy['g_opt']+16)==a.preset
                e.tap(2);tap(e,128);tap(e,128)
            tap(e,A)
            for _ in range(4):
                if e.read32(sy['g_track'])==sy['g_tracks']+8*68:break
                tap(e,256)
            for want in range(1,slot+1):
                for _ in range(4):
                    if e.read32(sy['g_track'])==sy['g_tracks']+(8+want)*68:break
                    tap(e,RIGHT)
            assert e.read32(sy['g_track'])==sy['g_tracks']+(8+slot)*68
            e.run(24,A);e.run(200);c=sy['g_car'];g=sy['g_frames'];r=sy['g_race'];perf=sy['g_perf']
            assert e.read32(r+4)==8+slot and e.read32(r)==1
            def pos():return [s32(e.read32(c+i*4))/256 for i in range(3)]
            def actors():return [tuple(e.read32(sy['rd_traffic_state']+36*i+k*4) for k in range(9)) for i in range(byte(e,sy['rd_traffic_active_count']))]
            f0=e.read32(g);t0=e.read32(r+32);start=pos();last=f0;ph=[];e.capture(a.out/f'rd{slot}-start.png')
            for _ in range(a.frames):
                e.run(1,A);now=e.read32(g)
                if now!=last:
                    v=[e.read32(perf+4*k) for k in range(9)];ph.append([v[0]]+[v[k]-v[k-1] for k in range(1,8)]+[v[8]])
                last=now
            e.capture(a.out/f'rd{slot}-end.png');end=pos();n=e.read32(g)-f0
            assert n>0 and e.errors==0 and math.dist(start,end)>30
            row=dict(slot=slot,preset=a.preset,frames=n,fps=round(n*59.7275/a.frames,2),ticks=e.read32(r+32)-t0,start=start,end=end,actors=actors(),mean_cycles=[round(statistics.mean(x[k] for x in ph)) for k in range(9)],median_cycles=[round(statistics.median(x[k] for x in ph)) for k in range(9)],errors=e.errors,rom_sha256=hashlib.sha256(a.rom.read_bytes()).hexdigest());rows.append(row);print({k:v for k,v in row.items() if k!='actors'},flush=True)
        finally:e.close()
    (a.out/'profile.json').write_text(json.dumps(rows,indent=2)+'\n')
if __name__=='__main__':main()
