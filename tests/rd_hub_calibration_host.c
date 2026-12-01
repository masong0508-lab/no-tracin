/* Actual physics rest pose and source-model wheel center/contact scale. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "softbody.c"
/* The source mesh cache is enabled only in the full renderer build. The
 * hub fixture uses the actual camera transform, and captures the exact
 * emitted vertices/outcodes without bringing in unrelated Deluxe assets. */
Vec3 r_source_cache[R_SOURCE_MAX_VERTICES];
SourceProjected r_source_projected[R_SOURCE_MAX_VERTICES];
void r_source_begin_prepared(const Vec3 *v){assert(v==r_source_cache);}
u8 *r_source_indexed_face(const u16 *ids,s32 n,u8 color,u32 header){
    (void)ids;(void)n;(void)color;(void)header;return 0;
}
const TrackDef *g_track;
extern u32 rd_reset_serial;
const TrackDef g_tracks[TRACK_COUNT]={0};
const Loop the_loop={0};
s32 world_height(s32 x,s32 z){(void)x;(void)z;return 0;}
s32 world_surface(s32 x,s32 z){(void)x;(void)z;return SURF_ROAD;}
s32 world_in_water(s32 x,s32 z){(void)x;(void)z;return 0;}
s32 world_collide(s32 x,s32 z,s32 r,s32 *nx,s32 *nz){(void)x;(void)z;(void)r;*nx=*nz=0;return 0;}
s32 world_ground_plane(s32 x,s32 z,s32 r,s32 *h,s32 *gx,s32 *gz){(void)x;(void)z;(void)r;*h=*gx=*gz=0;return 1;}
s32 track_find(s32 x,s32 z,TrackHit *hit){(void)x;(void)z;*hit=(TrackHit){0};return 1;}
s32 track_find_road(s32 x,s32 z,TrackHit *hit){return track_find(x,z,hit);}
s32 track_height_near(s32 seg,s32 x,s32 z){(void)seg;(void)x;(void)z;return 0;}
void track_gradient(s32 x,s32 z,s32 *gx,s32 *gz){(void)x;(void)z;*gx=*gz=0;}
void loop_point(s32 t,s32 *x,s32 *y,s32 *z){(void)t;*x=*y=*z=0;}
void sound_play(s32 s){(void)s;}
void game_message(const char *a,const char *b,s32 p,s32 t){(void)a;(void)b;(void)p;(void)t;}
void race_on_respawn(Car *c){(void)c;}
typedef struct {u16 ix[4];u8 n,material,cull,rim;} RdPlayerFace;
typedef struct {const RdSkinVertex *v;const RdPlayerFace *f;u16 nv,nf;s16 pivot[4][3];} RdPlayerModel;
#include "racedrivin_player_skin.h"
static const s32 source_hubs[3][4][3]={
 {{-2048,704,2176},{2048,704,2176},{-2048,704,-3072},{2048,704,-3072}},
 {{-2176,768,2560},{2176,768,2560},{-2176,768,-2944},{2176,768,-2944}},
 {{-2048,704,2176},{2048,704,2176},{-2048,704,-3072},{2048,704,-3072}}};
/* A half-unit moment arm on the native-scale chassis must not round to
 * one unit on the right and zero on the left. Test the real impulse path. */
static void check_fractional_leverage(void){
 Car c={0};rd_current_slot=0;rd_vehicle_kind=0;sb_reset(&c);
 for(int k=0;k<3;k++){
  cen[k]=0;ax_r[k]=k==0?16384:0;ax_u[k]=k==1?16384:0;ax_f[k]=k==2?16384:0;
  inv_i[k]=512;accv[k]=accw[k]=0;
 }
 const s32 force[3]={0,0,4096},right[3]={128,0,0},left[3]={-128,0,0};
 impulse(force,right);s32 positive=accw[1];
 for(int k=0;k<3;k++)accv[k]=accw[k]=0;
 impulse(force,left);s32 negative=accw[1];
 printf("fractional torque right=%d left=%d expected=-256/+256\n",positive,negative);fflush(stdout);
 assert(positive==-256 && negative==256);
 // The inverse effective mass must likewise retain a half-unit arm.
 inv_i[1]=4096;
 const s32 normal[3]={0,0,16384};
 assert(inv_mass(right,normal)==INV_M+4);
 assert(inv_mass(left,normal)==INV_M+4);
 for(int k=0;k<3;k++)accv[k]=accw[k]=0;
 accw[1]=1<<20;
 nd[0].x=128;nd[0].y=nd[0].z=0;
 nd[1].x=-128;nd[1].y=nd[1].z=0;
 apply_rigid();
 assert(nd[0].z==-128 && nd[1].z==128);
 puts("PASS fractional native torque, inverse effective mass and point velocity");
}
/* Pure heave must not wind up an anti-roll bar. Exercise the actual
 * contact/slider/spring code at the native scale with both axles compressed. */
