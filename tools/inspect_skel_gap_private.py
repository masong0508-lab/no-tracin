from pathlib import Path
import sys,re, numpy as np, networkx as nx, math
from skimage.morphology import skeletonize
from PIL import Image, ImageDraw
s=Path('/mnt/data/no-tracin-work/build/vr-deluxe-hifi/vrd32x_study_data.h').read_text()
def arr(name):
 m=re.search(r'static const u16 '+name+r'\[\d+\] = \{(.*?)\};',s,re.S)
 return np.fromstring(m.group(1).strip().rstrip(','),sep=',',dtype=np.uint16)
slot=3
look=arr(f'vrd_study_tile_{slot}');vals=arr(f'vrd_study_height_{slot}').reshape(-1,16,16)
mask=np.zeros((1024,1024),np.uint8)
for i,k in enumerate(look):
 if k:z,x=divmod(i,64);mask[z*16:z*16+16,x*16:x*16+16]=vals[k-1]!=65535
sk=skeletonize(mask>0);nodes=set(map(tuple,np.argwhere(sk)))
G=nx.Graph();G.add_nodes_from(nodes)
for y,x in nodes:
 for dy,dx in ((1,0),(0,1),(1,1),(1,-1)):
  if (y+dy,x+dx) in nodes:G.add_edge((y,x),(y+dy,x+dx),weight=math.hypot(dy,dx))
E=[n for n,d in G.degree() if d==1]
print('endpoints',len(E),'coords',E)
for v in E:
 others=sorted([(math.dist(v,u),u) for u in E if u!=v])
 print(v,'near',[(round(d,1),u) for d,u in others[:3]])
print('distances endpoints from each other')
mx=(0,())
for v in E:
 dist=nx.single_source_dijkstra_path_length(G,v,weight='weight')
 for u in E:
  if u!=v and dist.get(u,0)>mx[0]:mx=(dist[u],(v,u))
print('max geodesic endpoints',mx)
out=Image.new('RGB',(1024,1024),(16,21,31));p=out.load()
for y in range(1024):
 for x in range(1024):
  if mask[y,x]:p[x,1023-y]=(85,95,100)
for y,x in nodes:p[x,1023-y]=(235,220,110)
draw=ImageDraw.Draw(out)
for i,(y,x) in enumerate(E):
 draw.ellipse([x-6,1023-y-6,x+6,1023-y+6],fill=(240,40,40));draw.text((x+7,1023-y+5),str(i),fill=(240,240,240))
source=mx[1]
if source:
 path=nx.shortest_path(G,*source,weight='weight');print('path length',len(path))
 draw.line([(x,1023-y) for y,x in path],fill=(80,200,255),width=2)
p=Path('/mnt/data/no-tracin-work/build/mode3-skeleton-inspection.png');out.save(p);print(p)
