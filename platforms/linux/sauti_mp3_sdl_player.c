#include <math.h>
#include "sauti_mp3_sdl_player.h"
#include "sauti_decoder.h"
#include "sauti_decoder_mp3.h"
#include "sauti_decoder_vorbis.h"
#include "sauti_decoder_wav.h"
#include "sauti_decoder_voc.h"
#include "sauti_decoder_aiff.h"
#include "sauti_decoder_ffmpeg.h"
#include "sauti_decoder_aac_native.h"
#include "sauti_decoder_rmt.h"
#include "sauti_decoder_midi.h"
#include "sauti_decoder_opus.h"
#include "sauti_decoder_flac.h"
#include "sauti_decoder_wavpack.h"
#include "sauti_decoder_avr.h"
#include "sauti_wsd_file.h"
#include "sauti_decoder_dvsm.h"
#include "sauti_decoder_dtm.h"
#ifdef SAUTI_HAVE_ATARIAUDIO
#include "sauti_decoder_sndh.h"
#endif
#include "sauti_decoder_ym.h"
#include "sauti_ym_archive.h"
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <limits.h>
#include <string.h>

struct SautiMp3SdlPlayer {
    uint8_t *bytes;
    SautiDecoder decoder;
    SautiYm2Sample ym2_bank[128];
    uint8_t *ym2_owned[128];
    SDL_AudioDeviceID device;
    uint64_t submitted,loop_start;
    int has_loop;
    int active,paused,ended,muted,diagnosed;
    SDL_mutex *seek_mutex;
    SDL_Thread *seek_thread;
    SDL_atomic_t seek_busy;
    uint64_t seek_request;
    int seek_pending,seek_stopping;
};
static int cancel_rmt_seek(void *userdata){
    SautiMp3SdlPlayer *p=userdata;
    SDL_LockMutex(p->seek_mutex);
    int cancel=p->seek_pending || p->seek_stopping;
    SDL_UnlockMutex(p->seek_mutex);
    return cancel;
}
/* Rebuild AAC and RMT history off the SDL event thread.
 * The worker owns decoder state while seek_busy is set;
 * pump() never reads it concurrently. New slider positions coalesce
 * to the newest requested frame, without launching parallel decoders. */
static int decoder_seek_worker(void *userdata){
    SautiMp3SdlPlayer *p=userdata;
    for(;;){
        SDL_LockMutex(p->seek_mutex);
        if(!p->seek_pending){
            SDL_AtomicSet(&p->seek_busy,0);
            SDL_UnlockMutex(p->seek_mutex);
            return 0;
        }
        const uint64_t frame=p->seek_request;
        p->seek_pending=0;
        SDL_UnlockMutex(p->seek_mutex);
        const int ok=p->decoder.ops==&sauti_decoder_rmt_ops
            ? sauti_rmt_seek_interruptible(&p->decoder,frame,cancel_rmt_seek,p)
            : sauti_legacy_decoder_seek(&p->decoder,frame);
        SDL_LockMutex(p->seek_mutex);
        if(p->seek_stopping){
            SDL_AtomicSet(&p->seek_busy,0);
            SDL_UnlockMutex(p->seek_mutex);
            return 0;
        }
        if(p->seek_pending){
            /* Slider was moved again while this seek was running.
             * Keep the old audio queued until the final target is ready. */
            SDL_UnlockMutex(p->seek_mutex);
            continue;
        }
        if(ok){
            /* Atomically switch from old queued PCM to the prepared target.
             * Clearing at request time caused 0.5-1 s of silence. */
            SDL_ClearQueuedAudio(p->device);
            p->submitted=frame;
            p->ended=0;
            p->diagnosed=0;
        }else{
            p->ended=1;
            fprintf(stderr,"Sauti PCM: failed to seek to frame %llu\n",
                    (unsigned long long)frame);
        }
        SDL_AtomicSet(&p->seek_busy,0);
        SDL_UnlockMutex(p->seek_mutex);
        return 0;
    }
}
static void decoder_seek_join(SautiMp3SdlPlayer *p){
    if(!p->seek_mutex)return;
    /* Stop only after any active worker has finished using decoder
     * and the incoming compressed-data buffer. */
    SDL_LockMutex(p->seek_mutex);
    p->seek_pending=0;
    p->seek_stopping=1;
    SDL_UnlockMutex(p->seek_mutex);
    if(p->seek_thread){
        SDL_WaitThread(p->seek_thread,NULL);
        p->seek_thread=NULL;
    }
    p->seek_stopping=0;
}
/* Optional unsigned PCM8 bank, supplied by the user, not bundled.
 * Filename scheme: SAUTI_YM2_BANK_DIR/<index>.raw (0..127).
 * Limit every sample to 1 MiB. The SDL player owns every allocation. */
