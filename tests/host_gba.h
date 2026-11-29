/* Host fixtures use the real engine declarations without ARM placement.
 * Keep compiler attributes intact in libc and in the engine itself. */
#ifndef NO_TRACIN_TEST_HOST_GBA_H
#define NO_TRACIN_TEST_HOST_GBA_H
#include "../src/gba.h"
#undef IWRAM_CODE
#define IWRAM_CODE
#undef EWRAM_BSS
#define EWRAM_BSS
#endif
