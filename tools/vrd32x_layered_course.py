"""Native 32X alternate overpass routing, preserving two independent heights.

The 68000 normal slot 3 has a genuine missing overpass section supplied by
*alternate* lookup slot 3. At the crossing the lower road and upper bridge
are different collision planes. Treating their masks as a planar union
creates an impossible junction; ignoring the alternate leaves only a tiny
staging loop. This reconstructs a single closed *3D-source-layered* circuit
from separately skeletonized, exact-ROM-sampled normal and alternate data.

The source-specific high/low layer is retained at each path node. The course
START position and travel direction have not been compared to original 32X
emulator gameplay, so this is not a claim of finished original race scoring.
"""
import math
import networkx as nx
import numpy as np
from skimage.morphology import skeletonize


def layered_main_cycle(base_mask, bridge_mask, base_heights, bridge_heights,
                       *, world_per_pixel, max_points=230):
    """Return [(layer, row, col), ...] and audit of native-layered loop.

    Source bridge endpoints are joined to corresponding normal road end
    branches *only* when both original height planes agree there. The
    crossing remains unlinked if its original height planes disagree. A
    small source-supported transition is required at each bridge ramp;
    arbitrary straight lines through empty/unverified space are rejected.
    """
    if base_mask.shape != bridge_mask.shape or base_mask.ndim != 2:
        raise ValueError('normal/alternate source masks must match 2D shape')
    side = len(base_mask)
    if side not in (512,1024) or world_per_pixel != 16384//side:
        raise ValueError('unexpected original source mask world calibration')
    if len(base_heights)!=side*side or len(bridge_heights)!=side*side:
        raise ValueError('source height sample count does not match mask')
    if not (30 <= max_points < 256):
        raise ValueError('invalid compact original route point budget')

    g = nx.Graph()
    for layer, mask in enumerate((base_mask,bridge_mask)):
        coords = set(map(tuple,np.argwhere(skeletonize(mask))))
        g.add_nodes_from((layer,y,x) for y,x in coords)
        for y,x in coords:
            for dy,dx in ((1,0),(0,1),(1,1),(1,-1)):
                if (y+dy,x+dx) in coords:
                    g.add_edge((layer,y,x),(layer,y+dy,x+dx),weight=math.hypot(dy,dx))
    main_ends = [n for n,d in g.degree() if n[0]==0 and d==1]
    bridge_ends = [n for n,d in g.degree() if n[0]==1 and d==1]
    if len(main_ends)<2 or len(bridge_ends)<2:
        raise ValueError('source bridge cannot be connected to main course safely')

    # Slot 3's verified alternate geometry is an approximately east-west
    # bridge. The two extremes must connect to source-matched normal road
    # end branches. The alternate's 4 raster skeleton endpoints include
    # branch pixels at each transition, not four independent bridges.
    bridge_start=min(bridge_ends,key=lambda n:(n[2],n[1]))
    bridge_end=max(bridge_ends,key=lambda n:(n[2],n[1]))
    transitions=[]
    max_join_pixels = 24 if side==1024 else 12
    for end in (bridge_start,bridge_end):
        _,y,x=end
        # Both source planes must actually co-exist at the bridge ramp,
        # and agree in native raw height to a tolerance smaller than the
        # original physical crossing (a 2,000+ height-unit separation).
        i=y*side+x
        base_h,bridge_h=base_heights[i],bridge_heights[i]
        if base_h is None or bridge_h is None or abs(base_h-bridge_h)>300:
            raise ValueError('alternate bridge ramp lacks a matching native height plane')
        candidates=sorted((math.hypot(n[1]-y,n[2]-x),n) for n in main_ends)
        if not candidates or candidates[0][0]>max_join_pixels:
            raise ValueError('alternate bridge ramp has no nearby verified main-road endpoint')
        dist,n=candidates[0]
        # The original 68000 MUST support every intermediate point of the
        # ramp join. A shortest-distance guess through unsupported asphalt
        # would invent a road, even though both endpoints were authentic.
        checks=max(abs(n[1]-y),abs(n[2]-x))
        for step in range(checks+1):
            qy=round(y+(n[1]-y)*step/max(1,checks))
            qx=round(x+(n[2]-x)*step/max(1,checks))
            k=qy*side+qx
            bh,ah=base_heights[k],bridge_heights[k]
            if bh is None and ah is None:
                raise ValueError('native bridge ramp crosses unsupported road space')
            if bh is not None and ah is not None and abs(bh-ah)>300:
                raise ValueError('native bridge ramp crosses an actual two-level underpass')
        g.add_edge(end,n,weight=dist)
        main_ends.remove(n)
        transitions.append(dict(bridge=(int(y),int(x)),main=(int(n[1]),int(n[2])),
                                separation_pixels=round(dist,2),native_height_difference=base_h-bridge_h))

    cycles=nx.cycle_basis(g)
    viable=[cycle for cycle in cycles if sum(n[0]==1 for n in cycle)>=10
            and sum(n[0]==0 for n in cycle)>=30]
    if not viable:
        raise ValueError('no source-connected normal+alternate 3D course loop')
    def length(cycle):
        return sum(float(g[cycle[i]][cycle[(i+1)%len(cycle)]]['weight']) for i in range(len(cycle)))
    best=max(viable,key=length)
    original_length=length(best)*world_per_pixel
    if original_length>65535 or original_length<8000:
        raise ValueError('layered source circuit would exceed GBA route encoding')

    # Start on the normal road and as far from the overpass as possible;
    # this provisional FREE DRIVE spawn is not an original start/finish.
    junction_y=(bridge_start[1]+bridge_end[1])//2
    junction_x=(bridge_start[2]+bridge_end[2])//2
    start=max((i for i,n in enumerate(best) if n[0]==0),
              key=lambda i:(best[i][1]-junction_y)**2+(best[i][2]-junction_x)**2)
    ordered=best[start:]+best[:start]
    # The cycle is ordered along graph edges. Evenly decimate while
    # preserving both native layers and the original source bridge path.
    stride=max(1,math.ceil(len(ordered)/max_points))
    sampled=ordered[::stride]
    if len(sampled)<30 or not any(n[0]==1 for n in sampled):
        raise ValueError('native source route sampling discarded the bridge')
    for layer,y,x in sampled:
        if not (base_mask if layer==0 else bridge_mask)[y,x]:
            raise ValueError('native 3D route stepped outside its own source layer')
    report=dict(route_kind='NATIVE_68000_NORMAL_AND_ALTERNATE_3D_SOURCE_LOOP',
                source_game_mode=3, source_alternate_mode=3,
                original_pixel_path_length=round(length(best),2),
                gba_world_route_length_estimate=round(original_length),
                sampled_route_points=len(sampled),
                source_bridge_points=sum(n[0]==1 for n in sampled),
                bridge_transitions=transitions,
                original_start_finish_verified=False,
                distinct_source_overpass_and_underpass=True)
    return sampled,report
