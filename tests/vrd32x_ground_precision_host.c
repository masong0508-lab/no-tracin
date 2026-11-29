#include <assert.h>
#include <stdio.h>
#include "../src/vrd32x_study.c"
int main(void){
    unsigned total=0,noninteger=0,interpolated=0,holes=0;
    assert(VRD_GROUND_FRAC_BITS==4);
    for(int slot=0;slot<5;slot++){
        for(int z=0;z<16384;z+=32)for(int x=0;x<16384;x+=32){
            int a=visual_sample(slot,x,z);if(a<0){assert(vrd32x_visual_ground(slot,x,z)==-1);holes++;continue;}
            assert(vrd32x_visual_ground(slot,x,z)==a*16);total++;if(a&15)noninteger++;
            int b=visual_sample(slot,x+32,z),c=visual_sample(slot,x,z+32),d=visual_sample(slot,x+32,z+32);
            if(b>=0&&c>=0&&d>=0){
                assert(vrd32x_visual_ground(slot,x+16,z+16)==4*(a+b+c+d));interpolated++;
            }else assert(vrd32x_visual_ground(slot,x+16,z+16)==a*16);
        }
    }
    assert(total>100000&&noninteger>10000&&interpolated>100000&&holes>100000);
    printf("PASS %u terrain sample heights (%u fractional), %u interpolation cells, %u unsupported sample holes\n",total,noninteger,interpolated,holes);
}
