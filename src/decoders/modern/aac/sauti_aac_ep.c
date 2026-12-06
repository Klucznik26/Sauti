#include "sauti_aac_ep.h"
#include <string.h>
static int read_bits(const uint8_t *data,size_t bits,size_t *pos,unsigned width,unsigned *out){
    if(*pos>bits||width>bits-*pos)return 0;
    unsigned value=0;
    for(unsigned i=0;i<width;i++){value=(value<<1)|((data[*pos/8u]>>(7u-*pos%8u))&1u);(*pos)++;}
    *out=value;return 1;
}
static int scan(const uint8_t *data,size_t bits,size_t start,SautiAacEpConfig *out,SautiAacEpSet *sets,SautiAacEpClass *classes){
    SautiAacEpConfig c;size_t pos=start;memset(&c,0,sizeof c);c.start_bit=start;
#define READ(n,field) do{if(!read_bits(data,bits,&pos,(n),&(field)))return 0;}while(0)
    READ(8,c.set_count);READ(2,c.interleave);READ(3,c.bit_stuffing);READ(3,c.concatenated_frames);
    if(c.interleave==3u||c.bit_stuffing>1u||!c.concatenated_frames)return 0;
    for(unsigned i=0;i<c.set_count;i++){
        SautiAacEpSet set;memset(&set,0,sizeof set);set.first_class=c.class_count;
        READ(6,set.class_count);
        for(unsigned j=0;j<set.class_count;j++){
            SautiAacEpClass cl;memset(&cl,0,sizeof cl);cl.output_order=j;
            READ(1,cl.length_escape);READ(1,cl.rate_escape);READ(1,cl.crclen_escape);
            if(c.concatenated_frames!=1u)READ(1,cl.concatenate);
            READ(2,cl.fec_type);if(cl.fec_type==3u)return 0;
            if(!cl.fec_type)READ(1,cl.termination);
            if(c.interleave==2u)READ(2,cl.interleave);
            if(cl.fec_type&&cl.interleave==2u)return 0;
            READ(1,cl.optional);
            if(cl.length_escape)READ(4,cl.length_bits);else READ(16,cl.length);
            if(!cl.rate_escape){READ(cl.fec_type?7u:5u,cl.rate);if(!cl.fec_type&&cl.rate>24u)return 0;}
            if(!cl.crclen_escape){READ(5,cl.crc);if(cl.crc>18u)return 0;}
            if(classes)classes[c.class_count+j]=cl;
        }
        READ(1,set.reordered);
        if(set.reordered)for(unsigned j=0;j<set.class_count;j++){
            unsigned order;READ(6,order);
            if(classes)classes[c.class_count+j].output_order=order;
        }
        c.class_count+=set.class_count;if(sets)sets[i]=set;
    }
    READ(1,c.header_protection);
    if(c.header_protection){READ(5,c.header_rate);READ(5,c.header_crc);if(c.header_rate>24u||c.header_crc>18u)return 0;}
    /* Cor.1:2002 removes the outer SRS field; next bit belongs to ASC. */
#undef READ
    c.bits=pos;*out=c;return 1;
}
int sauti_aac_ep_config_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    SautiAacEpConfig *out,SautiAacEpSet *sets,size_t set_capacity,SautiAacEpClass *classes,size_t class_capacity){
    SautiAacEpConfig c;
    if(!data||!cursor||!out||*cursor>bit_count||
       ((sets==NULL)!=(classes==NULL))||(!sets&&(set_capacity||class_capacity))||
       !scan(data,bit_count,*cursor,&c,NULL,NULL))return 0;
    if(sets){
        if(set_capacity<c.set_count||class_capacity<c.class_count)return 0;
        /* Validation precedes any writes to caller arrays. With stable,
         * nonoverlapping input the second traversal cannot fail. */
        if(!scan(data,bit_count,*cursor,&c,sets,classes))return 0;
    }
    *out=c;*cursor=c.bits;return 1;
}