static int load_ym2_bank(SautiMp3SdlPlayer *p,const char *directory){
    if(!directory || !*directory)return 0;
    size_t loaded=0;
    for(unsigned id=0;id<128;id++){
        char filename[4096];
        int n=snprintf(filename,sizeof(filename),"%s/%u.raw",directory,id);
        if(n<0 || (size_t)n>=sizeof(filename))return -1;
        FILE *f=fopen(filename,"rb");
        if(!f)continue;
        if(fseek(f,0,SEEK_END)!=0){fclose(f);return -1;}
        long size=ftell(f);
        if(size<=0 || size>1048576L || fseek(f,0,SEEK_SET)!=0){
            fclose(f);return -1;
        }
        uint8_t *data=malloc((size_t)size);
        if(!data){fclose(f);return -1;}
        size_t got=fread(data,1,(size_t)size,f);
        fclose(f);
        if(got!=(size_t)size){free(data);return -1;}
        p->ym2_owned[id]=data;
        p->ym2_bank[id].data=data;
        p->ym2_bank[id].size=(uint32_t)size;
        loaded++;
    }
    if(!loaded)return 0;
    return sauti_decoder_ym2_set_bank(&p->decoder,p->ym2_bank,128)
        ? (int)loaded : -1;
}
static uint64_t queued_frames(const SautiMp3SdlPlayer *p){
    return SDL_GetQueuedAudioSize(p->device)/(sizeof(float)*p->decoder.info.channels);
}
static SautiMp3SdlPlayer *configure_output(SautiMp3SdlPlayer *p);

void sauti_mp3_sdl_discard_rmt(SautiPendingRmt *pending){
    if(!pending)return;
    free(pending->bytes);
    *pending=(SautiPendingRmt){0};
}

SautiMp3SdlPlayer *sauti_mp3_sdl_open(const char *path){
    return sauti_mp3_sdl_open_or_defer(path,NULL);
}

