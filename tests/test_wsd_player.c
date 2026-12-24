#define _POSIX_C_SOURCE 200809L
#include "sauti_mp3_sdl_player.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <math.h>

int main(void) {
    char path[] = "/tmp/sauti-wsd-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) return 1;
    unsigned char header[2048] = {'1','b','i','t'};
    header[37] = 0x2b;
    header[38] = 0x11;
    header[44] = 2;
    /* Two hours of stereo DSD64 cross the 4 GiB byte boundary. */
    int fail = 1;
    SautiMp3SdlPlayer *p = NULL;
    if (write(fd,header,sizeof header) != sizeof header ||
        ftruncate(fd,2048 + INT64_C(7200)*705600)) goto done;
    if (SDL_AudioInit("dummy")) goto done;
    p = sauti_mp3_sdl_open(path);
    if (!p || sauti_mp3_sdl_duration(p) != 7200.0) goto done;
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_pause(p);
    if (!sauti_mp3_sdl_paused(p)) goto done;
    sauti_mp3_sdl_seek(p,7199.875);
    if (fabs(sauti_mp3_sdl_position(p)-7199.875) > 0.00002) goto done;
    sauti_mp3_sdl_play(p);
    Uint32 start = SDL_GetTicks();
    while (sauti_mp3_sdl_playing(p) && SDL_GetTicks()-start < 3000) {
        sauti_mp3_sdl_pump(p);
        SDL_Delay(2);
    }
    if (sauti_mp3_sdl_playing(p) || sauti_mp3_sdl_position(p) != 7200.0) goto done;
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_stop(p);
    if (sauti_mp3_sdl_position(p) != 0 || sauti_mp3_sdl_playing(p)) goto done;
    fail = 0;
done:
    sauti_mp3_sdl_destroy(p);
    SDL_AudioQuit();
    close(fd);
    unlink(path);
    if (!fail) puts("PASS WSD player");
    return fail;
}
