#!/usr/bin/env python3
"""Read-only mGBA benchmark of actual menu-selectable 32X render presets."""
import argparse,json
from pathlib import Path
from private_mgba_all32x_smoke import Emulator,KEY_START,KEY_A,KEY_RIGHT
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import tap,byte
KEY_UP,KEY_DOWN,KEY_B=64,128,2

def select(e,preset,slot,sym):
    e.run(180);tap(e,KEY_START)
    if preset:
        tap(e,KEY_UP);tap(e,KEY_UP);tap(e,KEY_A)
        for _ in range(3):e.tap(KEY_DOWN)
        for _ in range(preset):e.tap(KEY_RIGHT)
        assert byte(e,sym['g_opt']+16)==preset, 'option selection failed'
        e.tap(KEY_B);tap(e,KEY_DOWN);tap(e,KEY_DOWN)
    tap(e,KEY_A)
    for wanted in range(1,slot+1):
        for retry in range(5):
            if e.read32(sym['g_track'])==sym['g_tracks']+(3+wanted)*68:break
            tap(e,KEY_RIGHT)
        assert e.read32(sym['g_track'])==sym['g_tracks']+(3+wanted)*68
    e.run(24,KEY_A);e.run(120)
    assert e.read32(sym['g_race']+4)==slot+3, (slot,e.read32(sym['g_race']+4))
    assert byte(e,sym['g_opt']+16)==preset
    assert e.read32(sym['r_far'])==(1200,960,720,560,1200,400)[preset]

def verify(a):
    sym=symbols(a.elf);out=a.out;out.mkdir(parents=True,exist_ok=True);rows=[]
    for preset in map(int,a.presets.split(',')):
        for slot in range(5):
            e=Emulator(a.dll,a.rom)
            try:
                select(e,preset,slot,sym);draw=sym['g_frames'];race=sym['g_race']
                d0=e.read32(draw);t0=e.read32(race+32);p0=s32(e.read32(race+12));e.run(760,KEY_A)
                df=e.read32(draw)-d0;dt=e.read32(race+32)-t0;dp=s32(e.read32(race+12))-p0
                assert df>0 and dt>0 and dp>0 and e.errors==0
                e.capture(out/f'preset{preset}-slot{slot}.png')
                row=dict(preset=preset,slot=slot,video_frames=760,rendered_frames=df,render_fps=round(df*59.7275/760,4),race_ticks=dt,progress_delta=dp,far=e.read32(sym['r_far']),errors=e.errors)
                rows.append(row);print(row,flush=True)
                (out/'presets.json').write_text(json.dumps(rows,indent=2)+'\n')
            finally:e.close()
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--presets',default='0,1,2,3');verify(p.parse_args())
