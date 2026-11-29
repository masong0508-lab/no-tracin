#ifndef NT_RD_FLOOR_MASK_H
#define NT_RD_FLOOR_MASK_H
#include "gba.h"
/* Source 64x64 cut mask, eight cells per byte; exact rectangle grouping. */
static inline s32 rd_cut_row_has(const u8 *cuts,s32 row,s32 lo,s32 hi){
    if(!cuts || (u32)row>=64 || hi<0 || lo>=64 || lo>hi)return 0;
    if(lo<0)lo=0;if(hi>63)hi=63;
    const u8 *p=cuts+row*8;
    u32 first=(u32)lo>>3,last=(u32)hi>>3;
    u32 low=255u<<((u32)lo&7),high=255u>>(7-((u32)hi&7));
    if(first==last)return (p[first]&low&high)!=0;
    if(p[first]&low)return 1;
    for(u32 k=first+1;k<last;k++)if(p[k])return 1;
    return (p[last]&high)!=0;
}
#endif
