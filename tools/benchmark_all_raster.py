#!/usr/bin/env python3
"""Match exact submitted raster queues and background pixels across linked ROMs.
Host checks only; no guest memory modifications or cycle/FPS claims."""
import argparse, collections, concurrent.futures, json, os, pathlib, re, subprocess
p=argparse.ArgumentParser();p.add_argument('--old',type=pathlib.Path,required=True);p.add_argument('--new',type=pathlib.Path,required=True);p.add_argument('--out',type=pathlib.Path,required=True);p.add_argument('--jobs',type=int,default=4);p.add_argument('--style',default='3');p.add_argument('--dither',default='2');p.add_argument('--city',action='store_true');a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
exe=a.out/'probe';subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','tools/arm_checked_smoke.c','-o',str(exe)],check=True)
entries=[('course',i) for i in range(11)]+[('airborne',i) for i in range(6)]+([('city',0)] if a.city else [])
def one(task):
    kind,i,v,build=task
    sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(build/'notracin.elf')],text=True).splitlines() if len(l.split())==3}
    names={'PRESENT':'present','WORLD':'world_draw','RD_MAP':'rd_map','VRD_MAP':'vrd32x_study_map','OPT':'g_opt','MOTION':'car_motion_profile','RANGE':'r_far','RASTER_ADDR':'r_flush','RASTER_FACES':'faces','RASTER_HEADS':'heads','RASTER_COUNT':'face_count','RASTER_TARGET':'target','RASTER_HALF':'half_lines','RASTER_STYLE':'r_graphics_style','RASTER_DITHER':'r_dither_mode','AIR_STATE':'g_air_preview'}
    env=dict(os.environ,NT_STYLE=a.style,NT_DITHER=a.dither)
    if 'source_music_pcm' in sy:env['NT_HAS_MUSIC']='1'
    env.update({'NT_'+k:hex(sy[n]) for k,n in names.items() if n in sy});env['NT_RASTER_HEADS']=hex(sy.get('heads',sy.get('bucket_heads',0)))
    if kind=='airborne':env.update(NT_AIR_PREVIEW='1',NT_AIR_BENCH_ONLY='1',NT_AIR_PRESET='1')
    elif kind=='city':env.update(NT_CITY_BENCH='1')
    else:env.update(NT_RASTER_BENCH='1',NT_FREE='1')
    args=[hex(sy[n]) for n in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')]
    r=subprocess.run([str(exe),str(build/'NoTracin_Original_SH2_Maps.gba'),*args,str(i),'1'],env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
    (a.out/f'{kind}-{i}-{v}.log').write_text(r.stdout)
    rows=[dict(re.findall(r'(\w+)=([0-9a-f]+)',l)) for l in r.stdout.splitlines() if l.startswith('RASTER ')]
    return (kind,i,v,r.returncode,rows,r.stdout.splitlines()[-1])
with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as e:
    results=list(e.map(one,[(k,i,v,b) for k,i in entries for v,b in [('old',a.old),('new',a.new)]]))
lookup={(k,i,v):(rc,rs,last) for k,i,v,rc,rs,last in results}
report=[]
for k,i in entries:
    rc0,old,last0=lookup[k,i,'old'];rc1,new,last1=lookup[k,i,'new'];keys=lambda x:tuple(x[n] for n in ('input','before','count','range','mode'))
    d=collections.defaultdict(list)
    for x in old:d[keys(x)].append(x)
    matches=[];mismatch=[]
    for y in new:
        if d[keys(y)]:
            x=d[keys(y)].pop(0)
            if x['after']!=y['after']:mismatch.append([x,y])
            matches.append((int(x['ops']),int(y['ops'])))
    o=sum(x for x,y in matches);n=sum(y for x,y in matches)
    row=dict(kind=k,index=i,old_exit=rc0,new_exit=rc1,old_frames=len(old),new_frames=len(new),matched=len(matches),mismatches=len(mismatch),old_ops=o,new_ops=n,reduction_pct=round(100*(o-n)/o,3) if o else None,old_result=last0,new_result=last1)
    print(row,flush=True);report.append(row)
(a.out/'summary.json').write_text(json.dumps(report,indent=2)+'\n');assert all(not x['old_exit'] and not x['new_exit'] and x['matched']>0 and x['old_ops']>0 and x['new_ops']>0 and not x['mismatches'] for x in report),report
