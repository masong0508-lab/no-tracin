#!/usr/bin/env python3
"""Read-only GBA telemetry + controller-input feedback, real mGBA.
No guest RAM writes, no warp/cheats. This is an automated driver, not Sega AI.
"""
import argparse,bisect,ctypes,json,math,re
from pathlib import Path
from private_mgba_all32x_smoke import Emulator,KEY_A,KEY_START,KEY_RIGHT
from verify_mgba_timing import symbols,s32
KEY_B=2;KEY_LEFT=32

def read_routes(data):
 text=(data/'vrd32x_study_tracks.h').read_text()
 for slot in range(5):
  block=re.search(r'vrd_study_'+str(slot)+r'_pts\[\d+\] = \{(.*?)\n\};',text,re.S).group(1)
  yield [[int(x) for x in row.split(',')] for row in re.findall(r'\{([^}]+)\}',block)]

def drive(slot,rom,lib,sym,data,out,maximum,trace=False,preset=0):
 pts=list(read_routes(data))[slot];starts=[p[6] for p in pts];lap=starts[-1]+pts[-1][5]
 e=Emulator(lib,rom);rc=sym['g_race'];car=sym['g_car'];draw=sym['g_frames'];origin=sym['source_origin']
 try:
  from verify_mgba_render_presets import select
  select(e,preset,slot,sym)
  # Advance countdown. Use only real button input, then follow the recovered centerline.
  e.run(180,KEY_A)
  o=e.read32(origin);lastlap=0;lastkey=0;last_draw=-1;frames=0;furthest=-10000
  gate_prev=-1;last_d=None
  for f in range(maximum):
   n=e.read32(draw)
   if n!=last_draw:
    last_draw=n;state=e.read32(rc+84);laps=e.read32(rc+24)
    if state or laps>=3:break
    x,y,z=(s32(e.read32(car+i))/256 for i in (0,4,8));vx,vz=(s32(e.read32(car+i)) for i in (12,20));speed=math.hypot(vx,vz)
    yaw=e.read32(car+24)&65535;yawv=s32(e.read32(car+208));d=(s32(e.read32(rc+16))+o)%lap
    if trace:
     ng=e.read32(sym['source_next_gate']);progress=s32(e.read32(rc+12));rd=s32(e.read32(rc+16))
     if ng!=gate_prev or (last_d is not None and rd<500 and last_d>lap-500):
      print('GATE TRACE',slot,'lap',laps,'expected',ng,'actual route',rd,'earned',progress,'tick',e.read32(rc+32),'xyz',round(x,1),round(y,1),round(z,1),flush=True)
      gate_prev=ng
     last_d=rd
    seg=max(0,bisect.bisect_right(starts,d)-1)
    # More look-ahead and damping than the per-physics-tick host driver,
    # because GBA inputs are sampled on a slow rendered frame.
    target=(d+130+speed/16)%lap;j=max(0,bisect.bisect_right(starts,target)-1);p=pts[j];a=target-p[6];ax=p[0]+p[3]*a/16384;az=p[1]+p[4]*a/16384
    err=(round(math.atan2(ax-x,az-z)*65536/math.tau)-yaw+32768)%65536-32768
    steer=err-yawv*9
    vword=e.read32(sym['line_speed']+(seg//2)*4);corner=(vword>>(16*(seg&1)))&65535
    limit=min(1750,corner);limit=min(limit,1100) if abs(err)>4000 else limit
    keys=KEY_A if speed<limit else KEY_B if speed>limit+150 else 0
    if steer>500:keys|=KEY_RIGHT
    elif steer<-500:keys|=KEY_LEFT
    lastkey=keys;furthest=max(furthest,s32(e.read32(rc+12)))
    if laps!=lastlap:
     lastlap=laps;e.capture(out/f'slot{slot}-lap{laps}.png');print('LAP',slot,laps,'video',f,'ticks',e.read32(rc+32),flush=True)
   e.run(1,lastkey);frames=f+1
   if f%3600==3599:print('DRIVE',slot,f,'laps',e.read32(rc+24),'progress',s32(e.read32(rc+12)),'ticks',e.read32(rc+32),flush=True)
  row=dict(slot=slot,video_frames=frames,lap=e.read32(rc+24),state=e.read32(rc+84),race_ticks=e.read32(rc+32),furthest=furthest,position=e.read32(rc+80),errors=e.errors)
  e.capture(out/f'slot{slot}-end.png');return row
 finally:e.close()
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--slots',default='0,1,2,3,4');p.add_argument('--maximum',type=int,default=36000);p.add_argument('--trace',action='store_true');p.add_argument('--preset',type=int,choices=range(4),default=0);a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True);rows=[]
 for slot in map(int,a.slots.split(',')):
  r=drive(slot,a.rom,a.dll,symbols(a.elf),a.data,a.out,a.maximum,a.trace,a.preset);rows.append(r);print(r,flush=True);(a.out/'route_drive.json').write_text(json.dumps(rows,indent=2)+'\n')