int sauti_aac_ep_crc_width(unsigned escape,unsigned selector,unsigned *width){
    static const unsigned in_band[8]={0,6,8,10,12,14,16,32};
    if(!width||escape>1u||selector>(escape?7u:18u))return 0;
    *width=escape?in_band[selector]:selector<=16u?selector:selector==17u?24u:32u;return 1;
}
static int crc_parameters(unsigned width,uint32_t *mask,uint32_t *polynomial){
    /* Lower coefficients, highest term implicit; ISO 1.8.4.5 + Cor.1:2002. */
    static const uint32_t polynomials[19]={0,0x1,0x3,0x3,0xd,0x15,0x2f,0x45,0x7,
        0x127,0x233,0x41b,0x80f,0x10f5,0x202d,0x4cc5,0x1021,0x800063,0x04c11db7};
    unsigned index;
    if(width<=16u)index=width;else if(width==24u)index=17u;else if(width==32u)index=18u;else return 0;
    *mask=width==32u?UINT32_MAX:((UINT32_C(1)<<width)-1u);
    *polynomial=polynomials[index];return 1;
}
int sauti_aac_ep_crc_init(SautiAacEpCrc *state,unsigned width){
    uint32_t mask,polynomial;
    if(!state||!crc_parameters(width,&mask,&polynomial))return 0;
    state->width=width;state->remainder=0;return 1;
}
int sauti_aac_ep_crc_update(SautiAacEpCrc *state,const uint8_t *data,size_t bit_count,size_t start,size_t length){
    uint32_t mask,polynomial;
    if(!state||(!data&&length)||start>bit_count||length>bit_count-start||
       !crc_parameters(state->width,&mask,&polynomial)||(state->remainder&~mask))return 0;
    uint32_t remainder=state->remainder;
    if(state->width)for(size_t i=0;i<length;i++){
        size_t bit=start+i;
        unsigned feedback=(remainder>>(state->width-1u))^((data[bit/8u]>>(7u-bit%8u))&1u);
        remainder=(remainder<<1)&mask;
        if(feedback&1u)remainder^=polynomial;
    }
    state->remainder=remainder;return 1;
}
int sauti_aac_ep_crc_verify(const uint8_t *data,size_t bit_count,size_t start,size_t payload_bits,unsigned width,int *valid){
    SautiAacEpCrc c;
    if(!valid||start>bit_count||payload_bits>bit_count-start||width>bit_count-start-payload_bits||
       (!data&&(payload_bits||width))||!sauti_aac_ep_crc_init(&c,width)||
       !sauti_aac_ep_crc_update(&c,data,bit_count,start,payload_bits))return 0;
    uint32_t expected=0;
    for(unsigned i=0;i<width;i++){
        size_t bit=start+payload_bits+i;
        expected=(expected<<1)|((data[bit/8u]>>(7u-bit%8u))&1u);
    }
    *valid=expected==(c.remainder^(width==32u?UINT32_MAX:((UINT32_C(1)<<width)-1u)));return 1;
}

/* Generator polynomials include their leading term. Golay's spurious x^3
 * in the 2001 edition is removed by Cor.1:2002, subclause 1.8.4.3. */
