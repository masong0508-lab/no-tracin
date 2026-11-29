#ifndef NT_AIRBORNE_PLAY_H
#define NT_AIRBORNE_PLAY_H
#include "gba.h"
#ifdef WITH_AIRBORNE_PREVIEW
#define AIRBORNE_BANK_COUNT 6
void airborne_run(s32 bank);
void airborne_course_map(volatile u16 *page,s32 bank,s32 x0,s32 y0);
#endif
#endif
