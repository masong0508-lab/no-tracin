#!/usr/bin/env python3
"""Airborne native spatial index and multi-surface geometry query, not game physics.

The donor contains X-strip cutoffs, offset counts, and five-word AABBs/face IDs.
Independently check every AABB against the decoded transformed polygon. All
coordinates stay in original units/axes. No flag is interpreted as drivable.
"""
from __future__ import annotations
import argparse, bisect, json, math, pathlib, random, struct
from airborne_extract import BASE, dsp_float, require, load, regions, road_banks

EPS = 0.0625  # independent stored float rounding, not invented road widening

def decode_index(data, bank):
    def words(addr,n):
        require(addr % 4 == 0 and BASE <= addr <= BASE+len(data)-n*4, 'invalid index pointer')
        return struct.unpack_from(f'<{n}I', data, addr-BASE)
    h=bank['header']; n=h[3]; count=len(bank['faces'])
    offsets=words(h[7],n+1); cut_words=words(h[8],n+1)
    cuts=tuple(map(dsp_float,cut_words[:-1]))
    require(h[7]+4*(n+1)==h[6] and h[6]+4*n==h[8], 'bad source index table lengths')
    require(h[5]+20*offsets[-1]==h[7], 'bad source AABB section length')
    require(offsets[0]==0 and all(a<=b for a,b in zip(offsets,offsets[1:])), 'bad strip offsets')
    require(cut_words[-1]==0 and all(a<b for a,b in zip(cuts,cuts[1:])), 'bad strip cutoffs')
    boxes={}; bins=[]; max_error=0.; padded=0
    for k in range(n):
        ids=[]
        for j in range(offsets[k],offsets[k+1]):
            rec=words(h[5]+20*j,5); i=rec[4]; box=tuple(map(dsp_float,rec[:4]))
            require(i<count and box[0]<=box[2] and box[1]<=box[3], 'invalid source AABB')
            require(i not in ids, 'duplicate polygon within strip')
            require(i not in boxes or boxes[i]==box, 'inconsistent repeated AABB')
            require(box[0]<=cuts[k]+EPS and (k==0 or box[2]>=cuts[k-1]-EPS), 'polygon assigned to wrong strip')
            if i not in boxes:
                v=bank['faces'][i]['vertices']; g=(min(p[0] for p in v),min(p[1] for p in v),max(p[0] for p in v),max(p[1] for p in v))
                expansion=tuple((a-b)*(1 if j<2 else -1) for j,(a,b) in enumerate(zip(g,box)))
                errors=[min(abs(d),abs(d-120)) for d in expansion]
                require(max(errors)<=EPS, 'source bounding box does not support decoded transform')
                max_error=max(max_error,*errors);padded+=sum(d>60 for d in expansion)
            boxes[i]=box;ids.append(i)
        bins.append(tuple(ids))
    require(len(boxes)==count, 'source index fails to cover every face')
    for k,ids in enumerate(bins):
        chosen=set(ids);lo=cuts[k-1] if k else -math.inf;hi=cuts[k]
        require(all(i in chosen for i,b in boxes.items() if b[0]<hi-EPS and b[2]>lo+EPS), 'missing overlapping source strip entry')
    return dict(cuts=cuts,offsets=offsets,bins=bins,boxes=[boxes[i] for i in range(count)],auxiliary_words=words(h[6],n),max_aabb_rounding_error=max_error,padded_aabb_sides=padded,entries=offsets[-1])

def plane(vertices):
    a=vertices[0]; best=None; size=0.
    for i in range(1,len(vertices)-1):
        b,c=vertices[i:i+2];u=[b[k]-a[k] for k in range(3)];v=[c[k]-a[k] for k in range(3)]
        n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]);s=sum(x*x for x in n)
        if s>size:best=n;size=s
    if not best or abs(best[2]) < math.sqrt(size)*1e-6:return None
    return (a,best)

def contains(v,x,y):
    inside=False
    for a,b in zip(v,v[1:]+v[:1]):
        dx=b[0]-a[0];dy=b[1]-a[1]; cross=dx*(y-a[1])-dy*(x-a[0]);length=math.hypot(dx,dy)
        if length and abs(cross)<=1e-7*length and min(a[0],b[0])-1e-7<=x<=max(a[0],b[0])+1e-7 and min(a[1],b[1])-1e-7<=y<=max(a[1],b[1])+1e-7:return True
        if (a[1]>y)!=(b[1]>y) and x < a[0]+(y-a[1])*dx/dy:inside=not inside
    return inside

