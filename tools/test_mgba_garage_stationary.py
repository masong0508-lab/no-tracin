#!/usr/bin/env python3
"""Separate stationary garage switch from crash recovery and driving traces."""
import argparse,json,math,shutil,ctypes as C
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import byte
p=argparse.ArgumentParser()
for k in ('rom','elf','dll','out'):p.add_argument('--'+k,required=True,type=Path)
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True);sy=symbols(a.elf);rows=[]
for want in range(4):
 e=Emulator(a.dll,a.rom)
 try:
  def tap(k):e.run(12,k);e.run(40)
  def pose():return tuple(s32(e.read32(sy['g_car']+k)) for k in (0,4,8))
  def choice():return byte(e,sy['g_stunt_vehicle'])
  e.run(180);tap(8);tap(128);tap(128);tap(1);assert e.read32(sy['g_track'])==0;tap(1);e.run(220)
  before=pose();assert e.read32(sy['g_car']+56)==0
  tap(8);tap(64);tap(64);tap(1)
  for _ in range((want-choice())%4):tap(16)
  assert choice()==want;tap(1);after=pose();assert math.dist(before,after)<160*256 and e.read32(sy['g_car']+56)==0
  e.run(180,1);end=pose();assert math.dist(end,after)>5*256 and e.errors==0
  rows.append(dict(car=want,before=before,after=after,drive=end,errors=e.errors));e.capture(a.out/f'car-{want}.png');print(rows[-1],flush=True)
 finally:e.close()
(a.out/'stationary-garage.json').write_text(json.dumps(rows,indent=2)+'\n');print('PASS: four independent stationary switches and controller drives')
