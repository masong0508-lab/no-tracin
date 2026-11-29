#!/usr/bin/env python3
"""ROM-only per-distance cache of the existing GBA route/AI calculations.
Uses the already privately generated route and navigation headers, not new
track geometry. Preserve the C engine's signed truncation and fixed-point
rounding. Regenerate if the route or AI header changes.
"""
import argparse,math,re
from pathlib import Path

def trunc(n,d): return (abs(n)//d)*(-1 if n<0 else 1)
def signed16(v):return (v+32768)%65536-32768

def get(text,name):
    return re.search(r'\b'+name+r'\[\d*\]\s*=\s*\{(.*?)\};',text,re.S)[1]
def rows(text,name):
    return [tuple(map(int,re.findall(r'-?\d+',r))) for r in re.findall(r'\{([^{}]+)\}',get(text,name))]

def generate(track,ai,out):
    report=[]
    with out.open('w') as f:
        f.write('// Owner-private ROM-only exact route geometry and AI lane cache.\n')
        for slot in range(5):
            pts=rows(track,f'vrd_study_{slot}_pts');n=len(pts)
            widths=list(map(int,re.findall(r'\d+',get(track,f'vrd_study_{slot}_half_widths'))))
            paths=[rows(ai,f'ai_{slot}_{c}') for c in range(4)]
            norms=[]
            for i,b in enumerate(pts):
                a=pts[i-1];x,z=a[4]+b[4],-a[3]-b[3]
                l=math.isqrt((x*x+z*z)&0xffffffff)
                if not l:x,z,l=b[4],-b[3],16384
                norms.append((signed16(trunc(x*16384,l)),signed16(trunc(z*16384,l))))
            lap=pts[-1][6]+pts[-1][5];assert len(widths)==n
            f.write(f'static const VrdFastPose vrd_fast_{slot}[{lap}]={{\n');dist=0
            lo,hi=0,0
            for i,p in enumerate(pts):
                q=pts[(i+1)%n];length=p[5];assert length>0 and p[6]==dist
                ix,iz=norms[i];nx,nz=norms[(i+1)%n];inv=65535//length
                lim=max(0,min(widths[i],widths[(i+1)%n])-30)
                for a in range(length):
                    frac=a*inv;rx=ix+((nx-ix)*frac>>16);rz=iz+((nz-iz)*frac>>16)
                    x=p[0]+(p[3]*a>>14);z=p[1]+(p[4]*a>>14)
                    y=p[2]*256+((q[2]-p[2])*frac>>8)
                    ref=p[2]*256+trunc((q[2]-p[2])*a*256,length)
                    head=(p[7]+(signed16(q[7]-p[7])*(frac>>4)>>12))&65535
                    lane=[]
                    for path in paths:
                        p0,p1=path[i],path[i+1]
                        ax=p0[0]+trunc((p1[0]-p0[0])*a,length);az=p0[1]+trunc((p1[1]-p0[1])*a,length)
                        l=((ax-p[0])*p[4]-(az-p[1])*p[3])>>14
                        lane.append(max(-lim,min(lim,l)))
                    lo=min(lo,*lane);hi=max(hi,*lane)
                    f.write('{%d,%d,%d,%d,%d,%d,%d,%d,{%s}},\n'%(x,z,rx,rz,head,i,y,ref,','.join(map(str,lane))))
                    dist+=1
            f.write('};\n');assert dist==lap
            report.append((slot,lap,lo,hi))
        f.write('const VrdFastPose *const vrd_fast_routes[5]={'+','.join(f'vrd_fast_{i}' for i in range(5))+'};\n')
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path);a=p.parse_args();print(generate((a.data/'vrd32x_study_tracks.h').read_text(),(a.data/'vrd32x_ai_data.h').read_text(),a.out or a.data/'vrd32x_route_cache_data.h'))
