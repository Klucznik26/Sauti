#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include "rmt_v2_song_fixture.h"
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);exit(1);}}while(0)
typedef struct {unsigned calls,frees,fail;size_t requested[4];} Budget;
static void *allocate(void *user,size_t size)
{
    Budget *b=user;unsigned call=++b->calls;
    if(call<=4)b->requested[call-1]=size;
    if(call==b->fail||size>65536u)return NULL;
    return malloc(size);
}
static void release(void *user,void *pointer)
{Budget *b=user;CHECK(pointer);++b->frees;free(pointer);}

static size_t append_unknown(uint8_t *data,size_t prefix,size_t target,size_t *last)
{
    unsigned count=0;
    while(prefix<target){
        size_t remaining=target-prefix;CHECK(remaining>=8u);
        size_t payload=remaining-4u;if(payload>8192u)payload=8192u;
        size_t tail=remaining-payload-4u;if(tail&&tail<8u)payload-=8u;
        CHECK(payload>=4u&&payload<=8192u);*last=prefix;
        rmt_v2_word(data+prefix,0xe000);rmt_v2_word(data+prefix+2,0xe000u+(unsigned)payload-1u);
        memset(data+prefix+4,(int)(count&255u),payload);
        memcpy(data+prefix+4,"XYZ",3);data[prefix+7]=(uint8_t)('0'+count%10u);
        prefix+=4u+payload;++count;
    }
    CHECK(prefix==target);return count;
}

static size_t add_fastplay(uint8_t *data,size_t size)
{
    static const char record[]="FASTPLAY 112\x9b";
    unsigned first=data[4]|(unsigned)data[5]<<8,start=data[2]|(unsigned)data[3]<<8;
    size_t metadata=6u+first-start+1u;
    unsigned end=data[metadata+2]|(unsigned)data[metadata+3]<<8;
    size_t insertion=metadata+4u+end-0x2000u-1u,extra=sizeof record-1u;
    CHECK(size+extra<=512u&&data[insertion]==0&&data[insertion+1]==0x60);
    memmove(data+insertion+extra,data+insertion,size-insertion);
    memcpy(data+insertion,record,extra);
    rmt_v2_word(data+metadata+2,end+(unsigned)extra);
    rmt_v2_word(data+size+extra-2u,end+(unsigned)extra);
    return size+extra;
}

static void resources(unsigned stereo,unsigned ntsc,int large,int fastplay)
{
    uint8_t prefix[512];size_t size=rmt_v2_song_fixture(prefix,stereo?8u:4u,1,(int)ntsc),last;
    if(fastplay)size=add_fastplay(prefix,size);
    size_t input_size=large?8u*1024u*1024u:size+2u*(8192u+4u);
    uint8_t *data=malloc(input_size);CHECK(data);memcpy(data,prefix,size);
    size_t segments=append_unknown(data,size,input_size,&last);
    Atari8RmtV2Inspection inspection;Atari8RmtInfo info;
    CHECK(atari8_rmt_v2_inspect(data,input_size,&inspection)==ATARI8_RMT_OK&&
        inspection.additional_segments==segments&&!inspection.has_player&&!inspection.has_tuning);
    CHECK(atari8_rmt_parse(data,input_size,&info)==ATARI8_RMT_OK);
    Budget budget={0};Atari8RmtAllocator allocator={&budget,allocate,release};
    Atari8RmtStream *stream=NULL,*reference=NULL;
    CHECK(atari8_rmt_stream_open_alloc(&stream,data,input_size,4,8000,ntsc!=0,&allocator)==ATARI8_RMT_OK);
    CHECK(budget.calls==2&&budget.requested[1]==size&&budget.requested[0]<=65536u);
    CHECK(atari8_rmt_stream_open(&reference,prefix,size,4,8000,ntsc!=0)==ATARI8_RMT_OK);
    Atari8RmtCycle cycle;uint64_t length;
    CHECK(atari8_rmt_analyze_cycle(atari8_rmt_stream_info(stream),4,128,&cycle)==ATARI8_RMT_OK);
    uint64_t clocks=(cycle.intro_ticks+cycle.loop_ticks)*(fastplay?112u:ntsc?262u:312u)*114u;
    CHECK(atari8_rmt_stream_set_cycle_limit(stream,1,128)==ATARI8_RMT_OK&&
        atari8_rmt_stream_length(stream,&length)&&
        length==clocks*8000u*(ntsc?2u:1u)/(ntsc?3579545u:1773447u));
    CHECK(atari8_rmt_stream_set_duration(stream,223)==ATARI8_RMT_OK&&
        atari8_rmt_stream_set_duration(reference,223)==ATARI8_RMT_OK);
    int16_t actual[1784][2],expected[1784][2];size_t got;
    memset(data,0,input_size); /* No replay/reset/tag pointer may borrow the caller's bytes. */
    CHECK(atari8_rmt_stream_read(reference,expected,1784,&got)==ATARI8_RMT_OK&&got==1784);
    CHECK(atari8_rmt_stream_read(stream,actual,1784,&got)==ATARI8_RMT_OK&&got==1784&&!memcmp(actual,expected,sizeof actual));
    const Atari8RmtInfo *owned=atari8_rmt_stream_info(stream),*original=atari8_rmt_stream_info(reference);
    CHECK(owned&&original&&owned->metadata_song_count==3&&owned->metadata_default_song==2&&
        owned->metadata_ntsc==(ntsc!=0)&&owned->metadata_fastplay==(fastplay?112u:0u)&&
        owned->metadata_size==original->metadata_size&&
        !memcmp(owned->metadata,original->metadata,owned->metadata_size));
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,actual,1784,&got)==ATARI8_RMT_OK&&got==1784&&!memcmp(actual,expected,sizeof actual));
    CHECK(atari8_rmt_stream_seek(stream,10)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(stream,1785)==ATARI8_RMT_BAD_FORMAT&&atari8_rmt_stream_tell(stream)==10);
    CHECK(atari8_rmt_stream_read(stream,actual,73,&got)==ATARI8_RMT_OK&&got==73&&!memcmp(actual,expected+10,73u*sizeof actual[0]));
    CHECK(atari8_rmt_stream_seek(stream,1783)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,actual,2,&got)==ATARI8_RMT_EOF&&got==1&&!memcmp(actual,expected+1783,sizeof actual[0]));
    for(unsigned repeat=0;repeat<2;++repeat)
        CHECK(atari8_rmt_stream_read(stream,actual,1,&got)==ATARI8_RMT_EOF&&!got);
    CHECK(budget.calls==2);atari8_rmt_stream_close(stream);atari8_rmt_stream_close(reference);
    CHECK(budget.frees==2);
    printf("V2 RESOURCE %u %u %d %d input=%zu ignored=%zu retained=%zu control=%zu frames=1784\n",
        stereo,ntsc,large,fastplay,input_size,segments,size,budget.requested[0]);
    free(data);
}

