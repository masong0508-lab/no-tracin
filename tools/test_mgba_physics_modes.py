#!/usr/bin/env python3
"""Controller-only tests: mode choice, donor drivetrain progress, saved option."""
import argparse, json, math, ctypes as C, shutil
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import tap,byte,A,B,START,RIGHT,LEFT,UP,DOWN

def select(e,sy,mode,preset=3):
    e.run(180);tap(e,START);tap(e,UP);tap(e,UP);tap(e,A)
    e.tap(DOWN);e.tap(DOWN)
    current=byte(e,sy['g_opt']+15)
    for _ in range((mode-current)%3):e.tap(RIGHT)
    assert byte(e,sy['g_opt']+15)==mode,(mode,byte(e,sy['g_opt']+15))
    e.tap(DOWN)
    for _ in range((preset-byte(e,sy['g_opt']+16))%5):e.tap(RIGHT)
    assert byte(e,sy['g_opt']+16)==preset

def drive(args,mode,slot):
    sy=symbols(args.elf);e=Emulator(args.dll,args.rom)
    try:
        select(e,sy,mode);e.capture(args.out/f'mode-{mode}-options.png')
        e.tap(B);tap(e,DOWN);tap(e,DOWN);tap(e,A)
        for _ in range(4):
            if e.read32(sy['g_track'])==sy['g_tracks']+8*68:break
            tap(e,256)
        assert e.read32(sy['g_track'])==sy['g_tracks']+8*68
        for _ in range(slot):tap(e,RIGHT)
        assert e.read32(sy['g_track'])==sy['g_tracks']+(8+slot)*68
        e.run(24,A);e.run(200)
        c=sy['g_car'];f=sy['g_frames'];r=sy['g_race'];q=sy['rd_classic_steps']
        def pos():return [s32(e.read32(c+i*4))/256 for i in range(3)]
        def speed():return math.sqrt(sum((s32(e.read32(c+12+4*i))/256)**2 for i in range(3)))
        def state():return [s32(e.read32(sy['rd_classic_state']+4*i)) for i in range(4)]
        p0=pos();f0=e.read32(f);t0=e.read32(r+32);q0=e.read32(q);e.run(240,A)
        p1=pos();s1=speed();g1=state();e.capture(args.out/f'mode-{mode}-slot-{slot}-drive.png')
        e.run(60,B);s2=speed();brake_state=state();e.run(24,A|LEFT);g2=state();e.run(24,A|RIGHT);g3=state();e.run(30,0);q1=e.read32(q)
        assert e.errors==0 and e.read32(sy['car_motion_profile'])==mode and math.dist(p0,p1)>15 and e.read32(f)>f0
        if mode==2:
            assert q1>q0 and 1<=g1[2]<=4 and 900<=g1[1]<=8000 and g2[3]<0 and g3[3]>0 and s2<s1,(q0,q1,g1,g2,g3,s1,s2,brake_state)
        else:assert q1==q0,(mode,q1,q0)
        row=dict(mode=mode,slot=slot,travel=math.dist(p0,p1),speed_after_throttle=s1,speed_after_brake=s2,drive_state=g1,brake_state=brake_state,left_state=g2,right_state=g3,classic_steps=q1-q0,fps=round((e.read32(f)-f0)*59.7275/378,2),race_ticks=e.read32(r+32)-t0,errors=e.errors)
        print(row,flush=True);return row
    finally:e.close()

def save_test(args):
    sy=symbols(args.elf);live=args.out/'profile-persistence.gba';shutil.copyfile(args.rom,live);save=live.with_suffix('.sav');save.unlink(missing_ok=True)
    def open_save():
        e=Emulator(args.dll,live);e.dll.mCoreAutoloadSave.argtypes=[C.c_void_p];e.dll.mCoreAutoloadSave.restype=C.c_bool
        assert e.dll.mCoreAutoloadSave(e.ptr);e._fn('reset',None)(e.ptr);return e
    e=open_save()
    try:select(e,sy,2);e.tap(B);e.run(90)
    finally:e.close()
    e=open_save()
    try:e.run(180);assert byte(e,sy['g_opt']+15)==2 and e.read32(sy['car_motion_profile'])==2;print('PASS saved RD CLASSIC mode persisted across reset',flush=True)
    finally:e.close()
    live.unlink(missing_ok=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();
    for k in ('rom','elf','dll','out'):p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--cases',default='0:0,1:0,2:0,2:1,2:2');a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    rows=[]
    for case in a.cases.split(','):
        m,s=map(int,case.split(':'));rows.append(drive(a,m,s));(a.out/'physics-modes.json').write_text(json.dumps(rows,indent=2)+'\n')
    save_test(a)
