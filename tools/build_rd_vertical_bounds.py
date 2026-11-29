#!/usr/bin/env python3
"""Derive conservative near/far placement bounds from the protected source bank."""
import argparse,json,math
from pathlib import Path

def camera_tree(instances):
    """Stackless preorder BVH for the rounded, placed near geometry.

    An escape index skips the entire subtree. Dynamic scene flags stay in
    the runtime; only the same statically excluded models are omitted.
    """
    leaves=[]
    for i,o in enumerate(instances):
        if 26<=o['model']<=29 or 48<=o['model']<=50:
            continue
        v=o['vertices']; assert v and i<255
        lo=tuple(min(p[k] for p in v) for k in range(3))
        hi=tuple(max(p[k] for p in v) for k in range(3))
        assert all(-32768<=x<=32767 for x in lo+hi)
        leaves.append((i,lo,hi))
    nodes=[]
    def visit(group):
        lo=tuple(min(v[1][k] for v in group) for k in range(3))
        hi=tuple(max(v[2][k] for v in group) for k in range(3))
        at=len(nodes); nodes.append(None)
        if len(group)>1:
            # Longest centroid span, stable tie breaking by source index.
            k=max(range(3),key=lambda k:max(v[1][k]+v[2][k] for v in group)-min(v[1][k]+v[2][k] for v in group))
            group=sorted(group,key=lambda v:(v[1][k]+v[2][k],v[0]))
            mid=len(group)//2; visit(group[:mid]); visit(group[mid:])
        nodes[at]=(lo+hi,len(nodes),group[0][0] if len(group)==1 else 255)
    if leaves: visit(leaves)
    assert len(nodes)<65536
    return nodes

def generate(data):
    lines=['/* ROM-only bounds of exact near and far placed meshes. */']
    for slot,m in enumerate(data['maps']):
        rows=[]
        for o in m['instances']:
            p=o['vertices']+o['far_vertices']; assert p
            lo=[min(v[k] for v in p) for k in range(3)];hi=[max(v[k] for v in p) for k in range(3)]
            x,y,z=[(a+b)//2 for a,b in zip(lo,hi)]
            # Include half-unit residuals, -1 terrain offset and transform rounding.
            radius=math.isqrt(max((v[0]-x)**2+(v[2]-z)**2 for v in p))+4
            half=max(y-lo[1],hi[1]-y)+3
            assert all(-32768<=v<=32767 for v in (x,y,z)) and radius<65536 and half<65536
            rows.append(f'{{{x},{y},{z},{radius},{half}}}')
        lines.append(f'static const RdSceneBound rd_scene_bound_{slot}[]={{'+','.join(rows)+'};')
    lines.append('static const RdSceneBound *const rd_scene_bound[]={rd_scene_bound_0,rd_scene_bound_1,rd_scene_bound_2};')
    counts=[]
    for slot,m in enumerate(data['maps']):
        nodes=camera_tree(m['instances']); counts.append(len(nodes))
        rows=['{{'+','.join(map(str,b))+'},'+str(escape)+','+str(i)+'}' for b,escape,i in nodes]
        lines.append(f'static const RdCamNode rd_camera_nodes_{slot}[]={{'+','.join(rows)+'};')
    lines.append('static const RdCamNode *const rd_camera_nodes[]={rd_camera_nodes_0,rd_camera_nodes_1,rd_camera_nodes_2};')
    lines.append('static const u16 rd_camera_node_counts[]={'+','.join(map(str,counts))+'};')
    return '\n'.join(lines)+'\n'
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('model_bank',type=Path);p.add_argument('out',type=Path);a=p.parse_args();a.out.write_text(generate(json.loads(a.model_bank.read_text())))
