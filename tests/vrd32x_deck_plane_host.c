/* Owner-private tables. Verify same-deck plane/gradient behavior on actual Highland. */
#include <assert.h>
#include <stdio.h>
#include "../src/vrd32x_study.c"
/* Independent raw lookup and explicit four-corner Q8 interpolation. */
static s32 at(s32 k,s32 x,s32 z){return k?overpass_sample(x,z):normal_sample(3,x,z);}
static s32 ht(s32 k,s32 x,s32 z){
    s32 a=at(k,x,z);if(a<0)return -1;
    s32 fx=x&15,fz=z&15,b=fx?at(k,x+16,z):a,c=fz?at(k,x,z+16):a,d=fx&&fz?at(k,x+16,z+16):fx?b:c;
    if(b<0||c<0||d<0)return a*256;
    return a*(16-fx)*(16-fz)+b*fx*(16-fz)+c*(16-fx)*fz+d*fx*fz;
}
int main(void){
    unsigned planes=0,gradients=0,edge_reject=0,mixed_old=0;
    for(int tile=0;tile<4096;tile++){
        if(!vrd_native_overpass_lookup[tile])continue;
        for(int z=(tile>>6)*256;z<(tile>>6)*256+256;z+=8)
            for(int x=(tile&63)*256;x<(tile&63)*256+256;x+=8){
                for(int k=0;k<2;k++){
                    s32 center=ht(k,x,z);if(center<0)continue;
                    s32 other=ht(!k,x,z);if(k&&other==center)continue;
                    s32 gx,gz,h;
                    vrd32x_study_set_height_reference(center);
                    s32 a=ht(k,x-32,z),b=ht(k,x+32,z),c=ht(k,x,z-32),d=ht(k,x,z+32);
                    int want=a>=0&&b>=0&&c>=0&&d>=0&&at(k,x-8,z)>=0&&at(k,x+8,z)>=0&&at(k,x,z-8)>=0&&at(k,x,z+8)>=0;
                    int got=vrd32x_study_ground_plane(3,x,z,8,&h,&gx,&gz);
                    assert(got==want);
                    if(want){assert(h==center&&gx==(b-a)/64&&gz==(d-c)/64);planes++;}
                    else{assert(h==0&&gx==0&&gz==0);edge_reject++;
                        if(vrd32x_road_height_near(3,x-32,z,center)>=0&&vrd32x_road_height_near(3,x+32,z,center)>=0&&vrd32x_road_height_near(3,x,z-32,center)>=0&&vrd32x_road_height_near(3,x,z+32,center)>=0) mixed_old++;
                    }
                    a=ht(k,x-8,z);b=ht(k,x+8,z);c=ht(k,x,z-8);d=ht(k,x,z+8);
                    vrd32x_road_gradient_near(3,x,z,center,&gx,&gz);
                    assert(gx==(a>=0&&b>=0?(b-a)/16:0));assert(gz==(c>=0&&d>=0?(d-c)/16:0));gradients++;
                }
            }
    }
    assert(planes>1000&&edge_reject>100&&mixed_old>0);
    printf("PASS %u actual Highland same-deck planes, %u edge rejections (%u with all union gradient samples supported), %u deck-specific gradients\n",planes,edge_reject,mixed_old,gradients);
}