static int header_parameters(unsigned bits,unsigned *parity,unsigned *radius,uint32_t *polynomial){
    if(bits<1u||bits>16u)return 0;
    if(bits<=2u){*parity=2u*bits;*radius=1;*polynomial=0;}
    else if(bits<=4u){*parity=3;*radius=1;*polynomial=0xb;}
    else if(bits<=7u){*parity=8;*radius=2;*polynomial=0x1d1;}
    else if(bits<=12u){*parity=11;*radius=3;*polynomial=0xae3;}
    else {*parity=15;*radius=3;*polynomial=0x8faf;}
    return 1;
}
int sauti_aac_ep_header_code(unsigned information_bits,unsigned *code_bits,unsigned *radius){
    unsigned parity,t;uint32_t polynomial;
    if(!code_bits||!radius||code_bits==radius||
       !header_parameters(information_bits,&parity,&t,&polynomial))return 0;
    *code_bits=information_bits+parity;*radius=t;return 1;
}
static uint32_t header_syndrome(uint32_t word,unsigned bits,unsigned parity,uint32_t polynomial){
    for(unsigned i=bits;i>parity;i--)if(word&(UINT32_C(1)<<(i-1u)))word^=polynomial<<(i-1u-parity);
    return word;
}
int sauti_aac_ep_header_decode(unsigned information_bits,uint32_t codeword,
    uint32_t *information,unsigned *corrected_bits){
    unsigned parity,t;uint32_t polynomial;
    if(!information||!corrected_bits||(void *)information==(void *)corrected_bits||
       !header_parameters(information_bits,&parity,&t,&polynomial))return -1;
    unsigned n=information_bits+parity;
    if(codeword>>n)return -1;
    if(information_bits<=2u){
        /* Information first; parity contains two copies per information bit,
         * in information-bit order. Each repetition codeword is independent. */
        uint32_t value=0;unsigned corrected=0;
        for(unsigned i=0;i<information_bits;i++){
            unsigned ones=((codeword>>(parity+i))&1u)+
                ((codeword>>(2u*i+1u))&1u)+((codeword>>(2u*i))&1u);
            if(ones>=2u)value|=UINT32_C(1)<<i;
            if(ones==1u||ones==2u)corrected++;
        }
        *information=value;*corrected_bits=corrected;return 1;
    }
    uint32_t target=header_syndrome(codeword,n,parity,polynomial),error=0,single[31];
    unsigned corrected=0;
    if(target){
        /* Enumerate bounded-weight error syndromes, not candidate messages.
         * At most 4991 nonzero patterns; a 31-entry local table suffices.
         * Searching only transmitted bits enforces shortening automatically. */
        for(unsigned i=0;i<n;i++)single[i]=header_syndrome(UINT32_C(1)<<i,n,parity,polynomial);
        for(unsigned i=0;i<n;i++)if(single[i]==target){error=UINT32_C(1)<<i;corrected=1;goto found;}
        if(t>=2u)for(unsigned i=0;i<n;i++)for(unsigned j=i+1u;j<n;j++)
            if((single[i]^single[j])==target){error=(UINT32_C(1)<<i)|(UINT32_C(1)<<j);corrected=2;goto found;}
        if(t>=3u)for(unsigned i=0;i<n;i++)for(unsigned j=i+1u;j<n;j++)for(unsigned k=j+1u;k<n;k++)
            if((single[i]^single[j]^single[k])==target){error=(UINT32_C(1)<<i)|(UINT32_C(1)<<j)|(UINT32_C(1)<<k);corrected=3;goto found;}
        return 0;
    }
found:
    *information=(codeword^error)>>parity;*corrected_bits=corrected;return 1;
}

int sauti_aac_ep_header_read(const uint8_t *data,size_t bit_count,size_t *cursor,
    unsigned information_bits,uint32_t *information,unsigned *corrected_bits){
    unsigned n,t,corrected;uint32_t value;unsigned packed;size_t pos;
    if(!data||!cursor||!information||!corrected_bits||
       (void *)information==(void *)corrected_bits||
       (void *)cursor==(void *)information||(void *)cursor==(void *)corrected_bits||
       !sauti_aac_ep_header_code(information_bits,&n,&t))return -1;
    pos=*cursor;
    if(pos>bit_count||n>bit_count-pos)return -1;
    if(!read_bits(data,bit_count,&pos,n,&packed))return -1;
    int result=sauti_aac_ep_header_decode(information_bits,(uint32_t)packed,&value,&corrected);
    if(result!=1)return result;
    *information=value;*corrected_bits=corrected;*cursor=pos;return 1;
}

/* Validate extracted metadata before indexing caller arrays. Expansion is
 * bounded by basic-header capacity, without constructing up to 65536 sets. */
