#include "../src/decoders/retro/atari8/atari8_mpt_load.h"
#include "mpt_load_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
void sauti_mpt_relocate_words_reference(uint8_t *,size_t,uint16_t);
static void kernel(void)
{
    const unsigned deltas[]={0,1,255,256,32768,65535};uint8_t a[320],b[320];unsigned cases=0;
    sauti_mpt_relocate_words(NULL,0,65535);
    for(unsigned offset=0;offset<16;++offset)for(unsigned n=0;n<130;++n)
    for(unsigned d=0;d<6;++d){
        memset(a,0xa5,sizeof a);for(unsigned i=0;i<n;++i)mpt_load_put16(a+offset+2*i,i%5?i*521u:0);
        memcpy(b,a,sizeof a);sauti_mpt_relocate_words(a+offset,n,(uint16_t)deltas[d]);
        sauti_mpt_relocate_words_reference(b+offset,n,(uint16_t)deltas[d]);CHECK(!memcmp(a,b,sizeof a));++cases;
    }
    for(unsigned value=0;value<65536;++value)for(unsigned d=0;d<6;++d){
        for(unsigned i=0;i<8;++i)mpt_load_put16(a+2*i,i==0?0u:i==1?65535u:value);
        memcpy(b,a,16);sauti_mpt_relocate_words(a,8,(uint16_t)deltas[d]);
        sauti_mpt_relocate_words_reference(b,8,(uint16_t)deltas[d]);CHECK(!memcmp(a,b,16));++cases;
    }
    printf("PASS: MPT pointer rebasing kernel: %u vector/tail/alignment/canary cases, all word values and null/sentinel distinction\n",cases);
}
static void memory_images(void)
{
    uint8_t input[4096],module[4096],bank_data[4096],bank_image[4096];
    uint8_t *ram=malloc(65536u),*mapped=malloc(65536u);CHECK(ram&&mapped);
    unsigned cases=0;uint64_t reads=0;
    for(unsigned variant=0;variant<4;++variant)for(unsigned padded=0;padded<2;++padded)
    for(unsigned extended=0;extended<2;++extended){
        size_t size=mpt_load_fixture(input,padded!=0,extended!=0),bank_size=mpt_load_bank(bank_data);
        for(unsigned i=0;i<37u;++i)bank_data[bank_size+i]=(uint8_t)(0xd5u^i);
        bank_size+=37u;Atari8Mpt source;Atari8MptBank bank;Atari8MptLoadPlan plan;
        CHECK(atari8_mpt_parse(input,size,(Atari8MptVariant)variant,&source)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bank_data,bank_size,variant==ATARI8_MPT_MD1?ATARI8_MPT_D15:ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_load_plan(&source,variant>=ATARI8_MPT_MD1?&bank:NULL,&plan)==ATARI8_MPT_OK);
        size_t count;CHECK(atari8_mpt_module_image(&source,plan.module_address,module,sizeof module,&count)==ATARI8_MPT_OK&&count==plan.module_file_size);
        memset(ram,0xa5,65536u);memset(mapped,0,65536u);
        memcpy(ram+plan.module_address,module+6,count-6u);memset(mapped+plan.module_address,1,count-6u);
        if(plan.has_bank){
            CHECK(atari8_mpt_bank_image(&bank,plan.bank_page,bank_image,sizeof bank_image,&count)==ATARI8_MPT_OK&&count==plan.bank_file_size);
            memcpy(ram+plan.bank_address,bank_image,count);memset(mapped+plan.bank_address,1,count);
        }
        for(unsigned address=0;address<65536u;++address){uint8_t value=0x3c;
            bool present=atari8_mpt_image_read(&plan,module,plan.has_bank?bank_image:NULL,(uint16_t)address,&value);
            CHECK(present==(mapped[address]!=0));CHECK(value==(present?ram[address]:0x3c));++reads;}
        uint8_t value=0x3c;Atari8MptLoadPlan bad=plan;bad.module_file_size=65543u;
        CHECK(!atari8_mpt_image_read(&bad,module,bank_image,plan.module_address,&value)&&value==0x3c);
        if(plan.has_bank){
            bad=plan;bad.bank_address=plan.module_address;
            CHECK(!atari8_mpt_image_read(&bad,module,bank_image,plan.module_address,&value)&&value==0x3c);
            bad=plan;bad.bank_address=65535;bad.bank_file_size=2;
            CHECK(!atari8_mpt_image_read(&bad,module,bank_image,65535,&value)&&value==0x3c);
            CHECK(!atari8_mpt_image_read(&plan,module,NULL,plan.module_address,&value)&&value==0x3c);
        }
        ++cases;
    }
    size_t size=mpt_load_fixture(input,false,false),written;Atari8Mpt source;
    CHECK(atari8_mpt_parse(input,size,ATARI8_MPT_MPT,&source)==ATARI8_MPT_OK);
    uint16_t address=(uint16_t)(65536u-(source.end_address-source.load_address+1u));
    CHECK(atari8_mpt_module_image(&source,address,module,sizeof module,&written)==ATARI8_MPT_OK);
    Atari8MptLoadPlan top={0};top.module_address=address;top.module_file_size=written;uint8_t value=0;
    CHECK(atari8_mpt_image_read(&top,module,NULL,65535,&value)&&value==module[written-1u]);
    value=0x3c;CHECK(!atari8_mpt_image_read(&top,module,NULL,0,&value)&&value==0x3c);
    free(ram);free(mapped);
    printf("PASS: MPT physical images: %u layouts, %llu address checks; module payload, bank headers/samples/trailing bytes, all holes, no-bank, overlap/wrap/missing inputs and FFFF boundary\n",cases,(unsigned long long)reads);
}
int main(void)
{
    kernel();memory_images();uint8_t source[4096],copy[4096],expected[4096],inplace[4096],bank_data[4096],bank_out[4096];
    size_t bs=mpt_load_bank(bank_data);unsigned cases=0;
    for(unsigned kind=0;kind<4;++kind)for(unsigned padded=0;padded<2;++padded)
    for(unsigned extended=0;extended<2;++extended){
        size_t size=mpt_load_fixture(source,padded!=0,extended!=0),normal=mpt_load_fixture(expected,false,extended!=0);
        Atari8Mpt m;CHECK(atari8_mpt_parse(source,size,(Atari8MptVariant)kind,&m)==ATARI8_MPT_OK);
        const unsigned addresses[]={0,0x1000,0x4000,0x9000,0xf000};
        for(unsigned i=0;i<5;++i){
            size_t written=999;memset(copy,0xa5,sizeof copy);
            CHECK(atari8_mpt_module_image(&m,(uint16_t)addresses[i],copy,sizeof copy,&written)==ATARI8_MPT_OK&&written==normal);
            Atari8Mpt n;CHECK(atari8_mpt_parse(copy,written,(Atari8MptVariant)kind,&n)==ATARI8_MPT_OK&&!n.padded_tracks);
            CHECK(n.load_address==addresses[i]&&n.pattern_rows==m.pattern_rows&&n.tempo==m.tempo);
            CHECK(!memcmp(n.frequency_tables,m.frequency_tables,256));
            for(unsigned ch=0;ch<4;++ch){CHECK(n.track_length[ch]==m.track_length[ch]);
                CHECK(n.tracks[ch].size==m.track_length[ch]);
                CHECK(!memcmp(n.tracks[ch].data,expected+0x1d0u+(m.tracks[ch].address-m.tracks[0].address),m.track_length[ch]));}
            CHECK(n.instruments[0].data==n.instruments[31].data&&!n.instruments[1].data);
            for(unsigned j=0;j<96;++j){Atari8MptSpan a=j<32?m.instruments[j]:m.patterns[j-32],b=j<32?n.instruments[j]:n.patterns[j-32];
                CHECK(a.size==b.size&&(!a.size||!memcmp(a.data,b.data,a.size)));}
            for(size_t j=written;j<sizeof copy;++j)CHECK(copy[j]==0xa5);
            memcpy(inplace,source,size);Atari8Mpt same;CHECK(atari8_mpt_parse(inplace,size,(Atari8MptVariant)kind,&same)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_module_image(&same,(uint16_t)addresses[i],inplace,sizeof inplace,&written)==ATARI8_MPT_OK&&!memcmp(inplace,copy,written));++cases;
        }
        memset(copy,0xa5,sizeof copy);size_t written=123;
        CHECK(atari8_mpt_module_image(&m,0x1000,copy,normal-1u,&written)==ATARI8_MPT_LIMIT&&written==123);
        CHECK(atari8_mpt_module_image(&m,0xffff,copy,sizeof copy,&written)==ATARI8_MPT_LIMIT&&written==123);
        for(unsigned j=0;j<sizeof copy;++j)CHECK(copy[j]==0xa5);
        memcpy(inplace,source,size);Atari8Mpt overlap;CHECK(atari8_mpt_parse(inplace,size,(Atari8MptVariant)kind,&overlap)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_module_image(&overlap,0x1000,inplace+1,sizeof inplace-1,&written)==ATARI8_MPT_BAD_FORMAT&&!memcmp(inplace,source,size));
        Atari8MptBank bank;CHECK(atari8_mpt_bank_parse(bank_data,bs,kind==ATARI8_MPT_MD1?ATARI8_MPT_D15:ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        Atari8MptLoadPlan plan,guard;memset(&plan,0xa5,sizeof plan);guard=plan;
        CHECK(atari8_mpt_load_plan(&m,NULL,&plan)==(kind>=ATARI8_MPT_MD1?ATARI8_MPT_NEEDS_SAMPLES:ATARI8_MPT_OK));
        if(kind>=ATARI8_MPT_MD1)CHECK(!memcmp(&plan,&guard,sizeof plan));
        CHECK(atari8_mpt_load_plan(&m,&bank,&plan)==(kind>=ATARI8_MPT_MD1?ATARI8_MPT_OK:ATARI8_MPT_UNSUPPORTED));
        if(kind>=ATARI8_MPT_MD1)CHECK(plan.module_address==0x4000&&plan.bank_page==0x90&&plan.bank_file_size==bs&&plan.module_file_size==normal&&plan.normalized_tracks==(padded!=0)&&plan.synthesized_track_bytes==(padded&&extended?2u:0u));
    }
    Atari8MptBank bank;CHECK(atari8_mpt_bank_parse(bank_data,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    size_t written=0;CHECK(atari8_mpt_bank_image(&bank,0x10,bank_out,sizeof bank_out,&written)==ATARI8_MPT_OK&&written==bs);
    CHECK(bank_out[0]==0x10&&bank_out[1]==0x11&&bank_out[16]==0x11&&bank_out[17]==0x13&&!memcmp(bank_out+32,bank_data+32,bs-32));
    size_t ms=mpt_load_fixture(source,false,false);Atari8Mpt m,n;
    CHECK(atari8_mpt_parse(source,ms,ATARI8_MPT_MD1,&m)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_module_image(&m,0x9000,copy,sizeof copy,&written)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_parse(copy,written,ATARI8_MPT_MD1,&n)==ATARI8_MPT_OK);
    Atari8MptLoadPlan plan;CHECK(atari8_mpt_load_plan(&n,&bank,&plan)==ATARI8_MPT_OK&&plan.bank_page==0x10);
    CHECK(atari8_mpt_module_image(&m,0x1000,copy,sizeof copy,&written)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_parse(copy,written,ATARI8_MPT_MD1,&n)==ATARI8_MPT_OK);
    Atari8MptBank low;CHECK(atari8_mpt_bank_parse(bank_out,bs,ATARI8_MPT_D8,&low)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_load_plan(&n,&low,&plan)==ATARI8_MPT_OK&&plan.bank_page==0xcd);
    memcpy(inplace,bank_data,bs);CHECK(atari8_mpt_bank_parse(inplace,bs,ATARI8_MPT_D8,&low)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_image(&low,0x10,inplace,sizeof inplace,&written)==ATARI8_MPT_OK&&!memcmp(inplace,bank_out,bs));
    memset(bank_out,0xa5,sizeof bank_out);written=123;
    CHECK(atari8_mpt_bank_image(&bank,0,bank_out,sizeof bank_out,&written)==ATARI8_MPT_OUT_OF_RANGE&&written==123);
    CHECK(atari8_mpt_bank_image(&bank,254,bank_out,sizeof bank_out,&written)==ATARI8_MPT_OUT_OF_RANGE&&written==123);
    CHECK(atari8_mpt_bank_image(&bank,0x10,bank_out,bs-1,&written)==ATARI8_MPT_LIMIT&&written==123);
    for(unsigned i=0;i<sizeof bank_out;++i)CHECK(bank_out[i]==0xa5);
    /* Trailing bank bytes are real input, even beyond the declared samples. */
    memcpy(bank_data+bs,"trailing bytes are preserved",28);
    CHECK(atari8_mpt_bank_parse(bank_data,bs+28u,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_image(&bank,0x10,bank_out,sizeof bank_out,&written)==ATARI8_MPT_OK&&written==bs+28u);
    CHECK(!memcmp(bank_out+32,bank_data+32,bs-32u+28u));
    CHECK(atari8_mpt_module_image(&m,0x9300,copy,sizeof copy,&written)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_parse(copy,written,ATARI8_MPT_MD1,&n)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_load_plan(&n,&bank,&plan)==ATARI8_MPT_OK&&plan.bank_page==0x10);
    /* A large valid module leaves neither a low nor a high bank slot. */
    uint8_t *large=calloc(1,65542u);CHECK(large);memcpy(large,source,ms);
    size_t large_size=0xbf00u+6u;mpt_load_put16(large+4,0xfeff);
    Atari8Mpt huge;CHECK(atari8_mpt_parse(large,large_size,ATARI8_MPT_MD1,&huge)==ATARI8_MPT_OK);
    Atari8MptLoadPlan before;memset(&plan,0xa5,sizeof plan);before=plan;
    CHECK(atari8_mpt_load_plan(&huge,&bank,&plan)==ATARI8_MPT_LIMIT&&!memcmp(&plan,&before,sizeof plan));
    free(large);
    CHECK(atari8_mpt_parse(source,ms,ATARI8_MPT_MD2,&n)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bank_data,bs,ATARI8_MPT_D15,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_load_plan(&n,&bank,&plan)==ATARI8_MPT_UNSUPPORTED&&!memcmp(&plan,&before,sizeof plan));
    printf("PASS: MPT-family load images: %u relocation/normalization cases, all four variants, missing-row FF policy, aliases/nulls, in-place, collisions and atomic errors\n",cases);
    return 0;
}
