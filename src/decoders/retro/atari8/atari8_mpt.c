/* Independent Music ProTracker layout reader. Format evidence:
 * ASAP formats.xml, ASAPInfo MPT reader and original 6502/mpt.asx.
 * No player/reference code is included or linked. */
#include "atari8_mpt.h"
#include <string.h>

static uint16_t word(const uint8_t *p)
{ return (uint16_t)(p[0]|(unsigned)p[1]<<8); }
static bool equal_extension(const char *a,const char *b)
{
    if (*a=='.') ++a;
    while (*a && *b) {
        unsigned char c=(unsigned char)*a++;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)*b++) return false;
    }
    return !*a && !*b;
}
Atari8MptResult atari8_mpt_variant(const char *extension,Atari8MptVariant *out)
{
    if (!extension || !out) return ATARI8_MPT_BAD_FORMAT;
    static const char *const names[]={"mpt","mpd","md1","md2","d8","d15"};
    for (unsigned i=0;i<6;++i) if (equal_extension(extension,names[i])) {
        *out=(Atari8MptVariant)i; return ATARI8_MPT_OK;
    }
    return ATARI8_MPT_UNSUPPORTED;
}

Atari8MptResult atari8_mpt_parse_instruments(const uint8_t *p,size_t size,
    Atari8MptVariant variant,const Atari8MptInstrumentMemory *memory,Atari8Mpt *out)
{
    if (!p || !out || size<0x1d0) return ATARI8_MPT_BAD_FORMAT;
    if (size>128u*1024u) return ATARI8_MPT_LIMIT;
    if (variant!=ATARI8_MPT_MPT && variant!=ATARI8_MPT_MPD &&
        variant!=ATARI8_MPT_MD1 && variant!=ATARI8_MPT_MD2) return ATARI8_MPT_UNSUPPORTED;
    if (!((p[0]==255 && p[1]==255) || (!p[0] && !p[1]))) return ATARI8_MPT_BAD_FORMAT;
    uint32_t base=word(p+2),end=word(p+4);
    if (end<base || base+0x1cau>65535u) return ATARI8_MPT_BAD_FORMAT;
    if(memory){
        if(variant!=ATARI8_MPT_MPT && variant!=ATARI8_MPT_MPD)return ATARI8_MPT_UNSUPPORTED;
        if(!memory->data || !memory->size || memory->address<0x200u ||
            memory->size>65536u-memory->address)return ATARI8_MPT_BAD_FORMAT;
        uint32_t last=memory->address+(uint32_t)memory->size;
        if((memory->address<0xd800u && last>0xd000u) ||
            (memory->address<=end && last>base))return ATARI8_MPT_BAD_FORMAT;
    }
    size_t declared=(size_t)(end-base)+7;
    if (size<declared) return ATARI8_MPT_BAD_FORMAT;
    uint32_t addresses[96],first=end+1,track[5];
    bool external[32]={false};
    for (unsigned i=0;i<96;++i) {
        addresses[i]=word(p+6+2*i);
        if (addresses[i]) {
            if (addresses[i]<base+0x1ca || addresses[i]>end) {
                if(i>=32 || !memory || addresses[i]<memory->address ||
                    addresses[i]-memory->address>memory->size ||
                    memory->size-(addresses[i]-memory->address)<48u)return ATARI8_MPT_BAD_FORMAT;
                external[i]=true;continue;
            }
            if (addresses[i]<first) first=addresses[i];
        }
    }
    for (unsigned ch=0;ch<4;++ch) track[ch]=p[0x1c6+ch]|(uint32_t)p[0x1ca+ch]<<8;
    track[4]=first;
    if (track[0]!=base+0x1ca) return ATARI8_MPT_BAD_FORMAT;
    for (unsigned ch=0;ch<4;++ch) {
        if (track[ch+1]<=track[ch] || track[ch+1]>end+1) return ATARI8_MPT_BAD_FORMAT;
        uint32_t length=track[ch+1]-track[ch];
        if ((length&1u) || length>508) return ATARI8_MPT_BAD_FORMAT;
    }
    size_t length0=track[1]-track[0],bias=0;
    if (size!=declared) {
        /* Historical save: all four physical tracks use track 0's length,
         * but symbol addresses and segment end still describe compact data.
         * Require exact arithmetic, not arbitrary trailing-byte acceptance. */
        size_t physical=4*length0,logical=first-track[0];
        if (physical<=logical) return ATARI8_MPT_BAD_FORMAT;
        bias=physical-logical;
        if (size-declared!=bias) return ATARI8_MPT_BAD_FORMAT;
    }
    Atari8Mpt next={0};
    next.data=p; next.size=size; next.variant=variant;
    if(memory)next.instrument_memory=*memory;
    next.load_address=(uint16_t)base; next.end_address=(uint16_t)end;
    next.call_scanlines=variant==ATARI8_MPT_MPD ? 156 : 312;
    next.sample_channels=variant==ATARI8_MPT_MD1 ? 1 : (variant==ATARI8_MPT_MD2 ? 2 : 0);
    next.pattern_rows=p[0x1ce]; next.tempo=p[0x1cf];
    next.frequency_tables=p+0xc6; next.data_bias=bias; next.padded_tracks=bias!=0;
    for (unsigned ch=0;ch<4;++ch) {
        size_t offset=bias ? 0x1d0+ch*length0 : 6+track[ch]-base;
        size_t count=bias ? length0 : track[ch+1]-track[ch];
        if (offset>size || count>size-offset) return ATARI8_MPT_BAD_FORMAT;
        next.tracks[ch]=(Atari8MptSpan){p+offset,count,(uint16_t)track[ch]};
        next.track_length[ch]=track[ch+1]-track[ch];
    }
    for (unsigned i=0;i<96;++i) if (addresses[i]) {
        if(i<32 && external[i]){
            size_t offset=addresses[i]-memory->address;
            next.instruments[i]=(Atari8MptSpan){memory->data+offset,memory->size-offset,(uint16_t)addresses[i]};
            continue;
        }
        uint32_t stop=end+1;
        for (unsigned j=0;j<96;++j)
            if (!(j<32 && external[j]) && addresses[j]>addresses[i] && addresses[j]<stop) stop=addresses[j];
        size_t offset=6+addresses[i]-base+bias,count=stop-addresses[i];
        if (offset>size || count>size-offset) return ATARI8_MPT_BAD_FORMAT;
        Atari8MptSpan span={p+offset,count,(uint16_t)addresses[i]};
        if (i<32) next.instruments[i]=span; else next.patterns[i-32]=span;
    }
    *out=next; return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_parse(const uint8_t *p,size_t size,
    Atari8MptVariant variant,Atari8Mpt *out)
{return atari8_mpt_parse_instruments(p,size,variant,NULL,out);}

size_t atari8_mpt_instrument_available(const Atari8Mpt *m,unsigned instrument)
{
    if(!m || instrument>=32u || !m->data)return 0;
    Atari8MptSpan span=m->instruments[instrument];
    if(!span.data)return 0;
    const Atari8MptInstrumentMemory *memory=&m->instrument_memory;
    if(memory->data && span.address>=memory->address){
        size_t offset=span.address-memory->address;
        if(offset<memory->size && span.data==memory->data+offset)return memory->size-offset;
    }
    uintptr_t source=(uintptr_t)m->data,view=(uintptr_t)span.data;
    if(view<source || view-source>=m->size)return 0;
    return m->size-(size_t)(view-source);
}

Atari8MptResult atari8_mpt_bank_parse(const uint8_t *p,size_t size,
    Atari8MptVariant variant,Atari8MptBank *out)
{
    if (!p || !out || size<32) return ATARI8_MPT_BAD_FORMAT;
    if (size>65568u) return ATARI8_MPT_LIMIT;
    if (variant!=ATARI8_MPT_D8 && variant!=ATARI8_MPT_D15) return ATARI8_MPT_UNSUPPORTED;
    Atari8MptBank next={0}; next.variant=variant; next.first_page=p[0];
    unsigned end=p[0]; size_t used=32;
    for (unsigned i=0;i<16;++i) {
        unsigned start=p[i],stop=p[16+i];
        if (!start) {
            for (unsigned j=i;j<16;++j) if (p[j] || p[j+16]) return ATARI8_MPT_BAD_FORMAT;
            break;
        }
        if (start!=end || stop<=start) return ATARI8_MPT_BAD_FORMAT;
        size_t count=(stop-start)*256u;
        if (used>size || count>size-used) return ATARI8_MPT_BAD_FORMAT;
        next.samples[i]=(Atari8MptSpan){p+used,count,(uint16_t)(start*256u)};
        used+=count; end=stop; ++next.count;
    }
    if (!next.count) return ATARI8_MPT_BAD_FORMAT;
    next.trailing_bytes=size-used; *out=next; return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_bind(const Atari8Mpt *module,const Atari8MptBank *bank,
    Atari8MptBundle *out)
{
    if (!module || !module->data || !out) return ATARI8_MPT_BAD_FORMAT;
    if (module->variant!=ATARI8_MPT_MPT && module->variant!=ATARI8_MPT_MPD &&
        module->variant!=ATARI8_MPT_MD1 && module->variant!=ATARI8_MPT_MD2)
        return ATARI8_MPT_UNSUPPORTED;
    bool sampled=module->variant==ATARI8_MPT_MD1 || module->variant==ATARI8_MPT_MD2;
    if (sampled && !bank) return ATARI8_MPT_NEEDS_SAMPLES;
    if (bank && (!sampled || !bank->count || bank->count>16 ||
        (bank->variant!=ATARI8_MPT_D8 && bank->variant!=ATARI8_MPT_D15) ||
        (module->variant==ATARI8_MPT_MD2 && bank->variant!=ATARI8_MPT_D8)))
        return ATARI8_MPT_UNSUPPORTED;
    Atari8MptBundle next={0}; next.module=*module;
    if (bank) { next.bank=*bank; next.has_bank=true; }
    *out=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_track_entry(const Atari8Mpt *module,unsigned channel,
    unsigned position,uint8_t *pattern,uint8_t *argument)
{
    if (!module || !module->data || !pattern || !argument) return ATARI8_MPT_BAD_FORMAT;
    if (channel>=4 || position>=module->tracks[channel].size/2) return ATARI8_MPT_OUT_OF_RANGE;
    *pattern=module->tracks[channel].data[position*2];
    *argument=module->tracks[channel].data[position*2+1];
    return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_frequency(const Atari8Mpt *module,unsigned bank,
    uint8_t pitch,uint8_t *frequency)
{
    if (!module || !module->data || !module->frequency_tables || !frequency)
        return ATARI8_MPT_BAD_FORMAT;
    if (bank>=4) return ATARI8_MPT_OUT_OF_RANGE;
    *frequency=module->frequency_tables[bank*64u+(pitch&63u)];
    return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_songs(const Atari8Mpt *m,Atari8MptSongs *out)
{
    if (!m || !m->data || !out) return ATARI8_MPT_BAD_FORMAT;
    size_t count=m->track_length[0]/2;
    if (!count || count>128 || !m->pattern_rows || !m->tempo)
        return ATARI8_MPT_UNSUPPORTED;
    Atari8MptSongs result={0};
    /* A new branch may join an older song. Only a revisit in this walk
     * is a cycle. Mark terminal orders and jumps too, so no standalone
     * stop or jump-only cycle is offered as a playable subsong. */
    uint8_t visited[128]={0};
    for (unsigned start=0;start<count;++start) {
        if (visited[start]) continue;
        unsigned pos=start;
        bool music=false;
        while (pos<count && visited[pos]!=start+1u) {
            visited[pos]=(uint8_t)(start+1u);
            uint8_t pattern,arg;
            if (atari8_mpt_track_entry(m,0,pos,&pattern,&arg)!=ATARI8_MPT_OK)
                return ATARI8_MPT_BAD_FORMAT;
            if (pattern==255) { pos=arg; continue; }
            for (unsigned ch=1;ch<4 && pattern<64;++ch) {
                if (pos>=m->track_length[ch]/2 ||
                    atari8_mpt_track_entry(m,ch,pos,&pattern,&arg)!=ATARI8_MPT_OK)
                    return ATARI8_MPT_UNSUPPORTED;
            }
            if (pattern>=64) break;
            music=true;
            ++pos;
        }
        if (music) result.positions[result.count++]=(uint8_t)start;
    }
    *out=result;
    return ATARI8_MPT_OK;
}
