#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <limits.h>
#include "airborne_geometry.h"
extern const AirBank air_banks[6];
static unsigned rng=0xa4519af7;
static unsigned next(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
int main(void){unsigned faces=0,checks=0;
 for(unsigned b=0;b<6;b++)for(unsigned i=0;i<air_banks[b].face_count;i++){
  const AirFace*f=&air_banks[b].faces[i];const AirVertex*v=&air_banks[b].vertices[f->first];
  if(!f->has_height||f->sx<-196608||f->sx>196608||f->sy<-196608||f->sy>196608)continue;
  int64_t dx0=(int64_t)f->box[0]-v->x,dx1=(int64_t)f->box[2]-v->x,dy0=(int64_t)f->box[1]-v->y,dy1=(int64_t)f->box[3]-v->y;
  assert(dx0>=INT32_MIN&&dx1<=INT32_MAX&&dy0>=INT32_MIN&&dy1<=INT32_MAX);
  faces++;
  for(int j=0;j<32;j++){
   int32_t x=j<4?f->box[(j&1)*2]:f->box[0]+(int32_t)(next()%(uint64_t)(dx1-dx0+1));
   int32_t y=j<4?f->box[1+(j>>1)*2]:f->box[1]+(int32_t)(next()%(uint64_t)(dy1-dy0+1));
   int64_t old=f->anchor_z+(f->sx*((int64_t)x-v->x)+f->sy*((int64_t)y-v->y))/65536;
   int64_t new=f->anchor_z+((int64_t)(int32_t)f->sx*(x-v->x)+(int64_t)(int32_t)f->sy*(y-v->y))/65536;
   assert(old==new);checks++;
  }
 }
 printf("PASS %u source support faces, %u exact narrow/wide plane comparisons\n",faces,checks);return 0;
}
