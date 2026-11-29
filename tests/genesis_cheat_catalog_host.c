#include <assert.h>
#include <stdio.h>
#include "vr_cheats.h"
#include "track.h"
#include "race.h"
int main(void){
    vr_cheat_unlocked=1;
    s32 count=0;for(s32 group=0;group<VC_GROUPS;group++){count+=vr_cheat_groups[group].count-1;for(s32 i=0;i<vr_cheat_groups[group].count;i++)assert(vr_cheat_select(group,i));}
    assert(count==27);
    for(s32 t=-1;t<TRACK_COUNT+6;t++)for(s32 mode=0;mode<2;mode++){
        vr_cheat_begin(t,mode);s32 eligible=t>=0&&t<TRACK_RD_FIRST&&mode==RACE_ARCADE;
        assert(!!vr_cheat_active()==eligible);
        if(eligible){assert(vr_cheat_run.laps==6&&vr_cheat_run.response==32&&vr_cheat_run.freeze==1&&vr_cheat_run.first==1);
            s32 slot=t>=TRACK_VRD_FIRST?t-TRACK_VRD_FIRST:t%3;
            assert(vr_cheat_run.start==(slot==0?95:slot<3?99:0));
            assert(vr_cheat_run.checkpoint==(slot<3?30:0));
            assert(vr_cheat_response(28000,192000)==192000);
            assert(vr_cheat_response(0,93)==0 && vr_cheat_response(93,93)==93);
        }else assert(vr_cheat_response(28000,192000)==28000);
    }
    for(s32 i=1;i<vr_cheat_groups[VC_RESPONSE].count;i++){
        assert(vr_cheat_select(VC_RESPONSE,i));vr_cheat_begin(0,RACE_ARCADE);
        for(s32 n=0;n<=192000;n+=293){s32 expect=n*225/vr_cheat_run.response; if(expect>192000)expect=192000;assert(vr_cheat_response(n,192000)==expect);}
    }
    vr_cheat_end();vr_cheat_reset();vr_cheat_begin(0,RACE_ARCADE);assert(!vr_cheat_active());
    puts("PASS: 27 codes, scoped modes/courses, divisor ratios and safety caps");return 0;
}
