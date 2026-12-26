#include "maktabasauti/maktabasauti_codec.h"
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <stdbool.h>
#include "atari8_codec_read_contract.h"
#include "rmt_extended_sequence_fixture.h"
#include "rmt_v2_song_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_rmt_desc;

typedef struct { const uint8_t *data; size_t size; unsigned allocs, frees; const maktabasauti_option_t *options; size_t count; unsigned attempts,fail_on; } Host;
static void *MAKTABASAUTI_CALL alloc_host(void *u,size_t n) { Host *h=u; if (++h->attempts==h->fail_on) return NULL; void *p=malloc(n); if (p) ++h->allocs; return p; }
static void MAKTABASAUTI_CALL free_host(void *u,void *p) { Host *h=u; CHECK(p); ++h->frees; free(p); }
static maktabasauti_result_t MAKTABASAUTI_CALL map_host(void *u,maktabasauti_reader_t *r,const uint8_t **data,size_t *size)
{ Host *h=u; (void)r; *data=h->data; *size=h->size; return MAKTABASAUTI_OK; }
static const char *MAKTABASAUTI_CALL option_host(void *u,const char *key)
{ Host *h=u; for (size_t i=0;i<h->count;++i) if (!strcmp(h->options[i].key,key)) return h->options[i].value; return NULL; }
static const char *MAKTABASAUTI_CALL legacy_option_host(void *u,const char *key)
{ const char *s=option_host(u,key);return s?s:!strcmp(key,"rmt.subsong.lines")?"LeGaCy":NULL; }

static size_t fixture(uint8_t *f,bool stereo)
{
    uint8_t *m=f+6;
    size_t size=6u+(stereo ? 0x37u : 0x33u), jump=stereo ? 0x33u : 0x2fu;
    memset(f,0,size); f[0]=f[1]=0xff; f[3]=f[5]=0x40; f[4]=stereo ? 0x36 : 0x32;
    memcpy(m,stereo ? "RMT8" : "RMT4",4); m[4]=1; m[5]=4; m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x12; m[11]=0x40; m[12]=0x13; m[13]=0x40; m[14]=0x2b; m[15]=0x40;
    m[0x10]=0x14; m[0x11]=0x40; m[0x12]=0x27; m[0x13]=0x40;
    m[0x14]=m[0x15]=12; m[0x16]=16; m[0x17]=13;
    m[0x21]=m[0x24]=0xff; m[0x22]=m[0x25]=0x1a; m[0x23]=60; m[0x26]=100;
    m[0x27]=0xc0; m[0x28]=3; m[0x29]=0x3e; m[0x2a]=63;
    memset(m+0x2b,0xff,stereo ? 8u : 4u); m[0x2b]=0; if (stereo) m[0x2f]=0;
    m[jump]=0xfe; m[jump+2]=0x2b; m[jump+3]=0x40;
    return size;
}

static void exercise(bool stereo, unsigned version)
{
    uint8_t data[128];
    Host h={0};
    maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info;
    void *state=NULL;
    size_t got;
    uint64_t actual;
    int16_t first[256], after[256];
    h.size=fixture(data,stereo); h.data=data; data[13]=(uint8_t)version;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host; host.map=map_host;
    CHECK(maktabasauti_rmt_desc.probe(&maktabasauti_rmt_desc,data,h.size,NULL)>0);
    CHECK(maktabasauti_rmt_desc.probe(&maktabasauti_rmt_desc,data,9,NULL)==0);
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && state);
    atari8_codec_bad_reads(&maktabasauti_rmt_desc,state);
    CHECK(info.sample_rate==48000 && info.channels==(stereo ? 2u : 1u) &&
          info.native_format==MAKTABASAUTI_FORMAT_S16 && info.total_frames>100 &&
          info.total_frames!=MAKTABASAUTI_UNKNOWN_LENGTH);
    memset(data,0,h.size); /* stream owns its bytes */
    CHECK(maktabasauti_rmt_desc.read(state,first,128,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_rmt_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
          memcmp(first,after,128u*info.channels*sizeof(int16_t))==0);
    CHECK(maktabasauti_rmt_desc.seek(state,info.total_frames+1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_rmt_desc.seek(state,info.total_frames,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,after,1,&got)==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    maktabasauti_rmt_desc.close(state);
    CHECK(h.allocs==h.frees);
}

static void v2_metadata_only(bool stereo)
{
    static const uint8_t meta[]="RMX1\x9b" "NAME \"\xd3on\x60\x7b\"\x9b" "AUTHOR \"Artist\"\x9b"
                                "DATE \"2026\"\x9b" "SONGS 1\x9b" "DEFSONG 0\x9b"
                                "TIME 0:00.250 LOOP\x9b" "X-TAG \"One\"\x9b"
                                "X-TAG \"Two\"\x9b" "X`TAG\x9b" "\0\x60";
    uint8_t data[256],saved[256];
    size_t pos=fixture(data,stereo), len=sizeof(meta)-1u;
    uint16_t end=(uint16_t)(0x2000u+len-1u);
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    void *state=NULL; char text[32]; size_t needed,got; uint64_t actual;
    int16_t first[256],after[256];
    data[13]=2;
    data[pos]=0; data[pos+1]=0x20; data[pos+2]=(uint8_t)end; data[pos+3]=(uint8_t)(end>>8); pos+=4;
    memcpy(data+pos,meta,len); pos+=len;
    data[pos]=0xe0; data[pos+1]=0x02; data[pos+2]=0xe1; data[pos+3]=0x02;
    data[pos+4]=(uint8_t)end; data[pos+5]=(uint8_t)(end>>8); pos+=6;
    memcpy(saved,data,pos); h.data=data; h.size=pos; host.struct_size=sizeof(host); host.user=&h;
    host.alloc=alloc_host; host.free=free_host; host.map=map_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==12000);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
    strcpy(text,"guard");
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,9,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL &&
          needed==10 && !strcmp(text,"guard"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          !strcmp(text,"Son\xe2\x99\xa6\xe2\x99\xa0"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"artist",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"Artist"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"date",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2026"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.0.key",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"NAME"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.0.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          !strcmp(text,"\"Son\xe2\x99\xa6\xe2\x99\xa0\""));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.6.key",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"X-TAG"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.6.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"\"One\""));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.7.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"\"Two\""));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.8.key",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"X`TAG"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.8.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,""));
    strcpy(text,"guard"); needed=0;
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.6.value",text,5,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL &&
          needed==6 && !strcmp(text,"guard"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.9.key",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.999999999999.key",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.0.bad",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"instrument.0",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_rmt_desc.read(state,first,128,&got)==MAKTABASAUTI_OK && got==128);
    memset(data,0,pos);
    CHECK(maktabasauti_rmt_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          !strcmp(text,"Son\xe2\x99\xa6\xe2\x99\xa0"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.7.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"\"Two\""));
    CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state);
    state=NULL;
    { maktabasauti_option_t sub={"rmt.subsong","0"};
      h.data=saved; h.options=&sub; h.count=1; host.option=option_host;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==12000);
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL; sub.value="1";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state); }
    /* Explicitly associate a sequence line with the sole metadata song.
     * Line 1 is a jump to line 0, so its PCM agrees but its duration must
     * come from that song's TIME rather than the inferred cycle. */
    { maktabasauti_option_t selected[]={{"rmt.start_line","1"},{"rmt.subsong","0"}};
      h.data=saved; h.options=selected; h.count=2; host.option=option_host;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==12000);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL;
      selected[1].value="1";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state);
      h.options=NULL; h.count=0; }
    /* Disabling generic looping keeps the declared song duration; a
     * format-specific loop count still takes precedence over that duration. */
    { maktabasauti_option_t loopopts[]={{"loop","off"},{"rmt.loops","1"}};
      h.data=saved; h.options=loopopts; h.count=1; host.option=option_host;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==12000);
      CHECK(maktabasauti_rmt_desc.seek(state,11990,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==11990);
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==10);
      CHECK(maktabasauti_rmt_desc.read(state,after,1,&got)==MAKTABASAUTI_EOF && got==0);
      maktabasauti_rmt_desc.close(state); state=NULL;
      h.count=2;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames!=12000);
      maktabasauti_rmt_desc.close(state); state=NULL;
      loopopts[0].value="on"; h.count=1;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
      maktabasauti_rmt_desc.close(state); state=NULL;
    }
    { maktabasauti_option_t duration={"rmt.duration_ms","125"};
      h.data=saved; h.options=&duration; h.count=1; host.option=option_host;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==6000);
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL;
    }
    maktabasauti_option_t opts[]={{"rmt.loops","1"},{"rmt.text_encoding","latin1"}};
    h.data=saved; h.options=opts; h.count=2; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
          info.total_frames!=12000);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          !strcmp(text,"Son\xe2\x99\xa6\xe2\x99\xa0"));
    maktabasauti_rmt_desc.close(state);
    state=NULL; h.options=NULL; h.count=0;
    { maktabasauti_option_t basis={"rmt.loop_basis","control"};
      h.options=&basis; h.count=1; host.option=option_host;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
            info.total_frames==(uint64_t)5u*312u*114u*48000u/1773447u);
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL; h.options=NULL; h.count=0; }
    { size_t repeat_pos=0;
      for (size_t i=0;i+6u<=pos;++i) if (!memcmp(saved+i,"X`TAG\x9b",6u)) { repeat_pos=i; break; }
      CHECK(repeat_pos!=0); memcpy(saved+repeat_pos,"TIME ",5u);
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==12000);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.8.key",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"TIME"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.8.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,""));
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL; memcpy(saved+repeat_pos,"X`TAG",5u); }
    { size_t time_pos=0;
      for (size_t i=0;i+9u<=pos;++i) if (!memcmp(saved+i,"TIME 0:00",9u)) { time_pos=i; break; }
      CHECK(time_pos!=0); saved[time_pos+7]='9';
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames!=12000);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.5.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:90.250 LOOP"));
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL; saved[time_pos+7]='0'; }
    size_t title_pos=0;
    for (size_t i=0;i+7u<=pos;++i) if (!memcmp(saved+i,"NAME \"\xd3",7u)) {
        title_pos=i+6u; break;
    }
    CHECK(title_pos!=0);
    { size_t repeat_pos=0;
      for (size_t i=0;i+5u<=pos;++i) if (!memcmp(saved+i,"DATE ",5u)) { repeat_pos=i; break; }
      CHECK(repeat_pos!=0); memcpy(saved+repeat_pos,"NAME",4u);
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"Son\xe2\x99\xa6\xe2\x99\xa0"));
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL;
      memcpy(saved+repeat_pos,"DATE",4u); }
    saved[title_pos+5]='!'; /* malformed title remains available as raw metadata */
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.0.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          !strcmp(text,"\"Son\xe2\x99\xa6\xe2\x99\xa0!"));
    CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL; saved[title_pos+5]='"';
    saved[title_pos]=0x9c; /* Unsupported ATASCII editor control. */
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    strcpy(text,"guard"); needed=123;
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==
          MAKTABASAUTI_E_UNSUPPORTED_FEATURE && needed==123 && !strcmp(text,"guard"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"artist",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          !strcmp(text,"Artist"));
    CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL; saved[title_pos]=0xd3;
    for (size_t i=0;i+7u<=pos;++i) if (!memcmp(saved+i,"SONGS 1",7u)) {
        saved[i+6]='2'; break;
    }
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==
          MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
    { maktabasauti_option_t line={"rmt.start_line","0"};
      h.options=&line; h.count=1;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames!=12000);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.3.value",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(first,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL; h.options=NULL; h.count=0; }
    { maktabasauti_option_t selected[]={{"rmt.start_line","1"},{"rmt.subsong","1"}};
      h.options=selected; h.count=2;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE);
      maktabasauti_rmt_desc.close(state); state=NULL; h.options=NULL; h.count=0; }
    { maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,1"},{"rmt.subsong","1"}};
      h.options=mapped; h.count=2;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
      maktabasauti_rmt_desc.close(state); state=NULL;
      mapped[1].value="0";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==12000);
      maktabasauti_rmt_desc.close(state); state=NULL;
      mapped[0].value="0";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
      h.options=NULL; h.count=0; }
    CHECK(h.allocs==h.frees);
}

