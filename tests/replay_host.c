/* Host coverage of rolling clip storage and non-destructive playback cursor. */
#include "replay.h"
#include "hud.h"
#include <assert.h>
#include <stdio.h>
#include <limits.h>
#ifdef WITH_RD_MODELS
s32 rd_current_slot=-1;
u8 rd_replay_signal(void){return 49;}
void rd_replay_capture(const Car *c,RdReplayActor *a){(void)c;a[0]=(RdReplayActor){.x=5,.model=1,.id=3};}
#endif
static unsigned char scratch[28800];
void *game_replay_storage(u32 *n){*n=sizeof scratch;return scratch;}
s32 hud_text(s32 x,s32 y,const char*s,s32 b,s32 p){(void)y;(void)s;(void)b;(void)p;return x;}
void hud_text_centered(s32 y,const char*s,s32 b,s32 p){(void)y;(void)s;(void)b;(void)p;}
void hud_text_right(s32 x,s32 y,const char*s,s32 b,s32 p){(void)x;(void)y;(void)s;(void)b;(void)p;}
void hud_bar(s32 x,s32 y,s32 n,s32 l,s32 p){(void)x;(void)y;(void)n;(void)l;(void)p;}
int main(void){
 replay_begin(0);u32 x=0;replay_push(&x);assert(!replay_count());
 replay_begin(sizeof(ReplayPose));const int cap=sizeof scratch/sizeof(ReplayPose);Car live={0},restored;ReplayPose snap;
 for(int i=0;i<cap*3+17;i++){live.x=i*256;live.y=-12345;live.z=-i*32;live.heading=65432;live.vx=-123;live.vy=456;live.vz=789;live.pitch=-17*256;live.roll=43*256;live.bob=100;live.steer=-12;live.rpm=6754;live.gear=3;live.mode=CAR_AIR;replay_record_car(&live,KEY_A|KEY_LEFT);}
 assert(replay_count()==cap);assert(!replay_read(-1,&snap)&&!replay_read(cap,&snap));
 for(int i=0;i<cap;i++){assert(replay_read(i,&snap));assert(snap.x==(cap*2+17+i)*256);assert(snap.keys==(KEY_A|KEY_LEFT));}
 replay_restore_car(&snap,&restored);assert(live.x==restored.x&&live.y==restored.y&&live.z==restored.z&&live.pitch==restored.pitch&&live.roll==restored.roll&&live.vx==restored.vx&&live.heading==restored.heading&&live.rpm==restored.rpm&&live.mode==restored.mode);
 ReplayCursor c;u32 t=0xffff0000u;replay_cursor_init(&c,0,1,t,0);assert(replay_cursor_step(&c,t+561792,0)&&c.pos==1);t+=561792;
 assert(replay_cursor_step(&c,t,KEY_A)&&c.paused);assert(replay_cursor_step(&c,t+10000000,0)&&c.pos==1);t+=10000000;
 assert(replay_cursor_step(&c,t,KEY_RIGHT)&&c.pos==31);assert(replay_cursor_step(&c,t,0));assert(replay_cursor_step(&c,t,KEY_L)&&c.pos==0);assert(replay_cursor_step(&c,t,0));assert(replay_cursor_step(&c,t,KEY_R)&&c.pos==cap-1);
 assert(replay_cursor_step(&c,t,0));assert(replay_cursor_step(&c,t,KEY_SELECT)&&c.view==2);assert(replay_cursor_step(&c,t,0));assert(replay_cursor_step(&c,t,KEY_UP)&&c.speed==2);assert(!replay_cursor_step(&c,t,KEY_B));
 replay_begin(80);unsigned char frame[80]={0},out[80];for(int i=0;i<1000;i++){frame[0]=i&255;frame[79]=(i>>8)&255;replay_push(frame);}assert(replay_count()==360);for(int i=0;i<360;i++){assert(replay_read(i,out));assert((out[0]|(out[79]<<8))==640+i);}
 assert(replay_mix(INT_MIN,INT_MAX,128)==-1);assert(replay_mix(INT_MAX,INT_MIN,128)==0);
 assert(replay_angle(65024,512,128,65536)==0);
 ReplayRoadFrame a={0},b={0};a.p.x=1000;a.p.pitch=500;a.p.heading=65024;b.p=a.p;b.p.x=2024;b.p.pitch=-500;b.p.heading=512;
 replay_interpolate(&a,&b,128);assert(a.p.x==1512&&a.p.heading==0&&a.p.pitch==-512);
 b.p.x=200000;replay_interpolate(&a,&b,128);assert(a.p.x==1512);
 replay_begin(sizeof(ReplayPose));replay_push(&snap);replay_push(&snap);t=0xffff0000u;replay_cursor_init(&c,0,0,t,0);c.hold_end=1;
 assert(replay_cursor_step(&c,t+280896,0)&&c.frac==128&&c.pos==0);
 assert(replay_cursor_step(&c,t+280896,KEY_A)&&c.paused&&c.frac==128);
 assert(replay_cursor_step(&c,t+6000000,0)&&c.pos==0&&c.frac==128);
 assert(replay_cursor_step(&c,t+6000000,KEY_L|KEY_RIGHT)&&c.pos==1&&c.frac==0);
 assert(replay_cursor_step(&c,t+6000000,0));assert(replay_cursor_step(&c,t+6000000,KEY_A)&&!c.paused);
 assert(replay_cursor_step(&c,t+7000000,0)&&c.paused&&c.pos==1&&c.frac==0);
#ifdef WITH_RD_MODELS
 a=(ReplayRoadFrame){0};b=a;a.actors[0]=(RdReplayActor){.x=100,.yaw=1000,.model=1,.id=5};a.actors[1]=(RdReplayActor){.x=300,.model=1,.id=7};b.actors[1]=(RdReplayActor){.x=120,.yaw=24,.model=1,.id=5};b.actors[0]=(RdReplayActor){.x=330,.model=1,.id=7};
 replay_interpolate(&a,&b,128);assert(a.actors[0].x==110&&a.actors[0].yaw==0&&a.actors[1].x==315);
 rd_current_slot=0;replay_begin(replay_car_stride());replay_record_car(&live,KEY_A);assert(replay_read(0,&a)&&a.p.signal==49&&a.actors[0].id==3);
#endif
 /* Session recording retains both endpoints after multiple decimations. */
 replay_begin_session(sizeof(ReplayPose));
 for(int i=0;i<18000;i++){live.x=i*256;replay_record_car(&live,KEY_A);}
 assert(replay_count()<=cap && replay_count()>2 && replay_time(replay_count()-1)==17999);
 assert(replay_read(0,&snap)&&snap.x==0);assert(replay_read(replay_count()-1,&snap)&&snap.x==17999*256);
 for(int i=1;i<replay_count();i++){assert(replay_time(i)>replay_time(i-1));assert(replay_read(i,&snap)&&snap.x==(s32)replay_time(i)*256);}
 replay_cursor_init(&c,0,1,0,0);assert(replay_cursor_step(&c,561792*30,0));
 assert(replay_time(c.pos)<=30 && replay_time(c.pos+1)>30);
 assert(replay_cursor_step(&c,561792*30,KEY_A));s32 old=c.pos;
 assert(replay_cursor_step(&c,561792*30,KEY_R|KEY_RIGHT)&&c.pos==old&&c.azimuth!=0);
 assert(replay_cursor_step(&c,561792*30,0)&&c.pos==old);
 assert(replay_cursor_step(&c,561792*30,KEY_L|KEY_UP)&&c.zoom!=128);
 assert(replay_cursor_step(&c,561792*30,0)&&c.pos==old);
 #ifdef WITH_RD_MODELS
 const int roadcap=sizeof scratch/sizeof(ReplayRoadFrame);
 replay_begin_session(sizeof(ReplayRoadFrame));
 for(int i=0;i<18000;i++){live.x=i*256;replay_record_car(&live,KEY_A);}
 assert(replay_count()<=roadcap&&replay_count()>2&&replay_time(replay_count()-1)==17999);
 assert(replay_read(0,&a)&&a.p.x==0&&a.actors[0].id==3);
 assert(replay_read(replay_count()-1,&a)&&a.p.x==17999*256&&a.actors[0].id==3);
 for(int i=1;i<replay_count();i++){assert(replay_time(i)>replay_time(i-1));assert(replay_read(i,&a)&&a.p.x==(s32)replay_time(i)*256);}
 printf("PASS RD whole session: %d/%d snapshots, last time %u, interval %u\n",replay_count(),roadcap,replay_time(replay_count()-1),replay_time(1));
#endif
 printf("PASS session recording: %d snapshots preserve start and latest over 600 seconds\n",replay_count());
 printf("PASS new interpolation, actor identities, historical signal, frame-step, held ending and pause timing\n");
 printf("PASS replay rolling wrap: %d player frames, 360 flight frames; Q8 pose restoration, timer wrap, pause, seek, speed, cameras and exit\n",cap);return 0;
}
