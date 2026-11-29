/* Original initialization (not the finish-gate position) and practice isolation. */
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
int main(void){
    static const s32 want[3][2]={{8040,7054},{10094,11361},{614,1608}};
    int bad=0;for(int i=0;i<3;i++){
        s32 x,y,z,h;rd_practice=0;rd_spawn(i,&x,&y,&z,&h);
        printf("course %d initial=(%d,%d,%d) expected XZ=(%d,%d)\n",i,x,y,z,want[i][0],want[i][1]);
        bad|=(x!=want[i][0]||z!=want[i][1]);
        if(i<2){rd_practice=1;rd_spawn(i,&x,&y,&z,&h);bad|=(x!=rd_maps[i].px||z!=rd_maps[i].pz||h!=rd_maps[i].ph);}
    }return bad;
}