static void check_synchronous_antiroll(void){
 Car c={0};c.x=c.z=8192*256;c.y=4000*256;rd_current_slot=0;rd_vehicle_kind=0;
 rd_active=0;rd_gravity=14;memset(g_tune,10,sizeof(g_tune));tune_apply();
 s32 sum[2],roll[2];
 for(int t=0;t<2;t++){
  sb_reset(&c);tn.roll=t?128:0;
  for(int w=0;w<4;w++){nd[HUB0+w].y+=256;nd[HUB0+w].py+=256;}
  suspension();sum[t]=accv[1];roll[t]=accw[2];
 }
 printf("symmetric heave: bar disabled force=%d roll=%d; enabled force=%d roll=%d\n",sum[0],roll[0],sum[1],roll[1]);fflush(stdout);
 assert(sum[0]==sum[1] && roll[0]==roll[1]);
 puts("PASS simultaneous axle compression has no anti-roll force or torque");
}
/* A selected zero-gravity lab setting must stay zero on native maps.
 * The previous minimum of one Q8 per step introduced unwanted fall. */
static void check_zero_gravity(void){
 Car c={0};rd_current_slot=0;rd_vehicle_kind=0;rd_practice=0;
 c.x=c.z=8192*256;c.y=4000*256;
 car_g=0;memset(g_tune,10,sizeof(g_tune));tune_apply();
 sb_reset(&c);sb_step(&c,0);
 printf("zero-gravity setting native acceleration=%d expected=0\n",rd_gravity);fflush(stdout);
 assert(rd_gravity==0);
 car_g=35;tune_apply();
}
/* Native triangle queries are authoritative, including the explicit decision
 * to reject an already-below-floor point. The legacy zero-plane test must
 * not create a tyre contact when that query rejects the entire chassis. */
static void check_no_phantom_zero_plane(void){
 Car c={0};rd_current_slot=0;rd_vehicle_kind=0;rd_practice=1;
 rd_active=0;rd_gravity=14;memset(g_tune,10,sizeof(g_tune));tune_apply();
 c.x=c.z=8192*256;c.y=-5*256;sb_reset(&c);
 for(int w=0;w<4;w++){
  Node *h=nd+HUB0+w;s32 n[3],pen,side;
  assert(h->y<0 && h->y>-(WHEEL_R+5)*256);
  assert(!rd_world_contact(0,&h->x,&h->px,wheel_radius_q8(w),n,&pen,&side));
 }
 int count=suspension();
 printf("native unsupported below plane: contacts=%d loads=%d,%d,%d,%d\n",count,hub_load[0],hub_load[1],hub_load[2],hub_load[3]);fflush(stdout);
 assert(count==0);
 for(int w=0;w<4;w++)assert(hub_load[w]==0);
 puts("PASS native unsupported road contact has no phantom y=0 floor");
}
/* The broad-phase keeps a 1-unit speculative halo around the source
 * road. A wheel already moving away inside that halo must not get a load
 * or drive impulse simply because the source query can still see the floor. */
static void check_separating_contact(void){
 Car c={0};rd_current_slot=0;rd_vehicle_kind=0;rd_practice=1;
 rd_active=0;rd_gravity=14;sb_reset(&c);
 s32 r=wheel_radius_q8(0),floor=rd_ground_height(0,100,100);
 Node h={100*256,floor+r+128,100*256,100*256,floor+r+64,100*256};
 s32 n[3],pen,side,touch;
 assert(rd_world_contact(0,&h.x,&h.px,r,n,&pen,&side));
 assert(pen==0 && side && n[1]==16384);
 rd_node(&h,r,0,n,&touch);
 printf("separating speculative wheel: contact=%d expected=0\n",touch);fflush(stdout);
 assert(!touch);
 h.y=floor+r-32;h.py=floor+r+64;
 rd_node(&h,r,0,n,&touch);
 assert(touch && h.y==floor+r);
 puts("PASS separating halo does not grant traction, real contact retained");
}
/* Equal/opposite low velocities must lose equal magnitudes to drag. The
 * native frame is small enough that a one-Q8 bias per tick is visible. */
