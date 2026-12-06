/* Legacy MPEG-4 Audio VM transport used by Scala BSAC samples. This is not
 * ISO BMFF: .mp4\n, NUL-terminated info, BE32 OLD_DESCRIPTORS size, then
 * ordered FlexMux/AL packets, including contiguous fragments of each ES AU.
 * Metadata is bounded; only one combined BSAC AU
 * is buffered. Other descriptor dialects / AL flags are refused explicitly. */
#include "maktabasauti_aac_engine.h"

typedef struct {
    SautiAacMp4Info mi;
    int64_t data_start;
    unsigned streams,layer,fragment,seq_bits[31],ep_config;
    size_t esc_start,esc_bytes[6];
    unsigned byte,left,skip,field_have,field_value;
    int64_t bit_position;
    size_t au_have,header_have,packet_size,packet_have;
    uint8_t header[3],au[2047];
    maktabasauti_result_t error;
} vm_t;
typedef struct { const uint8_t *bytes;size_t bits,pos; } vm_bits;
static int vm_get(vm_bits *b,unsigned width,unsigned *value){
    unsigned v=0;
    if(width>32u||b->pos>b->bits||width>b->bits-b->pos)return 0;
    for(unsigned i=0;i<width;i++,b->pos++)v=(v<<1)|((b->bytes[b->pos/8u]>>(7u-b->pos%8u))&1u);
    *value=v;return 1;
}
static maktabasauti_result_t vm_descriptor(vm_t *p,const uint8_t *data,size_t size){
    vm_bits b={data,size*8u,0};unsigned v,streams,ri=0,channels=0,small=0;
#define READ(n,x) do{if(!vm_get(&b,(n),&(x)))return MAKTABASAUTI_E_TRUNCATED;}while(0)
    READ(10,v);READ(5,streams);READ(1,v);
    if(!streams||v)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    for(unsigned layer=0;layer<streams;layer++){
        unsigned id,depends,url,rate,ch,frame,config_bytes,ep=0;
        READ(5,id);READ(1,depends);READ(1,url);
        if(depends)READ(5,v); /* Historical dependency numbering is metadata. */
        READ(1,v);
        if(id!=layer||url||v)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        READ(8,v); /* profile / level */
        READ(6,v);if(v!=5u)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        READ(1,v);if(v)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; /* upstream */
        READ(1,v);if(!v)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        READ(24,v);READ(32,v);READ(32,v); /* buffer / maximum / average bitrate */
        READ(8,config_bytes);if(config_bytes!=2u&&config_bytes!=3u)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        READ(5,v);if(v!=22u)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        READ(4,rate);READ(4,ch);READ(1,frame);
        if(rate>12u||ch<1u||ch>2u)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        READ(1,v);if(v)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; /* core dependency */
        READ(1,v);if(v)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; /* ASC extension */
        /* The Scala dialect omits epConfig (length 2). The explicit
         * OLD_DESCRIPTORS dialect carries 18 ASC bits (ceil length 3), then
         * AL immediately, without six ASC byte-padding bits. */
        if(config_bytes==3u){READ(2,ep);if(ep>1u||(ep&&streams>6u))return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;}
        READ(8,v);if((v&0xf0u)!=0xc0u)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        p->seq_bits[layer]=v&15u;
        if(!layer){ri=rate;channels=ch;small=frame;p->ep_config=ep;}
        else if(ri!=rate||channels!=ch||small!=frame||p->ep_config!=ep)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    while(b.pos<b.bits){
        unsigned width=(unsigned)(b.bits-b.pos>32u?32u:b.bits-b.pos);
        READ(width,v);if(v)return MAKTABASAUTI_E_CORRUPT_DATA;
    }
#undef READ
    p->streams=streams;
    p->mi.aot=22u;p->mi.rate_index=ri;p->mi.sample_rate=aac_adts_rates[ri];
    p->mi.channel_config=channels;p->mi.frame480=small;
    v=(22u<<11)|(ri<<7)|(channels<<3)|(small<<2);
    p->mi.asc[0]=(uint8_t)(v>>8);p->mi.asc[1]=(uint8_t)v;p->mi.asc[2]=0;p->mi.asc_len=3;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t vm_read(dec_t *d,uint8_t *bytes,size_t size){
    size_t have=0;
    while(have<size){
        int64_t n=d->host->read(d->host->user,d->rd,bytes+have,size-have);
        if(n<0)return (maktabasauti_result_t)n;
        if(!n)return MAKTABASAUTI_E_TRUNCATED;
        have+=(size_t)n;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t vm_prepare(dec_t *d){
    vm_t *p;uint8_t header[5],*descriptor;uint32_t size;size_t remaining=65536u-5u;
    maktabasauti_result_t r;
    p=(vm_t *)d->host->alloc(d->host->user,sizeof *p);if(!p)return MAKTABASAUTI_E_NO_MEMORY;
    memset(p,0,sizeof *p);d->cptr=p;
    r=vm_read(d,header,5);if(r!=MAKTABASAUTI_OK)return r;
    if(memcmp(header,".mp4\n",5))return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    for(;;){
        uint8_t text[1024];const uint8_t *end;size_t want=remaining<sizeof text?remaining:sizeof text;
        int64_t n;
        if(!want)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        n=d->host->peek(d->host->user,d->rd,text,want);
        if(n<0)return (maktabasauti_result_t)n;
        if(!n)return MAKTABASAUTI_E_TRUNCATED;
        end=(const uint8_t *)memchr(text,0,(size_t)n);
        want=end?(size_t)(end-text)+1u:(size_t)n;
        r=vm_read(d,text,want);if(r!=MAKTABASAUTI_OK)return r;
        remaining-=want;if(end)break;
    }
    r=vm_read(d,header,4);if(r!=MAKTABASAUTI_OK)return r;
    size=((uint32_t)header[0]<<24)|((uint32_t)header[1]<<16)|((uint32_t)header[2]<<8)|header[3];
    if(size<2u)return MAKTABASAUTI_E_CORRUPT_DATA;
    if(size>65536u)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    descriptor=(uint8_t *)d->host->alloc(d->host->user,size);if(!descriptor)return MAKTABASAUTI_E_NO_MEMORY;
    r=vm_read(d,descriptor,size);
    if(r==MAKTABASAUTI_OK)r=vm_descriptor(p,descriptor,size);
    d->host->free(d->host->user,descriptor);
    if(r!=MAKTABASAUTI_OK)return r;
    p->data_start=d->host->tell(d->host->user,d->rd);
    if(p->data_start<0)return MAKTABASAUTI_E_IO;
    aac_au_setup(d,&p->mi);
    return d->bsac_ready?MAKTABASAUTI_OK:MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
}
static maktabasauti_result_t vm_bad(vm_t *p,maktabasauti_result_t r){p->error=r;return r;}
/* Keep partial fields across WOULD_BLOCK. AudioVM does not byte-align
 * headers/payloads when seqNumLength + two start/end bits is not a byte. */
static maktabasauti_result_t vm_take(dec_t *d,vm_t *p,unsigned width,unsigned *value){
    while(p->field_have<width){
        unsigned take,part;
        if(!p->left){
            uint8_t byte;int64_t n=d->host->read(d->host->user,d->rd,&byte,1);
            if(n<0)return (maktabasauti_result_t)n;
            if(!n)return MAKTABASAUTI_EOF;
            p->byte=byte;p->left=8u-p->skip;p->skip=0;
        }
        take=width-p->field_have;if(take>p->left)take=p->left;
        if(p->bit_position>INT64_MAX-(int64_t)take)return MAKTABASAUTI_E_IO;
        part=(p->byte>>(p->left-take))&((1u<<take)-1u);
        p->field_value=(p->field_value<<take)|part;p->field_have+=take;
        p->left-=take;p->bit_position+=take;
    }
    *value=p->field_value;p->field_have=p->field_value=0;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t vm_collect(dec_t *d,vm_t *p,size_t *size){
    if(p->error!=MAKTABASAUTI_OK)return p->error;
    for(;;){
        if(!p->packet_size){
            while(p->header_have<4u){
                unsigned value,width=p->header_have<2u?8u:p->header_have==2u?2u:
                                     p->seq_bits[p->layer]?p->seq_bits[p->layer]:6u;
                maktabasauti_result_t r=vm_take(d,p,width,&value);
                if(r==MAKTABASAUTI_EOF){
                    /* Only final byte padding (0..7 zero bits) may follow
                     * a complete combined AU. A partial packet is an error. */
                    if(!p->header_have&&!p->layer&&!p->au_have&&p->field_have<8u&&!p->field_value)
                        return MAKTABASAUTI_EOF;
                    return vm_bad(p,MAKTABASAUTI_E_TRUNCATED);
                }
                if(r!=MAKTABASAUTI_OK)return r;
                if(p->header_have<2u)p->header[p->header_have]=(uint8_t)value;
                else if(p->header_have==2u)p->header[2]=(uint8_t)(value<<6);
                else if(!p->seq_bits[p->layer]&&value)return vm_bad(p,MAKTABASAUTI_E_CORRUPT_DATA);
                /* The legacy reference emits constant zero sequence numbers
                 * and ignores them when reading. They are syntax, not an
                 * enforced counter; do not impose increment or wrap semantics. */
                p->header_have++;
            }
            if(p->header[0]!=p->layer||!!(p->header[2]&0x80u)==!!p->fragment||
               !p->header[1]||p->header[1]>sizeof p->au-p->au_have)
                return vm_bad(p,MAKTABASAUTI_E_CORRUPT_DATA);
            p->packet_size=p->header[1];
        }
        while(p->packet_have<p->packet_size){
            unsigned value;maktabasauti_result_t r=vm_take(d,p,8,&value);
            if(r==MAKTABASAUTI_EOF)return vm_bad(p,MAKTABASAUTI_E_TRUNCATED);
            if(r!=MAKTABASAUTI_OK)return r;
            p->au[p->au_have+p->packet_have++]=(uint8_t)value;
        }
        p->au_have+=p->packet_size;p->packet_have=p->packet_size=p->header_have=0;
        p->fragment=!(p->header[2]&0x40u);
        if(p->fragment)continue;
        if(p->ep_config){p->esc_bytes[p->layer]=p->au_have-p->esc_start;p->esc_start=p->au_have;}
        if(++p->layer==p->streams){
            *size=p->au_have;p->au_have=0;p->layer=0;
            if(*size<8u||(((unsigned)p->au[0]<<3)|(p->au[1]>>5))!=*size)return vm_bad(p,MAKTABASAUTI_E_CORRUPT_DATA);
            if(p->ep_config){
                SautiAacBsacEsc cls[6];size_t offset=0,joined=0;
                for(unsigned c=0;c<p->streams;c++){
                    cls[c].data=p->au+offset;cls[c].bytes=p->esc_bytes[c];cls[c].bits=p->esc_bytes[c]*8u;
                    offset+=p->esc_bytes[c];
                }
                if(!sauti_aac_bsac_esc_join(cls,p->streams,p->au,sizeof p->au,&joined)||joined!=*size)
                    return vm_bad(p,MAKTABASAUTI_E_CORRUPT_DATA);
                p->esc_start=0;
            }
            return MAKTABASAUTI_OK;
        }
    }
}
static maktabasauti_result_t vm_fetch(dec_t *d){
    vm_t *p=(vm_t *)d->cptr;size_t size=0;maktabasauti_result_t r=vm_collect(d,p,&size);
    if(r==MAKTABASAUTI_OK){memcpy(d->frame+7,p->au,size);aac_au_wrap(d,&p->mi,(uint32_t)size);}
    return r;
}
static maktabasauti_result_t vm_scan(dec_t *d,int64_t resume,uint64_t *count,int *consistent){
    vm_t *p=(vm_t *)d->cptr,next=*p;size_t size;uint64_t total=1;maktabasauti_result_t r;
    *consistent=1;
    while((r=vm_collect(d,&next,&size))==MAKTABASAUTI_OK)total++;
    if(d->host->seek(d->host->user,d->rd,p->data_start+resume/8+(resume%8!=0),0)<0)return MAKTABASAUTI_E_NOT_SEEKABLE;
    if(r==MAKTABASAUTI_E_CORRUPT_DATA||r==MAKTABASAUTI_E_TRUNCATED)*consistent=0;
    else if(r!=MAKTABASAUTI_EOF)return r;
    *count=total;return MAKTABASAUTI_OK;
}
static int64_t vm_position(dec_t *d){
    return ((const vm_t *)d->cptr)->bit_position;
}
static maktabasauti_result_t vm_seek(dec_t *d,int64_t offset){
    vm_t *p=(vm_t *)d->cptr;
    if(offset<0||offset/8>INT64_MAX-p->data_start)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(d->host->seek(d->host->user,d->rd,p->data_start+offset/8,0)<0)return MAKTABASAUTI_E_NOT_SEEKABLE;
    p->esc_start=0;p->au_have=p->header_have=p->packet_size=p->packet_have=0;p->layer=p->fragment=0;p->error=MAKTABASAUTI_OK;
    p->byte=p->left=p->field_have=p->field_value=0;p->skip=(unsigned)(offset%8);p->bit_position=offset;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t vm_resync(dec_t *d){(void)d;return MAKTABASAUTI_E_CORRUPT_DATA;}
static void vm_release(dec_t *d){if(d->cptr)d->host->free(d->host->user,d->cptr);d->cptr=NULL;}
const aac_container_t aac_vm_container={"audiovm",vm_fetch,vm_resync,vm_scan,NULL,NULL,vm_release,vm_prepare,vm_seek,vm_position,NULL,0};
int aac_vm_probe(const uint8_t *p,size_t n){return p&&n>=5u&&!memcmp(p,".mp4\n",5);}
