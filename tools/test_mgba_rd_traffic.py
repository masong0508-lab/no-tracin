#!/usr/bin/env python3
"""Read-only controller smoke of all three donor road studies."""
import argparse,json,math
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import tap,A,START,RIGHT,byte,half
import hashlib

def main():
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--vehicle',type=int,choices=range(4),default=0);p.add_argument('--preset',type=int,choices=range(6),default=0);p.add_argument('--road-only',action='store_true');p.add_argument('--data',type=Path,required=True);a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    sy=symbols(a.elf);rows=[];palette=json.loads((a.data/'racedrivin_materials.json').read_text())['gba_rgb555'];seeds=json.loads((a.data/'racedrivin_scene_runtime.json').read_text())['traffic_records']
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
            n=byte(e,sy['rd_traffic_active_count']);assert n==(0 if a.road_only else 12 if slot==0 else 1),(slot,n)
            def actors():
                return [dict(xyz=[s32(e.read32(sy['rd_traffic_state']+36*i+k*4))/256 for k in range(3)],model=byte(e,sy['rd_traffic_state']+36*i+23),route=byte(e,sy['rd_traffic_state']+36*i+22),section=half(e,sy['rd_traffic_state']+36*i+18),phase=half(e,sy['rd_traffic_state']+36*i+20)) for i in range(n)]
            actors0=actors()
            if n==12:assert [t['model'] for t in actors0]==[t[0] for t in seeds]
            assert len(set(tuple(t['xyz']) for t in actors0))==n
            assert all(half(e,0x05000000+2*(176+i))==v for i,v in enumerate(palette)),(slot,'native palette')
            x0=pos();f0=e.read32(g);t0=e.read32(r+32)
            e.capture(a.out/f'rd{slot}-spawn.png');e.run(180,A);x1=pos();e.capture(a.out/f'rd{slot}-drive180.png');e.run(300,A);x2=pos();e.capture(a.out/f'rd{slot}-drive480.png')
            f1=e.read32(g);t1=e.read32(r+32);actors1=actors();assert all(math.dist(t['xyz'],u['xyz'])>10 for t,u in zip(actors0,actors1)),(slot,'traffic not moving',actors0,actors1)
            assert e.errors==0 and math.dist(x0,x1)>30 and f1>f0 and t1>t0,(slot,x0,x1,x2,e.errors,f1-f0,t1-t0)
            rows.append(dict(rom_sha256=hashlib.sha256(a.rom.read_bytes()).hexdigest(),slot=slot,actors=n,actors_before=actors0,actors_after=actors1,source_palette_words=16,vehicle=a.vehicle,preset=a.preset,road_only=a.road_only,spawn=x0,drive180=x1,drive480=x2,frames=f1-f0,ticks=t1-t0,fps=round((f1-f0)*59.7275/480,2),errors=e.errors));print({k:v for k,v in rows[-1].items() if k not in ('actors_before','actors_after')},flush=True)
        finally:e.close()
    (a.out/'smoke.json').write_text(json.dumps(rows,indent=2)+'\n')
if __name__=='__main__':main()
