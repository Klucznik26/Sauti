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
/* At most 63 classes, each with 15 length + 3 rate + 3 CRC bits, plus
 * three stuffing bits. Bounded syntax permits local storage without malloc. */
#define EP_ATTRIBUTE_MAX (63u*21u+3u)
#define EP_HEADER_BYTES ((EP_ATTRIBUTE_MAX+32u+7u)/8u)
static int header_information(const uint8_t *data,size_t bit_count,size_t *cursor,
    unsigned bits,const SautiAacEpConfig *config,uint8_t *decoded,unsigned *distance){
    if(bits>EP_ATTRIBUTE_MAX)return -2;
    if(bits<=16u){
        uint32_t value=0;unsigned corrected=0;
        if(bits&&sauti_aac_ep_header_read(data,bit_count,cursor,bits,&value,&corrected)!=1)return 0;
        memset(decoded,0,(bits+7u)/8u);
        for(unsigned i=0;i<bits;i++)if((value>>(bits-1u-i))&1u)decoded[i/8u]|=(uint8_t)(0x80u>>(i%8u));
        *distance=corrected;return 1;
    }
    unsigned crc=4,rate=8;
    if(config->header_protection){
        rate=config->header_rate;
        if(!sauti_aac_ep_crc_width(0,config->header_crc,&crc))return -1;
    }
    uint8_t scratch[EP_HEADER_BYTES+2u*(EP_ATTRIBUTE_MAX+32u+4u)];
    size_t coded,needed,pos=*cursor;
    if(!sauti_aac_ep_srcpc_layout(bits+crc,rate,0,1,&coded,&needed)||needed>sizeof scratch)return -1;
    if(pos>bit_count||coded>bit_count-pos)return 0;
    SautiAacEpSrcpcResult r;
    if(sauti_aac_ep_srcpc_decode(data,bit_count,&pos,bits+crc,rate,0,0,1,
        decoded,EP_HEADER_BYTES,scratch,sizeof scratch,&r)!=1)return 0;
    if(crc){
        int valid;
        if(!sauti_aac_ep_crc_verify(decoded,bits+crc,0,bits,crc,&valid)||!valid)return 0;
    }
    *cursor=pos;*distance=(unsigned)r.distance;return 1;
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
    uint8_t attributes[EP_HEADER_BYTES];corrected=0;
    status=header_information(data,bit_count,&pos,attribute_bits,config,attributes,&corrected);
    if(status!=1)return status;
    h.corrected_bits+=corrected;
    size_t attribute_cursor=0;
    for(unsigned i=0;i<h.class_count;i++){
        SautiAacEpFrameClass *r=&resolved[i];const SautiAacEpClass *cl=&classes[r->source_class];
        if(cl->length_escape&&cl->length_bits){
            if(!read_bits(attributes,attribute_bits,&attribute_cursor,cl->length_bits,&r->information_bits))return 0;
        }
        if(cl->rate_escape){
            static const unsigned rates[8]={0,3,4,6,8,12,16,24};
            static const unsigned rs_rates[8]={0,1,2,4,8,16,32,64};
            unsigned selector;
            if(!read_bits(attributes,attribute_bits,&attribute_cursor,3,&selector))return 0;
            r->rate=cl->fec_type?rs_rates[selector]:rates[selector];
        }
        if(cl->crclen_escape){
            unsigned selector;
            if(!read_bits(attributes,attribute_bits,&attribute_cursor,3,&selector)||
               !sauti_aac_ep_crc_width(1,selector,&r->crc_bits))return 0;
        }
    }
    for(unsigned i=0;i<h.class_count;i++){
        const SautiAacEpFrameClass *r=&resolved[i];
        if(r->fec_type&&!r->until_end&&(r->information_bits&7u))return 0;
        if(r->fec_type==2u){
            if(i+1u==h.class_count||!resolved[i+1u].fec_type||resolved[i+1u].rate!=r->rate)return 0;
        }
    }
    if(config->bit_stuffing&&!read_bits(attributes,attribute_bits,&attribute_cursor,3,&h.stuffing_bits))return 0;
    if(attribute_cursor!=attribute_bits)return 0;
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

typedef struct {
    unsigned first,count,capability,unknown;
    size_t data_bytes,wire_bytes;
} EpRsGroup;
/* Lower bound in a strictly increasing layout, retaining parity gaps. */
static int rs_class_inverse(size_t wire_bytes,unsigned capability,size_t *data_bytes){
    size_t low=0,high=wire_bytes;
    while(low<high){
        size_t mid=low+(high-low)/2u,bytes,parts;
        if(!sauti_aac_ep_rs_class_layout(mid,capability,&bytes,&parts)||bytes>=wire_bytes)high=mid;
        else low=mid+1u;
    }
    size_t bytes,parts;
    if(!sauti_aac_ep_rs_class_layout(low,capability,&bytes,&parts)||bytes!=wire_bytes)return 0;
    *data_bytes=low;return 1;
}
static int frame_disjoint(const uint8_t *data,size_t input_bytes,const SautiAacEpConfig *config,
    const SautiAacEpSet *sets,const SautiAacEpClass *classes,size_t *cursor,void *result,size_t result_size,
    uint8_t *payload,size_t payload_bytes,uint8_t *scratch,size_t scratch_bytes){
    const void *inputs[4]={data,config,sets,classes};
    size_t input_sizes[4]={input_bytes,sizeof *config,config->set_count*sizeof *sets,config->class_count*sizeof *classes};
    const void *outputs[4]={cursor,result,payload,scratch};
    size_t output_sizes[4]={sizeof *cursor,result_size,payload_bytes,scratch_bytes};
    for(unsigned i=0;i<4;i++){
        for(unsigned j=0;j<4;j++)if(rs_overlap(outputs[i],output_sizes[i],inputs[j],input_sizes[j]))return 0;
        for(unsigned j=0;j<i;j++)if(rs_overlap(outputs[i],output_sizes[i],outputs[j],output_sizes[j]))return 0;
    }
    return 1;
}
int sauti_aac_ep_rs_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,size_t frame_bits,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpRsFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity){
    if(!cursor||!result||(!data&&bit_count)||*cursor>bit_count||
       (!payload&&payload_capacity)||(!scratch&&scratch_capacity))return -1;
    if(frame_bits>bit_count-*cursor||frame_bits%8u)return 0;
    size_t end=*cursor+frame_bits,pos=*cursor;
    SautiAacEpRsFrame f;SautiAacEpFrameClass active[63];EpRsGroup groups[63];
    size_t lengths[63],encoded[63],offsets[63];memset(&f,0,sizeof f);f.end_bit=end;
    int status=sauti_aac_ep_frame_header_parse(data,end,&pos,config,sets,set_capacity,
        classes,class_capacity,&f.header,active,63);
    if(status!=1)return status;
    if(config->concatenated_frames!=1u)return -2;
    size_t available=end-pos;
    if(available<f.header.stuffing_bits)return 0;
    available-=f.header.stuffing_bits;
    if(available%8u)return 0;
    available/=8u;
    unsigned first=0;size_t known_wire=0,maximum_wire=0;
    memset(groups,0,sizeof groups);
    for(unsigned i=0;i<f.header.class_count;i++){
        if(!active[i].fec_type)return -2;
        lengths[i]=active[i].information_bits/8u;
        if(lengths[i]&&(active[i].crc_bits%8u))return -2;
        encoded[i]=lengths[i]+(lengths[i]?active[i].crc_bits/8u:0u);
        EpRsGroup *g=&groups[f.rs_groups];
        if(i==first){g->first=i;g->capability=active[i].rate;}
        if(encoded[i]>SIZE_MAX-g->data_bytes)return 0;
        g->data_bytes+=encoded[i];g->count++;g->unknown|=active[i].until_end;
        if(active[i].fec_type==1u){
            size_t parts;
            if(g->unknown){
                size_t total;
                if(!rs_class_inverse(available-known_wire,g->capability,&total)||total<g->data_bytes)return 0;
                encoded[i]=total-g->data_bytes;
                if(encoded[i]){
                    if(active[i].crc_bits%8u)return -2;
                    size_t crc_bytes=active[i].crc_bits/8u;
                    if(encoded[i]<=crc_bytes)return 0; /* empty class has no CRC */
                    lengths[i]=encoded[i]-crc_bytes;
                }
                g->data_bytes=total;
            }
            if(!sauti_aac_ep_rs_class_layout(g->data_bytes,g->capability,&g->wire_bytes,&parts)||
               g->wire_bytes>available-known_wire)return 0;
            known_wire+=g->wire_bytes;
            if(g->wire_bytes>maximum_wire)maximum_wire=g->wire_bytes;
            f.rs_groups++;first=i+1u;
        }
    }
    if(known_wire!=available)return 0;
    for(unsigned i=0;i<f.header.class_count;i++){
        if(lengths[i]>SIZE_MAX-f.data_bytes)return 0;
        f.data_bytes+=lengths[i];offsets[i]=0;
        for(unsigned j=0;j<f.header.class_count;j++)
            if(active[j].source_class<active[i].source_class)offsets[i]+=lengths[j];
    }
    if(maximum_wire>(SIZE_MAX-f.data_bytes)/2u)return -1;
    f.scratch_bytes=f.data_bytes+2u*maximum_wire;
    int query=!payload&&!payload_capacity&&!scratch&&!scratch_capacity;
    if(!query&&(!payload||payload_capacity<f.data_bytes||scratch_capacity<f.scratch_bytes||
       (!scratch&&f.scratch_bytes)))return -1;
    size_t input_bytes=bit_count/8u+(bit_count%8u!=0u);
    if(!frame_disjoint(data,input_bytes,config,sets,classes,cursor,result,sizeof *result,
        payload,query?0:f.data_bytes,scratch,query?0:f.scratch_bytes))return -1;
    if(!query){
        uint8_t *wire=scratch?scratch+f.data_bytes:NULL;
        uint8_t *work=wire?wire+maximum_wire:NULL;
        for(size_t group=0;group<f.rs_groups;group++){
            const EpRsGroup *g=&groups[group];
            for(size_t i=0;i<g->wire_bytes;i++){
                unsigned value;
                if(!read_bits(data,end,&pos,8,&value))return 0;
                wire[i]=(uint8_t)value;
            }
            size_t corrected=0;
            status=sauti_aac_ep_rs_class_decode(wire,g->wire_bytes,g->data_bytes,
                g->capability,work,maximum_wire,&corrected);
            if(status!=1)return status;
            f.corrected_bytes+=corrected;
            size_t within=0;
            for(unsigned j=g->first;j<g->first+g->count;j++){
                if(lengths[j]&&active[j].crc_bits){
                    int valid;
                    if(!sauti_aac_ep_crc_verify(wire+within,encoded[j]*8u,0,lengths[j]*8u,active[j].crc_bits,&valid)||!valid)return 0;
                    f.crc_checked++;
                }
                if(lengths[j])memcpy(scratch+offsets[j],wire+within,lengths[j]);
                within+=encoded[j];
            }
        }
        if(f.data_bytes)memcpy(payload,scratch,f.data_bytes);
        f.payload_checked=1;
    }
    *result=f;*cursor=end;return 1;
}

