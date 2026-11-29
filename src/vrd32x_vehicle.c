#include "vrd32x_vehicle.h"
#include "vrd32x_sh2_scene.h"
// All vertices, polygon indices and palette entries are cartridge-ROM data.
typedef struct {u16 index[4];u8 n,color,header;s16 normal[3];} VrdVehicleFace;
typedef struct {const Sh2Vertex *v;const VrdVehicleFace *f;u16 nv,nf;} VrdVehicleModel;
typedef struct {u8 dst;u16 rgb;} VrdVehicleColor;
#include "vrd32x_vehicle_data.h"
#ifndef VRD_VEHICLE_FRAC_BITS
#define VRD_VEHICLE_FRAC_BITS 0
#endif
/* Source model coordinates retain four fractional bits. Round once
 * after rotating into the camera basis, not before wheel/body rotation.
 * Legacy whole-unit data continue to use their original shift. */
static inline s32 vehicle_offset(s32 dot){
#if VRD_VEHICLE_FRAC_BITS
    return (dot+(1<<(13+VRD_VEHICLE_FRAC_BITS)))>>(14+VRD_VEHICLE_FRAC_BITS);
#else
    return dot>>14;
#endif
}
static inline Vec3 vehicle_camera_point(s32 a,s32 b,s32 c,Vec3 origin,Vec3 lr,Vec3 lu,Vec3 lf){
    return (Vec3){origin.x+vehicle_offset(a*lr.x+b*lu.x+c*lf.x),
                  origin.y+vehicle_offset(a*lr.y+b*lu.y+c*lf.y),
                  origin.z+vehicle_offset(a*lr.z+b*lu.z+c*lf.z)};
}
#ifdef WITH_VRD_STUNT_GARAGE
typedef struct {
    VrdVehicleModel model;
    const u8 *parts,*face_parts;
    const Sh2Vertex *pivots;
    const u16 *rgb;
    const u8 *used;
    u8 count;
} StuntVehicle;
#include "vrd32x_stunt_vehicle_data.h"
#endif
#ifdef WITH_VRD_RACE_GARAGE
#include "vrd32x_race_vehicle_data.h"
u8 g_vrd_race_vehicle EWRAM_BSS;
#ifdef WITH_VRD_NATIVE_SCALE
#include "vrd32x_native_scale_data.h"
// Native race coordinates are independent of handling on the source courses.
// The custom stunt city retains its independently calibrated dimensions.
static u8 adapted_scale EWRAM_BSS;
void vrd32x_set_native_scale(s32 enabled){adapted_scale=!enabled;}
s32 vrd32x_native_scale(void){return !adapted_scale;}
void vrd32x_native_rig(s32 kind,s32 bounds[2][3],s32 hubs[4][4]){
    if((u32)kind>=3)kind=0;
    const VrdVehicleModel *m=&native_models[kind][0];
    const Sh2Vertex *pv=native_pivots[kind];
    const u8 *parts=native_parts[kind];
    s32 wheel_lo[4]={32767,32767,32767,32767},rear_lo=32767,rear_hi=-32768;
    for(s32 a=0;a<3;a++){bounds[0][a]=32767;bounds[1][a]=-32768;}
    for(s32 i=0;i<m->nv;i++){
        const Sh2Vertex *v=m->v+i;
        s32 p=parts[i];
        if(!p){
            s32 q[3]={2*v->x,2*v->y,2*v->z};
            for(s32 a=0;a<3;a++){if(q[a]<bounds[0][a])bounds[0][a]=q[a];if(q[a]>bounds[1][a])bounds[1][a]=q[a];}
        }else{
            s32 w=p<3?p-1:2+(v->x>=0);
            if(v->y<wheel_lo[w])wheel_lo[w]=v->y;
            if(p==3 && v->x>=0){if(v->x<rear_lo)rear_lo=v->x;if(v->x>rear_hi)rear_hi=v->x;}
        }
    }
    for(s32 w=0;w<4;w++){
        const Sh2Vertex *p=&pv[w<2?w+1:3];
        hubs[w][0]=w<2?2*p->x:(w==2?-(rear_lo+rear_hi):rear_lo+rear_hi);
        hubs[w][1]=2*p->y;hubs[w][2]=2*p->z;
        hubs[w][3]=2*(p->y-wheel_lo[w]);
    }
}

