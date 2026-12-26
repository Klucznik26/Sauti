#define _POSIX_C_SOURCE 200809L
#include "sauti_mp3_sdl_player.h"
#include "sauti_decoder_rmt.h"
#include "rmt_player_fixture.h"
#include "rmt_v2_song_fixture.h"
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

static int cancel_third_poll(void *user) {
    unsigned *calls=user;
    return ++*calls==3;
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
    unsigned calls=0;
    assert(!sauti_rmt_seek_interruptible(&d,frames,cancel_third_poll,&calls));
    assert(calls==3); /* The full comparison below must still begin at frame zero. */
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
    for (unsigned i=0;i<32;++i) sauti_mp3_sdl_seek(p,seconds*(32-i)/32);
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
static void profiles(const uint8_t *bytes,size_t size,bool stereo) {
    const SautiDecoderOps *ops[]={&sauti_decoder_rmt_ops};
    const char *names[]={"default","staggered","staggered-40","staggered-41"};
    const Atari8RmtWriteTiming modes[]={RMT_WRITES_SIMULTANEOUS,RMT_WRITES_STAGGERED,
                                       RMT_WRITES_40,RMT_WRITES_41};
    SautiDecoder d={0};
    assert(!sauti_rmt_profile(&d) && !sauti_rmt_prepare_next_profile(NULL,&d));
    assert(sauti_legacy_decoder_open(&d,ops,1,bytes,size));
    assert(!sauti_rmt_prepare_next_profile(&d,&d));
    unsigned count=stereo?3:4;
    for (unsigned i=0;i<count;i++) {
        assert(!strcmp(sauti_rmt_profile(&d),names[i]));
        SautiDecoder selected={0},changed={0};
        assert(sauti_rmt_prepare(&d,1,&selected));
        assert(!strcmp(sauti_rmt_profile(&selected),names[i]));
        Atari8RmtStream *stream=NULL;
        assert(atari8_rmt_stream_open(&stream,bytes,size,2,48000,false)==ATARI8_RMT_OK);
        assert(atari8_rmt_stream_set_startup(stream,i!=0,i!=0)==ATARI8_RMT_OK);
        assert(atari8_rmt_stream_set_write_timing(stream,modes[i])==ATARI8_RMT_OK);
        for (unsigned pass=0;pass<2;pass++) {
            size_t got;
            int16_t raw[513][2];
            float samples[1026];
            if (pass) {
                assert(sauti_legacy_decoder_seek(&selected,113));
                assert(atari8_rmt_stream_seek(stream,113)==ATARI8_RMT_OK);
            }
            assert(sauti_legacy_decoder_read(&selected,samples,513)==513);
            assert(atari8_rmt_stream_read(stream,raw,513,&got)==ATARI8_RMT_OK && got==513);
            for (size_t j=0;j<got;j++) for (unsigned c=0;c<selected.info.channels;c++)
                assert(samples[j*selected.info.channels+c]==raw[j][c]/32768.0f);
        }
        atari8_rmt_stream_close(stream);
        assert(sauti_rmt_prepare_next_profile(&selected,&changed));
        unsigned song=99;
        assert(sauti_rmt_subsongs(&changed,&song)==2 && song==1);
        assert(changed.info.total_frames==selected.info.total_frames);
        sauti_legacy_decoder_close(&selected);
        sauti_legacy_decoder_close(&d);
        d=changed;
    }
    assert(!strcmp(sauti_rmt_profile(&d),"default"));
    sauti_legacy_decoder_close(&d);
    printf("PASS RMT%u: %u profiles, selection, PCM and seek\n",stereo?8:4,count);
}

static void subsongs(bool stereo) {
    uint8_t bytes[128]={0};
    fixture(bytes,stereo);
    unsigned width=stereo?8:4;
    uint8_t *song=bytes+6+0x2b;
    /* Song zero repeats one line. Song one repeats two lines. */
    memcpy(song+2*width,song,width);
    memcpy(song+3*width,song,width);
    memcpy(song+4*width,song+width,4);
    song[4*width+1]=2;
    song[4*width+2]+=2*width;
    size_t size=6+0x2b+4*width+4;
    bytes[4]=(uint8_t)(size-7);
    bytes[6+4]=4;
    bytes[6+0x2a]=3;
    profiles(bytes,size,stereo);
    const SautiDecoderOps *ops[]={&sauti_decoder_rmt_ops};
    SautiDecoder d,next={0};
    unsigned selected=99;
    assert(sauti_legacy_decoder_open(&d,ops,1,bytes,size));
    assert(sauti_rmt_subsongs(&d,&selected)==2 && selected==0);
    assert(!sauti_rmt_prepare(&d,2,&next) && !next.state);
    assert(sauti_rmt_prepare(&d,1,&next));
    assert(sauti_rmt_subsongs(&next,&selected)==2 && selected==1);
    assert(next.info.total_frames>d.info.total_frames);
    double second=next.info.total_frames/48000.0;
    double first=d.info.total_frames/48000.0;
    sauti_legacy_decoder_close(&d);
    Atari8RmtStream *stream=NULL;
    assert(atari8_rmt_stream_open(&stream,bytes,size,2,48000,false)==ATARI8_RMT_OK);
    assert(atari8_rmt_stream_set_cycle_limit(stream,1,100000)==ATARI8_RMT_OK);
    uint64_t frames=0;
    assert(atari8_rmt_stream_length(stream,&frames) && frames==next.info.total_frames);
    float samples[514];
    int16_t raw[257][2];
    for(uint64_t pos=0;pos<frames;){
        size_t got=0,n=frames-pos<257?(size_t)(frames-pos):257;
        assert(atari8_rmt_stream_read(stream,raw,n,&got)==ATARI8_RMT_OK && got==n);
        assert(sauti_legacy_decoder_read(&next,samples,257)==n);
        for(size_t i=0;i<n;++i)
            for(unsigned c=0;c<next.info.channels;++c)
                assert(samples[i*next.info.channels+c]==raw[i][c]/32768.0f);
        pos+=n;
    }
    assert(!sauti_legacy_decoder_read(&next,samples,1));
    atari8_rmt_stream_close(stream);
    sauti_legacy_decoder_close(&next);

    char path[]="/tmp/sauti-rmt-songs-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    FILE *f=fdopen(fd,"wb");
    assert(f && fwrite(bytes,1,size,f)==size && fclose(f)==0);
    SautiMp3SdlPlayer *p=sauti_mp3_sdl_open(path);
    assert(unlink(path)==0 && p);
    assert(sauti_mp3_sdl_subsongs(p,&selected)==2 && selected==0);
    sauti_mp3_sdl_play(p);
    sauti_mp3_sdl_pause(p);
    sauti_mp3_sdl_seek(p,first/2);
    assert(!sauti_mp3_sdl_select_subsong(p,2));
    assert(fabs(sauti_mp3_sdl_position(p)-first/2)<0.00005);
    assert(sauti_mp3_sdl_select_subsong(p,1));
    assert(sauti_mp3_sdl_paused(p) && !sauti_mp3_sdl_position(p));
    assert(sauti_mp3_sdl_duration(p)==second);
    assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),"default"));
    sauti_mp3_sdl_seek(p,second/2);
    assert(sauti_mp3_sdl_next_rmt_profile(p));
    assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),"staggered"));
    assert(sauti_mp3_sdl_paused(p) && !sauti_mp3_sdl_position(p));
    assert(sauti_mp3_sdl_subsongs(p,&selected)==2 && selected==1);
    sauti_mp3_sdl_play(p);
    assert(sauti_mp3_sdl_select_subsong(p,0));
    assert(sauti_mp3_sdl_playing(p) && !sauti_mp3_sdl_paused(p));
    assert(sauti_mp3_sdl_duration(p)==first);
    assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),"staggered"));
    assert(sauti_mp3_sdl_next_rmt_profile(p) && sauti_mp3_sdl_playing(p));
    assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),"staggered-40"));
    sauti_mp3_sdl_stop(p);
    assert(sauti_mp3_sdl_select_subsong(p,1) && !sauti_mp3_sdl_playing(p));
    uint16_t base=bytes[2]+256u*bytes[3],end=bytes[4]+256u*bytes[5];
    SautiRmtSong map[]={{base,end,2,123},{base,end,0,0},{base,end,255,42}};
    assert(!sauti_mp3_sdl_set_rmt_map(p,NULL,1,0));
    assert(!sauti_mp3_sdl_set_rmt_map(p,map,257,0));
    assert(!sauti_mp3_sdl_set_rmt_map(p,map,3,3));
    assert(!sauti_mp3_sdl_set_rmt_map(p,map,3,2));
    assert(sauti_mp3_sdl_duration(p)==second);
    assert(sauti_mp3_sdl_set_rmt_map(p,map,3,0));
    memset(map,0,sizeof map);
    assert(sauti_mp3_sdl_duration(p)==0.123);
    assert(sauti_mp3_sdl_subsongs(p,&selected)==3 && selected==0);
    assert(!sauti_mp3_sdl_select_subsong(p,2));
    assert(sauti_mp3_sdl_duration(p)==0.123);
    assert(sauti_mp3_sdl_next_rmt_profile(p));
    assert(sauti_mp3_sdl_duration(p)==0.123);
    assert(sauti_mp3_sdl_select_subsong(p,1));
    assert(sauti_mp3_sdl_duration(p)==first);
    assert(sauti_mp3_sdl_select_subsong(p,0));
    assert(sauti_mp3_sdl_duration(p)==0.123);
    char file[]="/tmp/sauti-rmt-map-XXXXXX";
    fd=mkstemp(file);
    assert(fd>=0);
    close(fd);
    const char *bad[]={"-1","","0:2","1x","4294967296","12\r","123\n\n"};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        f=fopen(file,"wb");
        assert(f && fprintf(f,"%04X-%04X:2:50\n%04X-%04X:0:%s",base,end,base,end,bad[i])>0);
        assert(!fclose(f) && !sauti_mp3_sdl_load_rmt_map(p,file));
        assert(sauti_mp3_sdl_duration(p)==0.123);
    }
    f=fopen(file,"wb");
    assert(f && fprintf(f,"rmt.fastplay=156\r\nrmt.tuning.fastclock=00\n%04X-%04X:2:50\r\n%04x-%04x:0:91",base,end,base,end)>0);
    assert(!fclose(f) && sauti_mp3_sdl_load_rmt_map(p,file));
    assert(sauti_mp3_sdl_duration(p)==0.050);
    assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),width==4?"staggered-41":"default"));
    assert(sauti_mp3_sdl_select_subsong(p,1) && sauti_mp3_sdl_duration(p)==0.091);
    const char *profiles[]={"default","staggered","staggered-40","staggered-41"};
    for (unsigned i=0;i<4;i++) {
        f=fopen(file,"wb");
        assert(f && fprintf(f,"profile=%s\r\n%04X-%04X:2:63\r\n%04X-%04X:0:91",
                            profiles[i],base,end,base,end)>0 && !fclose(f));
        if (width==8 && i==3) {
            assert(!sauti_mp3_sdl_load_rmt_map(p,file));
            break;
        }
        assert(sauti_mp3_sdl_load_rmt_map(p,file));
        assert(sauti_mp3_sdl_duration(p)==0.063);
        assert(sauti_mp3_sdl_select_subsong(p,1));
        assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),profiles[i]));
    }
    const char *invalid[]={"","staggered-4","default ","staggered-42","default\nprofile=default","default\rX"};
    for(unsigned i=0;i<sizeof invalid/sizeof *invalid;i++) {
        f=fopen(file,"wb");
        assert(f && fprintf(f,"profile=%s\n%04X-%04X:0:25\n",invalid[i],base,end)>0 && !fclose(f));
        assert(!sauti_mp3_sdl_load_rmt_map(p,file));
        assert(sauti_mp3_sdl_duration(p)==0.091);
        assert(sauti_mp3_sdl_subsongs(p,&selected)==2 && selected==1);
        assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),profiles[width==4?3:2]));
    }
    assert(!unlink(file));
    sauti_mp3_sdl_destroy(p);
    printf("PASS RMT%u subsong selection, duration, full PCM and SDL transport\n",width);
}

