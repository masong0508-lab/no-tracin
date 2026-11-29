import sys, re,time, math
from pathlib import Path
import numpy as np, networkx as nx
from skimage.morphology import skeletonize
sys.path.insert(0,str(Path(__file__).parent))
from import_vrd_32x_explorer import skeleton_route
s=(Path('/mnt/data/no-tracin-work/build/vr-deluxe-hifi/vrd32x_study_data.h')).read_text()
def arr(name):
 m=re.search(r'static const u16 '+name+r'\[\d+\] = \{(.*?)\};',s,re.S)
 if not m: raise ValueError(name)
 return np.fromstring(m.group(1).replace('\n',''),sep=',',dtype=np.uint16)
for slot in range(5):
 t=time.monotonic()
 lookup=arr(f'vrd_study_tile_{slot}'); data=arr(f'vrd_study_height_{slot}').reshape(-1,16,16)
 mask=np.zeros((1024,1024),bool)
 for i,k in enumerate(lookup):
  if k:
   z,x=divmod(i,64);mask[z*16:z*16+16,x*16:x*16+16]=data[k-1]!=65535
 sk=skeletonize(mask)
 nodes=set(map(tuple,np.argwhere(sk)))
 graph=nx.Graph();graph.add_nodes_from(nodes)
 for y,x in nodes:
  for dy,dx in ((1,0),(0,1),(1,1),(1,-1)):
   w=(y+dy,x+dx)
   if w in nodes:graph.add_edge((y,x),w,weight=math.hypot(dy,dx))
 components=sorted(nx.connected_components(graph),key=len,reverse=True)
 G=graph.subgraph(components[0]).copy()
 degrees=np.array([d for _,d in G.degree()]); cycles=nx.cycle_basis(G)
 sizes=sorted([sum(math.hypot(p[i][0]-p[i-1][0],p[i][1]-p[i-1][1]) for i in range(len(p))) for p in cycles],reverse=True)
 print('slot',slot,'valid',mask.sum(),'skeleton',len(nodes),'main',len(G),'degrees',dict(zip(*np.unique(degrees,return_counts=True))), 'cycles',len(cycles),'lengths',sizes[:10], 'seconds',round(time.monotonic()-t,2),flush=True)
