#!/usr/bin/env python3
"""Execute standalone test ROM in mGBA; read its test counters only."""
import argparse,json
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols
p=argparse.ArgumentParser();p.add_argument('--elf',type=Path,required=True);p.add_argument('--rom',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();base=symbols(a.elf)['arm_test'];e=Emulator(a.dll,a.rom)
try:
 for i in range(800):
  e.run(10);v=[e.read32(base+j*4) for j in range(6)]
  if v[0] not in (0,1):break
 row=dict(status=hex(v[0]),unsigned_divisions=v[1],signed_divisions=v[2],raster_cases=v[3],failed_case=v[4],failed_offset=v[5],video_frames=(i+1)*10,emulator_errors=e.errors)
 print(row);a.out.write_text(json.dumps(row,indent=2)+'\n');assert v[:4]==[0x600d,30000,30000,4096] and not e.errors
finally:e.close()
