#include "rd_classic.h"
#include "racedrivin_physics_data.h"
static s32 clamp(s32 v,s32 a,s32 b){return v<a?a:v>b?b:v;}
static s32 ab(s32 v){return v<0?-v:v;}
static s32 mul14(s32 a,s32 b){return (a*b+8192)>>14;}
static s32 cos_native(s32 a){return rd_native_cos[ab(a)%1440];}
static s32 sin_native(s32 a){return cos_native(a-360);}
void rd_classic_reset(RdClassicState *s,s32 actual){s->demand=clamp(actual,-16000,16000);s->rpm=900;s->gear=1;s->steering=0;}
/* 67948: source input ramp, reversal/release clears the old direction. */
s32 rd_classic_steer_raw(s32 raw,s32 left,s32 right){
    if(left){raw--;return raw>0?0:clamp(raw,-50,50);}
    if(right){raw++;return raw<0?0:clamp(raw,-50,50);}
    return 0;
}
/* 69e64-69ef2: exact source upright yaw request. Bank and turn-force
 * are native signed words, not the body's current roll angle. */
s32 rd_classic_native_turn(s32 raw,s32 actual,s32 gas,s32 automatic,s32 clutch,s32 assist,s32 bank,s32 turn_force){
    s32 d=raw>>2,sp=actual;
    if(assist || !gas || (!automatic && clutch))d+=d>>1;
    if(bank)d+=(s16)mul14(turn_force,sin_native(bank))>>3;
    if(sp<0){sp=-sp;d=-d;}
    return sp<1142?d*sp/1142:d;
}
s32 rd_classic_turn_step(s32 raw,s32 actual){
    return rd_classic_native_turn(clamp(raw,-50,50),clamp(actual,-16000,16000),1,1,0,0,0,0);
}
/* The contact chassis reverses yaw naturally in reverse. Evaluate the
 * native upright request at a minimum rolling speed to obtain wheel lock.
 * Brake priority must agree with rd_classic_contact_step: otherwise gas+B
 * still selects the powered steering branch while braking the drivetrain. */
s32 rd_classic_contact_turn(s32 raw,s32 actual,s32 gas,s32 brake){
    s32 sp=ab(clamp(actual,-16000,16000));if(sp<1142)sp=1142;
    return rd_classic_native_turn(clamp(raw,-50,50),sp,gas&&!brake,1,0,0,0,0);
}
/* Adapt the donor's upright yaw demand to a symmetric digital control on
 * the Deluxe chassis. Round the quarter-step and the 50% coasting assist
 * by magnitude, so a short left pulse is not stronger than a right pulse.
 * Native RD and the instruction-parity reference retain their old arithmetic. */
s32 rd_classic_balanced_turn(s32 raw,s32 gas,s32 brake){
    raw=clamp(raw,-50,50);
    s32 d=(ab(raw)+2)/4;
    if(!gas || brake)d+=(d+1)/2;
    return raw<0?-d:d;
}
/* 6a37a-6a672: numerical branch of the original 68000 drivetrain.
 * Do not clamp intermediate source words: the 68000 stores signed 16-bit
 * results and uses unsigned absolute magnitude for its drag comparison.
 * Gas/brake control suppression and manual gear-key latching are outside
 * this block; the port passes a valid class and preselected gear. */