/* Table 1.61 (2009), equivalent to 1.40 corrected by Cor.1:2002.
 * Each successive parity lane fills this eight-column palette. */
static unsigned srcpc_mask(unsigned rate,unsigned phase){
    static const uint8_t palette[9]={0,0x80,0x88,0xa8,0xaa,0xea,0xee,0xfe,0xff};
    unsigned mask=1;
    for(unsigned lane=1;lane<4;lane++){
        unsigned count=rate>8u*(lane-1u)?rate-8u*(lane-1u):0u;
        if(count>8u)count=8u;
        if(palette[count]&(0x80u>>phase))mask|=1u<<lane;
    }
    return mask;
}
static unsigned srcpc_weight(unsigned bits){
    return (bits&1u)+((bits>>1)&1u)+((bits>>2)&1u)+((bits>>3)&1u);
}
int sauti_aac_ep_srcpc_layout(size_t information_bits,unsigned rate,unsigned phase,
    unsigned terminated,size_t *coded_bits,size_t *scratch_bytes){
    if(!coded_bits||!scratch_bytes||coded_bits==scratch_bytes||rate>24u||phase>7u||terminated>1u||
       information_bits>SIZE_MAX-4u*terminated)return 0;
    size_t steps=information_bits+4u*terminated;
    size_t output_bytes=information_bits/8u+(information_bits%8u!=0u);
    if(steps>(SIZE_MAX-output_bytes)/2u||steps/8u>SIZE_MAX/(8u+rate))return 0;
    size_t coded=(steps/8u)*(8u+rate),extra=0;
    for(unsigned i=0;i<steps%8u;i++)extra+=srcpc_weight(srcpc_mask(rate,(phase+i)%8u));
    if(extra>=SIZE_MAX-coded)return 0;
    *coded_bits=coded+extra;*scratch_bytes=output_bytes+2u*steps;return 1;
}
static unsigned srcpc_feedback(unsigned state){return (state^(state>>1)^(state>>3))&1u;}
static int srcpc_sequence_plan(const SautiAacEpSrcpcSegment *segments,size_t count,
    unsigned initial_rate,unsigned phase,int skip_empty,SautiAacEpSrcpcSequenceLayout *layout,size_t *total_steps){
    if(count>63u||(!segments&&count)||initial_rate>24u||phase>7u)return 0;
    SautiAacEpSrcpcSequenceLayout r;memset(&r,0,sizeof r);
    unsigned effective=initial_rate,column=phase;size_t steps=0;
    for(size_t i=0;i<count;i++){
        const SautiAacEpSrcpcSegment *g=&segments[i];
        if(g->rate>24u||g->terminated>1u||g->information_bits>SIZE_MAX-4u*g->terminated)return 0;
        if(skip_empty&&!g->information_bits)continue;
        size_t n=g->information_bits+4u*g->terminated;
        if(g->information_bits>SIZE_MAX-r.information_bits||n>SIZE_MAX-steps)return 0;
        r.information_bits+=g->information_bits;steps+=n;
        while(n&&column){
            unsigned add=srcpc_weight(srcpc_mask(effective,column));
            if(add>=SIZE_MAX-r.coded_bits)return 0;
            r.coded_bits+=add;n--;column=(column+1u)%8u;
        }
        if(n){
            effective=g->rate;
            if(n/8u>SIZE_MAX/(8u+effective))return 0;
            size_t add=(n/8u)*(8u+effective);
            if(add>=SIZE_MAX-r.coded_bits)return 0;
            r.coded_bits+=add;
            for(unsigned j=0;j<n%8u;j++){
                add=srcpc_weight(srcpc_mask(effective,j));
                if(add>=SIZE_MAX-r.coded_bits)return 0;
                r.coded_bits+=add;
            }
            column=(unsigned)(n%8u);
        }
    }
    size_t bytes=r.information_bits/8u+(r.information_bits%8u!=0u);
    if(steps>(SIZE_MAX-bytes)/2u)return 0;
    r.scratch_bytes=bytes+2u*steps;r.final_phase=column;r.final_rate=effective;
    *layout=r;*total_steps=steps;return 1;
}
int sauti_aac_ep_srcpc_sequence_layout(const SautiAacEpSrcpcSegment *segments,size_t segment_count,
    unsigned initial_rate,unsigned phase,SautiAacEpSrcpcSequenceLayout *layout){
    SautiAacEpSrcpcSequenceLayout r;size_t steps;
    if(!layout||!srcpc_sequence_plan(segments,segment_count,initial_rate,phase,1,&r,&steps)||
       rs_overlap(layout,sizeof *layout,segments,segment_count*sizeof *segments))return 0;
    *layout=r;return 1;
}
static int srcpc_sequence_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    const SautiAacEpSrcpcSegment *segments,size_t segment_count,unsigned initial_rate,unsigned phase,
    unsigned initial_state,int skip_empty,uint8_t *output,size_t output_capacity,uint8_t *scratch,
    size_t scratch_capacity,SautiAacEpSrcpcResult *result,size_t result_size,unsigned *final_rate){
    SautiAacEpSrcpcSequenceLayout plan;size_t steps;
    if(!cursor||!result||(!data&&bit_count)||initial_state>15u||*cursor>bit_count||
       !srcpc_sequence_plan(segments,segment_count,initial_rate,phase,skip_empty,&plan,&steps)||
       plan.coded_bits>bit_count-*cursor)return -1;
    size_t information_bits=plan.information_bits,needed=plan.scratch_bytes,coded=plan.coded_bits;
    size_t output_bytes=information_bits/8u+(information_bits%8u!=0u);
    if(output_capacity<output_bytes||scratch_capacity<needed||(!output&&output_bytes)||(!scratch&&needed))return -1;
    const void *buffers[4]={cursor,result,output,scratch};
    size_t sizes[4]={sizeof *cursor,result_size,output_bytes,needed};
    size_t input_bytes=bit_count/8u+(bit_count%8u!=0u);
    for(unsigned i=0;i<4;i++){
        if(rs_overlap(buffers[i],sizes[i],data,input_bytes)||
           rs_overlap(buffers[i],sizes[i],segments,segment_count*sizeof *segments))return -1;
        for(unsigned j=0;j<i;j++)if(rs_overlap(buffers[i],sizes[i],buffers[j],sizes[j]))return -1;
    }
    uint8_t next[16][2],symbols[16][2];
    for(unsigned state=0;state<16;state++)for(unsigned u=0;u<2;u++){
        next[state][u]=(uint8_t)(((state<<1)&15u)|(u^srcpc_feedback(state)));
        unsigned m1=state&1u,m2=(state>>1)&1u,m3=(state>>2)&1u;
        symbols[state][u]=(uint8_t)(u|((m3^m2^m1^u)<<1)|((m3^m1^u)<<2)|((m3^m2^u)<<3));
    }
    size_t metric[16],updated[16];uint8_t ways[16]={0},new_ways[16];
    for(unsigned state=0;state<16;state++)metric[state]=SIZE_MAX;
    metric[initial_state]=0;ways[initial_state]=1;
    size_t pos=*cursor,step=0;unsigned column=phase,effective=initial_rate,last_terminated=0;
    uint8_t *trace=scratch?scratch+output_bytes:NULL;
    for(size_t segment=0;segment<segment_count;segment++){
        const SautiAacEpSrcpcSegment *g=&segments[segment];
        if(skip_empty&&!g->information_bits)continue;
        size_t segment_steps=g->information_bits+4u*g->terminated;
        if(segment_steps)last_terminated=g->terminated;
        for(size_t local=0;local<segment_steps;local++,step++){
            if(!column)effective=g->rate;
            unsigned mask=srcpc_mask(effective,column),received=0;
            column=(column+1u)%8u;
            for(unsigned lane=0;lane<4;lane++)if(mask&(1u<<lane)){
                received|=((data[pos/8u]>>(7u-pos%8u))&1u)<<lane;pos++;
            }
            trace[2u*step]=trace[2u*step+1u]=0;
            memset(new_ways,0,sizeof new_ways);
            for(unsigned state=0;state<16;state++)updated[state]=SIZE_MAX;
            for(unsigned state=0;state<16;state++)if(ways[state])for(unsigned u=0;u<2;u++){
                if(local>=g->information_bits&&u!=srcpc_feedback(state))continue;
                unsigned target=next[state][u];
                size_t score=metric[state]+srcpc_weight((symbols[state][u]^received)&mask);
                if(score<updated[target]){
                    updated[target]=score;new_ways[target]=ways[state];
                    unsigned bit=1u<<(target%8u);size_t index=2u*step+target/8u;
                    trace[index]=(uint8_t)((trace[index]&~bit)|((state&8u)?bit:0u));
                }else if(score==updated[target])new_ways[target]=2; /* saturate path multiplicity */
            }
            memcpy(metric,updated,sizeof metric);memcpy(ways,new_ways,sizeof ways);
        }
    }
    unsigned final=0,multiplicity=0;size_t best=SIZE_MAX;
    for(unsigned state=0;state<(last_terminated?1u:16u);state++)if(ways[state]){
        if(metric[state]<best){best=metric[state];final=state;multiplicity=ways[state];}
        else if(metric[state]==best)multiplicity=2;
    }
    if(multiplicity!=1u)return 0;
    if(output_bytes)memset(scratch,0,output_bytes);
    unsigned state=final;
    size_t output_bit=information_bits;step=steps;
    for(size_t segment=segment_count;segment;segment--){
        const SautiAacEpSrcpcSegment *g=&segments[segment-1u];
        if(skip_empty&&!g->information_bits)continue;
        size_t segment_steps=g->information_bits+4u*g->terminated;
        for(size_t local=segment_steps;local;local--){
            size_t t=--step;
            unsigned predecessor=(state>>1)|(((trace[2u*t+state/8u]>>(state%8u))&1u)<<3);
            unsigned u=(state&1u)^srcpc_feedback(predecessor);
            if(local-1u<g->information_bits){
                output_bit--;
                if(u)scratch[output_bit/8u]|=(uint8_t)(0x80u>>(output_bit%8u));
            }
            state=predecessor;
        }
    }
    if(state!=initial_state)return 0;
    SautiAacEpSrcpcResult r;memset(&r,0,sizeof r);
    r.end_bit=pos;r.coded_bits=coded;r.distance=best;
    r.final_state=final;r.final_phase=column;
    if(output_bytes)memcpy(output,scratch,output_bytes);
    *result=r;*cursor=pos;*final_rate=effective;return 1;
}

