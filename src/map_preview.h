#ifndef MAP_PREVIEW_H
#define MAP_PREVIEW_H
#include "gba.h"

/* The source previews are packed 102 x 68, row-major, least-significant
 * bit first. GBA Mode 4 stores two pixels per halfword. Paint each pair
 * once, with no division, and leave unmarked pixels unchanged. */
static inline void map_preview_pair(volatile u16 *dst,u32 b,u8 color,u16 both)
{
    if(b==3) *dst=both;
    else if(b==1) *dst=(*dst&0xff00u)|color;
    else if(b==2) *dst=(*dst&0xffu)|((u16)color<<8);
}
static inline void map_preview_102x68(volatile u16 *page,const u8 *bits,
                                    s32 x0,s32 y0,u8 color)
{
    if (!(x0&1) && (u32)x0<=SCREEN_W-102 && (u32)y0<=SCREEN_H-68) {
        u32 pair=0;
        u16 both=(u16)color*257u;
        volatile u16 *row=page+y0*(SCREEN_W/2)+(x0>>1);
        for(s32 y=0;y<68;y++,row+=SCREEN_W/2) {
            s32 x=0;
            // Each row begins on a two-bit boundary, not always a byte.
            while(pair&3u) {
                map_preview_pair(row+x,(bits[pair>>2]>>((pair&3u)*2))&3u,color,both);
                x++;pair++;
            }
            for(;x+4<=51;x+=4,pair+=4) {
                u32 b=bits[pair>>2];
                if(!b)continue; // most of the course thumbnail is empty
                map_preview_pair(row+x,b&3u,color,both);
                map_preview_pair(row+x+1,(b>>2)&3u,color,both);
                map_preview_pair(row+x+2,(b>>4)&3u,color,both);
                map_preview_pair(row+x+3,b>>6,color,both);
            }
            for(;x<51;x++,pair++)
                map_preview_pair(row+x,(bits[pair>>2]>>((pair&3u)*2))&3u,color,both);
        }
        return;
    }
    /* Keep the same clipped behavior for nonstandard placements. */
    for(s32 y=0;y<68;y++) {
        if((u32)(y0+y)>=SCREEN_H)continue;
        for(s32 x=0;x<102;x++) {
            s32 i=y*102+x,px=x0+x;
            if((u32)px>=SCREEN_W || !(bits[i>>3]&(1u<<(i&7))))continue;
            volatile u16 *p=page+(y0+y)*(SCREEN_W/2)+(px>>1);
            *p=(px&1)?((*p&255u)|((u16)color<<8)):((*p&0xff00u)|color);
        }
    }
}
#endif
