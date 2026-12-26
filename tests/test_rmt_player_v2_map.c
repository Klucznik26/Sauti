#include "sauti_decoder_rmt.h"
#include "rmt_v2_song_fixture.h"
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <assert.h>

static void check(unsigned channels,int ntsc)
{
    uint8_t bytes[512],v1[512];
    size_t size=rmt_v2_song_fixture(bytes,channels,1,ntsc);
    size_t n=rmt_v2_song_fixture(v1,channels,0,0);
    const SautiDecoderOps *ops[]={&sauti_decoder_rmt_ops};
    SautiDecoder d,mapped,next;
    assert(sauti_legacy_decoder_open(&d,ops,1,bytes,size));
    uint16_t end=bytes[4]+256u*bytes[5];
    SautiRmtSong map[]={{0x4000,end,4,0},{0x4000,end,0,0},{0x4000,end,2,0}};
    unsigned selected;
    assert(!sauti_rmt_prepare_map(&d,map,2,0,&mapped));
    map[2].last--;
    assert(!sauti_rmt_prepare_map(&d,map,3,0,&mapped));
    map[2].last++;
    map[2].line=6;
    assert(!sauti_rmt_prepare_map(&d,map,3,0,&mapped));
    map[2].line=2;
    assert(sauti_rmt_subsongs(&d,&selected)==3 && selected==2);
    assert(sauti_rmt_prepare_map(&d,map,3,0,&mapped));
    const unsigned ms[]={37,101,223};
    for (unsigned i=0;i<3;i++) {
        assert(sauti_rmt_prepare(&mapped,i,&next));
        assert(sauti_rmt_subsongs(&next,&selected)==3 && selected==i);
        assert(next.info.total_frames==48u*ms[i]);
        Atari8RmtStream *stream=NULL;
        assert(atari8_rmt_stream_open(&stream,v1,n,map[i].line,48000,ntsc)==ATARI8_RMT_OK);
        assert(atari8_rmt_stream_set_duration(stream,ms[i])==ATARI8_RMT_OK);
        float pcm[514];
        int16_t raw[257][2];
        for (unsigned pass=0;pass<2;pass++) {
            size_t pos=pass?next.info.total_frames/3:0;
            if (pass) {
                assert(sauti_legacy_decoder_seek(&next,pos));
                assert(atari8_rmt_stream_seek(stream,pos)==ATARI8_RMT_OK);
            }
            while (pos<next.info.total_frames) {
                size_t got=0;
                size_t left=next.info.total_frames-pos;
                Atari8RmtResult r=atari8_rmt_stream_read(stream,raw,257,&got);
                assert(r==(left<257?ATARI8_RMT_EOF:ATARI8_RMT_OK));
                assert(got==(left<257?left:257));
                assert(sauti_legacy_decoder_read(&next,pcm,257)==got);
                for (size_t j=0;j<got;j++)
                    for (unsigned c=0;c<channels/4;c++)
                        assert(pcm[j*(channels/4)+c]==raw[j][c]/32768.0f);
                pos+=got;
            }
            assert(!sauti_legacy_decoder_read(&next,pcm,1));
        }
        atari8_rmt_stream_close(stream);
        sauti_legacy_decoder_close(&next);
    }
    sauti_legacy_decoder_close(&mapped);
    map[1].duration_ms=67;
    assert(sauti_rmt_prepare_map(&d,map,3,1,&mapped));
    assert(sauti_rmt_prepare_next_profile(&mapped,&next));
    assert(sauti_rmt_subsongs(&next,&selected)==3 && selected==1);
    assert(next.info.total_frames==67*48);
    sauti_legacy_decoder_close(&next);
    sauti_legacy_decoder_close(&mapped);
    sauti_legacy_decoder_close(&d);
    assert(!sauti_rmt_needs_map(bytes,size));
    size=rmt_v2_needs_map_fixture(bytes,channels,ntsc);
    assert(!sauti_legacy_decoder_open(&d,ops,1,bytes,size));
    assert(sauti_rmt_needs_map(bytes,size));
    assert(!sauti_rmt_needs_map(bytes,size-1));
    char text[SAUTI_RMT_MAP_CAPACITY];
    int written=snprintf(text,sizeof text,"profile=staggered\r\n4000-%04X:4:0\n4000-%04X:0:0\n4000-%04X:2:0",end,end,end);
    assert(written>0 && (size_t)written<sizeof text);
    assert(sauti_rmt_open_map_text(bytes,size,text,&mapped));
    assert(!strcmp(sauti_rmt_profile(&mapped),"staggered"));
    assert(mapped.info.total_frames==37*48);
    assert(sauti_rmt_prepare(&mapped,1,&next));
    assert(next.info.total_frames==101*48 && !strcmp(sauti_rmt_profile(&next),"staggered"));
    sauti_legacy_decoder_close(&next);
    for (int i=0;i<written;i++) {
        char saved=text[i];
        text[i]=0;
        assert(!sauti_rmt_prepare_map_text(&mapped,text,&next));
        assert(!next.state);
        text[i]=saved;
    }
    sauti_legacy_decoder_close(&mapped);
    assert(!sauti_rmt_open_map(bytes,size,map,2,0,&mapped));
    assert(sauti_rmt_open_map(bytes,size,map,3,2,&mapped));
    assert(sauti_rmt_subsongs(&mapped,&selected)==3 && selected==2);
    assert(mapped.info.total_frames==223*48);
    sauti_legacy_decoder_close(&mapped);
}
static void maximum_map(void)
{
    uint8_t bytes[512];
    size_t size=rmt_v2_song_fixture(bytes,4,0,0);
    unsigned last=bytes[4]+256u*bytes[5];
    SautiDecoder d={0};
    char text[SAUTI_RMT_MAP_CAPACITY+26];
    size_t n=(size_t)snprintf(text,sizeof text,"profile=staggered-41\r\n");
    for(unsigned i=0;i<256;i++)
        n+=(size_t)snprintf(text+n,sizeof text-n,"4000-%04X:000:0000000101\r\n",last);
    assert(n+1==SAUTI_RMT_MAP_CAPACITY);
    assert(sauti_rmt_open_map_text(bytes,size,text,&d));
    assert(sauti_rmt_subsongs(&d,NULL)==256 && d.info.total_frames==101*48);
    assert(!strcmp(sauti_rmt_profile(&d),"staggered-41"));
    sauti_legacy_decoder_close(&d);
    memcpy(text+n,text+n-26,26);
    text[n+26]=0;
    assert(!sauti_rmt_open_map_text(bytes,size,text,&d));
}

int main(void)
{
    maximum_map();
    for (unsigned i=0;i<4;i++) check(i&1?8:4,i>>1);
    puts("PASS RMT v2 player maps, full PCM, seek, profiles and TIME");
}