SautiMp3SdlPlayer *sauti_mp3_sdl_open_or_defer(const char *path,SautiPendingRmt *pending){
    sauti_mp3_sdl_discard_rmt(pending);
    FILE *f=fopen(path,"rb");
    if(!f)return NULL;
    if(fseek(f,0,SEEK_END)!=0){fclose(f);return NULL;}
    long size=ftell(f);
    if(size<=0 || fseek(f,0,SEEK_SET)!=0){fclose(f);return NULL;}
    SautiMp3SdlPlayer *p=calloc(1,sizeof(*p));
    if(!p){fclose(f);return NULL;}
    uint8_t prefix[45];
    size_t prefix_len=fread(prefix,1,sizeof prefix,f);
    if(fseek(f,0,SEEK_SET)){fclose(f);free(p);return NULL;}
    if(sauti_decoder_wsd_ops.probe(prefix,prefix_len)){
        if(!wf_open(&p->decoder,f,size)){fclose(f);free(p);return NULL;}
        return configure_output(p);
    }
    p->bytes=malloc((size_t)size);
    if(!p->bytes){fclose(f);free(p);return NULL;}
    size_t len=fread(p->bytes,1,(size_t)size,f);
    fclose(f);
    /* Validate the on-disk read before replacing the compressed buffer.
     * Once LHA is unpacked, len is intentionally different from size. */
    if(len!=(size_t)size){
        fprintf(stderr,"Sauti: incomplete file read: %s\n",path);
        sauti_mp3_sdl_destroy(p);return NULL;
    }
    {
        uint8_t *raw=NULL;
        size_t raw_size=0;
        int unpack=sauti_ym_unpack_lha(p->bytes,len,&raw,&raw_size);
        if(unpack<0){
            fprintf(stderr,"Sauti: LHA YM archive unsupported or invalid: %s\n",path);
            sauti_mp3_sdl_destroy(p);return NULL;
        }
        if(unpack==1){
            free(p->bytes);p->bytes=raw;len=raw_size;
            fprintf(stderr,"Sauti: unpacked LHA YM in memory: %zu bytes\n",len);
        }
    }
    const SautiDecoderOps *decoders[]={
#ifdef SAUTI_HAVE_ATARIAUDIO
        &sauti_decoder_sndh_ops,
#endif
        &sauti_decoder_rmt_ops,&sauti_decoder_wav_ops,&sauti_decoder_voc_ops,&sauti_decoder_aiff_ops,&sauti_decoder_aac_native_ops,&sauti_decoder_aac_mono_native_ops,&sauti_decoder_aac_multi_native_ops,&sauti_decoder_aac_he_native_ops,&sauti_decoder_aac_he_cpe_native_ops,&sauti_decoder_aac_mp4_native_ops,&sauti_decoder_aac_latm_native_ops,&sauti_decoder_aac_adif_native_ops,&sauti_decoder_aac_ops,&sauti_decoder_alac_ops,&sauti_decoder_webm_ops,&sauti_decoder_opus_ops,&sauti_decoder_vorbis_ops,&sauti_decoder_midi_ops,&sauti_decoder_flac_ops,&sauti_decoder_wavpack_ops,&sauti_decoder_avr_ops,&sauti_decoder_dvsm_ops,&sauti_decoder_dtm_ops,&sauti_decoder_ym_ops,&sauti_decoder_mp3_ops};
    if(!sauti_legacy_decoder_open(&p->decoder,decoders,sizeof(decoders)/sizeof(decoders[0]),p->bytes,len)){
        if(pending && sauti_rmt_needs_map(p->bytes,len)){
            *pending=(SautiPendingRmt){p->bytes,len};
            p->bytes=NULL;
        }
        sauti_mp3_sdl_destroy(p);return NULL;
    }
    /* Only YM2 with actual Mad Max triggers needs an external PCM8 bank. */
    if(p->decoder.ops==&sauti_decoder_ym_ops && len>=18u &&
       memcmp(p->bytes,"YM2!",4)==0 && (len-4u)%14u==0u){
        size_t frames=(len-4u)/14u, triggers=0, missing=0;
        const uint8_t *r10=p->bytes+4u+10u*frames;
        const uint8_t *r12=p->bytes+4u+12u*frames;
        unsigned char required[128]={0};
        for(size_t i=0;i<frames;i++)
            if((r10[i]&0x80u) && r12[i]){
                required[r10[i]&0x7fu]=1;
                triggers++;
            }
        if(triggers){
            int loaded=load_ym2_bank(p,getenv("SAUTI_YM2_BANK_DIR"));
            if(loaded<0){
                fprintf(stderr,"Sauti YM2: failed to load external PCM8 bank; "
                               "check SAUTI_YM2_BANK_DIR and sample sizes.\n");
                sauti_mp3_sdl_destroy(p);return NULL;
            }
            for(unsigned id=0;id<128;id++)
                if(required[id] && !p->ym2_bank[id].data)missing++;
            if(missing)
                fprintf(stderr,"Sauti YM2: %zu Mad Max event(s), "
                               "%zu missing sample ID(s); percussion incomplete.\n",
                        triggers,missing);
            else
                fprintf(stderr,"Sauti YM2: external sample bank ready "
                               "(%d loaded, %zu trigger(s)).\n",loaded,triggers);
        }
    }
    p->has_loop=sauti_decoder_ym_loop_start(&p->decoder,&p->loop_start);
    return configure_output(p);
}

