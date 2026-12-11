/* Optional comparison with ASAP's independently implemented transfer.
 * Compile with ASAP_REFERENCE_C pointing to a locally supplied generated
 * asap.c. It and its player data are not bundled or linked into Sauti.
 * Including this external TU exposes its non-file-writing native serializer. */
#ifndef ASAP_REFERENCE_C
#error Define ASAP_REFERENCE_C for the separately supplied ASAP source
#endif
#include ASAP_REFERENCE_C
#include "../src/decoders/retro/atari8/atari8_mpt_load.h"
#include "mpt_load_fixture.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    const char *names[]={"fixture.mpt","fixture.mpd","fixture.md1","fixture.md2"};
    const unsigned bases[]={0,0x1000,0x4000,0x9000,0xf000};
    uint8_t input[4096],output[4096];unsigned cases=0;
    for(unsigned variant=0;variant<4;++variant)for(unsigned padded=0;padded<2;++padded)
    for(unsigned extended=0;extended<2;++extended){
        size_t size=mpt_load_fixture(input,padded!=0,extended!=0);Atari8Mpt module;
        CHECK(atari8_mpt_parse(input,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
        for(unsigned placement=0;placement<261;++placement){
            unsigned address=placement<5u?bases[placement]:0x1000u+(placement-5u)*129u;
            ASAPInfo *info=ASAPInfo_New();ASAPWriter *writer=ASAPWriter_New();CHECK(info&&writer);
            CHECK(ASAPInfo_Load(info,names[variant],input,(int)size));
            CHECK(ASAPInfo_SetMusicAddress(info,(int)address));
            writer->outputLen=0; /* Public Write resets this before the private serializer. */
            const uint8_t *expected=ASAPWriter_WriteNative(writer,info,input,(int)size,false);CHECK(expected);
            size_t written=0;CHECK(atari8_mpt_module_image(&module,(uint16_t)address,output,sizeof output,&written)==ATARI8_MPT_OK);
            if(written!=(size_t)ASAPWriter_GetOutputLength(writer)||memcmp(output,expected,written)){
                fprintf(stderr,"ASAP transfer mismatch variant=%u padded=%u extended=%u address=%04x size=%zu expected=%d\n",
                    variant,padded,extended,address,written,ASAPWriter_GetOutputLength(writer));return 1;
            }
            ASAPWriter_Delete(writer);ASAPInfo_Delete(info);++cases;
        }
    }
    printf("PASS: native MPT-family relocation vs ASAP: %u byte-identical images; four variants, compact/padded and missing-row cases, shared/null pointers and 256 address phases\n",cases);
    return 0;
}
