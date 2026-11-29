/* A map face touching the view radius must not vanish merely because its
 * other corners are farther away. Small vehicle meshes retain old cutoff. */
#include <assert.h>
#include <stdio.h>
#include "../src/render.c"
void hspan(volatile u16 *p,s32 count,u32 value){while(count-->0)*p++=(u16)value;}
int main(void){
    r_init();r_far=1200;
    const Vec3 q[]={{-100,-20,800},{100,-20,800},{500,-20,2400},{-500,-20,2400}};
    u16 ids[]={0,1,2,3};
    for(int i=0;i<BUCKETS;i++)heads[i]=-1;
    face_count=0;r_source_prepare(q,4);
    /* bit 8 is reserved for the GBA world-geometry visibility policy */
    int visible=r_source_indexed_face(ids,4,104,0x100)!=0;
    printf("source face crosses draw radius: visible=%d\n",visible);fflush(stdout);
    assert(visible);
    assert(!r_source_indexed_face(ids,4,104,0));
    const Vec3 distant[]={{-100,-20,1400},{100,-20,1400},{500,-20,2400},{-500,-20,2400}};
    r_source_prepare(distant,4);assert(!r_source_indexed_face(ids,4,104,0x100));
    assert(queue_cam_face(q,4,104,RF_SURFACE|RF_TWO_SIDED,-1)>=0);
    assert(queue_cam_face(distant,4,104,RF_SURFACE|RF_TWO_SIDED,-1)<0);
    r_far=400;r_source_prepare(q,4);assert(!r_source_indexed_face(ids,4,104,0x100));
    puts("PASS: crossing map faces retained, far geometry and vehicle rules unchanged");
}