static void v2_song_map_time(void)
{
    static const uint8_t meta[]="RMX1\x9b" "SONGS 2\x9b" "DEFSONG 1\x9b"
        "TIME 0:00.250\x9b" "TIME 0:00.500\x9b" "\0\x60";
    uint8_t data[256]; size_t pos=fixture(data,false), len=sizeof(meta)-1u;
    uint16_t end=(uint16_t)(0x2000u+len-1u);
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t opts[]={{"rmt.subsong.lines","0,1"},{"rmt.subsong","0"},{"rmt.loops","1"}};
    void *state=NULL; size_t got,needed; uint64_t actual; int16_t pcm[32],again[32]; char text[16];
    data[13]=2;
    data[pos]=0; data[pos+1]=0x20; data[pos+2]=(uint8_t)end; data[pos+3]=(uint8_t)(end>>8); pos+=4;
    memcpy(data+pos,meta,len); pos+=len;
    data[pos]=0xe0; data[pos+1]=2; data[pos+2]=0xe1; data[pos+3]=2;
    data[pos+4]=(uint8_t)end; data[pos+5]=(uint8_t)(end>>8); pos+=6;
    h.data=data; h.size=pos; h.options=opts; h.count=1;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==24000);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.default_song",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_rmt_desc.read(state,pcm,32,&got)==MAKTABASAUTI_OK && got==32);
    CHECK(maktabasauti_rmt_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_rmt_desc.read(state,again,32,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(pcm,again,sizeof(pcm)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    h.count=2;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==12000);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opts[1].value="1"; h.count=3;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames!=24000);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opts[0].key="rmt.start_line"; opts[0].value="1"; h.count=2;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"unsupported"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.known_count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
    maktabasauti_rmt_desc.close(state);
    CHECK(h.allocs==h.frees);
}

static void read_frames(void *state, int16_t *dst, size_t frames, unsigned channels)
{
    size_t used=0;
    while (used<frames) {
        size_t want=frames-used, got=0;
        if (want>128u) want=128u;
        CHECK(maktabasauti_rmt_desc.read(state,dst+used*channels,want,&got)==MAKTABASAUTI_OK && got==want);
        used+=got;
    }
}

