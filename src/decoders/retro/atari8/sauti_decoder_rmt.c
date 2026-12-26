/* Player adapter for the existing MaktabaSauti RMT codec. The descriptor
 * owns subsong selection, duration policy, POKEY synthesis and checkpoints. */
#include "sauti_decoder_rmt.h"
#include "atari8_rmt_transport.h"
#include "atari8_rmt.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_rmt_desc;
void sauti_rmt_pcm_f32(const int16_t *src,float *dst,size_t samples);

enum { PROFILE_SKCTL=4 };
static const char *const profiles[]={"default","staggered","staggered-40","staggered-41","staggered-sk"};

/* Offsets keep the parsed driver relocatable when a new stream is
 * prepared. The SDK validates values and requests every supported key. */
typedef struct {
    unsigned count;
    uint16_t key[64],value[64];
    char data[SAUTI_RMT_DRIVER_CAPACITY];
} RmtDriver;

typedef struct {
    maktabasauti_host_t host;
    const uint8_t *data;
    size_t bytes;
    unsigned channels,selected,count,profile;
    bool offer_skctl;
    char requested[4];
    char range[10],line[4*256],duration[11];
    RmtDriver *driver;
    uint64_t unused;
    void *state;
    SautiRmtSong songs[];
} RmtPlayer;

