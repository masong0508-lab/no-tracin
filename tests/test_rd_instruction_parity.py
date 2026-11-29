#!/usr/bin/env python3
"""Execute the donor's drivetrain instructions, including integer helper calls.
The GBA game still uses its own physical contact adapter; no donor ROM bytes
are distributed or executed on the GBA. Pass the exact owned cartridge."""
import argparse,ctypes as C,hashlib,random,struct,subprocess,tempfile
from pathlib import Path
from rd_native_cpu import CPU,signed
ROOT=Path(__file__).resolve().parents[1]
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
BASE=0xff489c
class State(C.Structure):_fields_=[(n,C.c_int32) for n in ('demand','rpm','gear','steering')]

def source_step(rom,kind,demand,rpm,gear,actual,gas,brake,supported,pitch,yaw,drag,auto,clutch):
    cpu=CPU(rom);cpu.a[3]=BASE;cpu.a[4]=BASE+0x34;cpu.a[5]=BASE+0x38;cpu.a[6]=0xffe000
    cpu.d[2]=(gas<<6)|(brake<<4);cpu.d[6]=clutch
    for off,n,v in [(0x34,2,demand),(0x36,2,actual),(0x38,2,rpm),(0x3c,2,gear),(0x3e,2,yaw),(0x4a,2,0),(0x4c,1,supported),(0x4f,1,auto)]:cpu.write(BASE+off,n,v)
    cpu.write(0xff4902,2,kind);cpu.write(0xff0010,2,pitch)
    cpu.write(0xffe8dc,1,drag!=6);cpu.write(0xff2960,1,drag==7)
    # Include the automatic gear logic, drive/drag/clutch/airborne arithmetic,
    # and actual MULS/DIVS, sine/cosine lookup and Q14 helper instructions.
    cpu.run(0x6a37a,0x6a672)
    return tuple(signed(cpu.read(BASE+x,2),16) for x in (0x34,0x38,0x3c,0x36,0x3a)),cpu.count

def main(rom_path,data,count):
    rom=rom_path.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    with tempfile.TemporaryDirectory() as d:
        d=Path(d);(d/'stub.c').write_text('#include <math.h>\n#include "gba.h"\ns32 isqrt(u32 n){return (s32)sqrt((double)n);}\n')
        subprocess.run(['cc','-shared','-fPIC','-O2','-I',str(ROOT/'src'),'-I',str(data),str(ROOT/'src/rd_classic.c'),str(d/'stub.c'),'-lm','-o',str(d/'lib.so')],check=True)
        lib=C.CDLL(str(d/'lib.so'));f=lib.rd_classic_native_step;f.argtypes=[C.POINTER(State)]+[C.c_int32]*10+[C.POINTER(C.c_int32)]
        rng=random.Random(0x6a37a);instructions=0;branches=set()
        for i in range(count):
            kind=rng.randrange(3);actual=rng.randrange(-14000,14001);demand=rng.randrange(-16000,16001);rpm=rng.randrange(900,8001);gear=rng.randrange(1,5)
            gas,brake,support,auto,clutch=[rng.randrange(2) for _ in range(5)];clutch&=not auto
            pitch=rng.randrange(-16384,16385);yaw=rng.randrange(-1439,1440);drag=rng.choice((6,7,11))
            a=(kind,demand,rpm,gear,actual,gas,brake,support,pitch,yaw,drag,auto,clutch)
            ref,n=source_step(rom,*a);instructions+=n;branches.add((gas,brake,support,drag,auto,clutch));s=State(demand,rpm,gear,0);turn=C.c_int32()
            dv=f(C.byref(s),kind,actual,gas,brake,support,pitch,yaw,drag,auto,clutch,C.byref(turn));got=(s.demand,s.rpm,s.gear,signed(actual+dv,16),turn.value)
            assert got==ref,(i,a,got,ref)
        print(f'PASS {count} original-CPU numerical branch comparisons; {instructions:,} donor instructions; {len(branches)} distinct input/flag combinations')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--count',type=int,default=12000);a=p.parse_args();main(a.rom,a.data,a.count)
