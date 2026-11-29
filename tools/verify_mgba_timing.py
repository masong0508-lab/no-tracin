#!/usr/bin/env python3
"""Read-only emulator telemetry; sample real rendered frames and race ticks."""
import argparse,ctypes,json,subprocess
from pathlib import Path
from private_mgba_all32x_smoke import Emulator,KEY_START,KEY_A,KEY_RIGHT
KEY_LEFT=32

def symbols(elf):
    return {line.split()[2]:int(line.split()[0],16) for line in subprocess.check_output(['nm',str(elf)],text=True).splitlines() if len(line.split())==3}
def s32(v):return ctypes.c_int32(v).value

def verify(rom,lib,draw,race,out,stress):
    out.mkdir(parents=True,exist_ok=True); rows=[]
    for slot in range(5):
        e=Emulator(lib,rom)
        try:
            e.run(180);e.run(12,KEY_START);e.run(60);e.run(12,KEY_A);e.run(80)
            for i in range(slot):e.tap(KEY_RIGHT)
            e.capture(out/f'slot{slot}-preview.png')
            e.run(12,KEY_A);e.run(45)
            assert e.read32(race+4)==3+slot
            d0=e.read32(draw);t0=e.read32(race+32);p0=s32(e.read32(race+12))
            e.run(760,KEY_A)
            df=e.read32(draw)-d0;dt=e.read32(race+32)-t0;p1=s32(e.read32(race+12))
            assert df>0 and dt>0 and p1>p0 and e.errors==0
            e.capture(out/f'slot{slot}-driving.png')
            row=dict(slot=slot,video_frames=760,rendered_frames=df,render_fps=round(df*59.7275/760,4),race_ticks_after_countdown=dt,progress_delta=p1-p0,errors=e.errors)
            if stress:
                # No guest writes. Hold acceleration and deliberately make
                # sustained steering errors in both directions.
                e.run(200,KEY_A|KEY_LEFT);e.run(220,KEY_A);e.run(200,KEY_A|KEY_RIGHT);e.run(420,KEY_A)
                assert e.errors==0 and e.read32(race+4)==slot+3 and e.read32(draw)>d0+df
                e.capture(out/f'slot{slot}-stress.png');row['additional_steering_video_frames']=1040;row['stress_errors']=e.errors
            rows.append(row);print(row,flush=True)
        finally:e.close()
    (out/'timing.json').write_text(json.dumps(rows,indent=2)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--elf',type=Path);p.add_argument('--draw-address',type=lambda s:int(s,0));p.add_argument('--race-address',type=lambda s:int(s,0));p.add_argument('--out',type=Path,required=True);p.add_argument('--stress',action='store_true');a=p.parse_args()
    sy=symbols(a.elf) if a.elf else {};verify(a.rom,a.dll,a.draw_address or sy['g_frames'],a.race_address or sy['g_race'],a.out,a.stress)
