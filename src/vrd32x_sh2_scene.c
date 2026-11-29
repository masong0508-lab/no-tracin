#include "vrd32x_sh2_scene.h"
#include "vrd32x_timing.h"
#ifdef WITH_VRD_RACE_GARAGE
#include "vrd32x_vehicle.h"
#endif
// The original per-cell vertices and indexed faces live in cartridge ROM.
// Only one bounded camera-space group is ever cached in shared scratch RAM.
typedef struct { u16 index[4]; u8 n,color,header; } Sh2Face;
typedef struct { u16 start,count,vertex_start,vertex_count; s16 x,z; u16 radius; u8 anim,motion; } Sh2Group;
typedef struct { s32 px,py,pz; s16 cos_y,sin_y; u8 kind; } Sh2Motion;
#include "vrd32x_sh2_scene_data.h"
#ifdef WITH_VRD_WIDE_CULL
#include "vrd32x_group_cull.h"
extern s32 cam_x,cam_y,cam_z,cy_cos,cy_sin,cp_cos,cp_sin;
#ifdef WITH_VRD_PITCH_CULL
typedef struct {s16 y;u16 half;} Sh2Vertical;
#include "vrd32x_vertical_bounds.h"
#endif
#endif
#define MAX_GROUPS 64
#define MAX_GROUP_VERTICES R_SOURCE_MAX_VERTICES
#define RESERVE_FACES 80
static u32 source_tick;
void vrd32x_sh2_set_tick(u32 tick){source_tick=vrd_source_step(tick);}
const u16 *vrd32x_sh2_colors(s32 slot,s32 *count)
{
    if((u32)slot>=5){*count=0;return 0;}
    *count=sh2_color_counts[slot]; return sh2_colors[slot];
}
// Original 68000 counter advances per logic update: wheel +3 ($3872),
// ship uses the same counter through $389C-$38B0, Bay +30 ($3988),
// Highland +60 ($3ABE). The GBA schedules one source update per three
// 60 Hz simulation ticks: the nominal NTSC source game-frame cadence.
static s32 motion_angle(u8 kind,u32 tick)
{
    u32 step=tick;
    if(kind==1)return (step*3)&8191;
    if(kind==2)return sh2_swing[(step*12)&1023]*4;
    if(kind==3)return (step*30)&8191;
    return (step*60)&8191;
}
static s32 q14(s32 v){return (v+8192)>>14;}
static s32 q7(s32 v){return (v+64)>>7;}
static void moving_vertices(const Sh2Vertex *v,Vec3 *cv,s32 n,const Sh2Motion *m)
{
    u32 a=(u32)motion_angle(m->kind,source_tick)&8191;
    s32 c=sh2_sine[((a+2048)&8190)>>1],s=sh2_sine[(a&8190)>>1];
    for(s32 i=0;i<n;i++){
        s32 x=v[i].x,y=v[i].y,z=v[i].z;
        if(m->kind==4){ // Highland rotates around the world Y axis.
            s32 ox=x;x=q14(x*c-z*s);z=q14(ox*s+z*c);
        }else{ // Children rotate about their own Z axis before parent yaw.
            s32 ox=x;x=q14(x*c+y*s);y=q14(y*c-ox*s);
            ox=x;x=q14(x*m->cos_y-z*m->sin_y);z=q14(ox*m->sin_y+z*m->cos_y);
        }
        r_xform(q7(m->px+x),q7(m->py+y),q7(m->pz+z),&cv[i]);
    }
}
// The selection pass is cold compared with transforming and submitting each
// selected mesh. Keep its more accurate volume math in ROM so the hot
// indexed rasterizer and camera transforms remain in the fixed IWRAM budget.
static __attribute__((noinline)) s32 gather_source_groups(s32 slot,s32 focus_x,s32 focus_z,u16 *candidates,u16 *distances){
    const Sh2Group *groups=sh2_groups[slot];s32 count=0;
#ifdef WITH_VRD_WIDE_CULL
    const s32 cx=cam_x,cz=cam_z,cc=cy_cos,cs=cy_sin,far=r_far;
#ifdef WITH_VRD_PITCH_CULL
    const s32 cy=cam_y,pc=cp_cos,ps=cp_sin;
#endif
#endif
    // Union bounds contain every frame of each animated gantry. Alternate
    // frames are never culled/submitted as independent world objects.
    for(s32 i=0;i<sh2_group_counts[slot];i++){
        const Sh2Group *g=&groups[i];
        if(g->anim==255)continue;
#ifdef WITH_VRD_WIDE_CULL
#ifdef WITH_VRD_PITCH_CULL
        const Sh2Vertical *v=&sh2_vertical[slot][i];
        #ifdef WITH_PRESENTATION
        if(r_camera_roll){if(!vrd32x_group_visible_banked(g->x-cx,v->y-cy,g->z-cz,g->radius,v->half,far,cc,cs,pc,ps))continue;}
        else
#endif
        if(!vrd32x_group_visible_pitched(g->x-cx,v->y-cy,g->z-cz,g->radius,v->half,far,cc,cs,pc,ps))continue;
#else
        if(!vrd32x_group_visible(g->x-cx,g->z-cz,g->radius,far,cc,cs))continue;
#endif
#else
        if(!r_visible(g->x,g->z,g->radius))continue;
#endif
        s32 dx=g->x-focus_x,dz=g->z-focus_z;
        if(dx<0)dx=-dx;if(dz<0)dz=-dz;
        s32 distance=dx+dz-g->radius;
        if(distance<0)distance=0;
        if(count==MAX_GROUPS && distance>=distances[count-1])continue;
        s32 at=count<MAX_GROUPS?count++:count-1;
        while(at>0 && distance<distances[at-1]){
            distances[at]=distances[at-1];candidates[at]=candidates[at-1];at--;
        }
        distances[at]=distance;candidates[at]=i;
    }
    return count;
}
IWRAM_CODE void vrd32x_sh2_draw(s32 slot,s32 focus_x,s32 focus_z)
{
    if((u32)slot>=5)return;
    const Sh2Group *groups=sh2_groups[slot];
    const Sh2Face *faces=sh2_faces[slot];
    const Sh2Vertex *vertices=sh2_vertices[slot];
    u16 candidates[MAX_GROUPS],distances[MAX_GROUPS];
    s32 count=gather_source_groups(slot,focus_x,focus_z,candidates,distances);
    // Independent of the number of rendered frames: 60 Hz simulation drives
    // the six cartridge-supplied animation poses at a nominal 10 Hz.
    u32 phase=vrd_source_gate_frame(source_tick);
    Vec3 *cache=r_source_cache;
    for(s32 j=0;j<count && r_faces_free()>RESERVE_FACES;j++){
        const Sh2Group *g=&groups[candidates[j]];
        if(g->anim)g=&groups[sh2_anim[slot][g->anim-1][phase]];
        if(g->vertex_count>MAX_GROUP_VERTICES)continue;
        const Sh2Vertex *base=vertices+g->vertex_start;
        // The rounded world coordinates are identical to the former expanded
        // faces. Transform shared vertices once rather than once per corner.
        if(g->motion){
            moving_vertices(base,cache,g->vertex_count,&sh2_motion[slot][g->motion-1]);
            r_source_prepare(cache,g->vertex_count);
        }else r_source_static_prepare(base,cache,g->vertex_count);
        s32 budget=r_faces_free()-RESERVE_FACES;
        for(s32 k=0;k<g->count && budget>0;k++){
            const Sh2Face *f=&faces[g->start+k];
            if(r_source_indexed_face(f->index,f->n,f->color,f->header|R_SOURCE_WORLD_FACE))budget--;
        }
    }
}

