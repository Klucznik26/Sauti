#include "../src/decoders/retro/atari8/atari8_mpt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void put16(uint8_t *p,unsigned v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static size_t music(uint8_t *p,bool padded)
{
    enum { base=0x4000, header=0x1ca };
    const unsigned tracks[]={base+header,base+header+6,base+header+10,base+header+14};
    unsigned first=base+header+18,extra=padded ? 6 : 0;
    size_t size=6+header+18+extra+5;
    memset(p,0,size); p[0]=p[1]=255;
    put16(p+2,base); put16(p+4,first+4);
    put16(p+6,first); put16(p+8,first); /* Shared instrument pointers. */
    put16(p+0x46,first+3);
    for (unsigned i=0;i<256;++i) p[0xc6+i]=(uint8_t)(i^0xa5u);
    for (unsigned ch=0;ch<4;++ch) {
        p[0x1c6+ch]=(uint8_t)tracks[ch]; p[0x1ca+ch]=(uint8_t)(tracks[ch]>>8);
        unsigned off=padded ? 0x1d0+ch*6 : 6+tracks[ch]-base;
        p[off]=(uint8_t)ch; p[off+1]=(uint8_t)(ch+10);
        p[off+2]=0xfe; p[off+3]=0;
    }
    p[0x1ce]=64; p[0x1cf]=6;
    unsigned off=6+first-base+extra;
    p[off]=0xa1; p[off+1]=0xb2; p[off+2]=0xc3; p[off+3]=0; p[off+4]=0xfe;
    return size;
}
static size_t bank(uint8_t *p)
{
    memset(p,0,800); p[0]=0x90; p[16]=0x91; p[1]=0x91; p[17]=0x93;
    for (unsigned i=32;i<800;++i) p[i]=(uint8_t)i;
    return 800;
}
static void layouts(void)
{
    uint8_t bytes[1024];
    for (unsigned layout=0;layout<2;++layout) for (unsigned variant=0;variant<4;++variant) {
        size_t size=music(bytes,layout!=0); Atari8Mpt m={0};
        CHECK(atari8_mpt_parse(bytes,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
        CHECK(m.load_address==0x4000 && m.pattern_rows==64 && m.tempo==6);
        CHECK(m.padded_tracks==(layout!=0) && m.data_bias==(layout ? 6u : 0u));
        CHECK(m.call_scanlines==(variant==ATARI8_MPT_MPD ? 156 : 312));
        CHECK(m.sample_channels==(variant==ATARI8_MPT_MD1 ? 1 : (variant==ATARI8_MPT_MD2 ? 2 : 0)));
        uint8_t frequency=0;
        CHECK(atari8_mpt_frequency(&m,0,0,&frequency)==ATARI8_MPT_OK && frequency==0xa5);
        CHECK(atari8_mpt_frequency(&m,1,0,&frequency)==ATARI8_MPT_OK && frequency==0xe5);
        CHECK(atari8_mpt_frequency(&m,2,0xc7,&frequency)==ATARI8_MPT_OK && frequency==0x22);
        CHECK(atari8_mpt_frequency(&m,3,0xff,&frequency)==ATARI8_MPT_OK && frequency==0x5a);
        CHECK(atari8_mpt_frequency(&m,4,0,&frequency)==ATARI8_MPT_OUT_OF_RANGE && frequency==0x5a);
        CHECK(m.instruments[0].data==m.instruments[1].data && m.instruments[0].size==3);
        CHECK(m.instruments[0].data[0]==0xa1 && m.instruments[0].data[2]==0xc3);
        CHECK(m.patterns[0].size==2 && m.patterns[0].data[1]==0xfe);
        CHECK(!m.patterns[1].data && !m.instruments[2].data);
        for (unsigned ch=0;ch<4;++ch) {
            uint8_t pattern=99,arg=99;
            CHECK(atari8_mpt_track_entry(&m,ch,0,&pattern,&arg)==ATARI8_MPT_OK);
            CHECK(pattern==ch && arg==ch+10);
            CHECK(m.tracks[ch].size==(layout || !ch ? 6u : 4u));
            CHECK(m.track_length[ch]==(!ch ? 6u : 4u));
            CHECK(atari8_mpt_track_entry(&m,ch,1000000000,&pattern,&arg)==ATARI8_MPT_OUT_OF_RANGE);
            CHECK(pattern==ch && arg==ch+10);
        }
        bytes[0]=bytes[1]=0;
        CHECK(atari8_mpt_parse(bytes,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
    }
    const char *names[]={".MPT","mpd","MD1",".md2","D8",".D15"};
    for (unsigned i=0;i<6;++i) {
        Atari8MptVariant v=ATARI8_MPT_D15;
        CHECK(atari8_mpt_variant(names[i],&v)==ATARI8_MPT_OK && (unsigned)v==i);
    }
    Atari8MptVariant v=ATARI8_MPT_MD1;
    CHECK(atari8_mpt_variant("mptm",&v)==ATARI8_MPT_UNSUPPORTED && v==ATARI8_MPT_MD1);
}
static void samples(void)
{
    uint8_t bytes[1024],module[1024]; size_t size=bank(bytes),msize=music(module,false);
    Atari8MptBank banks[2];
    for (unsigned i=0;i<2;++i) {
        CHECK(atari8_mpt_bank_parse(bytes,size,i ? ATARI8_MPT_D15 : ATARI8_MPT_D8,&banks[i])==ATARI8_MPT_OK);
        CHECK(banks[i].count==2 && banks[i].first_page==0x90 && !banks[i].trailing_bytes);
        CHECK(banks[i].samples[0].data==bytes+32 && banks[i].samples[0].size==256);
        CHECK(banks[i].samples[1].data==bytes+288 && banks[i].samples[1].size==512);
        CHECK(banks[i].samples[1].address==0x9100);
    }
    for (unsigned variant=0;variant<4;++variant) {
        Atari8Mpt m; Atari8MptBundle b={0},before=b;
        CHECK(atari8_mpt_parse(module,msize,(Atari8MptVariant)variant,&m)==ATARI8_MPT_OK);
        Atari8MptResult expected=variant>=ATARI8_MPT_MD1 ? ATARI8_MPT_NEEDS_SAMPLES : ATARI8_MPT_OK;
        CHECK(atari8_mpt_bind(&m,NULL,&b)==expected);
        if (expected!=ATARI8_MPT_OK) CHECK(!memcmp(&b,&before,sizeof b));
        for (unsigned i=0;i<2;++i) {
            bool valid=variant==ATARI8_MPT_MD1 || (variant==ATARI8_MPT_MD2 && !i);
            CHECK(atari8_mpt_bind(&m,&banks[i],&b)==(valid ? ATARI8_MPT_OK : ATARI8_MPT_UNSUPPORTED));
            if (valid) CHECK(b.has_bank && b.bank.count==2 && b.module.variant==(Atari8MptVariant)variant);
        }
    }
    Atari8MptBank b;
    CHECK(atari8_mpt_bank_parse(bytes,size+1,ATARI8_MPT_D8,&b)==ATARI8_MPT_OK && b.trailing_bytes==1);
}
static void malformed(void)
{
    uint8_t bytes[1024]; size_t size=music(bytes,false);
    Atari8Mpt m={0},before=m;
    for (size_t n=0;n<size;++n) CHECK(atari8_mpt_parse(bytes,n,ATARI8_MPT_MPT,&m)!=ATARI8_MPT_OK);
    CHECK(!memcmp(&m,&before,sizeof m));
    for (unsigned kind=0;kind<8;++kind) {
        size=music(bytes,false);
        if (kind==0) bytes[0]=1;
        if (kind==1) put16(bytes+4,0x3fff);
        if (kind==2) ++bytes[0x1c6];
        if (kind==3) ++bytes[0x1c7]; /* odd first track length */
        if (kind==4) put16(bytes+6,0xffff);
        if (kind==5) put16(bytes+6,0x4001);
        if (kind==6) size+=1; /* Not the exact padded-track correction. */
        if (kind==7) { bytes[0x1c7]=bytes[0x1c6]; bytes[0x1cb]=bytes[0x1ca]; }
        CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&m,&before,sizeof m));
    }
    size=bank(bytes); Atari8MptBank b={0},saved=b;
    for (size_t n=0;n<size;++n) CHECK(atari8_mpt_bank_parse(bytes,n,ATARI8_MPT_D8,&b)==ATARI8_MPT_BAD_FORMAT);
    CHECK(!memcmp(&b,&saved,sizeof b));
    for (unsigned kind=0;kind<5;++kind) {
        size=bank(bytes);
        if (kind==0) bytes[1]++;
        if (kind==1) bytes[16]=bytes[0];
        if (kind==2) { bytes[0]=0; bytes[16]=0; }
        if (kind==3) bytes[18]=1;
        if (kind==4) memset(bytes,0,32);
        CHECK(atari8_mpt_bank_parse(bytes,size,ATARI8_MPT_D15,&b)==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&b,&saved,sizeof b));
    }
    uint32_t random=0x4d5054;
    for (unsigned trial=0;trial<4096;++trial) {
        size=music(bytes,(trial&1)!=0);
        for (unsigned j=0;j<3;++j) {
            random=random*1664525u+1013904223u;
            bytes[(random>>16)%size]^=(uint8_t)(random>>8);
        }
        Atari8MptResult r=atari8_mpt_parse(bytes,size,(Atari8MptVariant)(trial%4),&m);
        CHECK(r==ATARI8_MPT_OK || r==ATARI8_MPT_BAD_FORMAT);
        size=bank(bytes); bytes[trial%32]^=(uint8_t)(random>>16);
        r=atari8_mpt_bank_parse(bytes,size,ATARI8_MPT_D8,&b);
        CHECK(r==ATARI8_MPT_OK || r==ATARI8_MPT_BAD_FORMAT);
    }
}
static void boundaries(void)
{
    uint8_t bytes[5000]; size_t size=music(bytes,false);
    Atari8Mpt m={0}; Atari8MptBank b={0};
    CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_D8,&m)==ATARI8_MPT_UNSUPPORTED);
    CHECK(atari8_mpt_parse(bytes,128u*1024u+1,ATARI8_MPT_MPT,&m)==ATARI8_MPT_LIMIT);
    bytes[0x1ce]=bytes[0x1cf]=0;
    CHECK(atari8_mpt_parse(bytes,size,ATARI8_MPT_MPT,&m)==ATARI8_MPT_OK);
    CHECK(m.pattern_rows==0 && m.tempo==0); /* Layout API preserves raw bytes. */
    size=bank(bytes);
    CHECK(atari8_mpt_bank_parse(bytes,size,ATARI8_MPT_MPT,&b)==ATARI8_MPT_UNSUPPORTED);
    CHECK(atari8_mpt_bank_parse(bytes,65569,ATARI8_MPT_D8,&b)==ATARI8_MPT_LIMIT);
    size=32+16*256; memset(bytes,0,size);
    for (unsigned i=0;i<16;++i) { bytes[i]=(uint8_t)(0x40+i); bytes[16+i]=(uint8_t)(0x41+i); }
    CHECK(atari8_mpt_bank_parse(bytes,size,ATARI8_MPT_D8,&b)==ATARI8_MPT_OK);
    CHECK(b.count==16 && b.samples[15].data==bytes+32+15*256 && b.samples[15].size==256);
}
static uint8_t *read_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb"); CHECK(f);
    CHECK(!fseek(f,0,SEEK_END)); long length=ftell(f);
    CHECK(length>0 && length<=128*1024 && !fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)length); CHECK(p);
    CHECK(fread(p,1,(size_t)length,f)==(size_t)length && !fclose(f));
    *size=(size_t)length; return p;
}
int main(int argc,char **argv)
{
    if (argc==3 || argc==5) {
        Atari8MptVariant v; CHECK(atari8_mpt_variant(argv[1],&v)==ATARI8_MPT_OK);
        size_t size; uint8_t *data=read_file(argv[2],&size);
        if (v==ATARI8_MPT_D8 || v==ATARI8_MPT_D15) {
            Atari8MptBank b; CHECK(argc==3 && atari8_mpt_bank_parse(data,size,v,&b)==ATARI8_MPT_OK);
            printf("BANK variant=%u bytes=%zu samples=%u trailing=%zu\n",(unsigned)v,size,b.count,b.trailing_bytes);
        } else {
            Atari8Mpt m; CHECK(atari8_mpt_parse(data,size,v,&m)==ATARI8_MPT_OK);
            printf("MODULE variant=%u bytes=%zu padded=%u bias=%zu scanlines=%u sample_channels=%u\n",
                (unsigned)v,size,(unsigned)m.padded_tracks,m.data_bias,m.call_scanlines,m.sample_channels);
            if (argc==5) {
                CHECK(atari8_mpt_variant(argv[3],&v)==ATARI8_MPT_OK);
                size_t bank_size; uint8_t *samples=read_file(argv[4],&bank_size);
                Atari8MptBank bank_info; Atari8MptBundle bundle;
                CHECK(atari8_mpt_bank_parse(samples,bank_size,v,&bank_info)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_bind(&m,&bank_info,&bundle)==ATARI8_MPT_OK);
                puts("PAIR: compatible (layout only; no PCM validation)"); free(samples);
            }
        }
        free(data); return 0;
    }
    CHECK(argc==1); layouts(); samples(); malformed(); boundaries();
    puts("PASS: MPT/MPD/MD1/MD2 layouts, padded tracks, D8/D15 banks and pair validation"); return 0;
}
