#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include "rd_classic.h"
s32 isqrt(u32 x){u32 r=(u32)sqrt((double)x);while((uint64_t)(r+1)*(r+1)<=x)r++;while((uint64_t)r*r>x)r--;return r;}
int main(void){
    unsigned tests=0;
    for(int a=-50;a<=50;a++)for(int l=0;l<2;l++)for(int r=0;r<2;r++){
        int expected=a;
        if(l){if(--expected>0)expected=0;if(expected<-50)expected=-50;}
        else if(r){if(++expected<0)expected=0;if(expected>50)expected=50;}
        else expected=0;
        assert(rd_classic_steer_raw(a,l,r)==expected);tests++;
    }
    for(int a=-50;a<=50;a++)for(int v=-6000;v<=6000;v+=31){int d=a>>2,mag=v<0?-v:v;if(v<0)d=-d;if(mag<1142)d=d*mag/1142;assert(rd_classic_turn_step(a,v)==d);tests++;}
    for(int k=0;k<3;k++){
        RdClassicState st;rd_classic_reset(&st,0);int speed=0,gears=0;
        for(int n=0;n<3000;n++){
            int oldrpm=st.rpm;int d=rd_classic_drivetrain(&st,k,speed,1,0,1,0,0,11);speed+=d;
            assert(d>=-40&&d<=40&&st.rpm>=900&&st.rpm<=8000&&st.rpm-oldrpm<=67&&oldrpm-st.rpm<=134&&st.gear>=1&&st.gear<=4);
            gears|=1<<st.gear;tests++;
        }
        assert(speed>4500&&(gears&4));
        int prior=speed;
        for(int n=0;n<500;n++)speed+=rd_classic_drivetrain(&st,k,speed,0,1,1,0,0,11);
        assert(speed<prior/3);
        assert(rd_classic_drivetrain(&st,k,speed,1,0,0,0,0,11)==0);
        printf("class %d: drive %d brake %d gears mask %d\n",k,prior,speed,gears);
    }
    /* Donor demand may get far ahead of a GBA contact-limited chassis.
       The adapter must never turn a brake request into forward drive. */
    for(int k=0;k<3;k++)for(int v=65;v<6000;v+=61){RdClassicState st;rd_classic_reset(&st,v);st.demand=16000;st.rpm=7000;st.gear=4;
        assert(rd_classic_contact_step(&st,k,v,1,1,1,0,0)<0);tests++;
    }
    s32 out[3];rd_classic_native_displacement(1600,0,0,out);assert(out[0]==0&&out[1]==0&&out[2]==100);rd_classic_native_displacement(1600,360,0,out);assert(out[0]==0&&out[1]==100&&out[2]==0);
    for(int t=-10000;t<=10000;t+=127)for(int l=-10000;l<=10000;l+=317){int lim=997,jt=t,jl=l;int sat=rd_newton_limit(&jt,&jl,lim);assert((int64_t)jt*jt+(int64_t)jl*jl<=(int64_t)lim*lim);assert(sat==((int64_t)t*t+(int64_t)l*l>(int64_t)lim*lim));if(!sat)assert(t==jt&&l==jl);tests++;}
    int jt=2000000000,jl=-2000000000;assert(rd_newton_limit(&jt,&jl,1000000000));assert((int64_t)jt*jt+(int64_t)jl*jl<=1000000000000000000LL);
    printf("PASS %u steering, drivetrain and friction checks\n",tests);
}
