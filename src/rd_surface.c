#include "rd_surface.h"
#include "track.h"
#include "map_preview.h"
#include "rd_floor_mask.h"
#ifdef WITH_RD_SOURCE
typedef struct { s16 p[9], n[3]; u16 flag; s16 ymin,ymax; } RdTri;
typedef struct {const RdTri *t; const u16 *offset,*ids; const u8 *cuts; u16 count; s16 x,y,z; u16 heading; s16 floor,px,py,pz;u16 ph;} RdMap;
#include "racedrivin_roads.h"
#ifdef WITH_RD_ROAD_PRECISION
#include "racedrivin_road_precision.h"
#endif
#include "racedrivin_start_data.h"
#include "racedrivin_playable_start.h"
#ifdef WITH_RD_START_ALIGNMENT
#include "racedrivin_start_alignment.h"
#endif
typedef struct { s16 x,z;u16 radius; } RdBounds;
#include "racedrivin_bounds.h"
#ifdef WITH_RD_PITCH_CULL
#include "vrd32x_group_cull.h"
extern s32 cam_x,cam_y,cam_z,cy_cos,cy_sin,cp_cos,cp_sin;
static inline s32 rd_visible_volume(s32 x,s32 y,s32 z,s32 radius,s32 half){
#ifdef WITH_PRESENTATION
    if(r_camera_roll)return vrd32x_group_visible_banked(x-cam_x,y-cam_y,z-cam_z,radius,half,r_far,cy_cos,cy_sin,cp_cos,cp_sin);
#endif
    return vrd32x_group_visible_pitched(x-cam_x,y-cam_y,z-cam_z,radius,half,r_far,cy_cos,cy_sin,cp_cos,cp_sin);
}
static inline s32 rd_road_visible(const RdBounds*b,const RdTri*t){
    s32 y=(t->ymin+t->ymax)/2,half=t->ymax-y;
    if(y-t->ymin>half)half=y-t->ymin;
    return rd_visible_volume(b->x,y,b->z,b->radius,half);
}
#else
static inline s32 rd_road_visible(const RdBounds*b,const RdTri*t){(void)t;return r_visible(b->x,b->z,b->radius);}
#endif
#ifdef WITH_RD_DRAW_GROUPS
typedef struct {s16 xmin,xmax,zmin,zmax;} RdDrawGroup;
#include "racedrivin_draw_groups.h"
static inline s32 rd_group_visible(s32 slot,s32 i,s32 x,s32 z,s32 reach){
    const RdDrawGroup *g=rd_draw_groups[slot]+(i>>3);
    return x+reach>=g->xmin && x-reach<=g->xmax && z+reach>=g->zmin && z-reach<=g->zmax;
}
#endif
typedef struct {s16 bounds[4],co[6];s32 c[3];u8 a,b;} RdContactAux;
#include "racedrivin_contact_aux.h"
#ifdef WITH_RD_MODELS
#include "vrd32x_sh2_scene.h"
typedef struct {u16 ix[4];u8 n,material;} RdModelFace;
typedef struct {const Sh2Vertex *v;const RdModelFace *f;const Sh2Vertex *far_v;const RdModelFace *far_f;u16 nv,nf,far_nv,far_nf;s16 x,y,z;u16 radius,lod;u8 model;} RdSceneInstance;
#include "racedrivin_models.h"
#ifdef WITH_RD_PITCH_CULL
typedef struct {s16 x,y,z;u16 radius,half;} RdSceneBound;
// ROM-only stackless camera hierarchy; escape skips a whole disjoint subtree.
typedef struct {s16 b[6];u16 escape;u8 instance;} RdCamNode;
#include "rd_vertical_bounds.h"
static inline s32 rd_scene_visible(s32 slot,s32 i){const RdSceneBound*b=rd_scene_bound[slot]+i;return rd_visible_volume(b->x,b->y,b->z,b->radius,b->half);}
#endif
typedef struct {u8 a,b,material;} RdSourceLine;
typedef struct {u16 start,count;} RdLineRange;
#include "racedrivin_lines.h"
#include "softbody.h"
typedef struct {u16 ix[4];u8 n,material,cull,rim;} RdPlayerFace;
typedef struct {const RdSkinVertex *v;const RdPlayerFace *f;u16 nv,nf;s16 pivot[4][3];} RdPlayerModel;
#include "racedrivin_player_skin.h"
#ifdef WITH_RD_SCALE_PRECISION
#include "racedrivin_scale_precision.h"
#ifdef WITH_RD_NATIVE_SKIN_OFFSETS
#include "racedrivin_native_skin_offsets.h"
const s16 (*rd_native_skin_offsets_for(const RdSkinVertex *v,s32 count,s32 kind,
                                      const s32 delta[4][3]))[3]{
    if((u32)kind>=3)return 0;
    const RdPlayerModel *p=rd_player_models+kind;
    if(v!=p->v || count!=p->nv)return 0;
    for(s32 w=0;w<4;w++)for(s32 k=0;k<3;k++)
        if(delta[w][k]!=p->pivot[w][k])return 0;
    return rd_native_offsets[kind];
}
#endif
// Use the calibrated visible rim radius, with Q12 phase remainder carried
// across steps by the physics solver. Convert the adapted coefficient to
// the source half-scale wheel radius.
s32 rd_wheel_phase_coeff(s32 w){return (rd_scale_wheel_phase[rd_vehicle_kind<3?rd_vehicle_kind:0][w]*5+1)/2;}
s32 rd_wheel_geometry(s32 kind,s32 w,s32 offset[3]){
    offset[0]=offset[1]=offset[2]=0;
    if(kind<0||kind>=3||w<0||w>=4)return 7*256;
    const RdPlayerModel *p=rd_player_models+kind;
    s32 tread=32767;
    // For wheel vertices the skin is bound entirely to one stock hub.
    // Their Y offsets and the decoded pivot use the same adapted Q8 scale.
    for(s32 i=0;i<p->nv;i++)if(p->v[i].wheel==w && p->v[i].offset[1]<tread)
        tread=p->v[i].offset[1];
    if(tread>=p->pivot[w][1])return 7*256;
    for(s32 k=0;k<3;k++)offset[k]=p->pivot[w][k];
    return p->pivot[w][1]-tread;
}
static void rd_placed_prepare(s32 slot,s32 instance,s32 distant,s32 floor_shift){
    const RdSceneInstance *o=rd_scenes[slot]+instance;
    const Sh2Vertex *v=distant?o->far_v:o->v;
    s32 count=distant?o->far_nv:o->nv;
    const u8 *bits=rd_scale_values[slot]+rd_scale_offsets[slot][instance*2+distant];
    r_rd_placed_prepare(v,bits,r_source_cache,count,floor_shift);
}
#endif
typedef struct {u8 model,route,initial_route,switchflag; s16 initial_phase; s8 lane,direction; u8 increment,limit,aux,reset_phase; u16 section;} RdTrafficSeed;
typedef struct {u16 x0; s16 y0; u16 z0,x1; s16 y1; u16 z1; s16 yaw,pitch,bank;} RdTrafficPoint;
typedef struct {const RdTrafficPoint *p;u16 count;s16 ox,oy,oz;} RdTrafficRoute;
typedef struct {const Sh2Vertex *v;const RdModelFace *f;u16 nv,nf;s16 bounds[6];} RdTrafficModel;
typedef struct {u16 triangle,face;} RdCoverRef;
#include "racedrivin_scene_runtime.h"
#ifdef WITH_RD_RENDER_METADATA
#define RD_RENDER_METADATA_AVAILABLE 1
#include "racedrivin_render_metadata.h"
#ifdef WITH_RD_COVER_INDEX
#include "racedrivin_cover_index.h"
#endif
static inline const u8 *rd_render_flags(s32 slot,s32 instance,s32 distant){return rd_render_values[slot]+rd_render_offsets[slot][instance*2+distant];}
#endif
static u8 rd_cover_drawn[640] EWRAM_BSS;
#endif

u8 rd_practice;
#ifdef WITH_RD_MODELS
u8 rd_scene_enabled=1,rd_vehicle_kind;
const char *rd_vehicle_name(void){
    static const char *const names[]={"SPORT 68","SPORT 69","SPORT 70","NTR STUNT"};
    return names[rd_vehicle_kind<4?rd_vehicle_kind:0];
}
#endif
static inline s32 abs32(s32 x){return x<0?-x:x;}
static inline s32 rd_min(s32 a,s32 b){return a<b?a:b;}
static inline s32 rd_max(s32 a,s32 b){return a>b?a:b;}
// Conservative swept AABB rejection before the plane/edge divisions.
static inline s32 bounds_overlap(const RdTri *t,s32 x0,s32 z0,s32 x1,s32 z1){
    return !(rd_max(t->p[0],rd_max(t->p[3],t->p[6]))<x0 ||
             rd_min(t->p[0],rd_min(t->p[3],t->p[6]))>x1 ||
             rd_max(t->p[2],rd_max(t->p[5],t->p[8]))<z0 ||
             rd_min(t->p[2],rd_min(t->p[5],t->p[8]))>z1);
}
s32 rd_current_slot=-1;
// Q4 local coordinates are bounded by the grid, avoiding 64-bit division.
static s32 plane_dist(const RdTri *t,const s32 *q){return (q[0]*t->n[0]+q[1]*t->n[1]+q[2]*t->n[2])>>14;}
static s32 inside(const RdTri *t,const s32 *q){
    s32 k=0;if(abs32(t->n[1])>abs32(t->n[k]))k=1;if(abs32(t->n[2])>abs32(t->n[k]))k=2;
    s32 a=(k+1)%3,b=(k+2)%3,sign=t->n[k]>=0?1:-1;
    for(s32 i=0;i<3;i++){
        const s16 *p=t->p+3*i,*r=t->p+3*((i+1)%3);
        s32 u=r[a]-p[a],v=r[b]-p[b];
        s32 da=q[a]-(p[a]-t->p[a])*16,db=q[b]-(p[b]-t->p[b])*16;
        // 1/8 world unit shared-edge tolerance, not an invisible rail.
        if(sign*(u*db-v*da)<-2*(abs32(u)+abs32(v)))return 0;
    }return 1;
}
static inline __attribute__((always_inline)) s32 bounds_overlap_precomputed(const RdContactAux *a,s32 x0,s32 z0,s32 x1,s32 z1){
    return a->bounds[1]>=x0 && a->bounds[0]<=x1 && a->bounds[3]>=z0 && a->bounds[2]<=z1;
}
static inline __attribute__((always_inline)) s32 inside_precomputed(const RdContactAux *a,const s32 *q){
    s32 x=q[a->a],y=q[a->b];
    return a->co[0]*x+a->co[1]*y+a->c[0]>=0 &&
           a->co[2]*x+a->co[3]*y+a->c[1]>=0 &&
           a->co[4]*x+a->co[5]*y+a->c[2]>=0;
}
static inline s32 face_inside(const RdTri *t,const RdContactAux *a,const s32 *q){return a?inside_precomputed(a,q):inside(t,q);}
static s32 cell_of(s32 x,s32 z){return x>=0&&x<16384&&z>=0&&z<16384?(z>>8)*64+(x>>8):-1;}
static s32 cut(const RdMap *m,s32 cell){return m->cuts && cell>=0 && (m->cuts[cell>>3]&(1<<(cell&7)));}
// Generated coarse indices include a 40-unit halo. A swept AABB extending
// outside that halo can meet a source face absent from the endpoint list.
// Ordinary wheel motion stays on the fine-grid path; rare long sweeps use
// the complete source face list in its original order (no duplicate ids).
static inline s32 rd_sweep_needs_full(s32 cell,s32 x0,s32 z0,s32 x1,s32 z1){
    if(cell<0)return x1>=0&&z1>=0&&x0<16384&&z0<16384;
    s32 cx=(cell&63)*256,cz=(cell>>6)*256;
    return x0<cx-40||x1>cx+295||z0<cz-40||z1>cz+295;
}