int sauti_aac_ep_srcpc_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t information_bits,unsigned rate,unsigned phase,unsigned initial_state,unsigned terminated,
    uint8_t *output,size_t output_capacity,uint8_t *scratch,size_t scratch_capacity,
    SautiAacEpSrcpcResult *result){
    SautiAacEpSrcpcSegment segment={information_bits,rate,terminated};unsigned final_rate;
    return srcpc_sequence_decode(data,bit_count,cursor,&segment,1,rate,phase,initial_state,0,
        output,output_capacity,scratch,scratch_capacity,result,sizeof *result,&final_rate);
}
int sauti_aac_ep_srcpc_sequence_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    const SautiAacEpSrcpcSegment *segments,size_t segment_count,unsigned initial_rate,unsigned phase,
    unsigned initial_state,uint8_t *output,size_t output_capacity,uint8_t *scratch,size_t scratch_capacity,
    SautiAacEpSrcpcSequenceResult *result){
    if(!result)return -1;
    unsigned final_rate;
    int status=srcpc_sequence_decode(data,bit_count,cursor,segments,segment_count,initial_rate,phase,
        initial_state,1,output,output_capacity,scratch,scratch_capacity,&result->block,sizeof *result,&final_rate);
    if(status==1)result->final_rate=final_rate;
    return status;
}

