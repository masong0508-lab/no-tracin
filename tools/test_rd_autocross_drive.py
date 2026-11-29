#!/usr/bin/env python3
"""External controller-only Autocross route probe; never writes guest state."""
import argparse,hashlib,json,math
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from verify_mgba_timing import symbols,s32
from test_mgba_race_classes import tap,byte,A,B,START,UP,DOWN,LEFT,RIGHT
from test_rd_loop_maneuver import dot,vsub,vadd,vmul,norm,project

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('rom','elf','dll','data','out'):p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--frames',type=int,default=900);p.add_argument('--speed',type=float,default=4.5);p.add_argument('--lookahead',type=float,default=110)
    a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    m=json.loads(a.data.read_text())['maps'][2]
    pts=[tuple(((v[k]+v[k+3])/2-m['transform_origin'][k])/2 for k in range(3)) for v in m['source_sections'][0]]
    pts.append(pts[0]);d=[0.]
    for u,v in zip(pts,pts[1:]):d.append(d[-1]+norm(vsub(v,u)))
    sy=symbols(a.elf);e=Emulator(a.dll,a.rom);rows=[]
    try:
        e.run(180);tap(e,START);tap(e,UP);tap(e,UP);tap(e,A)
        for _ in range(3):e.tap(DOWN)
        for _ in range(3):e.tap(RIGHT)
        assert byte(e,sy['g_opt']+16)==3
        e.tap(B);tap(e,DOWN);tap(e,DOWN);tap(e,A)
        for _ in range(4):
            if e.read32(sy['g_track'])==sy['g_tracks']+8*68:break
            tap(e,256)
        for want in (1,2):
            for _ in range(4):
                if e.read32(sy['g_track'])==sy['g_tracks']+(8+want)*68:break
                tap(e,RIGHT)
            assert e.read32(sy['g_track'])==sy['g_tracks']+(8+want)*68
        e.run(24,A);e.run(200);c=sy['g_car'];g=sy['g_frames'];assert e.read32(sy['g_race']+4)==10
        def pos(addr,div=256):return tuple(s32(e.read32(addr+4*k))/div for k in range(3))
        reset0=e.read32(sy['rd_reset_serial']);frame0=e.read32(g);prev=None;total=0
        for f in range(0,a.frames,4):
            xyz=pos(c);right=pos(sy['ax_r'],16384);vel=pos(c+12)
            opts=[]
            for j in range(len(pts)-1):
                q,loc=project(xyz,pts[j],pts[j+1]);opts.append((norm(vsub(xyz,loc)),j,q))
            err,j,q=min(opts);along=d[j]+q*(d[j+1]-d[j])
            if prev is not None:total+=(along-prev+d[-1]/2)%d[-1]-d[-1]/2
            prev=along;target=(along+a.lookahead)%d[-1];i=next(i for i in range(len(pts)-1) if d[i+1]>=target)
            goal=vadd(pts[i],vmul(vsub(pts[i+1],pts[i]),(target-d[i])/max(1,d[i+1]-d[i])))
            steer=dot(vsub(goal,xyz),right)-4*dot(vel,right);speed=norm(vel)
            keys=(A if speed<a.speed else 0)|(RIGHT if steer>3 else LEFT if steer<-3 else 0)
            reset=e.read32(sy['rd_reset_serial']);rows.append(dict(frame=f,xyz=xyz,segment=j,distance=round(err,3),speed=round(speed,3),keys=keys,reset=reset,route_progress=round(total,2)))
            if reset!=reset0:break
            e.run(4,keys)
        e.capture(a.out/'end.png');result=dict(rom_sha256=hashlib.sha256(a.rom.read_bytes()).hexdigest(),reset_before=reset0,reset_after=e.read32(sy['rd_reset_serial']),route_progress=round(total,2),route_length=round(d[-1],2),first_segment=rows[0]['segment'],last_segment=rows[-1]['segment'],min_distance=min(r['distance'] for r in rows),max_distance=max(r['distance'] for r in rows),errors=e.errors,video_frames=rows[-1]['frame'],rendered_frames=e.read32(g)-frame0)
        (a.out/'autocross.json').write_text(json.dumps(dict(result=result,trace=rows),indent=2)+'\n');print(result,flush=True)
        assert result['reset_before']==result['reset_after'] and total>1600 and result['last_segment']>=8 and e.errors==0,result
    finally:e.close()
if __name__=='__main__':main()
