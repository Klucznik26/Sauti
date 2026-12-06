#include "sauti_aac_bsac.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint8_t b[256]; size_t pos; } Writer;
static void put(Writer *w, unsigned width, unsigned value) {
    assert(w->pos+width<=sizeof(w->b)*8u);
    for (unsigned i=width;i>0;i--) {
        unsigned bit=(value>>(i-1u))&1u;
        uint8_t mask=(uint8_t)(1u<<(7u-w->pos%8u));
        w->b[w->pos/8u]=(uint8_t)((w->b[w->pos/8u]&~mask)|(bit?mask:0u));
        w->pos++;
    }
}
static Writer asc(unsigned index,unsigned channels,unsigned small,unsigned ext,unsigned ep,unsigned core,unsigned ext3) {
    Writer w={{0},0};
    put(&w,5,22); put(&w,4,index);
    if (index==15) put(&w,24,44100);
    put(&w,4,channels); put(&w,1,small); put(&w,1,core);
    if (core) put(&w,14,511);
    put(&w,1,ext);
    if (ext) { put(&w,5,17); put(&w,11,1900); put(&w,1,ext3); }
    put(&w,2,ep); return w;
}
static int parse_asc(const Writer *w,SautiAacBsacConfig *c) {
    return sauti_aac_bsac_asc_parse(w->b,(w->pos+7u)/8u,c);
}
static void bad_asc(Writer w,int expected) {
    SautiAacBsacConfig c,before;
    memset(&c,0xa5,sizeof c); before=c;
    assert(parse_asc(&w,&c)==expected && !memcmp(&c,&before,sizeof c));
}
static Writer frame(unsigned channels,unsigned sequence,unsigned mode,unsigned grouping,unsigned tns,unsigned sba) {
    Writer w={{0},0};
    put(&w,11,128); put(&w,4,3); put(&w,1,sba); put(&w,6,63); put(&w,2,3);
    for (unsigned c=0;c<channels;c++) put(&w,8,190+c);
    put(&w,5,7);
    for (unsigned c=0;c<channels;c++) { put(&w,5,31-c); put(&w,3,7-c); put(&w,3,c); put(&w,4,15-c); }
    put(&w,1,0); put(&w,2,sequence); put(&w,1,1);
    put(&w,sequence==2?4:6,sequence==2?8:20);
    if (sequence==2) put(&w,7,grouping);
    put(&w,1,1); put(&w,6,63);
    if (channels==2) put(&w,2,mode);
    for (unsigned c=0;c<channels;c++) {
        put(&w,1,tns);
        if (tns) for (unsigned win=0;win<(sequence==2?8u:1u);win++) {
            unsigned filters=sequence==2?1u:3u;
            unsigned resolution=3u+(win%2u);
            put(&w,sequence==2?1:2,filters); put(&w,1,resolution-3u);
            for (unsigned f=0;f<filters;f++) {
                unsigned order=f==2?0u:(sequence==2?7u:12u),compress=f%2u;
                put(&w,sequence==2?4:6,3); put(&w,sequence==2?3:5,order);
                if (order) {
                    unsigned width=resolution-compress;
                    put(&w,1,1); put(&w,1,compress);
                    for (unsigned i=0;i<order;i++) put(&w,width,(1u<<(width-1u))+(i%2u));
                }
            }
        }
        put(&w,1,0); /* LTP absent */
    }
    assert(w.pos<128u*8u);
    return w;
}
static void tests_asc(void) {
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    for (unsigned r=0;r<13;r++) for (unsigned c=1;c<=2;c++)
    for (unsigned f=0;f<2;f++) for (unsigned ext=0;ext<2;ext++) {
        Writer w=asc(r,c,f,ext,0,0,0);
        {
            Writer ep=w;SautiAacBsacConfig raw,split,saved;
            assert(parse_asc(&w,&raw)==1);ep.pos-=2;put(&ep,2,1);
            assert(sauti_aac_bsac_esc_asc_parse(ep.b,(ep.pos+7)/8,&split)==1);
            assert(!memcmp(&raw,&split,sizeof raw));
            saved=split;
            assert(sauti_aac_bsac_asc_parse(ep.b,(ep.pos+7)/8,&split)==-1&&!memcmp(&saved,&split,sizeof split));
            assert(sauti_aac_bsac_esc_asc_parse(w.b,(w.pos+7)/8,&split)==-1&&!memcmp(&saved,&split,sizeof split));
            for(unsigned unsupported=2;unsupported<=3;unsupported++){
                ep.pos-=2;put(&ep,2,unsupported);
                assert(sauti_aac_bsac_esc_asc_parse(ep.b,(ep.pos+7)/8,&split)==-1&&!memcmp(&saved,&split,sizeof split));
            }
        }

        SautiAacBsacConfig config;
        assert(parse_asc(&w,&config)==1);
        assert(config.rate_index==r && config.sample_rate==rates[r] && config.channels==c);
        assert(config.frame_samples==(f?960u:1024u) && config.extension==ext && config.bits==w.pos);
        if (ext) assert(config.num_of_subframe==17 && config.layer_length==1900);
        for (size_t n=0;n<(w.pos+7u)/8u;n++) {
            SautiAacBsacConfig before;
            memset(&config,0xa5,sizeof config); before=config;
            assert(sauti_aac_bsac_asc_parse(w.b,n,&config)==0);
            assert(!memcmp(&config,&before,sizeof config));
        }
    }
    {
        Writer w=asc(15,1,0,0,0,0,0); SautiAacBsacConfig c;
        assert(parse_asc(&w,&c)==1 && c.sample_rate==44100 && c.rate_index==4);
        w.b[3]^=0x10; bad_asc(w,-1); /* explicit rate no longer matches an existing table */
    }
    bad_asc(asc(13,1,0,0,0,0,0),0); bad_asc(asc(14,1,0,0,0,0,0),0);
    bad_asc(asc(4,0,0,0,0,0,0),-1); bad_asc(asc(4,8,0,0,0,0,0),0);
    bad_asc(asc(4,3,0,0,0,0,0),-1); bad_asc(asc(4,1,0,0,0,1,0),-1);
    bad_asc(asc(4,1,0,1,0,0,1),-1);
    for (unsigned ep=1;ep<4;ep++) bad_asc(asc(4,1,0,0,ep,0,0),-1);
}
static void tests_headers(void) {
    for (unsigned r=0;r<13;r++) for (unsigned small=0;small<2;small++)
    for (unsigned channels=1;channels<=2;channels++) for (unsigned seq=0;seq<4;seq++)
    for (unsigned sba=0;sba<2;sba++) for (unsigned tns=0;tns<2;tns++)
    for (unsigned grouping=0;grouping<3;grouping++) {
        unsigned mask=grouping==0?0u:grouping==1?0x55u:0x7fu;
        Writer a=asc(r,channels,small,0,0,0,0),w=frame(channels,seq,3,mask,tns,sba);
        SautiAacBsacConfig c; SautiAacBsacHeader h,before;
        assert(parse_asc(&a,&c)==1);
        assert(sauti_aac_bsac_header_parse(&c,w.b,128,&h)==1);
        assert(h.payload_bit==w.pos && h.top_layer==63 && h.base_snf==4 && h.sba_mode==sba);
        assert(h.ics.window_sequence==seq && h.ics.window_shape==1 && h.pns_start_sfb==63);
        assert(h.stereo_mode==(channels==2?3u:0u));
        if (seq==2) {
            unsigned total=0;
            for (unsigned g=0;g<h.ics.group_count;g++) total+=h.ics.group_length[g];
            assert(total==8);
            if (grouping==0) assert(h.ics.group_count==8 && h.ics.group_length[0]==1);
            else if (grouping==1) assert(h.ics.group_count==4 && h.ics.group_length[0]==2 && h.ics.group_length[3]==2);
            else assert(h.ics.group_count==1 && h.ics.group_length[0]==8);
        } else assert(h.ics.group_count==1 && h.ics.group_length[0]==1);
        if (tns) {
            assert(h.tns[0].filter[0][0].coefficients[0]==-4);
            assert(h.tns[0].filter[0][0].coefficients[1]==-3);
            assert(h.tns[0].filter[0][0].order==(seq==2?7u:12u));
        }
        memset(&h,0xa5,sizeof h); before=h;
        for (size_t n=0;n<128;n++) {
            /* Fix the embedded AU size to reach every truncation inside the header. */
            uint8_t cut[256]; memcpy(cut,w.b,sizeof cut);
            cut[0]=(uint8_t)(n>>3); cut[1]=(uint8_t)((cut[1]&31u)|((n&7u)<<5));
            int result=sauti_aac_bsac_header_parse(&c,cut,n,&h);
            if (n*8u<w.pos) assert(result==0 && !memcmp(&h,&before,sizeof h));
            else { assert(result==1); memset(&h,0xa5,sizeof h); }
        }
        w.b[0]=0; /* embedded size mismatch */
        assert(sauti_aac_bsac_header_parse(&c,w.b,128,&h)==0 && !memcmp(&h,&before,sizeof h));
    }
}
static void malformed_and_fuzz(void) {
    Writer a=asc(4,2,0,0,0,0,0),w=frame(2,0,0,0,0,0);
    SautiAacBsacConfig c; SautiAacBsacHeader h,before;
    uint32_t rng=1;
    assert(parse_asc(&a,&c)==1);
    memset(&h,0xa5,sizeof h); before=h;
    {
        Writer bad=w;
        bad.pos=75; put(&bad,1,1); /* reserved ICS bit */
        assert(sauti_aac_bsac_header_parse(&c,bad.b,128,&h)==0 && !memcmp(&h,&before,sizeof h));
        bad=w; bad.pos=79; put(&bad,6,63); /* max_sfb beyond the table */
        assert(sauti_aac_bsac_header_parse(&c,bad.b,128,&h)==0 && !memcmp(&h,&before,sizeof h));
        bad=frame(2,0,0,0,1,0);
        bad.pos=104; put(&bad,5,13); /* first long TNS order exceeds BSAC maximum */
        assert(sauti_aac_bsac_header_parse(&c,bad.b,128,&h)==0 && !memcmp(&h,&before,sizeof h));
    }
    /* The LTP flag is the last header bit in this synthetic frame. */
    w.b[(w.pos-1u)/8u]|=(uint8_t)(1u<<(7u-(w.pos-1u)%8u));
    assert(sauti_aac_bsac_header_parse(&c,w.b,128,&h)==-1 && !memcmp(&h,&before,sizeof h));
    for (unsigned trial=0;trial<20000;trial++) {
        size_t length=8u+trial%248u;
        for (size_t i=0;i<length;i++) { rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; w.b[i]=(uint8_t)rng; }
        w.b[0]=(uint8_t)(length>>3); w.b[1]=(uint8_t)((w.b[1]&31u)|((length&7u)<<5));
        memset(&h,0xa5,sizeof h); before=h;
        int result=sauti_aac_bsac_header_parse(&c,w.b,length,&h);
        if (result!=1) assert(!memcmp(&h,&before,sizeof h));
        else assert(h.payload_bit<=length*8u);
    }
}
int main(void) {
    tests_asc(); tests_headers(); malformed_and_fuzz();
    puts("native BSAC syntax: all passed"); return 0;
}