static int srcpc_frame_last(SautiAacEpSrcpcSegment *segments,size_t count,unsigned crc,size_t coded,
    size_t *information_bits,SautiAacEpSrcpcSequenceLayout *layout){
    /* Every information step emits at least its systematic bit. The last
     * segment keeps one rate, so its coded size is strictly increasing above
     * zero, with a possible CRC/tail gap after the omitted empty segment. */
    size_t low=0,high=coded;SautiAacEpSrcpcSequenceLayout p;
    while(low<high){
        size_t mid=low+(high-low)/2u;
        int valid=mid<=SIZE_MAX-(mid?crc:0u);
        if(valid){
            segments[count-1u].information_bits=mid+(mid?crc:0u);
            valid=sauti_aac_ep_srcpc_sequence_layout(segments,count,0,0,&p);
        }
        if(!valid||p.coded_bits>=coded)high=mid;else low=mid+1u;
    }
    if(low>SIZE_MAX-(low?crc:0u))return 0;
    segments[count-1u].information_bits=low+(low?crc:0u);
    if(!sauti_aac_ep_srcpc_sequence_layout(segments,count,0,0,&p)||p.coded_bits!=coded)return 0;
    *information_bits=low;*layout=p;return 1;
}
int sauti_aac_ep_srcpc_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,size_t frame_bits,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpSrcpcFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity){
    if(!cursor||!result||(!data&&bit_count)||*cursor>bit_count||
       (!payload&&payload_capacity)||(!scratch&&scratch_capacity))return -1;
    if(frame_bits>bit_count-*cursor||frame_bits%8u)return 0;
    size_t end=*cursor+frame_bits,pos=*cursor;
    SautiAacEpSrcpcFrame f;SautiAacEpFrameClass active[63];SautiAacEpSrcpcSegment segments[63];
    size_t lengths[63],offsets[63];memset(&f,0,sizeof f);f.end_bit=end;
    int status=sauti_aac_ep_frame_header_parse(data,end,&pos,config,sets,set_capacity,
        classes,class_capacity,&f.header,active,63);
    if(status!=1)return status;
    if(config->concatenated_frames!=1u)return -2;
    size_t available=end-pos;
    if(available<f.header.stuffing_bits)return 0;
    available-=f.header.stuffing_bits;
    for(unsigned i=0;i<f.header.class_count;i++){
        if(active[i].fec_type)return -2;
        lengths[i]=active[i].information_bits;
        segments[i].information_bits=lengths[i]+(lengths[i]?active[i].crc_bits:0u);
        segments[i].rate=active[i].rate;
        segments[i].terminated=classes[active[i].source_class].termination;
    }
    SautiAacEpSrcpcSequenceLayout plan;
    unsigned n=f.header.class_count;
    if(n&&active[n-1u].until_end){
        if(!srcpc_frame_last(segments,n,active[n-1u].crc_bits,available,&lengths[n-1u],&plan))return 0;
    }else if(!sauti_aac_ep_srcpc_sequence_layout(segments,n,0,0,&plan)||plan.coded_bits!=available)return 0;
    for(unsigned i=0;i<n;i++){
        if(lengths[i]>SIZE_MAX-f.information_bits)return 0;
        f.information_bits+=lengths[i];offsets[i]=0;
        for(unsigned j=0;j<n;j++)if(active[j].source_class<active[i].source_class)offsets[i]+=lengths[j];
    }
    f.data_bytes=f.information_bits/8u+(f.information_bits%8u!=0u);
    size_t decoded_bytes=plan.information_bits/8u+(plan.information_bits%8u!=0u);
    if(decoded_bytes>SIZE_MAX-f.data_bytes||plan.scratch_bytes>SIZE_MAX-f.data_bytes-decoded_bytes)return -1;
    f.scratch_bytes=f.data_bytes+decoded_bytes+plan.scratch_bytes;
    f.coded_bits=plan.coded_bits;f.final_rate=plan.final_rate;f.final_phase=plan.final_phase;
    int query=!payload&&!payload_capacity&&!scratch&&!scratch_capacity;
    if(!query&&(!payload||payload_capacity<f.data_bytes||scratch_capacity<f.scratch_bytes||
       (!scratch&&f.scratch_bytes)))return -1;
    size_t input_bytes=bit_count/8u+(bit_count%8u!=0u);
    if(!frame_disjoint(data,input_bytes,config,sets,classes,cursor,result,sizeof *result,
        payload,query?0:f.data_bytes,scratch,query?0:f.scratch_bytes))return -1;
    if(!query){
        uint8_t *decoded=scratch?scratch+f.data_bytes:NULL;
        uint8_t *work=decoded?decoded+decoded_bytes:NULL;
        SautiAacEpSrcpcSequenceResult r;
        status=sauti_aac_ep_srcpc_sequence_decode(data,end-f.header.stuffing_bits,&pos,segments,n,
            0,0,0,decoded,decoded_bytes,work,plan.scratch_bytes,&r);
        if(status!=1)return status;
        f.distance=r.block.distance;f.final_state=r.block.final_state;
        if(f.data_bytes)memset(scratch,0,f.data_bytes);
        size_t within=0;
        for(unsigned i=0;i<n;i++){
            if(lengths[i]&&active[i].crc_bits){
                int valid;
                if(!sauti_aac_ep_crc_verify(decoded,plan.information_bits,within,lengths[i],active[i].crc_bits,&valid)||!valid)return 0;
                f.crc_checked++;
            }
            for(size_t bit=0;bit<lengths[i];bit++){
                size_t source=within+bit,target=offsets[i]+bit;
                if((decoded[source/8u]>>(7u-source%8u))&1u)scratch[target/8u]|=(uint8_t)(0x80u>>(target%8u));
            }
            within+=segments[i].information_bits;
        }
        if(f.data_bytes)memcpy(payload,scratch,f.data_bytes);
        f.payload_checked=1;
    }
    *result=f;*cursor=end;return 1;
}

