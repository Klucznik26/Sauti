#include "maktabasauti/maktabasauti_codec.h"
#include "rmt_player_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_rmt_desc;
static maktabasauti_registry_t *registry;
static const char *song_map,*index_text,*line_text,*timing,*init_frame;

static maktabasauti_decoder_t *open_member(const uint8_t *data,size_t size,
    const char *range,const char *ms,bool valid)
{
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"rmt.duration_ms",ms},{"rmt.module_range",range},
        {"rmt.subsong.lines",song_map},{"rmt.subsong",index_text},{NULL,NULL},{NULL,NULL}};
    if (!range && line_text) opts[2]=(maktabasauti_option_t){"rmt.start_line",line_text};
    maktabasauti_open_params_t p={0};
    maktabasauti_decoder_t *decoder=NULL;
    p.struct_size=sizeof p; p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.registry=registry; p.options=opts; p.option_count=range ? (song_map ? 5u : 3u) : (line_text ? 3u : 2u);
    if (timing) opts[p.option_count++]=(maktabasauti_option_t){"rmt.write_timing",timing};
    if (init_frame) opts[p.option_count++]=(maktabasauti_option_t){"rmt.init_frame",init_frame};
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&p.io)==MAKTABASAUTI_OK);
    maktabasauti_result_t rc=maktabasauti_decoder_open(&p,&decoder);
    CHECK(valid ? (rc==MAKTABASAUTI_OK && decoder) : (rc<0 && !decoder));
    if (rc!=MAKTABASAUTI_OK) p.io.close(p.io.user); /* failed open retains caller ownership */
    return decoder;
}

