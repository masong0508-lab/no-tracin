#!/usr/bin/env python3
"""Run original 68000 start/gate instructions and compare to production port."""
import argparse,hashlib,json,random,subprocess,tempfile
from pathlib import Path
from rd_native_cpu import CPU
ROOT=Path(__file__).resolve().parents[1]
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
HOST=r'''
#include <stdio.h>
#include <math.h>
#include "rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
int main(void){int slot,x,y,z;while(scanf("%d %d %d %d",&slot,&x,&y,&z)==4)printf("%d\n",rd_gate_contains(slot,x,y,z));return 0;}
'''

def main(path,data):
    rom=path.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    maps=json.loads((data/'racedrivin_manifest.json').read_text())['maps'];new=json.loads((data/'racedrivin_start.json').read_text())['maps']
    rng=random.Random(0x708a4);cases=[];want=[];ins=0
    for slot,m in enumerate(maps):
        a=(0x73904,0x7738e,0x775cc)[slot]
        cpu=CPU(rom);cpu.run(a,a+48,10);cpu.run(0x68394,0x683dc,15)
        start=[cpu.read(0xff489c+i*2,2) for i in range(3)];gate=[cpu.read(0xff32fc-i*2,2) for i in range(3)]
        assert start==new[slot]['source_start'] and gate==new[slot]['source_gate'];ins+=cpu.count
        print('native start and gate',slot,start,gate)
        samples=[(x,y,z) for x in (-301,-300,-299,-101,-100,-99,0,99,100,101,299,300,301) for y in (-41,-40,-39,0,39,40,41) for z in (-301,-300,-299,-101,-100,-99,0,99,100,101,299,300,301)]
        samples += [(rng.randint(-400,400),rng.randint(-100,100),rng.randint(-400,400)) for _ in range(200)]
        for off in samples:
            raw=[g+d for g,d in zip(gate,off)];c=CPU(rom);c.a[2]=0x73166;c.write(0xff3304,4,slot)
            for i,v in enumerate(gate):c.write(0xff32fc-i*2,2,v)
            c.d[4],c.d[3],c.d[2]=raw;c.run(0x708ba,0x70942,100);ins+=c.count
            cases.append((slot,*((v-o)*128 for v,o in zip(raw,m['transform_origin']))));want.append(c.d[0]&65535)
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);(tmp/'host.c').write_text(HOST)
        subprocess.run(['cc','-O2','-DWITH_RD_SOURCE','-I',str(ROOT/'src'),'-I',str(data),'-ffunction-sections','-fdata-sections',str(tmp/'host.c'),'-Wl,--gc-sections','-lm','-o',str(tmp/'host')],check=True)
        r=subprocess.run([str(tmp/'host')],input=''.join(' '.join(map(str,c))+'\n' for c in cases),text=True,capture_output=True,check=True)
    actual=list(map(int,r.stdout.splitlines()));assert len(actual)==len(want)
    bad=[(c,a,b) for c,a,b in zip(cases,actual,want) if a!=b];print(f'{len(want)-len(bad)}/{len(want)} native gate tests; {ins:,} original instructions');assert not bad,bad[:8]
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args();main(a.rom,a.data)