/* Destination is zero-filled, and each target bit is written once. */
static void ep_copy_bits(uint8_t *target,size_t offset,const uint8_t *source,size_t start,size_t bits){
    for(size_t i=0;i<bits;i++)if((source[(start+i)/8u]>>(7u-(start+i)%8u))&1u)
        target[(offset+i)/8u]|=(uint8_t)(0x80u>>((offset+i)%8u));
}
int sauti_aac_ep_frame_decode(const uint8_t *data,size_t bit_count,size_t *cursor,size_t frame_bits,
    const SautiAacEpConfig *config,const SautiAacEpSet *sets,size_t set_capacity,
    const SautiAacEpClass *classes,size_t class_capacity,SautiAacEpFrame *result,
    uint8_t *payload,size_t payload_capacity,uint8_t *scratch,size_t scratch_capacity){
    if(!cursor||!result||(!data&&bit_count)||*cursor>bit_count||
       (!payload&&payload_capacity)||(!scratch&&scratch_capacity))return -1;
    if(frame_bits>bit_count-*cursor||frame_bits%8u)return 0;
    size_t end=*cursor+frame_bits,pos=*cursor;
    SautiAacEpFrame f;SautiAacEpFrameClass active[63];SautiAacEpSrcpcSegment segments[63];
    EpRsGroup groups[63];size_t lengths[63],encoded[63],offsets[63],src_wire[63];
    memset(&f,0,sizeof f);memset(groups,0,sizeof groups);f.end_bit=end;
    int status=sauti_aac_ep_frame_header_parse(data,end,&pos,config,sets,set_capacity,
        classes,class_capacity,&f.header,active,63);
    if(status!=1)return status;
    if(config->concatenated_frames!=1u)return -2;
    if(end-pos<f.header.stuffing_bits)return 0;
    size_t available=end-pos-f.header.stuffing_bits,rs_bits=0,maximum_wire=0;
    unsigned n=f.header.class_count,ns=0,ng=0;
    for(unsigned i=0;i<n;i++){
        lengths[i]=active[i].information_bits;
        encoded[i]=lengths[i]+(lengths[i]?active[i].crc_bits:0u);
        if(!active[i].fec_type){
            segments[ns].information_bits=encoded[i];segments[ns].rate=active[i].rate;
            segments[ns].terminated=classes[active[i].source_class].termination;ns++;
        }else{
            if(lengths[i]&&(active[i].crc_bits%8u))return -2;
            EpRsGroup *g=&groups[ng];
            if(!g->count){g->first=i;g->capability=active[i].rate;}
            g->data_bytes+=encoded[i]/8u;g->count++;g->unknown|=active[i].until_end;
            if(active[i].fec_type==1u){
                size_t parts;
                if(!g->unknown){
                    if(!sauti_aac_ep_rs_class_layout(g->data_bytes,g->capability,&g->wire_bytes,&parts)||
                       g->wire_bytes>(available-rs_bits)/8u)return 0;
                    rs_bits+=8u*g->wire_bytes;
                }
                ng++;
            }
        }
    }
    SautiAacEpSrcpcSequenceLayout plan;
    if(n&&active[n-1u].until_end&&!active[n-1u].fec_type){
        if(!srcpc_frame_last(segments,ns,active[n-1u].crc_bits,available-rs_bits,&lengths[n-1u],&plan))return 0;
        encoded[n-1u]=segments[ns-1u].information_bits;
    }else if(!sauti_aac_ep_srcpc_sequence_layout(segments,ns,0,0,&plan))return 0;
    if(plan.coded_bits>available-rs_bits)return 0;
    if(n&&active[n-1u].until_end&&active[n-1u].fec_type){
        EpRsGroup *g=&groups[ng-1u];size_t total,remaining=available-rs_bits-plan.coded_bits;
        if(remaining%8u||!rs_class_inverse(remaining/8u,g->capability,&total)||total<g->data_bytes)return 0;
        size_t last=total-g->data_bytes;
        if(last){
            if(active[n-1u].crc_bits%8u)return -2;
            if(last<=active[n-1u].crc_bits/8u||last>SIZE_MAX/8u)return 0;
            lengths[n-1u]=last*8u-active[n-1u].crc_bits;
        }
        encoded[n-1u]=last*8u;g->data_bytes=total;g->wire_bytes=remaining/8u;rs_bits+=remaining;
    }
    if(plan.coded_bits!=available-rs_bits)return 0;
    for(unsigned g=0;g<ng;g++)if(groups[g].wire_bytes>maximum_wire)maximum_wire=groups[g].wire_bytes;
    for(unsigned i=0;i<n;i++){
        if(lengths[i]>SIZE_MAX-f.information_bits)return 0;
        f.information_bits+=lengths[i];offsets[i]=0;
        for(unsigned j=0;j<n;j++)if(active[j].source_class<active[i].source_class)offsets[i]+=lengths[j];
    }
    size_t previous=0;unsigned segment=0;
    for(unsigned i=0;i<n;i++)if(!active[i].fec_type){
        SautiAacEpSrcpcSequenceLayout prefix;
        if(!sauti_aac_ep_srcpc_sequence_layout(segments,++segment,0,0,&prefix))return 0;
        src_wire[i]=prefix.coded_bits-previous;previous=prefix.coded_bits;
    }
    f.data_bytes=f.information_bits/8u+(f.information_bits%8u!=0u);
    size_t coded_bytes=plan.coded_bits/8u+(plan.coded_bits%8u!=0u);
    size_t decoded_bytes=plan.information_bits/8u+(plan.information_bits%8u!=0u);
    if(maximum_wire>SIZE_MAX/2u)return -1;
    size_t work_bytes=2u*maximum_wire;
    if(plan.scratch_bytes>work_bytes)work_bytes=plan.scratch_bytes;
    f.scratch_bytes=f.data_bytes;
    const size_t extra[3]={coded_bytes,decoded_bytes,work_bytes};
    for(unsigned i=0;i<3;i++){
        if(extra[i]>SIZE_MAX-f.scratch_bytes)return -1;
        f.scratch_bytes+=extra[i];
    }
    f.rs_groups=ng;f.srcpc_coded_bits=plan.coded_bits;
    f.final_rate=plan.final_rate;f.final_phase=plan.final_phase;
    int query=!payload&&!payload_capacity&&!scratch&&!scratch_capacity;
    if(!query&&(!payload||payload_capacity<f.data_bytes||scratch_capacity<f.scratch_bytes||
       (!scratch&&f.scratch_bytes)))return -1;
    if(!frame_disjoint(data,bit_count/8u+(bit_count%8u!=0u),config,sets,classes,cursor,result,sizeof *result,
        payload,query?0:f.data_bytes,scratch,query?0:f.scratch_bytes))return -1;
    if(!query){
        uint8_t *coded=scratch?scratch+f.data_bytes:NULL;
        uint8_t *decoded=coded?coded+coded_bytes:NULL;
        uint8_t *work=decoded?decoded+decoded_bytes:NULL;
        if(f.data_bytes+coded_bytes)memset(scratch,0,f.data_bytes+coded_bytes);
        size_t src_pos=0;unsigned group=0;
        for(unsigned i=0;i<n;i++){
            if(!active[i].fec_type){
                ep_copy_bits(coded,src_pos,data,pos,src_wire[i]);src_pos+=src_wire[i];pos+=src_wire[i];
            }else{
                const EpRsGroup *g=&groups[group++];
                for(size_t j=0;j<g->wire_bytes;j++){
                    unsigned value;
                    if(!read_bits(data,end,&pos,8,&value))return 0;
                    work[j]=(uint8_t)value;
                }
                size_t corrected=0;
                status=sauti_aac_ep_rs_class_decode(work,g->wire_bytes,g->data_bytes,g->capability,
                    work?work+maximum_wire:NULL,maximum_wire,&corrected);
                if(status!=1)return status;
                f.corrected_bytes+=corrected;size_t within=0;
                for(unsigned j=g->first;j<g->first+g->count;j++){
                    if(lengths[j]&&active[j].crc_bits){
                        int valid;
                        if(!sauti_aac_ep_crc_verify(work,g->data_bytes*8u,within,lengths[j],active[j].crc_bits,&valid)||!valid)return 0;
                        f.crc_checked++;
                    }
                    ep_copy_bits(scratch,offsets[j],work,within,lengths[j]);within+=encoded[j];
                }
                i+=g->count-1u;
            }
        }
        size_t start=0;SautiAacEpSrcpcSequenceResult r;
        status=sauti_aac_ep_srcpc_sequence_decode(coded,plan.coded_bits,&start,segments,ns,0,0,0,
            decoded,decoded_bytes,work,work_bytes,&r);
        if(status!=1)return status;
        f.srcpc_distance=r.block.distance;f.final_state=r.block.final_state;
        size_t within=0;
        for(unsigned i=0;i<n;i++)if(!active[i].fec_type){
            if(lengths[i]&&active[i].crc_bits){
                int valid;
                if(!sauti_aac_ep_crc_verify(decoded,plan.information_bits,within,lengths[i],active[i].crc_bits,&valid)||!valid)return 0;
                f.crc_checked++;
            }
            ep_copy_bits(scratch,offsets[i],decoded,within,lengths[i]);within+=encoded[i];
        }
        if(f.data_bytes)memcpy(payload,scratch,f.data_bytes);
        f.payload_checked=1;
    }
    *result=f;*cursor=end;return 1;
}

