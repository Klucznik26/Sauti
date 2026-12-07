#ifndef ATARI8_CODEC_READ_CONTRACT_H
#define ATARI8_CODEC_READ_CONTRACT_H
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* Rejected reads issue zero frames and leave the destination intact.
 * Rejected seeks preserve actual. Compare normal playback afterward against
 * its fresh/reset baseline to detect accidental state consumption. */
static inline void atari8_codec_bad_reads(const maktabasauti_codec_t *codec,void *state)
{
    int16_t output[32],guard[32]; memset(guard,0xa5,sizeof guard); memcpy(output,guard,sizeof output);
    size_t frames=99;
#define READ_CHECK(x) do { if (!(x)) { fprintf(stderr,"read contract: %s: %s\n",codec->name,#x); exit(1); } } while (0)
    READ_CHECK(codec->read(NULL,output,1,&frames)==MAKTABASAUTI_E_INVALID_ARGUMENT && frames==0);
    frames=99;
    READ_CHECK(codec->read(state,NULL,1,&frames)==MAKTABASAUTI_E_INVALID_ARGUMENT && frames==0);
    frames=99;
    READ_CHECK(codec->read(state,output,SIZE_MAX,&frames)==MAKTABASAUTI_E_INVALID_ARGUMENT && frames==0);
    READ_CHECK(codec->read(state,output,1,NULL)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    uint64_t actual=77;
    READ_CHECK(codec->seek(state,0,UINT32_MAX,&actual)==MAKTABASAUTI_E_INVALID_ARGUMENT && actual==77);
    READ_CHECK(codec->seek(NULL,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_INVALID_ARGUMENT && actual==77);
    READ_CHECK(codec->seek(state,0,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    READ_CHECK(!memcmp(output,guard,sizeof output));
    frames=99;
    READ_CHECK(codec->read(state,NULL,0,&frames)==MAKTABASAUTI_OK && frames==0);
#undef READ_CHECK
}
#endif
