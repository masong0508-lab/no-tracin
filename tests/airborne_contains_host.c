/* Compare the optimized ray predicate with the exact preceding implementation. */
#include <assert.h>
#include <stdio.h>
#include "airborne_geometry.c"
extern const AirBank air_banks[6];
static int old_contains(const AirVertex *v,uint16_t count,int32_t x,int32_t y){
 int inside=0;
 for(uint16_t i=0,j=count-1;i<count;j=i++){
  int64_t dx=(int64_t)v[i].x-v[j].x,dy=(int64_t)v[i].y-v[j].y;
  int64_t px=(int64_t)x-v[j].x,py=(int64_t)y-v[j].y,cross=dx*py-dy*px;
  if((dx||dy)&&!cross&&(dx>=0?(px>=0&&px<=dx):(px<=0&&px>=dx))&&(dy>=0?(py>=0&&py<=dy):(py<=0&&py>=dy)))return 1;
  if((v[i].y>y)!=(v[j].y>y)&&(dy>0?cross>0:cross<0))inside=!inside;
 }
 return inside;
}
static unsigned rng=0xa524ed31,checks;
static unsigned next(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void check(const AirVertex *v,uint16_t n,int32_t x,int32_t y){assert(old_contains(v,n,x,y)==contains(v,n,x,y));checks++;}
int main(void){unsigned faces=0;for(unsigned b=0;b<6;b++){const AirBank *g=&air_banks[b];for(unsigned i=0;i<g->face_count;i++){
 const AirFace *f=&g->faces[i];const AirVertex *v=g->vertices+f->first;faces++;
 for(unsigned k=0;k<f->count;k++){const AirVertex *a=&v[k],*p=&v[(k+1)%f->count];for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
 check(v,f->count,a->x+dx,a->y+dy);check(v,f->count,(int32_t)(((int64_t)a->x+p->x)/2)+dx,(int32_t)(((int64_t)a->y+p->y)/2)+dy);}}
 for(int k=0;k<32;k++){int32_t x=f->box[0]-1+(int32_t)(next()%((uint32_t)((int64_t)f->box[2]-f->box[0])+3)),y=f->box[1]-1+(int32_t)(next()%((uint32_t)((int64_t)f->box[3]-f->box[1])+3));check(v,f->count,x,y);}
 }}
 AirVertex deg[]={{0,0,0},{10,0,0},{10,0,0},{10,10,0},{0,10,0}};for(int y=-2;y<13;y++)for(int x=-2;x<13;x++)check(deg,5,x,y);
 printf("PASS %u exact old/new containment comparisons across %u source faces and degenerate edges\n",checks,faces);return 0;}