static void *MAKTABASAUTI_CALL allocate(void *user,size_t bytes) {
    (void)user;
    return malloc(bytes);
}
static void MAKTABASAUTI_CALL release(void *user,void *ptr) {
    (void)user;
    free(ptr);
}
static maktabasauti_result_t MAKTABASAUTI_CALL map_input(void *user,maktabasauti_reader_t *reader,
                                                       const uint8_t **data,size_t *size) {
    const RmtPlayer *player=user;
    (void)reader;
    *data=player->data;
    *size=player->bytes;
    return MAKTABASAUTI_OK;
}
static int probe(const uint8_t *data,size_t size) {
    return maktabasauti_rmt_desc.probe(&maktabasauti_rmt_desc,data,size,NULL)>0;
}
static void destroy(void *state) {
    RmtPlayer *player=state;
    if (!player) return;
    if (player->state) maktabasauti_rmt_desc.close(player->state);
    free(player->driver);
    free(player);
}
static const char *MAKTABASAUTI_CALL option(void *user,const char *key) {
    RmtPlayer *player=user;
    const RmtDriver *driver=player->driver;
    if (driver) {
        for (unsigned i=0;i<driver->count;i++) {
            if (strcmp(key,driver->data+driver->key[i])) continue;
            player->unused&=~(UINT64_C(1)<<i);
            return driver->data+driver->value[i];
        }
    }
    if (player->range[0]) {
        if (!strcmp(key,"rmt.module_range")) return player->range;
        if (!strcmp(key,"rmt.subsong.lines")) return player->line;
        if (!strcmp(key,"rmt.duration_ms") && player->duration[0]) return player->duration;
    }
    if (player->profile) {
        if (!strcmp(key,"rmt.write_timing")) return profiles[player->profile];
        if (!strcmp(key,"rmt.pokey_init")) return "skctl64";
        if (!strcmp(key,"rmt.init_frame")) return "on";
    }
    if (!strcmp(key,"rmt.reported_limit")) return "on";
    return !strcmp(key,"rmt.subsong") && player->requested[0] ? player->requested : NULL;
}
static unsigned song_tag(const RmtPlayer *player,const char *key) {
    char text[8];
    if (maktabasauti_rmt_desc.get_tag(player->state,key,text,sizeof text,NULL)!=MAKTABASAUTI_OK)
        return 0;
    return (unsigned)strtoul(text,NULL,10);
}
static RmtPlayer *open_song(const uint8_t *data,size_t size,SautiPcmInfo *info,int index,unsigned profile,
                            const SautiRmtSong *songs,unsigned count,const RmtDriver *driver) {
    maktabasauti_stream_info_t stream={0};
    if (!info || !probe(data,size)) return NULL;
    if (count>256 || (count && (!songs || index<0 || (unsigned)index>=count))) return NULL;
    RmtPlayer *player=calloc(1,sizeof *player+count*sizeof *songs);
    if (!player) return NULL;
    player->profile=profile;
    player->offer_skctl=profile==PROFILE_SKCTL;
    player->data=data;
    player->bytes=size;
    player->host.struct_size=sizeof player->host;
    player->host.user=player;
    player->host.alloc=allocate;
    player->host.free=release;
    player->host.map=map_input;
    if (count) {
        memcpy(player->songs,songs,count*sizeof *songs);
        const SautiRmtSong *song=&songs[index];
        snprintf(player->range,sizeof player->range,"%04X-%04X",(unsigned)song->first,(unsigned)song->last);
        /* RMX1 TIME records are indexed by song, independently of the
         * sequence line. Submit the full map for SDK validation and timing. */
        if (size>13 && data[13]==2) {
            size_t used=0;
            for (unsigned i=0;i<count;++i) {
                if (songs[i].first!=song->first || songs[i].last!=song->last) {
                    free(player);
                    return NULL;
                }
                /* At most 255 commas, 256 three-digit lines and one NUL. */
                int n=snprintf(player->line+used,sizeof player->line-used,"%s%u",
                               i ? "," : "",(unsigned)songs[i].line);
                if (n<0 || (size_t)n>=sizeof player->line-used) {
                    free(player);
                    return NULL;
                }
                used+=(size_t)n;
            }
            snprintf(player->requested,sizeof player->requested,"%u",(unsigned)index);
        } else {
            /* Packed v1 entries can each address a different module. */
            snprintf(player->line,sizeof player->line,"%u",(unsigned)song->line);
            strcpy(player->requested,"0");
        }
        if (song->duration_ms)
            snprintf(player->duration,sizeof player->duration,"%u",(unsigned)song->duration_ms);
    } else if (index>=0) {
        if (index>255) { free(player); return NULL; }
        snprintf(player->requested,sizeof player->requested,"%u",(unsigned)index);
    }
    if (driver && driver->count) {
        player->driver=malloc(sizeof *driver);
        if (!player->driver) { free(player); return NULL; }
        *player->driver=*driver;
        player->unused=UINT64_MAX>>(64-driver->count);
    }
    player->host.option=option;
    if (maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&player->host,NULL,&stream,
                                  &player->state)!=MAKTABASAUTI_OK ||
        player->unused || stream.native_format!=MAKTABASAUTI_FORMAT_S16 || stream.channels<1 || stream.channels>2) {
        destroy(player);
        return NULL;
    }
    player->selected=count ? (unsigned)index : song_tag(player,"rmt.subsong.selected");
    player->count=count ? count : song_tag(player,"rmt.subsong.known_count");
    player->channels=stream.channels;
    info->channels=stream.channels;
    info->sample_rate=stream.sample_rate;
    info->total_frames=stream.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH ? 0 : stream.total_frames;
    return player;
}
int sauti_rmt_needs_map(const uint8_t *data,size_t size) {
    Atari8RmtInfo info;
    Atari8RmtSubsongs found;
    return data && size>=22 && data[13]==2 &&
        atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK &&
        info.metadata_song_count>1 && atari8_rmt_subsongs_recover(&info,&found)!=ATARI8_RMT_OK;
}

static int open_map(const uint8_t *data,size_t size,unsigned profile,const SautiRmtSong *songs,
                       unsigned count,unsigned selected,const RmtDriver *driver,SautiDecoder *out) {
    if (!data || !out || !songs || selected>=count || count>256) return 0;
    SautiPcmInfo info={0};
    RmtPlayer *player=open_song(data,size,&info,(int)selected,profile,songs,count,driver);
    if (!player) return 0;
    *out=(SautiDecoder){&sauti_decoder_rmt_ops,player,info};
    return 1;
}

int sauti_rmt_open_map(const uint8_t *data,size_t size,const SautiRmtSong *songs,
                       unsigned count,unsigned selected,SautiDecoder *out) {
    return open_map(data,size,0,songs,count,selected,NULL,out);
}

