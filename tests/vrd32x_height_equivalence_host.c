/* Compare the production optimized sampler with its original per-corner
 * independent per-deck source lookup using owner-private generated tables. */
#include <stdio.h>
#include <assert.h>
#include "vrd32x_study.c"
static u32 rand32=0x83ac59f1;
static u32 next(void){rand32=rand32*1664525u+1013904223u;return rand32;}
/* Independent lookup of individual physical layers; never mix deck corners. */
static s32 original_deck(s32 slot,s32 x,s32 z,int alternate){
    return alternate?overpass_sample(x,z):normal_sample(slot,x,z);
}
static s32 reference_deck(s32 slot,s32 x,s32 z,int alternate){
    s32 a=original_deck(slot,x,z,alternate);if(a<0)return -1;
    s32 fx=x&(VRD_SAMPLE_PITCH-1),fz=z&(VRD_SAMPLE_PITCH-1);
    s32 b=fx?original_deck(slot,x+VRD_SAMPLE_PITCH,z,alternate):a;
    s32 c=fz?original_deck(slot,x,z+VRD_SAMPLE_PITCH,alternate):a;
    s32 d=fx&&fz?original_deck(slot,x+VRD_SAMPLE_PITCH,z+VRD_SAMPLE_PITCH,alternate):fx?b:c;
    if(b<0||c<0||d<0)return a*256;
    return (a*(VRD_SAMPLE_PITCH-fx)*(VRD_SAMPLE_PITCH-fz)+b*fx*(VRD_SAMPLE_PITCH-fz)+c*(VRD_SAMPLE_PITCH-fx)*fz+d*fx*fz)/((VRD_SAMPLE_PITCH*VRD_SAMPLE_PITCH)/256);
}
static s32 reference(s32 slot,s32 x,s32 z,s32 ref){
    s32 lo=reference_deck(slot,x,z,0);if(slot!=3)return lo;
    s32 hi=reference_deck(slot,x,z,1);if(lo<0)return hi;if(hi<0)return lo;
    s32 dl=lo-ref,du=hi-ref;if(dl<0)dl=-dl;if(du<0)du=-du;
    return du<dl?hi:lo;
}
int main(void){
    unsigned long long total=0,valid=0;
    for(s32 slot=0;slot<5;slot++){
        unsigned n=0,nvalid=0;
        for(s32 tile=0;tile<4096;tile++){
            if(!vrd_study_lookups[slot][tile]
#ifdef VRD_HAS_NATIVE_OVERPASS
               && !(slot==3 && vrd_native_overpass_lookup[tile])
#endif
            )continue;
            /* Every occupied source tile, with random and tile-edge
             * positions. Multiple references distinguish bridge decks. */
            for(s32 j=0;j<512;j++){
                s32 x=(tile&63)*256+(j<16?255-(j&15):(next()>>16)&255);
                s32 z=(tile>>6)*256+(j>=16&&j<32?255-(j&15):(next()>>16)&255);
                s32 ref=(next()>>16)*4;
                s32 want=reference(slot,x,z,ref);
                s32 got=vrd32x_road_height_near(slot,x,z,ref);
                if(want!=got){fprintf(stderr,"slot %d at %d,%d ref %d: %d != %d\n",slot,x,z,ref,want,got);return 1;}
                n++;nvalid+=got>=0;
            }
        }
        for(s32 j=0;j<10000;j++){
            s32 x=(s32)((next()>>16)&32767)-8192,z=(s32)((next()>>16)&32767)-8192,ref=(next()>>16)*4;
            assert(reference(slot,x,z,ref)==vrd32x_road_height_near(slot,x,z,ref));n++;
        }
        printf("slot %d: %u exact height comparisons; %u supported samples in occupied tiles\n",slot,n,nvalid);total+=n;valid+=nvalid;
    }
    printf("PASS %llu exact source-height comparisons, %llu supported occupied-tile samples\n",total,valid);return 0;
}