static void v2_transport(bool stereo,bool ntsc)
{
    uint8_t bytes[512];
    const unsigned ms[]={36,101,223};
    size_t size=rmt_v2_song_fixture(bytes,stereo?8:4,1,ntsc);
    assert(size);
    /* 1728/48000 rounds down after conversion back to a frame index. */
    size_t pos=0;
    while (pos+8<=size && memcmp(bytes+pos,"0:00.037",8)) ++pos;
    assert(pos+8<=size);
    bytes[pos+7]='6';
    char path[]="/tmp/sauti-rmt-v2-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    FILE *f=fdopen(fd,"wb");
    assert(f && fwrite(bytes,1,size,f)==size && fclose(f)==0);
    SautiMp3SdlPlayer *p=sauti_mp3_sdl_open(path);
    assert(unlink(path)==0 && p);
    unsigned selected=99;
    assert(sauti_mp3_sdl_subsongs(p,&selected)==3 && selected==2);
    assert(sauti_mp3_sdl_duration(p)==ms[2]/1000.0);
    assert(sauti_mp3_sdl_next_rmt_profile(p) && !sauti_mp3_sdl_playing(p));
    assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),"staggered"));
    assert(sauti_mp3_sdl_subsongs(p,&selected)==3 && selected==2);
    assert(sauti_mp3_sdl_next_rmt_profile(p));
    assert(!strcmp(sauti_mp3_sdl_rmt_profile(p),"default"));
    for (unsigned song=0;song<3;++song) {
        assert(sauti_mp3_sdl_select_subsong(p,song));
        assert(sauti_mp3_sdl_subsongs(p,&selected)==3 && selected==song);
        double duration=ms[song]/1000.0;
        assert(sauti_mp3_sdl_duration(p)==duration);
        sauti_mp3_sdl_seek(p,duration);
        assert(sauti_mp3_sdl_position(p)==duration);
        sauti_mp3_sdl_seek(p,0.01);
        sauti_mp3_sdl_seek(p,NAN);
        sauti_mp3_sdl_seek(p,INFINITY);
        assert(sauti_mp3_sdl_position(p)==0.01);
        sauti_mp3_sdl_seek(p,1.0);
        assert(sauti_mp3_sdl_position(p)==duration);
        sauti_mp3_sdl_stop(p);
        assert(!sauti_mp3_sdl_position(p));
        /* Stop/join must allow the next request on the same player. */
        sauti_mp3_sdl_seek(p,0.01);
        sauti_mp3_sdl_play(p);
        Uint32 start=SDL_GetTicks();
        while (sauti_mp3_sdl_playing(p) && SDL_GetTicks()-start<5000) {
            sauti_mp3_sdl_pump(p);
            SDL_Delay(2);
        }
        assert(!sauti_mp3_sdl_playing(p) && sauti_mp3_sdl_position(p)==duration);
    }
    uint16_t end=bytes[4]+256u*bytes[5];
    SautiRmtSong map[]={{0x4000,end,4,0},{0x4000,end,0,67},{0x4000,end,2,0}};
    assert(!sauti_mp3_sdl_set_rmt_map(p,map,2,0));
    assert(sauti_mp3_sdl_subsongs(p,&selected)==3 && selected==2);
    assert(sauti_mp3_sdl_set_rmt_map(p,map,3,0));
    assert(sauti_mp3_sdl_duration(p)==0.036);
    assert(sauti_mp3_sdl_select_subsong(p,1));
    assert(sauti_mp3_sdl_next_rmt_profile(p));
    assert(sauti_mp3_sdl_duration(p)==0.067);
    assert(sauti_mp3_sdl_select_subsong(p,2));
    assert(sauti_mp3_sdl_duration(p)==0.223);
    sauti_mp3_sdl_destroy(p);
    printf("PASS RMT%u v2 %s: DEFSONG, TIME and exact EOF seek\n",stereo?8:4,ntsc?"NTSC":"PAL");
}

