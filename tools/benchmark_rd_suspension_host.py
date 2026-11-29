#!/usr/bin/env python3
"""Matched host workload for the previous and current suspension solver.
Not an ARM cycle measurement or GBA FPS estimate. The same parent test harness
and options are used in both versions; the changed physics may change poses.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile
import time
import zipfile

ROOT=Path(__file__).resolve().parents[1]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--parent',type=Path,required=True)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--runs',type=int,default=11)
    a=p.parse_args()
    if a.runs<3:p.error('at least three matched repetitions')
    data=a.data.resolve(); cc=os.environ.get('HOST_CC','cc')
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);old=d/'old';old.mkdir()
        with zipfile.ZipFile(a.parent) as z:
            (old/'softbody.c').write_bytes(z.read('Source/src/softbody.c'))
            (d/'launch.c').write_bytes(z.read('Source/tests/rd_hub_calibration_host.c'))
        (d/'gba_host.h').write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''))
        flags=['WITH_RD_SOURCE','WITH_RD_MODELS','WITH_RD_SCALE_PRECISION','WITH_RD_SCENE_RUNTIME','WITH_RD_CLASSIC','WITH_RD_FINE_GRID']
        for name,inc in [('parent',old),('updated',ROOT/'src')]:
            subprocess.run([cc,'-O2','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-include',str(d/'gba_host.h'),'-I',str(inc),'-I',str(ROOT/'src'),'-I',str(data),*['-D'+f for f in flags],'-Wl,--gc-sections',str(d/'launch.c'),*[str(ROOT/'src'/f'{n}.c') for n in ('rd_surface','rd_classic','render','car','tune')],'-o',str(d/name)],check=True)
        results={name:[] for name in ('parent','updated')}
        for name in results:
            output=subprocess.check_output([str(d/name)],text=True);assert output.count('grounded 60/60')==27
        for i in range(a.runs):
            for name in (('parent','updated') if i%2==0 else ('updated','parent')):
                start=time.perf_counter_ns();subprocess.run([str(d/name)],stdout=subprocess.DEVNULL,check=True);results[name].append((time.perf_counter_ns()-start)/1e6)
        med={name:statistics.median(vals) for name,vals in results.items()}
        info=dict(steps_per_run=4860,launches_per_run=27,runs_per_version=a.runs,host_only=True,includes_process_startup=True,platform=platform.platform(),compiler=subprocess.check_output([cc,'--version'],text=True).splitlines()[0],parent_archive_sha256=hashlib.sha256(a.parent.read_bytes()).hexdigest(),samples_ms=results,median_ms=med,change_percent=(med['updated']/med['parent']-1)*100)
        a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_text(json.dumps(info,indent=2)+'\n');print(json.dumps(info,indent=2))
if __name__=='__main__':main()