static void v2_structural_song_map(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_song_fixture(data,width,1,0);
        size_t plain_n=rmt_v2_song_fixture(plain,width,0,0);
        size_t songs=0, frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,2,4"},{"rmt.subsong","2"}};
        maktabasauti_option_t baseline[]={{"rmt.start_line","4"},{"rmt.duration_ms","223"}};
        maktabasauti_option_t legacy={"rmt.subsong.lines","legacy"};
        void *state=NULL; char text[32];
        int16_t *automatic, *explicit_map, *v1;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*223u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"4"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"4"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.2.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.223"));
        automatic=malloc(frames*channels*sizeof *automatic);
        explicit_map=malloc(frames*channels*sizeof *explicit_map);
        v1=malloc(frames*channels*sizeof *v1);
        CHECK(automatic && explicit_map && v1);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"complete"));
        read_frames(state,explicit_map,frames,channels);
        CHECK(!memcmp(automatic,explicit_map,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=baseline; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,v1,frames,channels);
        CHECK(!memcmp(automatic,v1,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(explicit_map); free(v1);
        h.data=data; h.size=n; h.options=&legacy; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 3",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='4';
        h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_span_song_map(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_span_fixture(data,width,1);
        size_t plain_n=rmt_v2_span_fixture(plain,width,0);
        size_t songs=0, frames, second_frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,3"},{"rmt.subsong","0"}};
        maktabasauti_option_t baseline[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t loop_only[]={{"rmt.start_line","1"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t second={"rmt.subsong","1"};
        maktabasauti_option_t second_v1[]={{"rmt.start_line","3"},{"rmt.duration_ms","101"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other, *v1;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.200"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        v1=malloc(frames*channels*sizeof *v1);
        CHECK(automatic && other && v1);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"complete"));
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=baseline; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,v1,frames,channels);
        CHECK(!memcmp(automatic,v1,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=loop_only; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=&second; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        second_frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && second_frames==(size_t)(48000u*101u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.1.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.101"));
        read_frames(state,automatic,second_frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=second_v1; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==second_frames);
        read_frames(state,v1,second_frames,channels);
        CHECK(!memcmp(automatic,v1,second_frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other); free(v1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.data=data; h.size=n; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_finite_song_end(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_finite_fixture(data,width,1);
        size_t plain_n=rmt_v2_finite_fixture(plain,width,0);
        size_t songs=0, frames, got, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,2"},{"rmt.subsong","1"}};
        maktabasauti_option_t baseline[]={{"rmt.start_line","2"},{"rmt.duration_ms","50"}};
        maktabasauti_option_t longer[]={{"rmt.subsong","1"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t loop_song={"rmt.subsong","0"};
        void *state=NULL; char text[32];
        int16_t *automatic, *other, *past;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*50u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.1.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.050"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(9600u*channels*sizeof *other);
        past=malloc(9600u*channels*sizeof *past);
        CHECK(automatic && other && past);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=baseline; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=longer; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==9600u);
        got=0;
        CHECK(maktabasauti_rmt_desc.read(state,past,9600u,&got)==MAKTABASAUTI_E_CORRUPT_DATA &&
              got>frames && got<9600u);
        CHECK(!memcmp(past,automatic,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=&loop_song; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==9600u);
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        read_frames(state,other,9600u,channels);
        CHECK(memcmp(other,automatic,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other); free(past);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_goto_entry(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_goto_fixture(data,width,1);
        size_t plain_n=rmt_v2_goto_fixture(plain,width,0);
        size_t songs=0, frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,1"},{"rmt.subsong","0"}};
        maktabasauti_option_t at_goto[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t at_target[]={{"rmt.start_line","3"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t other_song[]={{"rmt.start_line","1"},{"rmt.duration_ms","200"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.200"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        CHECK(automatic && other);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=at_goto; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=at_target; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=other_song; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other);
        h.data=data; h.size=n;
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_shared_loop(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_shared_fixture(data,width,1);
        size_t plain_n=rmt_v2_shared_fixture(plain,width,0);
        size_t songs=0, frames, second_frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,3"},{"rmt.subsong","0"}};
        maktabasauti_option_t first[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t joined[]={{"rmt.start_line","3"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t second={"rmt.subsong","1"};
        maktabasauti_option_t second_v1[]={{"rmt.start_line","3"},{"rmt.duration_ms","101"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        CHECK(automatic && other);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=first; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=joined; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=&second; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        second_frames=(size_t)info.total_frames;
        CHECK(second_frames==(size_t)(48000u*101u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        read_frames(state,automatic,second_frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=second_v1; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==second_frames);
        read_frames(state,other,second_frames,channels);
        CHECK(!memcmp(automatic,other,second_frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.data=data; h.size=n; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_silent_prefix(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_silent_fixture(data,width,1);
        size_t plain_n=rmt_v2_silent_fixture(plain,width,0);
        size_t songs=0, frames, second_frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","3,5"},{"rmt.subsong","0"}};
        maktabasauti_option_t first[]={{"rmt.start_line","3"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t silent[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t second={"rmt.subsong","1"};
        maktabasauti_option_t second_v1[]={{"rmt.start_line","5"},{"rmt.duration_ms","101"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"5"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.200"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        CHECK(automatic && other);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=first; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=silent; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=&second; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        second_frames=(size_t)info.total_frames;
        CHECK(second_frames==(size_t)(48000u*101u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"5"));
        read_frames(state,automatic,second_frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=second_v1; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==second_frames);
        read_frames(state,other,second_frames,channels);
        CHECK(!memcmp(automatic,other,second_frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.data=data; h.size=n; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_join_audible(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_join_fixture(data,width,1);
        size_t plain_n=rmt_v2_join_fixture(plain,width,0);
        size_t songs=0, frames, second_frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,2"},{"rmt.subsong","0"}};
        maktabasauti_option_t first[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t joined[]={{"rmt.start_line","2"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t second={"rmt.subsong","1"};
        maktabasauti_option_t second_v1[]={{"rmt.start_line","2"},{"rmt.duration_ms","101"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.200"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        CHECK(automatic && other);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=first; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=joined; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=&second; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        second_frames=(size_t)info.total_frames;
        CHECK(second_frames==(size_t)(48000u*101u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        read_frames(state,automatic,second_frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=second_v1; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==second_frames);
        read_frames(state,other,second_frames,channels);
        CHECK(!memcmp(automatic,other,second_frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.data=data; h.size=n; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_channel_split(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_channel_fixture(data,width,1);
        size_t plain_n=rmt_v2_channel_fixture(plain,width,0);
        size_t songs=0, frames, second_frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","2,5"},{"rmt.subsong","0"}};
        maktabasauti_option_t first[]={{"rmt.start_line","2"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t split[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t second={"rmt.subsong","1"};
        maktabasauti_option_t second_v1[]={{"rmt.start_line","5"},{"rmt.duration_ms","101"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"5"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.200"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        CHECK(automatic && other);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=first; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=split; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=&second; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        second_frames=(size_t)info.total_frames;
        CHECK(second_frames==(size_t)(48000u*101u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"5"));
        read_frames(state,automatic,second_frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=second_v1; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==second_frames);
        read_frames(state,other,second_frames,channels);
        CHECK(!memcmp(automatic,other,second_frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.data=data; h.size=n; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_placeholder(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512];
        size_t n=rmt_v2_placeholder_fixture(data,width,1);
        size_t plain_n=rmt_v2_placeholder_fixture(plain,width,0);
        size_t songs=0, frames, second_frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","4,6"},{"rmt.subsong","0"}};
        maktabasauti_option_t first[]={{"rmt.start_line","4"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t quiet[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t second={"rmt.subsong","1"};
        maktabasauti_option_t second_v1[]={{"rmt.start_line","6"},{"rmt.duration_ms","101"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other;
        CHECK(n && plain_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"4"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"4"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"6"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.200"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        CHECK(automatic && other);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=first; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=quiet; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=&second; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        second_frames=(size_t)info.total_frames;
        CHECK(second_frames==(size_t)(48000u*101u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"6"));
        read_frames(state,automatic,second_frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=second_v1; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==second_frames);
        read_frames(state,other,second_frames,channels);
        CHECK(!memcmp(automatic,other,second_frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='3';
        h.data=data; h.size=n; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

static void v2_long_pattern(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], plain[512], shortened[512];
        size_t n=rmt_v2_long_fixture(data,width,1);
        size_t plain_n=rmt_v2_long_fixture(plain,width,0);
        size_t songs=0, frames, second_frames, needed;
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,2,4"},{"rmt.subsong","0"}};
        maktabasauti_option_t first[]={{"rmt.start_line","0"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t noted[]={{"rmt.start_line","2"},{"rmt.duration_ms","200"}};
        maktabasauti_option_t second={"rmt.subsong","1"};
        maktabasauti_option_t second_v1[]={{"rmt.start_line","2"},{"rmt.duration_ms","101"}};
        void *state=NULL; char text[32];
        int16_t *automatic, *other;
        CHECK(n && plain_n && n<=sizeof shortened);
        memcpy(shortened,data,n);
        shortened[10]=1;
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        frames=(size_t)info.total_frames;
        CHECK(info.channels==channels && frames==(size_t)(48000u*200u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"4"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"recovered"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.200"));
        automatic=malloc(frames*channels*sizeof *automatic);
        other=malloc(frames*channels*sizeof *other);
        CHECK(automatic && other);
        read_frames(state,automatic,frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=first; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(!memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=noted; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==frames);
        read_frames(state,other,frames,channels);
        CHECK(memcmp(automatic,other,frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=data; h.size=n; h.options=&second; h.count=1;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        second_frames=(size_t)info.total_frames;
        CHECK(second_frames==(size_t)(48000u*101u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
        read_frames(state,automatic,second_frames,channels);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=plain; h.size=plain_n; h.options=second_v1; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==second_frames);
        read_frames(state,other,second_frames,channels);
        CHECK(!memcmp(automatic,other,second_frames*channels*sizeof *automatic));
        maktabasauti_rmt_desc.close(state); state=NULL;
        free(automatic); free(other);
        h.data=shortened; h.size=n; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(data+i,"SONGS 3",7u)) { songs=i; break; }
        CHECK(songs);
        data[songs+6u]='4';
        h.data=data; h.size=n;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
        CHECK(h.allocs==h.frees);
    }
}

/* Reported length is a tag. Open without a stored TIME still stops on the
 * cycle, and a stored TIME string stays the metadata text. */
static void v2_song_time_tags(void)
{
    for (unsigned width=4u; width<=8u; width+=4u) {
        uint8_t data[512], meta[512];
        size_t n=rmt_v2_song_fixture(data,width,0,0);
        size_t meta_n=rmt_v2_song_fixture(meta,width,1,0);
        unsigned channels=width==8u ? 2u : 1u;
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
        maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,2,4"},{"rmt.subsong","0"}};
        void *state=NULL; char text[32]; size_t needed;
        const char *songs[]={"0","1","2"};
        const char *lines[]={"0","2","4"};
        CHECK(n && meta_n);
        h.data=data; h.size=n;
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.channels==channels);
        CHECK(info.total_frames!=(uint64_t)(48000u*40u/1000u) &&
              info.total_frames!=MAKTABASAUTI_UNKNOWN_LENGTH &&
              info.total_frames>(uint64_t)(48000u*40u/1000u));
        for (unsigned i=0;i<3u;++i) {
            char key[40];
            snprintf(key,sizeof key,"rmt.subsong.%s.start_line",songs[i]);
            CHECK(maktabasauti_rmt_desc.get_tag(state,key,text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,lines[i]));
            snprintf(key,sizeof key,"rmt.subsong.%s.time_ms",songs[i]);
            CHECK(maktabasauti_rmt_desc.get_tag(state,key,text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"40"));
            snprintf(key,sizeof key,"rmt.subsong.%s.time_loop",songs[i]);
            CHECK(maktabasauti_rmt_desc.get_tag(state,key,text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
        }
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.3.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.time",text,sizeof text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.options=mapped; h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames!=(uint64_t)(48000u*40u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"40"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.time_loop",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
        maktabasauti_rmt_desc.close(state); state=NULL;
        data[12]=2;
        h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames!=(uint64_t)(48000u*20u/1000u) &&
              info.total_frames!=MAKTABASAUTI_UNKNOWN_LENGTH);
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"20"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"20"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"20"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.time_loop",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
        maktabasauti_rmt_desc.close(state); state=NULL;
        h.data=meta; h.size=meta_n;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==(uint64_t)(48000u*223u/1000u));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.0.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.037"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.1.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.101"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.song.2.time",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0:00.223"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"40"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"40"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.time_ms",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"40"));
        CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.time_loop",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
        maktabasauti_rmt_desc.close(state); state=NULL;
        CHECK(h.allocs==h.frees);
    }
}

static void v2_fastplay(bool stereo, bool ntsc)
{
    static const uint8_t meta[]="RMX1\x9b" "FASTPLAY 100\x9b" "\0\x60";
    uint8_t data[256]; size_t pos=fixture(data,stereo), len=sizeof(meta)-1u;
    uint16_t end=(uint16_t)(0x2000u+len-1u);
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t option={"rmt.clock","ntsc"};
    void *state=NULL; int16_t before[256],after[256]; size_t got; uint64_t actual;
    data[13]=2; data[12]=4;
    data[pos]=0; data[pos+1]=0x20; data[pos+2]=(uint8_t)end; data[pos+3]=(uint8_t)(end>>8); pos+=4;
    memcpy(data+pos,meta,len); pos+=len;
    data[pos]=0xe0; data[pos+1]=0x02; data[pos+2]=0xe1; data[pos+3]=0x02;
    data[pos+4]=(uint8_t)end; data[pos+5]=(uint8_t)(end>>8); pos+=6;
    h.data=data; h.size=pos;
    if (ntsc) { h.options=&option; h.count=1; }
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==(uint64_t)16u*100u*114u*48000u*(ntsc ? 2u : 1u)/(ntsc ? 3579545u : 1773447u));
    { char value[8]; size_t needed;
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.declared_song_count",value,sizeof(value),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.default_song",value,sizeof(value),&needed)==MAKTABASAUTI_OK && !strcmp(value,"0")); }
    CHECK(maktabasauti_rmt_desc.read(state,before,128,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_rmt_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(before,after,128u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    { maktabasauti_option_t opts[]={{"rmt.fastplay","100"},{"rmt.clock","ntsc"}};
      uint8_t version=data[13]; size_t saved_size=h.size;
      data[13]=1; h.size=6u+(stereo ? 0x37u : 0x33u); h.options=opts; h.count=ntsc ? 2u : 1u;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
      CHECK(info.total_frames==(uint64_t)16u*100u*114u*48000u*(ntsc ? 2u : 1u)/(ntsc ? 3579545u : 1773447u));
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(before,after,128u*info.channels*sizeof(int16_t)));
      CHECK(maktabasauti_rmt_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && !memcmp(before,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL; data[13]=version; h.size=saved_size;
      opts[0].value="112";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
            info.total_frames==(uint64_t)16u*112u*114u*48000u*(ntsc ? 2u : 1u)/(ntsc ? 3579545u : 1773447u));
      maktabasauti_rmt_desc.close(state); state=NULL;
      opts[0].value="0"; CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT);
      opts[0].value="32768"; CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT); }
    { maktabasauti_option_t opts[]={{"rmt.fastplay","100"},{"rmt.loop_basis","control"},{"rmt.clock","ntsc"}};
      h.options=opts; h.count=ntsc ? 3u : 2u;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
            info.total_frames==(uint64_t)17u*100u*114u*48000u*(ntsc ? 2u : 1u)/(ntsc ? 3579545u : 1773447u));
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && !memcmp(before,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); state=NULL; }
    { maktabasauti_option_t opts[]={{"rmt.loop_basis","control"},{"rmt.clock","ntsc"}};
      h.options=opts; h.count=ntsc ? 2u : 1u;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
            info.total_frames==(uint64_t)17u*100u*114u*48000u*(ntsc ? 2u : 1u)/(ntsc ? 3579545u : 1773447u));
      CHECK(maktabasauti_rmt_desc.read(state,after,128,&got)==MAKTABASAUTI_OK && got==128 &&
            !memcmp(before,after,128u*info.channels*sizeof(int16_t)));
      maktabasauti_rmt_desc.close(state); }
    CHECK(h.allocs==h.frees);
}

static void v2_ntsc(bool stereo)
{
    static const uint8_t mono_meta[]="RMX1\x9b" "NTSC\x9b" "\0\x60";
    static const uint8_t stereo_meta[]="RMX1\x9b" "NTSC\x9b" "STEREO\x9b" "\0\x60";
    const uint8_t *meta=stereo ? stereo_meta : mono_meta;
    size_t meta_size=stereo ? sizeof(stereo_meta)-1u : sizeof(mono_meta)-1u;
    uint8_t v1[256],v2[256]; size_t n=fixture(v1,stereo),pos=n,got;
    uint16_t end=(uint16_t)(0x2000u+meta_size-1u);
    int16_t reference[8192],actual[8192],pal[8192];
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t clock={"rmt.clock","ntsc"}; void *state=NULL;
    memcpy(v2,v1,n); v2[13]=2;
    v2[pos]=0; v2[pos+1]=0x20; v2[pos+2]=(uint8_t)end; v2[pos+3]=(uint8_t)(end>>8); pos+=4;
    memcpy(v2+pos,meta,meta_size); pos+=meta_size;
    v2[pos]=0xe0; v2[pos+1]=0x02; v2[pos+2]=0xe1; v2[pos+3]=0x02;
    v2[pos+4]=(uint8_t)end; v2[pos+5]=(uint8_t)(end>>8); pos+=6;
    h.data=v1; h.size=n; h.options=&clock; h.count=1;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,reference,3000,&got)==MAKTABASAUTI_OK && got==3000);
    maktabasauti_rmt_desc.close(state); state=NULL;
    h.data=v2; h.size=pos; h.options=NULL; h.count=0;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,actual,3000,&got)==MAKTABASAUTI_OK && got==3000 &&
          !memcmp(actual,reference,3000u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    clock.value="pal"; h.options=&clock; h.count=1;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,pal,3000,&got)==MAKTABASAUTI_OK && got==3000 &&
          memcmp(pal,reference,3000u*info.channels*sizeof(int16_t))!=0);
    maktabasauti_rmt_desc.close(state); state=NULL;
    if (stereo) {
        v2[9]='4'; h.options=NULL; h.count=0;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==
              MAKTABASAUTI_E_CORRUPT_DATA && !state);
    }
    CHECK(h.allocs==h.frees);
}

static void late_error(void)
{
    uint8_t original[128], data[128]={0}, *m=data+6;
    Host h={0};
    maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info;
    void *state=NULL;
    size_t got;
    int16_t output[5000];
    fixture(original,false);
    memcpy(m,original+6,16);
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=0x4d;
    m[4]=2; m[8]=0x10; m[10]=0x14; m[12]=0x16; m[14]=0x46;
    const uint8_t pointers[]={0x18,0x40,0x2b,0x40,0x3e,0x42,0x40,0x40};
    memcpy(m+0x10,pointers,sizeof(pointers));
    memcpy(m+0x18,original+6+0x14,19); memcpy(m+0x2b,m+0x18,19);
    m[0x33]=1; m[0x34]=4; /* unsupported vibrato on second instrument */
    const uint8_t track[]={0xd8,3,0xe3,7};
    memcpy(m+0x3e,track,4); memcpy(m+0x42,track,4);
    m[0x46]=0; m[0x47]=m[0x48]=m[0x49]=0xff;
    m[0x4a]=0xfe; m[0x4c]=0x46; m[0x4d]=0x40;
    h.data=data; h.size=6+0x4e;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host; host.map=map_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    /* A failed speculative seek must not poison the valid prefix. */
    uint64_t actual=123u;
    CHECK(maktabasauti_rmt_desc.seek(state,5000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && actual==123u);
    CHECK(maktabasauti_rmt_desc.read(state,output,1,&got)==MAKTABASAUTI_OK && got==1);
    int16_t first=output[0];
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,output,1,&got)==MAKTABASAUTI_OK && got==1 && output[0]==first);
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,output,5000,&got)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got>0 && got<5000);
    CHECK(maktabasauti_rmt_desc.read(state,output,1,&got)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got==0);
    CHECK(maktabasauti_rmt_desc.last_error(state)!=NULL);
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,output,1,&got)==MAKTABASAUTI_OK && got==1);
    maktabasauti_rmt_desc.close(state);
    CHECK(h.allocs==h.frees);
}

static void reported_limit_test(bool stereo)
{
    uint8_t data[128]; Host h={0}; maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info; void *state=NULL;
    maktabasauti_option_t opts[]={{"rmt.reported_limit","on"},{"rmt.loops","1"}};
    const uint64_t full=256ull*312*114*48000/1773447;
    h.data=data; h.size=fixture(data,stereo); h.options=opts; h.count=1;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    uint8_t *m=data+6;
    m[4]=64;
    /* This envelope sustains forever despite a short reported time. */
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==full);
    maktabasauti_rmt_desc.close(state);
    m[0x17]=16;
    if (stereo) {
        m[0x24]=0xf0; /* only the right chip is still audible */
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==full);
        maktabasauti_rmt_desc.close(state);
    }
    m[0x24]=0;
    for (unsigned i=0;i<2;++i) {
        opts[1]=(maktabasauti_option_t){"rmt.write_timing",i?"staggered":"simultaneous"};
        h.count=2;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==960);
        int16_t pcm[2000],tail[20]; size_t got=0; uint64_t actual=0;
        CHECK(maktabasauti_rmt_desc.read(state,pcm,1000,&got)==MAKTABASAUTI_OK && got==960);
        CHECK(maktabasauti_rmt_desc.read(state,tail,1,&got)==MAKTABASAUTI_EOF && !got);
        CHECK(maktabasauti_rmt_desc.seek(state,950,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==950);
        CHECK(maktabasauti_rmt_desc.read(state,tail,10,&got)==MAKTABASAUTI_OK && got==10);
        CHECK(!memcmp(tail,pcm+950*info.channels,10*info.channels*sizeof(*pcm)));
        maktabasauti_rmt_desc.close(state);
    }
    const maktabasauti_option_t overrides[]={{"rmt.loops","1"},{"rmt.fastplay","312"},
        {"rmt.duration_ms","123"},{"rmt.clock","ntsc"},{"loop","on"},{"rmt.subsong.lines","0"}};
    const uint64_t lengths[]={full,full,123*48,256ull*262*114*48000*2/3579545,MAKTABASAUTI_UNKNOWN_LENGTH,full};
    for (unsigned i=0;i<sizeof(overrides)/sizeof(*overrides);++i) {
        opts[1]=overrides[i];
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==lengths[i]);
        maktabasauti_rmt_desc.close(state);
    }
    h.count=1; opts[0].value="off";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==full);
    maktabasauti_rmt_desc.close(state);
    opts[0].value="invalid"; state=NULL;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees);
}

static void control_loop_option_test(void)
{
    uint8_t data[128]; Host h={0}; maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info; void *state=NULL; size_t got;
    maktabasauti_option_t opts[]={{"rmt.loop_basis","sequence"},{"rmt.loops","1"}};
    int16_t sequence[5000], control[5000];
    h.data=data; h.size=fixture(data,false); h.options=opts; h.count=2;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    uint64_t sequence_length=(uint64_t)4u*312u*114u*48000u/1773447u;
    CHECK(info.total_frames==sequence_length && sequence_length<5000);
    CHECK(maktabasauti_rmt_desc.read(state,sequence,(size_t)sequence_length,&got)==MAKTABASAUTI_OK && got==sequence_length);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opts[0].value="control";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==(uint64_t)5u*312u*114u*48000u/1773447u && info.total_frames<5000);
    CHECK(maktabasauti_rmt_desc.read(state,control,(size_t)sequence_length,&got)==MAKTABASAUTI_OK && got==sequence_length &&
          !memcmp(sequence,control,(size_t)sequence_length*sizeof(sequence[0])));
    maktabasauti_rmt_desc.close(state); state=NULL;
    opts[0].value="invalid";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees);
}

static void options_test(void)
{
    uint8_t data[128];
    Host h={0};
    maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info;
    void *state=NULL;
    maktabasauti_option_t opts[]={{"rmt.clock","NTSC"},{"rmt.sample_rate","44100"},
                                  {"rmt.loops","2"},{"rmt.start_line","1"}};
    h.data=data; h.size=fixture(data,false); h.options=opts; h.count=4;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.sample_rate==44100 && info.total_frames==(uint64_t)8u*262u*114u*44100u*2u/3579545u);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opts[2].value="infinite";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
          info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opts[2].value="0";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==0);
    int16_t sample;
    size_t got;
    CHECK(maktabasauti_rmt_desc.read(state,&sample,1,&got)==MAKTABASAUTI_EOF && got==0);
    maktabasauti_rmt_desc.close(state); state=NULL;
    const char *invalid[]={"", "-1", "1x", "1000001", "4294967296"};
    for (size_t i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
        opts[2].value=invalid[i];
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    }
    opts[2].value="1"; opts[0].value="secam";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    opts[0].value="pal"; opts[1].value="7999";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    opts[1].value="192001";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    opts[1].value="44100"; opts[3].value="255";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state);
    CHECK(h.allocs==h.frees);
}

static void empty_placeholder_test(bool stereo)
{
    uint8_t data[128], *m=data+6;
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t opt={"rmt.start_line","2"};
    void *state=NULL; size_t got,needed; char text[16];
    int16_t automatic[512], explicit_pcm[512], silence[512];
    unsigned channels=stereo ? 8u : 4u, sequence=0x2b;
    fixture(data,stereo);
    memset(m+sequence,0xff,channels*3u+4u);
    m[sequence+channels]=0xfe; m[sequence+channels+1u]=0;
    m[sequence+channels+2u]=(uint8_t)sequence; m[sequence+channels+3u]=0x40;
    m[sequence+2u*channels]=0;
    m[sequence+3u*channels]=0xfe; m[sequence+3u*channels+1u]=2;
    m[sequence+3u*channels+2u]=(uint8_t)(sequence+2u*channels); m[sequence+3u*channels+3u]=0x40;
    size_t module_size=sequence+3u*channels+4u;
    data[4]=(uint8_t)(module_size-1u); h.data=data; h.size=6u+module_size;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
    CHECK(maktabasauti_rmt_desc.read(state,automatic,256,&got)==MAKTABASAUTI_OK && got==256);
    maktabasauti_rmt_desc.close(state); state=NULL;
    h.options=&opt; h.count=1;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,explicit_pcm,256,&got)==MAKTABASAUTI_OK && got==256 &&
          !memcmp(automatic,explicit_pcm,256u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    opt.key="rmt.subsong"; opt.value="0";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,explicit_pcm,256,&got)==MAKTABASAUTI_OK && got==256 &&
          !memcmp(automatic,explicit_pcm,256u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    opt.key="rmt.start_line";
    opt.value="0";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,silence,256,&got)==MAKTABASAUTI_OK && got==256 &&
          memcmp(automatic,silence,256u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    /* A jump to the next pattern is an intro, not an empty self-loop. */
    m[sequence+channels+2u]=(uint8_t)(sequence+2u*channels);
    h.options=NULL; h.count=0;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,silence,256,&got)==MAKTABASAUTI_OK && got==256 &&
          memcmp(automatic,silence,256u*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); CHECK(h.allocs==h.frees);
}

static void subsong_test(void)
{
    uint8_t data[128], *m=data+6; Host h={0};
    maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t opt={"rmt.start_line","2"};
    void *state=NULL; char text[16]; size_t needed,got;
    int16_t selected[512],by_line[512];
    fixture(data,false);
    data[4]=0x3a;
    { static const uint8_t sequence[]={0,255,255,255, 0xfe,0,0x2b,0x40,
                                        255,255,255,255, 0xfe,2,0x33,0x40};
      memcpy(m+0x2b,sequence,sizeof(sequence)); }
    h.data=data; h.size=6u+0x3bu; h.options=&opt; h.count=1;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"1"));
    strcpy(text,"guard");
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,1,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==2 && !strcmp(text,"guard"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.0.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"0"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(maktabasauti_rmt_desc.read(state,selected,512,&got)==MAKTABASAUTI_OK && got==512);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opt.key="rmt.subsong"; opt.value="0";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,by_line,512,&got)==MAKTABASAUTI_OK && got==512 &&
          memcmp(selected,by_line,sizeof(selected))!=0);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opt.key="rmt.start_line"; opt.value="2";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,by_line,512,&got)==MAKTABASAUTI_OK && got==512 &&
          !memcmp(selected,by_line,sizeof(selected)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    opt.key="rmt.subsong"; opt.value="2";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state);
    opt.value="-1";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    for (unsigned kind=0;kind<2u;++kind) {
        static const char *outside[]={"256","4294967295","4294967296","999999999999999999999999999999"};
        static const char *malformed[]={"-1","1x","999999999999999999999999999999x"};
        opt.key=kind ? "rmt.subsong" : "rmt.start_line";
        for (size_t i=0;i<sizeof(outside)/sizeof(outside[0]);++i) {
            opt.value=outside[i];
            CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state);
        }
        for (size_t i=0;i<sizeof(malformed)/sizeof(malformed[0]);++i) {
            opt.value=malformed[i];
            CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
        }
    }
    { maktabasauti_option_t both[]={{"rmt.subsong","0"},{"rmt.start_line","0"}};
      h.options=both; h.count=2;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state); }
    CHECK(h.allocs==h.frees);
}

static void subsong_prefix_test(void)
{
    uint8_t data[128], *m=data+6;
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t opt={"rmt.subsong","1"};
    void *state=NULL; char text[16]; size_t needed,got; int16_t pcm[32],later[32];
    fixture(data,false); data[4]=0x46;
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x2b,0x40,
                                      0,255,255,255,0xfe,2,0x33,0x40,
                                      1,255,255,255,
                                      0,255,255,255,0xfe,5,0x3f,0x40};
      memcpy(m+0x2b,sequence,sizeof(sequence)); }
    h.data=data; h.size=6u+0x47u; h.options=&opt; h.count=1;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=legacy_option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_E_CORRUPT_DATA);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.known_count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"partial"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_E_CORRUPT_DATA);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,32,&got)==MAKTABASAUTI_OK && got==32);
    maktabasauti_rmt_desc.close(state); state=NULL;
    { maktabasauti_option_t mapped[]={{"rmt.subsong.lines","0,2,5"},{"rmt.subsong","2"}};
      h.options=mapped; h.count=2;
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.known_count",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"3"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"complete"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"5"));
      CHECK(maktabasauti_rmt_desc.read(state,later,32,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(pcm,later,sizeof(pcm)));
      maktabasauti_rmt_desc.close(state); state=NULL;
      const char *invalid[]={"",",0","0,","0,,2","256","0, 2","1x"};
      for (size_t i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
          mapped[0].value=invalid[i];
          CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
      }
      mapped[0].value="0,255";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state);
      mapped[0].value="AuTo";mapped[1].value="2";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,"recovered"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,"3"));
      CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,"5"));
      CHECK(maktabasauti_rmt_desc.read(state,later,32,&got)==MAKTABASAUTI_OK&&got==32&&!memcmp(pcm,later,sizeof pcm));
      CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
      CHECK(maktabasauti_rmt_desc.read(state,later,32,&got)==MAKTABASAUTI_OK&&got==32&&!memcmp(pcm,later,sizeof pcm));
      uint64_t seek_at=999;
      CHECK(maktabasauti_rmt_desc.seek(state,1,MAKTABASAUTI_SEEK_EXACT,&seek_at)==MAKTABASAUTI_OK&&seek_at==1);
      CHECK(maktabasauti_rmt_desc.read(state,later,31,&got)==MAKTABASAUTI_OK&&got==31&&!memcmp(pcm+1,later,31*sizeof pcm[0]));
      maktabasauti_rmt_desc.close(state);state=NULL;
      mapped[1].value="3";
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE&&!state);
      mapped[1]=(maktabasauti_option_t){"rmt.start_line","5"};
      CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state);
      h.options=&opt; h.count=1; }
    opt.value="2";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state);
    /* A caller who knows a later entry can bypass the malformed candidate. */
    opt.key="rmt.start_line"; opt.value="5";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,later,32,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(pcm,later,sizeof(pcm)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    /* A selected entry may play a valid prefix before its own bad line. */
    m[0x37]=1; opt.key="rmt.subsong"; opt.value="1";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.1.start_line",text,sizeof(text),&needed)==MAKTABASAUTI_OK && !strcmp(text,"2"));
    {
        int16_t prefix[5000];
        CHECK(maktabasauti_rmt_desc.read(state,prefix,5000,&got)==MAKTABASAUTI_E_CORRUPT_DATA && got>32 && got<5000);
        CHECK(!memcmp(prefix,pcm,sizeof(pcm)));
    }
    maktabasauti_rmt_desc.close(state); state=NULL;
    opt.value="2";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state);
    CHECK(h.allocs==h.frees);
}

static void default_recovery_test(void)
{
    uint8_t data[128],saved[128],*m=data+6;
    fixture(data,false);data[4]=0x46;
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x2b,0x40,
                                      0,255,255,255,0xfe,2,0x33,0x40,
                                      1,255,255,255,
                                      0,255,255,255,0xfe,5,0x3f,0x40};
      memcpy(m+0x2b,sequence,sizeof sequence); }
    memcpy(saved,data,sizeof data);
    Host h={0};h.data=data;h.size=6+0x47;
    maktabasauti_host_t host={0};host.struct_size=sizeof host;host.user=&h;
    host.alloc=alloc_host;host.free=free_host;host.map=map_host;
    maktabasauti_stream_info_t info;void *state=NULL;size_t needed,got;char tag[32];
    int16_t actual[128],expected[128];
    /* No option callback at all must select the checked default map. */
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"recovered"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"3"));
    /* The owned map must survive destruction of the original source. */
    memset(data,0,sizeof data);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.2.start_line",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"5"));
    CHECK(maktabasauti_rmt_desc.read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128);
    maktabasauti_rmt_desc.close(state);state=NULL;memcpy(data,saved,sizeof data);
    maktabasauti_option_t opt={"rmt.start_line","0"};h.options=&opt;h.count=1;host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,expected,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual,expected,sizeof actual));
    maktabasauti_rmt_desc.close(state);state=NULL;
    opt=(maktabasauti_option_t){"rmt.subsong","2"};
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"5"));
    CHECK(maktabasauti_rmt_desc.read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128);
    maktabasauti_rmt_desc.close(state);state=NULL;
    opt=(maktabasauti_option_t){"rmt.start_line","5"};
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,expected,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual,expected,sizeof actual));
    maktabasauti_rmt_desc.close(state);state=NULL;
    opt=(maktabasauti_option_t){"rmt.subsong","2"};host.option=legacy_option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state);
    /* Failure in the first path falls back to the existing playable prefix.
     * Recovery must neither reject open nor suppress the later read error. */
    memcpy(data,saved,sizeof data);m[0x2f]=1;m[0x30]=m[0x31]=m[0x32]=255;
    h.count=0;host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.discovery",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"partial"));
    int16_t prefix[5000];CHECK(maktabasauti_rmt_desc.read(state,prefix,5000,&got)==MAKTABASAUTI_E_CORRUPT_DATA&&got>0&&got<5000);
    maktabasauti_rmt_desc.close(state);state=NULL;
    opt=(maktabasauti_option_t){"rmt.subsong.lines","auto"};h.count=1;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state);
    CHECK(h.allocs==h.frees);
    puts("PASS: default RMT checked discovery, no-options host, owned maps, indexed/manual/legacy selection, first-path prefix fallback and late error");
}
static void tuning_options_test(void)
{
    uint8_t data[128];
    char pure[123], bass16[245];
    int16_t baseline[1024], tuned[1024], repeated[1024], internal[1024][2];
    size_t got;
    uint64_t actual;
    Host h={0};
    maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info;
    maktabasauti_option_t option={"rmt.tuning.pure",pure};
    void *state=NULL;
    Atari8RmtStream *stream=NULL;
    Atari8RmtTuning tuning={0};
    h.data=data; h.size=fixture(data,false);
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=0x0a;
    data[6+0x23]=data[6+0x26]=0;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,baseline,1024,&got)==MAKTABASAUTI_OK && got==1024);
    maktabasauti_rmt_desc.close(state); state=NULL;
    memset(pure,'0',122); pure[122]=0; pure[2*24+1]='4';
    h.options=&option; h.count=1;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    pure[2*24+1]='9'; /* option data has been copied */
    CHECK(maktabasauti_rmt_desc.read(state,tuned,1024,&got)==MAKTABASAUTI_OK && got==1024 &&
          memcmp(tuned,baseline,sizeof(tuned))!=0);
    CHECK(maktabasauti_rmt_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,repeated,1024,&got)==MAKTABASAUTI_OK &&
          memcmp(tuned,repeated,sizeof(tuned))==0);
    maktabasauti_rmt_desc.close(state); state=NULL;
    pure[0]='z';
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    pure[0]='0'; pure[121]=0;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    memset(pure,'0',122); pure[122]=0; pure[2*24+1]='4';
    for (unsigned kind=0;kind<2;++kind) {
        option.key=kind ? "rmt.tuning.bass_e" : "rmt.tuning.bass_c";
        data[6+0x22]=data[6+0x25]=(uint8_t)(kind ? 14 : 12);
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_rmt_desc.read(state,tuned,1024,&got)==MAKTABASAUTI_OK);
        CHECK(atari8_rmt_stream_open(&stream,data,h.size,0,48000,false)==ATARI8_RMT_OK);
        memset(&tuning,0,sizeof(tuning));
        tuning.present=kind ? ATARI8_RMT_TUNING_BASS_E : ATARI8_RMT_TUNING_BASS_C;
        if (kind) tuning.bass_e[24]=4; else tuning.bass_c[24]=4;
        CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_stream_read(stream,internal,1024,&got)==ATARI8_RMT_OK);
        for (unsigned i=0;i<1024;++i) CHECK(tuned[i]==internal[i][0]);
        atari8_rmt_stream_close(stream); stream=NULL;
        maktabasauti_rmt_desc.close(state); state=NULL;
    }
    option.key="rmt.tuning.bass16"; option.value=bass16;
    memset(bass16,'0',244); bass16[244]=0;
    memcpy(bass16+4*24,"3412",4); /* AUDF16=0x1234, little endian */
    data[6+0x2b]=0xff; data[6+0x2c]=0;
    data[6+0x22]=data[6+0x25]=0x06;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,tuned,1024,&got)==MAKTABASAUTI_OK && got==1024);
    CHECK(atari8_rmt_stream_open(&stream,data,h.size,0,48000,false)==ATARI8_RMT_OK);
    memset(&tuning,0,sizeof(tuning));
    tuning.present=ATARI8_RMT_TUNING_BASS16; tuning.bass16[24]=0x1234;
    CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,internal,1024,&got)==ATARI8_RMT_OK && got==1024);
    for (unsigned i=0;i<1024;++i) CHECK(tuned[i]==internal[i][0]);
    atari8_rmt_stream_close(stream); maktabasauti_rmt_desc.close(state);
    state=NULL; stream=NULL;
    option.key="rmt.tuning.dist16_6";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,tuned,1024,&got)==MAKTABASAUTI_OK && got==1024);
    CHECK(atari8_rmt_stream_open(&stream,data,h.size,0,48000,false)==ATARI8_RMT_OK);
    memset(&tuning,0,sizeof(tuning));
    tuning.present=ATARI8_RMT_TUNING_PER_DISTORTION16; tuning.per_distortion16_mask=1u<<3;
    tuning.per_distortion16[3][24]=0x1234;
    CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,internal,1024,&got)==ATARI8_RMT_OK && got==1024);
    for (unsigned i=0;i<1024;++i) CHECK(tuned[i]==internal[i][0]);
    atari8_rmt_stream_close(stream); maktabasauti_rmt_desc.close(state); state=NULL; stream=NULL;
    option.value="1234";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    option.key="rmt.tuning.dist2"; option.value=pure;
    data[6+0x2b]=0; data[6+0x2c]=0xff;
    data[6+0x22]=data[6+0x25]=2;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,tuned,1024,&got)==MAKTABASAUTI_OK && got==1024);
    CHECK(atari8_rmt_stream_open(&stream,data,h.size,0,48000,false)==ATARI8_RMT_OK);
    memset(&tuning,0,sizeof(tuning));
    tuning.present=ATARI8_RMT_TUNING_PER_DISTORTION; tuning.per_distortion_mask=1u<<1;
    tuning.per_distortion[1][24]=4;
    CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,internal,1024,&got)==ATARI8_RMT_OK && got==1024);
    for (unsigned i=0;i<1024;++i) CHECK(tuned[i]==internal[i][0]);
    atari8_rmt_stream_close(stream); maktabasauti_rmt_desc.close(state); state=NULL;
    option.key="rmt.tuning.silent8"; option.value="0001020304050607";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    maktabasauti_rmt_desc.close(state); state=NULL;
    option.key="rmt.tuning.silent16"; option.value="08000000000000c0020000000000000000";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    maktabasauti_rmt_desc.close(state); state=NULL;
    option.value="080000";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees);
}

