from pathlib import Path
root=Path(__file__).resolve().parents[1]
p=root/'tools/import_vrd_32x_explorer.py';s=p.read_text()
needle='    from tools.vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity'
repl='    from tools.vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity, tile_priority_faces'
assert needle in s;s=s.replace(needle,repl)
needle='    from vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity'
repl='    from vrd32x_exact_bsp import mode_polygon_bounds, audit_mode_group_identity, tile_priority_faces'
assert needle in s;s=s.replace(needle,repl)
needle='    from tools.inspect_vrd_32x_tables import ROM_SHA256, inspect_image'
repl='    from tools.inspect_vrd_32x_tables import ROM_SHA256, inspect_image, be16'
assert needle in s;s=s.replace(needle,repl)
needle='    from inspect_vrd_32x_tables import ROM_SHA256, inspect_image'
repl='    from inspect_vrd_32x_tables import ROM_SHA256, inspect_image, be16'
assert needle in s;s=s.replace(needle,repl)
needle='    from tools.decode_vrd_32x_surface import RoadSurface'
repl='    from tools.decode_vrd_32x_surface import RoadSurface, signed16'
assert needle in s;s=s.replace(needle,repl)
needle='    from decode_vrd_32x_surface import RoadSurface'
repl='    from decode_vrd_32x_surface import RoadSurface, signed16'
assert needle in s;s=s.replace(needle,repl)
anchor='def write_pack(source:bytes,output:Path):'
assert anchor in s
helper='''def exact_collision_tris(road, raw_minimum):
    """Prioritized source 68000 collision triangles, not Sega SH-2 visuals.

    The GBA height transform is still a documented *study calibration*, and
    a continuously evaluated source plane is rounded at each polygon vertex.
    All vertex data stays in the private generated cartridge ROM.
    """
    rows=[]
    starts=[]
    counts=[]
    for tile in range(4096):
        starts.append(len(rows))
        before=len(rows)
        if road.grid[tile] == road.background:
            counts.append(0)
            continue
        cy,cx=divmod(tile,64)
        start=road.bank_start+2*road.grid[tile]
        for face in tile_priority_faces(road,cy,cx):
            poly=face.polygon
            if len(poly)<3:
                continue
            pos=start+2+28*face.group
            ax=signed16(be16(road.rom,pos+18))
            az=signed16(be16(road.rom,pos+20))
            constant=signed16(be16(road.rom,pos+22))
            shift=5 if (be16(road.rom,pos+24) & 0x80) else 6
            corners=[]
            for x,z in poly:
                gx=round((cx*512+float(x))/2)
                gz=round((cy*512+float(z))/2)
                raw=(ax*2*float(x)+az*2*float(z)+32*constant)/(1<<shift)
                gy=max(8,min(800,int((raw-raw_minimum)/HEIGHT_DIV)+12))
                corners.append((gx,gy,gz))
            for k in range(1,len(corners)-1):
                a,b,c=corners[0],corners[k],corners[k+1]
                # 2D zero-area triangles collapse after GBA coordinate
                # conversion. Never add invisible geometry to the queue.
                if (b[0]-a[0])*(c[2]-a[2]) == (c[0]-a[0])*(b[2]-a[2]):
                    continue
                if not all(0<=p[0]<GAME_WORLD and 0<=p[2]<GAME_WORLD for p in (a,b,c)):
                    raise ValueError('native BSP triangle outside GBA world')
                rows.append(a+b+c)
        count=len(rows)-before
        if count>65535 or len(rows)>65535:
            raise ValueError('native BSP triangle index exceeds u16 budget')
        counts.append(count)
    return starts,counts,rows


'''
s=s.replace(anchor,helper+anchor)
s=s.replace('def write_pack(source:bytes,output:Path):','def write_pack(source:bytes,output:Path, *, exact_mesh=False):')
s=s.replace('defs=[];lookups=[];heights_all=[];statistics=[];road_bounds=[];previews=[]','defs=[];lookups=[];heights_all=[];statistics=[];road_bounds=[];previews=[]\n    mesh_firsts=[];mesh_counts=[];meshes=[]')
anchor='''        first,count,flat=grid_lists(route)
        active=[];chunkmap=[];tiles=[]'''
add='''        first,count,flat=grid_lists(route)
        if exact_mesh:
            exact_first,exact_counts,exact_tris=exact_collision_tris(surface,minimum)
            stem=f'vrd_exact_{slot}'
            mesh_firsts.append(stem+'_first')
            mesh_counts.append(stem+'_count')
            meshes.append(stem+'_tris')
            data.append(c_array('u16',mesh_firsts[-1],exact_first,16))
            data.append(c_array('u16',mesh_counts[-1],exact_counts,16))
            data.append('static const VrdSourceTri '+meshes[-1]+'['+str(len(exact_tris)) + '] = {\\n' +
                        ',\\n'.join('    {{'+', '.join(map(str,tri))+'}}' for tri in exact_tris) + '\\n};')
        active=[];chunkmap=[];tiles=[]'''