// Fine cells are a lossless derived index, never a new surface or a route.
// Preserve the original iteration order and fall back for longer sweeps.
#ifdef WITH_RD_FINE_GRID
#define RD_CONTACT_FINE_AVAILABLE 1
typedef struct {const u16 *cell,*sub,*off,*ids;} RdFineGrid;
#include "racedrivin_fine_grid.h"
static inline void rd_contact_candidates(const RdMap *m,const RdFineGrid *f,s32 cell,s32 x,s32 z,
        s32 x0,s32 z0,s32 x1,s32 z1,const u16 **ids,s32 *count){
    if(f){
        u32 base=f->cell[cell];
        if(base!=65535){
            s32 lx=x&~63,lz=z&~63;
            if(x0>=lx-24 && x1<=lx+87 && z0>=lz-24 && z1<=lz+87){
                u32 list=f->sub[base+(((z>>6)&3)<<2)+((x>>6)&3)];
                u32 first=f->off[list];*ids=f->ids+first;*count=f->off[list+1]-first;return;
            }
        }
    }
    *ids=m->ids+m->offset[cell];*count=m->offset[cell+1]-m->offset[cell];
}
#else
typedef void RdFineGrid;
#endif

s32 rd_ground_height(s32 slot,s32 x,s32 z){const RdMap *m=rd_maps+slot;return cut(m,cell_of(x,z))?0:m->floor*256;}
// Return squared Q4 separation; reject out-of-range coordinates before
// squaring them. All imported edges have |dir|_1 <= 1000, so len <=
// 1,000,000 and the Q12 numerator fits s32. Its midpoint-relative rounding
// gives complementary fractions when the endpoints reverse, even at ties.
static s32 rd_edge_distance2(const s16 *a,const s16 *b,const s16 *origin,
                             const s32 *q,s32 reach,s32 outer,s32 *delta){
    s32 dir[3],rel[3],span=0;
    for(s32 k=0;k<3;k++){
        dir[k]=b[k]-a[k];rel[k]=q[k]-(a[k]-origin[k])*16;
        span+=abs32(dir[k]);
    }
    if(!span)return reach*reach;
    if(span<=1000){
        s32 dot=0,len=0;
        for(s32 k=0;k<3;k++){dot+=dir[k]*rel[k];len+=dir[k]*dir[k];}
        // A 1/256 bin on an edge up to 128 units fits one original
        // half-world-unit coordinate step. Keep the established solver
        // behavior on these edges and on internal ribbon/structure seams.
        if(!outer || len<=128*128){
            s32 phase=dot<=0?0:dot>=len*16?256:dot*16/len;
            for(s32 k=0;k<3;k++)delta[k]=rel[k]-(dir[k]*phase>>4);
        }else{
            s32 phase=0;
            if(dot>=len*16)phase=4096;
            else if(dot>0){
                s32 centered=(dot-len*8)*256;
                phase=2048+(centered+(centered<0?-len/2:len/2))/len;
            }
            for(s32 k=0;k<3;k++)delta[k]=rel[k]-((dir[k]*phase+128)>>8);
        }
    }else{
        // Long edges can exceed the Q12 numerator bound. Round their
        // projected coordinates directly to Q4, including negative axes.
        long long dot=0,len=0;
        for(s32 k=0;k<3;k++){dot+=(long long)dir[k]*rel[k];len+=(long long)dir[k]*dir[k];}
        for(s32 k=0;k<3;k++){
            s32 along=0;
            if(dot>=len*16)along=dir[k]*16;
            else if(dot>0 && dir[k]){
                long long num=dir[k]*dot+len/2;
                if(num<0)num-=len-1; // floor division after adding half
                along=(s32)(num/len);
            }
            delta[k]=rel[k]-along;
        }
    }
    s32 d2=0;
    for(s32 k=0;k<3;k++){
        if(abs32(delta[k])>=reach)return reach*reach;
        d2+=delta[k]*delta[k];
    }
    return d2;
}
// Contact query does not use route progress, arc position, or nearest centreline.
static s32 rd_contact_indexed(const RdMap *m,const RdContactAux *aux,const RdFineGrid *fine,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,s32 *driving){
    s32 cell=cell_of(pos[0]>>8,pos[2]>>8),r=(radius+15)>>4;
    s32 best=0x7fffffff,found=0;
    // The native road importer emits two triangles per pair of source
    // cross-sections: (a0,b0,b1), then (a0,b1,a1). Only edge zero of the
    // first and edge one of the second are outer kerbs. Standalone fixtures
    // and structure meshes do not carry this paired road topology.
    s32 ribbon=m==rd_maps || m==rd_maps+1 || m==rd_maps+2;
    const s32 pad=(radius+255)/256+2;
    const s32 x0=(rd_min(pos[0],prev[0])>>8)-pad,x1=(rd_max(pos[0],prev[0])>>8)+pad;
    const s32 z0=(rd_min(pos[2],prev[2])>>8)-pad,z1=(rd_max(pos[2],prev[2])>>8)+pad;
    s32 floor=(cut(m,cell)?0:m->floor)*256;
    *pen=0;*driving=0;
    const u16 *ids=0;s32 count=0;
    s32 full=rd_sweep_needs_full(cell,x0,z0,x1,z1);
    if(full)count=m->count;
    else if(cell>=0){
#ifdef WITH_RD_FINE_GRID
        rd_contact_candidates(m,fine,cell,pos[0]>>8,pos[2]>>8,x0,z0,x1,z1,&ids,&count);
#else
        (void)fine;ids=m->ids+m->offset[cell];count=m->offset[cell+1]-m->offset[cell];
#endif
    }
    for(s32 i=0;i<count;i++){
        s32 id=full?i:ids[i];const RdTri *t=m->t+id;const RdContactAux *ta=aux?aux+id:0;s32 q[3],p[3];
        // Coplanar neutral ground gives exactly the same contact. Skip the
        // redundant face and expensive edge query on long flat stretches.
        if(m->cuts && t->ymin==t->ymax && t->ymin*256==floor && t->n[1]==16384)continue;
        s32 hi=t->ymax*256+radius+256,lo=t->ymin*256-radius-256;
        if((pos[1]>hi && prev[1]>hi)||(pos[1]<lo && prev[1]<lo))continue;
        if(!(ta?bounds_overlap_precomputed(ta,x0,z0,x1,z1):bounds_overlap(t,x0,z0,x1,z1)))continue;
        for(s32 k=0;k<3;k++){q[k]=(pos[k]>>4)-t->p[k]*16;p[k]=(prev[k]>>4)-t->p[k]*16;}
        // Only nearby faces can collide. Bounds also protect dot products.
        if(abs32(q[0])>12000||abs32(q[1])>12000||abs32(q[2])>12000)continue;
        s32 d=plane_dist(t,q),old=plane_dist(t,p),side=old<0?-1:1;
        if(abs32(old)<2)side=d<0?-1:1;
        s32 a=d*side,b=old*side;
        if(a>r+16 || b < -16)continue;
        // A fast-moving node can end well beyond the old penetration
        // cutoff. Only accept such deep hits after proving a finite-face
        // swept contact from the previous position, not an endpoint guess.
        s32 deep=a < -r-400;
        if(deep && b<=r)continue;
        // Test contact at the sphere's first touch, not the later crossing
        // of its centre. An earlier blocking face wins over a deeper layer.
        s32 hit[3];
        s32 norm[3]={t->n[0]*side,t->n[1]*side,t->n[2]*side};
        s32 face=0,swept=0,toi=256;
        if(b>r && a<=r && b>a){
            toi=((b-r)*256)/(b-a);
            for(s32 k=0;k<3;k++)hit[k]=p[k]+(((q[k]-p[k])*toi)>>8)-((r*norm[k])>>14);
            swept=face_inside(t,ta,hit);
        }
        if(deep&&!swept)continue;
        // A shallow grazing contact is still valid if the final projected
        // sphere is on the triangle. Internal diagonal edges must not win
        // against a real face and generate artificial lateral impulses.
        s32 edge_contact=0;
        // When the centre crosses the plane, the endpoint's projection
        // alone is not evidence of a hit: it can enter the polygon's XZ
        // footprint after already passing outside its finite edge.
        if(!swept && a<0 && b>0){
            s32 f=(b*256)/(b-a);
            for(s32 k=0;k<3;k++)hit[k]=p[k]+(((q[k]-p[k])*f)>>8);
            face=face_inside(t,ta,hit);
        }else if(!swept){
            // A valid first-touch sweep already establishes finite-face
            // membership; do not redundantly project/test its endpoint.
            for(s32 k=0;k<3;k++)hit[k]=q[k]-((d*t->n[k])>>14);
            face=face_inside(t,ta,hit);
        }
        if(!face && !swept){
            if(!face){
                // A tyre sphere can touch a physical road edge until the
                // actual radius clears it. This is not centreline attraction.
                if(abs32(d)>r+16)continue;
                s32 best2=(r+16)*(r+16),delta[3]={0,0,0},edge=0;
                for(s32 j=0;j<3;j++){
                    const s16 *u=t->p+3*j,*v=t->p+3*((j+1)%3);
                    s32 outer=m->cuts && (!ribbon || j==(id&1));
                    s32 ds[3],d2=rd_edge_distance2(u,v,t->p,q,r+16,outer,ds);
                    if(d2<best2){best2=d2;edge=1;for(s32 k=0;k<3;k++)delta[k]=ds[k];}
                }
                if(!edge)continue;
                a=isqrt(best2);edge_contact=1;if(a)for(s32 k=0;k<3;k++)norm[k]=(delta[k]*16384)/a;
            }
        }
        // Structure queries require a blocking contact. A speculative face
        // with zero correction must not hide a penetrating wall. Road
        // queries retain their near-contact support semantics.
        if(!m->cuts && radius<=a*16)continue;
        // Existing face contact precedes a new sweep; prefer the earliest
        // sweep over final-centre distance. Edges and 1-unit speculative
        // support are lower priority than true face contact.
        s32 metric;
        if(a>r)metric=0x40000+abs32(a);
        else if(edge_contact)metric=0x30000+abs32(a);
        else if(b<=r && a>=-r)metric=abs32(a);
        else if(swept)metric=0x10000+toi;
        else metric=0x20000+abs32(a);
        // Coincident, oppositely oriented donor faces can have the same
        // geometric contact and normal (notably a branch seam). Prefer the
        // driving side only on an exact tie; never jump to a more distant layer.
        if(metric>best || (metric==best && (*driving || side<0 ||
            norm[0]!=n[0] || norm[1]!=n[1] || norm[2]!=n[2])))continue;
        best=metric;found=1;*driving=side>0;
        *pen=radius-a*16;if(*pen<0)*pen=0;
        for(s32 k=0;k<3;k++)n[k]=norm[k];
    }
    // A neutral ground plane is a deliberately synthetic offroad fallback.
    // Never use it through an elevated or inverted source surface.
    // Do not teleport a car that is already below the synthetic floor when
    // it crosses a coarse valley cutout. Actual source contacts take priority.
    if(m->cuts && pos[1]<=floor+radius+256 && prev[1]>=floor-radius-256 &&
       (!found || (n[1]<15000 && prev[1]>=floor+radius && pos[1]<floor+radius && pos[1]>=floor-radius))){n[0]=0;n[1]=16384;n[2]=0;*pen=floor+radius-pos[1];if(*pen<0)*pen=0;*driving=1;return 1;}
    return found;
}
// The original coarse-cell query remains available to the host parity tests.
static __attribute__((unused)) s32 rd_contact_core(const RdMap *m,const RdContactAux *aux,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,s32 *driving){return rd_contact_indexed(m,aux,0,pos,prev,radius,n,pen,driving);}
// Scalar reference remains available to the host parity tests.
static __attribute__((unused)) s32 rd_contact_map(const RdMap *m,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,s32 *driving){return rd_contact_core(m,0,pos,prev,radius,n,pen,driving);}
s32 rd_contact(s32 slot,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,s32 *driving){
#ifdef WITH_RD_FINE_GRID
    return rd_contact_indexed(rd_maps+slot,rd_contact_aux[slot],rd_fine_0+slot,pos,prev,radius,n,pen,driving);
#else
    return rd_contact_core(rd_maps+slot,rd_contact_aux[slot],pos,prev,radius,n,pen,driving);
#endif
}
#ifdef WITH_RD_MODELS
// Actual native 12 traffic seeds, road cross-sections and original LOD models.
// Timing is adapted to the GBA 60 Hz solver. Other courses offer one optional
// route-following pace car in Arcade (not claimed to be original race AI).
typedef struct {s32 x,y,z; s16 yaw,pitch,bank; u16 section,phase; u8 route,model,counter,limit,inc; s8 direction,lane;u8 branch; s16 sn,cs;} RdTrafficState;
RdTrafficState rd_traffic_state[12] EWRAM_BSS;
// The original actor records stay unchanged for saves and telemetry. Store
// translation separately, for a relative sweep on the next physics tick.
#define RD_TRAFFIC_RELATIVE_AVAILABLE 1
static s32 rd_traffic_delta[12][3] EWRAM_BSS;
static u16 rd_traffic_cache_key[8] EWRAM_BSS,rd_traffic_cache_mask[8] EWRAM_BSS;
static inline void rd_traffic_invalidate(void){for(s32 i=0;i<8;i++)rd_traffic_cache_key[i]=0;}
static void rd_traffic_clear_motion(void){
    for(s32 i=0;i<12;i++)for(s32 k=0;k<3;k++)rd_traffic_delta[i][k]=0;
    rd_traffic_invalidate();
}

