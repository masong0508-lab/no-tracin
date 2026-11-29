#include "vr_cheats.h"
#ifdef WITH_GENESIS_CHEATS
#include "race.h"
#include "track.h"
#define CHOICE(label,value) {label,value}
#define ORIGINAL CHOICE("ORIGINAL / OFF",0)
static const VrCheatChoice easy[]={ORIGINAL,CHOICE("95 SEC   KR6A-F80C",95)};
static const VrCheatChoice normal[]={ORIGINAL,CHOICE("85 SEC   L06A-FA0C",85),CHOICE("99 SEC   NR6A-FA0C",99)};
static const VrCheatChoice hard[]={ORIGINAL,CHOICE("75 SEC   AC6A-E00E",75),CHOICE("85 SEC   AC6A-FL0E",85),CHOICE("99 SEC   AC6A-EG8E",99)};
static const VrCheatChoice early[]={ORIGINAL,CHOICE("15 SEC   B4SA-FA54",15),CHOICE("20 SEC   CWSA-FA54",20),CHOICE("25 SEC   DGSA-FA54",25),CHOICE("30 SEC   D4SA-FA54",30)};
static const VrCheatChoice expert[]={ORIGINAL,CHOICE("20 SEC   CWSA-FA6E",20),CHOICE("25 SEC   DGSA-FA6E",25),CHOICE("30 SEC   D4SA-FA6E",30)};
/* The verified Genesis DIVS immediate is 225; each code replaces that
 * divisor. Apply its exact ratio to GBA power/acceleration/brake settings,
 * capped to their existing supported tuning maxima. The last code cannot
 * promise instantaneous velocity in a physical simulation. */
static const VrCheatChoice response[]={ORIGINAL,CHOICE("112%   3CLT-EAGT",200),CHOICE("128%   0CLT-EAGT",176),CHOICE("148%   XCLT-EAGT",152),CHOICE("176%   TCLT-EAGT",128),CHOICE("234%   NCLT-EAGT",96),CHOICE("MAX SAFE ECLT-EAGT",32)};
static const VrCheatChoice laps[]={ORIGINAL,CHOICE("1 LAP   AFDT-EABR",1),CHOICE("2 LAPS  AKDT-EABR",2),CHOICE("3 LAPS  APDT-EABR",3),CHOICE("4 LAPS  AVDT-EABR",4),CHOICE("6 LAPS  A3DT-EABR",6)};
static const VrCheatChoice clock[]={ORIGINAL,CHOICE("FREEZE   AL3A-EA9L",1),CHOICE("INFINITE SC3A-FBSL",1)};
static const VrCheatChoice finish[]={ORIGINAL,CHOICE("FIRST    ALRT-EA2W",1)};
#define GROUP(name,arr) {name,arr,sizeof(arr)/sizeof(arr[0])}
const VrCheatGroup vr_cheat_groups[VC_GROUPS]={
    GROUP("EASY START",easy),GROUP("NORMAL START",normal),GROUP("HARD START",hard),
    GROUP("EARLY CP BONUS",early),GROUP("EXPERT CP BONUS",expert),GROUP("DRIVE RESPONSE",response),
    GROUP("RACE LAPS",laps),GROUP("RACE CLOCK",clock),GROUP("FINISH PLACE",finish)
};
u8 vr_cheat_selection[VC_GROUPS] EWRAM_BSS;
u8 vr_cheat_unlocked EWRAM_BSS;
VrCheatRun vr_cheat_run EWRAM_BSS;
void vr_cheat_end(void){vr_cheat_run=(VrCheatRun){0};}
void vr_cheat_reset(void){for(s32 i=0;i<VC_GROUPS;i++)vr_cheat_selection[i]=0;}
s32 vr_cheat_select(s32 group,s32 choice){
    if(!vr_cheat_unlocked || (u32)group>=VC_GROUPS || (u32)choice>=vr_cheat_groups[group].count)return 0;
    vr_cheat_selection[group]=(u8)choice;return 1;
}
static u8 value(s32 group){u8 choice=vr_cheat_selection[group];return choice<vr_cheat_groups[group].count?vr_cheat_groups[group].choices[choice].value:0;}
void vr_cheat_begin(s32 track,s32 mode){
    vr_cheat_end();
    if(!vr_cheat_unlocked || mode!=RACE_ARCADE || track<0 || track>=TRACK_COUNT)return;
#ifdef WITH_RD_SOURCE
    if(track>=TRACK_RD_FIRST)return;
#endif
    /* The first three tracks in each Virtua set correspond to the original
     * beginner/medium/expert courses. Highland and Sand Park have no matching
     * Genesis difficulty timer code; apply only the general race codes there. */
    s32 slot=track%TRACKS_PER_SET;
#ifdef WITH_VRD_32X_TRACKS
    if(track>=TRACK_VRD_FIRST)slot=track-TRACK_VRD_FIRST;
#endif
    if((u32)slot<3){vr_cheat_run.start=value(VC_EASY+slot);vr_cheat_run.checkpoint=value(slot==2?VC_CP_EXPERT:VC_CP_EARLY);}
    vr_cheat_run.response=value(VC_RESPONSE);vr_cheat_run.laps=value(VC_LAPS);
    vr_cheat_run.freeze=value(VC_CLOCK);vr_cheat_run.first=value(VC_FINISH);
}
s32 vr_cheat_unlock_step(s32 state,u16 pressed){
    static const u16 sequence[]={KEY_UP,KEY_UP,KEY_DOWN,KEY_DOWN,KEY_LEFT,KEY_RIGHT,KEY_LEFT,KEY_RIGHT,KEY_B,KEY_A};
    if(state<0||state>=10)state=0;
    if(!pressed)return state;
    if(pressed==sequence[state])return state+1;
    return pressed==KEY_UP?1:0;
}
s32 vr_cheat_response(s32 base,s32 maximum){
    if(!vr_cheat_run.response || base<=0)return base;
    /* All call sites use bounded nonnegative tuning settings (<=192000). */
    s32 adjusted=base*225/vr_cheat_run.response;
    return adjusted>maximum?maximum:adjusted;
}
#endif