static int frame_configuration(const SautiAacEpConfig *c,const SautiAacEpSet *sets,
    size_t set_capacity,const SautiAacEpClass *classes,size_t class_capacity,unsigned *expanded){
    if(!c||!sets||!c->set_count||c->set_count>255u||set_capacity<c->set_count||
       c->class_count>16065u||class_capacity<c->class_count||(!classes&&c->class_count)||
       c->interleave>2u||c->bit_stuffing>1u||!c->concatenated_frames||c->concatenated_frames>7u||
       c->header_protection>1u||c->header_rate>24u||c->header_crc>18u||c->rs_capability)return -1;
    unsigned total=0,consumed=0;int unsupported=c->interleave!=0u;
    for(unsigned i=0;i<c->set_count;i++){
        const SautiAacEpSet *s=&sets[i];unsigned optional=0;uint64_t seen=0;
        if(s->first_class!=consumed||s->class_count>63u||s->class_count>c->class_count-consumed||s->reordered>1u)return -1;
        for(unsigned j=0;j<s->class_count;j++){
            const SautiAacEpClass *cl=&classes[consumed+j];
            if(cl->length_escape>1u||cl->rate_escape>1u||cl->crclen_escape>1u||
               cl->concatenate>1u||cl->fec_type>2u||cl->termination>1u||cl->interleave>3u||
               cl->optional>1u||(cl->length_escape?cl->length_bits>15u:cl->length>65535u)||
               (!cl->rate_escape&&cl->rate>(cl->fec_type?127u:24u))||(!cl->crclen_escape&&cl->crc>18u))return -1;
            optional+=cl->optional;
            if(s->reordered){
                if(cl->output_order>=s->class_count)return -1;
                uint64_t bit=UINT64_C(1)<<cl->output_order;
                if(seen&bit)return -1;
                seen|=bit;
            }
        }
        if(optional>16u)unsupported=1;
        else {
            unsigned count=1u<<optional;
            if(count>65536u-total)unsupported=1;else total+=count;
        }
        consumed+=s->class_count;
    }
    if(consumed!=c->class_count)return -1;
    if(unsupported)return -2;
    *expanded=total;return 1;
}
int sauti_aac_ep_frame_header_parse(const uint8_t *data,size_t bit_count,size_t *cursor,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpFrameHeader *header,
    SautiAacEpFrameClass *frame_classes,size_t frame_capacity){
    SautiAacEpFrameHeader h;SautiAacEpFrameClass resolved[63];unsigned expanded;
    if(!cursor||!header||(!data&&bit_count)||*cursor>bit_count||(!frame_classes&&frame_capacity))return -1;
    int status=frame_configuration(config,sets,set_capacity,classes,class_capacity,&expanded);
    if(status!=1)return status;
    memset(&h,0,sizeof h);h.start_bit=*cursor;h.expanded_set_count=expanded;
    size_t pos=*cursor;unsigned pred_bits=0,corrected=0;
    for(unsigned max=expanded-1u;max;max>>=1)pred_bits++;
    uint32_t choice=0;
    if(pred_bits&&sauti_aac_ep_header_read(data,bit_count,&pos,pred_bits,&choice,&corrected)!=1)return 0;
    if(choice>=expanded)return 0;
    h.set_index=(unsigned)choice;h.corrected_bits=corrected;
    unsigned local=(unsigned)choice;
    for(unsigned i=0;i<config->set_count;i++){
        unsigned optional=0;
        for(unsigned j=0;j<sets[i].class_count;j++)optional+=classes[sets[i].first_class+j].optional;
        unsigned count=1u<<optional;
        if(local<count){h.source_set=i;break;}
        local-=count;
    }
    const SautiAacEpSet *s=&sets[h.source_set];
    /* Optional-set bits are numbered in original configuration order, before
     * applying the class_attrib() traversal k=class_output_order[j]. */
    unsigned char present[63];unsigned option=0;
    for(unsigned j=0;j<s->class_count;j++){
        const SautiAacEpClass *cl=&classes[s->first_class+j];
        present[j]=1;
        if(cl->optional){present[j]=(unsigned char)!((local>>option)&1u);option++;}
    }
    unsigned attribute_bits=config->bit_stuffing?3u:0u;
    for(unsigned j=0;j<s->class_count;j++){
        unsigned k=s->reordered?classes[s->first_class+j].output_order:j;
        if(!present[k])continue;
        unsigned index=s->first_class+k;const SautiAacEpClass *cl=&classes[index];
        SautiAacEpFrameClass *r=&resolved[h.class_count++];
        memset(r,0,sizeof *r);r->source_class=index;
        r->fec_type=cl->fec_type;
        r->until_end=cl->length_escape&&!cl->length_bits;
        r->information_bits=cl->length_escape?0u:cl->length;
        r->rate=cl->rate;
        if(!cl->crclen_escape&&!sauti_aac_ep_crc_width(0,cl->crc,&r->crc_bits))return -1;
        attribute_bits+=(cl->length_escape?cl->length_bits:0u)+(cl->rate_escape?3u:0u)+(cl->crclen_escape?3u:0u);
    }
    if(frame_classes&&frame_capacity<h.class_count)return -1;
    for(unsigned i=0;i+1u<h.class_count;i++)if(resolved[i].until_end)return 0;
    if(attribute_bits>16u)return -2;
    uint32_t attributes=0;corrected=0;
    if(attribute_bits&&sauti_aac_ep_header_read(data,bit_count,&pos,attribute_bits,&attributes,&corrected)!=1)return 0;
    h.corrected_bits+=corrected;
    unsigned remaining=attribute_bits;
    for(unsigned i=0;i<h.class_count;i++){
        SautiAacEpFrameClass *r=&resolved[i];const SautiAacEpClass *cl=&classes[r->source_class];
        if(cl->length_escape&&cl->length_bits){
            remaining-=cl->length_bits;r->information_bits=(attributes>>remaining)&((1u<<cl->length_bits)-1u);
        }
        if(cl->rate_escape){
            static const unsigned rates[8]={0,3,4,6,8,12,16,24};
            static const unsigned rs_rates[8]={0,1,2,4,8,16,32,64};
            remaining-=3u;
            unsigned selector=(attributes>>remaining)&7u;
            r->rate=cl->fec_type?rs_rates[selector]:rates[selector];
        }
        if(cl->crclen_escape){
            remaining-=3u;
            if(!sauti_aac_ep_crc_width(1,(attributes>>remaining)&7u,&r->crc_bits))return -1;
        }
    }
    for(unsigned i=0;i<h.class_count;i++){
        const SautiAacEpFrameClass *r=&resolved[i];
        if(r->fec_type&&!r->until_end&&(r->information_bits&7u))return 0;
        if(r->fec_type==2u){
            if(i+1u==h.class_count||!resolved[i+1u].fec_type||resolved[i+1u].rate!=r->rate)return 0;
        }
    }
    if(config->bit_stuffing)h.stuffing_bits=attributes&7u;
    h.bits=pos;
    if(frame_classes&&h.class_count)memcpy(frame_classes,resolved,h.class_count*sizeof *resolved);
    *header=h;*cursor=pos;return 1;
}

