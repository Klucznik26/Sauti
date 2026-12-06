#include "sauti_aac_bsac.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_headers.h"
#include "sauti_aac_layout.h"
#include <string.h>

static const unsigned rates[13] = {96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
static int get(const uint8_t *data, size_t length, size_t *pos, unsigned width, unsigned *out) {
    uint32_t v;
    if (!sauti_aac_bits_read_asm(data,length,pos,width,&v)) return 0;
    *out = v;
    return 1;
}
static int asc_parse(const uint8_t *data, size_t length, unsigned expected_ep, SautiAacBsacConfig *out) {
    SautiAacBsacConfig c;
    size_t pos = 0;
    unsigned aot, index, channels, flag, core, ext3, ep;
    if (!data || !out || !length || length > SIZE_MAX/8u) return 0;
    memset(&c,0,sizeof c);
    if (!get(data,length,&pos,5,&aot)) return 0;
    if (aot == 31u) {
        if (!get(data,length,&pos,6,&aot)) return 0;
        aot += 32u;
    }
    if (aot != 22u) return -1;
    if (!get(data,length,&pos,4,&index)) return 0;
    if (index == 15u) {
        unsigned rate;
        if (!get(data,length,&pos,24,&rate) || !rate) return 0;
        for (index=0; index<13u && rates[index]!=rate; index++) {}
        if (index == 13u) return -1;
    } else if (index >= 13u) return 0;
    if (!get(data,length,&pos,4,&channels)) return 0;
    if (channels >= 8u) return 0;
    if (!channels || channels > 2u) return -1;
    c.rate_index=index; c.sample_rate=rates[index]; c.channels=channels;
    if (!get(data,length,&pos,1,&flag) || !get(data,length,&pos,1,&core)) return 0;
    c.frame_samples=flag?960u:1024u;
    if (core) {
        unsigned delay;
        if (!get(data,length,&pos,14,&delay)) return 0;
        return -1;
    }
    if (!get(data,length,&pos,1,&c.extension)) return 0;
    if (c.extension) {
        if (!get(data,length,&pos,5,&c.num_of_subframe) ||
            !get(data,length,&pos,11,&c.layer_length) ||
            !get(data,length,&pos,1,&ext3)) return 0;
        if (ext3) return -1;
    }
    if (!get(data,length,&pos,2,&ep)) return 0;
    if (ep != expected_ep) return -1;
    c.bits=pos;
    *out=c;
    return 1;
}
int sauti_aac_bsac_asc_parse(const uint8_t *data,size_t length,SautiAacBsacConfig *out) {
    return asc_parse(data,length,0,out);
}
int sauti_aac_bsac_esc_asc_parse(const uint8_t *data,size_t length,SautiAacBsacConfig *out) {
    return asc_parse(data,length,1,out);
}
int sauti_aac_bsac_ep_asc_parse(const uint8_t *data,size_t length,SautiAacBsacEpConfig *out){
    SautiAacBsacEpConfig c;memset(&c,0,sizeof c);
    if(!data||!out||!length||length>SIZE_MAX/8u)return 0;
    int result=asc_parse(data,length,2u,&c.core);c.ep_config=2u;
    if(result==-1){result=asc_parse(data,length,3u,&c.core);c.ep_config=3u;}
    if(result!=1)return result;
    size_t pos=c.core.bits;
    if(!sauti_aac_ep_config_parse(data,length*8u,&pos,&c.protection,NULL,0,NULL,0))return 0;
    if(c.ep_config==3u){
        if(!get(data,length,&pos,1u,&c.direct_mapping))return 0;
        if(!c.direct_mapping)return -1; /* reserved by ISO/IEC 14496-3 table 1.13 */
    }
    c.bits=pos;*out=c;return 1;
}
int sauti_aac_bsac_esc_join(const SautiAacBsacEsc *classes,size_t count,
    uint8_t *au,size_t capacity,size_t *length) {
    uint8_t joined[2047]={0};size_t total=0,pos=0;
    if(!classes||!count||count>6u||!au||!length)return 0;
    for(size_t c=0;c<count;c++) {
        size_t bits=classes[c].bits;
        if(bits>sizeof joined*8u-total || (bits&&(!classes[c].data||
           classes[c].bytes<bits/8u+(bits%8u!=0))))return 0;
        total+=bits;
    }
    if(total%8u||total<64u||total/8u>capacity)return 0;
    for(size_t c=0;c<count;c++)for(size_t b=0;b<classes[c].bits;b++,pos++)
        joined[pos/8u]|=(uint8_t)(((classes[c].data[b/8u]>>(7u-b%8u))&1u)<<(7u-pos%8u));
    if((((unsigned)joined[0]<<3)|(joined[1]>>5))!=total/8u)return 0;
    memcpy(au,joined,total/8u);*length=total/8u;return 1;
}
int sauti_aac_bsac_header_parse(const SautiAacBsacConfig *c, const uint8_t *au,
    size_t length, SautiAacBsacHeader *out) {
    SautiAacBsacHeader h;
    size_t pos=0;
    unsigned v, idx, count;
    const uint16_t *offsets;
    if (!c || !au || !out || c->rate_index>=13u || c->sample_rate!=rates[c->rate_index] ||
        c->channels<1u || c->channels>2u || (c->frame_samples!=1024u && c->frame_samples!=960u) ||
        length<8u || length>2047u) return 0;
    memset(&h,0,sizeof h);
#define READ(width, field) do { if (!get(au,length,&pos,(width),&(field))) return 0; } while (0)
    READ(11,h.frame_bytes);
    if (h.frame_bytes != length) return 0;
    READ(4,h.header_length); READ(1,h.sba_mode); READ(6,h.top_layer); READ(2,v);
    h.base_snf=v+1u;
    for (unsigned ch=0;ch<c->channels;ch++) READ(8,h.max_scalefactor[ch]);
    READ(5,h.base_band);
    for (unsigned ch=0;ch<c->channels;ch++) {
        READ(5,h.cband_side_info_type[ch]); READ(3,h.scf_model0[ch]);
        READ(3,h.scf_model1[ch]); READ(4,h.max_sfb_side_info_length[ch]);
    }
    READ(1,v);
    if (v) return 0;              /* ics_reserved_bit */
    READ(2,h.ics.window_sequence); READ(1,h.ics.window_shape);
    h.ics.window_count=h.ics.window_sequence==2u?8u:1u;
    h.ics.group_count=1u; h.ics.group_length[0]=1u;
    READ(h.ics.window_count==8u?4u:6u,h.ics.max_sfb);
    if (h.ics.window_count==8u) {
        for (unsigned w=1;w<8u;w++) {
            READ(1,v);
            if (!v) h.ics.group_count++;
            h.ics.group_length[h.ics.group_count-1u]++;
        }
    }
    idx=SAUTI_AAC_IDX(c->rate_index,c->frame_samples==960u?SAUTI_AAC_LAYOUT_960:SAUTI_AAC_LAYOUT_1024);
    if (!sauti_aac_band_offsets(idx,h.ics.window_count==8u,&offsets,&count) || h.ics.max_sfb>count) return 0;
    READ(1,h.pns_present);
    h.pns_start_sfb=63u;
    if (h.pns_present) READ(6,h.pns_start_sfb);
    if (c->channels==2u) READ(2,h.stereo_mode);
    for (unsigned ch=0;ch<c->channels;ch++) {
        READ(1,h.tns_present[ch]);
        if (h.tns_present[ch]) {
            if (!sauti_aac_tns_parse(au,length,&pos,&h.ics,&h.tns[ch])) return 0;
            for (unsigned w=0;w<h.ics.window_count;w++)
                for (unsigned f=0;f<h.tns[ch].filter_count[w];f++)
                    if (h.tns[ch].filter[w][f].order>(h.ics.window_count==8u?7u:12u)) return 0;
        }
        READ(1,v);
        if (v) return -1;         /* LTP side information is not implemented */
    }
#undef READ
    h.payload_bit=pos;
    *out=h;
    return 1;
}
