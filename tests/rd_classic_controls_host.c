#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "rd_classic.h"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
int main(void){
    unsigned cases=0;
    for(int raw=-50;raw<=50;raw++)for(int speed=-12000;speed<=12000;speed+=197)
        for(int gas=0;gas<2;gas++)for(int brake=0;brake<2;brake++){
            int v=speed<0?-speed:speed;if(v<1142)v=1142;
            int expected=rd_classic_native_turn(raw,v,gas&&!brake,1,0,0,0,0);
            assert(rd_classic_contact_turn(raw,speed,gas,brake)==expected);
            cases++;
        }
    assert(rd_classic_contact_turn(40,2000,1,1)==rd_classic_contact_turn(40,2000,0,1));
    assert(rd_classic_contact_turn(40,2000,1,1)!=rd_classic_contact_turn(40,2000,1,0));
    printf("PASS %u brake-priority original steering adapter cases\n",cases);
    for(int raw=0;raw<=50;raw++)for(int gas=0;gas<2;gas++)for(int brake=0;brake<2;brake++){
        int positive=(raw+2)/4;
        if(!gas || brake)positive+=(positive+1)/2;
        assert(rd_classic_balanced_turn(raw,gas,brake)==positive);
        assert(rd_classic_balanced_turn(-raw,gas,brake)==-positive);
    }
    assert(rd_classic_balanced_turn(1,1,0)==0);
    assert(rd_classic_balanced_turn(2,1,0)==1);
    assert(rd_classic_balanced_turn(50,1,0)==13);
    puts("PASS symmetric Deluxe digital steering ramp and braking assist");
}
