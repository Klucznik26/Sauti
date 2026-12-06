/* Public API integration probe. Expected F32 PCM comes from the independent
 * raw-AU route, not from another container decode. No private engine access. */
#include "maktabasauti/maktabasauti.h"
#include "sauti_aac_mp4.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { size_t live,calls,fail; } Memory;
typedef union { long double align; size_t size; } Allocation;
static void *MAKTABASAUTI_CALL allocate(void *user,size_t size){
    Memory *m=user;Allocation *a;
    if(++m->calls==m->fail)return NULL;
    a=malloc(sizeof *a+size);if(!a)return NULL;
    a->size=size;m->live+=size;return a+1;
}
static void MAKTABASAUTI_CALL release(void *user,void *ptr){
    Memory *m=user;Allocation *a=(Allocation *)ptr-1;
    assert(ptr&&m->live>=a->size);m->live-=a->size;free(a);
}
typedef struct {
    const uint8_t *data;size_t size,pos,chunk,calls,blocked;
    int seekable,armed,closed;
} Input;
static int64_t MAKTABASAUTI_CALL read_input(void *user,void *dst,size_t size){
    Input *s=user;
    if(s->armed&&++s->calls%7u==0){s->blocked++;return MAKTABASAUTI_E_WOULD_BLOCK;}
    if(size>s->size-s->pos)size=s->size-s->pos;
    if(s->chunk&&size>s->chunk)size=s->chunk;
    memcpy(dst,s->data+s->pos,size);s->pos+=size;return (int64_t)size;
}
static int64_t MAKTABASAUTI_CALL seek_input(void *user,int64_t offset,int origin){
    Input *s=user;int64_t base=origin==0?0:origin==1?(int64_t)s->pos:(int64_t)s->size;
    if(offset< -base||offset>(int64_t)s->size-base)return MAKTABASAUTI_E_IO;
    s->pos=(size_t)(base+offset);return (int64_t)s->pos;
}
static int64_t MAKTABASAUTI_CALL input_size(void *user){return (int64_t)((Input *)user)->size;}
static void MAKTABASAUTI_CALL close_input(void *user){((Input *)user)->closed++;}
static maktabasauti_result_t open_input(Input *s,Memory *m,maktabasauti_decoder_t **d,const char *name,int fdk){
    maktabasauti_open_params_t p; maktabasauti_allocator_t a; maktabasauti_option_t option={"aac.pns_seed","fdk"};
    memset(&p,0,sizeof p);memset(&a,0,sizeof a);
    p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;p.name_hint=name;
    p.io.struct_size=sizeof p.io;p.io.user=s;p.io.read=read_input;p.io.close=close_input;
    if(s->seekable){p.io.seek=seek_input;p.io.size=input_size;}
    a.struct_size=sizeof a;a.user=m;a.alloc=allocate;a.free=release;p.allocator=&a;
    if(fdk){p.options=&option;p.option_count=1;}
    return maktabasauti_decoder_open(&p,d);
}
static uint8_t *slurp(const char *path,size_t *size){
    FILE *f=fopen(path,"rb");long n;uint8_t *data;
    assert(f&&fseek(f,0,SEEK_END)==0);n=ftell(f);assert(n>=0&&fseek(f,0,SEEK_SET)==0);
    *size=(size_t)n;data=malloc(*size+1);assert(data&&fread(data,1,*size,f)==*size);fclose(f);return data;
}
static void check_read(maktabasauti_decoder_t *d,const float *expected,size_t frames,unsigned ch){
    float buffer[514];size_t done=0;
    while(done<frames){
        size_t got=0,want=frames-done;if(want>257)want=257;
        maktabasauti_result_t r=maktabasauti_decoder_read(d,buffer,want,MAKTABASAUTI_FORMAT_F32,&got);
        assert(r==MAKTABASAUTI_OK||r==MAKTABASAUTI_E_WOULD_BLOCK);
        assert(got<=want&&!memcmp(buffer,expected+done*ch,got*ch*sizeof(float)));
        assert(got||r==MAKTABASAUTI_E_WOULD_BLOCK);done+=got;
    }
}
static void asc_cases(void){
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    for(unsigned ri=0;ri<13;ri++)for(unsigned small=0;small<2;small++)for(unsigned ch=1;ch<=2;ch++){
        uint16_t bits=(uint16_t)((22u<<11)|(ri<<7)|(ch<<3)|(small<<2));
        uint8_t asc[3]={(uint8_t)(bits>>8),(uint8_t)bits,0};SautiAacMp4Info info={0};
        assert(sauti_aac_asc_info(asc,3,&info)&&info.aot==22&&info.sample_rate==rates[ri]&&info.channel_config==ch&&info.frame480==small);
        assert(info.asc_len==3&&!memcmp(info.asc,asc,3));
        assert(!sauti_aac_asc_info(asc,2,&info));
        asc[2]=0x40;assert(!sauti_aac_asc_info(asc,3,&info));
        asc[2]=0;asc[1]=(uint8_t)((asc[1]&0x87u)|0x18u);assert(!sauti_aac_asc_info(asc,3,&info));
    }
}
static void check_bad_tail(const uint8_t *data,size_t bytes,const float *pcm,size_t frames,unsigned ch,const char *name,int seekable_only,int nonseek_only){
    for(unsigned mode=0;mode<4;mode++){
        if((seekable_only&&mode==2)||(nonseek_only&&mode!=2))continue;
        Memory m={0};Input s={0};maktabasauti_decoder_t *d=NULL;
        s.data=data;s.size=bytes;s.seekable=mode!=2;s.chunk=mode?5:0;
        assert(open_input(&s,&m,&d,name,0)==MAKTABASAUTI_OK);
        s.armed=mode>=2;
        for(unsigned pass=0;pass<2;pass++){
            check_read(d,pcm,frames,ch);
            maktabasauti_result_t error=MAKTABASAUTI_OK;
            for(unsigned repeat=0;repeat<2;repeat++){
                float out[2];size_t got=9;maktabasauti_result_t r;
                do{r=maktabasauti_decoder_read(d,out,1,MAKTABASAUTI_FORMAT_F32,&got);assert(!got);}while(r==MAKTABASAUTI_E_WOULD_BLOCK);
                assert(r==MAKTABASAUTI_E_TRUNCATED||r==MAKTABASAUTI_E_CORRUPT_DATA);
                if(repeat)assert(r==error);
                error=r;
            }
            if(!s.seekable)break;
            /* A partial packet and sticky framing error must both disappear
             * after a successful seek/reset, restoring the same valid PCM. */
            s.armed=0;
            if(pass==0){uint64_t actual=9;assert(maktabasauti_decoder_seek(d,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==0);}
            else{assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);check_read(d,pcm,frames,ch);}
        }
        maktabasauti_decoder_close(d);assert(!m.live&&s.closed==1);
    }
}
static uint32_t fragment_be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static uint64_t fragment_hash(const SautiAacMp4EscIndex *x){
    uint64_t hash=7,offset,skip=UINT64_MAX,duration=UINT64_MAX;uint32_t bytes;size_t bits;
    int trimmed=sauti_aac_mp4_esc_index_trim(x,&skip,&duration);
    if(trimmed)hash+=skip*16777619u+duration;
    else assert(skip==UINT64_MAX&&duration==UINT64_MAX);
    hash=hash*3u+(unsigned)trimmed;
    int64_t composition=INT64_MIN;
    int composed=sauti_aac_mp4_esc_index_composition_offset(x,&composition);
    if(composed)hash=hash*16777619u+(uint64_t)composition;
    else assert(composition==INT64_MIN);
    hash=hash*3u+(unsigned)composed;
    for(unsigned c=0;c<sauti_aac_mp4_esc_index_classes(x);c++)for(uint64_t j=0;j<sauti_aac_mp4_esc_index_count(x);j++){
        assert(sauti_aac_mp4_esc_index_get(x,c,j,&offset,&bytes,&bits));hash=(hash^offset)*16777619u+bytes+bits;
    }
    return hash;
}
static void fragment_zero_times(uint8_t *data,size_t size){
    for(size_t p=0;p+8u<=size;){
        uint32_t n=fragment_be32(data+p);assert(n>=8u&&n<=size-p);
        if(!memcmp(data+p+4,"traf",4))for(size_t q=p+8u;q+8u<=p+n;){
            uint32_t bytes=fragment_be32(data+q);assert(bytes>=8u&&bytes<=p+n-q);
            if(!memcmp(data+q+4,"tfdt",4)){assert(bytes==16u||bytes==20u);memset(data+q+12u,0,bytes-12u);}
            q+=bytes;
        }
        p+=n;
    }
}
static void check_fragment_index(const uint8_t *data,size_t size){
    const uint8_t *moov=NULL;size_t moov_size=0;Memory m={0};SautiAacMp4Alloc a={&m,allocate,release};
    SautiAacMp4Info info={0};SautiAacMp4EscIndex *x=NULL;unsigned fragments=0;
    for(size_t pos=0;pos+8u<=size;){
        uint32_t bytes=fragment_be32(data+pos);assert(bytes>=8u&&bytes<=size-pos);
        if(!memcmp(data+pos+4,"moov",4)){
            moov=data+pos+8u;moov_size=bytes-8u;x=sauti_aac_mp4_esc_index_new(&a,moov,moov_size,&info);
            assert(x&&sauti_aac_mp4_esc_index_has_fragments(x));
        }else if(!memcmp(data+pos+4,"moof",4)){
            assert(x);uint64_t before=sauti_aac_mp4_esc_index_count(x),hash=fragment_hash(x);
            assert(!sauti_aac_mp4_esc_index_add_moof(x,pos,data+pos+8u,bytes-9u));
            assert(sauti_aac_mp4_esc_index_count(x)==before&&fragment_hash(x)==hash);
            if(!fragments){
                if(!before){
                    /* A rejected first fragment must not pin its nonzero origin:
                     * retry with an independently valid origin of zero. */
                    Memory tm={0};SautiAacMp4Alloc ta={&tm,allocate,release};
                    SautiAacMp4EscIndex *retry=sauti_aac_mp4_esc_index_new(&ta,moov,moov_size,&info);
                    uint8_t *zero=malloc(bytes-8u);assert(retry&&zero);memcpy(zero,data+pos+8u,bytes-8u);
                    assert(!sauti_aac_mp4_esc_index_add_moof(retry,pos,data+pos+8u,bytes-9u));
                    fragment_zero_times(zero,bytes-8u);
                    assert(sauti_aac_mp4_esc_index_add_moof(retry,pos,zero,bytes-8u));
                    free(zero);sauti_aac_mp4_esc_index_free(retry);assert(!tm.live);
                }
                /* Static samples may already reserve space. Measure actual
                 * append allocations instead of assuming one per class. */
                Memory am={0};SautiAacMp4Alloc aa={&am,allocate,release};
                SautiAacMp4EscIndex *trial=sauti_aac_mp4_esc_index_new(&aa,moov,moov_size,&info);
                assert(trial);unsigned calls=am.calls;
                assert(sauti_aac_mp4_esc_index_add_moof(trial,pos,data+pos+8u,bytes-8u));
                unsigned sites=am.calls-calls;
                sauti_aac_mp4_esc_index_free(trial);assert(!am.live);
                for(unsigned fail=1;fail<=sites;fail++){
                    Memory fm={0};SautiAacMp4Alloc fa={&fm,allocate,release};SautiAacMp4EscIndex *copy=sauti_aac_mp4_esc_index_new(&fa,moov,moov_size,&info);
                    assert(copy);uint64_t baseline=sauti_aac_mp4_esc_index_count(copy),digest=fragment_hash(copy);
                    fm.fail=fm.calls+fail;
                    assert(!sauti_aac_mp4_esc_index_add_moof(copy,pos,data+pos+8u,bytes-8u));
                    assert(sauti_aac_mp4_esc_index_count(copy)==baseline&&fragment_hash(copy)==digest);fm.fail=0;
                    assert(sauti_aac_mp4_esc_index_add_moof(copy,pos,data+pos+8u,bytes-8u));
                    sauti_aac_mp4_esc_index_free(copy);assert(!fm.live);
                }
            }
            assert(sauti_aac_mp4_esc_index_add_moof(x,pos,data+pos+8u,bytes-8u));fragments++;
        }
        pos+=bytes;
    }
    assert(x&&fragments);sauti_aac_mp4_esc_index_free(x);assert(!m.live);
}
int main(int argc,char **argv){
    size_t input_bytes,pcm_bytes;uint8_t *data,*raw;unsigned rate,ch,block;size_t frames;
    int seekable_only=0,oom=0,bad_tail=0,nonseek_reject=0,live_bounded=0,nonseek_only=0,fragment_index=0;
    assert(argc>=6&&argc<=9);
    for(int i=6;i<argc;i++){if(!strcmp(argv[i],"--seekable-only"))seekable_only=1;else if(!strcmp(argv[i],"--oom"))oom=1;else if(!strcmp(argv[i],"--bad-tail"))bad_tail=1;else if(!strcmp(argv[i],"--fragment-index"))fragment_index=1;else if(!strcmp(argv[i],"--nonseek-only"))nonseek_only=1;else if(!strcmp(argv[i],"--nonseek-reject"))nonseek_reject=1;else if(!strcmp(argv[i],"--live-bounded"))live_bounded=1;else assert(0);}
    asc_cases();data=slurp(argv[1],&input_bytes);
    if(fragment_index)check_fragment_index(data,input_bytes);
    rate=(unsigned)strtoul(argv[3],NULL,10);ch=(unsigned)strtoul(argv[4],NULL,10);block=(unsigned)strtoul(argv[5],NULL,10);
    assert(ch>=1&&ch<=2&&(block==960||block==1024));
    if(!strcmp(argv[2],"-")){
        Memory m={0};Input s={0};maktabasauti_decoder_t *d=NULL;
        s.data=data;s.size=input_bytes;s.seekable=!nonseek_reject;
        assert(open_input(&s,&m,&d,argv[1],0)!=MAKTABASAUTI_OK&&!d&&!s.closed&&!m.live);
        free(data);return 0;
    }
    raw=slurp(argv[2],&pcm_bytes);assert((pcm_bytes||bad_tail)&&pcm_bytes%(ch*sizeof(float))==0);frames=pcm_bytes/ch/sizeof(float);
    if(seekable_only){
        Memory m={0};Input input={0};maktabasauti_decoder_t *d=NULL;input.data=data;input.size=input_bytes;
        assert(open_input(&input,&m,&d,argv[1],0)!=MAKTABASAUTI_OK&&!d&&!m.live&&!input.closed);
    }
    if(bad_tail){
        check_bad_tail(data,input_bytes,(const float *)raw,frames,ch,argv[1],seekable_only,nonseek_only);free(data);free(raw);return 0;
    }
    for(unsigned mode=0;mode<4;mode++){
        if((seekable_only&&mode==2)||(nonseek_only&&mode!=2))continue;
        Memory m={0};Input s={0};maktabasauti_decoder_t *d=NULL;maktabasauti_stream_info_t info;uint64_t actual=0,tell;
        s.data=data;s.size=input_bytes;s.seekable=mode!=2;s.chunk=mode?5:0;
        assert(open_input(&s,&m,&d,argv[1],mode==3)==MAKTABASAUTI_OK);
        memset(&info,0,sizeof info);info.struct_size=sizeof info;
        assert(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
        assert(info.sample_rate==rate&&info.channels==ch&&!strcmp(info.codec_profile,"BSAC"));
        assert(info.total_frames==frames||(!s.seekable&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH));
        const int vm_stream=(!strcmp(info.container_name,"audiovm")||live_bounded)&&!s.seekable;
        const size_t open_live=m.live;
        if(vm_stream&&input_bytes>140000u)assert(s.pos<input_bytes); /* metadata + one AU, not the entire input */
        s.armed=mode>=2;
        check_read(d,(const float *)raw,frames,ch);
        if(vm_stream)assert(m.live==open_live); /* no AU index or growing audio buffer on live input */
        {float sample[2];size_t got=9;maktabasauti_result_t r;
         do{r=maktabasauti_decoder_read(d,sample,1,MAKTABASAUTI_FORMAT_F32,&got);assert(!got);}while(r==MAKTABASAUTI_E_WOULD_BLOCK);
         assert(r==MAKTABASAUTI_EOF);}
        s.armed=0;
        if(info.flags&MAKTABASAUTI_STREAM_SEEKABLE){
            uint32_t rng=7;
            for(unsigned i=0;i<32;i++){
                uint64_t target;
                if(i<12){static const unsigned boundary[]={0,1,63,64,65,127,128,129,2,3,7,9};target=(uint64_t)boundary[i]*block;if(i&1u)target++;if(target>frames)target=frames;}
                else{rng=rng*1664525u+1013904223u;target=rng%(frames+1u);}
                maktabasauti_result_t seek_result=maktabasauti_decoder_seek(d,target,MAKTABASAUTI_SEEK_EXACT,&actual);
                if(seek_result!=MAKTABASAUTI_OK||actual!=target)fprintf(stderr,"seek mode=%u i=%u target=%llu actual=%llu result=%d\n",mode,i,(unsigned long long)target,(unsigned long long)actual,(int)seek_result);
                assert(seek_result==MAKTABASAUTI_OK&&actual==target);
                size_t want=frames-(size_t)target;if(want>257)want=257;
                check_read(d,(const float *)raw+(size_t)target*ch,want,ch);
            }
            assert(maktabasauti_decoder_tell(d,&tell)==MAKTABASAUTI_OK);
            assert(maktabasauti_decoder_seek(d,frames+1u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE);
            assert(maktabasauti_decoder_tell(d,&actual)==MAKTABASAUTI_OK&&actual==tell);
            if(s.seekable){
                assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
                check_read(d,(const float *)raw,frames<257?frames:257,ch);
            }else assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_E_NOT_SEEKABLE);
        }else{
            assert(maktabasauti_decoder_seek(d,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_NOT_SEEKABLE);
            assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_E_NOT_SEEKABLE);
        }
        maktabasauti_decoder_close(d);assert(!m.live&&s.closed==1);
    }
    if(oom){
        int success=0;
        for(size_t fail=1;fail<256;fail++){
            Memory m={0};Input s={0};maktabasauti_decoder_t *d=NULL;
            s.data=data;s.size=input_bytes;s.seekable=1;m.fail=fail;
            maktabasauti_result_t r=open_input(&s,&m,&d,argv[1],0);
            if(r==MAKTABASAUTI_OK){maktabasauti_decoder_close(d);assert(!m.live&&s.closed==1);if(m.calls<fail){success=1;break;}}
            else assert(!d&&!m.live&&!s.closed);
        }
        assert(success);
    }
    free(data);free(raw);puts("BSAC API: PCM, checkpoints, seek/reset, short reads and WOULD_BLOCK passed");return 0;
}
