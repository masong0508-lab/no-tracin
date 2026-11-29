#include "replay.h"
#ifdef WITH_PRESENTATION
#include "hud.h"
#include "game.h"
void *game_replay_storage(u32 *size);
static s32 cap EWRAM_BSS,head EWRAM_BSS,count EWRAM_BSS,stride EWRAM_BSS;
static u8 *buffer EWRAM_BSS;
/* Session mode uses one reserved latest-frame slot and a progressively
 * thinned uniform history. Preserve time zero even after hours of play. */
static u32 interval EWRAM_BSS,seen EWRAM_BSS;
static s32 prevx EWRAM_BSS,prevy EWRAM_BSS,prevz EWRAM_BSS;
static u8 generation EWRAM_BSS;
static void copy(u8 *d,const u8 *s,u32 n){while(n--)*d++=*s++;}
void replay_begin(u32 size){u32 n;buffer=game_replay_storage(&n);stride=size;cap=size?(s32)(n/size):0;head=count=0;interval=seen=0;generation=0;}
void replay_begin_session(u32 size){replay_begin(size);if(cap>=3)interval=1;}
static s32 has_tail(void){return interval && count && (seen-1)!=(u32)(count-1)*interval;}
void replay_push(const void *frame){
    if(cap<1)return;
    if(!interval){copy(buffer+head*stride,frame,stride);if(++head==cap)head=0;if(count<cap)count++;return;}
    u32 t=seen++;
    if(!(t&(interval-1))){
        if(count==cap-1){
            s32 n=0;for(s32 i=0;i<count;i+=2){if(n!=i)copy(buffer+n*stride,buffer+i*stride,stride);n++;}
            count=n;interval*=2;
        }
        if(!(t&(interval-1))){copy(buffer+count*stride,frame,stride);count++;return;}
    }
    copy(buffer+(cap-1)*stride,frame,stride);
}
s32 replay_count(void){return count+has_tail();}
u32 replay_time(s32 i){if(i<0)return 0;if(interval){if(i>=count)return seen?seen-1:0;return (u32)i*interval;}return (u32)i;}
s32 replay_index_at(u32 t){if(!count)return 0;if(t>=replay_time(replay_count()-1))return replay_count()-1;return interval?(s32)(t/interval):(s32)t;}
s32 replay_read(s32 i,void *frame){if(i<0||i>=replay_count()||cap<=0)return 0;s32 p=interval?(i==count?cap-1:i):head-count+i;if(p<0)p+=cap;copy(frame,buffer+p*stride,stride);return 1;}
static s16 sat(s32 n){return n<-32768?-32768:n>32767?32767:(s16)n;}
u32 replay_car_stride(void){
#ifdef WITH_RD_MODELS
    if(rd_slot()>=0)return sizeof(ReplayRoadFrame);
#endif
    return sizeof(ReplayPose);
}
void replay_record_car(const Car *c,u16 keys){
    ReplayRoadFrame frame={0};ReplayPose p={0};p.x=c->x;p.y=c->y;p.z=c->z;p.vx=sat(c->vx);p.vy=sat(c->vy);p.vz=sat(c->vz);
    p.pitch=sat(c->pitch>>8);p.roll=sat(c->roll>>8);p.steer=sat(c->steer);p.bob=sat(c->bob);p.heading=c->heading;p.rpm=sat(c->rpm);p.keys=keys&1023;
#ifdef WITH_VRD_SH2_SCENE
    p.wheel=c->wheel_phase;
#endif
    p.mode=c->mode;p.gear=c->gear;
    if(replay_count()&&!replay_contiguous(prevx,prevy,prevz,p.x,p.y,p.z))generation++;
    prevx=p.x;prevy=p.y;prevz=p.z;p.reserved=generation;frame.p=p;
#ifdef WITH_RD_MODELS
    if(stride==(s32)sizeof(frame)){rd_replay_capture(c,frame.actors);frame.p.signal=rd_replay_signal();}
#endif
    replay_push(&frame);
}
void replay_restore_car(const ReplayPose *p,Car *c){*c=(Car){0};c->x=p->x;c->y=p->y;c->z=p->z;c->vx=p->vx;c->vy=p->vy;c->vz=p->vz;c->heading=p->heading;c->pitch=p->pitch*256;c->roll=p->roll*256;c->steer=p->steer;c->bob=p->bob;c->mode=p->mode;c->gear=p->gear;c->rpm=p->rpm;
#ifdef WITH_VRD_SH2_SCENE
    c->wheel_phase=p->wheel;
#endif
}
/* Interpolate render snapshots without blending teleports or angle wraps. */
s32 replay_mix(s32 a,s32 b,u32 f){
    if(f>=256)return b;
    u32 d=b>=a?(u32)b-(u32)a:(u32)a-(u32)b;
    u32 step=(d>>8)*f+((d&255)*f>>8);
    return (s32)(b>=a?(u32)a+step:(u32)a-step);
}
s32 replay_angle(s32 a,s32 b,u32 f,u32 period){
    s32 d=(s32)(((u32)b-(u32)a+period/2)&(period-1))-(s32)(period/2);
    return (s32)(((u32)a+(u32)(d*(s32)f/256))&(period-1));
}
s32 replay_contiguous(s32 ax,s32 ay,s32 az,s32 bx,s32 by,s32 bz){
    long long x=(long long)bx-ax,y=(long long)by-ay,z=(long long)bz-az;
    return x>=-64*256 && x<=64*256 && y>=-64*256 && y<=64*256 && z>=-64*256 && z<=64*256;
}
static s32 contiguous_span(s32 ax,s32 ay,s32 az,s32 bx,s32 by,s32 bz,u32 span){
    long long lim=(long long)64*256*span,x=(long long)bx-ax,y=(long long)by-ay,z=(long long)bz-az;
    return x>=-lim&&x<=lim&&y>=-lim&&y<=lim&&z>=-lim&&z<=lim;
}
void replay_interpolate_timed(ReplayRoadFrame *a,const ReplayRoadFrame *b,u32 f,u32 span){
    if(!f || f>=256)return;
    ReplayPose *p=&a->p;const ReplayPose *q=&b->p;
    if(p->reserved!=q->reserved || !contiguous_span(p->x,p->y,p->z,q->x,q->y,q->z,span))return;
#define MIX(field) p->field=replay_mix(p->field,q->field,f)
    MIX(x);MIX(y);MIX(z);MIX(vx);MIX(vy);MIX(vz);MIX(steer);MIX(bob);MIX(rpm);
#undef MIX
    p->heading=(u16)replay_angle(p->heading,q->heading,f,65536);
    p->pitch=(s16)replay_angle(p->pitch,q->pitch,f,1024);p->roll=(s16)replay_angle(p->roll,q->roll,f,1024);
    if(p->pitch>=512)p->pitch-=1024;if(p->roll>=512)p->roll-=1024;
    /* Wheel phase is a discrete rendering snapshot because formats vary by car. */
#ifdef WITH_RD_MODELS
    for(s32 i=0;i<RD_REPLAY_ACTORS;i++){
        RdReplayActor *v=a->actors+i;if(!v->id||!v->model)continue;
        for(s32 j=0;j<RD_REPLAY_ACTORS;j++){
            const RdReplayActor *w=b->actors+j;if(v->id!=w->id||v->model!=w->model)continue;
            if(!contiguous_span(v->x*128,v->y*128,v->z*128,w->x*128,w->y*128,w->z*128,span))break;
            v->x=replay_mix(v->x,w->x,f);v->y=replay_mix(v->y,w->y,f);v->z=replay_mix(v->z,w->z,f);
            v->yaw=replay_angle(v->yaw,w->yaw,f,1024);v->pitch=replay_angle(v->pitch,w->pitch,f,1024);v->bank=replay_angle(v->bank,w->bank,f,1024);break;
        }
    }
#endif
}
void replay_interpolate(ReplayRoadFrame *a,const ReplayRoadFrame *b,u32 f){replay_interpolate_timed(a,b,f,1);}
static u32 replay_quantum(s32 speed){return speed==0?1123584u:speed==2?280896u:561792u;}
void replay_cursor_init(ReplayCursor *c,s32 start,s32 view,u32 now,u16 keys){*c=(ReplayCursor){.pos=start,.view=view,.speed=1,.clock=now,.prev=keys,.time=replay_time(start),.zoom=128,.adjust_clock=now};}
static s32 clamp(s32 v,s32 lo,s32 hi){return v<lo?lo:v>hi?hi:v;}
static void seek(ReplayCursor *c,u32 t,u32 now){c->time=t;c->sub=0;c->clock=now;}
s32 replay_cursor_step(ReplayCursor *c,u32 now,u16 keys){
    u16 p=keys&~c->prev,released=c->prev&~keys;c->prev=keys;s32 n=replay_count();if((p&(KEY_B|KEY_START))||n<=0)return 0;
    u32 end=replay_time(n-1);
    if(!c->paused){u32 q=replay_quantum(c->speed),delta=(now-c->clock)/q;
        if(delta){c->clock+=delta*q;c->time=delta>end-c->time?end:c->time+delta;}
        if(c->time>=end){if(!c->hold_end && delta)return 0;c->time=end;c->paused=1;c->sub=0;}
        else c->sub=(u8)(((now-c->clock)%q)*256/q);
    }
    if(p&KEY_A){c->paused^=1;c->clock=now-replay_quantum(c->speed)*c->sub/256;}
    u16 dirs=keys&(KEY_UP|KEY_DOWN|KEY_LEFT|KEY_RIGHT);
    s32 camera=(keys&KEY_R) && (dirs||(keys&KEY_SELECT));
    s32 zoom=(keys&KEY_L) && (keys&(KEY_UP|KEY_DOWN));
    s32 fine=(keys&KEY_L) && (keys&(KEY_LEFT|KEY_RIGHT));
    if(camera||zoom||fine)c->modifier|=(keys&KEY_L?1:0)|(keys&KEY_R?2:0);
    if(camera||zoom){
        if((p&(KEY_UP|KEY_DOWN|KEY_LEFT|KEY_RIGHT|KEY_SELECT))||now-c->adjust_clock>=1404480u){
            c->adjust_clock=now;
            if(camera){if(keys&KEY_SELECT){c->azimuth=c->elevation=0;c->zoom=128;}
                else {c->azimuth=(c->azimuth+(keys&KEY_RIGHT?16:keys&KEY_LEFT?-16:0))&1023;c->elevation=clamp(c->elevation+(keys&KEY_UP?8:keys&KEY_DOWN?-8:0),-112,112);}}
            else c->zoom=clamp(c->zoom+(keys&KEY_UP?-12:12),48,320);
        }
    }else{
        if(p&KEY_SELECT)c->view=(c->view+1)%(interval?7:5);
        if(p&(KEY_UP|KEY_DOWN)){c->speed=(c->speed+((p&KEY_UP)?1:2))%3;c->clock=now-replay_quantum(c->speed)*c->sub/256;}
        if(p&(KEY_LEFT|KEY_RIGHT)){
            u32 t=c->time;
            if(fine){s32 pos=replay_index_at(t);if(p&KEY_RIGHT)pos++;else if(t==replay_time(pos)&&pos>0)pos--;t=replay_time(clamp(pos,0,n-1));}
            else if(p&KEY_RIGHT)t=end-t<30?end:t+30;else t=t<30?0:t-30;
            seek(c,t,now);c->paused=1;
        }else if((!interval&&(p&KEY_L))||(interval&&(released&KEY_L)&&!(c->modifier&1)))seek(c,0,now);
        else if((!interval&&(p&KEY_R))||(interval&&(released&KEY_R)&&!(c->modifier&2))){seek(c,end,now);c->paused=1;}
    }
    if(released&KEY_L)c->modifier&=~1;if(released&KEY_R)c->modifier&=~2;
    c->pos=replay_index_at(c->time);c->frac=0;
    if(c->pos<n-1){u32 t=replay_time(c->pos),span=replay_time(c->pos+1)-t;
        c->frac=(u8)(((c->time-t)*256+c->sub)/span);}
    return 1;
}
static char *num(char *p,s32 n){char t[10];s32 i=0;if(n<0)n=0;do{t[i++]='0'+n%10;n/=10;}while(n&&i<10);while(i)*p++=t[--i];*p=0;return p;}
void replay_hud(const ReplayCursor *c,const char *label,s32 speed,s32 controls){
    static const char *const views[]={"ARCADE SIDE","GENESIS CHASE","OVERHEAD","COCKPIT","ORBIT","FRONT","REAR HIGH"};
    hud_text_centered(4,label,1,PAL_YELLOW);hud_text(4,18,views[c->view],0,PAL_CYAN);
    hud_text_right(236,18,c->paused?"PAUSED":c->speed==0?"0.5X":c->speed==2?"2X":"1X",0,PAL_WHITE);
    char b[24]="SEC ";char *p=num(b+4,c->time/30);*p++='/';num(p,(replay_time(replay_count()-1)+30)/30);hud_text(4,29,b,0,PAL_WHITE);
    b[0]='S';b[1]='P';b[2]='D';b[3]=' ';num(b+4,speed);hud_text_right(236,29,b,0,PAL_WHITE);
    hud_bar(8,128,18,replay_time(replay_count()-1)>0?(c->time*18/replay_time(replay_count()-1)):0,PAL_CYAN);
    if(controls>=0){hud_text(4,117,(controls&KEY_A)?"GAS":"---",0,PAL_GREEN);hud_text(34,117,(controls&KEY_B)?"BRAKE":"-----",0,PAL_RED);}
    if(interval){hud_text_centered(140,"R+D PAD AIM L+U/D ZOOM SEL VIEW",0,PAL_WHITE);
    hud_text_centered(150,"A PAUSE < > SEEK U/D RATE B EXIT",0,PAL_WHITE);}
    else {hud_text_centered(140,"A PAUSE L/R ENDS L+< > FRAME",0,PAL_WHITE);
    hud_text_centered(150,"< > SEEK SEL CAM U/D SPEED B EXIT",0,PAL_WHITE);}
}
#endif
