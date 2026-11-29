#!/usr/bin/env python3
"""Reproduce the full-loop physical host witnesses without a GBA emulator.

Spawn on the native practice approach; then call car_step with steering, gas,
and timed, finite boost. The controller consults the owner's source road
sections but never teleports, changes velocities, or modifies collision data.
This is not a full cartridge playthrough, and no host timings are GBA FPS.
"""
import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
# (lookahead world units, boost threshold along route, tyre grip setting)
WITNESSES = {
    (0, 0, 0): (80, 1000, 38),
    (0, 0, 1): (80, 950, 38),
    (0, 0, 2): (85, 950, 56),
    (0, 1, 0): (85, 950, 38),
    (0, 1, 1): (80, 950, 38),
    (0, 1, 2): (100, 950, 38),
    (0, 2, 0): (80, 1000, 38),
    (0, 2, 1): (80, 950, 38),
    (0, 2, 2): (110, 900, 38),
    (1, 0, 0): (40, 900, 56),
    (1, 0, 1): (60, 1000, 56),
    (1, 0, 2): (105, 1100, 56),
    (1, 1, 0): (45, 900, 56),
    (1, 1, 1): (60, 1050, 56),
    (1, 1, 2): (70, 1050, 56),
    (1, 2, 0): (40, 900, 56),
    (1, 2, 1): (60, 1000, 56),
    (1, 2, 2): (70, 950, 56),
}


def compile_probe(data, work):
    manifest = json.loads((data/'racedrivin_manifest.json').read_text())
    lines = []
    for slot in (0,1):
        record = manifest['maps'][slot]
        route = record['source_sections'][1 if slot == 0 else 0]
        first, last = (33,49) if slot == 0 else (163,189)
        lines.append(f'static const double route{slot}[][3]={{')
        for i in range(first-24,last+6):
            pos = [( (route[i][k]+route[i][k+3])/2-record['transform_origin'][k])/2 for k in range(3)]
            lines.append('{'+','.join(map(str,pos))+'},')
        lines.append('};')
    (work/'rd_loop_probe_points.h').write_text('\n'.join(lines)+'\n')
    (work/'gba_host.h').write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''))
    exe = work/'probe'
    flags = ['WITH_RD_SOURCE','WITH_RD_MODELS','WITH_RD_SCALE_PRECISION','WITH_RD_SCENE_RUNTIME','WITH_RD_CLASSIC','WITH_RD_FINE_GRID']
    subprocess.run([os.environ.get('HOST_CC','cc'),'-O2','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-include',str(work/'gba_host.h'),'-I',str(ROOT/'src'),'-I',str(data),'-I',str(work),*['-D'+f for f in flags],'-Wl,--gc-sections',str(ROOT/'tests/rd_loop_traversal_host.c'),*[str(ROOT/'src'/f'{n}.c') for n in ('rd_surface','rd_classic','render','car','tune')],'-lm','-o',str(exe)],check=True)
    return exe


def run(exe, case, settings, boost, engine, lab=None, runup=0, steer_damp=4, steer_deadzone=3):
    look, trigger, grip = settings
    env = dict(os.environ, LOOK=str(look), BOOST_AT=str(trigger), GRIP=str(grip), RUNUP=str(runup), STEER_DAMP=str(steer_damp), STEER_DEADZONE=str(steer_deadzone))
    env.pop('TRACE',None)
    env.pop('LOOP_AID',None)
    env.pop('HANDLING',None)
    for key in ('LAB_TOP', 'LAB_DRAG', 'LAB_GRIP', 'LAB_POWER'):
        env.pop(key, None)
    if lab:
        env.update({k:str(v) for k,v in lab.items()})
    result = subprocess.run([str(exe),*map(str,case),str(engine),str(boost)],env=env,capture_output=True,text=True,check=True,timeout=30)
    raw = dict(x.split('=',1) for x in result.stdout.strip().split())
    vals = {k:(v if k=='reached' else float(v) if '.' in v else int(v)) for k,v in raw.items()}
    vals.update(lookahead=look,boost_trigger=trigger,grip=grip,source_runup_sections=runup,steer_damp=steer_damp,steer_deadzone=steer_deadzone)
    vals['completion'] = bool(vals['apex'] and vals['exit'] and vals['all'] and not vals['wheels_off'] and not vals['crash_or_reset'] and vals['error']<50 and vals['jump']<65/4)
    return vals


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--stock-runup',action='store_true',help='diagnostic: 54 Sport 68 stock/no-boost trials from earlier source-road points')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as work:
        exe=compile_probe(args.data.resolve(),Path(work))
        if args.stock_runup:
            trials=[]
            for slot in (0,1):
                for motion in range(3):
                    for sections in (2,4,6,8,10,12,16,20,24):
                        row=run(exe,(slot,0,motion),(80 if slot==0 else 60,99999,38),0,0,runup=sections)
                        trials.append(row)
                        print(row,flush=True)
            report=dict(host_only=True,official_spawn=False,stock_settings=True,boost=False,
                        completed=sum(r['completion'] for r in trials),trials=trials,
                        note='Controller limitations and earlier chosen spawn positions mean these trials are not proof that every possible unboosted run fails.')
            args.out.parent.mkdir(parents=True,exist_ok=True)
            args.out.write_text(json.dumps(report,indent=2)+'\n')
            print(f"Stock run-up trials: {report['completed']}/{len(trials)} completed")
            return
        witnesses=[]; stock=[]
        for case, settings in sorted(WITNESSES.items()):
            row=run(exe,case,settings,1,2)
            witnesses.append(row)
            print(row,flush=True)
            assert row['completion'], row
            # Record the stock no-boost attempt with the same steering guidance.
            stock.append(run(exe,case,(settings[0],settings[1],38),0,0))
        lab = {'LAB_TOP':15, 'LAB_DRAG':0, 'LAB_GRIP':15}
        tuned = run(exe,(1,1,2),(90,99999,56),0,0,lab=lab,steer_damp=2,steer_deadzone=6)
        tuned['lab_settings'] = lab
        assert tuned['completion'], tuned
        print('TUNED UNBOOSTED (not stock):', tuned, flush=True)
        report=dict(tuned_unboosted_witness=tuned,host_only=True, full_emulator_playthrough=False, physics_step_hz=60,
                    total_completed_witnesses=sum(r['completion'] for r in witnesses),
                    witness_steps=sum(r['steps'] for r in witnesses),
                    stock_unboosted_completed=sum(r['completion'] for r in stock),
                    witnesses=witnesses,stock_unboosted_attempts=stock)
        args.out.parent.mkdir(parents=True,exist_ok=True)
        args.out.write_text(json.dumps(report,indent=2)+'\n')
        print(f"PASS {report['total_completed_witnesses']}/18 timed-boost loop witnesses; {report['witness_steps']} driving steps; stock unboosted {report['stock_unboosted_completed']}/18")

if __name__=='__main__': main()
