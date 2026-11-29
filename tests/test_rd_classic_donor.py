"""Verify the translated branch against the private donor, never bundle its ROM.
The tiny interpreter executes only the documented steering instruction subset,
not a Genesis game emulator. The supported drivetrain oracle is a separate
translation of the disassembled no-clutch automatic branch.
"""
import argparse, ctypes as C, hashlib, random, struct, subprocess, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
STEERING_ADDRESS_DIGEST = '0b7dd6b99eecedf00ff237818dabe85c9cbf13ac058ad0d7c2e067150e56459b'
def s16(n):return ((n+32768)&65535)-32768
def s8(n):return ((n+128)&255)-128
def trunc(n,d):return (abs(n)//d)*(-1 if n<0 else 1)
def clamp(n,a,b):return min(b,max(a,n))
def source_steering(rom,raw,left,right):
    """Run original instructions at 067948 through its store at 06797e."""
    pc=0x67948;d1=0;d0=(left<<2)|(right<<3);z=n=v=False
    def word(at):return struct.unpack_from('>H',rom,at)[0]
    def set_nz(value,overflow=False):
        nonlocal n,z,v
        z=(value==0);n=value<0;v=overflow
    for _ in range(40):
        op=word(pc);pc+=2
        if op==0x3239:
            assert hashlib.sha256(rom[pc:pc+4]).hexdigest() == STEERING_ADDRESS_DIGEST
            pc+=4;d1=raw;set_nz(d1)
        elif op==0x0800:
            bit=word(pc);pc+=2;z=not(d0&(1<<bit))
        elif op in (0x5341,0x5241):
            old=d1;d1=s16(d1+(-1 if op==0x5341 else 1));set_nz(d1,(old==-32768 if op==0x5341 else old==32767))
        elif op==0x0c41:
            val=s16(word(pc));pc+=2;res=s16(d1-val);set_nz(res,((d1<0)!=(val<0)) and ((res<0)!=(d1<0)))
        elif op==0x4a41:set_nz(d1)
        elif op&0xff00==0x7200:d1=s8(op&255);set_nz(d1)
        elif op&0xf000==0x6000:
            cond=(op>>8)&15
            take={0:True,6:not z,7:z,12:n==v,13:n!=v,14:not z and n==v,15:z or n!=v}[cond]
            if take:pc+=s8(op&255)
            if pc==0x67984:return raw # source returns without store for zero/no input
        elif op==0x33c1:
            assert hashlib.sha256(rom[pc:pc+4]).hexdigest() == STEERING_ADDRESS_DIGEST
            return d1
        else:raise AssertionError(f'unhandled instruction {op:x} at {pc-2:x}')
    raise AssertionError('source steering did not terminate')
class State(C.Structure):_fields_=[(n,C.c_int32) for n in ('demand','rpm','gear','steering')]
def main(rom_path,data):
    rom=rom_path.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);stub=tmp/'stub.c';stub.write_text('#include <math.h>\n#include "gba.h"\ns32 isqrt(u32 n){return (s32)sqrt((double)n);}\n')
        so=tmp/'lib.so';subprocess.run(['cc','-shared','-fPIC','-O2','-I',str(ROOT/'src'),'-I',str(data),str(ROOT/'src/rd_classic.c'),str(stub),'-lm','-o',str(so)],check=True)
        lib=C.CDLL(str(so));steer=lib.rd_classic_steer_raw;drive=lib.rd_classic_drivetrain
        drive.argtypes=[C.POINTER(State)]+[C.c_int32]*8
        def table(addr,n):return struct.unpack_from(f'>{n}h',rom,addr)
        gear=table(0x43ec4,5);torque=table(0x43ece,378);down=table(0x441c2,3);up=table(0x441c8,3);cos=table(0x441de,1440)
        for name,values in [('rd_native_gear_factor',gear),('rd_native_torque',torque),('rd_native_downshift',down),('rd_native_upshift',up),('rd_native_cos',cos)]:
            assert tuple((C.c_int16*len(values)).in_dll(lib,name))==values
        count=0
        for raw in range(-50,51):
            for left in (0,1):
                for right in (0,1):
                    assert steer(raw,left,right)==source_steering(rom,raw,left,right);count+=1
        print(f'PASS: {count} direct original 68000 steering instruction executions and 1829 donor table words')
        rng=random.Random(0x6a2b2)
        def q14(a,b):return (a*b+8192)//16384
        for j in range(20000):
            kind=rng.randrange(3);actual=rng.randrange(0,12000);gas=rng.randrange(2);brk=rng.randrange(2);pitch=rng.randrange(-16384,16385);yaw=rng.randrange(-720,721);shift=rng.choice((6,7,11));d=rng.randrange(0,14500);rpm=rng.randrange(900,8001);g=rng.randrange(1,5)
            st=State(d,rpm,g,0)
            if rpm<down[kind] and g>1:g-=1
            elif rpm>=down[kind] and rpm>up[kind] and g<4:g+=1
            factor=gear[g];inc=trunc(torque[126*kind+rpm//64]*factor,10) if gas else 0
            drag=trunc((rpm-6000)*factor,2000) if rpm>6000 else 0
            drag+=(d//(1<<shift))+3
            b=actual//256 if brk else 0;drag+=max(b,18) if brk else 0
            if abs(drag)>abs(d):drag=d
            d=min(d+inc-drag,16000);grade=q14(75,pitch)
            delta=clamp(q14(d-grade,cos[abs(yaw)%1440])-actual,-40,40)
            if not gas and not brk:d=actual+delta
            if gas and d<0:d=1-d
            expected_rpm=clamp(rpm+clamp(max(900,trunc((d+b)*factor,20))-rpm,-134,67),900,8000)
            got=drive(C.byref(st),kind,actual,gas,brk,1,pitch,yaw,shift)
            assert (got,st.demand,st.rpm,st.gear)==(delta,d,expected_rpm,g),(j,got,delta)
        print('PASS: 20000 supported-branch reference comparisons; not a native full-game timing/physics test')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args();main(a.rom,a.data)