static void long_seek(void) {
    uint8_t bytes[512];
    size_t size=rmt_v2_song_fixture(bytes,8,1,1);
    size_t pos=0;
    while (pos+8<=size && memcmp(bytes+pos,"0:00.223",8)) ++pos;
    assert(pos+8<=size);
    memcpy(bytes+pos,"9:00.000",8);
    char path[]="/tmp/sauti-rmt-long-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    FILE *f=fdopen(fd,"wb");
    assert(f && fwrite(bytes,1,size,f)==size && fclose(f)==0);
    SautiMp3SdlPlayer *p=sauti_mp3_sdl_open(path);
    assert(unlink(path)==0 && p && sauti_mp3_sdl_duration(p)==540.0);
    for (unsigned action=0;action<4;++action) {
        sauti_mp3_sdl_seek(p,539.0);
        SDL_Delay(30);
        Uint32 start=SDL_GetTicks();
        if (action==0) {
            sauti_mp3_sdl_seek(p,0.01);
            sauti_mp3_sdl_play(p);
            while (sauti_mp3_sdl_position(p)<=0.01 && SDL_GetTicks()-start<5000) {
                sauti_mp3_sdl_pump(p);
                SDL_Delay(2);
            }
            assert(sauti_mp3_sdl_position(p)>0.01 && sauti_mp3_sdl_position(p)<6.0);
            sauti_mp3_sdl_stop(p);
        } else if (action==1) {
            sauti_mp3_sdl_stop(p);
            assert(!sauti_mp3_sdl_position(p));
        } else if (action==2) {
            assert(sauti_mp3_sdl_select_subsong(p,0));
            assert(sauti_mp3_sdl_duration(p)==0.037 && !sauti_mp3_sdl_position(p));
            assert(sauti_mp3_sdl_select_subsong(p,2));
        } else sauti_mp3_sdl_destroy(p);
        assert(SDL_GetTicks()-start<5000);
    }
    puts("PASS RMT8 NTSC 539s pending seek: replace, stop, switch and destroy");
}

