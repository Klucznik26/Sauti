/* Reuse the canonical six profile fixtures and the existing SAP-R oracle. */
#define main buffered_lzss_tests
#include "test_maktabasauti_lzss_pokey.c"
#undef main
#include "../src/decoders/retro/atari8/atari8_sapr.h"
extern const maktabasauti_codec_t maktabasauti_lzss_stream_desc,maktabasauti_lz8_desc,maktabasauti_lz12_desc,maktabasauti_lz16_desc,maktabasauti_lzss_desc;
#include "atari8_lzss_test_input.h"
static void small_profiles(void)
{
    const maktabasauti_codec_t *codec=&maktabasauti_lzss_stream_desc;
    for(unsigned bits=8;bits<=16;bits+=4)for(unsigned legacy=0;legacy<2;++legacy)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate_index=0;rate_index<3;++rate_index){
        const unsigned rates[]={8000,48000,192000};char rate_text[16];snprintf(rate_text,sizeof rate_text,"%u",rates[rate_index]);
        uint8_t packed[14],sap[256];size_t size=profile_fixture(packed,bits,legacy!=0);
        const char *profile=bits==8?"lzss8":bits==12?"lzss12":"lzss16";
        maktabasauti_option_t opts[]={{"lzss.profile",profile},{"lzss.clock",ntsc?"ntsc":"pal"},{"lzss.version",legacy?"legacy":"current"},{"sample_rate",rate_text},{"loop","off"},{"lzss.frames","16"}};
        Input input={0};input.base.data=packed;input.base.size=size;input.base.options=opts;input.base.count=5;input.available=size;input.chunk=1;input.eof=true;input.seekable=true;
        maktabasauti_host_t h=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;
        CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH&&info.flags&MAKTABASAUTI_STREAM_SEEKABLE);
        atari8_codec_bad_reads(codec,state);CHECK(!input.maps&&input.base.attempts==1);
        size_t ss=sap_fixture(sap,ntsc!=0,ntsc?262:312);Atari8Sapr ref;CHECK(atari8_sapr_open(&ref,sap,ss,rates[rate_index])==ATARI8_SAPR_OK);
        int16_t expected[65536],actual[65536];size_t total=0,n;
        for(;;){int16_t frame[2];Atari8SaprResult r=atari8_sapr_next(&ref,frame);if(r==ATARI8_SAPR_EOF)break;CHECK(r==ATARI8_SAPR_OK&&total<65536);expected[total++]=frame[0];}
        CHECK(drain(codec,state,actual,65536)==total&&!memcmp(expected,actual,total*sizeof *actual));
        uint64_t at=999;CHECK(codec->seek(state,37,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==37);
        CHECK(codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&n==37&&!memcmp(actual,expected+37,n*sizeof *actual));
        size_t old=input.position;at=999;CHECK(codec->seek(state,total+1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==999&&input.position==old);
        CHECK(codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected+74,n*sizeof *actual));
        CHECK(codec->seek(state,total,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&codec->read(state,actual,1,&n)==MAKTABASAUTI_EOF&&!n);
        CHECK(codec->reset(state)==MAKTABASAUTI_OK&&codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected,n*sizeof *actual));codec->close(state);
        if(!ntsc&&!rate_index){
            input.position=0;input.base.count=6;
            CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==total);
            CHECK(drain(codec,state,actual,65536)==total&&!memcmp(actual,expected,total*sizeof *actual));codec->close(state);
            for(unsigned wrong=0;wrong<2;++wrong){input.position=0;opts[5].value=wrong?"17":"15";
                CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
                CHECK(codec->read(state,actual,65536,&n)==MAKTABASAUTI_E_CORRUPT_DATA&&n&&n<=total&&!memcmp(actual,expected,n*sizeof *actual));
                CHECK(codec->read(state,actual,1,&n)==MAKTABASAUTI_E_CORRUPT_DATA&&!n);codec->close(state);}
            input.base.count=5;opts[5].value="16";
        }
        input.position=0;opts[4].value="on";CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(codec->read(state,actual,total+37,&n)==MAKTABASAUTI_OK&&n==total+37&&!memcmp(actual,expected,total*sizeof *actual)&&!memcmp(actual+total,expected,37*sizeof *actual));
        CHECK(codec->seek(state,total+37,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==total+37);
        CHECK(codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&n==37&&!memcmp(actual,expected+37,n*sizeof *actual));
        CHECK(codec->seek(state,2u*total,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==2u*total);
        CHECK(codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected,n*sizeof *actual));codec->close(state);
        input.position=0;input.seekable=false;opts[4].value="off";CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&!(info.flags&MAKTABASAUTI_STREAM_SEEKABLE));
        at=999;CHECK(codec->seek(state,0,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_NOT_SEEKABLE&&at==999&&codec->reset(state)==MAKTABASAUTI_E_NOT_SEEKABLE);codec->close(state);
        opts[4].value="on";input.position=0;CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_NOT_SEEKABLE&&!state);
        input.position=0;input.seekable=true;opts[4].value="off";input.base.fail_on=input.base.attempts+1;
        CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&!input.position);
        CHECK(input.base.allocs==input.base.frees&&!input.maps);
    }
}
static const maktabasauti_codec_t *const easy[]={&maktabasauti_lz8_desc,&maktabasauti_lz12_desc,&maktabasauti_lz16_desc};
/* Opened by extension alone: the same sound as the explicit profile and a known length. */
static void public_extension(const uint8_t *packed,size_t bytes,const char *name,const char *codec,
                             const char *rate,const int16_t *expected,size_t frames,unsigned channels)
{
    maktabasauti_registry_t *registry=NULL;
#ifndef LZSS_STREAM_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    for(unsigned i=0;i<3;i++)CHECK(maktabasauti_registry_add(registry,easy[i])==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_lzss_desc)==MAKTABASAUTI_OK);
#endif
    maktabasauti_option_t opt={"sample_rate",rate};
    maktabasauti_open_params_t p={0};
    p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.registry=registry;p.name_hint=name;p.options=&opt;p.option_count=1;
    CHECK(maktabasauti_io_from_memory(packed,bytes,NULL,&p.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *d=NULL;
    CHECK(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
    CHECK(!strcmp(info.codec_name,codec)&&info.channels==channels&&info.total_frames==frames);
    CHECK(info.sample_rate==(unsigned)atoi(rate));
    int16_t pcm[2*113];size_t n=0;
    for(size_t pos=0;pos<frames;pos+=n){
        CHECK(maktabasauti_decoder_read(d,pcm,113,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK);
        CHECK(n && n<=113 && n<=frames-pos && !memcmp(pcm,expected+pos*channels,n*channels*sizeof *pcm));
    }
    CHECK(maktabasauti_decoder_read(d,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF && !n);
    uint64_t at=0;
    CHECK(maktabasauti_decoder_seek(d,frames/2,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK && at==frames/2);
    CHECK(maktabasauti_decoder_read(d,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK && n==1);
    CHECK(!memcmp(pcm,expected+at*channels,channels*sizeof *pcm));
    CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(d,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK && n==1);
    CHECK(!memcmp(pcm,expected,channels*sizeof *pcm));
    maktabasauti_decoder_close(d);
    if(registry)maktabasauti_registry_destroy(registry);
}
static void easy_match(const uint8_t *packed,size_t size,unsigned bits,bool legacy,const char *rate,int16_t *expected,int16_t *actual,size_t room)
{
    const maktabasauti_codec_t *c=easy[bits/4u-2u],*old=&maktabasauti_lzss_stream_desc;
    maktabasauti_option_t opts[]={{"lzss.profile",bits==8?"lzss8":bits==12?"lzss12":"lzss16"},{"lzss.clock","pal"},{"lzss.version",legacy?"legacy":"current"},{"lzss.frame_limit","1000000"},{"sample_rate",rate}};
    Input input={0};input.base.data=packed;input.base.size=size;input.base.options=opts;input.base.count=5;input.available=size;input.chunk=4096;input.eof=true;input.seekable=true;
    maktabasauti_host_t h=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;
    CHECK(old->open(old,&h,NULL,&info,&state)==MAKTABASAUTI_OK);size_t total=drain(old,state,expected,room);old->close(state);CHECK(total&&total<room);
    char name[32];snprintf(name,sizeof name,"dir.x/SONG.LZ%u",bits);
    public_extension(packed,size,name,c->name,rate,expected,total,1);
    for(unsigned i=0;i<3;++i)CHECK(easy[i]->probe(easy[i],packed,size<16384?size:16384,name)==(easy[i]==c?80:0));
    CHECK(!c->probe(c,packed,size,NULL)&&!c->probe(c,packed,size,"song.lzss")&&!c->probe(c,packed,0,name));
    input.position=0;input.base.options=opts+4;input.base.count=1;
    CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==total&&info.sample_rate==(unsigned)atoi(rate)&&!strcmp(info.codec_name,c->name));
    CHECK(drain(c,state,actual,room)==total&&!memcmp(actual,expected,total*sizeof *actual));
    uint64_t at;size_t n;CHECK(c->seek(state,total/2u,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&c->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected+total/2u,n*sizeof *actual));
    c->close(state);
    input.position=0;input.base.options=(maktabasauti_option_t[]){{"loop","on"},{"sample_rate",rate}};input.base.count=2;
    CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(c->seek(state,total,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&c->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected,n*sizeof *actual));
    c->close(state);CHECK(input.base.allocs==input.base.frees&&!input.maps);
}
/* Literals only, so all three profiles read it alike. */
static size_t literals(uint8_t *packed,unsigned count,bool legacy)
{
    size_t size=1,flag=0;unsigned bit=0;packed[0]=0;
    for(unsigned n=0;n<count;++n)for(int r=8;r>=0;--r){
        uint8_t value=r==8?0:r&1?(uint8_t)(0xa0u|((n+(unsigned)r)&15u)):(uint8_t)(n*7u+(unsigned)r);
        if(n||legacy){if(!bit){flag=size++;packed[flag]=0;}packed[flag]|=(uint8_t)(1u<<bit);bit=(bit+1u)&7u;}
        packed[size++]=value;
    }
    return size;
}
static void easy_files(void)
{
    /* More than the 30000 frames that the explicit codec allows by default. */
    static uint8_t long_song[320000];Input big={0};big.base.data=long_song;big.base.size=big.available=literals(long_song,30001,false);
    big.base.options=(maktabasauti_option_t[]){{"sample_rate","8000"},{"lzss.fastplay","1"}};big.base.count=2;big.chunk=4096;big.eof=big.seekable=true;
    maktabasauti_host_t host=stream_host(&big);maktabasauti_stream_info_t length;void *song=NULL;
    CHECK(easy[2]->open(easy[2],&host,NULL,&length,&song)==MAKTABASAUTI_OK&&length.total_frames==(uint64_t)30001*114*8000/1773447);
    easy[2]->close(song);
    static int16_t expected[65536],actual[65536];
    for(unsigned bits=8;bits<=16;bits+=4)for(unsigned legacy=0;legacy<2;++legacy){
        uint8_t packed[700];size_t size=literals(packed,60,legacy!=0);
        easy_match(packed,size,bits,legacy!=0,"8000",expected,actual,65536);
        /* Cut short, neither format reaches its end. Without seeking the length stays unknown. */
        const maktabasauti_codec_t *c=easy[bits/4u-2u];Input input={0};input.base.data=packed;input.base.size=input.available=5;input.chunk=64;input.eof=input.seekable=true;
        maktabasauti_host_t h=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;
        CHECK(!c->probe(c,packed,5,c->name)&&c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&input.base.allocs==input.base.frees);
        maktabasauti_option_t opts[]={{"sample_rate","8000"},{"lzss.version",legacy?"legacy":"current"}};
        input.base.size=input.available=size;input.position=0;input.base.options=opts;input.base.count=2;
        CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==drain(c,state,actual,65536));c->close(state);
        opts[1].value=legacy?"current":"legacy";input.position=0;
        CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA);
        if(legacy)continue;
        /* Repeats are packed differently in each profile. */
        uint8_t repeats[14];size_t repeat_size=profile_fixture(repeats,bits,false);
        CHECK(c->probe(c,repeats,repeat_size,c->name)==80);
        input.position=0;input.seekable=false;input.base.count=1;
        CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH&&drain(c,state,actual,65536)&&!memcmp(actual,expected,2000));
        c->close(state);
    }
}
/* One song as VUPlayer packs it and as a plain SAP-R file, which is the reference for the sound.
 * mark: write the clock, speed and stereo bits, which early compressors left out. */
static size_t vuplayer_song(uint8_t *packed,uint8_t *sap,size_t *sap_size,unsigned count,bool stereo,bool ntsc,unsigned speed,bool mark)
{
    const unsigned registers=stereo?18:9,cycles[2]={312*114,262*114};
    size_t header=(size_t)sprintf((char *)sap,"SAP\r\nTYPE R\r\n%s%sFASTPLAY %u\r\n\r\n",stereo?"STEREO\r\n":"",ntsc?"NTSC\r\n":"",cycles[ntsc]/114u/speed);
    CHECK(cycles[ntsc]/114u%speed==0);
    uint32_t bits=mark?(speed-1u)<<19|(uint32_t)ntsc<<22|(uint32_t)stereo<<23:0u;
    size_t size=3,flag=0;unsigned bit=0;for(unsigned i=0;i<3;++i)packed[i]=(uint8_t)(bits>>(8u*i));
    for(unsigned n=0;n<count;++n)for(unsigned r=registers;r-->0;){
        unsigned chip=r/9u,q=r%9u;uint8_t value=q==8?0:q&1u?(uint8_t)(0xa0u|((n+q)&15u)):(uint8_t)(n*(7u+4u*chip)+q+50u*chip);
        sap[header+n*registers+r]=value;
        if(n){if(!bit){flag=size++;packed[flag]=0;}packed[flag]|=(uint8_t)(1u<<bit);bit=(bit+1u)&7u;}
        packed[size++]=value;
    }
    *sap_size=header+(size_t)count*registers;return size;
}
static void vuplayer_rewind_layout(void)
{
    const maktabasauti_codec_t *codec=&maktabasauti_lzss_stream_desc;
    maktabasauti_option_t opts[]={{"lzss.profile","lzss16"},{"lzss.version","vuplayer"}};
    uint8_t packed[2][4096],sap[4096];
    size_t bytes[2],sap_size;
    for(unsigned i=0;i<2;++i)
        bytes[i]=vuplayer_song(packed[i],sap,&sap_size,50,i!=0,false,1,true);
    for(unsigned i=0;i<2;++i){
        Input input={0};
        input.base.options=opts;input.base.count=2;input.eof=input.seekable=true;input.chunk=5;
        input.base.data=packed[i];input.base.size=input.available=bytes[i];
        maktabasauti_host_t h=stream_host(&input);
        maktabasauti_stream_info_t info;void *state=NULL;
        CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK && info.channels==i+1);
        input.base.data=packed[1-i];input.base.size=input.available=bytes[1-i];
        uint64_t at=999;
        CHECK(codec->seek(state,1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_CORRUPT_DATA && at==999);
        CHECK(codec->reset(state)==MAKTABASAUTI_OK);
        int16_t pcm[2]={0};size_t got=99;
        CHECK(codec->read(state,pcm,1,&got)==MAKTABASAUTI_E_CORRUPT_DATA && !got);
        input.base.data=packed[i];input.base.size=input.available=bytes[i];
        CHECK(codec->reset(state)==MAKTABASAUTI_OK);
        CHECK(codec->read(state,pcm,1,&got)==MAKTABASAUTI_OK && got==1);
        codec->close(state);
        CHECK(input.base.allocs==input.base.frees);
    }
}
static void vuplayer_files(void)
{
    static uint8_t packed[4096],sap[4096];static int16_t expected[2][65536],actual[131072];
    for(unsigned stereo=0;stereo<2;++stereo)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned speed=1;speed<=2;++speed)for(unsigned mark=0;mark<2;++mark){
        size_t sap_size,size=vuplayer_song(packed,sap,&sap_size,50,stereo!=0,ntsc!=0,speed,mark!=0);
        Atari8Sapr ref;CHECK(atari8_sapr_open(&ref,sap,sap_size,8000)==ATARI8_SAPR_OK);
        size_t total=0;bool differ=false;
        for(;;){int16_t f[2];Atari8SaprResult r=atari8_sapr_next(&ref,f);if(r==ATARI8_SAPR_EOF)break;CHECK(r==ATARI8_SAPR_OK&&total<65536);expected[0][total]=f[0];expected[1][total++]=f[1];differ|=f[0]!=f[1];}
        CHECK(differ||!stereo);
        const unsigned channels=stereo+1u;char fast[8];snprintf(fast,sizeof fast,"%u",(ntsc?262u:312u)/speed);
        /* 0: nothing but the extension; 1: the same named .lz16; 2: explicit codec; 3: exact length with a POKEY count;
         * 4: forward-only explicit profile, VUPlayer implied by chip count. */
        for(unsigned way=0;way<5;++way){
            const maktabasauti_codec_t *c=(way==0||way==3)?&maktabasauti_lzss_desc:way==1?&maktabasauti_lz16_desc:&maktabasauti_lzss_stream_desc;
            maktabasauti_option_t opts[8]={{"sample_rate","8000"}};unsigned count=1;
            if(way==4){
                opts[count++]=(maktabasauti_option_t){"lzss.profile","lzss16"};
                opts[count++]=(maktabasauti_option_t){"lzss.pokeys",stereo?"2":"1"};
            }
            if(way==3){opts[count++]=(maktabasauti_option_t){"lzss.frames","50"};
                opts[count++]=(maktabasauti_option_t){"lzss.pokeys",stereo?"2":"1"};}
            if(way==2){opts[count++]=(maktabasauti_option_t){"lzss.profile","lzss16"};opts[count++]=(maktabasauti_option_t){"lzss.version","vuplayer"};
                if(!mark&&stereo)opts[count++]=(maktabasauti_option_t){"lzss.pokeys","2"};}
            if(!mark&&ntsc)opts[count++]=(maktabasauti_option_t){"lzss.clock","ntsc"};
            if(!mark&&speed>1)opts[count++]=(maktabasauti_option_t){"lzss.fastplay",fast};
            Input input={0};input.base.data=packed;input.base.size=input.available=size;input.base.options=opts;input.base.count=count;input.chunk=5;input.eof=true;input.seekable=way!=4;
            maktabasauti_host_t h=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;
            if(way<2)CHECK(c->probe(c,packed,size,way?"a.lz16":"dir/A Song.LZSS")==80);
            CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.channels==channels&&
                info.channel_mask==(stereo?MAKTABASAUTI_LAYOUT_STEREO:MAKTABASAUTI_LAYOUT_MONO));
            CHECK(info.total_frames==(way!=2&&way!=4?total:MAKTABASAUTI_UNKNOWN_LENGTH));
            size_t got=0,n;maktabasauti_result_t r;
            while((r=c->read(state,actual+got*channels,37,&n))==MAKTABASAUTI_OK)got+=n;
            CHECK(r==MAKTABASAUTI_EOF&&got==total);
            for(size_t i=0;i<total;++i)for(unsigned k=0;k<channels;++k)CHECK(actual[i*channels+k]==expected[k][i]);
            if(way==4){
                CHECK(!(info.flags&MAKTABASAUTI_STREAM_SEEKABLE));
                CHECK(c->reset(state)==MAKTABASAUTI_E_NOT_SEEKABLE);
                c->close(state);
                CHECK(input.base.allocs==input.base.frees&&!input.maps);
                continue;
            }
            if(way==0 && mark)public_extension(packed,size,"test.LZSS","lzss","8000",actual,total,channels);
            uint64_t at;CHECK(c->seek(state,total/3u,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&c->read(state,actual,100,&n)==MAKTABASAUTI_OK&&n==100);
            for(size_t i=0;i<n;++i)for(unsigned k=0;k<channels;++k)CHECK(actual[i*channels+k]==expected[k][total/3u+i]);
            c->close(state);
            opts[count]=(maktabasauti_option_t){"loop","on"};input.base.count=count+1u;input.position=0;
            CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&c->read(state,actual,total+50,&n)==MAKTABASAUTI_OK&&n==total+50);
            for(size_t i=0;i<n;++i)for(unsigned k=0;k<channels;++k)CHECK(actual[i*channels+k]==expected[k][i%total]);
            c->close(state);
            const char *wrong[][2]={{"lzss.version","other"},{"lzss.pokeys","0"},{"lzss.pokeys","3"},{"lzss.clock","secam"},{"lzss.fastplay","0"}};
            for(unsigned w=0;w<5;++w){opts[0]=(maktabasauti_option_t){wrong[w][0],wrong[w][1]};input.base.count=count;input.position=0;
                CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state);}
            opts[0]=(maktabasauti_option_t){"sample_rate","8000"};
            if(way<2){/* The other headers never fit; a stated number of POKEYs must. */
                opts[count]=(maktabasauti_option_t){"lzss.version","current"};input.position=0;input.base.count=count+1u;
                CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state);
                opts[count]=(maktabasauti_option_t){"lzss.pokeys",stereo?"1":"2"};input.position=0;
                CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state);
            }
            CHECK(input.base.allocs==input.base.frees&&!input.maps);
        }
    }
    puts("PASS: VUPlayer LZSS: mono/stereo, clock and speed from the header or the caller, exact SAP-R PCM, seek and loop");
}
static size_t literal_stream(uint8_t *packed,uint8_t *sap,unsigned count)
{
    size_t header=(size_t)sprintf((char *)sap,"SAP\r\nTYPE R\r\nFASTPLAY 1\r\n\r\n");
    for(unsigned n=0;n<count;++n){uint8_t *p=sap+header+9u*n;
        for(unsigned r=0;r<9;++r)p[r]=r==8?0:r&1?(uint8_t)(0xa0u|((n+r)&15u)):(uint8_t)(n*7u+r);}
    packed[0]=0;for(unsigned r=0;r<9;++r)packed[9-r]=sap[header+r];
    size_t size=10,flag=0;unsigned bit=0;
    for(unsigned n=1;n<count;++n)for(int r=8;r>=0;--r){if(!bit){flag=size++;packed[flag]=0;}packed[flag]|=(uint8_t)(1u<<bit);bit=(bit+1u)&7u;packed[size++]=sap[header+9u*n+(unsigned)r];}
    return size;
}
static void incremental_and_failures(void)
{
    uint8_t packed[50000],sap[40000];size_t size=literal_stream(packed,sap,4096);
    maktabasauti_option_t opts[]={{"lzss.profile","lzss16"},{"lzss.clock","pal"},{"sample_rate","8000"},{"lzss.fastplay","1"}};
    Input input={0};input.base.data=packed;input.base.size=size;input.base.options=opts;input.base.count=4;input.chunk=1;input.available=31;input.seekable=true;
    maktabasauti_host_t h=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;const maktabasauti_codec_t *codec=&maktabasauti_lzss_stream_desc;
    CHECK(codec->open(codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&input.position<=31&&size>32768&&input.base.max_request<16384);
    Atari8Sapr ref;size_t header=strlen("SAP\r\nTYPE R\r\nFASTPLAY 1\r\n\r\n");CHECK(atari8_sapr_open(&ref,sap,header+4096u*9u,8000)==ATARI8_SAPR_OK);
    int16_t expected[4096],actual[4096];size_t length=0;
    for(;;){int16_t frame[2];Atari8SaprResult r=atari8_sapr_next(&ref,frame);if(r==ATARI8_SAPR_EOF)break;CHECK(r==ATARI8_SAPR_OK&&length<4096);expected[length++]=frame[0];}
    size_t total=0;unsigned blocks=0;for(;;){size_t n;CHECK(total+37<4096);maktabasauti_result_t r=codec->read(state,actual+total,37,&n);total+=n;
        if(r==MAKTABASAUTI_EOF)break;
        if(r==MAKTABASAUTI_E_WOULD_BLOCK){++blocks;input.available+=5;if(input.available>=size){input.available=size;input.eof=true;}}
        else CHECK(r==MAKTABASAUTI_OK&&n);}
    CHECK(total==length&&blocks>100&&!memcmp(actual,expected,length*sizeof *actual)&&input.base.attempts==1&&!input.maps);
    uint64_t at=999;size_t n;CHECK(codec->seek(state,128,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK);
    size_t restore=input.position;input.error_at=31;at=999;
    CHECK(codec->seek(state,length-1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_IO&&at==999&&input.position==restore);
    input.error_at=0;CHECK(codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected+128,n*sizeof *actual));
    restore=input.position;input.available=40;input.eof=false;at=999;
    CHECK(codec->seek(state,length-1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_WOULD_BLOCK&&at==999&&input.position==restore);
    input.available=size;input.eof=true;CHECK(codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected+165,n*sizeof *actual));
    input.error_at=31;input.fail_restore=true;
    CHECK(codec->seek(state,length-1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_IO);
    CHECK(codec->read(state,actual,1,&n)==MAKTABASAUTI_E_IO&&!n);
    input.error_at=0;input.fail_restore=false;CHECK(codec->reset(state)==MAKTABASAUTI_OK&&codec->read(state,actual,37,&n)==MAKTABASAUTI_OK&&!memcmp(actual,expected,n*sizeof *actual));
    codec->close(state);CHECK(input.base.allocs==input.base.frees);
    printf("PASS: incremental LZSS: %zu compressed bytes, %zu PCM frames, %u temporary stalls, max allocation %zu; exact SAP-R PCM, I/O/WOULD_BLOCK seek rollback and failed restoration\n",size,length,blocks,input.base.max_request);
}
static void stream_public_host(void)
{
    uint8_t packed[50000],sap[40000];size_t size=literal_stream(packed,sap,4096);
    maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(registry,&maktabasauti_lzss_stream_desc)==MAKTABASAUTI_OK);
    maktabasauti_option_t opts[]={{"lzss.profile","lzss16"},{"lzss.clock","pal"},{"sample_rate","8000"},{"lzss.fastplay","1"}};
    for(unsigned seekable=0;seekable<2;++seekable){
    Input input={0};input.base.data=packed;input.base.size=size;input.available=size;input.chunk=1;input.eof=true;input.seekable=seekable!=0;
    maktabasauti_open_params_t p={0};p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;p.registry=registry;
#ifdef LZSS_STREAM_TEST_DEFAULT
    p.registry=NULL;
#endif
    p.codec="lzss-pokey-stream-experimental";p.options=opts;p.option_count=4;
    p.io.struct_size=sizeof p.io;p.io.user=&input;
    /* Raw callbacks bridge to the same fragmented, unknown-length source. */
    extern int64_t MAKTABASAUTI_CALL lzss_test_io_read(void *,void *,size_t);
    extern void MAKTABASAUTI_CALL lzss_test_io_close(void *);
    extern int64_t MAKTABASAUTI_CALL lzss_test_io_seek(void *,int64_t,int);
    p.io.read=lzss_test_io_read;p.io.close=lzss_test_io_close;if(seekable)p.io.seek=lzss_test_io_seek;
    maktabasauti_decoder_t *d=NULL;CHECK(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK&&input.position<size);
    maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&!!(info.flags&MAKTABASAUTI_STREAM_SEEKABLE)==!!seekable&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    Atari8Sapr reference;size_t header=strlen("SAP\r\nTYPE R\r\nFASTPLAY 1\r\n\r\n");
    CHECK(atari8_sapr_open(&reference,sap,header+4096u*9u,8000)==ATARI8_SAPR_OK);
    int16_t baseline[4096];size_t baseline_length=0;
    for(;;){int16_t frame[2];Atari8SaprResult r=atari8_sapr_next(&reference,frame);if(r==ATARI8_SAPR_EOF)break;CHECK(r==ATARI8_SAPR_OK&&baseline_length<4096);baseline[baseline_length++]=frame[0];}
    int16_t first[128];size_t n;CHECK(maktabasauti_decoder_read(d,first,128,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==128&&!memcmp(first,baseline,sizeof first));
    uint64_t at=999;
    if(!seekable)CHECK(maktabasauti_decoder_seek(d,0,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_NOT_SEEKABLE&&at==999);
    else{
        int16_t again[128];CHECK(maktabasauti_decoder_seek(d,0,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==0);
        CHECK(maktabasauti_decoder_read(d,again,128,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&!memcmp(first,again,sizeof first));
        at=999;CHECK(maktabasauti_decoder_seek(d,3000,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==999);
        uint64_t position;CHECK(maktabasauti_decoder_tell(d,&position)==MAKTABASAUTI_OK&&position==128);
        CHECK(maktabasauti_decoder_read(d,again,128,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==128&&!memcmp(again,baseline+128,sizeof again));
        input.available=input.position+1;input.eof=false;at=999;
        CHECK(maktabasauti_decoder_seek(d,2000,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_WOULD_BLOCK&&at==999);
        CHECK(maktabasauti_decoder_tell(d,&position)==MAKTABASAUTI_OK&&position==256);
        input.available=size;input.eof=true;
        CHECK(maktabasauti_decoder_seek(d,256,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==256);
        CHECK(maktabasauti_decoder_read(d,again,128,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==128&&!memcmp(again,baseline+256,sizeof again));
        CHECK(maktabasauti_decoder_seek(d,37,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==37);
        CHECK(maktabasauti_decoder_read(d,again,91,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==91&&!memcmp(first+37,again,n*sizeof *again));
    }
    size_t position=128;
    if(seekable){CHECK(maktabasauti_decoder_seek(d,0,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK);position=0;}
    input.available=input.position;input.eof=false;unsigned blocks=0;
    for(;;){int16_t pcm[37];maktabasauti_result_t r=maktabasauti_decoder_read(d,pcm,37,MAKTABASAUTI_FORMAT_S16,&n);
        CHECK(position+n<=baseline_length&&!memcmp(pcm,baseline+position,n*sizeof *pcm));position+=n;
        if(r==MAKTABASAUTI_EOF){CHECK(!n);break;}
        if(r==MAKTABASAUTI_E_WOULD_BLOCK){++blocks;input.available+=5;if(input.available>=size){input.available=size;input.eof=true;}}
        else CHECK(r==MAKTABASAUTI_OK&&n);
        uint64_t told;CHECK(maktabasauti_decoder_tell(d,&told)==MAKTABASAUTI_OK&&told==position);
    }
    CHECK(position==baseline_length&&blocks>100);
    maktabasauti_decoder_close(d);CHECK(input.closes==1);}
    maktabasauti_registry_destroy(registry);
}
int64_t MAKTABASAUTI_CALL lzss_test_io_read(void *u,void *bytes,size_t n){return input_read(u,NULL,bytes,n);}
int64_t MAKTABASAUTI_CALL lzss_test_io_seek(void *u,int64_t p,int w){return input_seek(u,NULL,p,w);}
void MAKTABASAUTI_CALL lzss_test_io_close(void *u){++((Input *)u)->closes;}
static uint8_t *external_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<=8*1024*1024&&!fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)n);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static void external_pcm(const char *packed_path,const char *raw_path,unsigned bits,bool legacy)
{
    size_t bytes,raw_size;uint8_t *packed=external_file(packed_path,&bytes),*raw=external_file(raw_path,&raw_size);
    CHECK(raw_size%9u==0&&raw_size/9u<=1000000u);char frames_text[32];snprintf(frames_text,sizeof frames_text,"%zu",raw_size/9u);
    const char *profile=bits==8?"lzss8":bits==12?"lzss12":"lzss16";CHECK(bits==8||bits==12||bits==16);
    for(unsigned ntsc=0;ntsc<2;++ntsc){
        uint8_t *sap=malloc(raw_size+128u);CHECK(sap);size_t header=(size_t)sprintf((char *)sap,"SAP\r\nTYPE R\r\n%sFASTPLAY 1\r\n\r\n",ntsc?"NTSC\r\n":"");memcpy(sap+header,raw,raw_size);
        Atari8Sapr reference;CHECK(atari8_sapr_open(&reference,sap,header+raw_size,8000)==ATARI8_SAPR_OK);
        CHECK(reference.total_frames<=SIZE_MAX/sizeof(int16_t));size_t length=(size_t)reference.total_frames;
        int16_t *baseline=malloc((length?length:1)*sizeof *baseline);CHECK(baseline);size_t count=0;
        for(;;){int16_t frame[2];Atari8SaprResult result=atari8_sapr_next(&reference,frame);if(result==ATARI8_SAPR_EOF)break;CHECK(result==ATARI8_SAPR_OK&&count<length);baseline[count++]=frame[0];}CHECK(count==length);
        maktabasauti_option_t opts[]={{"lzss.profile",profile},{"lzss.clock",ntsc?"ntsc":"pal"},{"lzss.version",legacy?"legacy":"current"},{"sample_rate","8000"},{"lzss.fastplay","1"},{"lzss.frames",frames_text}};
        Input input={0};input.base.data=packed;input.base.size=bytes;input.base.options=opts;input.base.count=6;
        input.available=bytes;input.eof=true;input.chunk=1;input.seekable=true;
        maktabasauti_host_t host=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;const maktabasauti_codec_t *codec=&maktabasauti_lzss_stream_desc;
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==length);
        int16_t pcm[37];size_t at=0,n;maktabasauti_result_t result;
        do{result=codec->read(state,pcm,37,&n);CHECK(at+n<=length&&!memcmp(pcm,baseline+at,n*sizeof *pcm));at+=n;}while(result==MAKTABASAUTI_OK);
        CHECK(result==MAKTABASAUTI_EOF&&at==length);
        const size_t targets[]={0,length/2,length?length-1:0,length};
        for(unsigned j=0;j<sizeof targets/sizeof targets[0];++j){uint64_t actual=999;
            CHECK(codec->seek(state,targets[j],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==targets[j]);
            size_t expected=length-targets[j];if(expected>37)expected=37;
            result=codec->read(state,pcm,37,&n);CHECK(n==expected&&!memcmp(pcm,baseline+targets[j],n*sizeof *pcm)&&result==(expected?MAKTABASAUTI_OK:MAKTABASAUTI_EOF));
        }
        uint64_t actual=999;CHECK(codec->seek(state,length+1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE&&actual==999);
        CHECK(codec->reset(state)==MAKTABASAUTI_OK);size_t expected=length>37?37:length;
        result=codec->read(state,pcm,37,&n);CHECK(n==expected&&!memcmp(pcm,baseline,n*sizeof *pcm)&&result==(expected?MAKTABASAUTI_OK:MAKTABASAUTI_EOF));
        CHECK(input.base.attempts==1&&!input.maps);codec->close(state);CHECK(input.base.allocs==input.base.frees);free(baseline);free(sap);
    }
    free(raw);free(packed);puts("PASS: external LZSS compressed stream PCM: PAL/NTSC, exact SAP-R samples/EOF, one-byte reads, reset/seek/failed seek and fixed allocation");
}
int main(int argc,char **argv)
{
    if(argc==4){size_t size;uint8_t *packed=external_file(argv[1],&size);int16_t *room=malloc(sizeof *room*120000000u);CHECK(room);
        easy_match(packed,size,(unsigned)atoi(argv[2]),!strcmp(argv[3],"legacy"),"8000",room,room+60000000,60000000);free(room);free(packed);puts("PASS: plain LZSS file");return 0;}
    if(argc==5){external_pcm(argv[1],argv[2],(unsigned)atoi(argv[3]),!strcmp(argv[4],"legacy"));return 0;}
    CHECK(argc==1);small_profiles();easy_files();vuplayer_rewind_layout();vuplayer_files();incremental_and_failures();stream_public_host();puts("PASS: public streaming LZSS profiles/current/legacy, unknown nonseekable input, loop/seek/reset and bounded storage");return 0;
}
