/* Host-only full-loop controller probe: no position writes after spawn. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "softbody.c"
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

#include "rd_loop_probe_points.h"
static double norm(const double a[3]) {return sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);}
static double project(const double p[3],const double a[3],const double b[3],double *frac){
 double v[3],d[3],q[3],num=0,den=0;
 for(int k=0;k<3;k++){v[k]=b[k]-a[k];d[k]=p[k]-a[k];num+=d[k]*v[k];den+=v[k]*v[k];}
 *frac=fmax(0,fmin(1,num/den));for(int k=0;k<3;k++)q[k]=d[k]-v[k]*(*frac);return norm(q);
}
static void run(int slot,int kind,int motion,int engine,int boost){
 int back=getenv("RUNUP")?atoi(getenv("RUNUP")):0; assert(back>=0&&back<=24);
 const double (*pts)[3]=(slot?route1:route0)+24-back;const int last=(slot?26:16)+back,apex=(slot?15:10)+back;int count=last+5;
 double d[64]={0};for(int i=0;i<count;i++){double v[3];for(int k=0;k<3;k++)v[k]=pts[i+1][k]-pts[i][k];d[i+1]=d[i]+norm(v);}
 Car c={0};rd_current_slot=slot;rd_vehicle_kind=kind;rd_practice=1;rd_loop_aid=getenv("LOOP_AID")!=NULL;car_physics_profile=getenv("HANDLING")?atoi(getenv("HANDLING")):0;rd_traffic_begin(slot,0);rd_scene_enabled=1;g_track=&g_tracks[0];
 car_g=35;car_grip=getenv("GRIP")?atoi(getenv("GRIP")):38;car_power=engine==2?64000:engine==1?40000:28000;car_motion_profile=motion;memset(g_tune,10,sizeof(g_tune));
 // Optional lab settings are only for explicitly labeled unboosted search.
 // The stock and timed-boost witnesses run with all sliders at 100%.
 if(getenv("LAB_POWER"))g_tune[TN_POWER]=atoi(getenv("LAB_POWER"));
 if(getenv("LAB_TOP"))g_tune[TN_TOPSPEED]=atoi(getenv("LAB_TOP"));
 if(getenv("LAB_GRIP"))g_tune[TN_GRIP]=atoi(getenv("LAB_GRIP"));
 if(getenv("LAB_DRAG"))g_tune[TN_DRAG]=atoi(getenv("LAB_DRAG"));
 tune_apply();
 int x,y,z,h;rd_spawn(slot,&x,&y,&z,&h);
 /* Optional source-road run-up experiment: chosen spawn on original
  * road, not the official start; no changes to position after spawning. */
 if(back){x=(int)round(pts[0][0]);y=(int)round(256*pts[0][1]);z=(int)round(pts[0][2]);h=((int)round(atan2(pts[1][0]-pts[0][0],pts[1][2]-pts[0][2])*65536/(2*3.141592653589793)))&65535;}
 car_reset(&c,x,z,h);c.y=c.safe_y=y;
 for(int i=0;i<120;i++)car_step(&c,0);
 unsigned serial=rd_reset_serial;int seg=0,maxseg=0,top=0,exit=0,seen[64]={0},steps=0,air=0,first_air=-1,wheel_loss=0,crash=0;
 double peak=-1e9,maxerr=0,maxjump=0,maxspeed=0,prev[3]={c.x/256.,c.y/256.,c.z/256.};int nitro=boost?500:0;
 // Optional controller-only parameters; these do not modify the engine,
 // gravity, tyre settings, native surface, or post-spawn car state.
 const double steer_damp=getenv("STEER_DAMP")?atof(getenv("STEER_DAMP")):4;
 const double steer_deadzone=getenv("STEER_DEADZONE")?atof(getenv("STEER_DEADZONE")):3;
 for(int step=0;step<(back?2400:1200);step++){
  double p[3]={c.x/256.,c.y/256.,c.z/256.},vel[3]={c.vx/256.,c.vy/256.,c.vz/256.};
  double best=1e99,bf=0;int bseg=seg;for(int i=seg>0?seg-1:0;i<=seg+3&&i<count;i++){double f,err=project(p,pts[i],pts[i+1],&f);if(err<best){best=err;bf=f;bseg=i;}}
  seg=bseg;seen[seg]=1;if(seg>maxseg)maxseg=seg;double travel=d[seg]+bf*(d[seg+1]-d[seg]),goal=fmin(d[count],travel+(getenv("LOOK")?atof(getenv("LOOK")):slot?100:80));int j=seg;while(j<count-1&&d[j+1]<goal)j++;
  double f=(goal-d[j])/(d[j+1]-d[j]),steer=0;for(int k=0;k<3;k++)steer+=(pts[j][k]+(pts[j+1][k]-pts[j][k])*f-p[k]-steer_damp*vel[k])*ax_r[k]/16384.;
  int supported=0;for(int w=0;w<4;w++)supported+=hub_load[w]>0;
  if(!supported){air++;if(first_air<0)first_air=step;}
  if(p[1]>peak)peak=p[1];if(best>maxerr)maxerr=best;double delta[3];for(int k=0;k<3;k++)delta[k]=p[k]-prev[k],prev[k]=p[k];if(norm(delta)>maxjump)maxjump=norm(delta);if(norm(vel)>maxspeed)maxspeed=norm(vel);
  if(seg>=apex-1&&seg<=apex+1&&p[1]>pts[apex][1]-35&&ax_u[1]<-9830&&supported>=2)top=1;
  if(top&&seg>=last&&p[1]<pts[last][1]+30&&ax_u[1]>9830&&supported>=2){exit=1;steps=step;break;}
  if(sb_wheels_off()){wheel_loss=1;steps=step;break;}
  if(c.mode==CAR_CRASH||c.mode==CAR_LOOP||rd_reset_serial!=serial){crash=1;steps=step;break;}
  if(best>140){steps=step;break;}
  int keys=KEY_A|(steer>steer_deadzone?KEY_RIGHT:steer<-steer_deadzone?KEY_LEFT:0);
  c.boost=nitro>0&&travel>(getenv("BOOST_AT")?atof(getenv("BOOST_AT")):slot?1100:950);if(c.boost){nitro-=6;keys|=KEY_R;}
  if(getenv("TRACE")&&step%20==0)fprintf(stderr,"trace %d %d %.1f %.1f %.1f %.1f %d %d %.1f %d\n",step,seg,p[0],p[1],p[2],norm(vel),supported,ax_u[1],best,c.steer);
  car_step(&c,keys);steps=step+1;
 }
 int complete=1;for(int i=0;i<=last;i++)if(!seen[i])complete=0;
 printf("slot=%d model=%d motion=%d engine=%d boost=%d steps=%d reached=%d/%d apex=%d exit=%d all=%d wheels_off=%d crash_or_reset=%d air=%d first_air=%d peak=%.2f error=%.2f jump=%.2f speed=%.2f damage=%d\n",slot,kind,motion,engine,boost,steps,maxseg,last,top,exit,complete,wheel_loss,crash,air,first_air,peak,maxerr,maxjump,maxspeed,sb_damage());fflush(stdout);
}
int main(int argc,char **argv){r_init();if(argc==6){run(atoi(argv[1]),atoi(argv[2]),atoi(argv[3]),atoi(argv[4]),atoi(argv[5]));return 0;}for(int slot=0;slot<2;slot++)for(int motion=0;motion<3;motion++)for(int engine=0;engine<3;engine++)run(slot,0,motion,engine,0);return 0;}