static s32 word(s32 v){return (s16)(u16)v;}
s32 rd_classic_native_step(RdClassicState *s,s32 kind,s32 actual,s32 gas,s32 brake,s32 supported,s32 pitch_sin,s32 yaw_difference,s32 drag_shift,s32 automatic,s32 clutch,s32 *turn_force){
    s32 d=word(s->demand),rpm=word(s->rpm),gear=s->gear;
    if(automatic){
        if(rpm<rd_native_downshift[kind]){if(gear>1)gear--;}
        else if(rpm>rd_native_upshift[kind] && gear<4)gear++;
    }
    s32 factor=rd_native_gear_factor[gear];
    s32 drive=0,drag=0,brake_raw=0,grade=0,target=0;
    if(clutch || !supported){
        target=gas?8000:clutch?900:word(rpm-6);
        if(gas && !clutch)drive=72;
    }else {
        if(gas)drive=word(rd_native_torque[kind*126+(rpm>>6)]*factor/10);
        if(rpm>6000)drag=word((rpm-6000)*factor/2000);
    }
    if(supported){
        drag=word(drag+(d>>drag_shift)+(d<0?-3:3));
        if(brake){brake_raw=actual>>8;drag=word(drag+(actual<0?(brake_raw<-18?brake_raw:-18):(brake_raw>18?brake_raw:18)));}
        grade=mul14(75,pitch_sin);
    }else if(brake)d=word(d>>1);
    if((u16)ab(drag)>(u16)ab(d))drag=d;
    d=word(d+word(drive-drag));if(d>16000)d=16000;
    s32 next=actual;
    if(supported){
        s32 delta=word(mul14(word(d-grade),cos_native(yaw_difference))-actual);
        next=word(actual+clamp(delta,-40,40));
        if(!gas && !brake)d=next;
        if(gas && d<0)d=word(1-d);
    }
    if(!clutch && supported)target=word(word(d+brake_raw)*factor/20);
    if(!clutch && supported && target<900)target=900;
    s32 diff=word(target-rpm);
    rpm=clamp(word(rpm+clamp(diff,-134,67)),900,8000);
    s->demand=d;s->rpm=rpm;s->gear=gear;
    if(turn_force)*turn_force=mul14(ab(next),163);
    return word(next-actual);
}
/* Safe GBA adapter limits external state before invoking the exact branch. */
s32 rd_classic_drivetrain(RdClassicState *s,s32 kind,s32 actual,s32 gas,s32 brake,s32 supported,s32 pitch_sin,s32 yaw_difference,s32 drag_shift){
    kind=clamp(kind,0,2);actual=clamp(actual,-16000,16000);
    s->demand=clamp(s->demand,-16000,16000);s->rpm=clamp(s->rpm,900,8000);s->gear=clamp(s->gear,1,4);
    if(drag_shift!=6 && drag_shift!=7)drag_shift=11;
    return rd_classic_native_step(s,kind,actual,gas,brake,supported,clamp(pitch_sin,-16384,16384),yaw_difference,drag_shift,1,0,0);
}
/* Contact adapter, separate from the donor routine: when the physical
 * body cannot attain the requested velocity (wheelspin or a collision),
 * prevent stored demand from accumulating an unphysical braking delay. */
s32 rd_classic_contact_step(RdClassicState *s,s32 kind,s32 actual,s32 gas,s32 brake,s32 supported,s32 pitch_sin,s32 yaw_difference){
    actual=clamp(actual,-16000,16000);
    if(brake && actual>64 && s->demand>actual)s->demand=actual;
    else s->demand=clamp(s->demand,actual-768,actual+768);
    s32 dv=rd_classic_drivetrain(s,kind,actual,gas&&!brake,brake,supported,pitch_sin,yaw_difference,11);
    if(supported && brake && actual>64 && dv>=0)dv=-1;
    return dv;
}
/* 6a0c6-6a174 displacement arithmetic (source Q3 position increments).
 * Reference for calibration; not injected into the simulated car. */
void rd_classic_native_displacement(s32 speed,s32 pitch,s32 yaw,s32 out[3]){
    speed=clamp(speed,-16000,16000);
    s32 horizontal=mul14(speed,cos_native(pitch))>>4;
    out[0]=mul14(horizontal,sin_native(yaw));out[1]=mul14(speed,sin_native(pitch))>>4;out[2]=mul14(horizontal,cos_native(yaw));
}
static unsigned long long root64(unsigned long long x){
    unsigned long long r=0,b=1ull<<62;while(b>x)b>>=2;
    while(b){if(x>=r+b){x-=r+b;r=(r>>1)+b;}else r>>=1;b>>=2;}return r;
}
s32 rd_newton_limit(s32 *jt,s32 *jl,s32 lim){
    if(lim<=0){s32 changed=*jt||*jl;*jt=*jl=0;return changed;}
    s32 t=*jt,l=*jl;
    /* Normal case: no wide division or square root unless needed. */
    if(t>=-32767 && t<=32767 && l>=-32767 && l<=32767 && lim<=32767){
        u32 square=(u32)(t*t)+(u32)(l*l);if(square<=(u32)(lim*lim))return 0;
        s32 mag=isqrt(square);if((u32)mag*mag<square)mag++;
        *jt=t*lim/mag;*jl=l*lim/mag;return 1;
    }
    unsigned long long square=(unsigned long long)((long long)t*t)+(unsigned long long)((long long)l*l);
    if(square<=(unsigned long long)lim*lim)return 0;
    unsigned long long mag=root64(square);if(mag*mag<square)mag++;
    *jt=(s32)((long long)t*lim/(long long)mag);*jl=(s32)((long long)l*lim/(long long)mag);return 1;
}
