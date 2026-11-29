#!/usr/bin/env python3
"""Real mGBA controller-only Turbo pause/menu/resume display scaling checks."""
import argparse,json
from pathlib import Path
from verify_mgba_render_presets import select
from verify_mgba_timing import symbols
from private_mgba_all32x_smoke import Emulator,KEY_A,KEY_START
p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--preset',type=int,choices=(3,4,5),default=3);a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
sym=symbols(a.elf);e=Emulator(a.dll,a.rom);rows=[]
def check(name,expected):
    # Affine coefficient registers are write-only on GBA; bus reads are not proof.
    half=e.read32(sym['g_present_half'])
    assert half==expected,(name,half,expected)
    # Compare the central 3D view in the real LCD output; HUD is sprite-based
    # and should remain independently drawn at full resolution.
    import numpy as np
    img=np.ctypeslib.as_array(e.screen).reshape(160,240)
    region=img[82:112,40:200] if name=='recovered' else img[48:112,40:200] # exclude independent RECOVERED HUD sprite
    equal=float(np.mean(region[::2]==region[1::2]))
    e.capture(a.out/(name+'.png'));
    if expected: assert equal>0.95,(name,equal)
    rows.append(dict(stage=name,half=half,lcd_pair_match=equal,errors=e.errors));assert not e.errors
try:
    select(e,a.preset,1,sym);e.run(240,KEY_A);check('turbo-driving',1)
    e.tap(KEY_START);check('pause',0)
    e.tap(KEY_A);e.run(60,KEY_A);check('resumed',1)
    e.tap(KEY_START);check('paused-again',0)
    from private_mgba_all32x_smoke import KEY_RIGHT
    e.tap(128);e.tap(KEY_A);e.run(220,KEY_A);check('recovered',1)
finally:e.close()
(a.out/'results.json').write_text(json.dumps(rows,indent=2)+'\n');print(rows)