static void text_encoding_test(void)
{
    uint8_t data[128];
    const uint8_t names[]={0xff,'A',0,0x80,0xe9,0};
    Host h={0};
    maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info;
    maktabasauti_option_t option={"rmt.text_encoding","latin1"};
    void *state=NULL;
    char text[16];
    size_t needed=0;
    h.data=data; h.size=fixture(data,false);
    data[h.size]=0x33; data[h.size+1]=0x40; data[h.size+2]=0x38; data[h.size+3]=0x40;
    memcpy(data+h.size+4,names,sizeof(names)); h.size+=4+sizeof(names);
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.metadata.0.key",text,sizeof(text),&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    maktabasauti_rmt_desc.close(state); state=NULL;
    h.options=&option; h.count=1;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    memset(text,'X',sizeof(text));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,3,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==4 && text[0]=='X');
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          needed==4 && !memcmp(text,"\xc3\xbf" "A",4));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"instrument.0",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          needed==5 && !memcmp(text,"\xc2\x80\xc3\xa9",5));
    maktabasauti_rmt_desc.close(state); state=NULL;
    option.value="utf8";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE);
    maktabasauti_rmt_desc.close(state); state=NULL;
    data[h.size-6]=0xe0; data[h.size-5]=0xfb;
    option.value="atascii";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    strcpy(text,"guard"); needed=0;
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,6,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL &&
          needed==7 && !strcmp(text,"guard"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          needed==7 && !memcmp(text,"\xe2\x99\xa6\xe2\x99\xa0",7));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"instrument.0",text,sizeof(text),&needed)==
          MAKTABASAUTI_OK && !strcmp(text,"\xe2\x99\xa5i"));
    maktabasauti_rmt_desc.close(state); state=NULL;
    data[h.size-6]=0x02; data[h.size-5]=0x0d;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    strcpy(text,"guard"); needed=0;
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,8,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL &&
          needed==9 && !strcmp(text,"guard"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"title",text,sizeof(text),&needed)==MAKTABASAUTI_OK &&
          needed==9 && !memcmp(text,"\xf0\x9f\xae\x87\xf0\x9f\xae\x82",9));
    maktabasauti_rmt_desc.close(state); state=NULL;
    option.value="unknown";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees);
}