assert anchor in s;s=s.replace(anchor,add)
# Python string above incorrectly writes backslash-newline? replace literal \\n with chr(10) expressions later
s=s.replace("'['+str(len(exact_tris)) + '] = {\\\\n' +", "'['+str(len(exact_tris)) + '] = {'+chr(10) +")
s=s.replace("',\\\\n'.join('    {{'+', '.join(map(str,tri))+'}}' for tri in exact_tris) + '\\\\n};'", "(','+chr(10)).join('    {{'+', '.join(map(str,tri))+'}}' for tri in exact_tris) + chr(10)+'};'")
anchor="                               road_tile_count=len(active),valid_sample_pixels=int(mask.sum()),"
assert anchor in s;s=s.replace(anchor,anchor+"\n                               native_collision_triangle_count=len(exact_tris) if exact_mesh else None,")
anchor="    data.append('static const u8 *const vrd_study_preview_bits[5] = { '+', '.join(previews)+' };')"
assert anchor in s
pointers='''    if exact_mesh:
        data.append('#define VRD_EXACT_SOURCE_MESH 1')
        data.append('static const u16 *const vrd_exact_first[5] = { '+', '.join(mesh_firsts)+' };')
        data.append('static const u16 *const vrd_exact_count[5] = { '+', '.join(mesh_counts)+' };')
        data.append('static const VrdSourceTri *const vrd_exact_tris[5] = { '+', '.join(meshes)+' };')
'''
s=s.replace(anchor,pointers+anchor)
anchor="                adjustable_handling_and_motion_options_preserved=True,slots=statistics)"
assert anchor in s;s=s.replace(anchor,"                native_collision_mesh_in_gba=exact_mesh,\n"+anchor)
anchor="    p.add_argument('--samples-per-cell',type=int,choices=(8,16),default=8,"
assert anchor in s;s=s.replace(anchor,"    p.add_argument('--exact-mesh',action='store_true',help='private source BSP collision triangles for close GBA detail')\n"+anchor)
needle="    report=write_pack(a.rom.read_bytes(),a.out_dir)"
assert needle in s;s=s.replace(needle,"    report=write_pack(a.rom.read_bytes(),a.out_dir,exact_mesh=a.exact_mesh)")
p.write_text(s)

p=root/'src/vrd32x_study.c';s=p.read_text()
anchor='#include "vrd32x_study_data.h"  // privately generated, ignored by Git'
assert anchor in s
s=s.replace(anchor,'typedef struct { s16 xyz[9]; } VrdSourceTri;\n'+anchor)
# integrate the near native polygon LOD while reserving the global 180 surface budget
needle='''    // Render ONLY the nearby authenticated surface sample cells. Sample
    // at a coarser 64-unit graphics LOD than the 32-unit collision raster.'''
assert needle in s
insertion='''    s32 exact_faces=0;
#ifdef VRD_EXACT_SOURCE_MESH
    // Native 68000 BSP surface triangles, clipped to source boundaries and
    // partitioned by first-height-plane priority during private import.
    // Detail is confined to the near 2x2 source-tile neighborhood. We
    // reserve the rest of the 180-face queue for distant coarse road LOD.
    s32 tcx=focus_x>>8,tcz=focus_z>>8;
    for(s32 tz=tcz-1;tz<=tcz+1 && exact_faces<100;tz++)
        for(s32 tx=tcx-1;tx<=tcx+1 && exact_faces<100;tx++){
            if((u32)tx>=64 || (u32)tz>=64)continue;
            s32 tile=tz*64+tx;
            if(!r_visible(tx*256+128,tz*256+128,200))continue;
            const VrdSourceTri *tris=vrd_exact_tris[slot];
            s32 start=vrd_exact_first[slot][tile], count=vrd_exact_count[slot][tile];
            for(s32 k=0;k<count && exact_faces<100;k++){
                const VrdSourceTri *p=&tris[start+k];
                s32 mx=(p->xyz[0]+p->xyz[3]+p->xyz[6])/3;
                s32 mz=(p->xyz[2]+p->xyz[5]+p->xyz[8])/3;
                if(!r_visible(mx,mz,180))continue;
                Vec3 v[3]={{p->xyz[0],p->xyz[1],p->xyz[2]},
                           {p->xyz[3],p->xyz[4],p->xyz[5]},
                           {p->xyz[6],p->xyz[7],p->xyz[8]}};
                r_ground(v,3,COLOR(M_ASPHALT,((tx+tz)&1)));
                exact_faces++;
            }
        }
#endif
    // Render farther source sample cells at a coarse 64-unit graphics LOD.
'''
s=s.replace(needle,insertion)
needle='''    s32 faces=0;
    for(s32 j=0;j<18 && faces<180;j++)for(s32 i=0;i<18 && faces<180;i++){'''
rep='''    s32 faces=exact_faces;
    for(s32 j=0;j<18 && faces<180;j++)for(s32 i=0;i<18 && faces<180;i++){'''
assert needle in s;s=s.replace(needle,rep)
needle='''        s32 x=base_x+i*64,z=base_z+j*64;
        if(!r_visible(x+32,z+32,66))continue;'''
rep='''        s32 x=base_x+i*64,z=base_z+j*64;
#ifdef VRD_EXACT_SOURCE_MESH
        // Close-up original BSP triangles replace, not overlay, coarse
        // road patches. Preserve the 180-face source-road display cap.
        if(x>=focus_x-192 && x<focus_x+192 &&
           z>=focus_z-192 && z<focus_z+192)continue;
#endif
        if(!r_visible(x+32,z+32,66))continue;'''
assert needle in s;s=s.replace(needle,rep)
p.write_text(s)

p=root/'Makefile';s=p.read_text()
needle='VR32_DETAIL ?= 16';assert needle in s
s=s.replace(needle,needle+'\nVR32_EXACT ?= 0')
needle='--samples-per-cell $(VR32_DETAIL)';assert needle in s
s=s.replace(needle,needle+' $(if $(filter 1,$(VR32_EXACT)),--exact-mesh,)')
p.write_text(s)
print('Optional original 68000 source-BSP collision triangle rendering enabled for private ROM builds.')
