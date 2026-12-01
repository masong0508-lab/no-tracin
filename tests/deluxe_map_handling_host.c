/* Owner-private, matched map driving probe. Uses the actual map loader,
 * native rig, controls, car_step and contact solver. The host fixture only
 * replaces hardware/audio/SRAM and world wrappers. No donor coordinates. */
#define main options_host_main
#include "rd_options_all_maps_host.c"
#undef main
#include <stdlib.h>

static void start_case(Car *c,int map,int kind,int motion,int profile)
{
    track_load(map); rd_practice=0; rd_vehicle_kind=0; g_vrd_race_vehicle=kind;
    g_opt[OPT_PHYSICS]=profile; g_opt[OPT_MOTION]=motion; g_opt[OPT_LOOP_AID]=0; options_apply();
    s32 x,z,y,h,hint=-1;
    track_point(0,0,&x,&z,&y,&h,&hint);
    car_reset(c,x,z,h); c->y=c->safe_y=y;
    for(int i=0;i<60;++i) car_step(c,0);
}

static void drive_case(int map,int kind,int motion,int profile,int turn,int bump)
{
    Car c; start_case(&c,map,kind,motion,profile);
    s32 x=c.x,z=c.z,h=c.heading,angle=h>>6;
    int air_ticks=0,hits=0,blocks=0,lost=0,peak=0,disturbed=0;
    for(int i=0;i<120;++i){
        u16 keys=KEY_A;
        if(i>=20&&i<30) keys|=turn<0?KEY_LEFT:turn>0?KEY_RIGHT:0;
        // Controlled paired suspension disturbance, not a claimed collision.
        if(bump&&car_softbody&&(i==40||i==80)){
            for(int w=0;w<4;++w) nd[HUB0+w].py+=96;
            stress=5; ++disturbed;
        }
        car_step(&c,keys); air_ticks+=c.mode!=CAR_GROUND;
        hits+=!!c.hit; blocks+=!!c.road_blocked;
        if(car_softbody&&wheels_off>lost)lost=wheels_off;
        if(abs(c.steer)>peak)peak=abs(c.steer);
    }
    s32 dx=c.x-x,dz=c.z-z;
    printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",map,kind,motion,profile,turn,bump,
        (int)(((long long)dx*icos(angle)-(long long)dz*isin(angle))/16384),
        (int)(((long long)dx*isin(angle)+(long long)dz*icos(angle))/16384),
        (s16)(c.heading-h),c.steer,peak,air_ticks,hits,blocks,lost,c.x,c.z,c.rpm,c.gear,disturbed);
}

/* Full state comparison after every driven tick. Include actual chassis
 * histories when the soft-body solver owns the car. No state injection. */
typedef struct {Car car; Node nodes[NN]; s32 loads[4]; RdClassicState classic;} BrakeSnapshot;
static void capture_brake(BrakeSnapshot *out,const Car *c)
{
    memset(out,0,sizeof *out); out->car=*c;
    if(car_softbody&&sb_valid(c)){
        memcpy(out->nodes,nd,sizeof nd); memcpy(out->loads,hub_load,sizeof hub_load);
        if(car_motion_profile==CAR_MOTION_RD_CLASSIC) out->classic=rd_classic_state;
    }
}
static void brake_trace(int map,int kind,int motion,int profile,int rolling,u16 keys,
                        BrakeSnapshot out[60],int *unsafe)
{
    Car c; start_case(&c,map,kind,motion,profile);
    if(rolling)for(int i=0;i<60;++i)car_step(&c,KEY_A);
    *unsafe=0;
    for(int i=0;i<60;++i){
        if(c.mode!=CAR_GROUND) ++*unsafe;
        car_step(&c,keys);
        if(c.mode!=CAR_GROUND||c.hit||c.road_blocked) ++*unsafe;
        capture_brake(out+i,&c);
    }
}
static void brake_case(int map,int kind,int motion,int profile,int rolling)
{
    BrakeSnapshot a[60],b[60],repeat[60]; int ua,ub,ur,diff=0,replay=0;
    brake_trace(map,kind,motion,profile,rolling,KEY_B,a,&ua);
    brake_trace(map,kind,motion,profile,rolling,KEY_A|KEY_B,b,&ub);
    brake_trace(map,kind,motion,profile,rolling,KEY_B,repeat,&ur);
    for(int i=0;i<60;++i){diff+=memcmp(a+i,b+i,sizeof a[0])!=0;replay+=memcmp(a+i,repeat+i,sizeof a[0])!=0;}
    assert(!replay && ua==ur);
    printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",map,kind,motion,profile,rolling,diff,ua,ub,a[59].car.throttle,b[59].car.throttle);
}

int main(int argc,char **argv)
{
    assert(argc==7||argc==8);
    mapmem(0x04000000,4096);mapmem(0x05000000,4096);mapmem(0x0e000000,32768);
    r_init();memset(g_tune,10,sizeof(g_tune));
    int map=atoi(argv[2]),kind=atoi(argv[3]),motion=atoi(argv[4]),profile=atoi(argv[5]);
    assert(map>=TRACK_VRD_FIRST&&map<TRACK_VRD_FIRST+5&&kind>=0&&kind<3);
    assert(motion>=0&&motion<CAR_MOTION_COUNT&&profile>=0&&profile<CAR_PHYS_COUNT);
    if(!strcmp(argv[1],"drive")&&argc==8)drive_case(map,kind,motion,profile,atoi(argv[6]),atoi(argv[7]));
    else if(!strcmp(argv[1],"brake")&&argc==7)brake_case(map,kind,motion,profile,atoi(argv[6]));
    else abort();
    return 0;
}
