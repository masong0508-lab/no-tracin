#!/usr/bin/env python3
"""Read-only controller smoke of all three donor road studies."""
import argparse,json,math
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import tap,A,START,RIGHT,byte

def main():
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--vehicle',type=int,choices=range(4),default=0);p.add_argument('--preset',type=int,choices=range(5),default=0);p.add_argument('--road-only',action='store_true');a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    sy=symbols(a.elf);rows=[]
    for slot in range(3):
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
            assert e.read32(sy['g_track'])==sy['g_tracks']+3*68
            for _ in range(4):
                if e.read32(sy['g_track'])==sy['g_tracks']+8*68:break
                tap(e,256)
            assert e.read32(sy['g_track'])==sy['g_tracks']+8*68,(slot,'RD selection',hex(e.read32(sy['g_track'])))
            for want in range(1,slot+1):
                for _ in range(4):
                    if e.read32(sy['g_track'])==sy['g_tracks']+(8+want)*68:break
                    tap(e,RIGHT)
                assert e.read32(sy['g_track'])==sy['g_tracks']+(8+want)*68
            if 'rd_vehicle_kind' in sy:
                for _ in range(a.vehicle):tap(e,4|128)
                assert byte(e,sy['rd_vehicle_kind'])==a.vehicle
            if a.road_only and byte(e,sy['rd_scene_enabled']):tap(e,4)
            assert byte(e,sy['rd_scene_enabled'])==int(not a.road_only)
            e.capture(a.out/f'rd{slot}-menu.png');e.run(24,A);e.run(200)
            r=sy['g_race'];c=sy['g_car'];g=sy['g_frames']
            assert e.read32(r+4)==8+slot and e.read32(r)==1
            def pos():return [s32(e.read32(c+i*4))/256 for i in range(3)]
            x0=pos();f0=e.read32(g);t0=e.read32(r+32)
            e.capture(a.out/f'rd{slot}-spawn.png');e.run(180,A);x1=pos();e.capture(a.out/f'rd{slot}-drive180.png');e.run(300,A);x2=pos();e.capture(a.out/f'rd{slot}-drive480.png')
            f1=e.read32(g);t1=e.read32(r+32)
            assert e.errors==0 and math.dist(x0,x1)>30 and f1>f0 and t1>t0,(slot,x0,x1,x2,e.errors,f1-f0,t1-t0)
            rows.append(dict(slot=slot,vehicle=a.vehicle,preset=a.preset,road_only=a.road_only,spawn=x0,drive180=x1,drive480=x2,frames=f1-f0,ticks=t1-t0,fps=round((f1-f0)*59.7275/480,2),errors=e.errors));print(rows[-1],flush=True)
        finally:e.close()
    (a.out/'smoke.json').write_text(json.dumps(rows,indent=2)+'\n')
if __name__=='__main__':main()