#endif
const char *vrd32x_race_vehicle_name(void){
    static const char *const names[]={"FORMULA","STOCK","PROTOTYPE"};
    return names[g_vrd_race_vehicle<3?g_vrd_race_vehicle:0];
}
const s8 *vrd32x_race_footprint(void){
    s32 k=g_vrd_race_vehicle<3?g_vrd_race_vehicle:0;
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd32x_native_scale())return native_footprints[k];
#endif
    return race_footprint[k];
}
const s16 (*vrd32x_race_hull(s32 *n,s32 *height))[2]{
    s32 kind=g_vrd_race_vehicle<3?g_vrd_race_vehicle:0;
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd32x_native_scale()){
        *n=native_hull_counts[kind];*height=native_hull_heights[kind];return native_hulls[kind];
    }
#endif
    *n=race_hull_count[kind];*height=race_hull_height[kind];return race_hulls[kind];
}
// The original render-only s32 stores two unsigned Q6 angle accumulators.
// No Car/SlotSave size change. Reverse travel is exactly symmetric.
u32 vrd32x_wheels_advance(u32 phase,s32 kind,s32 forward){
    if((u32)kind>=3)return phase;
    if(forward>32767)forward=32767; if(forward<-32767)forward=-32767;
    const u16 *k=race_wheel_coeff[kind];
    u32 f=(phase+(u32)(forward*k[0]/256))&65535;
    u32 r=((phase>>16)+(u32)(forward*k[1]/256))&65535;
    return f|(r<<16);
}
#ifdef WITH_VRD_NATIVE_SCALE
u32 vrd32x_race_wheels_advance(u32 phase,s32 kind,s32 forward){
    if(!vrd32x_native_scale())return vrd32x_wheels_advance(phase,kind,forward);
    if((u32)kind>=3)return phase;
    if(forward>32767)forward=32767;if(forward<-32767)forward=-32767;
    const u16 *k=native_coeff[kind];
    u32 f=(phase+(u32)(forward*k[0]/256))&65535;
    u32 r=((phase>>16)+(u32)(forward*k[1]/256))&65535;
    return f|(r<<16);
}
// Separating-axis test of the conservative source hulls in world Q8.
// Output a normal (Q14) and minimum translation (Q8) for the player.
// Local coordinates stay small even near world boundaries.
s32 vrd32x_native_contact_q8(s32 dx,s32 dz,s32 ah,s32 bh,s32 *nx,s32 *nz){
    if(!vrd32x_native_scale() || dx < -64*256 || dx > 64*256 || dz < -64*256 || dz > 64*256)return 0;
    s32 n,height;const s16 (*h)[2]=vrd32x_race_hull(&n,&height);
    s32 px[18],pz[18],qx[18],qz[18];
    s32 ac=icos(ah>>6),as=isin(ah>>6),bc=icos(bh>>6),bs=isin(bh>>6);
    for(s32 i=0;i<n;i++){
        px[i]=(h[i][0]*ac+h[i][1]*as)>>6;pz[i]=(h[i][1]*ac-h[i][0]*as)>>6;
        qx[i]=((h[i][0]*bc+h[i][1]*bs)>>6)-dx;qz[i]=((h[i][1]*bc-h[i][0]*bs)>>6)-dz;
    }
    s32 best=0x7fffffff,bestx=0,bestz=0;
    for(s32 j=0;j<2;j++){
        const s32 *x=j?qx:px,*z=j?qz:pz;
        for(s32 i=0;i<n;i++){
            s32 k=(i+1==n)?0:i+1,ax=z[k]-z[i],az=x[i]-x[k];
            s32 len=isqrt((u32)(ax*ax+az*az));if(!len)continue;
            ax=ax*16384/len;az=az*16384/len;
            s32 pmin=0x7fffffff,pmax=-0x7fffffff,qmin=pmin,qmax=pmax;
            for(s32 v=0;v<n;v++){
                s32 a=(px[v]*ax+pz[v]*az)>>14,b=(qx[v]*ax+qz[v]*az)>>14;
                if(a<pmin)pmin=a;if(a>pmax)pmax=a;
                if(b<qmin)qmin=b;if(b>qmax)qmax=b;
            }
            s32 left=pmax-qmin,right=qmax-pmin;
            if(left<=0||right<=0)return 0;
            s32 pen=left<right?left:right;
            if(pen<best){best=pen;bestx=left<right?-ax:ax;bestz=left<right?-az:az;}
        }
    }
    *nx=bestx;*nz=bestz;return best;
}
s32 vrd32x_native_contact(s32 dx,s32 dz,s32 ah,s32 bh,s32 *nx,s32 *nz){
    if(dx < -64 || dx > 64 || dz < -64 || dz > 64)return 0;
    return vrd32x_native_contact_q8(dx*256,dz*256,ah,bh,nx,nz);
}
#endif
static inline s32 front_angle(s32 phase){return ((u32)phase&65535)>>6;}
static inline s32 rear_angle(s32 phase){return (u32)phase>>22;}
#else
static inline s32 front_angle(s32 phase){return phase;}
static inline s32 rear_angle(s32 phase){return phase;}
#endif
static s32 custom_paint;
void vrd32x_vehicle_paint(u16 paint){custom_paint=paint!=RGB15(31,5,3);}
void vrd32x_vehicle_palette(s32 slot,u16 paint){
    vrd32x_vehicle_paint(paint);
    if((u32)slot>=5)return;
#ifdef WITH_VRD_RACE_GARAGE
    if(g_vrd_race_vehicle>0 && g_vrd_race_vehicle<3){
        s32 p=(g_vrd_race_vehicle-1)*5+slot;
        for(s32 i=0;i<race_alt_extra_count[p];i++)PAL_BG[race_alt_extra[p][i].dst]=race_alt_extra[p][i].rgb;
        return;
    }
#endif
    for(s32 i=0;i<car_extra_count[slot];i++)PAL_BG[car_extra[slot][i].dst]=car_extra[slot][i].rgb;
}
extern s32 cam_x,cam_y,cam_z,cy_cos,cy_sin,cp_cos,cp_sin;
// Wheel rotation is derived from simulated travel and steering; original
// source geometry and local pivots remain unchanged. Physics is GBA-native.
static inline void wheel_rotate(s32 *a,s32 *b,s32 *c,s32 part,s32 rc,s32 rs,s32 fc,s32 fs,s32 yc,s32 ys){
    s32 co=part==3?rc:fc,si=part==3?rs:fs;
    s32 y=*b,z=*c;*b=(y*co-z*si)>>14;*c=(y*si+z*co)>>14;
    if(part<3){s32 x=*a;z=*c;*a=(x*yc+z*ys)>>14;*c=(z*yc-x*ys)>>14;}
}
IWRAM_CODE void vrd32x_vehicle_draw_animated_q8(s32 slot,s32 x,s32 y,s32 z,const s32 *m,s32 rival,s32 depth,s32 steer,s32 phase){
    if((u32)slot>=5)return;
    // Mid/far models are the actual source rival LODs, with all wheels
    // represented in the middle mesh. Four original color rows repeat.
    const VrdVehicleModel *model=&car_models[rival<0?0:depth<0?9+(rival&3):1+2*(rival&3)+(depth>900)];
    const u8 *parts=car_player_parts,*face_parts=car_player_face_parts,*palette=car_palette[slot];
    const Sh2Vertex *pivots=car_player_pivots;
#ifdef WITH_VRD_RACE_GARAGE
    if(g_vrd_race_vehicle>0 && g_vrd_race_vehicle<3){
        s32 k=g_vrd_race_vehicle-1;
        palette=race_alt_palette[k*5+slot];
        if(rival<0){
            const StuntVehicle *v=&stunt_models[k+1];
            model=&v->model;parts=v->parts;face_parts=v->face_parts;pivots=v->pivots;
        }else model=&race_alt_models[k][(rival&3)*3+(depth<0?0:depth>900?2:1)];
    }
#endif
#ifdef WITH_VRD_NATIVE_SCALE
    s32 native=vrd32x_native_scale(),kind=g_vrd_race_vehicle<3?g_vrd_race_vehicle:0;
    if(native){
        model=&native_models[kind][rival<0?0:1+3*(rival&3)+(depth<0?0:depth>900?2:1)];
        if(rival<0){parts=native_parts[kind];face_parts=native_faceparts[kind];pivots=native_pivots[kind];}
    }
#endif
    Vec3 *cache=r_source_cache;
    s32 animated=rival<0 && (steer||phase);
    s32 rc=16384,rs=0,fc=16384,fs=0,yc=16384,ys=0;
    if(animated){rc=icos(rear_angle(phase));rs=isin(rear_angle(phase));fc=icos(front_angle(phase));fs=isin(front_angle(phase));yc=icos(steer);ys=isin(steer);}
    Vec3 lr,lu,lf,origin;
    r_xform_dir(m[0],m[1],m[2],&lr);
    r_xform_dir(m[3],m[4],m[5],&lu);
    r_xform_dir(m[6],m[7],m[8],&lf);
#ifdef WITH_VRD_NATIVE_SCALE
    // Keep the real position to 1/16 world unit until final vertex rounding.
    // Non-native garages keep their existing coordinate path.
    if(native)r_xform_q4((x+8)>>4,(y+8)>>4,(z+8)>>4,&origin);
    else
#endif
    r_xform(x>>8,y>>8,z>>8,&origin);
    // Compose the body and camera basis once. All three car classes,
    // including rival LODs and individual wheels, use fractional vertices.
    for(s32 i=0;i<model->nv;i++){
        const Sh2Vertex *v=&model->v[i];s32 a=v->x,b=v->y,c=v->z;
        if(animated && parts[i]){
            s32 part=parts[i];const Sh2Vertex *p=&pivots[part];
            a-=p->x;b-=p->y;c-=p->z;
            wheel_rotate(&a,&b,&c,part,rc,rs,fc,fs,yc,ys);
            a+=p->x;b+=p->y;c+=p->z;
        }
        Vec3 q;
#ifdef WITH_VRD_NATIVE_SCALE
        // Q7 source vertices, Q14 basis, Q4 camera origin. Combine the
        // fractional translation with the Q21 dot before rounding. Split
        // the origin into integer and fractional parts to avoid wide math.
        if(native)q=(Vec3){(origin.x>>4)+((a*lr.x+b*lu.x+c*lf.x+((origin.x&15)<<17)+(1<<20))>>21),
                           (origin.y>>4)+((a*lr.y+b*lu.y+c*lf.y+((origin.y&15)<<17)+(1<<20))>>21),
                           (origin.z>>4)+((a*lr.z+b*lu.z+c*lf.z+((origin.z&15)<<17)+(1<<20))>>21)};
        else
#endif
        q=vehicle_camera_point(a,b,c,origin,lr,lu,lf);
        cache[i]=q;r_source_projected[i].info=r_source_outcode(q.x,q.y,q.z);
    }
    r_source_begin_prepared(cache);
    // Original SH-2 light (0,-4,0) in camera space. Rotate the model
    // normal with the pose before selecting the original palette shade.
    for(s32 i=0;i<model->nf;i++){
        const VrdVehicleFace *f=&model->f[i];
        // Queue/cull first; discarded faces never need normal rotation or palette lookups.
        // Source palette colors do not undergo distance fog.
        u8 *queued=r_source_indexed_face(f->index,f->n,0,f->header);
        if(!queued)continue;
        s32 shade=0;
        if(f->header&32){
            s32 a=f->normal[0],b=f->normal[1],c=f->normal[2];
            if(animated && face_parts[i])wheel_rotate(&a,&b,&c,face_parts[i],rc,rs,fc,fs,yc,ys);
            shade=-(a*lr.y+b*lu.y+c*lf.y)>>26;
            if(shade<-4)shade=-4;if(shade>3)shade=3;
        }
        s32 index=f->color+shade;
        u8 color=palette[index];
        // Preserve the original default red palette. Alternative paint uses
        // the existing four custom shades only for original red body faces.
        if(rival<0 && custom_paint
#ifdef WITH_VRD_RACE_GARAGE
           && g_vrd_race_vehicle==0
#endif
           && index>=33 && index<=46)color=COLOR(M_CAR,3-(index-33)*4/14);
        *queued=color;
    }
}

