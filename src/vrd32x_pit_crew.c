#include "vrd32x_pit_crew.h"
#include "vrd32x_sh2_scene.h"
#ifdef WITH_VRD_PIT_CREW
// Raw source local vertices (1/128 GBA unit), full ordered mesh lists.
// No crew state or model buffers in RAM. All tables reside in ROM.
typedef struct {u16 index[4];u8 n,color;u16 header;} PitFace;
typedef struct {u16 vertex_start,face_start,nv,nf;} PitMesh;
#include "vrd32x_pit_crew_data.h"
const s32 *vrd32x_pit_exact_pose(s32 slot){
    if((u32)slot>=5 || !pit_exact_poses[slot][4])return 0;
    return pit_exact_poses[slot];
}
void vrd32x_pit_palette(s32 slot,u16 saved[VRD_PIT_COLORS]){
    for(s32 i=0;i<VRD_PIT_COLORS;i++){
        u8 p=pit_palette_slots[i];saved[i]=PAL_BG[p];PAL_BG[p]=pit_palettes[slot][i];
    }
}
void vrd32x_pit_palette_restore(const u16 saved[VRD_PIT_COLORS]){
    for(s32 i=0;i<VRD_PIT_COLORS;i++)PAL_BG[pit_palette_slots[i]]=saved[i];
}
// Four sign-model list entries at each phase, as in SH-2 sign_matrix.
// Original 68k phase = min(27, (counter*0x3bbb)>>16). Row 28 is kept
// in cartridge ROM but not presented by the recovered 120-step sequence.
void vrd32x_pit_crew_draw(s32 kind,s32 x,s32 y,s32 z,u32 source_step){
    if((u32)kind>=3)kind=0;
    u32 phase=((source_step&65535u)*0x3bbbu)>>16;if(phase>27)phase=27;
    const s16 *offsets=pit_offsets[kind];
    Vec3 *cache=r_source_cache;
    for(s32 actor=0;actor<4;actor++){
        // Global X/Z source positions /2, Y/32. Exact half-unit offsets.
        s32 ox=x*16+offsets[actor*2]*8,oy=(y+8)>>4,oz=z*16-offsets[actor*2+1]*8;
        for(s32 part=0;part<4;part++){
            u8 id=pit_lists[actor][phase][part];if(!id)continue;
            const PitMesh *m=&pit_meshes[id];const Sh2Vertex *v=pit_vertices+m->vertex_start;
            for(s32 i=0;i<m->nv;i++){
                Vec3 q;
                r_xform_q4(ox+((v[i].x+4)>>3),oy+((v[i].y+4)>>3),oz+((v[i].z+4)>>3),&q);
                cache[i]=(Vec3){(q.x+8)>>4,(q.y+8)>>4,(q.z+8)>>4};
            }
            r_source_prepare(cache,m->nv);
            for(s32 i=0;i<m->nf;i++){
                const PitFace *f=&pit_faces[m->face_start+i];
                r_source_indexed_face(f->index,f->n,f->color,f->header);
            }
        }
    }
}
#endif