static void dispatch_options_test(void)
{
    uint8_t data[128];
    char dispatch[]="0002043c080a0a2c"; /* distortion C uses pure/A */
    int16_t baseline[1024], remapped[1024];
    size_t got;
    Host h={0};
    maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info;
    maktabasauti_option_t option={"rmt.tuning.dispatch",dispatch};
    void *state=NULL;
    h.data=data; h.size=fixture(data,false);
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=0x0a;
    data[6+0x23]=data[6+0x26]=0;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,baseline,1024,&got)==MAKTABASAUTI_OK && got==1024);
    maktabasauti_rmt_desc.close(state); state=NULL;
    data[6+0x22]=data[6+0x25]=0x0c; h.options=&option; h.count=1;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,remapped,1024,&got)==MAKTABASAUTI_OK && got==1024 &&
          memcmp(baseline,remapped,sizeof(baseline))==0);
    maktabasauti_rmt_desc.close(state); state=NULL;
    memcpy(dispatch,"0002044a080a1c2c",16);
    data[6+0x22]=data[6+0x25]=0x06;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,remapped,1024,&got)==MAKTABASAUTI_OK && got==1024 &&
          memcmp(baseline,remapped,sizeof(baseline))==0);
    maktabasauti_rmt_desc.close(state); state=NULL;
    dispatch[0]='5'; /* unsupported frequency kind */
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    dispatch[0]='0'; dispatch[15]=0; /* wrong length */
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees);
}

