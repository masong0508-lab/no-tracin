#include <assert.h>
#include <stdio.h>
#include "rd_surface.c"
int main(void){unsigned total=0;unsigned long long previous=0,optimized=0;
 for(int slot=0;slot<3;slot++){
  const RdMap *m=rd_maps+slot;
  for(int row=-3;row<=66;row++)for(int lo=-12;lo<=74;lo++)for(int hi=lo;hi<=75;hi++){
    int expected=0;for(int c=lo;c<=hi;c++){previous++;if(cut(m,row>=0&&row<64&&c>=0&&c<64?row*64+c:-1)){expected=1;break;}}
    assert(rd_cut_row_has(m->cuts,row,lo,hi)==expected);total++;
    if(row>=0&&row<64&&hi>=0&&lo<64){int a=lo<0?0:lo,b=hi>63?63:hi;for(int k=a/8;k<=b/8;k++){optimized++;u32 low=k==a/8?255u<<(a&7):255,high=k==b/8?255u>>(7-(b&7)):255;if(m->cuts[k+row*8]&low&high)break;}}
  }
 }
 printf("PASS %u exact row occupancy comparisons; old %llu cell probes versus %llu byte probes (same mask, same rectangle grouping)\n",total,previous,optimized);return 0;
}
