#define _POSIX_C_SOURCE 200809L
#include "sauti_mp3_sdl_player.h"
#include "aac_mp4_fixture.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static void play(unsigned channels, unsigned frame960, unsigned fragments, unsigned er) {
    Spec sp={0};
    Buf f;
    uint8_t units[240];
    sp.samples=24;
    sp.rate_index=3;
    sp.channel_config=channels;
    sp.frame960=frame960;
    sp.frag=fragments;
    sp.frag_variant=2;
    scalable_units(&sp,units,sizeof units);
    uint8_t repacked[24*24]={0};
    if(er){
        sp.sc_er=1;
        sp.sc_vcb11=er && !(er&1); sp.sc_rvlc=er && er<=8 && ((er-1)&2);
        sp.sc_ep1=er>=9; sp.sc_hcr=sp.sc_ep1?er>=11:er>=5;
        sp.sc_size=er_units(&sp,repacked,0);
        sp.sc_au=repacked;
    }
    build(&f,&sp);
    char path[]="/tmp/sauti-sc-mp4-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    FILE *file=fdopen(fd,"wb");
    assert(file && fwrite(f.b,1,f.n,file)==f.n);
    assert(fclose(file)==0);
    SautiMp3SdlPlayer *p=sauti_mp3_sdl_open(path);
    assert(unlink(path)==0);
    assert(p && !strcmp(sauti_mp3_sdl_codec(p),"aac-native-mp4"));
    double duration=sp.samples*(frame960?960.0:1024.0)/48000.0;
    assert(fabs(sauti_mp3_sdl_duration(p)-duration)<1e-6);
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_pause(p);
    assert(sauti_mp3_sdl_paused(p));
    sauti_mp3_sdl_seek(p,duration*0.75);
    sauti_mp3_sdl_seek(p,duration*0.5);
    assert(fabs(sauti_mp3_sdl_position(p)-duration*0.5)<2.0/48000);
    sauti_mp3_sdl_play(p);
    Uint32 start=SDL_GetTicks();
    while(sauti_mp3_sdl_playing(p) && SDL_GetTicks()-start<3000){
        sauti_mp3_sdl_pump(p);
        SDL_Delay(2);
    }
    assert(!sauti_mp3_sdl_playing(p));
    assert(fabs(sauti_mp3_sdl_position(p)-duration)<1e-6);
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_stop(p);
    assert(!sauti_mp3_sdl_playing(p) && sauti_mp3_sdl_position(p)==0);
    sauti_mp3_sdl_destroy(p);
    printf("PASS SDL %sScalable %u channels %u samples %u fragments\n",
           sc_name(er),channels,frame960?960:1024,fragments);
}

int main(void) {
    assert(SDL_AudioInit("dummy")==0);
    for(unsigned er=0;er<13;er++)for(unsigned channels=1;channels<=2;channels++)
        for(unsigned flag=0;flag<=1;flag++){
            play(channels,flag,0,er);
            play(channels,flag,3,er);
        }
    SDL_AudioQuit();
    return 0;
}
