#ifndef SAUTI_MP3_SDL_PLAYER_H
#define SAUTI_MP3_SDL_PLAYER_H
/* Linux SDL output adapter; MP3 decoding remains portable. */
#include <stddef.h>
#include "sauti_decoder_rmt.h"
typedef struct SautiMp3SdlPlayer SautiMp3SdlPlayer;
SautiMp3SdlPlayer *sauti_mp3_sdl_open(const char *path);
/* Zero-initialize before use. A failed implicit open may retain a v2
 * image here. Successful map installation consumes it, failure allows retry. */
typedef struct { uint8_t *bytes; size_t size; } SautiPendingRmt;
SautiMp3SdlPlayer *sauti_mp3_sdl_open_or_defer(const char *path,SautiPendingRmt *pending);
SautiMp3SdlPlayer *sauti_mp3_sdl_finish_rmt(SautiPendingRmt *pending,const char *map);
void sauti_mp3_sdl_discard_rmt(SautiPendingRmt *pending);
void sauti_mp3_sdl_destroy(SautiMp3SdlPlayer *p);
void sauti_mp3_sdl_pump(SautiMp3SdlPlayer *p);
void sauti_mp3_sdl_play(SautiMp3SdlPlayer *p);
void sauti_mp3_sdl_pause(SautiMp3SdlPlayer *p);
void sauti_mp3_sdl_stop(SautiMp3SdlPlayer *p);
void sauti_mp3_sdl_seek(SautiMp3SdlPlayer *p,double seconds);
void sauti_mp3_sdl_mute(SautiMp3SdlPlayer *p,int muted);
int sauti_mp3_sdl_playing(const SautiMp3SdlPlayer *p);
int sauti_mp3_sdl_paused(const SautiMp3SdlPlayer *p);
double sauti_mp3_sdl_position(const SautiMp3SdlPlayer *p);
const char *sauti_mp3_sdl_codec(const SautiMp3SdlPlayer *p);
double sauti_mp3_sdl_duration(const SautiMp3SdlPlayer *p);
unsigned sauti_mp3_sdl_subsongs(const SautiMp3SdlPlayer *p,unsigned *selected);
const char *sauti_mp3_sdl_rmt_profile(const SautiMp3SdlPlayer *p);
int sauti_mp3_sdl_next_rmt_profile(SautiMp3SdlPlayer *p);
int sauti_mp3_sdl_select_subsong(SautiMp3SdlPlayer *p,unsigned index);
int sauti_mp3_sdl_set_rmt_map(SautiMp3SdlPlayer *p,const SautiRmtSong *songs,
                              unsigned count,unsigned selected);
int sauti_mp3_sdl_load_rmt_map(SautiMp3SdlPlayer *p,const char *path);
#endif
