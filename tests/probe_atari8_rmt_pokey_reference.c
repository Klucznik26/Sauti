/* Optional real-module digital POKEY comparison against local c012294.
 * Reference source/music are supplied locally and are not bundled. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include "c012294.h"
#include "rmt_reference_pcm.h"
#ifdef RMT_REFERENCE_SDK
#include "rmt_reference_sdk.h"
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Capture the actual writes performed by the player, including scheduled
 * and SKCTL writes. The renamed implementation is exactly the production
 * core; this test wrapper is linked instead of a separate atari8_core.o. */
typedef struct { uint8_t chip, reg, value; } CapturedWrite;
static CapturedWrite captured[64];
static unsigned captured_count;
static bool capture_overflow,trace_enabled;
#define atari8_core_write reference_probe_core_write
#include "../src/decoders/retro/atari8/atari8_core.c"
#undef atari8_core_write

bool atari8_core_write(Atari8Core *core, uint16_t address, uint8_t value)
{
    if (!trace_enabled) return reference_probe_core_write(core,address,value);
    if (captured_count<sizeof(captured)/sizeof(captured[0])) {
        CapturedWrite *write=&captured[captured_count++];
        write->chip=(uint8_t)(core->stereo && (address&0x10u) ? 1u : 0u);
        write->reg=(uint8_t)(address&15u);
        write->value=value;
    } else capture_overflow=true;
    return reference_probe_core_write(core,address,value);
}

