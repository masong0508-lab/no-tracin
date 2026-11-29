from pathlib import Path
p=Path('/mnt/data/no-tracin-work/tools/import_vrd_32x_explorer.py')
s=p.read_text()
def rep(old,new):
 global s
 assert old in s, old[:130]
 s=s.replace(old,new)
rep('    from tools.vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity, tile_priority_faces', '    from tools.vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity, tile_priority_faces\n    from tools.vrd32x_layered_course import layered_main_cycle')
rep('    from vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity, tile_priority_faces','    from vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity, tile_priority_faces\n    from vrd32x_layered_course import layered_main_cycle')
rep('def make_route(heights, mask, slot, dist_to_edge):\n    pts=skeleton_route(mask)', '''def make_route(heights, mask, slot, dist_to_edge, *, layered=None,
               bridge_heights=None, bridge_dist=None):
    # Layer 1 exists only for the actual original 68000 alternate overpass.
    # It is NOT merged with lower-road height at the same planar crossing.
    pts=layered if layered is not None else [(0,y,x) for y,x in skeleton_route(mask)]''')
rep('    raw_vals=[h for h in heights if h is not None]\n    low=min(raw_vals)', '''    raw_vals=[h for h in heights if h is not None]
    if bridge_heights is not None:
        raw_vals.extend(h for h in bridge_heights if h is not None)
    low=min(raw_vals)''')
rep('    for i,(y,x) in enumerate(pts):\n        yn,xn=pts[(i+1)%len(pts)]', '''    for i,(layer,y,x) in enumerate(pts):
        _,yn,xn=pts[(i+1)%len(pts)]''')
rep('        raw=heights[y*SIDE+x]', '''        raw=(bridge_heights if layer else heights)[y*SIDE+x]
        if raw is None:
            raise ValueError('layered main route left its exact source-height layer')''')
rep('        nxtnext=pts[(i+2)%len(pts)];ex=(nxtnext[1]-xn)*PIXEL_WORLD;ez=(nxtnext[0]-yn)*PIXEL_WORLD', '''        nxtnext=pts[(i+2)%len(pts)];ex=(nxtnext[2]-xn)*PIXEL_WORLD;ez=(nxtnext[1]-yn)*PIXEL_WORLD''')
rep('        width=max(24,min(170, int(dist_to_edge[y,x]*PIXEL_WORLD*.8)))', '''        active_dist=bridge_dist if layer else dist_to_edge
        width=max(24,min(170, int(active_dist[y,x]*PIXEL_WORLD*.8)))''')
rep('                        heading=heading,radius=radius,half_width=width,flags=0,verge=12))', '''                        heading=heading,radius=radius,half_width=width,
                        native_source_layer=layer,flags=0,verge=12))''')
rep('        mask=np.array([h is not None for h in samples],dtype=bool).reshape((SIDE,SIDE))', '''        mask=np.array([h is not None for h in samples],dtype=bool).reshape((SIDE,SIDE))
        bridge_surface=None
        bridge_samples=None
        bridge_mask=None
        bridge_report=None
        if slot==3:
            # THE original 68000 contains an independently selected elevated
            # overpass lookup for mode 3. It closes the otherwise-broken
            # circuit and crosses the original underpass at a different Y.
            bridge_surface=RoadSurface(source,3,True,verify_identity=False)
            bridge_side,bridge_samples=grid_samples(bridge_surface,ROAD_SUBDIV)
            if bridge_side!=SIDE:raise ValueError('source overpass sampling mismatch')
            bridge_mask=np.array([h is not None for h in bridge_samples],dtype=bool).reshape((SIDE,SIDE))
            bridge_audit=audit_mode_group_identity(
                bridge_surface,sample_points=(0,128,256,384,511))
            if not bridge_audit['first_match_source_parity']:
                raise ValueError('source alternate 68000 BSP collision mismatch')''')
rep('        bounds=mode_polygon_bounds(surface)\n        road_bounds.append(bounds)', '''        bounds=mode_polygon_bounds(surface)
        if bridge_surface is not None:
            bb=mode_polygon_bounds(bridge_surface)
            bounds=(min(bounds[0],bb[0]),max(bounds[1],bb[1]),
                    min(bounds[2],bb[2]),max(bounds[3],bb[3]))
        road_bounds.append(bounds)''')
rep('            return surface.sample_world(x*2-GAME_WORLD,z*2-GAME_WORLD) is not None', '''            wx,wz=x*2-GAME_WORLD,z*2-GAME_WORLD
            return (surface.sample_world(wx,wz) is not None or
                    (bridge_surface is not None and
                     bridge_surface.sample_world(wx,wz) is not None))''')
rep('        distmap=distance_transform_edt(mask)\n        route,lap,minimum=make_route(samples,mask,slot,distmap)', '''        distmap=distance_transform_edt(mask)
        if bridge_surface is not None:
            layered,bridge_report=layered_main_cycle(
                mask,bridge_mask,samples,bridge_samples,
                world_per_pixel=PIXEL_WORLD,max_points=MAX_POINTS)
            route,lap,minimum=make_route(
                samples,mask,slot,distmap,layered=layered,
                bridge_heights=bridge_samples,
                bridge_dist=distance_transform_edt(bridge_mask))
        else:
            route,lap,minimum=make_route(samples,mask,slot,distmap)''')
rep('        lookups.append(f\'vrd_study_tile_{slot}\')', '''        if bridge_surface is not None:
            # Each native alternate pixel is kept in a distinct ROM-only
            # height table. Overlaps must NOT collapse into a flat 2D union.
            alt_active=[];alt_lookup=[];alt_tiling=[]
            for cell in range(4096):
                cy,cx=divmod(cell,64);sub=[]
                for row in range(ROAD_SUBDIV):
                    for col in range(ROAD_SUBDIV):
                        h=bridge_samples[(cy*ROAD_SUBDIV+row)*SIDE+(cx*ROAD_SUBDIV+col)]
                        sub.append(65535 if h is None else
                                   max(8,min(800,int((h-minimum)/HEIGHT_DIV)+12)))
                if all(h==65535 for h in sub): alt_lookup.append(0)
                else:
                    alt_active.append(cell);alt_lookup.append(len(alt_active));alt_tiling+=sub
            data.append('#define VRD_HAS_NATIVE_OVERPASS 1')
            data.append(c_array('u16','vrd_native_overpass_lookup',alt_lookup,16))
            data.append(c_array('u16','vrd_native_overpass_heights',alt_tiling,16))
        lookups.append(f'vrd_study_tile_{slot}')''')
rep('                               route_type=\'skeleton_cycle_NOT_authentic_start_finish_or_lap\',', '''                               layered_alternate_68000_source_route=bridge_report,
                               native_alternate_road_tiles=len(alt_active) if bridge_surface is not None else 0,
                               native_alternate_road_samples=int(bridge_mask.sum()) if bridge_surface is not None else 0,
                               route_type=('source_normal_and_alternate_3d_layered_loop'
                                           if bridge_report is not None else
                                           'skeleton_cycle_NOT_authentic_start_finish_or_lap'),''')
p.write_text(s)
print('patched',p,s.count('vrd_native_overpass'))
