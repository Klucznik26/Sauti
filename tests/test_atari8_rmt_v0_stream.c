/* v0 ownership, chunking, cached/fresh seek, reset and finite boundaries.
 * PCM is compared internally; independent register proof is in the caller. */
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static bool expect_silent;

static void exercise(const uint8_t *input,size_t size,uint32_t rate,bool ntsc)
{
    const size_t total=(size_t)rate*11u, window=127;
    int16_t (*reference)[2]=malloc(total*sizeof(*reference)), pcm[257][2];
    uint8_t *data=malloc(size);
    Atari8RmtStream *stream=NULL;
    size_t got;
    uint64_t length;
    CHECK(reference && data); memcpy(data,input,size);
    CHECK(atari8_rmt_stream_open(&stream,data,size,0,rate,ntsc)==ATARI8_RMT_OK);
    memset(data,0,size); free(data);
    CHECK(atari8_rmt_stream_read(stream,reference,total,&got)==ATARI8_RMT_OK && got==total);
    if(expect_silent)for(size_t i=0;i<total;++i)CHECK(reference[i][0]==0&&reference[i][1]==0);
    static const unsigned offsets[]={10,3,0,7,10};
    for (unsigned i=0;i<sizeof offsets/sizeof offsets[0];++i) {
        uint64_t target=(uint64_t)rate*offsets[i]+1u;
        CHECK(atari8_rmt_stream_seek(stream,target)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_stream_tell(stream)==target);
        CHECK(atari8_rmt_stream_read(stream,pcm,window,&got)==ATARI8_RMT_OK && got==window);
        CHECK(!memcmp(pcm,reference+target,window*sizeof(pcm[0])));
    }
    atari8_rmt_stream_set_seek_limit(stream,rate);
    uint64_t before=atari8_rmt_stream_tell(stream);
    CHECK(atari8_rmt_stream_seek(stream,(uint64_t)rate*2u)==ATARI8_RMT_LIMIT);
    CHECK(atari8_rmt_stream_tell(stream)==before);
    CHECK(atari8_rmt_stream_read(stream,pcm,window,&got)==ATARI8_RMT_OK && got==window &&
          !memcmp(pcm,reference+before,window*sizeof(pcm[0])));
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    for (size_t pos=0;pos<rate;) {
        size_t count=rate-pos<257u ? rate-pos : 257u;
        CHECK(atari8_rmt_stream_read(stream,pcm,count,&got)==ATARI8_RMT_OK && got==count &&
              !memcmp(pcm,reference+pos,count*sizeof(pcm[0])));
        pos+=count;
    }
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_duration(stream,101)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_length(stream,&length) && length==(uint64_t)rate*101u/1000u);
    CHECK(atari8_rmt_stream_seek(stream,length-37u)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,pcm,window,&got)==ATARI8_RMT_EOF && got==37u &&
          !memcmp(pcm,reference+length-37u,37u*sizeof(pcm[0])));
    CHECK(atari8_rmt_stream_read(stream,pcm,1,&got)==ATARI8_RMT_EOF && got==0);
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    atari8_rmt_stream_clear_limit(stream);
    CHECK(atari8_rmt_stream_set_control_cycle_limit(stream,1,10000)==ATARI8_RMT_OK);
    Atari8RmtControlCycle cycle;
    CHECK(atari8_rmt_stream_control_cycle(stream,&cycle) && cycle.loop_ticks>0);
    CHECK(atari8_rmt_stream_length(stream,&length) && length>0);
    CHECK(atari8_rmt_stream_set_control_cycle_limit(stream,1,1)==ATARI8_RMT_LIMIT);
    uint64_t unchanged=0;
    CHECK(atari8_rmt_stream_length(stream,&unchanged) && unchanged==length);
    atari8_rmt_stream_close(stream); free(reference);
}

int main(int argc,char **argv)
{
    CHECK(argc==2||(argc==3&&!strcmp(argv[2],"--silent")));
    expect_silent=argc==3;
    FILE *f=fopen(argv[1],"rb"); uint8_t data[256]; size_t size;
    CHECK(f); size=fread(data,1,sizeof data,f); CHECK(size>22 && size<sizeof data && !ferror(f)); CHECK(!fclose(f));
    CHECK(data[13]==0);
    for (unsigned ntsc=0;ntsc<2;++ntsc) {
        exercise(data,size,8000,ntsc!=0);
        exercise(data,size,48000,ntsc!=0);
    }
    puts("PASS: v0 stream PAL/NTSC 8/48k ownership, chunking, seek/reset, duration EOF, control cycle");
    return 0;
}
