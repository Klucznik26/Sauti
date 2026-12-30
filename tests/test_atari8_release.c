/* Lookup identifiers remain stable for existing clients. Flags determine status. */
#include "maktabasauti/maktabasauti_md1.h"
#include "maktabasauti/maktabasauti_md2.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);return 1;} } while(0)

int main(void)
{
    static const char *const names[]={
        "atari-rmt-experimental","atari-sap-experimental",
        "lzss-pokey-experimental","lzss-pokey-stream-experimental","lzss-pokey-custom-experimental",
        "lz8","lz12","lz16","lzss",
        "atari-cmc-experimental","cmc","cm3","cms","cmr","dmc",
        "mpt-experimental","mpt","mpd","md1","md2","vgm-pokey-experimental"
    };
    const maktabasauti_registry_t *r=maktabasauti_default_registry();
    CHECK(r);
    for(size_t j=0;j<sizeof names/sizeof *names;++j){
        size_t hits=0;
        for(size_t i=0;i<maktabasauti_registry_codec_count(r);++i){
            maktabasauti_codec_info_t info={0};
            info.struct_size=sizeof info;
            CHECK(maktabasauti_registry_codec_info(r,i,&info)==MAKTABASAUTI_OK);
            if(strcmp(info.name,names[j]))continue;
            if(!(info.flags&MAKTABASAUTI_CODEC_CAN_DECODE) || (info.flags&MAKTABASAUTI_CODEC_EXPERIMENTAL)){
                fprintf(stderr,"Unexpected status for %s\n",info.name);
                return 1;
            }
            ++hits;
        }
        if(hits!=1){fprintf(stderr,"Expected one entry for %s, got %zu\n",names[j],hits);return 1;}
    }
    /* Resource descriptors are constructed outside the default registry. */
    static const uint8_t resident[2336]={0},bank[32]={0};
    maktabasauti_md1_resources_t one={sizeof one,resident,sizeof resident,bank,sizeof bank,NULL,0,0x503,0xd200,312,0,8};
    maktabasauti_md2_resources_t two={sizeof two,resident,sizeof resident,bank,sizeof bank,NULL,0,0x503,0xd200,312,0};
    maktabasauti_codec_t codec;
    CHECK(maktabasauti_md1_codec_init(&codec,&one)==MAKTABASAUTI_OK);
    CHECK(!(codec.flags&MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL));
    CHECK(maktabasauti_md2_codec_init(&codec,&two)==MAKTABASAUTI_OK);
    CHECK(!(codec.flags&MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL));
    printf("PASS: %zu default Atari entries and two sample resource descriptors\n",sizeof names/sizeof *names);
    return 0;
}