static void *open_module(const uint8_t *data,size_t size,SautiPcmInfo *info) {
    return open_song(data,size,info,-1,0,NULL,0,NULL);
}
unsigned sauti_rmt_subsongs(const SautiDecoder *decoder,unsigned *selected) {
    if (!decoder || decoder->ops!=&sauti_decoder_rmt_ops || !decoder->state) return 0;
    const RmtPlayer *player=decoder->state;
    if (selected) *selected=player->selected;
    return player->count;
}
const char *sauti_rmt_profile(const SautiDecoder *decoder) {
    if (!decoder || decoder->ops!=&sauti_decoder_rmt_ops || !decoder->state) return NULL;
    const RmtPlayer *player=decoder->state;
    return profiles[player->profile];
}

static int prepare(const SautiDecoder *decoder,int index,unsigned profile,
                   const SautiRmtSong *songs,unsigned count,const RmtDriver *driver,SautiDecoder *out) {
    if (!out || out==decoder) return 0;
    const RmtPlayer *player=decoder->state;
    SautiPcmInfo info={0};
    RmtPlayer *next=open_song(player->data,player->bytes,&info,index,profile,songs,count,driver);
    if (!next) return 0;
    if (songs==player->songs && player->offer_skctl) next->offer_skctl=true;
    if (next->selected!=(index<0 ? player->selected : (unsigned)index) ||
        next->count!=(count ? count : player->count) || info.channels!=decoder->info.channels ||
        info.sample_rate!=decoder->info.sample_rate) {
        destroy(next);
        return 0;
    }
    *out=(SautiDecoder){&sauti_decoder_rmt_ops,next,info};
    return 1;
}

int sauti_rmt_prepare_map(const SautiDecoder *decoder,const SautiRmtSong *songs,
                          unsigned count,unsigned selected,SautiDecoder *out) {
    if (!sauti_rmt_profile(decoder) || !songs || selected>=count || count>256) return 0;
    const RmtPlayer *player=decoder->state;
    return prepare(decoder,(int)selected,player->profile,songs,count,NULL,out);
}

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

static int driver_key(const char *key) {
    return !strncmp(key,"rmt.tuning.",11) || !strcmp(key,"rmt.fastplay") ||
           !strcmp(key,"rmt.command7") || !strcmp(key,"rmt.linked_voice") ||
           !strcmp(key,"rmt.linked_dac") || !strcmp(key,"rmt.linked_filter") ||
           !strcmp(key,"rmt.filter_voice");
}

/* Only driver options belong here. In particular the map cannot override
 * selection, duration, looping, sample rate or limits through host keys. */
static const char *parse_driver(const char *text,RmtDriver *driver) {
    const char *start=text;
    while (!strncmp(text,"rmt.",4)) {
        const char *end=text+strcspn(text,"\r\n");
        const char *eq=memchr(text,'=',(size_t)(end-text));
        const char *next=end+(*end=='\r');
        if (*next!='\n' || !eq || eq+1==end || driver->count>=64 ||
            (size_t)(next+1-start)>sizeof driver->data) return NULL;
        unsigned i=driver->count;
        driver->key[i]=(uint16_t)(text-start);
        driver->value[i]=(uint16_t)(eq+1-start);
        char *key=driver->data+driver->key[i];
        memcpy(key,text,(size_t)(end-text));
        driver->data[eq-start]=0;
        driver->data[end-start]=0;
        if (!driver_key(key)) return NULL;
        for (unsigned j=0;j<i;j++)
            if (!strcmp(key,driver->data+driver->key[j])) return NULL;
        driver->count++;
        text=next+1;
    }
    return text;
}