static void fastclock_option_test(void)
{
    uint8_t data[128]; Host h={0}; maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info; maktabasauti_option_t option={"rmt.tuning.fastclock","20"};
    Atari8RmtTuning tuning={0}; Atari8RmtStream *stream=NULL;
    void *state=NULL; size_t got,internal_got; int16_t pcm[1024], reference[1024][2];
    h.data=data; h.size=fixture(data,false); h.options=&option; h.count=1;
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=0x0a;
    data[6+0x23]=data[6+0x26]=0;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,1024,&got)==MAKTABASAUTI_OK && got==1024);
    CHECK(atari8_rmt_stream_open(&stream,data,h.size,0,48000,false)==ATARI8_RMT_OK);
    tuning.present=ATARI8_RMT_FAST_DISTORTIONS; tuning.fast_distortion_mask=0x20;
    CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,reference,1024,&internal_got)==ATARI8_RMT_OK && internal_got==1024);
    for (unsigned i=0;i<1024;++i) CHECK(pcm[i]==reference[i][0]);
    atari8_rmt_stream_close(stream); maktabasauti_rmt_desc.close(state); state=NULL;
    option.value="200";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    option.value="zz";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees);
}

static void odd_tuning_option_test(void)
{
    uint8_t data[128]; Host h={0}; maktabasauti_host_t host={0};
    maktabasauti_stream_info_t info; char odd[123], overflow[391];
    maktabasauti_option_t options[]={{"rmt.tuning.odd6",odd},{"rmt.tuning.audctl0","000000d000000000"},
                                     {"rmt.tuning.audctl2","000000a800000000"},
                                     {"rmt.tuning.dispatch","00020402080a1c2c"},
                                     {"rmt.tuning.low_unmodulated","08"},
                                     {"rmt.tuning.filter_odd","08"},{"rmt.filter_voice","preserve"},
                                     {"rmt.tuning.low_invalid_direct","08000000ed00000000"},
                                     {"rmt.tuning.overflowa",overflow}};
    Atari8RmtTuning tuning={0}; Atari8RmtStream *stream=NULL;
    void *state=NULL; size_t got,internal_got; int16_t pcm[1024], reference[1024][2];
    h.data=data; h.size=fixture(data,false); h.options=options; h.count=9;
    data[6+0x2b]=255; data[6+0x2c]=0; data[6+0x27]=0xd8;
    data[6+0x22]=data[6+0x25]=6; data[6+0x23]=data[6+0x26]=0;
    memset(odd,'0',122); odd[122]=0; odd[48]='3'; odd[49]='f';
    memset(overflow,'0',390); overflow[390]=0; overflow[386]='1'; overflow[387]='9';
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,1024,&got)==MAKTABASAUTI_OK && got==1024);
    CHECK(atari8_rmt_stream_open(&stream,data,h.size,0,48000,false)==ATARI8_RMT_OK);
    tuning.present=ATARI8_RMT_TUNING_ODD_DISTORTION|ATARI8_RMT_TUNING_AUDCTL_DISTORTION|ATARI8_RMT_TUNING_DISPATCH|ATARI8_RMT_LOW_UNMODULATED|ATARI8_RMT_FILTER_ODD|ATARI8_RMT_PRESERVE_FILTER_VOICE|ATARI8_RMT_LOW_INVALID_DIRECT|ATARI8_RMT_TUNING_OVERFLOW;
    tuning.low_unmodulated_mask=tuning.filter_odd_mask=8;
    tuning.low_invalid_direct_mask=8; tuning.low_invalid_direct[3]=0xed;
    tuning.overflow_mask=1u<<5; tuning.overflow[5][193]=25;
    tuning.odd_distortion_mask=8; tuning.odd_distortion[3][24]=63;
    tuning.distortion_audctl[0][3]=0xd0; tuning.distortion_audctl[1][3]=0xa8;
    { static const uint8_t dispatch[]={0,2,4,2,8,10,28,44}; memcpy(tuning.dispatch,dispatch,sizeof(dispatch)); }
    CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,reference,1024,&internal_got)==ATARI8_RMT_OK && internal_got==1024);
    for (unsigned i=0;i<1024;++i) CHECK(pcm[i]==reference[i][0]);
    atari8_rmt_stream_close(stream); maktabasauti_rmt_desc.close(state); state=NULL;
    /* Exercise the measured invalid-note/direct-command convention through
     * the public adapter as well as the internal stream. */
    data[6+0x2b]=0; data[6+0x2c]=255; data[6+0x27]=0xfc;
    data[6+0x22]=6; data[6+0x23]=1; data[6+0x25]=0x16; data[6+0x26]=17;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,1024,&got)==MAKTABASAUTI_OK && got==1024);
    CHECK(atari8_rmt_stream_open(&stream,data,h.size,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,reference,1024,&internal_got)==ATARI8_RMT_OK && internal_got==1024);
    for (unsigned i=0;i<1024;++i) CHECK(pcm[i]==reference[i][0]);
    atari8_rmt_stream_close(stream); maktabasauti_rmt_desc.close(state); state=NULL;
    options[1].value="d0";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    options[1].value="000000d000000000"; options[4].value="100";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    options[4].value="08"; options[5].value="bad";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    options[5].value="08"; options[6].value="bad";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    options[6].value="preserve"; options[7].value="08";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    options[7].value="08000000ed00000000"; overflow[389]=0;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees);
}

