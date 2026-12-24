/* Native original-MPT-2.4 adapter; no bundled 6502 driver.
 * "mpt-experimental" keeps its explicit profile. "mpt" and "mpd" open a plain
 * module with no options: original driver addresses and pitches, PAL, and the
 * finite end of track 0. */
#include "maktabasauti/maktabasauti_mpt.h"
#include "atari8_mpt_player.h"
#include "atari8_mpt_standard.h"
#include <string.h>
#define PLAIN_CALLS 200000u /* over half an hour of double-speed PLAY calls */
typedef struct {
    const maktabasauti_host_t *host;
    uint8_t *source,*instrument_source,low[256],high[256];
    Atari8Mpt module;
    Atari8MptPlayer player;
    uint64_t seek_limit,length,loop_calls;
    const char *error;
} MptCodec;
static bool valid_resources(const maktabasauti_mpt_resources_t *r)
{
    if(!r || r->struct_size<sizeof *r || !r->instrument_data || !r->instrument_size ||
        r->instrument_address<0x200u || r->instrument_size>65536u-r->instrument_address)return false;
    uint32_t end=(uint32_t)r->instrument_address+(uint32_t)r->instrument_size;
    return r->instrument_address>=0xd800u || end<=0xd000u;
}
static const char *option(const maktabasauti_host_t *h,const char *key)
{return h->option?h->option(h->user,key):NULL;}
static bool number(const char *text,unsigned max,unsigned *out)
{
    unsigned n=0;if(!text||!*text)return false;
    while(*text){unsigned digit=(unsigned char)*text++-'0';
        if(digit>9||digit>max||n>(max-digit)/10)return false;
        n=n*10+digit;}
    *out=n;return true;
}
static bool setting(const maktabasauti_host_t *h,const char *key,unsigned max,unsigned *value)
{const char *s=option(h,key);return !s||number(s,max,value);}
static int digit(unsigned char c)
{return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
static bool table(const char *s,uint8_t out[256],size_t *size)
{
    size_t n=0;
    while(*s){
        if(n==256||!s[1])return false;
        int hi=digit((unsigned char)s[0]),lo=digit((unsigned char)s[1]);
        if(hi<0||lo<0)return false;
        out[n++]=(uint8_t)(hi*16+lo);s+=2;
    }
    *size=n;return n!=0;
}
static maktabasauti_result_t mapped(Atari8MptResult r)
{
    switch(r){
    case ATARI8_MPT_OK:return MAKTABASAUTI_OK;
    case ATARI8_MPT_EOF:return MAKTABASAUTI_EOF;
    case ATARI8_MPT_BAD_FORMAT:return MAKTABASAUTI_E_CORRUPT_DATA;
    case ATARI8_MPT_OUT_OF_RANGE:return MAKTABASAUTI_E_OUT_OF_RANGE;
    case ATARI8_MPT_UNSUPPORTED:case ATARI8_MPT_NEEDS_SAMPLES:case ATARI8_MPT_LIMIT:
        return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    return MAKTABASAUTI_E_INTERNAL;
}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{(void)self;(void)data;(void)size;(void)hint;return 0;}
static bool hint_is(const char *hint,const char *want)
{
    if(!hint)return false;
    const char *dot=strrchr(hint,'.');
    if(dot)hint=dot+1;
    for(;*want;++hint,++want)if(((unsigned char)*hint|32u)!=(unsigned char)*want)return false;
    return !*hint;
}
/* MPT and MPD differ only in the PLAY rate and MD1/MD2 need a sample bank;
 * the data does not say which one it is, so the file name decides. */
static int32_t MAKTABASAUTI_CALL probe_plain(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{
    bool fast=hint_is(hint,"mpd");
    if(hint_is(hint,"md1")||hint_is(hint,"md2")||!atari8_mpt_plain_module(data,size))return 0;
    return fast==!strcmp(self->name,"mpd")?90:0;
}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host,maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    if(!state)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if(!self)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const maktabasauti_mpt_resources_t *resources=self->user_data;
    if(resources && !valid_resources(resources))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!host||!host->alloc||!host->free||!host->map||!info)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    const char *profile=option(host,"mpt.profile"),*variant=option(host,"mpt.variant"),*clock=option(host,"mpt.clock");
    bool plain=strcmp(self->name,"mpt-experimental")!=0;
    if(plain){if(!profile)profile="mpt24";if(!variant)variant=self->name;if(!clock)clock="pal";}
    if(!profile||!variant||!clock)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(strcmp(profile,"mpt24"))return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    Atari8MptVariant kind;
    if(!strcmp(variant,"mpt"))kind=ATARI8_MPT_MPT;
    else if(!strcmp(variant,"mpd"))kind=ATARI8_MPT_MPD;
    else return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    bool ntsc=!strcmp(clock,"ntsc");
    if(!ntsc&&strcmp(clock,"pal"))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned rate=48000,start=0,limit=plain?PLAIN_CALLS:30000,lines=0,seek_seconds=plain?3600:600,play=0x503,low_addr=0x9c6,high_addr=0xa05;
    const char *text=option(host,"sample_rate");if(!text)text=option(host,"mpt.sample_rate");
    if((text&&!number(text,192000,&rate))||rate<8000||
        !setting(host,"mpt.start_position",127,&start)||
        !setting(host,"mpt.call_limit",1000000,&limit)||!limit||
        !setting(host,"mpt.fastplay",65535,&lines)||
        !setting(host,"mpt.seek_limit_seconds",UINT32_MAX,&seek_seconds)||
        !setting(host,"mpt.play_address",65535,&play)||
        !setting(host,"mpt.bass_low_address",65535,&low_addr)||
        !setting(host,"mpt.bass_high_address",65535,&high_addr))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned song=0;
    bool select_song=option(host,"mpt.subsong")!=NULL;
    if (select_song && (option(host,"mpt.start_position") ||
        !setting(host,"mpt.subsong",127,&song))) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Atari8MptEndPolicy end=plain?ATARI8_MPT_END_TRACK0:ATARI8_MPT_END_STRICT;
    text=option(host,"mpt.end");
    if(text){if(!strcmp(text,"track0"))end=ATARI8_MPT_END_TRACK0;
        else if(!strcmp(text,"strict"))end=ATARI8_MPT_END_STRICT;
        else return MAKTABASAUTI_E_INVALID_ARGUMENT;}
    unsigned loops=1;
    text=option(host,"loop");
    if(plain&&text&&!strcmp(text,"on"))loops=0;
    else if(text&&strcmp(text,"off"))return !strcmp(text,"on")?MAKTABASAUTI_E_UNSUPPORTED_FEATURE:MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(plain&&option(host,"mpt.loops")&&(!loops||!setting(host,"mpt.loops",1000,&loops)||!loops))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    uint8_t low[256],high[256];size_t count=0,high_count=0;
    const char *low_text=option(host,"mpt.bass_low"),*high_text=option(host,"mpt.bass_high");
    if((low_text!=NULL)!=(high_text!=NULL))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(low_text&&(!table(low_text,low,&count)||!table(high_text,high,&high_count)||count!=high_count))
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(plain&&!low_text){count=256;atari8_mpt_standard_bass(low,high);}
    const uint8_t *data;size_t size;
    maktabasauti_result_t r=host->map(host->user,reader,&data,&size);
    if(r!=MAKTABASAUTI_OK)return r;
    Atari8MptInstrumentMemory memory={0};
    if(resources)memory=(Atari8MptInstrumentMemory){resources->instrument_data,resources->instrument_size,resources->instrument_address};
    Atari8Mpt parsed;Atari8MptResult mr=ATARI8_MPT_OK;
    if(!plain)mr=atari8_mpt_parse_instruments(data,size,kind,resources?&memory:NULL,&parsed);
    else if(size>128u*1024u||!atari8_mpt_plain_module(data,size))mr=ATARI8_MPT_BAD_FORMAT;
    if(mr!=ATARI8_MPT_OK)return mapped(mr);
    if (select_song && !plain) {
        Atari8MptSongs songs;
        mr=atari8_mpt_songs(&parsed,&songs);
        if (mr!=ATARI8_MPT_OK) return mapped(mr);
        if (song>=songs.count) return MAKTABASAUTI_E_OUT_OF_RANGE;
        start=songs.positions[song];
    }
    MptCodec *s=host->alloc(host->user,sizeof *s);if(!s)return MAKTABASAUTI_E_NO_MEMORY;
    memset(s,0,sizeof *s);s->host=host;s->seek_limit=(uint64_t)seek_seconds*rate;
    s->source=host->alloc(host->user,size);
    if(!s->source){host->free(host->user,s);return MAKTABASAUTI_E_NO_MEMORY;}
    memcpy(s->source,data,size);memcpy(s->low,low,count);memcpy(s->high,high,count);
    if(resources){
        s->instrument_source=host->alloc(host->user,memory.size);
        if(!s->instrument_source){host->free(host->user,s->source);host->free(host->user,s);return MAKTABASAUTI_E_NO_MEMORY;}
        memcpy(s->instrument_source,memory.data,memory.size);memory.data=s->instrument_source;
    }
    if(plain)atari8_mpt_drop_outside_instruments(s->source,size);
    mr=atari8_mpt_parse_instruments(s->source,size,kind,resources?&memory:NULL,&s->module);
    Atari8MptPlayerConfig config={0};config.module=&s->module;
    config.bass=(Atari8MptBassTable){s->low,s->high,count};
    config.rate=rate;config.start_position=start;config.call_limit=limit;config.ntsc=ntsc;
    config.scanlines=(uint16_t)lines;config.play_address=(uint16_t)play;
    config.init_address=(uint16_t)(play+0x6cau);config.bass_low_address=(uint16_t)low_addr;
    if(plain&&select_song&&mr==ATARI8_MPT_OK){
        Atari8MptSongs songs;
        mr=atari8_mpt_songs(&s->module,&songs);
        if(mr==ATARI8_MPT_OK&&song>=songs.count)mr=ATARI8_MPT_OUT_OF_RANGE;
        if(mr==ATARI8_MPT_OK)config.start_position=start=songs.positions[song];
    }
    if(plain&&mr==ATARI8_MPT_OK){
        /* A looped song ends after the wanted number of passes. */
        Atari8MptSongPass pass;
        if(atari8_mpt_song_pass(&s->module,start,end,loops?loops:1u,1000000u,&pass)==ATARI8_MPT_OK&&(pass.loop_calls||pass.cut)){
            s->loop_calls=pass.loop_calls;
            config.stop_calls=loops||!pass.loop_calls?pass.calls:0;
            config.call_limit=config.stop_calls?config.stop_calls:UINT64_MAX;
        }
    }
    config.bass_high_address=(uint16_t)high_addr;config.end_policy=end;config.dc_block=true;config.refresh=true;config.nonlinear=plain;
    if(mr==ATARI8_MPT_OK)mr=atari8_mpt_player_open(&s->player,&config);
    if(mr!=ATARI8_MPT_OK){if(s->instrument_source)host->free(host->user,s->instrument_source);host->free(host->user,s->source);host->free(host->user,s);return mapped(mr);}
    s->length=MAKTABASAUTI_UNKNOWN_LENGTH;
    /* Failed/unfinished analysis must not reject an otherwise playable
     * prefix or turn its later LIMIT/error into a fabricated EOF. */
    (void)atari8_mpt_player_length(&config,config.stop_calls>limit?config.stop_calls:limit,&s->length);
    memset(info,0,sizeof *info);info->struct_size=sizeof *info;info->sample_rate=rate;
    info->channels=1;info->channel_mask=MAKTABASAUTI_LAYOUT_MONO;info->native_format=MAKTABASAUTI_FORMAT_S16;
    info->bits_per_sample=16;info->total_frames=s->length;info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,self->name,strlen(self->name)+1);
    memcpy(info->container_name,variant,strlen(variant)+1);*state=s;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *output,size_t capacity,size_t *frames)
{
    MptCodec *s=state;int16_t *out=output;if(frames)*frames=0;
    if(!s||!frames||(capacity&&!out)||capacity>SIZE_MAX/sizeof *out)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(!capacity)return MAKTABASAUTI_OK;
    while(*frames<capacity){
        int16_t pcm[256][2];size_t n,chunk=capacity-*frames;if(chunk>256)chunk=256;
        Atari8MptResult r=atari8_mpt_player_read(&s->player,pcm,chunk,&n);
        for(size_t i=0;i<n;++i)out[*frames+i]=pcm[i][0];
        *frames+=n;
        if(r!=ATARI8_MPT_OK){
            s->error=r==ATARI8_MPT_EOF?NULL:r==ATARI8_MPT_LIMIT?"MPT PLAY call limit reached":"MPT playback failed (check module and driver/bass profile)";
            return r==ATARI8_MPT_EOF&&*frames?MAKTABASAUTI_OK:mapped(r);
        }
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    MptCodec *s=state;
    if(!s||!actual||(flags!=MAKTABASAUTI_SEEK_EXACT&&flags!=MAKTABASAUTI_SEEK_APPROX))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(frame>s->seek_limit||(s->length!=MAKTABASAUTI_UNKNOWN_LENGTH&&frame>s->length))return MAKTABASAUTI_E_OUT_OF_RANGE;
    Atari8MptResult r=atari8_mpt_player_seek(&s->player,frame);
    if(r==ATARI8_MPT_OK){*actual=frame;s->error=NULL;}return mapped(r);
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{MptCodec *s=state;if(!s)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Atari8MptResult r=atari8_mpt_player_reset(&s->player);if(r==ATARI8_MPT_OK)s->error=NULL;return mapped(r);}
static maktabasauti_result_t MAKTABASAUTI_CALL tag_codec(const void *state,const char *key,
    char *buffer,size_t cap,size_t *needed)
{
    const MptCodec *s=state;
    if(!s || !key)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    uint64_t value=s->player.config.start_position;
    if(!strcmp(key,"mpt.songs") || !strcmp(key,"mpt.subsong")){
        Atari8MptSongs songs;
        Atari8MptResult r=atari8_mpt_songs(&s->module,&songs);
        if(r!=ATARI8_MPT_OK)return mapped(r);
        if(!strcmp(key,"mpt.songs"))value=songs.count;
        else{
            unsigned i=0;
            while(i<songs.count && songs.positions[i]!=value)++i;
            if(i==songs.count)return MAKTABASAUTI_E_OUT_OF_RANGE;
            value=i;
        }
    }else if(!strcmp(key,"mpt.loop.calls"))value=s->loop_calls;
    else if(strcmp(key,"mpt.start_position"))return MAKTABASAUTI_E_OUT_OF_RANGE;
    char text[21];size_t at=sizeof text;
    text[--at]=0;
    do{text[--at]=(char)('0'+value%10);value/=10;}while(value);
    size_t size=sizeof text-at;
    if(needed)*needed=size;
    if(!buffer || cap<size)return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buffer,text+at,size);return MAKTABASAUTI_OK;
}
static const char *MAKTABASAUTI_CALL error_codec(const void *state)
{return state?((const MptCodec *)state)->error:NULL;}
static void MAKTABASAUTI_CALL close_codec(void *state)
{MptCodec *s=state;if(s){const maktabasauti_host_t *h=s->host;if(s->instrument_source)h->free(h->user,s->instrument_source);h->free(h->user,s->source);h->free(h->user,s);}}
const maktabasauti_codec_t maktabasauti_mpt_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"mpt-experimental",
    "Atari MPT/MPD (explicit MPT 2.4 profile, experimental)","maktabasauti_mpt",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,
    0u,NULL,probe,open_codec,read_codec,seek_codec,reset_codec,NULL,tag_codec,error_codec,NULL,close_codec,{NULL},{NULL}
};
const maktabasauti_codec_t maktabasauti_mpt_plain_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"mpt",
    "Atari Music ProTracker (MPT)","maktabasauti_mpt",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,
    0u,NULL,probe_plain,open_codec,read_codec,seek_codec,reset_codec,NULL,tag_codec,error_codec,NULL,close_codec,{NULL},{NULL}
};
const maktabasauti_codec_t maktabasauti_mpd_plain_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"mpd",
    "Atari Music ProTracker double speed (MPD)","maktabasauti_mpt",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,
    0u,NULL,probe_plain,open_codec,read_codec,seek_codec,reset_codec,NULL,tag_codec,error_codec,NULL,close_codec,{NULL},{NULL}
};

maktabasauti_result_t MAKTABASAUTI_CALL maktabasauti_mpt_codec_init(
    maktabasauti_codec_t *out,const maktabasauti_mpt_resources_t *resources)
{
    if(!out || !valid_resources(resources))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *out=maktabasauti_mpt_desc;out->user_data=resources;return MAKTABASAUTI_OK;
}