static void check_mirrored_drag(void){
 Car c={0};rd_current_slot=0;rd_vehicle_kind=0;rd_active=0;rd_gravity=0;sb_reset(&c);
 memset(g_tune,10,sizeof(g_tune));car_g=35;tune_apply();
 for(int n=1;n<=6000;n++){
  nd[0]=(Node){0,0,0,-n,0,0};nd[1]=(Node){0,0,0,n,0,0};
  integrate();
  if(nd[0].x!=-nd[1].x){printf("mirrored drag speed=%d outputs=%d,%d\n",n,nd[0].x,nd[1].x);fflush(stdout);}
  assert(nd[0].x==-nd[1].x && nd[0].x>=0 && nd[0].x<=n);
 }
 puts("PASS 6000 mirrored native integrator drag magnitudes");
}
/* Native tyre commands must not accelerate forward when the brake is held.
 * Compare real contact impulses from the same supported pose, not menu text. */
static void tyre_input_impulse(int motion,u16 keys,s32 gravity,s32 out[3]){
 Car c={0};rd_current_slot=0;rd_vehicle_kind=0;rd_active=0;rd_practice=1;
 rd_gravity=14;car_g=gravity;car_grip=38;car_power=28000;
 memset(g_tune,10,sizeof(g_tune));tune_apply();car_motion_profile=motion;
 sb_reset(&c);rd_classic_reset(&rd_classic_state,0);
 for(int w=0;w<4;w++){
  hub_load[w]=100;rd_hub_normal[w][0]=rd_hub_normal[w][2]=0;rd_hub_normal[w][1]=16384;
 }
 s32 mv[3]={0,0,0};tyres(&c,keys,0,mv);
 for(int k=0;k<3;k++)out[k]=accv[k];
}
static void check_native_brake_priority(void){
 for(int motion=0;motion<2;motion++){
  s32 brake[3],both[3],gas[3];
  tyre_input_impulse(motion,KEY_B,35,brake);
  tyre_input_impulse(motion,KEY_A|KEY_B,35,both);
  tyre_input_impulse(motion,KEY_A,35,gas);
  printf("motion %d contact command forward impulse: brake=%d both=%d gas=%d\n",motion,brake[2],both[2],gas[2]);fflush(stdout);
  assert(gas[2]>0 && brake[2]<0);
  assert(!memcmp(brake,both,sizeof(brake)));
 }
 puts("PASS native original/Newton brake priority matches brake-only contact impulse");
}
static void check_native_grip_coefficient(void){
 for(int motion=0;motion<2;motion++){
  s32 normal[3],zero[3],moon[3],jupiter[3];
  tyre_input_impulse(motion,KEY_A,35,normal);
  tyre_input_impulse(motion,KEY_A,0,zero);
  tyre_input_impulse(motion,KEY_A,13,moon);
  tyre_input_impulse(motion,KEY_A,54,jupiter);
  printf("motion %d equal normal load: earth=%d zero=%d moon=%d jupiter=%d\n",motion,normal[2],zero[2],moon[2],jupiter[2]);fflush(stdout);
  assert(!memcmp(normal,zero,sizeof(normal)) && !memcmp(normal,moon,sizeof(normal)) && !memcmp(normal,jupiter,sizeof(normal)));
 }
 puts("PASS native tyre coefficient independent of gravity at equal physical wheel load");
}
/* The native physical chassis already integrates world gravity. The
 * donor's kinematic grade term must not exert a slope-dependent
 * resistance when the selected gravity is zero. Set the same
 * speed/demand and rotate the road and body together, then compare the
 * actual tyre impulse projected into the car's longitudinal axis. */