static void seek_limit_test(bool stereo)
{
    uint8_t data[128]; size_t size=fixture(data,stereo);
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"rmt.seek_limit_seconds","1"},{"loop","on"}};
    void *state=NULL,*reference=NULL; int16_t actual_pcm[256],expected[256]; size_t got,ref_got;
    uint64_t actual=77; unsigned channels=stereo ? 2u : 1u;
    h.data=data; h.size=size; h.options=opts; h.count=3;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;

    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    opts[1].value="4294967295";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&reference)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.seek(state,8000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==8000);
    CHECK(maktabasauti_rmt_desc.seek(reference,8000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    actual=77;
    CHECK(maktabasauti_rmt_desc.seek(state,8001,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_rmt_desc.read(state,actual_pcm,128,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_rmt_desc.read(reference,expected,128,&ref_got)==MAKTABASAUTI_OK && ref_got==got && !memcmp(actual_pcm,expected,got*channels*sizeof(int16_t)));
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    maktabasauti_rmt_desc.close(state); maktabasauti_rmt_desc.close(reference); state=NULL;
    opts[1].value="0";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,actual_pcm,128,&got)==MAKTABASAUTI_OK && got==128);
    actual=77;
    CHECK(maktabasauti_rmt_desc.seek(state,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,expected,128,&ref_got)==MAKTABASAUTI_OK && ref_got==got && !memcmp(actual_pcm,expected,got*channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); state=NULL;
    const char *invalid[]={"","-1","+1","1x","4294967296","18446744073709551616"};
    for (size_t i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
        opts[1].value=invalid[i];
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    }
    CHECK(h.allocs==h.frees);
}

static void allocation_open_mode(bool stereo,bool ranged)
{
    uint8_t data[128]; size_t size=fixture(data,stereo); bool success=false;
    maktabasauti_option_t range={"rmt.module_range",stereo ? "4000-4036" : "4000-4032"};
    for (unsigned fail=1;fail<=(ranged ? 5u : 4u);++fail) {
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
        h.data=data; h.size=size; h.fail_on=fail;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host; host.map=map_host;
        if (ranged) { h.options=&range; h.count=1; host.option=option_host; }
        maktabasauti_result_t r=maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state);
        if (r==MAKTABASAUTI_OK) { CHECK(state); maktabasauti_rmt_desc.close(state); success=true; }
        else CHECK(r==MAKTABASAUTI_E_NO_MEMORY && !state);
        CHECK(h.allocs==h.frees);
    }
    CHECK(success);
}

static void allocation_open_test(bool stereo)
{
    allocation_open_mode(stereo,false);
    allocation_open_mode(stereo,true);
}

static void selected_song_tags(bool stereo)
{
    for (unsigned mode=0;mode<5;++mode) {
        uint8_t data[128]; Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
        h.data=data; h.size=fixture(data,stereo);
        maktabasauti_option_t opts[]={{"rmt.start_line",mode==4 ? "0" : "1"},{"rmt.subsong",mode==2 ? "3" : "1"}};
        if (mode==2) { opts[0].key="rmt.subsong"; opts[0].value="0"; }
        if (mode==3) { opts[0].key="rmt.subsong.lines"; opts[0].value="0,1"; }
        h.options=opts; h.count=mode==0 ? 0u : (mode==1 || mode==2 || mode==4) ? 1u : 2u;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        memset(data,0,h.size);
        const char *keys[]={"RMT.SUBSONG.SELECTED","rmt.subsong.start_line"};
        const char *values[]={mode==1 || mode==4 ? NULL : mode==3 ? "1" : "0",mode==0 || mode==2 || mode==4 ? "0" : "1"};
        for (unsigned pass=0;pass<2;++pass) {
            for (unsigned k=0;k<2;++k) {
                char text[24]="guard"; size_t needed=999;
                maktabasauti_result_t r=maktabasauti_rmt_desc.get_tag(state,keys[k],text,1,&needed);
                if (!values[k]) CHECK(r==MAKTABASAUTI_E_OUT_OF_RANGE && needed==999 && !strcmp(text,"guard"));
                else {
                    CHECK(r==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==2 && !strcmp(text,"guard"));
                    CHECK(maktabasauti_rmt_desc.get_tag(state,keys[k],text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,values[k]));
                }
            }
            int16_t pcm[2]; size_t got;
            CHECK(maktabasauti_rmt_desc.read(state,pcm,1,&got)==MAKTABASAUTI_OK && got==1);
            CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
        }
        maktabasauti_rmt_desc.close(state); CHECK(h.allocs==h.frees);
    }
}

static void extended_subsongs(bool stereo,bool all_entries)
{
    uint8_t base[128],data[8192]; (void)fixture(base,stereo);
    Host h={0}; h.data=data; h.size=rmt_extended_sequence_fixture(data,base,stereo ? 8u : 4u,all_entries);
    maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL,*manual=NULL;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"loop","on"},{"rmt.subsong",all_entries ? "255" : "1"}};
    h.options=opts; h.count=3; host.struct_size=sizeof host; host.user=&h;
    host.alloc=alloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    char tag[24]; size_t needed,got; uint64_t position;
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.count",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,all_entries ? "256" : "2"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.known_count",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,all_entries ? "256" : "2"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,"rmt.subsong.start_line",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,"255"));
    CHECK(maktabasauti_rmt_desc.get_tag(state,all_entries ? "rmt.subsong.255.start_line" : "rmt.subsong.1.start_line",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,"255"));
    opts[2].key="rmt.start_line"; opts[2].value="255";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&manual)==MAKTABASAUTI_OK);
    int16_t actual[3200],expected[3200];
    CHECK(maktabasauti_rmt_desc.read(state,actual,1600,&got)==MAKTABASAUTI_OK && got==1600);
    CHECK(maktabasauti_rmt_desc.read(manual,expected,1600,&got)==MAKTABASAUTI_OK && got==1600 && !memcmp(actual,expected,got*info.channels*sizeof(int16_t)));
    CHECK(maktabasauti_rmt_desc.seek(state,800,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==800);
    CHECK(maktabasauti_rmt_desc.read(state,actual,800,&got)==MAKTABASAUTI_OK && got==800 && !memcmp(actual,expected+800*info.channels,got*info.channels*sizeof(int16_t)));
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,actual,1600,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected,got*info.channels*sizeof(int16_t)));
    maktabasauti_rmt_desc.close(state); maktabasauti_rmt_desc.close(manual); CHECK(h.allocs==h.frees);
}