int main(int argc, char **argv)
{
    FILE *input; long size; uint8_t *data; Atari8RmtInfo info; Atari8RmtPlayer *player;
    char *end; unsigned long cycles,start=0; bool align=false, strict=false, settled=false,init_only=false,check_pcm=false,explicit_start=false;
    Atari8RmtWriteTiming timed=RMT_WRITES_SIMULTANEOUS;
    unsigned rate=48000u; bool ntsc=false,explicit_rate=false,init_frame=false;
#ifdef RMT_REFERENCE_SDK
    unsigned song=0,ms=0;
    int16_t *samples=NULL;
#endif
    bool play_rows=false;
    if (argc<3 || argc>12 || !*argv[2] || *argv[2]=='-') return 2;
    errno=0; cycles=strtoul(argv[2],&end,10);
    if (errno || *end || !cycles) return 2;
    for (int i=3;i<argc;++i) {
        if (!strcmp(argv[i],"--align") && !align) align=true;
        else if (!strcmp(argv[i],"--ntsc") && !ntsc) ntsc=true;
        else if (!strncmp(argv[i],"--rate=",7) && !explicit_rate) {
            const char *s=argv[i]+7;
            if (!*s || strspn(s,"0123456789")!=strlen(s)) return 2;
            errno=0;
            unsigned long value=strtoul(s,&end,10);
            if (errno || *end || value<8000u || value>192000u) return 2;
            rate=(unsigned)value;
            explicit_rate=true;
        }
#ifdef RMT_REFERENCE_SDK
        else if (!strncmp(argv[i],"--sdk=",6) && !ms) {
            const char *s=argv[i]+6;
            if (strspn(s,"0123456789")<1 || strspn(s,"0123456789")>3) return 2;
            song=(unsigned)strtoul(s,&end,10);
            if (song>255 || *end!=':') return 2;
            s=end+1;
            if (!*s || strlen(s)>6 || strspn(s,"0123456789")!=strlen(s)) return 2;
            ms=(unsigned)strtoul(s,&end,10);
            if (!ms || ms>600000) return 2;
        }
#endif
        else if (!strcmp(argv[i],"--play-rows") && !play_rows) play_rows=true;
        else if (!strcmp(argv[i],"--pcm") && !check_pcm) check_pcm=true;
        else if (!strcmp(argv[i],"--init-frame") && !init_frame) init_frame=true;
        else if (!strcmp(argv[i],"--skctl-init") && !init_only) init_only=true;
        else if (!strcmp(argv[i],"--settled-init") && !settled) settled=true;
        else if (!strcmp(argv[i],"--timed-writes") && !timed) timed=RMT_WRITES_STAGGERED;
        else if (!strcmp(argv[i],"--timed-writes-40") && !timed) timed=RMT_WRITES_40;
        else if (!strcmp(argv[i],"--timed-writes-41") && !timed) timed=RMT_WRITES_41;
        else if (!strcmp(argv[i],"--strict") && !strict) strict=true;
        else if(!strncmp(argv[i],"--start-line=",13)&&!explicit_start){
            const char *s=argv[i]+13;if(!*s||strspn(s,"0123456789")!=strlen(s))return 2;
            errno=0;start=strtoul(s,&end,10);if(errno||*end||start>255)return 2;explicit_start=true;
        }
        else return 2;
    }
    if((unsigned)align+(unsigned)settled+(unsigned)init_only>1u)return 2;
    if (cycles>600ul*(ntsc ? 1789773ul : 1773447ul)) return 2;
#ifdef RMT_REFERENCE_SDK
    size_t frames=(size_t)((uint64_t)ms*rate/1000u);
    if (ms && (!init_only || !strict || !check_pcm || !frames ||
               frames!=(uint64_t)cycles*rate*(ntsc ? 2u : 1u)/(ntsc ? 3579545u : 1773447u))) return 2;
#endif
    input=fopen(argv[1],"rb"); if (!input) return 2;
    if (fseek(input,0,SEEK_END) || (size=ftell(input))<=0 || size>8L*1024*1024 ||
        fseek(input,0,SEEK_SET)) { fclose(input); return 2; }
    data=malloc((size_t)size); player=calloc(1,sizeof(*player));
    if (!data || !player) { fclose(input); free(data); free(player); return 2; }
    bool ok=fread(data,1,(size_t)size,input)==(size_t)size;
    if (fclose(input)) ok=false;
    if (!ok || atari8_rmt_parse(data,(size_t)size,&info)!=ATARI8_RMT_OK ||
        atari8_rmt_player_open(player,data,(size_t)size,explicit_start?start:atari8_rmt_default_line(&info),rate,ntsc)!=ATARI8_RMT_OK ||
        (timed && atari8_rmt_player_set_write_timing(player,timed)!=ATARI8_RMT_OK)) {
        fprintf(stderr,"cannot open RMT for reference comparison\n"); free(data); free(player); return 1;
    }
    unsigned chips=player->core.stereo ? 2u : 1u;
    if (play_rows && (!strict || !init_only || ntsc || timed || info.version!=1 ||
                      info.engine_speed!=1 || info.metadata_fastplay)) {
        free(data); free(player); return 2;
    }
    ad_pokey reference[2];
    for (unsigned chip=0;chip<chips;++chip) {
        ad_pokey_init(&reference[chip],ntsc ? 1789773u : 1773447u,rate);
        ad_pokey_write(&reference[chip],15,3);
        if (align) { player->core.pokey[chip].phase28=3u; player->core.pokey[chip].phase114=30u; }
        if(settled || init_only){
            /* Controlled diagnostic start, not the SDK power-up default.
             * Only register writes/clocks establish this shared state. */
            Atari8Pokey *p=&player->core.pokey[chip];
            if (settled) p->experimental_stimer=true;
            ad_pokey_write(&reference[chip],15,0);if(!atari8_pokey_write(p,15,0))return 2;
            ad_pokey_advance(&reference[chip],64);atari8_pokey_step(p,64);
            ad_pokey_write(&reference[chip],15,3);if(!atari8_pokey_write(p,15,3))return 2;
            if (init_only) continue;
            ad_pokey_write(&reference[chip],9,0);if(!atari8_pokey_write(p,9,0))return 2;
            ad_pokey_advance(&reference[chip],4);atari8_pokey_step(p,4);
        }
    }
    if (init_frame) {
        unsigned clocks=ntsc ? 29868u : 35568u;
        atari8_core_step(&player->core,clocks);
        for (unsigned chip=0;chip<chips;++chip) ad_pokey_advance(&reference[chip],clocks);
    }
    uint64_t mismatches[2][7]={{0}}, first[2][7]={{0}};
    RmtReferencePcm oracle;
    if (check_pcm) reference_pcm_init(&oracle,chips,rate,ntsc);
#ifdef RMT_REFERENCE_SDK
    if (ms) {
        samples=malloc(frames*chips*sizeof(*samples));
        if (!samples) { free(data); free(player); return 2; }
    }
#endif
    uint64_t total_writes=0; bool failed=false;
    trace_enabled=true;
    for (unsigned long cycle=0;cycle<cycles;++cycle) {
        int16_t pcm[2]; bool ready; captured_count=0; capture_overflow=false;
        Atari8RmtResult result=atari8_rmt_player_cycle(player,pcm,&ready);
        if (result!=ATARI8_RMT_OK || capture_overflow) {
            fprintf(stderr,"player failed at cycle %lu (status %u, write overflow %u)\n",
                    cycle,(unsigned)result,(unsigned)capture_overflow); failed=true; break;
        }
        total_writes+=captured_count;
        /* Optional independent PAL v1 input. Each raw ASAP snapshot is
         * applied at a single PLAY boundary, in chip/register order.
         * Check every native store, including the absence of extra writes. */
        if (play_rows) {
            unsigned count=cycle%35568ul ? 0u : chips*9u;
            if (captured_count!=count) {
                fprintf(stderr,"unexpected store count at cycle %lu\n",cycle);
                failed=true; break;
            }
            for (unsigned i=0;i<count;i++) {
                int value=getchar();
                if (value==EOF || captured[i].chip!=i/9 || captured[i].reg!=i%9 ||
                    captured[i].value!=value) {
                    fprintf(stderr,"PLAY mismatch at cycle %lu store %u\n",cycle,i);
                    failed=true; break;
                }
                ad_pokey_write(&reference[i/9],i%9,(uint8_t)value);
            }
            if (failed) break;
        } else for (unsigned i=0;i<captured_count;++i)
            ad_pokey_write(&reference[captured[i].chip],captured[i].reg,captured[i].value);
        if (check_pcm) {
            int32_t levels[2]={reference[0].audio_level,chips==2u ? reference[1].audio_level : 0};
            if (!reference_pcm_clock(&oracle,cycle,levels,ready,pcm)) {
                fprintf(stderr,"reference PCM failed at cycle %lu\n",cycle);
                failed=true;
                break;
            }
        }
#ifdef RMT_REFERENCE_SDK
        if (samples && ready) {
            if (!oracle.frames || oracle.frames>frames) { failed=true; break; }
            memcpy(samples+(oracle.frames-1)*chips,pcm,chips*sizeof(*pcm));
        }
#endif
        for (unsigned chip=0;chip<chips;++chip) {
            ad_pokey_advance(&reference[chip],1);
            unsigned expected_level=0;
            for(unsigned ch=0;ch<4;++ch){unsigned bit=reference[chip].out[ch]^(ch<2?reference[chip].highpass_latch[ch]:0);
                if((reference[chip].AUDC[ch]&0x10u)||bit)expected_level+=reference[chip].AUDC[ch]&15u;}
            for (unsigned voice=0;voice<7u;++voice) {
                unsigned actual=voice<4u ? player->core.pokey[chip].output[voice] :
                    voice<6u?player->core.pokey[chip].filter_latch[voice-4u]:atari8_pokey_level(&player->core.pokey[chip]);
                unsigned expected=voice<4u ? reference[chip].out[voice] :
                    voice<6u?reference[chip].highpass_latch[voice-4u]:expected_level;
                if (actual!=expected) {
                    if (!mismatches[chip][voice]) first[chip][voice]=cycle;
                    ++mismatches[chip][voice];
                }
            }
        }
    }
    trace_enabled=false;
    if (play_rows) {
        if (getchar()!=EOF || ferror(stdin)) failed=true;
        if (!failed) printf("PLAY rows=%lu exact\n",1+(cycles-1)/35568ul);
    }
    printf("%s cycles=%lu chips=%u writes=%llu alignment=%s schedule=%s\n",ntsc ? "NTSC" : "PAL",cycles,chips,
           (unsigned long long)total_writes,settled?"register Init64/STIMER4":init_only?"register Init64":align ? "manual" : "native reset",timed==RMT_WRITES_40 ? "timed-40" : timed==RMT_WRITES_41 ? "timed-41" : timed ? "timed" : "default");
    if (init_frame) printf("INIT clocks=%u\n",ntsc ? 29868u : 35568u);
    printf("RMT start_line=%zu\n",explicit_start?(size_t)start:atari8_rmt_default_line(&info));
    for (unsigned chip=0;chip<chips;++chip) for (unsigned voice=0;voice<7u;++voice) {
        printf("chip=%u %s=%u differing=%llu",chip,voice<4u ? "voice" : voice<6u?"filter":"level",
               voice<4u ? voice : voice<6u?voice-4u:0u,(unsigned long long)mismatches[chip][voice]);
        if (mismatches[chip][voice]) printf(" first=%llu",(unsigned long long)first[chip][voice]);
        putchar('\n');
        if (strict && mismatches[chip][voice]) failed=true;
    }
    if (check_pcm) {
        if (!oracle.frames || oracle.frames!=(uint64_t)cycles*rate*(ntsc ? 2u : 1u)/(ntsc ? 3579545u : 1773447u)) failed=true;
        if (oracle.frames) for (unsigned chip=0;chip<chips;++chip)
            printf("PCM chip=%u frames=%llu peak=%u rms=%.9f\n",chip,(unsigned long long)oracle.frames,
                   oracle.peak[chip],sqrt(oracle.squares[chip]/oracle.frames));
    }
#ifdef RMT_REFERENCE_SDK
    if (samples && !failed) {
        if (!verify_sdk(data,(size_t)size,samples,frames,chips,rate,ntsc,timed,init_frame,song,ms)) {
            fprintf(stderr,"SDK mismatch song=%u rate=%u duration=%u\n",song,rate,ms);
            failed=true;
        } else printf("SDK song=%u frames=%zu exact\n",song,frames);
    }
    free(samples);
#endif
    free(data); free(player);
    return failed ? 1 : 0;
}