void vrd32x_vehicle_draw_animated(s32 slot,s32 x,s32 y,s32 z,const s32 *m,s32 rival,s32 depth,s32 steer,s32 phase){
    vrd32x_vehicle_draw_animated_q8(slot,x*256,y*256,z*256,m,rival,depth,steer,phase);
}
void vrd32x_vehicle_draw(s32 slot,s32 x,s32 y,s32 z,const s32 *m,s32 rival,s32 depth){vrd32x_vehicle_draw_animated(slot,x,y,z,m,rival,depth,0,0);}

#ifdef WITH_VRD_STUNT_GARAGE
// The city shares the same physics envelope; only the complete source
// vehicle assembly and its original paint palette are selected here.
u8 g_stunt_vehicle EWRAM_BSS;
u8 stunt_fog1[48] EWRAM_BSS;
static u8 stunt_colors[96] EWRAM_BSS;

// Reserve up to 44 of the city's existing fog1 entries for the selected
// Sega paint palette. Never overwrite near materials, HUD, sky, fog2, or
// the rainbow-paint slots. Remap only the displaced distant city shades.
// The race palette and race drawing routine above remain untouched.
void vrd32x_stunt_palette(s32 kind){
    if(kind<=0 || kind>=STUNT_VEHICLE_COUNT)return;
    const StuntVehicle *v=&stunt_models[kind-1];
    u16 old[48];
    for(s32 i=0;i<48;i++){old[i]=PAL_BG[FOG1_BASE+i];stunt_fog1[i]=FOG1_BASE+i;}
    for(s32 i=0;i<v->count;i++){
        s32 k=v->used[i];stunt_colors[k]=FOG1_BASE+i;PAL_BG[FOG1_BASE+i]=v->rgb[k];
    }
    for(s32 i=0;i<v->count;i++){
        s32 r=old[i]&31,g=(old[i]>>5)&31,b=(old[i]>>10)&31,best=4000,dst=FOG2_BASE+(i>>2);
        for(s32 j=0;j<256;j++){
            // Exclude replaced entries, mutable car paint and fixed UI.
            if((j>=FOG1_BASE && j<FOG1_BASE+v->count) || (j>=COLOR(M_CAR,0) && j<=COLOR(M_CAR,3)) ||
               (j>=FOG1_BASE+COLOR(M_CAR,0) && j<=FOG1_BASE+COLOR(M_CAR,3)) ||
               (j>=COLOR(M_HUD,0) && j<=COLOR(M_HUD_BG,3)))continue;
            u16 c=PAL_BG[j];s32 dr=(c&31)-r,dg=((c>>5)&31)-g,db=((c>>10)&31)-b;
            s32 d=dr*dr+dg*dg+db*db;
            if(d<best){best=d;dst=j;if(!d)break;}
        }
        stunt_fog1[i]=dst;
    }
}

