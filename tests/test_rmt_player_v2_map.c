#include "sauti_decoder_rmt.h"
#include "rmt_v2_song_fixture.h"
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <assert.h>

static void check(unsigned channels,int ntsc,int tagged)
{
    uint8_t bytes[512],v1[512];
    size_t size=tagged?rmt_v2_tagged_fixture(bytes,channels,ntsc,RMT_V2_TYPE_B_TAGS):
                       rmt_v2_song_fixture(bytes,channels,1,ntsc);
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
/* Reference stream gets binary tables directly. The adapter must reconstruct
 * them from map text, keep its own copy and discard them with the map. */
static void driver_map(unsigned channels,int metadata,int ntsc)
{
    uint8_t bytes[512];
    size_t size=rmt_v2_song_fixture(bytes,channels,metadata,ntsc);
    unsigned last=bytes[4]+256u*bytes[5];
    bytes[6+0x2a]=12; /* alternate notes to expose the PLAY interval */
    char rows[128],text[SAUTI_RMT_MAP_CAPACITY];
    snprintf(rows,sizeof rows,"4000-%04X:0:53\n4000-%04X:2:53\n4000-%04X:4:53",last,last,last);
    Atari8RmtTuning tuning={0};
    tuning.present=ATARI8_RMT_TUNING_PER_DISTORTION;
    tuning.per_distortion_mask=1u<<5;
    size_t used=(size_t)snprintf(text,sizeof text,"profile=default\r\nrmt.fastplay=156\nrmt.tuning.dista=");
    for (unsigned i=0;i<61;i++) {
        tuning.per_distortion[5][i]=(uint8_t)(21+i);
        used+=(size_t)snprintf(text+used,sizeof text-used,"%02X",21+i);
    }
    snprintf(text+used,sizeof text-used,"\r\n%s",rows);
    SautiDecoder d={0},plain={0},next={0};
    assert(sauti_rmt_open_map_text(bytes,size,text,&d));
    memset(text,0,sizeof text);
    const char *invalid[]={"rmt.tuning.dista=00","rmt.tuning.odd7=00","rmt.command7=bad",
        "rmt.tuning.dispatch=5002043c080a1c2c","rmt.tuning.fastclock=gg","rmt.fastplay=0",
        "rmt.fastplay=32768","rmt.fastplay=156\nrmt.fastplay=156","rmt.duration_ms=11",
        "rmt.subsong=0","rmt.loops=infinite","rmt.tuning.fastclock=","rmt.fastplay",
        "rmt.tuning.fastclock=00\rX","rmt.tuning.unknown=00","rmt.filter_voice=preserve\nprofile=default"};
    for (unsigned i=0;i<sizeof invalid/sizeof invalid[0];i++) {
        snprintf(text,sizeof text,"%s\n%s",invalid[i],rows);
        assert(!sauti_rmt_prepare_map_text(&d,text,&next) && !next.state);
    }
    assert(sauti_rmt_prepare_map_text(&d,rows,&plain));
    for (unsigned pass=0;pass<4;pass++) {
        unsigned song=pass==0 || pass==3 ? 0 : 1;
        if (pass==1 || pass==2) {
            assert(pass==1 ? sauti_rmt_prepare(&d,song,&next) : sauti_rmt_prepare_next_profile(&d,&next));
            sauti_legacy_decoder_close(&d);
            d=next;
        } else if (pass==3) {
            sauti_legacy_decoder_close(&d);
            d=plain;
        }
        Atari8RmtStream *stream=NULL;
        assert(atari8_rmt_stream_open(&stream,bytes,size,2*song,48000,ntsc)==ATARI8_RMT_OK);
        if (pass!=3) {
            assert(atari8_rmt_stream_set_fastplay(stream,156)==ATARI8_RMT_OK);
            if (pass==2) {
                assert(atari8_rmt_stream_set_startup(stream,true,true)==ATARI8_RMT_OK);
                assert(atari8_rmt_stream_set_write_timing(stream,RMT_WRITES_STAGGERED)==ATARI8_RMT_OK);
            }
            assert(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
        }
        assert(atari8_rmt_stream_set_duration(stream,53)==ATARI8_RMT_OK);
        assert(d.info.total_frames==53*48);
        for (unsigned seek=0;seek<2;seek++) {
            size_t pos=seek?777:0;
            if (seek) {
                assert(sauti_legacy_decoder_seek(&d,pos));
                assert(atari8_rmt_stream_seek(stream,pos)==ATARI8_RMT_OK);
            }
            while (pos<d.info.total_frames) {
                int16_t raw[257][2];
                float pcm[514];
                size_t got=0,n=d.info.total_frames-pos;
                if (n>257) n=257;
                assert(atari8_rmt_stream_read(stream,raw,n,&got)==ATARI8_RMT_OK && got==n);
                assert(sauti_legacy_decoder_read(&d,pcm,257)==n);
                for (size_t j=0;j<n;j++)
                    for (unsigned c=0;c<channels/4;c++)
                        assert(pcm[j*(channels/4)+c]==raw[j][c]/32768.0f);
                pos+=n;
            }
        }
        atari8_rmt_stream_close(stream);
    }
    sauti_legacy_decoder_close(&d);
}

static void all_driver_options(void)
{
    uint8_t bytes[512];
    size_t size=rmt_v2_song_fixture(bytes,4,0,0);
    unsigned last=bytes[4]+256u*bytes[5];
    SautiDecoder d={0};
    char text[SAUTI_RMT_MAP_CAPACITY];
    size_t n=(size_t)snprintf(text,sizeof text,
        "rmt.fastplay=312\r\nrmt.command7=audctl\r\nrmt.linked_voice=hold\r\n"
        "rmt.linked_dac=mute\r\nrmt.linked_filter=linked\r\nrmt.filter_voice=preserve\r\n");
    const struct {const char *name; int digits;} tables[]={
        {"pure",122},{"bass_c",122},{"bass_e",122},{"bass16",244},{"dispatch",16},
        {"fastclock",2},{"low_unmodulated",2},{"low_invalid_direct",18},{"filter_odd",2},
        {"audctl0",16},{"audctl2",16},{"silent8",16},{"silent16",34}
    };
    for (unsigned i=0;i<sizeof tables/sizeof tables[0];i++)
        n+=(size_t)snprintf(text+n,sizeof text-n,"rmt.tuning.%s=%0*d\r\n",
                            tables[i].name,tables[i].digits,0);
    for (unsigned i=0;i<16;i+=2)
        n+=(size_t)snprintf(text+n,sizeof text-n,
            "rmt.tuning.dist%x=%0122d\r\nrmt.tuning.odd%x=%0122d\r\n"
            "rmt.tuning.dist16_%x=%0244d\r\nrmt.tuning.overflow%x=%0390d\r\n",i,0,i,0,i,0,i,0);
    assert(n<=SAUTI_RMT_DRIVER_CAPACITY);
    snprintf(text+n,sizeof text-n,"4000-%04X:0:30",last);
    assert(sauti_rmt_open_map_text(bytes,size,text,&d));
    sauti_legacy_decoder_close(&d);
    for (unsigned count=64;count<=65;count++) {
        n=0;
        for (unsigned i=0;i<count;i++)
            n+=(size_t)snprintf(text+n,sizeof text-n,"rmt.tuning.unknown%u=00\n",i);
        snprintf(text+n,sizeof text-n,"4000-%04X:0:30",last);
        assert(!sauti_rmt_open_map_text(bytes,size,text,&d));
    }
    snprintf(text,sizeof text,"rmt.tuning.dist0=%0*d\n4000-%04X:0:30",
             (int)SAUTI_RMT_DRIVER_CAPACITY,0,last);
    assert(!sauti_rmt_open_map_text(bytes,size,text,&d));
}

static void skctl_profile(void)
{
    uint8_t bytes[512];
    for (unsigned metadata=0;metadata<2;metadata++) {
        for (unsigned channels=4;channels<=8;channels+=4) {
            size_t n=rmt_v2_song_fixture(bytes,channels,metadata,0);
            unsigned last=bytes[4]+256u*bytes[5];
            char map[256];
            snprintf(map,sizeof map,"profile=staggered-sk\nrmt.command7=audctl\n"
                     "4000-%04X:0:53\n4000-%04X:2:53\n4000-%04X:4:53",last,last,last);
            SautiDecoder d={0},selected={0},changed={0};
            int ok=sauti_rmt_open_map_text(bytes,n,map,&d);
            assert(ok==(channels==8 && !metadata));
            if (!ok) continue;
            assert(sauti_rmt_prepare(&d,2,&selected));
            assert(!strcmp(sauti_rmt_profile(&selected),"staggered-sk"));
            assert(sauti_rmt_prepare_next_profile(&selected,&changed));
            unsigned index=0;
            assert(!strcmp(sauti_rmt_profile(&changed),"default"));
            assert(sauti_rmt_subsongs(&changed,&index)==3 && index==2);
            const char *cycle[]={"staggered","staggered-40","staggered-sk","default"};
            for (unsigned i=0;i<4;i++) {
                SautiDecoder next={0};
                assert(sauti_rmt_prepare_next_profile(&changed,&next));
                assert(!strcmp(sauti_rmt_profile(&next),cycle[i]));
                sauti_legacy_decoder_close(&changed);
                changed=next;
            }
            sauti_legacy_decoder_close(&changed);
            sauti_legacy_decoder_close(&selected);
            sauti_legacy_decoder_close(&d);
        }
    }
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
    assert(n+1+SAUTI_RMT_DRIVER_CAPACITY==SAUTI_RMT_MAP_CAPACITY);
    assert(sauti_rmt_open_map_text(bytes,size,text,&d));
    assert(sauti_rmt_subsongs(&d,NULL)==256 && d.info.total_frames==101*48);
    assert(!strcmp(sauti_rmt_profile(&d),"staggered-41"));
    sauti_legacy_decoder_close(&d);
    memcpy(text+n,text+n-26,26);
    text[n+26]=0;
    assert(!sauti_rmt_open_map_text(bytes,size,text,&d));
}

static void type_b_metadata(void)
{
    static const char *const invalid[]={
        "TYPE B\x9b", "INIT 0F80\x9b" "PLAYER 247F\x9b",
        "TYPE C\x9b" "INIT 0F80\x9b" "PLAYER 247F\x9b",
        "TYPE B\x9b" "INIT 0F8G\x9b" "PLAYER 247F\x9b",
        "TYPE B\x9b" "INIT 0F80\x9b" "PLAYER 1247F\x9b",
        RMT_V2_TYPE_B_TAGS "INIT 0000\x9b", RMT_V2_TYPE_B_TAGS "PLAYER 247F\x9b",
        RMT_V2_TYPE_B_TAGS "TYPE B\x9b", RMT_V2_TYPE_B_TAGS "COVOX D600\x9b",
        RMT_V2_TYPE_B_TAGS "MUSIC 4000\x9b"
    };
    uint8_t bytes[512];
    Atari8RmtInfo info;
    for(size_t i=0;i<sizeof invalid/sizeof *invalid;i++){
        size_t n=rmt_v2_tagged_fixture(bytes,4,0,invalid[i]);
        assert(n && atari8_rmt_parse(bytes,n,&info)!=ATARI8_RMT_OK);
    }
    size_t n=rmt_v2_tagged_fixture(bytes,4,0,"PLAYER 247f\x9b" "TYPE B\x9b" "INIT 0f80\x9b");
    assert(n && atari8_rmt_parse(bytes,n,&info)==ATARI8_RMT_OK);
    assert(info.metadata_song_count==3 && info.metadata_default_song==2);
    rmt_v2_word(bytes+n,0xe000);
    rmt_v2_word(bytes+n+2,0xe004);
    memcpy(bytes+n+4,"PLR1!",5);
    assert(atari8_rmt_parse(bytes,n+9,&info)==ATARI8_RMT_UNSUPPORTED);
    memcpy(bytes+n+4,"TUN1!",5);
    assert(atari8_rmt_parse(bytes,n+9,&info)==ATARI8_RMT_UNSUPPORTED);
}

int main(void)
{
    type_b_metadata();
    maximum_map();
    skctl_profile();
    all_driver_options();
    for (unsigned ch=4;ch<=8;ch+=4) {
        driver_map(ch,0,0);
        driver_map(ch,1,0);
        driver_map(ch,1,1);
    }
    puts("PASS RMT driver map tuning, timing, rollback, selection and seek");
    for (unsigned i=0;i<4;i++) for(int tagged=0;tagged<2;tagged++) check(i&1?8:4,i>>1,tagged);
    puts("PASS RMT v2 player maps, full PCM, seek, profiles and TIME");
}