static SautiMp3SdlPlayer *configure_output(SautiMp3SdlPlayer *p){
    /* This SDL adapter currently queues mono/stereo interleaved PCM only. */
    if(p->decoder.info.channels<1 || p->decoder.info.channels>2){
        sauti_mp3_sdl_destroy(p);return NULL;
    }
    SDL_AudioSpec want={0},obtained={0};
    want.freq=(int)p->decoder.info.sample_rate;
    want.channels=(Uint8)p->decoder.info.channels;
    want.samples=2048;
    want.format=AUDIO_F32SYS;
    p->device=SDL_OpenAudioDevice(NULL,0,&want,&obtained,0);
    if(!p->device){sauti_mp3_sdl_destroy(p);return NULL;}
    if(obtained.format!=AUDIO_F32SYS || obtained.freq!=want.freq || obtained.channels!=want.channels){
        fprintf(stderr,"Sauti PCM: unexpected SDL device format; rejecting mismatched audio output\n");
        sauti_mp3_sdl_destroy(p);return NULL;
    }
    fprintf(stderr,"Sauti PCM output: SDL AUDIO_F32SYS, %d Hz, %u ch\n",obtained.freq,(unsigned)obtained.channels);
    fprintf(stderr,"Sauti PCM: codec=%s, %u Hz, %u ch, %.2f s, device=%u, muted=%d\n",
            p->decoder.ops->name,p->decoder.info.sample_rate,p->decoder.info.channels,
            sauti_mp3_sdl_duration(p),(unsigned)p->device,p->muted);
    /* AAC and RMT rebuild decoder history on seek. Keep that work off the UI thread. */
    if(p->decoder.ops==&sauti_decoder_rmt_ops ||
       p->decoder.ops==&sauti_decoder_aac_native_ops ||
       p->decoder.ops==&sauti_decoder_aac_mono_native_ops ||
       p->decoder.ops==&sauti_decoder_aac_multi_native_ops ||
       p->decoder.ops==&sauti_decoder_aac_he_native_ops ||
       p->decoder.ops==&sauti_decoder_aac_he_cpe_native_ops ||
       p->decoder.ops==&sauti_decoder_aac_mp4_native_ops ||
       p->decoder.ops==&sauti_decoder_aac_latm_native_ops ||
       p->decoder.ops==&sauti_decoder_aac_adif_native_ops){
        p->seek_mutex=SDL_CreateMutex();
        if(!p->seek_mutex){
            fprintf(stderr,"Sauti PCM: failed to create seek mutex\n");
            sauti_mp3_sdl_destroy(p);return NULL;
        }
        SDL_AtomicSet(&p->seek_busy,0);
    }
    SDL_PauseAudioDevice(p->device,1);
    return p;
}
void sauti_mp3_sdl_destroy(SautiMp3SdlPlayer *p){
    if(!p)return;
    decoder_seek_join(p);
    if(p->seek_mutex)SDL_DestroyMutex(p->seek_mutex);
    if(p->device)SDL_CloseAudioDevice(p->device);
    sauti_legacy_decoder_close(&p->decoder);
    for(unsigned id=0;id<128;id++)free(p->ym2_owned[id]);
    free(p->bytes);
    free(p);
}
void sauti_mp3_sdl_pump(SautiMp3SdlPlayer *p){
    if(!p || !p->active || p->paused)return;
    if(p->seek_mutex && SDL_AtomicGet(&p->seek_busy))return;
    if(p->ended){
        if(queued_frames(p)==0){
            p->active=0;
            SDL_PauseAudioDevice(p->device,1);
        }
        return;
    }
    /* A two-second safety buffer keeps the current song audible while
     * a seek worker reconstructs history for a distant target. */
    const uint64_t limit=(uint64_t)p->decoder.info.sample_rate*
                         (p->seek_mutex?2u:1u)/ (p->seek_mutex?1u:2u);
    float pcm[4096];
    /* A slow RMT renderer can fall behind a running audio device. Yield
     * to the UI after a block once the time slice expires, even when the
     * queue never reaches its target. The next pump resumes filling it. */
    const int rmt=p->decoder.ops==&sauti_decoder_rmt_ops;
    Uint32 start=rmt?SDL_GetTicks():0;
    while(queued_frames(p)<limit){
        size_t frames=sauti_legacy_decoder_read(&p->decoder,pcm,
                                         4096/p->decoder.info.channels);
        if(!frames){
            if(p->has_loop && sauti_legacy_decoder_seek(&p->decoder,p->loop_start)){
                /* The first traversal plays the intro, later ones loop. */
                frames=sauti_legacy_decoder_read(&p->decoder,pcm,
                                          4096/p->decoder.info.channels);
            }
            if(!frames){p->ended=1;break;}
        }
        size_t count=frames*p->decoder.info.channels;
        if(!p->diagnosed){
            float peak=0.0f;
            for(size_t i=0;i<count;++i){
                float a=pcm[i]<0.0f?-pcm[i]:pcm[i];
                if(a>peak)peak=a;
            }
            fprintf(stderr,"Sauti PCM first block: frames=%zu, peak=%.6f, muted=%d\n",frames,(double)peak,p->muted);
            p->diagnosed=1;
        }
        if(p->muted)memset(pcm,0,count*sizeof(float));
        if(SDL_QueueAudio(p->device,pcm,(Uint32)(count*sizeof(float)))!=0){
            p->ended=1;
            fprintf(stderr,"Sauti MP3 PCM queue: %s\n",SDL_GetError());
            break;
        }
        p->submitted+=frames;
        if(rmt && SDL_GetTicks()-start>=16)break;
    }
    if(p->ended && queued_frames(p)==0){
        p->active=0;
        SDL_PauseAudioDevice(p->device,1);
    }
}
void sauti_mp3_sdl_play(SautiMp3SdlPlayer *p){
    if(!p)return;
    if(!p->active && (!p->seek_mutex || !SDL_AtomicGet(&p->seek_busy)) && p->ended){
        sauti_legacy_decoder_seek(&p->decoder,0);
        p->submitted=0;p->ended=0;
    }
    fprintf(stderr,"Sauti PCM: PLAY requested, codec=%s, device=%u, queued=%u bytes\n",
            p->decoder.ops->name,(unsigned)p->device,
            (unsigned)SDL_GetQueuedAudioSize(p->device));
    p->active=1;p->paused=0;
    sauti_mp3_sdl_pump(p);
    SDL_PauseAudioDevice(p->device,0);
    fprintf(stderr,"Sauti PCM: PLAY running, queued=%u bytes, status=%d\n",
            (unsigned)SDL_GetQueuedAudioSize(p->device),
            (int)SDL_GetAudioDeviceStatus(p->device));
}
void sauti_mp3_sdl_pause(SautiMp3SdlPlayer *p){
    if(!p || !p->active)return;
    p->paused=1;
    SDL_PauseAudioDevice(p->device,1);
}
void sauti_mp3_sdl_stop(SautiMp3SdlPlayer *p){
    if(!p)return;
    decoder_seek_join(p);
    SDL_PauseAudioDevice(p->device,1);
    SDL_ClearQueuedAudio(p->device);
    sauti_legacy_decoder_seek(&p->decoder,0);
    p->submitted=0;p->active=0;p->paused=0;p->ended=0;p->diagnosed=0;
}
void sauti_mp3_sdl_seek(SautiMp3SdlPlayer *p,double sec){
    if(!p || !isfinite(sec) || sec<0.0)return;
    double total=sauti_mp3_sdl_duration(p);
    /* The duration in seconds can round down by one frame at EOF. */
    uint64_t frame=sec>=total ? p->decoder.info.total_frames :
        (uint64_t)(sec*p->decoder.info.sample_rate);
    if(p->seek_mutex){
        SDL_LockMutex(p->seek_mutex);
        p->seek_request=frame;
        p->seek_pending=1;
        if(!SDL_AtomicGet(&p->seek_busy)){
            /* Previous thread has already exited: join without blocking
             * on a live seek, then create the next worker. */
            if(p->seek_thread){
                SDL_Thread *previous=p->seek_thread;
                p->seek_thread=NULL;
                SDL_UnlockMutex(p->seek_mutex);
                SDL_WaitThread(previous,NULL);
                SDL_LockMutex(p->seek_mutex);
            }
            SDL_AtomicSet(&p->seek_busy,1);
            p->seek_thread=SDL_CreateThread(decoder_seek_worker,
                                              "sauti-pcm-seek",p);
            if(!p->seek_thread){
                p->seek_pending=0;
                SDL_AtomicSet(&p->seek_busy,0);
                fprintf(stderr,"Sauti PCM: failed to create seek thread\n");
            }
        }
        SDL_UnlockMutex(p->seek_mutex);
        return;
    }
    SDL_ClearQueuedAudio(p->device);
    if(sauti_legacy_decoder_seek(&p->decoder,frame)){
        p->submitted=frame;p->ended=0;
        if(p->active && !p->paused)sauti_mp3_sdl_pump(p);
    }
}
void sauti_mp3_sdl_mute(SautiMp3SdlPlayer *p,int muted){
    if(p)p->muted=muted!=0;
}
int sauti_mp3_sdl_playing(const SautiMp3SdlPlayer *p){
    return p && p->active;
}
int sauti_mp3_sdl_paused(const SautiMp3SdlPlayer *p){
    return p && p->active && p->paused;
}
double sauti_mp3_sdl_position(const SautiMp3SdlPlayer *p){
    if(!p)return 0.0;
    uint64_t queued,submitted;
    if(p->seek_mutex){
        /* The SDL timeline must display the user's requested position
         * throughout an async seek, not the old PCM still playing while
         * the worker reconstructs history. Lock also synchronizes the
         * worker's update of submitted and SDL queue handoff. */
        SDL_LockMutex(p->seek_mutex);
        if(SDL_AtomicGet((SDL_atomic_t *)&p->seek_busy)){
            const uint64_t requested=p->seek_request;
            SDL_UnlockMutex(p->seek_mutex);
            return (double)requested/p->decoder.info.sample_rate;
        }
        queued=queued_frames(p);
        submitted=p->submitted;
        SDL_UnlockMutex(p->seek_mutex);
    }else{
        queued=queued_frames(p);
        submitted=p->submitted;
    }
    uint64_t consumed=submitted>queued?submitted-queued:0;
    if(p->has_loop && consumed>=p->decoder.info.total_frames){
        uint64_t span=p->decoder.info.total_frames-p->loop_start;
        consumed=p->loop_start+(consumed-p->decoder.info.total_frames)%span;
    }
    return (double)consumed/p->decoder.info.sample_rate;
}
double sauti_mp3_sdl_duration(const SautiMp3SdlPlayer *p){
    if(!p)return 0.0;
    return (double)p->decoder.info.total_frames/p->decoder.info.sample_rate;
}

