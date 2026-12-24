/* Chaos Music Composer codec: CMC, CM3 (3/4), CMS (stereo), CMR and DMC. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_cmc.h"
#include "atari8_core.h"
#include "atari8_pcm.h"
#include <string.h>

typedef struct {
    Atari8CmcPlayer player;
    Atari8Core core;
    Atari8Pcm pcm;
    uint32_t left;              /* cycles to the next player call */
    uint64_t position;
    bool ended;
} CmcState;
typedef struct {
    const maktabasauti_host_t *host;
    CmcState now,start;
    Atari8CmcPitch pitch;
    uint64_t length,seek_limit;
    uint32_t interval,calls,loop;
    unsigned songs,song,channels;
    bool infinite;
    const char *error;
} CmcCodec;

static bool word_equal(const char *a,const char *b)
{
    while (*a && *b) {
        unsigned char c=(unsigned char)*a++;
        if (c>='A' && c<='Z') c=(unsigned char)(c+32);
        if (c!=(unsigned char)*b++) return false;
    }
    return !*a && !*b;
}
static bool number(const char *text,uint32_t max,uint32_t *out)
{
    uint32_t value=0;
    if (!*text) return false;
    for (;*text;++text) {
        unsigned digit=(unsigned char)*text-'0';
        if (digit>9u || digit>max || value>(max-digit)/10u) return false;
        value=value*10u+digit;
    }
    *out=value; return true;
}
/* Titles written by the editors, in inverse video or not. */
static int signature(const uint8_t *module,size_t size)
{
    static const char text[4][13]={"cmc data","new cmc data","CMC+ data","$ouble"};
    if (size<0x300) return 0;
    for (unsigned t=0;t<4;++t) for (unsigned at=0;at<3;++at) {
        unsigned i=0;
        while (text[t][i] && ((module[at+i]^(uint8_t)text[t][i])&0x7fu)==0) ++i;
        if (!text[t][i]) return t==3u ? 2 : 1;
    }
    return 0;
}
static int32_t MAKTABASAUTI_CALL probe(const maktabasauti_codec_t *self,const uint8_t *data,size_t size,const char *hint)
{
    unsigned start,end; (void)self; (void)hint;
    if (!data || size<6u+0x20u || data[0]!=255 || data[1]!=255) return 0;
    start=data[2]|(unsigned)data[3]<<8; end=data[4]|(unsigned)data[5]<<8;
    if (end<start || end-start+1u<0x300u) return 0;
    return signature(data+6,0x300) ? 95 : 0;
}
static bool is_stereo(const uint8_t *module,size_t size,uint16_t address)
{
    unsigned lowest=65536;
    int kind=signature(module,size);
    if (size<0x400u || kind==1) return false;
    if (kind==2) return true;
    for (unsigned i=0;i<64;++i) {
        unsigned at=module[0x14+i]|(unsigned)module[0x54+i]<<8;
        if (module[0x54+i]!=255 && at<lowest) lowest=at;
    }
    return lowest!=65536 && lowest>=address+0x400u;
}
static maktabasauti_result_t MAKTABASAUTI_CALL open_codec(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host,maktabasauti_reader_t *reader,maktabasauti_stream_info_t *info,void **state)
{
    uint32_t rate=48000,loops=1,song=0,seconds=600,lines=0; bool ntsc=false,infinite=false,alternate=false;
    int variant=-1; const char *text; const uint8_t *data,*module; size_t size,module_size; uint16_t address;
    (void)self;
    if (!state) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    if (!host || !host->alloc || !host->free || !host->map || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
#define OPTION(key) (host->option && (text=host->option(host->user,key))!=NULL)
    if ((OPTION("sample_rate") || OPTION("cmc.sample_rate")) && (!number(text,192000,&rate) || rate<8000u)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (OPTION("cmc.subsong") && !number(text,84,&song)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (OPTION("cmc.seek_limit_seconds") && !number(text,UINT32_MAX,&seconds)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (OPTION("cmc.fastplay") && (!number(text,1000,&lines) || lines<20u)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (OPTION("cmc.clock")) {
        ntsc=word_equal(text,"ntsc"); if (!ntsc && !word_equal(text,"pal")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    }
    if (OPTION("loop")) {
        infinite=word_equal(text,"on"); if (!infinite && !word_equal(text,"off")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    }
    if (OPTION("cmc.loops") && !number(text,1000,&loops)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (OPTION("cmc.variant")) {
        if (word_equal(text,"cmc") || word_equal(text,"dmc") || word_equal(text,"cmr")) variant=ATARI8_CMC_MONO;
        else if (word_equal(text,"cm3")) variant=ATARI8_CMC_THREE_FOUR;
        else if (word_equal(text,"cms")) variant=ATARI8_CMC_STEREO;
        else if (!word_equal(text,"auto")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        alternate=word_equal(text,"cmr"); if (!lines && word_equal(text,"dmc")) lines=ntsc ? 131 : 156;
    }
#undef OPTION
    if (!lines) lines=ntsc ? 262 : 312;
    maktabasauti_result_t result=host->map(host->user,reader,&data,&size);
    if (result!=MAKTABASAUTI_OK) return result;
    if (atari8_cmc_file(data,size,&module,&module_size,&address)!=ATARI8_CMC_OK) return MAKTABASAUTI_E_CORRUPT_DATA;
    if (variant<0) variant=is_stereo(module,module_size,address) ? ATARI8_CMC_STEREO : ATARI8_CMC_MONO;
    CmcCodec *s=host->alloc(host->user,sizeof *s);
    if (!s) return MAKTABASAUTI_E_NO_MEMORY;
    memset(s,0,sizeof *s); s->host=host;
    atari8_cmc_default_pitch(&s->pitch,alternate);
    s->song=song; s->interval=lines*114u; s->infinite=infinite;
    s->channels=variant==ATARI8_CMC_STEREO ? 2 : 1; s->seek_limit=(uint64_t)seconds*rate;
    Atari8CmcResult opened=atari8_cmc_open(&s->start.player,module,module_size,address,(Atari8CmcVariant)variant,song,&s->pitch);
    if (opened!=ATARI8_CMC_OK) result=opened==ATARI8_CMC_OUT_OF_RANGE ? MAKTABASAUTI_E_OUT_OF_RANGE : MAKTABASAUTI_E_CORRUPT_DATA;
    else if (s->songs=atari8_cmc_songs(&s->start.player,&s->now.player),
        !atari8_cmc_length(&s->start.player,&s->now.player,2000000u,&s->calls,&s->loop)) result=MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    else {
        atari8_core_reset(&s->start.core,ntsc,s->channels==2u);
        for (unsigned chip=0;chip<s->channels;++chip) atari8_core_write(&s->start.core,(uint16_t)(0xd20fu+16u*chip),3);
        if (!(ntsc ? atari8_pcm_init_ntsc_exact(&s->start.pcm,rate,s->channels,true)
                   : atari8_pcm_init(&s->start.pcm,s->start.core.pokey[0].clock_hz,rate,s->channels,true)))
            result=MAKTABASAUTI_E_INVALID_ARGUMENT;
        atari8_pcm_set_band_limited(&s->start.pcm,true);
    }
    if (result!=MAKTABASAUTI_OK) { host->free(host->user,s); return result; }
    s->now=s->start; s->infinite=infinite && s->loop;
    uint64_t calls=s->loop ? s->calls-s->loop+(uint64_t)s->loop*loops : s->calls;
    s->length=calls*s->interval*s->start.pcm.cycle_units/s->start.pcm.clock_units;
    memset(info,0,sizeof *info); info->struct_size=sizeof *info;
    info->sample_rate=rate; info->channels=(uint16_t)s->channels;
    info->channel_mask=s->channels==2 ? MAKTABASAUTI_LAYOUT_STEREO : MAKTABASAUTI_LAYOUT_MONO;
    info->native_format=MAKTABASAUTI_FORMAT_S16; info->bits_per_sample=16;
    info->total_frames=s->infinite ? 0 : s->length; info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,"atari-cmc-experimental",sizeof "atari-cmc-experimental");
    memcpy(info->container_name,"cmc",sizeof "cmc");
    *state=s; return MAKTABASAUTI_OK;
}
static void next_frame(CmcCodec *s,int16_t frame[2])
{
    CmcState *n=&s->now; bool ready=false;
    while (!ready) {
        if (!n->left) {
            if (!n->ended) n->ended=!atari8_cmc_tick(&n->player);
            for (unsigned chip=0;chip<s->channels;++chip) for (unsigned i=0;i<9;++i)
                atari8_core_write(&n->core,(uint16_t)(0xd200u+16u*chip+i),n->player.registers[9u*chip+i]);
            n->left=s->interval;
        }
        uint16_t analog[2]={atari8_pcm_pokey_dac(&n->core.pokey[0]),
            s->channels==2 ? atari8_pcm_pokey_dac(&n->core.pokey[1]) : 0};
        ready=atari8_pcm_feed_u16(&n->pcm,analog,frame);
        atari8_core_step(&n->core,1); --n->left;
    }
    ++n->position;
}
static maktabasauti_result_t MAKTABASAUTI_CALL read_codec(void *state,void *dst,size_t cap,size_t *frames)
{
    CmcCodec *s=state; int16_t *out=dst;
    if (frames) *frames=0;
    if (!s || !frames || (cap && !dst) || cap>SIZE_MAX/(2u*sizeof *out)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (cap && !s->infinite && s->now.position>=s->length) return MAKTABASAUTI_EOF;
    for (;*frames<cap && (s->infinite || s->now.position<s->length);++*frames) {
        int16_t sample[2];
        next_frame(s,sample);
        out[*frames*s->channels]=sample[0];
        if (s->channels==2) out[*frames*2u+1u]=sample[1];
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL seek_codec(void *state,uint64_t frame,uint32_t flags,uint64_t *actual)
{
    CmcCodec *s=state; int16_t unused[2];
    if (!s || !actual || (flags!=MAKTABASAUTI_SEEK_EXACT && flags!=MAKTABASAUTI_SEEK_APPROX)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if ((!s->infinite && frame>s->length) || frame>s->seek_limit) return MAKTABASAUTI_E_OUT_OF_RANGE;
    if (frame<s->now.position) s->now=s->start;
    while (s->now.position<frame) next_frame(s,unused);
    *actual=frame; return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL reset_codec(void *state)
{ uint64_t actual; return seek_codec(state,0,MAKTABASAUTI_SEEK_EXACT,&actual); }
static maktabasauti_result_t MAKTABASAUTI_CALL tag_codec(const void *state,const char *key,char *buffer,size_t cap,size_t *needed)
{
    static const char *const names[4]={"cmc","cm3","cms","cmr"};
    const CmcCodec *s=state; char digits[22]; size_t at=sizeof digits; const char *text=NULL; uint64_t value=0;
    if (!s || !key) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (word_equal(key,"cmc.songs")) value=s->songs;
    else if (word_equal(key,"cmc.subsong")) value=s->song;
    else if (word_equal(key,"cmc.calls")) value=s->calls;
    else if (word_equal(key,"cmc.loop.calls")) value=s->loop;
    else if (word_equal(key,"cmc.variant")) text=names[s->start.player.variant];
    else return MAKTABASAUTI_E_OUT_OF_RANGE;
    if (!text) {
        digits[--at]=0;
        do digits[--at]=(char)('0'+value%10u); while (value/=10u);
        text=digits+at;
    }
    size_t bytes=strlen(text)+1u;
    if (needed) *needed=bytes;
    if (!buffer || cap<bytes) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buffer,text,bytes); return MAKTABASAUTI_OK;
}
static const char *MAKTABASAUTI_CALL error_codec(const void *state) { return state ? ((const CmcCodec *)state)->error : NULL; }
static void MAKTABASAUTI_CALL close_codec(void *state) { CmcCodec *s=state; if (s) s->host->free(s->host->user,s); }
const maktabasauti_codec_t maktabasauti_cmc_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"atari-cmc-experimental",
    "Atari Chaos Music Composer (experimental)","maktabasauti_cmc",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL,0u,NULL,
    probe,open_codec,read_codec,seek_codec,reset_codec,NULL,tag_codec,error_codec,NULL,close_codec,{NULL},{NULL}
};
const maktabasauti_codec_t *maktabasauti_cmc_codec(void);
const maktabasauti_codec_t *maktabasauti_cmc_codec(void) { return &maktabasauti_cmc_desc; }