/* Small per-call field tables avoid initialization races and global state. */
typedef struct { uint8_t exponent[510],logarithm[256]; } EpRsField;
static void rs_field(EpRsField *f){
    unsigned x=1;memset(f,0,sizeof *f);
    for(unsigned i=0;i<255u;i++){
        f->exponent[i]=(uint8_t)x;f->logarithm[x]=(uint8_t)i;
        x<<=1;if(x&256u)x^=0x11du;
    }
    for(unsigned i=255;i<510u;i++)f->exponent[i]=f->exponent[i-255u];
}
static uint8_t rs_mul(const EpRsField *f,uint8_t a,uint8_t b){
    return a&&b?f->exponent[(unsigned)f->logarithm[a]+f->logarithm[b]]:0;
}
/* Caller establishes a nonzero denominator. */
static uint8_t rs_div(const EpRsField *f,uint8_t a,uint8_t b){
    return a?f->exponent[(unsigned)f->logarithm[a]+255u-f->logarithm[b]]:0;
}
static uint8_t rs_eval(const EpRsField *f,const uint8_t *poly,unsigned count,uint8_t x){
    uint8_t result=0;
    for(unsigned i=count;i;i--)result=rs_mul(f,result,x)^poly[i-1u];
    return result;
}
/* The polynomial is parity + x^(2k)*information, both low coefficient first.
 * High zero coefficients from shortening need not be explicitly stored. */
