#!/usr/bin/env python3
"""Controller-only editor and loop playthrough, read-only RAM telemetry."""
import argparse,ctypes as C,json,shutil,math
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
A,B,SELECT,START,RIGHT,LEFT,UP,DOWN,R,L=1,2,4,8,16,32,64,128,256,512

def main(a):
    a.out.mkdir(parents=True,exist_ok=True)
    sy=symbols(a.elf);game=sy['g_car'];ed=sy['ed'];cnt=sy['item_count'];arr=sy['items'];hist=sy['hist_pos'];loop=sy['the_loop'];rows=[]
    testrom=a.out/'editor-test.gba';shutil.copyfile(a.rom,testrom);save=testrom.with_suffix('.sav');save.unlink(missing_ok=True)
    def boot():
        e=Emulator(a.dll,testrom)
        e.dll.mCoreAutoloadSave.argtypes=[C.c_void_p];e.dll.mCoreAutoloadSave.restype=C.c_bool
        assert e.dll.mCoreAutoloadSave(e.ptr);e._fn('reset',None)(e.ptr);return e
    def tap(e,key):e.run(14,key);e.run(38)
    def choose(e,n):
        for _ in range(n):tap(e,DOWN)
        tap(e,A)
    def open_editor(e):
        e.run(180);tap(e,START);choose(e,3);e.run(120);assert e.read32(sy['g_track'])==0
    def count(e,n,label):
        actual=e.read32(cnt);assert actual==n,(label,actual,n,e.read32(hist));rows.append(dict(action=label,items=n))
    def pos(e):return [s32(e.read32(game+k)) for k in (0,4,8)]
    def editor_menu(e,n):tap(e,START);choose(e,n)
    e=boot()
    try:
        open_editor(e);e.capture(a.out/'editor-initial.png');count(e,0,'initial empty map')
        tap(e,A);count(e,1,'place ramp');v=e.read32(arr)
        tap(e,A);count(e,0,'pick up');tap(e,B);count(e,1,'cancel move');assert e.read32(arr)==v
        tap(e,SELECT|L);count(e,0,'undo');tap(e,SELECT|R);count(e,1,'redo')
        tap(e,SELECT|START);assert e.read32(ed+52)==1,'stamp mode'
        e.run(34,RIGHT);e.run(40);tap(e,A);count(e,2,'copy stamp');assert e.read32(arr+4)!=v
        tap(e,SELECT|L);count(e,1,'undo stamp');tap(e,SELECT|R);count(e,2,'redo stamp')
        # catalog: ramps, seventh item STEEP DROP, stamps it. Select a new clear spot.
        editor_menu(e,2);choose(e,0);choose(e,6);assert e.read32(ed+12)==14
        e.run(45,RIGHT);e.run(60);tap(e,A);count(e,3,'place steep drop');assert (e.read32(arr+8)>>20)&15==14
        # Plan view with the grid, real footprint and object catalog selected.
        editor_menu(e,4);choose(e,1);assert e.read32(ed+56)==1;e.run(60);e.capture(a.out/'editor-plan.png')
        editor_menu(e,5);choose(e,0);e.run(80);assert e.read32(ed+64)==0,'save did not mark clean';count(e,3,'save map A')
        editor_menu(e,7);choose(e,1);count(e,0,'clear');tap(e,SELECT|L);count(e,3,'undo clear');assert e.read32(ed+64)==0
        e.capture(a.out/'editor-restored.png');assert e.errors==0
    finally:e.close()
    e=boot()
    try:
        open_editor(e);count(e,3,'reboot saved map');assert (e.read32(arr+8)>>20)&15==14
        # Map remains loaded; test drive using a clear stock location.
        editor_menu(e,4);choose(e,7);choose(e,0) # loop approach; next move back for run-up
        e.run(50,DOWN);e.run(60);e.capture(a.out/'loop-runup-editor.png')
        editor_menu(e,1);e.run(100);assert e.read32(sy['g_edit_testing'])==1, 'test drive did not begin'
        start=pos(e);e.run(120,A);end=pos(e);assert math.dist(start,end)>100*256 and e.errors==0
        e.capture(a.out/'editor-test-drive.png')
        rows.append(dict(action='test drive',start=start,end=end,errors=e.errors))
    finally:e.close()
    (a.out/'editor-test.json').write_text(json.dumps(rows,indent=2)+'\n')
    print('PASS:',len(rows),'controller-only editor checks, save/reboot and test drive',flush=True)
    # Separate clean ROM, actual city approach and steering in both directions.
    testrom.unlink(missing_ok=True);save.unlink(missing_ok=True)
    rows=[]
    for direction in (0,LEFT,RIGHT):
        e=Emulator(a.dll,a.rom)
        try:
            e.run(180);tap(e,START);choose(e,2);tap(e,A);e.run(250)
            assert e.read32(sy['g_track'])==0
            # Monitor the live car; use only controller input and adapt at entry.
            entered=False;left=False;initial=None;peak=0;mode=0
            for n in range(1000):
                mode=e.read32(game+56)
                if mode==2 and not entered:
                    entered=True;initial=pos(e);e.capture(a.out/f'loop-{direction}-entry.png')
                if entered:
                    peak=max(peak,pos(e)[1]);
                    if mode!=2:
                        left=True;e.capture(a.out/f'loop-{direction}-exit.png');break
                e.run(1,A|(direction if entered else 0))
            assert entered and left and e.errors==0,(direction,entered,left,mode,pos(e))
            if direction:assert mode==1,(direction,mode,pos(e))
            else:assert mode==0,(direction,mode,pos(e))
            rows.append(dict(direction=direction,entry=initial,exit=pos(e),exit_mode=mode,peak_height=peak,video_frames=n,errors=e.errors))
            print(rows[-1],flush=True)
            e.run(120);e.capture(a.out/f'loop-{direction}-after.png');assert e.errors==0
        finally:e.close()
    (a.out/'loop-test.json').write_text(json.dumps(rows,indent=2)+'\n');print('PASS: centered loop and both drive-off directions',flush=True)
if __name__=='__main__':
    p=argparse.ArgumentParser();[p.add_argument('--'+name,type=Path,required=True) for name in ('rom','elf','dll','out')];main(p.parse_args())
