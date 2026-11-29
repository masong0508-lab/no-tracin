#!/usr/bin/env python3
"""Real controller-only Highland soft-body grid and driving witness."""
import sys,json,argparse,hashlib,struct
from pathlib import Path
from test_mgba_race_classes import choose,A
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from export_vrd32x_sh2_scene import ROM_SHA256
from vrd32x_native_routes import native_to_gba

def expected_grid(donor,kind,slot=3):
 raw=donor.read_bytes();assert hashlib.sha256(raw).hexdigest()==ROM_SHA256
 table=struct.unpack_from('>I',raw,0x1382ba+4*kind)[0]-0x800000
 pose=struct.unpack_from('>I',raw,table+4*slot)[0]-0x800000
 x,y,z,yaw=struct.unpack_from('>hhhH',raw,pose)
 return native_to_gba(x),native_to_gba(z)

def main():
 p=argparse.ArgumentParser();[p.add_argument('--'+k,type=Path,required=True) for k in ('rom','elf','dll')];p.add_argument('--donor',type=Path);p.add_argument('--assert-exact',action='store_true');p.add_argument('--kind',type=int,choices=range(3),default=0);a=p.parse_args()
 sy=symbols(a.elf);e=Emulator(a.dll,a.rom)
 try:
  choose(e,sy,a.kind,3,False,True);e.run(24,A);e.run(120);c=sy['g_car'];r=sy['g_race'];rows=[]
  for t in range(0,600,30):
   pos=[s32(e.read32(c+i*4))/256 for i in range(3)]; rows.append(dict(t=t,p=pos,up=s32(e.read32(sy['ax_u']+4)),wheels=s32(e.read32(sy['wheels_off'])),progress=s32(e.read32(r+12)),grid=e.read32(sy['source_absolute_grid']),speed=sum((s32(e.read32(c+12+4*k))/256)**2 for k in range(3))**.5));e.run(30,A)
  print(json.dumps(rows,indent=2));print('errors',e.errors)
  assert e.errors==0
  if a.assert_exact:
   assert rows[0]['grid']==1, 'source stationary grid not selected'
   assert a.donor is not None, '--assert-exact requires original donor'
   expected=expected_grid(a.donor,a.kind);actual=(rows[0]['p'][0],rows[0]['p'][2]);print('expected source class pose',expected,'actual',actual)
   assert actual==expected, 'wrong stationary player pose'
   assert rows[0]['up']>15500, 'inverted or unstable spawn'
   assert rows[-1]['progress']>rows[0]['progress']+100, 'no driving progress'
   assert all(v['wheels']==0 for v in rows), 'detached wheels'
 finally:e.close()
if __name__=='__main__':main()