static void validation(void)
{
    uint8_t prefix[512];size_t size=rmt_v2_song_fixture(prefix,4,1,0),last;
    const size_t total=8u*1024u*1024u;
    uint8_t *data=malloc(total+1u);CHECK(data);memcpy(data,prefix,size);
    append_unknown(data,size,total,&last);
    for(unsigned kind=0;kind<6;++kind){
        Budget budget={0};budget.fail=1;
        Atari8RmtAllocator allocator={&budget,allocate,release};Atari8RmtStream *stream=NULL;
        size_t supplied=total;
        if(kind<3)memcpy(data+last+4,kind==0?"PLR":kind==1?"TUN":"RMT",3);
        else if(kind==3)--supplied;
        else if(kind==4)data[last]=1; /* wrong extension address */
        else data[last+7]='X';
        CHECK(atari8_rmt_stream_open_alloc(&stream,data,supplied,0,8000,false,&allocator)==
            (kind<2?ATARI8_RMT_UNSUPPORTED:ATARI8_RMT_BAD_FORMAT)&&!stream&&!budget.calls&&!budget.frees);
        data[last]=0;memcpy(data+last+4,"XYZ1",4);
    }
    for(unsigned fail=1;fail<=2;++fail){
        Budget budget={0};budget.fail=fail;Atari8RmtAllocator allocator={&budget,allocate,release};
        Atari8RmtStream *stream=NULL;
        CHECK(atari8_rmt_stream_open_alloc(&stream,data,total,0,8000,false,&allocator)==ATARI8_RMT_RUNTIME&&
            !stream&&budget.calls==fail&&budget.frees==fail-1u);
    }
    Budget budget={0};Atari8RmtAllocator allocator={&budget,allocate,release};Atari8RmtStream *stream=NULL;
    CHECK(atari8_rmt_stream_open_alloc(&stream,data,total+1u,0,8000,false,&allocator)==ATARI8_RMT_BAD_FORMAT&&
        !stream&&!budget.calls);
    free(data);
}
int main(void)
{
    for(unsigned stereo=0;stereo<2;++stereo)for(unsigned ntsc=0;ntsc<2;++ntsc)
        for(int large=1;large>=0;--large)for(int fastplay=0;fastplay<2;++fastplay)
            resources(stereo,ntsc,large,fastplay);
    validation();
    puts("PASS: RMT v2 bounded retained data: 16 mono/stereo/PAL/NTSC inputs up to8MiB, FASTPLAY112/DEFSONG2, 64KiB allocation ceiling, owned metadata, complete PCM/reset/seek/EOF, full-tail validation before allocation and allocation-failure cleanup");
    return 0;
}