void vrd32x_stunt_draw(s32 kind,s32 x,s32 y,s32 z,const s32 *m,s32 steer,s32 phase){
    if(kind<=0 || kind>=STUNT_VEHICLE_COUNT)return;
    const StuntVehicle *v=&stunt_models[kind-1];
    const VrdVehicleModel *model=&v->model;
    Vec3 *cache=r_source_cache;
    s32 animated=steer||phase;
    s32 rc=icos(rear_angle(phase)),rs=isin(rear_angle(phase)),fc=icos(front_angle(phase)),fs=isin(front_angle(phase)),yc=icos(steer),ys=isin(steer);
    Vec3 lr,lu,lf,origin;
    r_xform_dir(m[0],m[1],m[2],&lr);r_xform_dir(m[3],m[4],m[5],&lu);r_xform_dir(m[6],m[7],m[8],&lf);
    r_xform(x,y,z,&origin);
    for(s32 i=0;i<model->nv;i++){
        const Sh2Vertex *p=&model->v[i];s32 a=p->x,b=p->y,c=p->z,part=v->parts[i];
        if(animated && part){
            const Sh2Vertex *pivot=&v->pivots[part];
            a-=pivot->x;b-=pivot->y;c-=pivot->z;
            wheel_rotate(&a,&b,&c,part,rc,rs,fc,fs,yc,ys);
            a+=pivot->x;b+=pivot->y;c+=pivot->z;
        }
        cache[i]=vehicle_camera_point(a,b,c,origin,lr,lu,lf);
    }
    r_source_prepare(cache,model->nv);
    for(s32 i=0;i<model->nf;i++){
        const VrdVehicleFace *f=&model->f[i];u8 *queued=r_source_indexed_face(f->index,f->n,0,f->header);
        if(!queued)continue;
        s32 shade=0;
        if(f->header&32){
            s32 a=f->normal[0],b=f->normal[1],c=f->normal[2];
            if(animated && v->face_parts[i])wheel_rotate(&a,&b,&c,v->face_parts[i],rc,rs,fc,fs,yc,ys);
            shade=-(a*lr.y+b*lu.y+c*lf.y)>>26;
            if(shade<-4)shade=-4;if(shade>3)shade=3;
        }
        *queued=stunt_colors[f->color+shade];
    }
}
#endif
