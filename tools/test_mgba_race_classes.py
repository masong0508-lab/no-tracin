#!/usr/bin/env python3
"""Controller-only validation of race classes, source palettes, SRAM and driving."""
import argparse, ctypes as C, hashlib, json, re, shutil, struct
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from build_vrd32x_sh2_scene import course_palette
from export_vrd32x_sh2_scene import ROM_SHA256
A,B,START,RIGHT,LEFT,UP,DOWN=1,2,8,16,32,64,128

def tap(e,key):e.run(20,key);e.run(65)
def byte(e,addr):return (e.read32(addr&~3)>>((addr&3)*8))&255
def half(e,addr):return (e.read32(addr&~3)>>((addr&2)*8))&65535

def choose(e,sy,kind,slot,free=False,soft=False):
    e.run(180);tap(e,START)
    if soft:
        tap(e,UP);tap(e,UP);tap(e,A);e.tap(DOWN);e.tap(LEFT);e.tap(B);tap(e,DOWN);tap(e,DOWN)
        assert byte(e,sy['g_opt']+14)==0
    if free:tap(e,DOWN)
    tap(e,A)
    # Track loads can take multiple video frames on the full scene. The
    # harness confirms each actual menu step rather than assuming tap count.
    for wanted in range(1,slot+1):
        for retry in range(5):
            if e.read32(sy['g_track'])==sy['g_tracks']+(3+wanted)*68:break
            tap(e,RIGHT)
        assert e.read32(sy['g_track'])==sy['g_tracks']+(3+wanted)*68,(wanted,hex(e.read32(sy['g_track'])))
    initial=byte(e,sy['g_vrd_race_vehicle']);assert initial<3
    for _ in range((kind-initial)%3):tap(e,DOWN)
    assert byte(e,sy['g_vrd_race_vehicle'])==kind

def palette_indices(data,kind,slot):
    if kind==0:
        content=(data/'vrd32x_vehicle_data.h').read_text()
        rows=re.search(r'car_palette\[5\]\[96\] = \{(.*?)\};',content).group(1)
        idx=slot
    else:
        content=(data/'vrd32x_race_vehicle_data.h').read_text()
        rows=re.search(r'race_alt_palette\[10\]\[96\]=\{(.*?)\};',content).group(1)
        idx=(kind-1)*5+slot
    return list(map(int,re.findall(r'\{([^}]+)\}',rows)[idx].split(',')))

def verify_palette(e,data,donor,kind,slot):
    _,rgb=course_palette(donor,slot)
    off=struct.unpack_from('>I',donor,0x3ae38+kind*4)[0]-0x880000
    rgb[32:96]=[x&0x7fff for x in struct.unpack_from('>64H',donor,off)]
    count=0
    for i,dst in enumerate(palette_indices(data,kind,slot)):
        if not dst:continue
        assert half(e,0x05000000+2*dst)==rgb[i],(kind,slot,i,dst,half(e,0x05000000+2*dst),rgb[i])
        count+=1
    scene=(data/'vrd32x_sh2_scene_data.h').read_text()
    colors=list(map(int,re.search(r'sh2_colors_'+str(slot)+r'\[\] = \{([^}]+)',scene).group(1).split(',')))
    assert all(half(e,0x05000000+2*(104+i))==v for i,v in enumerate(colors)),(kind,slot,'course palette changed')
    return count,len(colors)

