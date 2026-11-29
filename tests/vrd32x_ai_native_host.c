#include <assert.h>
#include <stdio.h>
#include "vrd32x_ai_native.h"
int main(void){
    int n=0;
    for(int i=0;i<15;i++){assert(vrd_native_link(i,0)==i);assert(vrd_native_link(i,1)==((i+2)%16));n+=2;}
    for(int d=0;d<=512;d++)for(int lat=-80;lat<=80;lat++)for(int dv=-110;dv<=110;dv+=11){
        int a=(dv<0&&d>64&&d<=480&&lat>=-48&&lat<=48)?(int)(short)(dv*(1<<((480-d)/64))):0;
        int b=(d<320&&(d<=160||dv>=0)&&lat>-64&&lat<64)?6*(lat<0?-(64+lat):64-lat):0;
        assert(vrd_native_speed_delta(d,lat,600,600+dv)==a);assert(vrd_native_steer_delta(d,lat,600,600+dv)==b);n+=2;
    }
    // Exhaust every signed heading difference at boundary distances,
    // on both sides, including signed-word wrap and the 0x1800 cutoff.
    const int distances[]={0,63,111,112,113,480};
    for(int i=0;i<6;i++)for(int side=-1;side<=1;side++)for(int raw=0;raw<65536;raw++){
        int delta=raw<32768?raw:raw-65536;
        int adj=side<0?delta:-delta;
        if(adj==32768)adj=-32768;
        int expected=(distances[i]<112 && adj>=0 && adj<0x1800)?(delta>=0?delta/2:-((-delta+1)/2)):0;
        assert(vrd_native_heading_delta(distances[i],side,0xF234,(u16)(0xF234+raw))==expected);n++;
    }
    printf("Native avoidance arithmetic/link checks: %d passed\n",n);
}
