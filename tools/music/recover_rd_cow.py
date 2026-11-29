#!/usr/bin/env python3
"""Recover Genesis Race Drivin' USA cue 27 from the authentic Z80 DAC stream.

The isolated probe is instruction-level, not cycle-accurate. Retain its actual
DAC event times; do not change the pitch, normalize, or synthesize the sample.
Donor and derived audio are owner-private. The zero tail guards FIFO DMA.
"""
import argparse, hashlib, struct, subprocess, tempfile, wave
from pathlib import Path
from bisect import bisect_right
SHA = 'bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
CLOCK = 3579545
RATE = 16384

def recover(rom_path, probe):
    rom=rom_path.read_bytes()
    if hashlib.sha256(rom).hexdigest()!=SHA: raise ValueError('unsupported donor revision')
    if rom[0x616d5+0x27*2:0x616d5+0x27*2+2]!=b'\x08\x01': raise ValueError('cue table changed')
    if rom[0x61927:0x61931]!=bytes.fromhex('3c000606e0b5f802fec0'): raise ValueError('sample descriptor changed')
    with tempfile.TemporaryDirectory() as td:
        trace=Path(td)/'moo.trace'
        log=subprocess.check_output([str(probe),'rd',str(rom_path),'0x27','2',str(trace)],text=True,stderr=subprocess.STDOUT)
        events=[]
        for line in trace.read_text().splitlines():
            t,p,r,v=line.split()
            if (p,r)==('52','2a'):events.append((int(t),int(v,16)))
    raw=bytes(v for _,v in events)
    if len(raw)!=6318 or raw!=rom[0x66006:0x678b4]: raise ValueError('DAC sequence does not match original sample')
    times=[t-events[0][0] for t,_ in events]
    if any(b<=a for a,b in zip(times,times[1:])):raise ValueError('nonmonotonic sample timing')
    # Include the last held DAC value, then return to zero. Linear interpolation
    # between the measured sample times avoids introducing nearest-neighbor steps.
    end=times[-1]+531
    n=(end*RATE+CLOCK-1)//CLOCK
    pcm=[]
    for i in range(n):
        t=i*CLOCK; j=bisect_right(times,t//RATE)-1
        if j==len(raw)-1: v=raw[j]-128
        else:
            a,b=times[j]*RATE,times[j+1]*RATE
            v=((raw[j]-128)*(b-t)+(raw[j+1]-128)*(t-a)+(b-a)//2)//(b-a)
        pcm.append(v)
    pcm.extend([0]*(-len(pcm)%4))
    return raw,pcm,log,end

def header(pcm):
    lines=[f'    '+','.join(str(v) for v in pcm[i:i+24])+',' for i in range(0,len(pcm),24)]
    return ('/* Original Genesis RD cow cue 0x27; owner-private derived asset. */\n'
            '#ifndef RD_COW_ORIGINAL_H\n#define RD_COW_ORIGINAL_H\n'
            '#define RD_COW_NATIVE_SAMPLES 6318u\n#define RD_COW_SOURCE_CUE 0x27u\n'
            f'#define RD_COW_SAMPLES {len(pcm)}u\n'
            'static const s8 rd_cow_pcm[RD_COW_SAMPLES+32768] __attribute__((aligned(4)))={\n'+'\n'.join(lines)+'\n};\n#endif\n')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom',type=Path);p.add_argument('output',type=Path);p.add_argument('--wav',type=Path);p.add_argument('--probe',type=Path);a=p.parse_args()
    with tempfile.TemporaryDirectory() as t:
        probe=a.probe or Path(t)/'probe'
        if not a.probe:subprocess.run(['cc','-O2',str(Path(__file__).with_name('genesis_sound_probe.c')),'-o',str(probe)],check=True)
        raw,pcm,log,end=recover(a.rom.resolve(),probe.resolve())
    a.output.write_text(header(pcm))
    if a.wav:
        with wave.open(str(a.wav),'wb') as w:w.setparams((1,2,RATE,0,'NONE','not compressed'));w.writeframes(struct.pack('<'+'h'*len(pcm),*(v*256 for v in pcm)))
    print(log.strip());print(f'PASS cue 0x27: {len(raw)} original DAC samples, SHA256 {hashlib.sha256(raw).hexdigest()}, {len(pcm)} GBA samples at {RATE} Hz, {len(pcm)/RATE:.6f}s, peak {max(map(abs,pcm))}/128; trace duration {end/CLOCK:.6f}s')
if __name__=='__main__':main()