static unsigned rs_wire_index(unsigned coefficient,unsigned data,unsigned parity){
    return coefficient<parity?data+coefficient:coefficient-parity;
}
static int rs_syndromes(const EpRsField *f,const uint8_t *word,unsigned n,unsigned parity,uint8_t *out){
    int nonzero=0;unsigned data=n-parity;
    for(unsigned j=0;j<parity;j++){
        uint8_t sum=0,x=f->exponent[j+1u];
        for(unsigned i=n;i;i--)sum=rs_mul(f,sum,x)^word[rs_wire_index(i-1u,data,parity)];
        out[j]=sum;nonzero|=sum;
    }
    return nonzero;
}
int sauti_aac_ep_rs_decode(uint8_t *word,size_t length,unsigned capability,unsigned *corrected_bytes){
    if(!corrected_bytes||(!word&&length)||capability>127u||length>255u||
       (capability&&length<=2u*capability))return -1;
    if(!capability){*corrected_bytes=0;return 1;}
    unsigned n=(unsigned)length,parity=2u*capability;
    EpRsField f;uint8_t syndrome[254],locator[255]={1},previous[255]={1},saved[255];
    uint8_t omega[254]={0},work[255];rs_field(&f);
    if(!rs_syndromes(&f,word,n,parity,syndrome)){*corrected_bytes=0;return 1;}
    /* Berlekamp-Massey on S1..S(2k), locator coefficients ascending. */
    unsigned degree=0,shift=1;uint8_t last=1;
    for(unsigned step=0;step<parity;step++){
        uint8_t discrepancy=syndrome[step];
        for(unsigned i=1;i<=degree;i++)discrepancy^=rs_mul(&f,locator[i],syndrome[step-i]);
        if(!discrepancy){shift++;continue;}
        memcpy(saved,locator,sizeof saved);
        uint8_t scale=rs_div(&f,discrepancy,last);
        for(unsigned i=0;i+shift<=parity;i++)locator[i+shift]^=rs_mul(&f,scale,previous[i]);
        if(2u*degree<=step){
            degree=step+1u-degree;
            if(degree>capability)return 0;
            memcpy(previous,saved,sizeof previous);last=discrepancy;shift=1;
        }else shift++;
    }
    if(!degree)return 0;
    /* Omega=(S*locator) mod z^(2k). */
    for(unsigned j=0;j<parity;j++)for(unsigned i=0;i<=degree&&i<=j;i++)
        omega[j]^=rs_mul(&f,locator[i],syndrome[j-i]);
    memcpy(work,word,n);unsigned roots=0;
    for(unsigned position=0;position<n;position++){
        uint8_t inverse=f.exponent[255u-position];
        if(rs_eval(&f,locator,degree+1u,inverse))continue;
        if(++roots>degree)return 0;
        uint8_t derivative=0;
        for(unsigned i=degree;i;i--)derivative=rs_mul(&f,derivative,inverse)^((i&1u)?locator[i]:0);
        if(!derivative)return 0;
        /* First generator root is alpha^1, so Forney needs no extra X factor. */
        uint8_t magnitude=rs_div(&f,rs_eval(&f,omega,parity,inverse),derivative);
        if(!magnitude)return 0;
        work[rs_wire_index(position,n-parity,parity)]^=magnitude;
    }
    /* Searching only transmitted coefficients rejects roots in omitted zeros.
     * Recheck every syndrome before publishing any corrected byte. */
    if(roots!=degree||rs_syndromes(&f,work,n,parity,syndrome))return 0;
    memcpy(word,work,n);*corrected_bytes=roots;return 1;
}

int sauti_aac_ep_rs_class_layout(size_t data_bytes,unsigned capability,size_t *wire_bytes,size_t *parts){
    if(!wire_bytes||!parts||wire_bytes==parts||capability>127u)return 0;
    size_t count=0,bytes=data_bytes;
    if(capability&&data_bytes){
        size_t maximum=255u-2u*capability;
        count=data_bytes/maximum+(data_bytes%maximum!=0u);
        if(count>(SIZE_MAX-data_bytes)/(2u*capability))return 0;
        bytes+=count*(2u*capability);
    }
    *wire_bytes=bytes;*parts=count;return 1;
}
static int rs_overlap(const void *a,size_t a_bytes,const void *b,size_t b_bytes){
    if(!a_bytes||!b_bytes)return 0;
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    /* Compare differences instead of adding potentially overflowing sizes. */
    return x<=y?y-x<a_bytes:x-y<b_bytes;
}
int sauti_aac_ep_rs_class_decode(uint8_t *wire,size_t wire_bytes,size_t data_bytes,
    unsigned capability,uint8_t *scratch,size_t scratch_capacity,size_t *corrected_bytes){
    size_t expected,parts;
    if(!corrected_bytes||(!wire&&wire_bytes)||
       !sauti_aac_ep_rs_class_layout(data_bytes,capability,&expected,&parts)||wire_bytes!=expected||
       rs_overlap(wire,wire_bytes,corrected_bytes,sizeof *corrected_bytes))return -1;
    if(!parts){*corrected_bytes=0;return 1;}
    if(!scratch||scratch_capacity<wire_bytes||rs_overlap(wire,wire_bytes,scratch,wire_bytes)||
       rs_overlap(scratch,wire_bytes,corrected_bytes,sizeof *corrected_bytes))return -1;
    memcpy(scratch,wire,wire_bytes);
    size_t offset=0,parity_offset=data_bytes,total=0;
    unsigned parity=2u*capability,maximum=255u-parity;
    uint8_t word[255];
    for(size_t part=0;part<parts;part++){
        size_t take=data_bytes-offset;if(take>maximum)take=maximum;
        memcpy(word,scratch+offset,take);memcpy(word+take,scratch+parity_offset,parity);
        unsigned changed=0;
        int result=sauti_aac_ep_rs_decode(word,take+parity,capability,&changed);
        if(result!=1)return result;
        memcpy(scratch+offset,word,take);memcpy(scratch+parity_offset,word+take,parity);
        total+=changed;offset+=take;parity_offset+=parity;
    }
    memcpy(wire,scratch,wire_bytes);*corrected_bytes=total;return 1;
}