const char *sauti_mp3_sdl_codec(const SautiMp3SdlPlayer *p){
    return p && p->decoder.ops ? p->decoder.ops->name : NULL;
}

unsigned sauti_mp3_sdl_subsongs(const SautiMp3SdlPlayer *p,unsigned *selected){
    return p?sauti_rmt_subsongs(&p->decoder,selected):0;
}
const char *sauti_mp3_sdl_rmt_profile(const SautiMp3SdlPlayer *p){
    return p?sauti_rmt_profile(&p->decoder):NULL;
}
static int install_rmt_stream(SautiMp3SdlPlayer *p,SautiDecoder next){
    /* Preparation succeeded. Join before releasing the old stream. */
    decoder_seek_join(p);
    SDL_ClearQueuedAudio(p->device);
    sauti_legacy_decoder_close(&p->decoder);
    p->decoder=next;
    p->submitted=0;
    p->ended=p->diagnosed=0;
    sauti_mp3_sdl_pump(p);
    return 1;
}

int sauti_mp3_sdl_select_subsong(SautiMp3SdlPlayer *p,unsigned index){
    SautiDecoder next={0};
    return p && sauti_rmt_prepare(&p->decoder,index,&next) && install_rmt_stream(p,next);
}
int sauti_mp3_sdl_next_rmt_profile(SautiMp3SdlPlayer *p){
    SautiDecoder next={0};
    return p && sauti_rmt_prepare_next_profile(&p->decoder,&next) && install_rmt_stream(p,next);
}
int sauti_mp3_sdl_set_rmt_map(SautiMp3SdlPlayer *p,const SautiRmtSong *songs,
                              unsigned count,unsigned selected){
    SautiDecoder next={0};
    return p && sauti_rmt_prepare_map(&p->decoder,songs,count,selected,&next) &&
           install_rmt_stream(p,next);
}