static unsigned parse_map(const char *data,SautiRmtSong songs[256],unsigned *profile,RmtDriver *driver){
    if(!data)return 0;
    if(!strncmp(data,"profile=",8)){
        data+=8;
        size_t n=strcspn(data,"\r\n");
        unsigned i=0;
        while(i<sizeof profiles/sizeof profiles[0] &&
              (strlen(profiles[i])!=n || memcmp(data,profiles[i],n)))i++;
        if(i==sizeof profiles/sizeof profiles[0])return 0;
        data+=n;
        if(*data=='\r')data++;
        if(*data++!='\n')return 0;
        *profile=i;
    }
    unsigned count=0;
    const char *s=parse_driver(data,driver);
    if (!s) return 0;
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

int sauti_rmt_open_map_text(const uint8_t *data,size_t size,const char *text,SautiDecoder *out) {
    SautiRmtSong songs[256];
    unsigned profile=0;
    RmtDriver driver={0};
    unsigned count=parse_map(text,songs,&profile,&driver);
    return count && open_map(data,size,profile,songs,count,0,&driver,out);
}

int sauti_rmt_prepare_map_text(const SautiDecoder *decoder,const char *text,SautiDecoder *out) {
    if (!sauti_rmt_profile(decoder)) return 0;
    const RmtPlayer *player=decoder->state;
    SautiRmtSong songs[256];
    unsigned profile=player->profile;
    RmtDriver driver={0};
    unsigned count=parse_map(text,songs,&profile,&driver);
    return count && prepare(decoder,0,profile,songs,count,&driver,out);
}

int sauti_rmt_prepare(const SautiDecoder *decoder,unsigned index,SautiDecoder *out) {
    if (index>=sauti_rmt_subsongs(decoder,NULL)) return 0;
    const RmtPlayer *player=decoder->state;
    return prepare(decoder,(int)index,player->profile,player->songs,player->range[0]?player->count:0,player->driver,out);
}

int sauti_rmt_prepare_next_profile(const SautiDecoder *decoder,SautiDecoder *out) {
    if (!sauti_rmt_profile(decoder)) return 0;
    const RmtPlayer *player=decoder->state;
    /* Numbered schedules are verified only for v1. The 41-clock
     * schedule is mono only. Preserve implicit selection for DEFSONG. */
    unsigned count=player->bytes>13 && player->data[13]==1 ? (player->channels==1 ? 4u : 3u) : 2u;
    int index=player->requested[0] ? (int)player->selected : -1;
    /* Map-only SKCTL schedule exits to default without enabling it on
     * other stereo modules when cycling through the ordinary profiles. */
    unsigned next=player->profile+1<count ? player->profile+1 : 0;
    if (!next && player->offer_skctl && player->profile!=PROFILE_SKCTL) next=PROFILE_SKCTL;
    return prepare(decoder,index,next,player->songs,player->range[0]?player->count:0,player->driver,out);
}
static size_t read_frames(void *state,float *out,size_t count) {
    RmtPlayer *player=state;
    int16_t samples[1024];
    size_t total=0;
    if (!player || !out || count>SIZE_MAX/sizeof(float)/player->channels) return 0;
    while (total<count) {
        size_t got=0,n=count-total;
        if (n>512) n=512;
        maktabasauti_result_t r=maktabasauti_rmt_desc.read(player->state,samples,n,&got);
        if (!got || got>n) break;
        sauti_rmt_pcm_f32(samples,out+total*player->channels,got*player->channels);
        total+=got;
        if (r!=MAKTABASAUTI_OK) break;
    }
    return total;
}
int sauti_rmt_seek_interruptible(SautiDecoder *decoder,uint64_t frame,
                                 int (*cancel)(void *),void *user) {
    if (!decoder || decoder->ops!=&sauti_decoder_rmt_ops || !decoder->state) return 0;
    RmtPlayer *player=decoder->state;
    return atari8_rmt_codec_seek_interruptible(player->state,frame,cancel,user);
}
static int seek_frame(void *state,uint64_t frame) {
    RmtPlayer *player=state;
    uint64_t actual=0;
    return player && maktabasauti_rmt_desc.seek(player->state,frame,MAKTABASAUTI_SEEK_EXACT,&actual)
                     ==MAKTABASAUTI_OK && actual==frame;
}
const SautiDecoderOps sauti_decoder_rmt_ops={
    "rmt-experimental",probe,open_module,read_frames,seek_frame,destroy
};