def smoke(a):
    sy=symbols(a.elf);data=a.data;donor=a.donor.read_bytes();assert hashlib.sha256(donor).hexdigest()==ROM_SHA256
    a.out.mkdir(exist_ok=True,parents=True);rows=[]
    cases=[(kind,slot,False,False) for kind in range(3) for slot in range(5)]
    cases += [(kind,slot,True,False) for kind,slot in [(0,0),(1,3),(2,4)]]
    cases += [(kind,slot,True,True) for kind,slot in [(1,1),(2,2)]]
    provenance={'rom_sha256':hashlib.sha256(a.rom.read_bytes()).hexdigest(),'elf_sha256':hashlib.sha256(a.elf.read_bytes()).hexdigest()}
    identity=a.out/'race-class-identity.json'
    if a.resume or a.only_soft:
        assert identity.exists() and json.loads(identity.read_text())==provenance, 'refusing to combine results from different builds'
    else:
        identity.write_text(json.dumps(provenance,indent=2)+'\n')
    if a.resume:
        rows=json.loads((a.out/'race-class-smoke.json').read_text())
        seen={(r['kind'],r['slot'],r['free_run'],r['soft_body']) for r in rows}
        cases=[c for c in cases if c not in seen]
    elif a.only_soft:
        cases=cases[-2:]
        rows=json.loads((a.out/'race-class-smoke.json').read_text())
    for kind,slot,free,soft in cases:
        e=Emulator(a.dll,a.rom)
        try:
            choose(e,sy,kind,slot,free,soft)
            tag=f'{kind}-{slot}-{int(free)}-{int(soft)}';e.capture(a.out/f'{tag}-menu.png')
            e.run(24,A);e.run(120);r=sy['g_race'];car=sy['g_car'];draw=sy['g_frames']
            assert e.read32(r+4)==slot+3 and e.read32(r)==int(free),(kind,slot,free,e.read32(r+4),e.read32(r))
            if not free:assert e.read32(r+80)==16
            cp,mp=verify_palette(e,data,donor,kind,slot)
            start=e.read32(draw);t0=e.read32(r+32);p0=s32(e.read32(r+12));x0=s32(e.read32(car));z0=s32(e.read32(car+8));w0=e.read32(car+220)
            e.run(360,A);w1=e.read32(car+220);e.capture(a.out/f'{tag}-drive360.png')
            e.run(400,A);w2=e.read32(car+220);e.capture(a.out/f'{tag}-drive760.png')
            df=e.read32(draw)-start;dt=e.read32(r+32)-t0;dp=s32(e.read32(r+12))-p0
            assert e.errors==0 and df>0 and dt>0 and (x0!=s32(e.read32(car)) or z0!=s32(e.read32(car+8)))
            if not free:assert dp>0
            assert w0!=w1 or w1!=w2,(tag,'wheel phase did not advance')
            assert byte(e,sy['g_vrd_race_vehicle'])==kind
            row=dict(kind=kind,slot=slot,free_run=free,soft_body=soft,rendered_frames=df,render_fps=round(df*59.7275/760,4),race_ticks=dt,progress_delta=dp,player_palette_entries=cp,map_palette_entries=mp,packed_wheel_phase=[w0,w1,w2],errors=e.errors)
            rows.append(row);print(row,flush=True)
            (a.out/'race-class-smoke.json').write_text(json.dumps(rows,indent=2)+'\n')
        finally:e.close()
    # Write an old save using the old executable, not fabricated guest memory.
    live=a.out/'migration.gba';save=live.with_suffix('.sav');save.unlink(missing_ok=True)
    def persisted(rom):
        shutil.copyfile(rom,live);e=Emulator(a.dll,live)
        e.dll.mCoreAutoloadSave.argtypes=[C.c_void_p];e.dll.mCoreAutoloadSave.restype=C.c_bool
        assert e.dll.mCoreAutoloadSave(e.ptr);e._fn('reset',None)(e.ptr);return e
    e=persisted(a.baseline_rom);old=symbols(a.baseline_elf)
    try:
        e.run(180);tap(e,START);tap(e,DOWN);tap(e,DOWN);tap(e,A);tap(e,LEFT)
        assert byte(e,old['g_stunt_vehicle'])==3;tap(e,A);e.run(120)
        assert e.errors==0
    finally:e.close()
    assert save.exists()
    e=persisted(a.rom)
    try:
        e.run(180);assert byte(e,sy['g_stunt_vehicle'])==3 and byte(e,sy['g_vrd_race_vehicle'])==0
        tap(e,START);tap(e,A);tap(e,DOWN);assert byte(e,sy['g_vrd_race_vehicle'])==1
        tap(e,B);assert byte(e,sy['g_vrd_race_vehicle'])==0
        tap(e,A);tap(e,UP);assert byte(e,sy['g_vrd_race_vehicle'])==2;tap(e,A);e.run(120)
        assert e.errors==0
    finally:e.close()
    e=persisted(a.rom)
    try:
        e.run(180);assert byte(e,sy['g_stunt_vehicle'])==3 and byte(e,sy['g_vrd_race_vehicle'])==2 and e.errors==0
    finally:e.close()
    (a.out/'save-migration.json').write_text(json.dumps(dict(old_garage_preference_preserved=True,legacy_formula_default=True,cancel_restores_selection=True,new_class_persisted=True,controller_only=True),indent=2)+'\n')
    live.unlink(missing_ok=True);save.unlink(missing_ok=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    for name in ('rom','elf','dll','data','donor','out','baseline-rom','baseline-elf'):p.add_argument('--'+name,required=True,type=Path)
    p.add_argument('--only-soft',action='store_true')
    p.add_argument('--resume',action='store_true',help='Resume an interrupted sweep on the same ROM and ELF')
    smoke(p.parse_args())