u8 rd_traffic_active_count,rd_traffic_chase;
static s8 rd_traffic_slot=-1;
static u8 rd_traffic_tick;
// Fractional native phase, one quarter of a source counter per 3 GBA ticks.
static u8 rd_traffic_subphase[12] EWRAM_BSS;
static u16 rd_signal_tick;
// Original yaw unwrap at $6C65C and late pitch blend at $6C760:
// the comparison uses 360 native units, not a generic half-turn threshold.
static void rd_traffic_unwrap(s32 *a,s32 *b){
    if(abs32(*a-*b)>=360){if(*a<*b)*a+=1440;else *b+=1440;}
}
static s32 rd_traffic_yaw(s32 a,s32 b,s32 p){
    s32 original=a;rd_traffic_unwrap(&a,&b);return original+(b-a)*p/200;
}
static void rd_traffic_next(const RdTrafficState *s,u8 *route,u16 *section){
    s32 r=s->route,i=s->section+s->direction;
    if(rd_traffic_slot==0){
        // Original branch connection anchors at main sections 12/149.
        // Geometric seam joins; the native event-dependent switches are
        // not all decoded. Cars initially assigned branch keep using it.
        if(r==0 && s->branch && ((s->direction>0&&s->section==12)||(s->direction<0&&s->section==149))){r=1;i=s->direction>0?0:rd_traffic_routes[1].count-1;}
        else if(r==1 && (i<0 || i>=rd_traffic_routes[1].count)){r=0;i=i<0?12:149;}
    }
    s32 count=rd_traffic_routes[r].count;if(i<0)i=count-1;else if(i>=count)i=0;
    *route=r;*section=i;
}
static void rd_traffic_pose(RdTrafficState *s){
    u8 r;u16 i;rd_traffic_next(s,&r,&i);
    const RdTrafficRoute *a=rd_traffic_routes+s->route,*b=rd_traffic_routes+r;
    const RdTrafficPoint *p=a->p+s->section,*q=b->p+i;
    s32 w=s->lane==0?1:s->lane==1?3:2;if(s->direction>0)w=8-w;
    // The USA region flag ($fff9d2=1) mirrors the original lane weighting.
    s32 av[3]={(p->x0*(8-w)+p->x1*w)>>3,(p->y0*(8-w)+p->y1*w)>>3,(p->z0*(8-w)+p->z1*w)>>3};
    s32 bv[3]={(q->x0*(8-w)+q->x1*w)>>3,(q->y0*(8-w)+q->y1*w)>>3,(q->z0*(8-w)+q->z1*w)>>3};
    s32 *out=&s->x;const s16 *origin=&a->ox;
    for(s32 k=0;k<3;k++)out[k]=(av[k]+(bv[k]-av[k])*s->phase/200-origin[k])*128;
    // $6C644-$6C79C writes native object angles. The GBA convention
    // negates them. In reverse the native pitch uses the next section;
    // forward pitch is held until phase 166, then blended for 35 units.
    s32 yaw=rd_traffic_yaw(p->yaw,q->yaw,s->phase)-(s->direction<0?720:0);
    s32 raw_pitch=s->direction>0?-p->pitch:q->pitch;
    if(s->phase>165){
        s32 next_pitch;
        if(s->direction>0)next_pitch=-q->pitch;
        else {RdTrafficState next=*s;next.route=r;next.section=i;
            u8 rr;u16 ii;rd_traffic_next(&next,&rr,&ii);next_pitch=rd_traffic_routes[rr].p[ii].pitch;}
        if(raw_pitch!=next_pitch){rd_traffic_unwrap(&raw_pitch,&next_pitch);
            raw_pitch=next_pitch+(raw_pitch-next_pitch)*(200-s->phase)/35;}
    }
    s->yaw=(yaw*1024/1440)&1023;
    s->pitch=-raw_pitch*1024/1440;
    s->bank=(p->bank+(q->bank-p->bank)*s->phase/200)*s->direction*1024/1440;
    s->sn=isin(s->yaw);s->cs=icos(s->yaw);
}
void rd_traffic_begin(s32 slot,s32 arcade){
    rd_traffic_slot=slot;rd_traffic_tick=0;for(s32 i=0;i<12;i++)rd_traffic_subphase[i]=0;rd_signal_tick=0;rd_traffic_active_count=0;rd_traffic_chase=0;rd_traffic_clear_motion();
    if(!rd_scene_enabled||rd_practice||slot<0||slot>2)return;
    if(slot==0){
        for(s32 i=0;i<12;i++){
            const RdTrafficSeed *t=rd_traffic_seeds+i;RdTrafficState *s=rd_traffic_state+i;
            for(s32 k=0;k<(s32)sizeof(*s);k++)((volatile u8 *)s)[k]=0;s->route=t->initial_route;s->section=t->section;s->phase=t->reset_phase;
            // Native initializer at 0x6C26E adds five to the stored limit.
            s->model=t->model;s->direction=t->direction;s->lane=t->lane;s->limit=t->limit+5;s->inc=t->increment;s->branch=t->switchflag;
            rd_traffic_pose(s);
        }rd_traffic_active_count=12;
    }else if(arcade){
        RdTrafficState *s=rd_traffic_state;for(s32 k=0;k<(s32)sizeof(*s);k++)((volatile u8 *)s)[k]=0;s->route=slot+1;s->section=slot==1?1:0;s->phase=50;s->model=1;s->direction=1;s->lane=1;s->inc=1;s->limit=12;
        rd_traffic_pose(s);rd_traffic_active_count=1;rd_traffic_chase=1;
    }
}
// GBA interaction layer: source nominal counters and lane positions are
// preserved until a real nearby obstruction requires slowing. All decisions
// are made from the same old actor snapshot, independent of update order.
static s32 rd_traffic_headway(const RdTrafficState *s,const RdTrafficModel *m,
        s32 x,s32 y,s32 z,s32 sn,s32 cs,s32 width,s32 length,s32 height,s32 gap){
    s32 dx=(x-s->x)>>8,dz=(z-s->z)>>8,dy=(y-s->y)>>8;
    if(abs32(dx)>180||abs32(dz)>180||dy>m->bounds[4]/2+4||dy+height< m->bounds[1]/2-4)return gap;
    s32 forward=(dx*s->sn+dz*s->cs)>>14;
    if(forward<=0||forward>180)return gap;
    s32 lateral=abs32((dx*s->cs-dz*s->sn)>>14);
    s32 ca=abs32((s->sn*sn+s->cs*cs)>>14),sa=abs32((s->cs*sn-s->sn*cs)>>14);
    s32 side_extent=(ca*width+sa*length+16383)>>14;
    if(lateral>(rd_max(abs32(m->bounds[0]),abs32(m->bounds[3]))+1)/2+side_extent+2)return gap;
    s32 front_extent=(ca*length+sa*width+16383)>>14;
    s32 clearance=forward-(m->bounds[5]+1)/2-front_extent-5;
    return rd_min(gap,rd_max(0,clearance));
}
static s32 rd_traffic_speed_cap(const RdTrafficState *s,s32 gap,s32 desired){
    if(gap>=140)return desired;
    if(!gap)return 0;
    u8 r;u16 i;rd_traffic_next(s,&r,&i);
    const RdTrafficPoint *p=rd_traffic_routes[s->route].p+s->section,*q=rd_traffic_routes[r].p+i;
    // Conservative upper bound on movement per phase unit. Use the larger
    // edge displacement, so bends and slopes cannot run through the gap.
    s32 a=abs32((s32)q->x0-p->x0)+abs32((s32)q->z0-p->z0)+abs32((s32)q->y0-p->y0);
    s32 b=abs32((s32)q->x1-p->x1)+abs32((s32)q->z1-p->z1)+abs32((s32)q->y1-p->y1);
    s32 span=rd_max(a,b);if(span<2)span=2;
    // Half of remaining clearance per tick. A moving leader releases the
    // cap; normal source acceleration resumes without route teleportation.
    return rd_min(desired,gap*200/span);
}
static void rd_traffic_update(s32 slot,const Car *player){
    if(rd_traffic_slot!=slot)return;
    // race_step follows car physics; a moving actor's displacement is
    // consumed by the next car step only, not repeatedly for all 3 ticks.
    rd_traffic_clear_motion();
    if(++rd_signal_tick>=600)rd_signal_tick=0;
    if(!rd_traffic_active_count)return;
    if(++rd_traffic_tick>12)rd_traffic_tick=1;
    // The old code advanced a complete native counter at 20 Hz. Use a
    // 5 Hz counter cadence as the Genesis presentation approximation, but
    // distribute its movement over four 20 Hz collision-safe substeps.
    if(rd_traffic_tick%3)return;
    u8 next_counter[12];
    s32 ps=0,pc=0;if(player){ps=isin(player->heading>>6);pc=icos(player->heading>>6);}
    for(s32 i=0;i<rd_traffic_active_count;i++){
        const RdTrafficState *s=rd_traffic_state+i;const RdTrafficModel *m=rd_traffic_models+s->model-1;
        s32 desired=s->counter;if(rd_traffic_tick==3 && desired<s->limit)desired+=s->inc;
        s32 gap=140;
        for(s32 j=0;j<rd_traffic_active_count;j++)if(i!=j){
            const RdTrafficState *t=rd_traffic_state+j;
            if(abs32((t->x-s->x)>>8)>180||abs32((t->z-s->z)>>8)>180)continue;
            const RdTrafficModel *v=rd_traffic_models+t->model-1;
            gap=rd_traffic_headway(s,m,t->x,t->y,t->z,t->sn,t->cs,
                (rd_max(abs32(v->bounds[0]),abs32(v->bounds[3]))+1)/2,
                (rd_max(abs32(v->bounds[2]),abs32(v->bounds[5]))+1)/2,
                (v->bounds[4]+1)/2,gap);
        }
        // Match the actual physical frame and player skin, now at the
        // same 1/2 source scale as the road and traffic. Custom unchanged.
        if(player)gap=rd_traffic_headway(s,m,player->x,player->y,player->z,ps,pc,
#ifdef WITH_RD_SCALE_PRECISION
            rd_vehicle_kind==1?12:rd_vehicle_kind<3?11:24,
            rd_vehicle_kind<3?20:48,rd_vehicle_kind<3?13:32,gap);
#else
            24,rd_vehicle_kind==1?47:rd_vehicle_kind==3?48:49,32,gap);
#endif
        next_counter[i]=rd_traffic_speed_cap(s,gap,desired);
    }
    for(s32 i=0;i<rd_traffic_active_count;i++){
        RdTrafficState *s=rd_traffic_state+i;s->counter=next_counter[i];
        if(!s->counter){rd_traffic_subphase[i]=0;continue;}
        s32 advance=s->counter+rd_traffic_subphase[i];
        rd_traffic_subphase[i]=advance&3;
        s->phase+=advance>>2;
        if(advance<4)continue;
        if(s->phase>=200){s->phase-=200;rd_traffic_next(s,&s->route,&s->section);}
        s32 old[3]={s->x,s->y,s->z};
        rd_traffic_pose(s);
        rd_traffic_delta[i][0]=s->x-old[0];rd_traffic_delta[i][1]=s->y-old[1];rd_traffic_delta[i][2]=s->z-old[2];
    }
}
void rd_traffic_step(s32 slot,const Car *player){rd_traffic_update(slot,player);}
// Model-derived yaw-oriented box expanded by the node radius. Sweep the
// previous-to-current segment against its slabs before falling back to the
// nearest face for an already embedded node.
// Use precisely the same yaw/pitch/bank basis as the visual model.
// Flat traffic keeps the old fast integer transform and rounding.
static void traffic_basis(const RdTrafficState *s, s32 b[3][3]){
    s32 ps=isin(s->pitch),pc=icos(s->pitch),bs=isin(s->bank),bc=icos(s->bank);
    s32 rx=s->cs,rz=-s->sn,ux=-(s->sn*ps)>>14,uz=-(s->cs*ps)>>14;
    b[0][0]=(rx*bc+ux*bs)>>14;b[0][1]=(pc*bs)>>14;b[0][2]=(rz*bc+uz*bs)>>14;
    b[1][0]=(ux*bc-rx*bs)>>14;b[1][1]=(pc*bc)>>14;b[1][2]=(uz*bc-rz*bs)>>14;
    b[2][0]=(s->sn*pc)>>14;b[2][1]=ps;b[2][2]=(s->cs*pc)>>14;
}
static void traffic_local(const RdTrafficState *s,const s32 *p,s32 *q,const s32 b[3][3]){
    s32 dx=p[0]-s->x,dy=p[1]-s->y,dz=p[2]-s->z;
    if(!s->pitch && !s->bank){
        if(abs32(dx)<524288 && abs32(dz)<524288){
            q[0]=((dx>>4)*s->cs-(dz>>4)*s->sn)>>10;
            q[2]=((dx>>4)*s->sn+(dz>>4)*s->cs)>>10;
        }else{
            q[0]=(s32)(((long long)(dx>>4)*s->cs-(long long)(dz>>4)*s->sn)>>10);
            q[2]=(s32)(((long long)(dx>>4)*s->sn+(long long)(dz>>4)*s->cs)>>10);
        }
        q[1]=dy;return;
    }
    if(abs32(dx)<524288 && abs32(dy)<524288 && abs32(dz)<524288){
        for(s32 k=0;k<3;k++)q[k]=((dx>>4)*b[k][0]+(dy>>4)*b[k][1]+(dz>>4)*b[k][2])>>10;
    }else{
        for(s32 k=0;k<3;k++)q[k]=(s32)(((long long)(dx>>4)*b[k][0]+(long long)(dy>>4)*b[k][1]+(long long)(dz>>4)*b[k][2])>>10);
    }
}
static void traffic_normal(const s32 b[3][3],s32 axis,s32 sign,s32 *n){
    for(s32 k=0;k<3;k++)n[k]=sign*b[axis][k];
}
static s32 rd_traffic_contact_mask(s32 slot,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,u32 mask){
    if(rd_traffic_slot!=slot||!rd_scene_enabled||!mask)return 0;
    s32 found=0,extent=64*256+radius;
    for(s32 i=0;mask && i<rd_traffic_active_count;i++,mask>>=1){
        if(!(mask&1))continue;
        const RdTrafficState *s=rd_traffic_state+i;const s32 *d=rd_traffic_delta[i];
        // Relative translational sweep. The old actor centre is s-d;
        // express the previous player position in the current actor frame.
        s32 dx=pos[0]-s->x,dz=pos[2]-s->z,dy=pos[1]-s->y;
        s32 ox=prev[0]+d[0]-s->x,oz=prev[2]+d[2]-s->z,oy=prev[1]+d[1]-s->y;
        if(rd_min(dx,ox)>extent||rd_max(dx,ox)<-extent||rd_min(dz,oz)>extent||rd_max(dz,oz)<-extent)continue;
        const RdTrafficModel *m=rd_traffic_models+s->model-1;
        s32 lo[3],hi[3];for(s32 k=0;k<3;k++){lo[k]=m->bounds[k]*128-radius;hi[k]=m->bounds[k+3]*128+radius;}
        // The source bounds fit within the 64-unit rotation envelope;
        // a world-Y slab would miss the tilted bonnet/roof on slopes.
        if(rd_min(dy,oy)>extent||rd_max(dy,oy)<-extent)continue;
        if(!s->pitch && !s->bank && (rd_min(dy,oy)>hi[1]||rd_max(dy,oy)<lo[1]))continue;
        s32 basis[3][3];
        if(s->pitch||s->bank)traffic_basis(s,basis);
        else {basis[0][0]=s->cs;basis[0][1]=0;basis[0][2]=-s->sn;basis[1][0]=0;basis[1][1]=16384;basis[1][2]=0;basis[2][0]=s->sn;basis[2][1]=0;basis[2][2]=s->cs;}
        s32 q[3],p[3],old[3]={prev[0]+d[0],prev[1]+d[1],prev[2]+d[2]};
        traffic_local(s,pos,q,basis);traffic_local(s,old,p,basis);
        s32 inside0=1,inside1=1;
        for(s32 k=0;k<3;k++){inside0&=p[k]>=lo[k]&&p[k]<=hi[k];inside1&=q[k]>=lo[k]&&q[k]<=hi[k];}
        s32 axis=-1,sign=0,depth=0;
        if(!inside0){
            // Conservative Q8 interval. Compare all three slabs, so a car
            // passing above a vehicle or missing its side cannot hit it.
            s32 enter=0,leave=256;
            for(s32 k=0;k<3;k++){
                s32 d=q[k]-p[k];
                if(!d){if(p[k]<lo[k]||p[k]>hi[k]){enter=257;break;}continue;}
                s32 near=d>0?lo[k]-p[k]:p[k]-hi[k],far=d>0?hi[k]-p[k]:p[k]-lo[k];
                if(d<0)d=-d;
                if(far<0||near>d){enter=257;break;}
                if(near>0){s32 t=(near*256+d-1)/d;if(t>enter){enter=t;axis=k;sign=q[k]>p[k]?-1:1;}}
                if(far<d){s32 t=far*256/d;if(t<leave)leave=t;}
                if(enter>leave)break;
            }
            if(enter<=leave&&axis>=0)depth=sign<0?q[axis]-lo[axis]:hi[axis]-q[axis];
            else axis=-1;
        }
        if(axis<0 && inside1){
            s32 d[4]={q[0]-lo[0],hi[0]-q[0],q[2]-lo[2],hi[2]-q[2]},k=0;
            for(s32 j=1;j<4;j++)if(d[j]<d[k])k=j;
            axis=k<2?0:2;sign=k&1?1:-1;depth=d[k];
            // Keep the original side/end priority on exact ties.
            if(q[1]-lo[1]<depth){axis=1;sign=-1;depth=q[1]-lo[1];}
            if(hi[1]-q[1]<depth){axis=1;sign=1;depth=hi[1]-q[1];}
        }
        if(axis>=0&&depth>*pen){*pen=depth;traffic_normal(basis,axis,sign,n);found=1;}
    }
    return found;
}
// Reuse conservative actor candidates across wheel/body nodes in one cell.
// The halo includes the entire sweep box and maximum supported radius.
// Long or out-of-world sweeps use the full original actor list.
static u32 rd_traffic_candidates(const s32 *pos,const s32 *prev,s32 radius){
    u32 all=(1u<<rd_traffic_active_count)-1;
    if(!all || radius>32*256)return all;
    s32 x=pos[0]>>8,z=pos[2]>>8,cell=cell_of(x,z);
    if(cell<0)return all;
    s32 cx=(x&~255)*256,cz=(z&~255)*256;
    if(prev[0]<cx-32*256||prev[0]>=cx+288*256||prev[2]<cz-32*256||prev[2]>=cz+288*256)return all;
    u32 key=(u32)cell+1,idx=((u32)cell^((u32)cell>>6))&7;
    if(rd_traffic_cache_key[idx]==key)return rd_traffic_cache_mask[idx];
    u32 mask=0;
    for(s32 i=0;i<rd_traffic_active_count;i++){
        const RdTrafficState*s=rd_traffic_state+i;const s32*d=rd_traffic_delta[i];
        // Actor centres at both endpoints, plus 64 + 32 radius + 32 halo.
        s32 ox=s->x-d[0],oz=s->z-d[2];
        if(rd_max(s->x,ox)<cx-128*256||rd_min(s->x,ox)>=cx+384*256||rd_max(s->z,oz)<cz-128*256||rd_min(s->z,oz)>=cz+384*256)continue;
        mask|=1u<<i;
    }
    rd_traffic_cache_key[idx]=key;rd_traffic_cache_mask[idx]=(u16)mask;return mask;
}
static __attribute__((unused)) s32 rd_traffic_contact(s32 slot,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen){
    return rd_traffic_contact_mask(slot,pos,prev,radius,n,pen,(1u<<rd_traffic_active_count)-1);
}
static s32 rd_traffic_contact_cached(s32 slot,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen){
    if(rd_traffic_slot!=slot||!rd_scene_enabled||!rd_traffic_active_count)return 0;
    return rd_traffic_contact_mask(slot,pos,prev,radius,n,pen,rd_traffic_candidates(pos,prev,radius));
}
#endif
s32 rd_world_contact(s32 slot,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,s32 *driving){
    s32 road=rd_contact(slot,pos,prev,radius,n,pen,driving);
#ifdef WITH_RD_MODELS
    if(rd_scene_enabled && !rd_practice){
        const RdMap *m=rd_solid_maps+slot;s32 cell=cell_of(pos[0]>>8,pos[2]>>8);
        s32 need=cell>=0&&m->offset[cell]!=m->offset[cell+1];
        if(!need){
            s32 pad=(radius+255)/256+2;
            need=rd_sweep_needs_full(cell,(rd_min(pos[0],prev[0])>>8)-pad,
                (rd_min(pos[2],prev[2])>>8)-pad,(rd_max(pos[0],prev[0])>>8)+pad,
                (rd_max(pos[2],prev[2])>>8)+pad);
        }
        if(need){
            s32 sn[3],sp,sd;
            #ifdef WITH_RD_FINE_GRID
            if(rd_contact_indexed(m,rd_solid_aux[slot],rd_fine_1+slot,pos,prev,radius,sn,&sp,&sd)&&sp>0&&
#else
            if(rd_contact_core(m,rd_solid_aux[slot],pos,prev,radius,sn,&sp,&sd)&&sp>0&&
#endif
               (!road||(abs32(sn[1])<8192&&sp>*pen+128))){
                for(s32 k=0;k<3;k++)n[k]=sn[k];*pen=sp;*driving=sd&&sn[1]>8192;road=1;
            }
        }
        if(rd_traffic_contact_cached(slot,pos,prev,radius,n,pen)){road=1;*driving=0;}
    }
#endif
    return road;
}
// Native 0x708A4 position trigger. Compare in the donor's half-world
// coordinate units rather than rounding the source gate to a GBA unit.
s32 rd_gate_contains(s32 slot,s32 x,s32 y,s32 z){
    const s32 *g=rd_gate_positions_q8[slot];
    s32 dx=abs32((s16)((x>>7)-(g[0]>>7))),dy=abs32((s16)((y>>7)-(g[1]>>7))),dz=abs32((s16)((z>>7)-(g[2]>>7)));
    return dx<(slot==2?300:100)&&dy<40&&dz<(slot==2?100:300);
}
void rd_spawn(s32 slot,s32 *x,s32 *y,s32 *z,s32 *heading){
    const RdMap *m=rd_maps+slot;s32 spawn_y;
    if(!(rd_practice && slot<2)){
        // The loader pose is for the intro. The actual playable start is
        // written by the post-intro native routine, with US lane selection.
        const s32 *p=rd_playable_start_q8[slot];
        *x=(p[0]+128)>>8;*y=p[1];*z=(p[2]+128)>>8;*heading=p[3];return;
    }
    *x=m->px;*z=m->pz;spawn_y=m->py;*heading=m->ph;
    // Find the nearest upward road plane at the loader's spawn X/Z.
    s32 c=cell_of(*x,*z),best=0x7fffffff;*y=spawn_y*256;
    if(c<0)return;
    for(s32 i=m->offset[c];i<m->offset[c+1];i++){
        const RdTri *t=m->t+m->ids[i];if(t->n[1]<8192)continue;
        s32 q[3]={(*x-t->p[0])*16,0,(*z-t->p[2])*16};
        q[1]=-((q[0]*t->n[0]+q[2]*t->n[2])/t->n[1]);
        if(!inside(t,q))continue;
        s32 h=t->p[1]*256+q[1]*16,dist=abs32(h-spawn_y*256);
        if(dist<best){best=dist;*y=h;}
    }
}
void rd_spawn_q8(s32 slot,s32 *x,s32 *y,s32 *z,s32 *heading){
    if(rd_practice&&slot<2){rd_spawn(slot,x,y,z,heading);*x*=256;*z*=256;return;}
    const s32 *p=rd_playable_start_q8[slot];*x=p[0];*y=p[1];*z=p[2];*heading=p[3];
}

#ifdef WITH_RD_MODELS
// Raw Genesis material IDs select the recovered fill patterns in render.c.
static u8 rd_model_color(u8 material){return 104+(material<72?material:0);}
static u8 rd_player_color(s32 kind,const RdPlayerFace *f){(void)kind;return rd_model_color(f->material);}
void rd_player_draw(const Car *c,const s32 *m){
    if(rd_vehicle_kind>=3)return;
    const RdPlayerModel *p=rd_player_models+rd_vehicle_kind;
    if(sb_valid(c))sb_rd_project(c,p->v,p->nv,p->pivot);
    else {
        // Initial/cheat pose before a live soft body exists.
        Vec3 R,U,F,o;
#ifdef WITH_RD_SCALE_PRECISION
        r_xform_q4((c->x+8)>>4,(c->y+8)>>4,(c->z+8)>>4,&o);
#else
        r_xform(c->x>>8,c->y>>8,c->z>>8,&o);
#endif
        r_xform_dir(m[0],m[1],m[2],&R);r_xform_dir(m[3],m[4],m[5],&U);r_xform_dir(m[6],m[7],m[8],&F);
        r_source_begin_prepared(r_source_cache);
        for(s32 i=0;i<p->nv;i++){
            const s16 *v=p->v[i].p;Vec3 q;
            for(s32 k=0;k<3;k++){
                #ifdef WITH_RD_SCALE_PRECISION
                s32 dot=(&R.x)[k]*rd_native_player_scale(v[0])+(&U.x)[k]*rd_native_player_scale(v[1])+(&F.x)[k]*rd_native_player_scale(v[2]);
#else
                s32 dot=(&R.x)[k]*v[0]+(&U.x)[k]*v[1]+(&F.x)[k]*v[2];
#endif
#ifdef WITH_RD_SCALE_PRECISION
                (&q.x)[k]=(s32)(((long long)(&o.x)[k]*(1<<18)+dot+(1<<21))>>22);
#else
                (&q.x)[k]=(&o.x)[k]+((dot+(1<<21))>>22);
#endif
            }
            r_source_cache[i]=q;r_source_projected[i].info=r_source_outcode(q.x,q.y,q.z);
        }
    }
    // Reverse submission for coplanar decorations: the bucket inserts equal
    // depths in reverse order. Original corner order and material retained.
    for(s32 j=p->nf-1;j>=0;j--){
        const RdPlayerFace *f=p->f+j;
        r_source_indexed_face(f->ix,f->n,rd_player_color(rd_vehicle_kind,f),f->cull);
    }
}
static void rd_scene_lines_reserved(s32 model,s32 reserve){
    const RdLineRange *r=rd_source_line_ranges+model;
    for(s32 j=0;j<r->count && r_faces_free()>reserve;j++){
        const RdSourceLine *l=rd_source_lines+r->start+j;
        r_source_line_cam(r_source_cache+l->a,r_source_cache+l->b,rd_model_color(l->material));
    }
}
static void rd_scene_lines(s32 model){rd_scene_lines_reserved(model,99);}
// A 3-D camera-distance measure is stable when the camera pitches, rolls,
// or looks down from above the track. No square root or division.
extern s32 cam_x,cam_y,cam_z;
static inline s32 rd_traffic_distance(const RdTrafficState *s){
    return rd_max(rd_max(abs32((s->x>>8)-cam_x),abs32((s->z>>8)-cam_z)),abs32((s->y>>8)-cam_y));
}
#define RD_TRAFFIC_WORLD_RESERVE 160
static inline s32 rd_traffic_cost(s32 model){
    return rd_traffic_models[model-1].nf+rd_source_line_ranges[model].count;
}
static inline void rd_traffic_draw_one(const RdTrafficState *s,s32 reserve){
        s32 x=s->x>>8,y=s->y>>8,z=s->z>>8;
        if(!s->model || s->model>sizeof(rd_traffic_models)/sizeof(*rd_traffic_models))return;
        s32 free=r_faces_free();
        if(free<=reserve)return;
#ifdef WITH_RD_PITCH_CULL
        if(!rd_visible_volume(x,y,z,64,64))return;
#else
        s32 side,depth=r_depth(x,z,&side);
        if(depth< -40||depth>r_far+40||abs32(side)*5>=depth*4+48*7)return;
#endif
        s32 lod=350,budget=240;
#ifdef WITH_PRESENTATION
        if(r_graphics_style==2){lod=470;budget=210;}
        if(r_graphics_style==3){lod=650;budget=190;}
#endif
        // Choose a complete original model before submitting any faces.
        // The large truck has 99 faces; the old one-time 160-slot check
        // could let it consume the slots promised to the road renderer.
        s32 model=s->model;
        if((model&1) && (rd_traffic_distance(s)>lod || (reserve && free<budget) || rd_traffic_cost(model)>free-reserve))model++;
        if(rd_traffic_cost(model)>free-reserve)return;
        const RdTrafficModel *m=rd_traffic_models+model-1;
        s32 basis[3][3];traffic_basis(s,basis);
        Vec3 o,R,U,F;
#ifdef WITH_RD_SCALE_PRECISION
        r_xform_q4((s->x+8)>>4,(s->y+8)>>4,(s->z+8)>>4,&o);
#else
        r_xform(x,y,z,&o);
#endif
        // Rotate source local coordinates through the road frame (yaw, pitch, bank).
        r_xform_dir(basis[0][0],basis[0][1],basis[0][2],&R);
        r_xform_dir(basis[1][0],basis[1][1],basis[1][2],&U);
        r_xform_dir(basis[2][0],basis[2][1],basis[2][2],&F);
        r_source_begin_prepared(r_source_cache);
        for(s32 k=0;k<m->nv;k++){
            const Sh2Vertex *v=m->v+k;Vec3 q;
            for(s32 j=0;j<3;j++){
                s32 dot=(&R.x)[j]*v->x+(&U.x)[j]*v->y+(&F.x)[j]*v->z;
#ifdef WITH_RD_SCALE_PRECISION
                (&q.x)[j]=((&o.x)[j]*2048+dot+16384)>>15;
#else
                (&q.x)[j]=(&o.x)[j]+((dot+16384)>>15);
#endif
            }
            r_source_cache[k]=q;
            r_source_projected[k].info=r_source_outcode(q.x,q.y,q.z);
        }
        for(s32 j=m->nf-1;j>=0;j--){const RdModelFace *f=m->f+j;r_source_indexed_face(f->ix,f->n,rd_model_color(f->material),0);}
        rd_scene_lines_reserved(model,reserve);
}
static void rd_traffic_draw_ordered(s32 slot,s32 reserve){
    if(rd_traffic_slot!=slot||!rd_scene_enabled)return;
    // Stable nearest-first allocation of a finite polygon budget. Render
    // order is still determined by the painter queue, not this sort.
    u8 ids[12];s32 dist[12],count=0;
    for(s32 i=0;i<rd_traffic_active_count;i++){
        s32 d=rd_traffic_distance(rd_traffic_state+i),j=count++;
        while(j>0 && dist[j-1]>d){dist[j]=dist[j-1];ids[j]=ids[j-1];j--;}
        dist[j]=d;ids[j]=i;
    }
    for(s32 i=0;i<count;i++)rd_traffic_draw_one(rd_traffic_state+ids[i],reserve);
}
void rd_traffic_draw(s32 slot){rd_traffic_draw_ordered(slot,RD_TRAFFIC_WORLD_RESERVE);}
void rd_traffic_draw_after_world(s32 slot){rd_traffic_draw_ordered(slot,0);}
#ifdef WITH_PRESENTATION
static s32 replay_signal_override=-1;
u8 rd_replay_signal(void){return rd_traffic_slot==rd_slot()?(rd_signal_tick<180?48:rd_signal_tick<540?50:49):48;}
void rd_replay_set_signal(s32 model){replay_signal_override=model;}
void rd_replay_capture(const Car *c,RdReplayActor *out){
    s32 d[RD_REPLAY_ACTORS];
    for(s32 i=0;i<RD_REPLAY_ACTORS;i++){d[i]=0x7fffffff;out[i]=(RdReplayActor){0};}
    if(rd_traffic_slot!=rd_slot()||!rd_scene_enabled)return;
    for(s32 i=0;i<rd_traffic_active_count;i++){
        const RdTrafficState *s=rd_traffic_state+i;
        s32 dist=abs32((s->x>>8)-(c->x>>8))+abs32((s->z>>8)-(c->z>>8));
        if(dist>=d[RD_REPLAY_ACTORS-1])continue;
        s32 j=RD_REPLAY_ACTORS-1;
        while(j && dist<d[j-1]){d[j]=d[j-1];out[j]=out[j-1];j--;}
        d[j]=dist;out[j]=(RdReplayActor){s->x>>7,s->y>>7,s->z>>7,s->yaw,s->pitch,s->bank,s->model,(u8)(i+1)};
    }
}
void rd_replay_draw(const RdReplayActor *actors){
    // Replay submits the map first. Do not reserve slots for a world that
    // is already queued, and rank recorded actors against the replay eye.
    u8 ids[RD_REPLAY_ACTORS];s32 dist[RD_REPLAY_ACTORS],count=0;
    for(s32 i=0;i<RD_REPLAY_ACTORS;i++){
        const RdReplayActor *a=actors+i;
        if(!a->model || a->model>sizeof(rd_traffic_models)/sizeof(*rd_traffic_models))continue;
        s32 d=rd_max(rd_max(abs32((a->x>>1)-cam_x),abs32((a->z>>1)-cam_z)),abs32((a->y>>1)-cam_y));
        s32 j=count++;while(j>0 && dist[j-1]>d){dist[j]=dist[j-1];ids[j]=ids[j-1];j--;}
        dist[j]=d;ids[j]=i;
    }
    for(s32 i=0;i<count;i++){
        const RdReplayActor *a=actors+ids[i];
        RdTrafficState s={0};s.x=(s32)a->x*128;s.y=(s32)a->y*128;s.z=(s32)a->z*128;
        s.yaw=a->yaw;s.pitch=a->pitch;s.bank=a->bank;s.model=a->model;s.sn=isin(s.yaw);s.cs=icos(s.yaw);
        rd_traffic_draw_one(&s,0);
    }
}
#endif
#ifdef WITH_RD_PITCH_CULL
// The chase eye can be behind a real source object even when the player's
// road is clear. Intersect the car-to-eye segment with the placed scene,
// not with the flat ground or a guessed X/Z collision box. This is a
// visual camera query only; it does not change vehicle collision geometry.
static inline Vec3 rd_cam_sub(Vec3 a,Vec3 b){return (Vec3){a.x-b.x,a.y-b.y,a.z-b.z};}
static inline Vec3 rd_cam_cross(Vec3 a,Vec3 b){return (Vec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static inline long long rd_cam_dot(Vec3 a,Vec3 b){return (long long)a.x*b.x+(long long)a.y*b.y+(long long)a.z*b.z;}
static s32 rd_cam_triangle(Vec3 from,Vec3 d,Vec3 a,Vec3 b,Vec3 c,s32 best){
    Vec3 e1=rd_cam_sub(b,a),e2=rd_cam_sub(c,a),p=rd_cam_cross(d,e2);
    long long det=rd_cam_dot(e1,p);if(!det)return best;
    Vec3 t=rd_cam_sub(from,a);long long u=rd_cam_dot(t,p);
    if(det<0?u>0||u<det:u<0||u>det)return best;
    Vec3 q=rd_cam_cross(t,e1);long long v=rd_cam_dot(d,q),hit=rd_cam_dot(e2,q);
    if(det<0){det=-det;u=-u;v=-v;hit=-hit;}
    if(v<0||u+v>det||hit<=0||hit>det)return best;
    if(hit*1024>=det*best)return hit==det && best==1024?1023:best;
    s32 lo=0,hi=best;while(hi-lo>1){s32 mid=(hi+lo)>>1;if(det*mid<=hit*1024)lo=mid;else hi=mid;}return lo;
}
s32 rd_camera_fraction(s32 slot,const Vec3 *from,const Vec3 *to){
    if((u32)slot>=3 || !rd_scene_enabled)return 1024;
    Vec3 d=rd_cam_sub(*to,*from);
    s32 reach=rd_max(abs32(d.x),rd_max(abs32(d.y),abs32(d.z))),scale=1024;
    if(!reach)return 1024;
    if(reach>1024){scale=1024*1024/reach;d.x=d.x*scale/1024;d.y=d.y*scale/1024;d.z=d.z*scale/1024;reach=1024;}
    Vec3 end={from->x+d.x,from->y+d.y,from->z+d.z};
    s32 x0=rd_min(from->x,end.x),x1=rd_max(from->x,end.x),
        y0=rd_min(from->y,end.y),y1=rd_max(from->y,end.y),
        z0=rd_min(from->z,end.z),z1=rd_max(from->z,end.z),best=1024;
    const RdSceneInstance *scene=rd_scenes[slot];
    const RdCamNode *nodes=rd_camera_nodes[slot];
    for(s32 n=0;n<rd_camera_node_counts[slot];){
        const RdCamNode *node=nodes+n;const s16 *bb=node->b;
        if(bb[3]<x0||bb[0]>x1||bb[5]<z0||bb[2]>z1||bb[4]<y0||bb[1]>y1){n=node->escape;continue;}
        n++;
        s32 i=node->instance;
        if(i==255 || (rd_scene_flags[slot][i]&8))continue;
        const RdSceneInstance *o=scene+i;
        for(s32 j=0;j<o->nf;j++){
            const RdModelFace *f=o->f+j;Vec3 v[4];s32 outside=63;
            for(s32 k=0;k<f->n;k++){
                const Sh2Vertex *p=o->v+f->ix[k];v[k]=(Vec3){p->x,p->y,p->z};
                outside&=(p->x<x0)|((p->x>x1)<<1)|((p->y<y0)<<2)|((p->y>y1)<<3)|((p->z<z0)<<4)|((p->z>z1)<<5);
            }
            if(outside)continue;
            best=rd_cam_triangle(*from,d,v[0],v[1],v[2],best);
            if(f->n==4)best=rd_cam_triangle(*from,d,v[0],v[2],v[3],best);
            if(!best)return 0;
        }
    }
    // Leave a near-plane safety margin only for an actual intersection.
    if(best<1024)best=rd_max(0,best-(12*1024+reach-1)/reach);
    return best*scale/1024;
}
#endif
typedef struct {u8 order[128];s32 count;} RdSceneList;
// Gather and stably sort once. The ground, road-cover and decoration passes
// share this same immutable list; all retain their original submission order.
static void rd_scene_collect(s32 slot,s32 x,s32 z,RdSceneList *list){
    list->count=0;
    if(!rd_scene_enabled)return;
    const RdSceneInstance *scene=rd_scenes[slot];
    // The original three lens models share one signal state for the entire
    // scene pass. No simulation step runs inside this drawing loop.
    s32 signal=rd_traffic_slot==slot?(rd_signal_tick<180?48:rd_signal_tick<540?50:49):48;
#ifdef WITH_PRESENTATION
    if(replay_signal_override>=48 && replay_signal_override<=50)signal=replay_signal_override;
#endif
    u16 distance[128];s32 count=0;
    for(s32 i=0;i<rd_scene_counts[slot];i++){
        if(rd_scene_flags[slot][i]&8)continue;
        const RdSceneInstance *o=scene+i;
        // The source record lists three mutually exclusive models at the
        // same signal position. Render a single active lens state.
        if(o->model>=48 && o->model<=50 && o->model!=signal)continue;
#ifdef WITH_RD_PITCH_CULL
        if(!rd_scene_visible(slot,i))continue;
#else
        if(abs32(o->x-x)>r_far+o->radius || abs32(o->z-z)>r_far+o->radius)continue;
        if(!r_visible(o->x,o->z,o->radius))continue;
#endif
        s32 d=rd_max(abs32(o->x-x),abs32(o->z-z))-o->radius;if(d<0)d=0;
        if(count>=128)break;
        s32 j=count++;while(j>0 && distance[j-1]>d){distance[j]=distance[j-1];list->order[j]=list->order[j-1];j--;}
        distance[j]=d;list->order[j]=i;
    }
    list->count=count;
}
static void rd_scene_draw(s32 slot,s32 x,s32 z,s32 floor_only,const RdSceneList *list){
    const RdSceneInstance *scene=rd_scenes[slot];
    for(s32 j=0;j<list->count;j++){
        s32 i=list->order[j];const RdSceneInstance *o=scene+i;
        s32 ground=o->model>=26 && o->model<=29 && o->y==rd_maps[slot].floor;
        if(ground!=(floor_only==1))continue;
        if(floor_only==2 && rd_cover_off[slot][i]==rd_cover_off[slot][i+1])continue;
        if(floor_only==1){
            // Preserve polygon order and exact -1 terrain offset. Shared
            // vertices are transformed once instead of once per face.
#ifdef WITH_RD_SCALE_PRECISION
            rd_placed_prepare(slot,i,0,1);
#else
            for(s32 k=0;k<o->nv;k++)r_xform(o->v[k].x,o->v[k].y-1,o->v[k].z,r_source_cache+k);
#endif
            for(s32 j=0;j<o->nf;j++){
                const RdModelFace *f=o->f+j;Vec3 q[4];
                for(s32 k=0;k<f->n;k++)q[k]=r_source_cache[f->ix[k]];
                r_ground_cam(q,f->n,rd_model_color(f->material));
            }
            rd_scene_lines(rd_line_models[slot][i][0]);
        }else{
            s32 reserve=floor_only==2?192:100;
            if(r_faces_free()<reserve)break;
            s32 has_cover=rd_cover_off[slot][i]!=rd_cover_off[slot][i+1];
            // Coverage is derived from the exact near mesh, not its proxy.
            s32 lod=o->lod;
#ifdef WITH_PRESENTATION
            if(r_graphics_style==3)lod+=lod/2;
#endif
            s32 distant=!has_cover && (abs32(o->x-x)>=lod || abs32(o->z-z)>=lod);
            const RdModelFace *faces=distant?o->far_f:o->f;
            s32 nf=distant?o->far_nf:o->nf;
#ifdef WITH_RD_SCALE_PRECISION
            rd_placed_prepare(slot,i,distant,0);
#else
            r_source_static_prepare(distant?o->far_v:o->v,r_source_cache,distant?o->far_nv:o->nv);
#endif
#ifdef WITH_RD_RENDER_METADATA
            const u8 *render_flags=rd_render_flags(slot,i,distant);
#endif
            for(s32 j=0;j<nf && r_faces_free()>=reserve;j++){
                const RdModelFace *f=faces+j;
                s32 covers=0;
#ifdef WITH_RD_RENDER_METADATA
                covers=(render_flags[j]&1)!=0;
#else
                for(s32 k=rd_cover_off[slot][i];k<rd_cover_off[slot][i+1];k++)if(rd_cover_ref[slot][k].face==j){covers=1;break;}
#endif
                if((floor_only==2)!=covers)continue;
                // Broad source road/terrain faces use far-depth ordering;
                // buildings and small decals retain normal painter depth.
#ifdef WITH_RD_RENDER_METADATA
                u32 header=render_flags[j]&4;
#else
                u32 header=0;
                if(rd_scene_flags[slot][i]&(2|16|32)){
                    const Sh2Vertex *v=distant?o->far_v:o->v;
                    s32 y0=v[f->ix[0]].y,y1=y0,x0=v[f->ix[0]].x,x1=x0,z0=v[f->ix[0]].z,z1=z0;
                    for(s32 k=1;k<f->n;k++){const Sh2Vertex *q=v+f->ix[k];y0=rd_min(y0,q->y);y1=rd_max(y1,q->y);x0=rd_min(x0,q->x);x1=rd_max(x1,q->x);z0=rd_min(z0,q->z);z1=rd_max(z1,q->z);}
                    if(y1-y0<=8 && rd_max(x1-x0,z1-z0)>=100)header=4;
                }
#endif
#ifdef WITH_RD_PITCH_CULL
                // Source abutment end walls and the large green ramp are
                // under the road when seen from above. Paint these specific
                // underlays into the ground layer, not over the road queue.
                // Below the deck/plane retain ordinary depth ordering.
                if((o->model==37 && (f->material==2 || f->material==47)) || (o->model==87 && j==0)){
                    const Sh2Vertex *v=distant?o->far_v:o->v;
                    s32 above=0;
                    if(o->model==37){above=1;for(s32 k=0;k<f->n;k++){
                        s32 y=v[f->ix[k]].y;
                        if(cam_y<y || (f->material==47 && y!=rd_maps[slot].floor))above=0;
                    }}
                    else {const Sh2Vertex *a=v+f->ix[0],*b=v+f->ix[1],*c=v+f->ix[2];
                        s32 ux=b->x-a->x,uy=b->y-a->y,uz=b->z-a->z,vx=c->x-a->x,vy=c->y-a->y,vz=c->z-a->z;
                        s32 nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
                        long long d=(long long)nx*(cam_x-a->x)+(long long)ny*(cam_y-a->y)+(long long)nz*(cam_z-a->z);
                        above=ny>0?d>=0:ny<0&&d<=0;
                    }
                    if(above){Vec3 q[4];for(s32 k=0;k<f->n;k++)q[k]=r_source_cache[f->ix[k]];
                        r_ground_cam(q,f->n,rd_model_color(f->material));continue;}
                }
#endif
                if(r_source_indexed_face(f->ix,f->n,rd_model_color(f->material),header)){
#ifdef WITH_RD_RENDER_METADATA
                    if(!(render_flags[j]&1))continue;
#endif
#if defined(WITH_RD_COVER_INDEX) && defined(WITH_RD_RENDER_METADATA)
                    const u16 *off=rd_cover_faces[slot]+rd_cover_instance[slot][i]+j;
                    const u16 *tri=rd_cover_tris[slot];
                    for(u32 k=off[0];k<off[1];k++)rd_cover_drawn[tri[k]]=1;
#else
                    for(s32 k=rd_cover_off[slot][i];k<rd_cover_off[slot][i+1];k++){
                        const RdCoverRef *ref=rd_cover_ref[slot]+k;
                        if(ref->face==j)rd_cover_drawn[ref->triangle]=1;
                    }
#endif
                }
            }
            if(floor_only!=2)rd_scene_lines(rd_line_models[slot][i][distant]);
        }
    }
}
#endif
#ifndef WITH_RD_MODELS
static u8 rd_model_color(u8 material){return COLOR(material==1?M_GRASS:M_ASPHALT,1);}
#endif
static inline u8 rd_road_color(const RdTri *t){
    s32 light=abs32(t->n[1]);
    return rd_model_color(light>12000?11:light>6000?10:20);
}
#if defined(WITH_RD_ROAD_PRECISION) && defined(WITH_PRESENTATION)
static inline s32 rd_same_road_vertex(const s16 *a,const s16 *b){
    return a[0]==b[0] && a[1]==b[1] && a[2]==b[2];
}
#endif
void rd_draw(s32 slot,s32 x,s32 z){
    const RdMap *m=rd_maps+slot;const s32 reach=r_far+400;
    // Neutral distant landscape behind the recovered source scenery.
    if(!m->floor){Vec3 ground[4]={{x-reach,-1,z-reach},{x+reach,-1,z-reach},{x+reach,-1,z+reach},{x-reach,-1,z+reach}};r_ground(ground,4,rd_model_color(1));}
    else {
        // Neutral source-zero floor, except coarse cutouts around source
        // valleys. These are a fallback, not recovered terrain polygons.
        s32 xmin=(x-reach)>>8,xmax=(x+reach)>>8,zmin=(z-reach)>>8,zmax=(z+reach)>>8;
        for(s32 row=zmin;row<=zmax;){
            s32 next=row+1;
            if(!rd_cut_row_has(m->cuts,row,xmin,xmax)){
                while(next<=zmax && !rd_cut_row_has(m->cuts,next,xmin,xmax))next++;
                s32 h=m->floor-1;
                Vec3 q[4]={{xmin*256,h,row*256},{(xmax+1)*256,h,row*256},{(xmax+1)*256,h,next*256},{xmin*256,h,next*256}};
                r_ground(q,4,rd_model_color(1));
            }else for(s32 col=xmin;col<=xmax;){
                s32 start=col,low=cut(m,row>=0&&row<64&&col>=0&&col<64?row*64+col:-1);col++;
                while(col<=xmax && low==cut(m,row>=0&&row<64&&col>=0&&col<64?row*64+col:-1))col++;
                s32 h=low?-1:m->floor-1;
                Vec3 q[4]={{start*256,h,row*256},{col*256,h,row*256},{col*256,h,(row+1)*256},{start*256,h,(row+1)*256}};
                r_ground(q,4,rd_model_color(1));
            }
            row=next;
        }
    }
#ifdef WITH_RD_MODELS
    RdSceneList visible;rd_scene_collect(slot,x,z,&visible);
    rd_scene_draw(slot,x,z,1,&visible);
#endif
#ifdef WITH_RD_MODELS
    for(s32 i=0;i<m->count;i++)rd_cover_drawn[i]=0;
    rd_scene_draw(slot,x,z,2,&visible);
#endif
    // Source-derived sphere bounds keep long faces visible without a per-frame
    // grid gather, triangle min/max calculations, or duplicated transforms.
    const RdBounds *bounds=rd_bounds[slot];
#ifdef WITH_RD_PITCH_CULL
    // Camera-space corners can be farther in X/Z than the view depth.
    // Keep the coarse test conservative about the actual camera, not the car.
    s32 cull_x=cam_x,cull_z=cam_z,cull_reach=r_far*2+32;
#else
    s32 cull_x=x,cull_z=z,cull_reach=reach;
#endif
    // The verified source contains at most 640 triangles per course.
    // Pack source index and distance band into one halfword. Preserve native
    // face order when the queue has room; under pressure keep the road near
    // the car before spending slots on distant geometry.
    u16 candidates[640];s32 count=0;
    for(s32 i=0;i<m->count;i++){
#ifdef WITH_RD_DRAW_GROUPS
        if(!(i&7) && !rd_group_visible(slot,i,cull_x,cull_z,cull_reach)){i+=7;continue;}
#endif
#ifdef WITH_RD_MODELS
        if(rd_scene_enabled && rd_cover_drawn[i])continue;
#endif
        const RdBounds *b=&bounds[i];
        s32 extent=cull_reach+b->radius;
        if(abs32(b->x-cull_x)>extent || abs32(b->z-cull_z)>extent)continue;
        const RdTri *t=m->t+i;
        if(!rd_road_visible(b,t))continue;
        candidates[count++]=(u16)i;
    }
    s32 pressure=count>r_faces_free()-63;
    // Sphere distance is too loose for long, narrow road faces: even a
    // face hundreds of units away can share the nearest band. Classify
    // by exact precomputed X/Z bounds, and only pay this cost when needed.
    if(pressure)for(s32 j=0;j<count;j++){
        const s16 *b=rd_contact_aux[slot][candidates[j]].bounds;
        s32 d=rd_max(0,rd_max(rd_max(b[0]-x,x-b[1]),rd_max(b[2]-z,z-b[3])));
        u16 band=d==0?0:d<=32?1:d<=96?2:d<=192?3:d<=320?4:d<=640?5:d<=1200?6:7;
        candidates[j]|=band<<10;
    }
    for(s32 band=0;band<(pressure?8:1)&&r_faces_free()>=64;band++){
        for(s32 j=0;j<count&&r_faces_free()>=64;j++){
            u16 entry=candidates[j];if(pressure&&(entry>>10)!=band)continue;
            s32 index=entry&1023;
            const RdTri *t=m->t+index;
            Vec3 q[4];for(s32 k=0;k<3;k++)q[k]=(Vec3){t->p[3*k],t->p[3*k+1],t->p[3*k+2]};
            u8 color=rd_road_color(t);
#if defined(WITH_RD_ROAD_PRECISION) && defined(WITH_PRESENTATION)
            if(r_graphics_style==3){
                u16 bits=rd_road_precision[slot][index];
                // Match the native two-triangle strips only when both faces
                // survive culling in the same budget pass. Keep both settings
                // and the 64-slot check before the second submission.
                if(!(entry&1) && j+1<count && candidates[j+1]==entry+1 && r_faces_free()>64){
                    const RdTri *next=t+1;
                    u16 next_bits=rd_road_precision[slot][index+1];
                    if((bits&7)==(next_bits&7) && ((bits>>6)&7)==((next_bits>>3)&7) &&
                       rd_same_road_vertex(t->p,next->p) && rd_same_road_vertex(t->p+6,next->p+3)){
                        q[3]=(Vec3){next->p[6],next->p[7],next->p[8]};
                        r_rd_road_pair(q,bits|((next_bits>>6)<<9),color,rd_road_color(next));
                        j++;
                        continue;
                    }
                }
                r_rd_road_face(q,bits,color);
                continue;
            }
#endif
            r_face(q,3,color,RF_TWO_SIDED|RF_SURFACE);
        }
    }
#ifdef WITH_RD_MODELS
    rd_scene_draw(slot,x,z,0,&visible);
#if defined(WITH_RD_START_ALIGNMENT) && defined(WITH_PRESENTATION)
    if(r_graphics_style>=2 && !rd_practice && r_faces_free()>8){
        const s16 *p=rd_gate_line[slot];Vec3 a,b;
        s32 mx=(p[0]+p[3])/2,mz=(p[2]+p[5])/2;
        if(abs32(mx-x)<reach && abs32(mz-z)<reach){
            r_xform(p[0],p[1],p[2],&a);r_xform(p[3],p[4],p[5],&b);
            r_source_line_cam(&a,&b,COLOR(M_LINE,0));
        }
    }
#endif
#endif
}
static void pixel(volatile u16 *page,s32 x,s32 y,u8 c){if((u32)x>=240||(u32)y>=160)return;volatile u16 *p=page+y*120+x/2;u16 a=*p;*p=x&1?(a&255)|((u16)c<<8):(a&65280)|c;}
static void line(volatile u16 *p,s32 x,s32 y,s32 xx,s32 yy,u8 c){s32 dx=abs32(xx-x),dy=-abs32(yy-y),sx=x<xx?1:-1,sy=y<yy?1:-1,err=dx+dy;for(;;){pixel(p,x,y,c);if(x==xx&&y==yy)break;s32 e=err*2;if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}}}
#ifdef WITH_RD_MAP_PREVIEW
#include "racedrivin_map_preview.h"
#endif
void rd_map(s32 slot,volatile u16 *page,s32 x0,s32 y0,s32 w,s32 h,u8 color,u8 dot_color){
#ifdef WITH_RD_MAP_PREVIEW
    if((u32)slot<3 && w==102 && h==68){
        map_preview_102x68(page,rd_map_preview_bits[slot],x0,y0,color);
        const u8 *mark=rd_practice&&slot<2?rd_map_preview_marks[slot][2]:rd_playable_start_marks[slot];
        for(s32 dy=-1;dy<=1;dy++)for(s32 dx=-1;dx<=1;dx++)
            pixel(page,x0+mark[0]+dx,y0+mark[1]+dy,dot_color);
        return;
    }
#endif
    const RdMap *m=rd_maps+slot;s32 minx=16384,minz=16384,maxx=0,maxz=0;
    for(s32 i=0;i<m->count;i++)for(s32 k=0;k<9;k+=3){s32 x=m->t[i].p[k],z=m->t[i].p[k+2];if(x<minx)minx=x;if(x>maxx)maxx=x;if(z<minz)minz=z;if(z>maxz)maxz=z;}
    s32 scx=((maxx-minx)*256)/(w-4),scz=((maxz-minz)*256)/(h-4),s=scx>scz?scx:scz;if(!s)s=1;
    for(s32 i=0;i<m->count;i+=2){const s16 *p=m->t[i].p;line(page,x0+2+(p[0]-minx)*256/s,y0+2+(p[2]-minz)*256/s,x0+2+(p[3]-minx)*256/s,y0+2+(p[5]-minz)*256/s,color);}
    s32 mx=rd_practice&&slot<2?m->px:((rd_playable_start_q8[slot][0]+128)>>8),mz=rd_practice&&slot<2?m->pz:((rd_playable_start_q8[slot][2]+128)>>8);
    s32 x=x0+2+(mx-minx)*256/s,z=y0+2+(mz-minz)*256/s;pixel(page,x,z,dot_color);pixel(page,x+1,z,dot_color);pixel(page,x,z+1,dot_color);
}
#endif
