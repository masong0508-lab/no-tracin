#!/usr/bin/env python3
"""Compare actual original yaw and position blocks and model transforms.
No full-game emulation or claim about GBA contact equivalence."""
import argparse, ctypes as C, hashlib, json, random, struct, subprocess, tempfile
from pathlib import Path
from rd_native_cpu import CPU,signed
from test_rd_instruction_parity import SHA,BASE,ROOT

def main(rom_path,data,count):
    rom=rom_path.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    trig=struct.unpack_from('>1440h',rom,0x441de)
    def cs(a):return trig[abs(a)%1440]
    def sn(a):return cs(a-360)
    rng=random.Random(0x69e64);instructions=0
    with tempfile.TemporaryDirectory() as t:
        t=Path(t);(t/'stub.c').write_text('#include <math.h>\n#include "gba.h"\ns32 isqrt(u32 n){return (s32)sqrt((double)n);}\n')
        subprocess.run(['cc','-shared','-fPIC','-O2','-I',str(ROOT/'src'),'-I',str(data),str(ROOT/'src/rd_classic.c'),str(t/'stub.c'),'-lm','-o',str(t/'lib.so')],check=True)
        lib=C.CDLL(str(t/'lib.so'));turn=lib.rd_classic_native_turn;turn.argtypes=[C.c_int32]*8;disp=lib.rd_classic_native_displacement;disp.argtypes=[C.c_int32]*3+[C.POINTER(C.c_int32)]
        for i in range(count):
            raw=rng.randrange(-50,51);sp=rng.randrange(-16000,16001);gas,auto,clutch,assist=[rng.randrange(2) for _ in range(4)];bank=rng.randrange(-360,361);force=rng.randrange(0,160)
            cpu=CPU(rom);cpu.a[3]=BASE
            for off,n,v in [(0x36,2,sp),(0x3a,2,force),(0x48,2,bank),(0x4f,1,auto)]:cpu.write(BASE+off,n,v)
            cpu.write(0xff4908,2,raw);cpu.write(0xff0006,1,(gas<<6)|(clutch<<5));cpu.write(0xff2960,1,assist)
            cpu.run(0x69e64,0x69ef2);instructions+=cpu.count
            got=turn(raw,sp,gas,auto,clutch,assist,bank,force);ref=signed(cpu.d[2],16)
            assert got==ref,(i,(raw,sp,gas,auto,clutch,assist,bank,force),got,ref)
            pitch=rng.randrange(-720,721);yaw=rng.randrange(-1439,1440);cpu=CPU(rom)
            for off,n,v in [(0x36,2,sp),(0x4a,2,yaw),(0x4c,1,1)]:cpu.write(BASE+off,n,v)
            cpu.write(0xff0010,2,sn(pitch));cpu.write(0xff0012,2,cs(pitch))
            cpu.run(0x6a0ca,0x6a174);instructions+=cpu.count
            arr=(C.c_int32*3)();disp(sp,pitch,yaw,arr)
            ref=tuple(signed(cpu.read(BASE+x,2),16) for x in (0x2c,0x2e,0x30));assert tuple(arr)==ref,(i,sp,pitch,yaw,tuple(arr),ref)
            assert tuple(signed(cpu.read(BASE+x,4),32) for x in (0x12,0x16,0x1a))==ref
    print(f'PASS {count} native yaw and {count} position-increment comparisons; {instructions:,} donor instructions')
    # The player-selection code reads the same big-endian long whose low
    # word is used as the drivetrain table index. Verify all three classes.
    for i in range(3):
        cpu=CPU(rom);cpu.write(0xff4900,4,i);cpu.run(0x6ff6a,0x6ff7a)
        assert cpu.d[0]&255==68+i and cpu.read(0xff4902,2)==i
    print('PASS 3 actual source model-selection instructions: 68/69/70 -> 0/1/2')
    p=json.loads((data/'racedrivin_models.json').read_text());n=0;instructions=0
    for m in p['maps']:
        ox,oy,oz=m['transform_origin']
        for inst in m['instances']:
            x,y,z=inst['source_position'];yaw=inst['yaw'];cpu=CPU(rom);cpu.d[1]=cs(yaw);cpu.d[2]=sn(yaw)
            for model,pts in [(inst['model'],inst['vertices']),(inst['distant_model'],inst['far_vertices'])]:
                for src,expected in zip(p['models'][model-1]['vertices'],pts):
                    cpu.a[0]=0xff9000;cpu.a[1]=0xff9100
                    for j,v in enumerate(src):cpu.write(0xff9100+j*2,2,v)
                    before=cpu.count;cpu.run(0x7332a,0x7334e);instructions+=cpu.count-before
                    vx,vy,vz=[signed(cpu.read(0xff9000+j*2,2),16) for j in range(3)]
                    got=[(x+vx-ox+1)//2,(y+vy-oy+1)//2,(z+vz-oz+1)//2]
                    assert got==expected,(m['name'],model,src,got,expected)
                    n+=1
    print(f'PASS {n} placed near/far scenery vertices match native 68000 rotation; {instructions:,} donor instructions')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--count',type=int,default=4000);a=p.parse_args();main(a.rom,a.data,a.count)
