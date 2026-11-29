#include <assert.h>
#include <stdio.h>
#include "sim_clock.h"
int main(void) {
    const u32 render_cycles[]={280896,561792,842688,1123584,1404480,1685376,2247168};
    unsigned cases=0;
    for(u32 speed=0;speed<3;speed++)for(int slow=0;slow<2;slow++){
        u32 len=sim_step_cycles(speed,slow);
        assert(len==(speed==0?280896u:speed==1?216073u:374528u)*(slow?3u:1u));
        for(unsigned p=0;p<sizeof render_cycles/sizeof *render_cycles;p++){
            u32 now=0xfff00000u,last=now,acc=0,steps=0,total=0;
            for(int f=0;f<512;f++) {
                u32 delta=render_cycles[p]+(f%7)*791;
                now+=delta;total+=delta;acc=sim_accumulate(acc,now-last,len);last=now;
                int n=0;while(acc>=len&&n<SIM_CATCHUP_LIMIT){acc-=len;n++;steps++;}
                acc=sim_finish(acc,len,n);
                // Eight VBlanks at turbo can exceed ten simulation steps;
                // explicitly exclude genuine overload from equivalence cases.
                if(delta+len-1<=(u32)SIM_CATCHUP_LIMIT*len){assert(acc<len);}
            }
            if(render_cycles[p]+6*791+len-1<=(u32)SIM_CATCHUP_LIMIT*len){assert(steps==total/len&&acc==total%len);cases++;}
        }
    }
    u32 len=sim_step_cycles(0,0),a=sim_accumulate(50,0xffffffffu,len);assert(a<11u*len+50);assert(sim_finish(a-10*len,len,10)==(50+0xffffffffu%len)%len);
    printf("PASS %u non-overload fixed-step schedules across speed, slow-motion, render cadence and 32-bit clock wrap; bounded overload\n",cases);
    return 0;
}