#ifdef WITH_VRD_SH2_CAMERA
#include "vrd32x_camera_data.h"
// Integer segment/triangle intersection. Only differences of local world
// coordinates enter cross products. The segment is bounded to 1024 units;
// the original signed 16-bit world coordinates and 64-bit determinants
// keep the test stable without division in the inner loop.
static inline Vec3 cam_sub(Vec3 a,Vec3 b){return (Vec3){a.x-b.x,a.y-b.y,a.z-b.z};}
static inline Vec3 cam_cross(Vec3 a,Vec3 b){return (Vec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static inline long long cam_dot(Vec3 a,Vec3 b){return (long long)a.x*b.x+(long long)a.y*b.y+(long long)a.z*b.z;}
static inline s32 cam_min(s32 a,s32 b){return a<b?a:b;}
static inline s32 cam_max(s32 a,s32 b){return a>b?a:b;}
static inline s32 cam_abs(s32 a){return a<0?-a:a;}
static s32 cam_triangle(Vec3 from,Vec3 d,Vec3 a,Vec3 b,Vec3 c,s32 best)
{
    Vec3 e1=cam_sub(b,a),e2=cam_sub(c,a),p=cam_cross(d,e2);
    long long det=cam_dot(e1,p);
    if(!det)return best;
    Vec3 t=cam_sub(from,a);
    long long u=cam_dot(t,p);
    if(det<0?u>0||u<det:u<0||u>det)return best;
    Vec3 q=cam_cross(t,e1);
    long long v=cam_dot(d,q),hit=cam_dot(e2,q);
    if(det<0){det=-det;u=-u;v=-v;hit=-hit;}
    if(v<0||u+v>det||hit<=0||hit>det)return best;
    if(hit==det && best==1024)return 1023; // contact exactly at the eye
    if(hit*1024>=det*best)return best;
    // Bounded binary division (no 64-bit runtime division helper).
    s32 lo=0,hi=best;
    long long scaled=hit*1024;
    while(hi-lo>1){s32 mid=(hi+lo)>>1;if(det*mid<=scaled)lo=mid;else hi=mid;}
    return lo;
}

s32 vrd32x_sh2_camera_fraction(s32 slot,const Vec3 *from,const Vec3 *to)
{
    if((u32)slot>=5)return 1024;
    Vec3 d=cam_sub(*to,*from);
    s32 reach=cam_max(cam_abs(d.x),cam_max(cam_abs(d.y),cam_abs(d.z)));
    // During a distant wreck the smoothed camera can be left behind. The
    // protection remains bounded and pulls it toward the car instead.
    s32 scale=1024;
    if(reach>1024){scale=(1024*1024)/reach;d.x=d.x*scale/1024;d.y=d.y*scale/1024;d.z=d.z*scale/1024;reach=1024;}
    if(!reach)return scale;
    Vec3 end={from->x+d.x,from->y+d.y,from->z+d.z};
    s32 x0=cam_min(from->x,end.x),x1=cam_max(from->x,end.x),
        y0=cam_min(from->y,end.y),y1=cam_max(from->y,end.y),
        z0=cam_min(from->z,end.z),z1=cam_max(from->z,end.z);
    s32 cx0=cam_max(0,x0>>8),cx1=cam_min(63,x1>>8),
        cz0=cam_max(0,z0>>8),cz1=cam_min(63,z1>>8);
    const u16 *offsets=cam_offsets[slot];const u32 *refs=cam_refs[slot];
    const Sh2Group *groups=sh2_groups[slot];
    const Sh2Face *faces=sh2_faces[slot];const Sh2Vertex *vertices=sh2_vertices[slot];
    s32 best=1024;
    for(s32 z=cz0;z<=cz1;z++)for(s32 x=cx0;x<=cx1;x++){
        s32 cell=z*64+x;
        for(s32 i=offsets[cell];i<offsets[cell+1];i++){
            u32 id=refs[i];const Sh2Group *g=&groups[id>>8];
            s32 fi=g->start+(id&255);
#ifdef VRD_CAMERA_FACE_BOUNDS
            // Exact world-space per-face bounds are generated once from
            // the same static rounded vertices. Reject most candidates
            // before fetching any indexed vertices; no change to ray math.
            const s16 *b=cam_bounds[slot][fi];
            if(b[1]<y0 || b[0]>y1 || b[3]<x0 || b[2]>x1 || b[5]<z0 || b[4]>z1)continue;
            // The camera index inserts each face into every covered cell.
            // Test only its first cell within this query's rectangle. The
            // same complete polygon and ray are tested, so duplicates
            // cannot improve the minimum intersection fraction.
            if(x!=cam_max(cx0,b[2]>>8) || z!=cam_max(cz0,b[4]>>8))continue;
#endif
            const Sh2Face *f=&faces[fi];
            const Sh2Vertex *base=vertices+g->vertex_start;
            Vec3 v[4];
#ifndef VRD_CAMERA_FACE_BOUNDS
            s32 left=1,right=1,below=1,above=1,back=1,front=1;
#endif
            for(s32 j=0;j<f->n;j++){
                const Sh2Vertex *p=&base[f->index[j]];
                v[j]=(Vec3){p->x,p->y,p->z};
#ifndef VRD_CAMERA_FACE_BOUNDS
                left&=p->x<x0;right&=p->x>x1;below&=p->y<y0;above&=p->y>y1;back&=p->z<z0;front&=p->z>z1;
#endif
            }
#ifndef VRD_CAMERA_FACE_BOUNDS
            if(left||right||below||above||back||front)continue;
#endif
            best=cam_triangle(*from,d,v[0],v[1],v[2],best);
            if(f->n==4)best=cam_triangle(*from,d,v[0],v[2],v[3],best);
            if(!best)return 0;
        }
    }
    if(best<1024){
        // Pull in by at least 20 world units along the dominant axis to
        // leave space for the near plane, and avoid rounding into the wall.
        s32 margin=(20*1024+reach-1)/reach;
        best=cam_max(0,best-margin);
    }
    return best*scale/1024;
}
#endif

#if defined(WITH_VRD_SH2_CAMERA) && defined(WITH_VRD_SH2_BARRIERS)
#include "vrd32x_barrier_data.h"
// Clip an original source triangle/quad against the actual imported car's
// convex horizontal hull and vertical body interval, in Q4 car-local units.
// Conservative contact volume; it is not per-triangle vehicle deformation.
static s32 wall_plane(Vec3 v,s32 ax,s32 ay,s32 az,s32 lim){return ax*v.x+ay*v.y+az*v.z-lim;}
static s32 wall_clip(Vec3 *in,Vec3 *out,s32 n,s32 ax,s32 ay,s32 az,s32 lim){
    s32 m=0;Vec3 a=in[n-1];s32 da=wall_plane(a,ax,ay,az,lim);
    for(s32 j=0;j<n;j++){
        Vec3 b=in[j];s32 db=wall_plane(b,ax,ay,az,lim);
        if((da<0)!=(db<0)){
            // Ratio in Q8. Source tile-local bounds keep products small.
            s32 f=(da*256)/(da-db);
            out[m++]=(Vec3){a.x+((b.x-a.x)*f>>8),a.y+((b.y-a.y)*f>>8),a.z+((b.z-a.z)*f>>8)};
        }
        if(db>=0)out[m++]=b;
        a=b;da=db;
    }
    return m;
}
static s32 wall_hull_hit_for(const Sh2Vertex *base,const Sh2Face *f,s32 x,s32 y,s32 z,s32 co,s32 si,
                            const s16 (*hull)[2],s32 sides,s32 height){
    // A convex quad clipped by two vertical planes and up to 18 hull
    // planes cannot grow past 24 vertices. No dynamic allocation.
#ifdef WITH_VRD_RACE_GARAGE
    Vec3 a[24],b[24],*in=a,*out=b;
#else
    Vec3 a[16],b[16],*in=a,*out=b;
#endif
    s32 n=f->n;
    for(s32 j=0;j<n;j++){
        const Sh2Vertex *p=&base[f->index[j]];s32 dx=p->x-x,dz=p->z-z;
        a[j]=(Vec3){(dx*co-dz*si)>>10,(p->y-y)*16,(dx*si+dz*co)>>10};
    }
    // Keep the low body clear of the road plane; the source geometry is
    // rounded to GBA units and the car has a shallow underfloor clearance.
    n=wall_clip(in,out,n,0,1,0,3*16);if(!n)return 0;in=b;out=a;
    n=wall_clip(in,out,n,0,-1,0,-height*16);if(!n)return 0;in=a;out=b;
    for(s32 j=0;j<sides;j++){
        const s16 *p=hull[j],*q=hull[j+1<sides?j+1:0];
        s32 dx=q[0]-p[0],dz=q[1]-p[1];
        n=wall_clip(in,out,n,-dz,0,dx,(-dz*p[0]+dx*p[1])*16);
        if(!n)return 0;Vec3 *t=in;in=out;out=t;
    }
    return n>=3;
}
#ifndef WITH_VRD_RACE_GARAGE
static s32 wall_hull_hit(const Sh2Vertex *base,const Sh2Face *f,s32 x,s32 y,s32 z,s32 co,s32 si){
    return wall_hull_hit_for(base,f,x,y,z,co,si,barrier_hull,8,20);
}
#endif
static s32 wall_overlap_full(s32 slot,s32 x,s32 y,s32 z,s32 heading){
    if((u32)slot>=5)return 0;
    s32 co=icos(heading>>6),si=isin(heading>>6);
    s32 x0=x,x1=x,z0=z,z1=z,sides=8,height=20;
    const s16 (*hull)[2]=barrier_hull;
#ifdef WITH_VRD_RACE_GARAGE
    hull=vrd32x_race_hull(&sides,&height);
#endif
    for(s32 j=0;j<sides;j++){
        s32 a=hull[j][0],b=hull[j][1];
        s32 px=x+((a*co+b*si)>>14),pz=z+((b*co-a*si)>>14);
        x0=cam_min(x0,px-1);x1=cam_max(x1,px+1);z0=cam_min(z0,pz-1);z1=cam_max(z1,pz+1);
    }
    const u16 *offsets=wall_offsets[slot];const u32 *refs=wall_refs[slot];
    for(s32 cz=cam_max(0,z0>>8);cz<=cam_min(63,z1>>8);cz++)for(s32 cx=cam_max(0,x0>>8);cx<=cam_min(63,x1>>8);cx++){
        s32 cell=cz*64+cx;
        for(s32 i=offsets[cell];i<offsets[cell+1];i++){
            u32 id=refs[i];const Sh2Group *g=&sh2_groups[slot][id>>8];s32 fi=g->start+(id&255);
            const s16 *b=cam_bounds[slot][fi];
            if(b[1]<y+3||b[0]>y+height||b[3]<x0||b[2]>x1||b[5]<z0||b[4]>z1)continue;
            if(wall_hull_hit_for(sh2_vertices[slot]+g->vertex_start,&sh2_faces[slot][fi],x,y,z,co,si,hull,sides,height))return 1;
        }
    }
    return 0;
}
s32 vrd32x_sh2_barrier_overlap(s32 slot,s32 x,s32 y,s32 z,s32 heading){
    if((u32)slot>=5)return 0;
#ifdef VRD_WALL_FAST_BOUNDS
    if((u32)x<16384 && (u32)z<16384){
        u32 cell=((u32)z>>5)*512+((u32)x>>5);
        if(!(wall_possible[slot][cell>>3]&(1u<<(cell&7))))return 0;
    }
#endif
    return wall_overlap_full(slot,x,y,z,heading);
}
#endif
