#!/usr/bin/env python3
"""Read-only closed-loop controller experiment, not a gameplay rail.

The harness reads vehicle position and orientation, computes a steering key
from the private source cross sections, and presses only real GBA buttons.
The probe reports observed apex and exit contacts separately and flags
CAR_LOOP. Require continuous pose samples, ordered source-section passage, apex and
exit wheel support, and no CAR_LOOP for a completion witness.
The game never reads this test route.
"""
import argparse,json,math
from pathlib import Path
from private_mgba_all32x_smoke import Emulator
from test_mgba_race_classes import tap,byte,A,B,START,RIGHT,LEFT,UP,DOWN
from verify_mgba_timing import symbols,s32

def vsub(a,b):return tuple(x-y for x,y in zip(a,b))
def vadd(a,b):return tuple(x+y for x,y in zip(a,b))
def vmul(a,k):return tuple(x*k for x in a)
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def norm(a):return math.sqrt(dot(a,a))
def project(p,a,b):
    v=vsub(b,a);f=max(0,min(1,dot(vsub(p,a),v)/max(1,dot(v,v))))
    return f,vadd(a,vmul(v,f))

def run(a,slot,engine,tyres,lookahead,boost_at):
    sy=symbols(a.elf);m=json.loads(a.data.read_text())['maps'][slot]
    route,first,apex,last=(1,33,43,49) if slot==0 else (0,163,178,189)
    pts=[tuple(((v[k]+v[k+3])/2-m['transform_origin'][k])/2 for k in range(3)) for v in m['source_sections'][route]]
    d=[0.]
    for j in range(first,last+5):d.append(d[-1]+norm(vsub(pts[j+1],pts[j])))
    e=Emulator(a.dll,a.rom);rows=[];maxseg=first;prev_seg=first;upside=False;crossed=False;wrongmode=False
    try:
        e.run(180);tap(e,START)
        preset=getattr(a,'preset',0);vehicle=getattr(a,'vehicle',0);motion=getattr(a,'motion',0)
        if engine or tyres or preset or motion:
            tap(e,UP);tap(e,UP);tap(e,A)
            for _ in range(2):e.tap(DOWN)
            for _ in range(motion):e.tap(RIGHT)
            assert byte(e,sy['g_opt']+15)==motion
            e.tap(DOWN)
            for _ in range(preset):e.tap(RIGHT)
            assert byte(e,sy['g_opt']+16)==preset
            for _ in range(2):e.tap(DOWN)
            for _ in range(engine):e.tap(RIGHT)
            e.tap(DOWN)
            for _ in range(tyres):e.tap(RIGHT)
            assert byte(e,sy['g_opt']+1)==engine and byte(e,sy['g_opt']+2)==tyres
            e.tap(B);tap(e,DOWN);tap(e,DOWN)
        tap(e,A)
        for _ in range(4):
            if e.read32(sy['g_track'])==sy['g_tracks']+8*68:break
            tap(e,256)
        if slot:tap(e,RIGHT)
        assert e.read32(sy['g_track'])==sy['g_tracks']+(8+slot)*68
        if 'rd_scene_enabled' in sy and a.road_only:
            if byte(e,sy['rd_scene_enabled']):tap(e,4)
            assert byte(e,sy['rd_scene_enabled'])==0
        if 'rd_vehicle_kind' in sy:
            for _ in range((vehicle-byte(e,sy['rd_vehicle_kind']))%4):tap(e,4|128)
            assert byte(e,sy['rd_vehicle_kind'])==vehicle
        tap(e,UP);assert byte(e,sy['rd_practice'])==1
        e.run(24,A);e.run(200)
        c=sy['g_car'];frame=0;last_y=-1e9;top=None
        reset0=e.read32(sy['rd_reset_serial']) if 'rd_reset_serial' in sy else None
        departed=False
        def pos(addr,div=256):return tuple(s32(e.read32(addr+k*4))/div for k in range(3))
        for frame in range(0,900,4):
            p=pos(c);fwd=pos(sy['ax_f'],16384);right=pos(sy['ax_r'],16384);up=pos(sy['ax_u'],16384);vel=pos(c+12)
            # Use nearby 3-D segment, maintaining continuous progress. The
            # test controller is free to go off-road; it does not move the car.
            opts=[]
            for i in range(max(first,prev_seg-1),min(last+3,prev_seg+3)+1):
                f,q=project(p,pts[i],pts[i+1]);opts.append((norm(vsub(p,q)),i,f,q))
            dist,seg,f,q=min(opts);prev_seg=seg;maxseg=max(maxseg,seg)
            travel=d[seg-first]+f*(d[seg-first+1]-d[seg-first]);goal=min(d[-1],travel+lookahead)
            j=seg
            while j<last+4 and d[j-first+1]<goal:j+=1
            fac=(goal-d[j-first])/max(1,d[j-first+1]-d[j-first]);target=vadd(pts[j],vmul(vsub(pts[j+1],pts[j]),fac))
            lateral=dot(vsub(target,p),right);lat_speed=dot(vel,right)
            steer=lateral-4*lat_speed
            key=A|(RIGHT if steer>3 else LEFT if steer<-3 else 0)
            if travel>boost_at:key|=256
            if a.depart_side and (departed or seg>=first+4):
                departed=True;key=A|(LEFT if a.depart_side=='left' else RIGHT)
            # Car mode is read by member offset from car.h, validated via nm
            # and existing layout; no RAM writes.
            mode=s32(e.read32(c+56)) # car.h: mode follows 14 s32 members
            wrongmode|=mode==2
            loads=[s32(e.read32(sy['hub_load']+4*k)) for k in range(4)]
            row=dict(frame=frame,p=p,seg=seg,dist=round(dist,2),speed=norm(vel),up_y=up[1],loads=loads,keys=key,mode=mode);rows.append(row)
            if p[1]>last_y:last_y=p[1];top=row
            if seg>=apex-1 and p[1]>pts[apex][1]-35 and up[1]<-.6 and sum(x>0 for x in loads)>=2:upside=True
            if departed and dist>100 and not sum(x>0 for x in loads):
                e.capture(a.out/f'rd{slot}-departure.png');break
            if upside and seg>=last and p[1]<pts[last][1]+30 and up[1]>.6 and sum(x>0 for x in loads)>=2:
                crossed=True;e.capture(a.out/f'rd{slot}-exit.png');break
            e.run(4,key)
        assert e.errors==0
        max_jump=max((norm(vsub(b['p'],a['p'])) for a,b in zip(rows,rows[1:])),default=0)
        max_error=max(v['dist'] for v in rows)
        seen={v['seg'] for v in rows}
        reset1=e.read32(sy['rd_reset_serial']) if reset0 is not None else None
        continuous=max_jump<65 and max_error<50 and all(i in seen for i in range(first,last+1)) and reset0==reset1
        side_exit=departed and rows[-1]['dist']>100 and all(x<=0 for x in rows[-1]['loads']) and reset0==reset1 and not wrongmode
        row=dict(continuous=continuous,reset_before=reset0,reset_after=reset1,side_exit=side_exit,max_4frame_displacement=max_jump,max_route_distance=max_error,all_segments_seen=all(i in seen for i in range(first,last+1)),slot=slot,vehicle=vehicle,preset=preset,motion=motion,engine=engine,tyres=tyres,lookahead=lookahead,boost_at=boost_at,peak_height=last_y,maxseg=maxseg,apex_contact=upside,exit_contact=crossed,loop_mode_seen=wrongmode,errors=e.errors,top=top)
        (a.out/f'rd{slot}-e{engine}-t{tyres}-l{lookahead}-b{boost_at}.json').write_text(json.dumps(dict(result=row,trace=rows),indent=2)+'\n');print(row,flush=True)
        if a.require_completion:assert upside and crossed and not wrongmode and continuous and reset0 is not None, row
        if a.depart_side:assert side_exit, row
        return row
    finally:e.close()

if __name__=='__main__':
    p=argparse.ArgumentParser();
    for k in ('rom','elf','dll','data','out'):p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--motion',type=int,choices=range(3),default=0);p.add_argument('--vehicle',type=int,choices=range(4),default=0);p.add_argument('--preset',type=int,choices=range(6),default=0);p.add_argument('--depart-side',choices=['left','right']);p.add_argument('--road-only',action='store_true');p.add_argument('--require-completion',action='store_true');p.add_argument('--slots',default='0,1');p.add_argument('--engine',type=int,default=0);p.add_argument('--tyres',type=int,default=0);p.add_argument('--lookahead',type=int,default=80);p.add_argument('--boost-at',type=int,default=600);a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    for slot in map(int,a.slots.split(',')):run(a,slot,a.engine,a.tyres,a.lookahead,a.boost_at)
