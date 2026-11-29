#!/usr/bin/env python3
"""Controller-only mGBA coverage of garage selection, driving and cancel."""
import argparse,json,math,shutil,ctypes as C
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
A,B,START,RIGHT,LEFT,UP,DOWN=1,2,8,16,32,64,128

def test(a):
    sy=symbols(a.elf);out=a.out;out.mkdir(exist_ok=True,parents=True);rows=[]
    rom=out/'test.gba';shutil.copyfile(a.rom,rom)
    save=rom.with_suffix('.sav');save.unlink(missing_ok=True)
    def choice(e):
        addr=sy['g_stunt_vehicle'];return (e.read32(addr&~3)>>((addr&3)*8))&255
    def pose(e):return tuple(s32(e.read32(sy['g_car']+k)) for k in (0,4,8))
    def tap(e,key):e.run(12,key);e.run(40)
    def city_menu(e):
        e.run(180);tap(e,START);tap(e,DOWN);tap(e,DOWN);tap(e,A)
        assert e.read32(sy['g_track'])==0, 'garage should be in city context'
    def pause_garage(e):
        tap(e,START);tap(e,UP);tap(e,UP);tap(e,A)
    def with_save():
        e=Emulator(a.dll,rom)
        e.dll.mCoreAutoloadSave.argtypes=[C.c_void_p]
        e.dll.mCoreAutoloadSave.restype=C.c_bool
        assert e.dll.mCoreAutoloadSave(e.ptr), 'mGBA could not attach save file'
        e._fn('reset',None)(e.ptr)
        return e
    e=with_save()
    try:
        city_menu(e);assert choice(e)==0
        e.capture(out/'menu-0.png')
        for k in range(1,4):
            tap(e,RIGHT);assert choice(e)==k,(k,choice(e));e.capture(out/f'menu-{k}.png')
        tap(e,B);assert choice(e)==0 and e.read32(sy['g_track'])!=0,'cancel restores choice and title backdrop'
        tap(e,A);assert e.read32(sy['g_track'])==0
        for k in range(4):
            if k:
                pause_garage(e);before=pose(e);tap(e,RIGHT);assert choice(e)==k,(k,choice(e));tap(e,A)
                assert choice(e)==k
                assert math.dist(before,pose(e))<160*256,(k,before,pose(e))
            else:tap(e,A)
            e.run(220,0);before=pose(e);d0=e.read32(sy['g_frames'])
            e.run(180,A);after=pose(e);draws=e.read32(sy['g_frames'])-d0
            assert draws>5 and math.dist(before,after)>5*256 and e.read32(sy['g_track'])==0 and e.errors==0,(k,before,after,draws,e.errors)
            e.capture(out/f'driving-{k}.png');rows.append(dict(car=k,draws=draws,before=before,after=after,errors=e.errors));print(rows[-1],flush=True)
            e.run(180,B)
        pause_garage(e);before=choice(e);tap(e,RIGHT);assert choice(e)==0;tap(e,B);assert choice(e)==before;tap(e,B);e.run(30)
        assert e.errors==0
    finally:e.close()
    e=with_save()
    try:
        city_menu(e);assert choice(e)==3,(choice(e),'saved preference not restored');e.capture(out/'saved-prototype.png');assert e.errors==0
    finally:e.close()
    (out/'garage-test.json').write_text(json.dumps(dict(vehicles=rows,cancel_entry=True,cancel_pause=True,in_place_switch=True,saved_preference=True,controller_only=True),indent=2)+'\n')
    rom.unlink(missing_ok=True);save.unlink(missing_ok=True)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--elf',type=Path,required=True);p.add_argument('--dll',type=Path,required=True);p.add_argument('--out',type=Path,required=True);test(p.parse_args())
