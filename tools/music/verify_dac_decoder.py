#!/usr/bin/env python3
"""Compare independent Python decoder to the donor Z80 routine, not audio recordings."""
import argparse, hashlib, json, subprocess, tempfile
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from vrd32x_dac import load_samples

def verify(rom,probe):
    samples,meta=load_samples(rom.read_bytes());assert len(samples)==49
    with tempfile.TemporaryDirectory() as td:
        def check(item):
            cmd,vol=item;path=Path(td)/f'{cmd:02x}-{vol}.txt'
            run=subprocess.run([str(probe),str(rom),str(cmd-128),str(vol),str(path)],capture_output=True,text=True,check=True)
            accum,_,table=samples[cmd];exp=np.frombuffer(table[vol*256:(vol+1)*256],np.uint8)[accum]
            rows=[l.split() for l in path.read_text().splitlines()];actual=bytes(int(r[3],16) for r in rows if r[1:3]==['52','2a'])
            assert actual==exp.tobytes(),(cmd,vol,len(actual),len(exp),next((i for i,(x,y) in enumerate(zip(actual,exp)) if x!=y),None))
            return dict(command=f'{cmd:02X}',volume=vol,writes=len(actual),trace=run.stderr.strip(),sha256=hashlib.sha256(actual).hexdigest())
        with ThreadPoolExecutor(max_workers=4) as ex:records=list(ex.map(check,[(c,v) for c in samples for v in (0,7,15)]))
    return dict(cases=len(records),writes=sum(r['writes'] for r in records),records=records)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('rom',type=Path);p.add_argument('probe',type=Path);p.add_argument('output',type=Path);a=p.parse_args();r=verify(a.rom.resolve(),a.probe.resolve());a.output.write_text(json.dumps(r,indent=2)+'\n');print('PASS',r['cases'],'source Z80 comparisons',r['writes'],'exact DAC writes')