static void pending_map(unsigned channels,int ntsc)
{
    uint8_t bytes[512];
    size_t size=rmt_v2_needs_map_fixture(bytes,channels,ntsc);
    unsigned last=bytes[4]+256u*bytes[5];
    char path[]="/tmp/sauti-rmt-needs-map-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    FILE *f=fdopen(fd,"wb");
    assert(f && fwrite(bytes,1,size,f)==size && !fclose(f));
    SautiPendingRmt pending={0};
    assert(!sauti_mp3_sdl_open_or_defer(path,&pending));
    assert(pending.size==size && !memcmp(pending.bytes,bytes,size));
    sauti_mp3_sdl_discard_rmt(&pending);
    assert(!pending.bytes && !pending.size);
    assert(!sauti_mp3_sdl_open_or_defer(path,&pending));
    assert(!unlink(path));
    /* Replace the input on disk. A retry must still use the original bytes. */
    f=fopen(path,"wx");
    assert(f && fprintf(f,"4000-%04X:0:0\n",last)>0 && !fclose(f));
    assert(!sauti_mp3_sdl_finish_rmt(&pending,path));
    assert(pending.size==size && !memcmp(pending.bytes,bytes,size));
    f=fopen(path,"a");
    assert(f && fprintf(f,"4000-%04X:2:0\n4000-%04X:4:0\n",last,last)>0 && !fclose(f));
    SautiMp3SdlPlayer *p=sauti_mp3_sdl_finish_rmt(&pending,path);
    assert(p && !pending.bytes && !pending.size && !unlink(path));
    assert(!sauti_mp3_sdl_finish_rmt(&pending,path));
    assert(sauti_mp3_sdl_duration(p)==0.037 && !sauti_mp3_sdl_playing(p));
    assert(sauti_mp3_sdl_select_subsong(p,2));
    assert(sauti_mp3_sdl_duration(p)==0.223);
    sauti_mp3_sdl_destroy(p);
    puts("PASS RMT v2 pending image, discard, retry and TIME");
}

int main(void) {
    conversion();
    assert(SDL_AudioInit("dummy")==0);
    module(false);
    module(true);
    subsongs(false);
    subsongs(true);
    for (unsigned i=0;i<4;++i) v2_transport((i&1)!=0,(i&2)!=0);
    for (unsigned i=0;i<4;i++) pending_map(i&1?8:4,i>>1);
    long_seek();
    SDL_AudioQuit();
    return 0;
}
