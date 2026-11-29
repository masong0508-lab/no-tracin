#!/usr/bin/env python3
"""Read-only loop practice probes; not an automated loop completion assertion."""
import argparse,json,math
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import tap,A,START,RIGHT,UP,half

def main():
    p=argparse.ArgumentParser()
    for key in ('rom','elf','dll','out'):p.add_argument('--'+key,type=Path,required=True)
    a=p.parse_args();a.out.mkdir(exist_ok=True,parents=True);sy=symbols(a.elf);summary=[]
    for slot in (0,1):
        e=Emulator(a.dll,a.rom)
        try:
            e.run(180);tap(e,START);tap(e,A)
            for _ in range(4):
                if e.read32(sy['g_track'])==sy['g_tracks']+8*68:break
                tap(e,256)
            if slot:tap(e,RIGHT)
            assert e.read32(sy['g_track'])==sy['g_tracks']+(8+slot)*68
            tap(e,UP);assert (e.read32(sy['rd_practice']&~3)>>(8*(sy['rd_practice']&3)))&255
            e.run(24,A);e.run(200)
            c=sy['g_car'];rows=[];high=-1e9
            for i in range(0,451,5):
                e.run(5,A|(256 if 165<=i<255 else 0));p0=[s32(e.read32(c+k*4))/256 for k in range(3)];vel=[s32(e.read32(c+k*4))/256 for k in range(3,6)];up=[s32(e.read32(sy['ax_u']+4*k)) for k in range(3)];load=[s32(e.read32(sy['hub_load']+4*k)) for k in range(4)]
                rows.append(dict(frame=i,position=p0,speed=math.sqrt(sum(v*v for v in vel)),up=up,loads=load));
                if p0[1]>high:high=p0[1];e.capture(a.out/f'rd{slot}-peak.png')
            assert e.errors==0
            (a.out/f'rd{slot}-telemetry.json').write_text(json.dumps(rows,indent=2)+'\n')
            result=dict(slot=slot,peak_height=high,lowest_up_y=min(r['up'][1] for r in rows),max_speed=max(r['speed'] for r in rows),errors=e.errors)
            summary.append(result);print(result,flush=True)
        finally:e.close()
    (a.out/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
if __name__=='__main__':main()