/* Explicitly dropped RMT map. Never search the music directory or guess
 * boundaries from strings inside a module. One AAAA-BBBB:line:ms per row. */
static int map_number(const char **cursor,unsigned base,unsigned digits,unsigned limit,
                      unsigned *value){
    const char *s=*cursor;
    unsigned n=0,v=0;
    while(n<digits){
        unsigned c=(unsigned char)s[n];
        if(c>='0' && c<='9')c-='0';
        else if(c>='A' && c<='F')c=c-'A'+10;
        else if(c>='a' && c<='f')c=c-'a'+10;
        else break;
        if(c>=base || v>(limit-c)/base)return 0;
        v=v*base+c;
        n++;
    }
    if(!n || (base==16 && n!=digits))return 0;
    *cursor=s+n;
    *value=v;
    return 1;
}

static unsigned read_rmt_map(const char *path,SautiRmtSong songs[256]){
    if(!path)return 0;
    int fd=open(path,O_RDONLY|O_NONBLOCK|O_NOCTTY);
    if(fd<0)return 0;
    struct stat st;
    char data[256*26+1];
    size_t used=0;
    if(fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size<=0 ||
       (uint64_t)st.st_size>=sizeof data){close(fd);return 0;}
    while(used<sizeof data){
        ssize_t got=read(fd,data+used,sizeof data-used);
        if(got<0){close(fd);return 0;}
        if(!got)break;
        used+=(size_t)got;
    }
    close(fd);
    if(used!=(size_t)st.st_size || memchr(data,0,used))return 0;
    data[used]=0;
    unsigned count=0;
    const char *s=data;
    while(*s){
        unsigned a,b,line,ms;
        if(count==256 || !map_number(&s,16,4,65535,&a) || *s++!='-' ||
           !map_number(&s,16,4,65535,&b) || a>b || b-a<15 || *s++!=':' ||
           !map_number(&s,10,3,255,&line) || *s++!=':' ||
           !map_number(&s,10,10,UINT32_MAX,&ms))return 0;
        if(*s=='\r' && s[1]=='\n')s++;
        if(*s && *s++!='\n')return 0;
        songs[count++]=(SautiRmtSong){a,b,line,ms};
    }
    return count;
}

int sauti_mp3_sdl_load_rmt_map(SautiMp3SdlPlayer *p,const char *path){
    if(!sauti_mp3_sdl_rmt_profile(p))return 0;
    SautiRmtSong songs[256];
    unsigned count=read_rmt_map(path,songs);
    return count && sauti_mp3_sdl_set_rmt_map(p,songs,count,0);
}

SautiMp3SdlPlayer *sauti_mp3_sdl_finish_rmt(SautiPendingRmt *pending,const char *map){
    if(!pending || !pending->bytes)return NULL;
    SautiRmtSong songs[256];
    unsigned count=read_rmt_map(map,songs);
    if(!count)return NULL;
    SautiMp3SdlPlayer *p=calloc(1,sizeof *p);
    if(!p)return NULL;
    if(!sauti_rmt_open_map(pending->bytes,pending->size,songs,count,0,&p->decoder)){
        free(p);
        return NULL;
    }
    /* Keep ownership in pending until even the audio device is ready. */
    if(!configure_output(p))return NULL;
    p->bytes=pending->bytes;
    *pending=(SautiPendingRmt){0};
    return p;
}