static s32 classic_grade_impulse(s32 slope){
 Car c={0};rd_current_slot=0;rd_vehicle_kind=0;rd_active=0;rd_practice=1;
 car_g=0;rd_gravity=0;car_grip=38;car_power=28000;
 memset(g_tune,10,sizeof(g_tune));tune_apply();car_motion_profile=CAR_MOTION_RD_CLASSIC;
 sb_reset(&c);
 // Vertical and horizontal unit orientations are exact Q14 bases.
 for(int k=0;k<3;k++){
  ax_r[k]=k==0?16384:0;ax_f[k]=k==(slope?1:2)?16384:0;
  ax_u[k]=k==(slope?2:1)?(slope?-16384:16384):0;
  accv[k]=accw[k]=0;
 }
 for(int w=0;w<4;w++){
  Node *h=&nd[HUB0+w];h->x=cen[0];h->y=cen[1];h->z=cen[2];
  h->px=h->x;h->py=h->y;h->pz=h->z;
  hub_load[w]=10000;for(int k=0;k<3;k++)rd_hub_normal[w][k]=ax_u[k];
 }
 // Low power demand near actual speed: avoid saturating the +/-40 cap.
 rd_classic_reset(&rd_classic_state,2000);
 rd_classic_state.rpm=3000;rd_classic_state.demand=2000;
 s32 mv[3]={0,slope?2000:0,slope?0:2000};
 tyres(&c,0,2000,mv);
 return dot14(accv,ax_f);
}
static void check_native_classic_grade(void){
 s32 level=classic_grade_impulse(0),uphill=classic_grade_impulse(1);
 printf("native classic zero-gravity longitudinal impulse level=%d uphill=%d\n",level,uphill);fflush(stdout);
 assert(level==uphill);
 puts("PASS native classic zero-gravity command is independent of grade");
}
/* The coarse bounding box includes empty elevated space well away from
 * the original approach. It must not grant loop thrust there. */
static void check_local_loop_corridor(void){
 Car c={0};
 rd_active=0;c.x=10000*256;c.y=350*256;c.z=1400*256;
 assert(!rd_loop_zone(&c) && "Speed & Stunt aid outside source road corridor");
 c.x=9099*256;c.y=46*256;c.z=1548*256;assert(rd_loop_zone(&c));
 c.x=8232*256;c.y=359*256;c.z=1917*256;assert(rd_loop_zone(&c));
 rd_active=1;c.x=900*256;c.y=325*256;c.z=3400*256;
 assert(!rd_loop_zone(&c) && "Super Stunt aid outside source road corridor");
 c.x=1793*256;c.y=0;c.z=3642*256;assert(rd_loop_zone(&c));
 c.x=2659*256;c.y=331*256;c.z=3592*256;assert(rd_loop_zone(&c));
 rd_active=2;assert(!rd_loop_zone(&c));
 puts("PASS loop power aid limited to native road-section corridor");
}

/* Keep the previous complete projection arithmetic as the comparison oracle.
 * Actual skin vertices, hub pivots, wheel spin, damaged/detached wheels,
 * varied view and chassis orientations all use the production path. */