static void compare(const uint8_t *packed,size_t n,const char *range,
                    const uint8_t *single,size_t len,const char *ms)
{
    maktabasauti_decoder_t *a=open_member(packed,n,range,ms,true);
    maktabasauti_decoder_t *b=open_member(single,len,NULL,ms,true);
    maktabasauti_stream_info_t x={0},y={0};
    x.struct_size=sizeof x; y.struct_size=sizeof y;
    CHECK(maktabasauti_decoder_get_info(a,&x)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_info(b,&y)==MAKTABASAUTI_OK);
    CHECK(x.channels==y.channels && x.channels==(single[9]=='8'?2u:1u));
    CHECK(x.sample_rate==8000 && y.sample_rate==8000);
    CHECK(x.total_frames==y.total_frames && x.total_frames==8u*strtoul(ms,NULL,10));
    int16_t left[514],right[514],first[514];
    size_t got,other;
    uint64_t position;
    CHECK(x.total_frames>=257);
    for (uint64_t i=0;i<x.total_frames;i+=got) {
        size_t count=x.total_frames-i>257 ? 257 : (size_t)(x.total_frames-i);
        CHECK(maktabasauti_decoder_read(a,left,count,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==count);
        CHECK(maktabasauti_decoder_read(b,right,count,MAKTABASAUTI_FORMAT_S16,&other)==MAKTABASAUTI_OK && other==count);
        CHECK(!memcmp(left,right,count*x.channels*sizeof(*left)));
        if (!i) memcpy(first,right,257*x.channels*sizeof(*first));
    }
    CHECK(maktabasauti_decoder_read(a,left,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && !got);
    CHECK(maktabasauti_decoder_seek(a,113,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==113);
    CHECK(maktabasauti_decoder_read(a,left,144,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==144);
    CHECK(!memcmp(left,first+113*x.channels,144*x.channels*sizeof(*left)));
    CHECK(maktabasauti_decoder_reset(a)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(a,left,257,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==257);
    CHECK(!memcmp(left,first,257*x.channels*sizeof(*left)));
    maktabasauti_decoder_close(a);
    maktabasauti_decoder_close(b);
    printf("PASS %s %llu frames\n",range,(unsigned long long)x.total_frames);
}

static void profiles(const uint8_t *data,size_t size,bool stereo)
{
    const char *names[]={"staggered","staggered-40","staggered-41"};
    int16_t pcm[3][808*2],part[256*2];
    size_t got,channels=stereo?2:1;
    uint64_t position;
    for (unsigned i=0;i<3;i++) {
        timing=names[i];
        bool valid=!stereo || i!=2;
        maktabasauti_decoder_t *d=open_member(data,size,NULL,"101",valid);
        if (!valid) continue;
        CHECK(maktabasauti_decoder_read(d,pcm[i],808,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==808);
        for (unsigned j=0;j<i;j++) CHECK(memcmp(pcm[i],pcm[j],808*channels*sizeof(int16_t)));
        CHECK(maktabasauti_decoder_read(d,part,1,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && !got);
        CHECK(maktabasauti_decoder_seek(d,103,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==103);
        CHECK(maktabasauti_decoder_read(d,part,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
        CHECK(!memcmp(part,pcm[i]+103*channels,256*channels*sizeof(int16_t)));
        CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(d,part,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
        CHECK(!memcmp(part,pcm[i],256*channels*sizeof(int16_t)));
        maktabasauti_decoder_close(d);
    }
    timing="staggered-42";
    open_member(data,size,NULL,"101",false);
    timing="staggered";
    init_frame="1";
    open_member(data,size,NULL,"101",false);
    for (unsigned on=0;on<=1;++on) {
        init_frame=on?"on":"off";
        maktabasauti_decoder_t *d=open_member(data,size,NULL,"101",true);
        CHECK(maktabasauti_decoder_read(d,part,256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
        CHECK((memcmp(part,pcm[0],256*channels*sizeof(int16_t))!=0)==(on!=0));
        CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(d,pcm[1],256,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==256);
        CHECK(!memcmp(part,pcm[1],256*channels*sizeof(int16_t)));
        maktabasauti_decoder_close(d);
    }
    init_frame=NULL;
    timing=NULL;
    printf("PASS v1 RMT%u write profiles: distinct PCM, EOF, seek and reset\n",stereo?8:4);
}

static void named_range(bool stereo,bool legacy)
{
    uint8_t data[96];
    size_t n=named_fixture(data,stereo,legacy),needed=0;
    char range[10],partial[10],text[32];
    snprintf(range,sizeof range,"4000-40%02X",(unsigned)data[4]);
    snprintf(partial,sizeof partial,"4000-40%02X",(unsigned)data[4]-1);
    song_map="0,1"; index_text="1"; line_text="1";
    compare(data,n,range,data,n,"101");
    maktabasauti_decoder_t *d=open_member(data,n,range,"101",true);
    CHECK(maktabasauti_decoder_get_tag(d,"title",text,sizeof text,&needed)==MAKTABASAUTI_OK &&
          needed==5 && !strcmp(text,"Test"));
    CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.start_line",text,sizeof text,&needed)==MAKTABASAUTI_OK &&
          needed==2 && !strcmp(text,"1"));
    maktabasauti_decoder_close(d);
    open_member(data,n,partial,"101",false);
    open_member(data,n-1,range,"101",false);
    data[n-1]='!';
    open_member(data,n,range,"101",false);
    if (legacy) {
        open_member(data,n-9,partial,"101",false);
        compare(data,n-9,range,data,n-9,"101");
    }
    song_map=index_text=line_text=NULL;
}

static size_t load(const char *path,uint8_t *data)
{
    FILE *f=fopen(path,"rb");
    CHECK(f);
    size_t n=fread(data,1,65542,f);
    CHECK(feof(f) && !ferror(f) && n>=22);
    CHECK(!fclose(f));
    return n;
}

int main(int argc,char **argv)
{
    static uint8_t packed[65542],second[65542];
    uint8_t first[64];
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)==MAKTABASAUTI_OK);
    if (argc==8 || argc==9) {
        if (argc==9) timing=argv[8];
        song_map=argv[5]; index_text=argv[6]; line_text=argv[7];
        size_t n=load(argv[1],packed), len=load(argv[3],second);
        compare(packed,n,argv[2],second,len,argv[4]);
    } else {
        CHECK(argc==1);
        for (unsigned mode=0;mode<4;mode++) named_range((mode&1)!=0,(mode&2)!=0);
        size_t a=fixture(first,false),b=fixture(second,true),n=a+b-6;
        profiles(first,a,false); profiles(second,b,true);
        /* Relocate the second module by 0x33, including its jump target. */
        for (size_t i=8;i<=18;i+=2) second[6+i]+=0x33;
        second[6+0x35]+=0x33;
        second[2]=0x33; second[4]=0x69;
        memcpy(packed,first,a); packed[4]=0x69;
        memcpy(packed+a,second+6,b-6);
        compare(packed,n,"4000-4032",first,a,"101");
        compare(packed,n,"4033-4069",second,b,"101");
        const char *bad[]={"","400-4032","4000:4032","400G-4032","4000-4032x",
            "3fff-4032","4033-406A","4069-4033","4069-4069","4034-4069","4033-4042"};
        for (size_t i=0;i<sizeof bad/sizeof bad[0];++i) open_member(packed,n,bad[i],"101",false);
        open_member(packed,n-1,"4000-4032","101",false);
        open_member(packed,n+1,"4000-4032","101",false);
        packed[a+7]=2; open_member(packed,n,"4033-4069","101",false);
        packed[a+7]=1; packed[13]=2; open_member(packed,n,"4033-4069","101",false);
    }
    maktabasauti_registry_destroy(registry);
    return 0;
}
