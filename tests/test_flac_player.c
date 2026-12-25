#include "sauti_mp3_sdl_player.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>

static int play(const char *path, double duration) {
    SautiMp3SdlPlayer *p = sauti_mp3_sdl_open(path);
    if (!p) return 1;
    int failed = 1;
    if (fabs(sauti_mp3_sdl_duration(p)-duration) > 0.00001) goto done;
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_pause(p);
    if (!sauti_mp3_sdl_paused(p)) goto done;
    sauti_mp3_sdl_seek(p,duration/2);
    if (fabs(sauti_mp3_sdl_position(p)-duration/2) > 0.00005) goto done;
    sauti_mp3_sdl_play(p);
    Uint32 start = SDL_GetTicks();
    while (sauti_mp3_sdl_playing(p) && SDL_GetTicks()-start < 3000) {
        sauti_mp3_sdl_pump(p);
        SDL_Delay(2);
    }
    if (sauti_mp3_sdl_playing(p) || fabs(sauti_mp3_sdl_position(p)-duration) > 0.00005)
        goto done;
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_stop(p);
    failed = sauti_mp3_sdl_position(p) != 0 || sauti_mp3_sdl_playing(p);
done:
    sauti_mp3_sdl_destroy(p);
    printf("%s FLAC player %s\n",failed ? "FAIL" : "PASS",path);
    return failed;
}

int main(void) {
    if (SDL_AudioInit("dummy")) return 1;
    int failed = play("tests/data/flac_mono16.flac",20000.0/32000);
    failed |= play("tests/data/flac_st24.flac",30000.0/48000);
    SDL_AudioQuit();
    return failed;
}