static void reference_rd_project(const Car *c,const RdSkinVertex *v,s32 count,const s16 pivot[4][3])
{
    Vec3 nodes[NN],R,U,F;
    for(s32 i=0;i<NN;i++){
#ifdef WITH_RD_SCALE_PRECISION
        r_xform_q4((nd[i].x+8)>>4,(nd[i].y+8)>>4,(nd[i].z+8)>>4,nodes+i);
#else
        r_xform(nd[i].x>>8,nd[i].y>>8,nd[i].z>>8,nodes+i);
#endif
    }
    r_xform_dir(ax_r[0],ax_r[1],ax_r[2],&R);
    r_xform_dir(ax_u[0],ax_u[1],ax_u[2],&U);
    r_xform_dir(ax_f[0],ax_f[1],ax_f[2],&F);
    s32 co[4],si[4],sc[4],ss[4];
    for(s32 k=0;k<4;k++){
        s32 spin=hub_spin[k]>>2,steer=hub_on[k]?toe[k]+(k<2?c->steer:0):0;
        co[k]=icos(spin);si[k]=isin(spin);sc[k]=icos(steer);ss[k]=isin(steer);
    }
    r_source_begin_prepared(r_source_cache);
    for(s32 i=0;i<count;i++){
        const RdSkinVertex *p=v+i;const Vec3 *a=nodes+p->a,*b=nodes+p->b;
        s32 x=p->offset[0],y=p->offset[1],z=p->offset[2],w=p->wheel;
        s32 px=w>=0?pivot[w][0]:0,py=w>=0?pivot[w][1]:0,pz=w>=0?pivot[w][2]:0;
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
        if(rd_rig_kind>=0){
            if(w>=0){x-=rd_hub_delta[w][0];y-=rd_hub_delta[w][1];z-=rd_hub_delta[w][2];px=py=pz=0;}
            x=rig_scale(x);y=rig_scale(y);z=rig_scale(z);
        }
#endif
        // Original tyre arch faces share body vertices. Rotate only the
        // isolated rim detail while attached; a torn-off tyre follows its hub.
        if(w>=0 && (p->rim || !hub_on[w])){
            x-=px;y-=py;z-=pz;
            s32 t=(y*co[w]-z*si[w])>>14;z=(y*si[w]+z*co[w])>>14;y=t;
            t=(x*sc[w]+z*ss[w])>>14;z=(z*sc[w]-x*ss[w])>>14;x=t;
            x+=px;y+=py;z+=pz;
        }
        Vec3 q;
        const s32 *ar=&a->x,*br=&b->x,*rr=&R.x,*ur=&U.x,*fr=&F.x;
        for(s32 k=0;k<3;k++){
#ifdef WITH_RD_SCALE_PRECISION
            (&q.x)[k]=(br[k]*256+(ar[k]-br[k])*p->weight+((rr[k]*x+ur[k]*y+fr[k]*z)>>10)+2048)>>12;
#else
            (&q.x)[k]=(br[k]*256+(ar[k]-br[k])*p->weight+((rr[k]*x+ur[k]*y+fr[k]*z)>>14)+128)>>8;
#endif
        }
        r_source_cache[i]=q;
        r_source_projected[i].info=r_source_outcode(q.x,q.y,q.z);
    }
}
extern s32 cam_x,cam_y,cam_z,cy_cos,cy_sin,cp_cos,cp_sin;
static void check_skin_projection(void){
    Car c={0}; c.x=c.z=8192*256; rd_current_slot=0;
    unsigned count=0;
    for(int kind=0;kind<3;kind++){
        rd_vehicle_kind=kind;
        const RdPlayerModel *p=rd_player_models+kind;
        for(int pose=0;pose<64;pose++){
            c.heading=(pose*499)&65535; c.steer=pose-32;
            c.pitch=c.roll=0; sb_reset(&c);
            cam_x=8192+(pose%8-4)*27;cam_y=pose%7*8-8;cam_z=8192-35-(pose%5)*23;
            cy_cos=icos(pose*17);cy_sin=isin(pose*17);
            cp_cos=icos((pose%17-8)*11);cp_sin=isin((pose%17-8)*11);
            r_far=1800;
            for(int w=0;w<4;w++){
                hub_spin[w]=pose*31+w*255;toe[w]=(pose+w)%15-7;
                hub_on[w]=(pose&(1<<w))==0;
                nd[HUB0+w].x+=(pose%5-2)*29;
                nd[HUB0+w].y+=(pose%7-3)*37;
                nd[HUB0+w].z+=(pose%9-4)*43;
            }
            for(int i=0;i<NF;i++)nd[i].x+=(i%3-1)*pose;
            Vec3 expected[R_SOURCE_MAX_VERTICES];u32 info[R_SOURCE_MAX_VERTICES];
            reference_rd_project(&c,p->v,p->nv,p->pivot);
            memcpy(expected,r_source_cache,p->nv*sizeof(Vec3));
            for(int i=0;i<p->nv;i++)info[i]=r_source_projected[i].info;
            // The fixture has a separate copy of the original mesh. Its
            // pointer must use the fallback. The live draw selects the
            // production mesh and its verified ROM-resident offset table.
            assert(!rd_native_skin_offsets_for(p->v,p->nv,kind,rd_hub_delta));
            rd_player_draw(&c,0);
            assert(!memcmp(expected,r_source_cache,p->nv*sizeof(Vec3)));
            for(int i=0;i<p->nv;i++)assert(info[i]==r_source_projected[i].info);
            count+=p->nv;
        }
    }
    printf("PASS %u native skin vertex projections and outcodes identical to original arithmetic\n",count);
}

