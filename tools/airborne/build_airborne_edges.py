#!/usr/bin/env python3
"""Optional contrast overlays: exact exterior and material-boundary source edges.
Material classes are adapted, not proven native arcade meanings. No geometry
is changed. Noncoincident edges are not matched by tolerance or fabricated."""
from pathlib import Path
from collections import defaultdict
import sys, math
from build_airborne_acceleration import rows

def build(data):
 s=(data/'airborne_play_data.h').read_text();out=['/* Generated exact source edge masks and source-normal shading. */'];counts=[]
 for bank in range(6):
  v=rows(s,f'air_v{bank}');p=rows(s,f'air_p{bank}');ed=defaultdict(list);mask=[0]*len(p)
  for k,(f,n,c) in enumerate(p):
   for i in range(n):ed[tuple(sorted((tuple(v[f+i]),tuple(v[f+(i+1)%n]))))].append((k,i,c//4))
  for edge,refs in ed.items():
   if len(refs)>2 or edge[0]==edge[1] or not any(r[2]==1 for r in refs):continue
   if len(refs)==2 and all(r[2]==1 for r in refs):continue
   for k,i,mat in refs:
    if mat==1:mask[k]|=1<<i
  colors=[]
  for f,n,c in p:
   a,b,d=v[f:f+3];u=[b[i]-a[i] for i in range(3)];w=[d[i]-a[i] for i in range(3)]
   cross=[u[(i+1)%3]*w[(i+2)%3]-u[(i+2)%3]*w[(i+1)%3] for i in range(3)];length=math.sqrt(sum(k*k for k in cross))
   # Orient toward upward; preserve the original flat-face shade. Add at
   # most one shade of contrast on inclined geometry, never change class.
   if cross[1]<0:cross=[-k for k in cross]
   delta=(cross[0]*.65+cross[2]*.45)/max(1,length)
   shade=max(0,min(3,(c&3)+(1 if delta>.24 else -1 if delta<-.24 else 0)))
   colors.append((c&~3)|shade)
  out.append(f'static const u8 air_terrain{bank}[]={{');out.extend(','.join(map(str,colors[i:i+40]))+',' for i in range(0,len(colors),40));out.append('};')
  counts.append(sum(x.bit_count() for x in mask));out.append(f'static const u8 air_edges{bank}[]={{');out.extend(','.join(map(str,mask[i:i+40]))+',' for i in range(0,len(mask),40));out.append('};')
 out.append('static const u8 *const air_edge_masks[6]={'+','.join(f'air_edges{i}' for i in range(6))+'};')
 out.append('static const u8 *const air_terrain_shades[6]={'+','.join(f'air_terrain{i}' for i in range(6))+'};')
 # Stable directional light baked from source local face geometry. The source
 # colors and unmodified geometry remain available in GEN FAST / GEN SLOW.
 for name in ('car2','car2wing'):
  v=rows(s,'air_'+name+'_v');f=rows(s,'air_'+name+'_f');colors=[]
  for *ids,n,c in f:
   a,b,d=(v[j] for j in ids[:3]);u=[b[i]-a[i] for i in range(3)];w=[d[i]-a[i] for i in range(3)]
   cross=[u[(i+1)%3]*w[(i+2)%3]-u[(i+2)%3]*w[(i+1)%3] for i in range(3)];length=math.sqrt(sum(k*k for k in cross))
   # Two-sided local lighting: upward surfaces bright; side panels darker.
   light=abs(cross[1]*.86+cross[0]*.40+cross[2]*.30)/max(1,length)
   shade=max(0,min(3,int((1-light)*3.9)))
   colors.append((c&~3)+shade)
  out.append('static const u8 air_'+name+'_shaded[]={'+','.join(map(str,colors))+'};')
 (data/'airborne_edge_data.h').write_text('\n'.join(out)+'\n');print('Exact material edge counts:',counts)
if __name__=='__main__':build(Path(sys.argv[1]))
