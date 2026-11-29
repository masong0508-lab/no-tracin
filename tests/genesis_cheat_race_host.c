/* Exercise the actual race.c with the full release's cheat feature enabled. */
#define main race_flow_fixture_main
#include "race_flow_host.c"
#undef main
int main(void){
    r_init();memset(g_tune,TUNE_STOCK,sizeof(g_tune));tune_apply();
    assert(!vr_cheat_unlocked && !vr_cheat_select(VC_CLOCK,1));
    static const u16 k[]={KEY_UP,KEY_UP,KEY_DOWN,KEY_DOWN,KEY_LEFT,KEY_RIGHT,KEY_LEFT,KEY_RIGHT,KEY_B,KEY_A};
    s32 state=0;for(s32 i=0;i<10;i++){state=vr_cheat_unlock_step(state,0);assert(state==i);state=vr_cheat_unlock_step(state,k[i]);assert(state==i+1);}
    assert(vr_cheat_unlock_step(2,KEY_LEFT)==0);assert(vr_cheat_unlock_step(0,KEY_UP|KEY_A)==0);
    vr_cheat_unlocked=1;
    assert(!vr_cheat_select(-1,0) && !vr_cheat_select(VC_RESPONSE,7));
    assert(vr_cheat_select(VC_EASY,1) && vr_cheat_select(VC_LAPS,1) && vr_cheat_select(VC_CP_EARLY,4));
    vr_cheat_begin(0,RACE_ARCADE);assert(vr_cheat_active());
    g_track=&g_tracks[0];Car p;race_begin(0,RACE_ARCADE,&p);
    assert(g_race.laps==1 && g_race.time_left==95*60);
    p=reset_case(0,RACE_ARCADE,4999);s32 start=g_race.time_left;
    set_road(&p,5001);assert(g_race.cp_given==1 && g_race.time_left==start-1+30*60);
    // Changing choices doesn't mutate the current race.
    assert(vr_cheat_select(VC_CLOCK,2));assert(!vr_cheat_run.freeze);
    assert(vr_cheat_select(VC_FINISH,1));vr_cheat_begin(0,RACE_ARCADE);
    p=finish_case(0,29998,30000*256-64,3000,256);start=g_race.time_left;
    race_step(&p,1);assert(g_race.position==2 && g_race.time_left==start);
    set_road(&p,30005);assert(g_race.state==RS_GOAL && g_race.position==1);
    assert(g_race.time_left==start && !saved && !g_race.new_best_lap && !g_race.new_best_race);
    assert(!race_best_lap(0) && !race_best_time(0));
    // Recovery and expiry cannot advance or cancel an infinite clock.
    p=safe_case(0,4900);start=g_race.time_left;set_road(&p,5000);assert(g_race.time_left==start);
    car_respawn(&p);race_step(&p,1);assert(g_race.time_left==start && g_race.cp_given==1);
    vr_cheat_end();assert(!vr_cheat_active());finish_prior(0);assert(saved>0 && race_best_lap(0)>0);
    puts("PASS: production race timer, laps, checkpoint, latch, finish and record isolation");return 0;
}
