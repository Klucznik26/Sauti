#define _POSIX_C_SOURCE 200809L
#include "sauti_mp3_sdl_player.h"
#include "sauti_decoder_rmt.h"
#include "rmt_player_fixture.h"
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <SDL.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

void sauti_rmt_pcm_f32(const int16_t *,float *,size_t);

static void conversion(void) {
    int16_t input[65536];
    float output[65537];
    for (int i=0;i<65536;i++) input[i]=(int16_t)(i-32768);
    sauti_rmt_pcm_f32(input,output,65536);
    for (int i=0;i<65536;i++) assert(output[i]==input[i]/32768.0f);
    for (unsigned n=0;n<32;n++) {
        output[n+1]=2;
        sauti_rmt_pcm_f32(input+1,output+1,n);
        assert(output[n+1]==2);
        for (unsigned i=1;i<=n;i++) assert(output[i]==input[i]/32768.0f);
    }
}

static void module(bool stereo) {
    uint8_t bytes[64];
    size_t size=fixture(bytes,stereo);
    bytes[6+4]=4;
    bytes[6+0x2a]=3;
    if (stereo) bytes[6+0x21]=0x8f;
    const SautiDecoderOps *ops[]={&sauti_decoder_rmt_ops};
    SautiDecoder d;
    assert(!sauti_legacy_decoder_open(&d,ops,1,bytes,size-1));
    assert(sauti_legacy_decoder_open(&d,ops,1,bytes,size));
    unsigned channels=stereo?2:1;
    assert(d.info.channels==channels && d.info.sample_rate==48000);
    Atari8RmtStream *stream=NULL;
    assert(atari8_rmt_stream_open(&stream,bytes,size,0,48000,false)==ATARI8_RMT_OK);
    assert(atari8_rmt_stream_set_cycle_limit(stream,1,100000)==ATARI8_RMT_OK);
    uint64_t frames=0;
    assert(atari8_rmt_stream_length(stream,&frames) && frames==d.info.total_frames && frames>513);
    int16_t raw[513][2];
    float pcm[1026];
    int audible=0,distinct=0;
    for (unsigned pass=0;pass<2;pass++) {
        uint64_t pos=pass?frames/2:0;
        if (pass) {
            assert(!sauti_legacy_decoder_seek(&d,frames+1));
            assert(sauti_legacy_decoder_seek(&d,pos));
            assert(atari8_rmt_stream_seek(stream,pos)==ATARI8_RMT_OK);
        }
        while (pos<frames) {
            size_t got=0,n=frames-pos<513?(size_t)(frames-pos):513;
            assert(sauti_legacy_decoder_read(&d,pcm,513)==n);
            assert(atari8_rmt_stream_read(stream,raw,n,&got)==ATARI8_RMT_OK && got==n);
            for (size_t i=0;i<n;i++) {
                for (unsigned ch=0;ch<channels;ch++) assert(pcm[i*channels+ch]==raw[i][ch]/32768.0f);
                audible|=raw[i][0]!=0;
                distinct|=raw[i][0]!=raw[i][1];
            }
            pos+=n;
        }
        assert(!sauti_legacy_decoder_read(&d,pcm,1));
    }
    assert(audible && (!stereo || distinct));
    atari8_rmt_stream_close(stream);
    sauti_legacy_decoder_close(&d);

    char path[]="/tmp/sauti-rmt-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    FILE *f=fdopen(fd,"wb");
    assert(f && fwrite(bytes,1,size,f)==size && fclose(f)==0);
    SautiMp3SdlPlayer *p=sauti_mp3_sdl_open(path);
    assert(unlink(path)==0);
    assert(p && !strcmp(sauti_mp3_sdl_codec(p),"rmt-experimental"));
    double seconds=frames/48000.0;
    assert(fabs(sauti_mp3_sdl_duration(p)-seconds)<1e-6);
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_pause(p);
    assert(sauti_mp3_sdl_paused(p));
    sauti_mp3_sdl_seek(p,seconds/2);
    assert(fabs(sauti_mp3_sdl_position(p)-seconds/2)<0.00005);
    sauti_mp3_sdl_play(p);
    Uint32 start=SDL_GetTicks();
    while (sauti_mp3_sdl_playing(p) && SDL_GetTicks()-start<5000) {
        sauti_mp3_sdl_pump(p);
        SDL_Delay(2);
    }
    assert(!sauti_mp3_sdl_playing(p) && fabs(sauti_mp3_sdl_position(p)-seconds)<0.00005);
    sauti_mp3_sdl_stop(p);
    assert(!sauti_mp3_sdl_position(p));
    sauti_mp3_sdl_destroy(p);
    printf("PASS RMT%u full PCM, seek and SDL playback, %llu frames\n",channels*4,(unsigned long long)frames);
}
int main(void) {
    conversion();
    assert(SDL_AudioInit("dummy")==0);
    module(false);
    module(true);
    SDL_AudioQuit();
    return 0;
}