class Bank:
    def __init__(self,data,bank):
        self.bank=bank;self.index=decode_index(data,bank);self.planes=[plane(f['vertices']) for f in bank['faces']]
    def candidates(self,x,y):
        cuts=self.index['cuts']; bins=self.index['bins']; boxes=self.index['boxes']
        start=bisect.bisect_left(cuts,x-EPS);end=bisect.bisect_left(cuts,x+EPS)
        ids=set(i for k in range(start,min(end+1,len(bins))) for i in bins[k])
        return [i for i in sorted(ids) if boxes[i][0]-EPS<=x<=boxes[i][2]+EPS and boxes[i][1]-EPS<=y<=boxes[i][3]+EPS]
    def hit(self,i,x,y):
        p=self.planes[i]
        if p is None:return None
        f=self.bank['faces'][i]
        if not contains(f['vertices'],x,y):return None
        a,n=p;return (i,a[2]-(n[0]*(x-a[0])+n[1]*(y-a[1]))/n[2],f['flags'])
    def query(self,x,y,brute=False):
        # Brute force independent from original index; geometry-only AABB for speed.
        if brute:
            ids=(i for i,f in enumerate(self.bank['faces']) if min(p[0] for p in f['vertices'])-EPS<=x<=max(p[0] for p in f['vertices'])+EPS and min(p[1] for p in f['vertices'])-EPS<=y<=max(p[1] for p in f['vertices'])+EPS)
        else:ids=self.candidates(x,y)
        return [h for i in ids if (h:=self.hit(i,x,y)) is not None]

def audit(data,banks,random_queries=100):
    out=[];rng=random.Random(2700)
    for bank in banks:
        b=Bank(data,bank); ix=b.index; queries=[]; allboxes=ix['boxes'];
        # Every face contributes a test, plus random positions and strip boundaries.
        for f in bank['faces']:
            v=f['vertices'];queries.append((sum(p[0] for p in v)/len(v),sum(p[1] for p in v)/len(v)))
        xmin=min(r[0] for r in allboxes);xmax=max(r[2] for r in allboxes);ymin=min(r[1] for r in allboxes);ymax=max(r[3] for r in allboxes)
        queries.extend((rng.uniform(xmin,xmax),rng.uniform(ymin,ymax)) for _ in range(random_queries))
        queries.extend((x,rng.uniform(ymin,ymax)) for x in ix['cuts'] if xmin<=x<=xmax)
        # Precompute geometry-only bounding boxes for independent exhaustive candidate comparisons.
        gb=[]
        for f in bank['faces']:
            v=f['vertices'];gb.append((min(p[0] for p in v),min(p[1] for p in v),max(p[0] for p in v),max(p[1] for p in v)))
        tested=0; multi=0;distinct=0;maxcand=0;totalcand=0;maxsep=0.
        for x,y in queries:
            actual=b.query(x,y);expected=[h for i,g in enumerate(gb) if g[0]-EPS<=x<=g[2]+EPS and g[1]-EPS<=y<=g[3]+EPS and (h:=b.hit(i,x,y)) is not None]
            require(actual==expected,'indexed query differs from independent geometry scan');tested+=1;c=len(b.candidates(x,y));maxcand=max(maxcand,c);totalcand+=c
            if len(actual)>1:
                multi+=1;sep=max(h[1] for h in actual)-min(h[1] for h in actual);maxsep=max(maxsep,sep);distinct+=sep>1
        out.append(dict(bank=bank['bank'],faces=len(bank['faces']),source_index_entries=ix['entries'],strips=len(ix['bins']),max_strip_candidates=max(map(len,ix['bins'])),max_AABB_rounding_error=ix['max_aabb_rounding_error'],padded_AABB_sides=ix['padded_aabb_sides'],height_query_supported_faces=sum(p is not None for p in b.planes),verified_queries=tested,multiple_face_queries=multi,distinct_height_queries=distinct,maximum_height_separation_raw=maxsep,mean_AABB_candidates=totalcand/tested,max_AABB_candidates=maxcand))
    return out

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('rom_zip',type=pathlib.Path);ap.add_argument('--output',type=pathlib.Path,required=True);a=ap.parse_args();rev,chips=load(a.rom_zip);road,_,_=regions(rev,chips);report=audit(road,road_banks(road,rev));a.output.write_text(json.dumps(dict(revision=rev,banks=report),indent=2)+'\n')
if __name__=='__main__':main()