/* Scatter X back to row order, copy the remaining column suffixes into Y.
 * Both destinations are zero-filled; X may start at a nonbyte bit offset. */
static void ep_interleave_split(const uint8_t *data,size_t start,size_t total,size_t x_bits,
    size_t width,uint8_t *x,size_t x_offset,uint8_t *y){
    size_t rows=total/width,extra=total%width,x_rows=x_bits/width,x_extra=x_bits%width;
    for(size_t i=0;i<x_bits;i++){
        size_t column=i%width;
        size_t source=column*rows+(column<extra?column:extra)+i/width;
        ep_copy_bits(x,x_offset+i,data,start+source,1);
    }
    if(total>x_bits){
        size_t columns=width<total?width:total,out=0;
        for(size_t column=0;column<columns;column++){
            size_t base=column*rows+(column<extra?column:extra);
            size_t first=x_rows+(column<x_extra),height=rows+(column<extra);
            ep_copy_bits(y,out,data,start+base+first,height-first);out+=height-first;
        }
    }
}
int sauti_aac_ep_interleave_split(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t x_bits,size_t y_bits,size_t width,
    uint8_t *x,size_t x_capacity,uint8_t *y,size_t y_capacity){
    if(!cursor||(!data&&bit_count)||*cursor>bit_count||!width||x_bits>SIZE_MAX-y_bits||
       (!x&&x_capacity)||(!y&&y_capacity))return -1;
    size_t total=x_bits+y_bits;
    if(total>bit_count-*cursor)return 0;
    size_t xb=x_bits/8u+(x_bits%8u!=0u),yb=y_bits/8u+(y_bits%8u!=0u);
    if(x_capacity<xb||y_capacity<yb||(!x&&xb)||(!y&&yb))return -1;
    const void *outputs[3]={cursor,x,y};size_t sizes[3]={sizeof *cursor,xb,yb};
    size_t input_bytes=bit_count/8u+(bit_count%8u!=0u);
    for(unsigned i=0;i<3;i++){
        if(rs_overlap(outputs[i],sizes[i],data,input_bytes))return -1;
        for(unsigned j=0;j<i;j++)if(rs_overlap(outputs[i],sizes[i],outputs[j],sizes[j]))return -1;
    }
    if(xb)memset(x,0,xb);
    if(yb)memset(y,0,yb);
    ep_interleave_split(data,*cursor,total,x_bits,width,x,0,y);
    *cursor+=total;return 1;
}
int sauti_aac_ep_interleave_layout(size_t total_bits,const SautiAacEpInterleaveStage *stages,
    size_t stage_count,size_t *scratch_bytes){
    if(!scratch_bytes||stage_count>65u||(!stages&&stage_count)||
       rs_overlap(scratch_bytes,sizeof *scratch_bytes,stages,stage_count*sizeof *stages))return 0;
    size_t remaining=total_bits;
    for(size_t i=0;i<stage_count;i++){
        if(!stages[i].width||stages[i].x_bits>remaining)return 0;
        remaining-=stages[i].x_bits;
    }
    size_t bytes=total_bits/8u+(total_bits%8u!=0u);
    if(bytes>SIZE_MAX/3u)return 0;
    *scratch_bytes=3u*bytes;return 1;
}
int sauti_aac_ep_interleave_decode(const uint8_t *data,size_t bit_count,size_t *cursor,
    size_t total_bits,const SautiAacEpInterleaveStage *stages,size_t stage_count,
    uint8_t *output,size_t output_capacity,uint8_t *scratch,size_t scratch_capacity){
    size_t needed;
    if(!cursor||(!data&&bit_count)||*cursor>bit_count||(!output&&output_capacity)||(!scratch&&scratch_capacity)||
       !sauti_aac_ep_interleave_layout(total_bits,stages,stage_count,&needed))return -1;
    if(total_bits>bit_count-*cursor)return 0;
    size_t bytes=total_bits/8u+(total_bits%8u!=0u);
    if(output_capacity<bytes||scratch_capacity<needed||(!output&&bytes)||(!scratch&&needed))return -1;
    const void *outputs[3]={cursor,output,scratch};size_t sizes[3]={sizeof *cursor,bytes,needed};
    size_t input_bytes=bit_count/8u+(bit_count%8u!=0u);
    for(unsigned i=0;i<3;i++){
        if(rs_overlap(outputs[i],sizes[i],data,input_bytes)||
           rs_overlap(outputs[i],sizes[i],stages,stage_count*sizeof *stages))return -1;
        for(unsigned j=0;j<i;j++)if(rs_overlap(outputs[i],sizes[i],outputs[j],sizes[j]))return -1;
    }
    if(bytes)memset(scratch,0,bytes);
    const uint8_t *source=data;size_t start=*cursor,remaining=total_bits,at=0;
    for(size_t i=0;i<stage_count;i++){
        const SautiAacEpInterleaveStage *g=&stages[i];
        uint8_t *next=scratch?scratch+bytes*(1u+(i%2u)):NULL;
        size_t y_bits=remaining-g->x_bits,y_bytes=y_bits/8u+(y_bits%8u!=0u);
        if(y_bytes)memset(next,0,y_bytes);
        ep_interleave_split(source,start,remaining,g->x_bits,g->width,scratch,at,next);
        at+=g->x_bits;remaining=y_bits;source=next;start=0;
    }
    ep_copy_bits(scratch,at,source,start,remaining);
    if(bytes)memcpy(output,scratch,bytes);
    *cursor+=total_bits;return 1;
}
