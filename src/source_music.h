#ifndef SOURCE_MUSIC_H
#define SOURCE_MUSIC_H
#include "gba.h"
const char *music_name(s32 index);
s32 music_count(void); s32 music_cue(s32 index); s32 music_selected(void); s32 music_active(void);
void music_play(s32 index); void music_select(s32 index); void music_stop(void); void music_tick(void); void music_set_mute(s32 mute);
s32 music_auto_enabled(void);
void music_set_auto(s32 enabled);
void music_auto_cue(s32 id,s32 loop);
void music_auto_event(s32 id); // restart an automatic one-shot on each event
s32 music_menu_cue(void);
void music_next_menu_source(void);
const char *music_platform(s32 id);
#endif