static void explicit_duration_test(bool stereo)
{
    uint8_t data[128]; Host h={0}; h.size=fixture(data,stereo); h.data=data;
    maktabasauti_option_t opts[]={{"rmt.duration_ms","101"},{"sample_rate","44100"},{"loop","off"}};
    h.options=opts; h.count=3;
    maktabasauti_host_t host={0}; host.struct_size=sizeof host; host.user=&h;
    host.alloc=alloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
    maktabasauti_stream_info_t info; void *state=NULL; size_t got; uint64_t actual;
    int16_t pcm[256];
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==4454 && info.channels==(stereo ? 2u : 1u));
    CHECK(maktabasauti_rmt_desc.seek(state,4444,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==4444);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==10);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,1,&got)==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_rmt_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
    maktabasauti_rmt_desc.close(state); state=NULL;
    opts[0].value="0";
    CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==0);
    CHECK(maktabasauti_rmt_desc.read(state,pcm,1,&got)==MAKTABASAUTI_EOF && got==0);
    maktabasauti_rmt_desc.close(state); state=NULL;
    const char *invalid[]={"", "-1", "4294967296", "1.5"};
    for (unsigned i=0;i<4;++i) {
        opts[0].value=invalid[i];
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    }
    opts[0].value="100";
    const char *keys[]={"loop","rmt.loops","rmt.loop_basis"};
    const char *values[]={"on","1","control"};
    for (unsigned i=0;i<3;++i) {
        opts[2].key=keys[i]; opts[2].value=values[i];
        CHECK(maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    }
    CHECK(h.allocs==h.frees);
}

int main(void)
{
    reported_limit_test(false); reported_limit_test(true);
    default_recovery_test();
    explicit_duration_test(false); explicit_duration_test(true);
    for (unsigned st=0;st<2;++st) for (unsigned all=0;all<2;++all) extended_subsongs(st!=0,all!=0);
    selected_song_tags(false); selected_song_tags(true);
    allocation_open_test(false); allocation_open_test(true);
    seek_limit_test(false); seek_limit_test(true);
    exercise(false,1); exercise(true,1); exercise(false,2); exercise(true,2);
    v2_metadata_only(false); v2_metadata_only(true);
    v2_fastplay(false,false); v2_fastplay(true,false);
    v2_fastplay(false,true); v2_fastplay(true,true);
    v2_ntsc(false); v2_ntsc(true);
    late_error(); options_test(); control_loop_option_test(); empty_placeholder_test(false); empty_placeholder_test(true);
    v2_song_map_time(); v2_structural_song_map(); v2_span_song_map(); v2_finite_song_end(); v2_goto_entry(); v2_shared_loop(); v2_silent_prefix(); v2_join_audible(); v2_channel_split(); v2_placeholder(); v2_long_pattern(); v2_song_time_tags(); subsong_test(); subsong_prefix_test(); tuning_options_test(); dispatch_options_test(); fastclock_option_test(); odd_tuning_option_test(); text_encoding_test();
    puts("PASS: experimental native MaktabaSauti RMT adapter");
    return 0;
}