int main(void){
 r_init();check_skin_projection();
 check_local_loop_corridor();
 r_init();check_native_classic_grade();check_native_brake_priority();check_native_grip_coefficient();car_g=35;car_grip=38;car_power=28000;check_fractional_leverage();check_synchronous_antiroll();check_zero_gravity();check_no_phantom_zero_plane();check_separating_contact();check_mirrored_drag();Car c={0};c.x=c.z=8192*256;
 for(int kind=0;kind<4;kind++){
  rd_current_slot=0;rd_vehicle_kind=kind;sb_reset(&c);
  if(kind<3){
   const RdPlayerModel *p=rd_player_models+kind;
   for(int i=0;i<p->nv;i++){
    const RdSkinVertex *v=p->v+i;
    for(int k=0;k<3;k++){
     s32 off=v->offset[k];if(v->wheel>=0)off-=p->pivot[v->wheel][k];
     s32 b=rest_q8(v->b,k),a=rest_q8(v->a,k);
     s32 bound=b+((a-b)*v->weight+128)/256+rig_scale(off);
     // Source model vertex coordinates are exact multiples of 128 Q8
     // after the original 5/4 -> 1/2 conversion. Blending rounding <= 2.
     s32 expected=v->p[k]*2/5;
     assert(expected%128==0);
     assert(iabs(bound-expected)<=2);
    }
   }
   assert(rig_scale(DROOP)==512 && rig_scale(BUMP)==410);
   assert(rd_wheel_phase_coeff(0)==(kind==1?3478:3793));
   for(int j=0;j<nbeams;j++){
     s32 dx=rest_q8(bm[j].a,0)-rest_q8(bm[j].b,0);
     s32 dy=rest_q8(bm[j].a,1)-rest_q8(bm[j].b,1);
     s32 dz=rest_q8(bm[j].a,2)-rest_q8(bm[j].b,2);
     s32 expected=isqrt((u32)((dx*dx+dy*dy+dz*dz)>>4));
     assert(iabs(expected-bm[j].r0)<=2);
   }
  }
  for(int w=0;w<4;w++)for(int k=0;k<3;k++){
   s32 want=kind<3?source_hubs[kind][w][k]:rest[18+w][k]*256;
   s32 got=(&nd[18+w].x)[k]-(&c.x)[k];
   if(got!=want){fprintf(stderr,"kind %d wheel %d axis %d physical=%d expected=%d\n",kind,w,k,got,want);return 1;}
   assert(hub_loc[w][k]+cl_rest[k]==want);
   assert(wheel_radius_q8(w)==(kind==1?768:kind<3?704:1792));
  }
 }
 rd_current_slot=0;rd_vehicle_kind=1;sb_reset(&c);rd_current_slot=-1;assert(!sb_valid(&c));sb_reset(&c);
 for(int w=0;w<4;w++)for(int k=0;k<3;k++)assert((&nd[18+w].x)[k]-(&c.x)[k]==rest[18+w][k]*256);
 puts("PASS model-specific wheel centers, radii and custom chassis isolation");
 puts("PASS all 515 skin vertices and calibrated beam lengths at source half-scale");
 memset(g_tune,10,sizeof(g_tune));tune_apply();rd_scene_enabled=1;
 for(int slot=0;slot<3;slot++)for(int kind=0;kind<3;kind++)for(int motion=0;motion<3;motion++){
  rd_current_slot=slot;rd_vehicle_kind=kind;rd_practice=0;rd_traffic_begin(slot,0);
  car_motion_profile=motion;int x,y,z,h;rd_spawn(slot,&x,&y,&z,&h);
  car_reset(&c,x,z,h);c.y=c.safe_y=y;u32 serial=rd_reset_serial;
  int ground=0,maxdamage=0;for(int step=0;step<180;step++){
   // Settle from the authenticated spawn, then a short controlled launch.
   sb_step(&c,step>=120?KEY_A:0);
   if(step>=60&&step<120&&c.mode==CAR_GROUND)ground++;
   if(sb_damage()>maxdamage)maxdamage=sb_damage();
   assert(rd_reset_serial==serial);assert(!sb_wheels_off());
  }
  printf("slot %d kind %d motion %d: grounded %d/60, damage %d, displacement %d,%d, height %d\n",slot,kind,motion,ground,maxdamage,(c.x>>8)-x,(c.z>>8)-z,(c.y-y)>>8);fflush(stdout);
  assert(ground>=40&&maxdamage<10);
 }
 return 0;
}
