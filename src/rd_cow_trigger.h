#ifndef RD_COW_TRIGGER_H
#define RD_COW_TRIGGER_H
#include "gba.h"
#ifndef RD_COW_PLACEMENTS
#include "rd_cow_placements.h"
#define RD_COW_PLACEMENTS rd_cow_placements
#endif
static inline u8 rd_cow_mask(s32 slot,s32 x,s32 y,s32 z,s32 r){
    const s16 (*cow)[4]=RD_COW_PLACEMENTS;
    u8 mask=0;
    for(s32 i=0;i<(s32)(sizeof(RD_COW_PLACEMENTS)/sizeof(RD_COW_PLACEMENTS[0]));i++)if(cow[i][0]==slot){
        s32 dx=x-cow[i][1],dy=y-cow[i][2],dz=z-cow[i][3];
        if(dx>=-r&&dx<=r&&dz>=-r&&dz<=r&&dy>=-56&&dy<=56&&dx*dx+dz*dz<=r*r)mask|=1u<<i;
    }
    return mask;
}
static inline s32 rd_cow_near(s32 slot,s32 x,s32 y,s32 z,s32 r){return rd_cow_mask(slot,x,y,z,r)!=0;}
#endif
