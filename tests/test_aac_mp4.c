/* AAC w MP4/M4A: demuxer ISO BMFF -> ADTS (sauti_aac_mp4) i adapter aac-native-mp4.  Pliki skladane w pamieci z pudelek; jednostki dostepu to prawdziwe ramki AAC-LC mono (jedno SCE o max_sfb = 0 = cisza),
 * wiec adapter dekoduje je naprawde.  Zgodnosc PCM z FFmpeg na prawdziwych plikach: `make test-aac-mp4-diff`. */
#include "sauti_decoder_aac_native.h"
#include "sauti_aac_mp4.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aac_mp4_fixture.h"
#ifdef TEST_SCALABLE_MKS
#include "maktabasauti/maktabasauti.h"
typedef struct { const Buf *file; size_t pos; unsigned armed,calls,blocked; } LiveSource;
static int64_t MAKTABASAUTI_CALL live_read(void *user,void *out,size_t bytes){
    LiveSource *src=user;
    size_t left=src->file->n-src->pos;
    if(src->armed && left && ++src->calls%2==0){
        src->blocked++;
        return MAKTABASAUTI_E_WOULD_BLOCK;
    }
    if(bytes>left)bytes=left;
    if(bytes>3)bytes=3;
    if(bytes)memcpy(out,src->file->b+src->pos,bytes);
    src->pos+=bytes;
    return (int64_t)bytes;
}
#endif
#include "sauti_aac_scalable.h"
static uint64_t fourth_au(Buf *file,unsigned layer){
    SautiAacMp4Info track={0};
    SautiAacMp4Index *index=sauti_aac_mp4_scalable_index(file->b,file->n,&track);
    uint64_t off;
    uint32_t size;
    assert(index && sauti_aac_mp4_layer_get(index,layer,3,&off,&size));
    sauti_aac_mp4_index_free(index);
    assert(off<=file->n && size>=2 && size<=file->n-off);
    return off;
}

static void trimmed_end(Spec sp,unsigned n,unsigned channels,const float *expected,unsigned tail){
    Buf file;
    const unsigned length=2304;
    sp.elst=1;
    sp.elst_media_time=3*n-length-tail;
    sp.elst_duration=48; /* milliseconds at 48 kHz */
    build(&file,&sp);
    uint64_t off=fourth_au(&file,0);
    file.b[off]|=15;
    file.b[off+1]|=192; /* invalid max_sfb just outside the edit */
    expected+=sp.elst_media_time*channels;
    float pcm[377*2];
    SautiDecoder dec;
    const SautiDecoderOps *const reg[]={&sauti_decoder_aac_mp4_native_ops};
    assert(sauti_legacy_decoder_open(&dec,reg,1,file.b,file.n));
    assert(dec.info.total_frames==length);
    assert(sauti_legacy_decoder_seek(&dec,length));
    assert(!sauti_legacy_decoder_read(&dec,pcm,377));
    assert(sauti_legacy_decoder_seek(&dec,0));
    for(unsigned pos=0;pos<length;){
        size_t got=sauti_legacy_decoder_read(&dec,pcm,377);
        assert(got && got<=377 && pos+got<=length);
        assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
        pos+=got;
    }
    assert(!sauti_legacy_decoder_read(&dec,pcm,377));
    sauti_legacy_decoder_close(&dec);
#ifdef TEST_SCALABLE_MKS
    maktabasauti_open_params_t p={0};
    maktabasauti_decoder_t *d=NULL;
    p.struct_size=sizeof p;
    p.abi_version=MAKTABASAUTI_ABI_VERSION;
    assert(maktabasauti_io_from_memory(file.b,file.n,NULL,&p.io)==MAKTABASAUTI_OK);
    assert(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};
    info.struct_size=sizeof info;
    assert(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK && info.total_frames==length);
    for(unsigned pass=0;pass<2;pass++){
        uint64_t actual;
        size_t got;
        assert(maktabasauti_decoder_seek(d,length,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==length);
        assert(maktabasauti_decoder_seek(d,length+1,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_E_OUT_OF_RANGE);
        assert(maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_EOF && !got);
        unsigned pos=pass?0:length-19;
        if(pass)assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        else assert(maktabasauti_decoder_seek(d,pos,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_OK);
        while(pos<length){
            assert(maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_OK);
            assert(got && got<=377 && pos+got<=length);
            assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
            pos+=got;
        }
        assert(maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_EOF && !got);
    }
    maktabasauti_decoder_close(d);
#endif
}

static void corrupt_middle(Buf *file,unsigned layer,unsigned n,unsigned channels,const float *expected){
    uint64_t off=fourth_au(file,layer);
    uint8_t saved[2];
    memcpy(saved,file->b+off,2);
    /* max_sfb=63 exceeds the long-window band table for this rate. */
    file->b[off]|=layer?252:15;
    file->b[off+1]|=192;
    float pcm[377*2];
    SautiDecoder dec;
    const SautiDecoderOps *const reg[]={&sauti_decoder_aac_mp4_native_ops};
    assert(sauti_legacy_decoder_open(&dec,reg,1,file->b,file->n));
    for(unsigned pass=0;pass<3;pass++){
        size_t pos=pass==1?n+17:pass==2?3*n-19:0;
        if(pass)assert(sauti_legacy_decoder_seek(&dec,pos));
        /* A failed forward seek must preserve the previous read position,
         * including when the last good block is already cached. */
        for(unsigned block=3;block<=4;block++)
            for(unsigned retry=0;retry<2;retry++)
                assert(!sauti_legacy_decoder_seek(&dec,block*n+1));
        while(pos<3*n){
            size_t got=sauti_legacy_decoder_read(&dec,pcm,377);
            assert(got && got<=377 && pos+got<=3*n);
            assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
            pos+=got;
        }
        assert(!sauti_legacy_decoder_read(&dec,pcm,377));
        assert(!sauti_legacy_decoder_read(&dec,pcm,377));
    }
    sauti_legacy_decoder_close(&dec);
#ifdef TEST_SCALABLE_MKS
    maktabasauti_open_params_t p={0};
    maktabasauti_decoder_t *d=NULL;
    p.struct_size=sizeof p;
    p.abi_version=MAKTABASAUTI_ABI_VERSION;
    assert(maktabasauti_io_from_memory(file->b,file->n,NULL,&p.io)==MAKTABASAUTI_OK);
    assert(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
    uint64_t actual;
    for(unsigned pass=0;pass<3;pass++){
        size_t pos=pass==1?n+17:0,got;
        if(pass==1){
            assert(maktabasauti_decoder_seek(d,pos,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
            assert(actual==pos);
        }
        if(pass==2)assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        for(;;){
            maktabasauti_result_t r=maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got);
            assert(got<=377 && pos+got<=3*n);
            assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
            pos+=got;
            if(r==MAKTABASAUTI_E_CORRUPT_DATA)break;
            assert(r==MAKTABASAUTI_OK && got);
        }
        assert(pos==3*n);
        assert(maktabasauti_decoder_tell(d,&actual)==MAKTABASAUTI_OK && actual==pos);
        assert(maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_E_CORRUPT_DATA && !got);
        /* Fail both while decoding the target and while skipping towards it. */
        for(unsigned block=3;block<=4;block++)
            for(unsigned retry=0;retry<2;retry++)
                assert(maktabasauti_decoder_seek(d,block*n+1,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_E_CORRUPT_DATA);
        assert(maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_E_CORRUPT_DATA && !got);
    }
    maktabasauti_decoder_close(d);
#endif
    memcpy(file->b+off,saved,2);
}
#include "aac_tns960_reference.h"
static size_t box_tag(const Buf *f,const char *name){
    for(size_t i=4;i+4<=f->n;i++)if(!memcmp(f->b+i,name,4))return i;
    assert(0);
    return 0;
}
static void store32(uint8_t *p,unsigned n){
    for(int i=3;i>=0;i--){p[i]=(uint8_t)n;n>>=8;}
}
static void stack_fragments(Buf *file,size_t moov,unsigned layers,unsigned n,
                            const unsigned bytes[8],uint8_t packets[8][96]){
    size_t mvex=open_box(file,"mvex");
    for(unsigned i=0;i<layers;i++){
        size_t tx=open_box(file,"trex");
        u32(file,0);u32(file,i+1);u32(file,1);u32(file,n);u32(file,bytes[i]);u32(file,0);
        close_box(file,tx);
    }
    close_box(file,mvex);
    close_box(file,moov);
    SautiAacMp4Info info;
    SautiAacMp4Index *index=sauti_aac_mp4_scalable_index(file->b,file->n,&info);
    assert(index && sauti_aac_mp4_er_stack(index,NULL)==layers);
    for(unsigned f=0;f<3;f++){
        if(f==1){
            size_t gap=open_box(file,"free");
            while(file->n<16384)u8(file,0);
            close_box(file,gap);
        }
        size_t moof=open_box(file,"moof"),mf=open_box(file,"mfhd"),patch[8][2];
        size_t bad[4]={0};
        u32(file,0);u32(file,f+1);close_box(file,mf);
        /* Reverse traf order. Rotate defaults between trex, tfhd and trun. */
        for(unsigned i=layers;i-->0;){
            size_t traf=open_box(file,"traf"),tfhd=open_box(file,"tfhd");
            u32(file,f==0?0x20000:f==1?0x20018:1);
            u32(file,i+1);
            if(f==1){u32(file,n);u32(file,bytes[i]);}
            if(f==2){u32(file,0);u32(file,(unsigned)moof);}
            close_box(file,tfhd);
            size_t dt=open_box(file,"tfdt");
            u32(file,f?0x1000000:0);
            if(f)u32(file,0);
            u32(file,f*2*n);
            if(i==layers-1){
                bad[0]=file->n-1;
                bad[1]=tfhd+15;
                bad[2]=traf+4;
            }
            close_box(file,dt);
            for(unsigned k=0;k<2;k++){
                size_t run=open_box(file,"trun");
                u32(file,f==2?0x301:1);u32(file,1);
                patch[i][k]=file->n;u32(file,0);
                if(f==2){u32(file,n);u32(file,bytes[i]);}
                if(i==layers-1 && k==1)bad[3]=f==2?file->n-5:run+15;
                close_box(file,run);
            }
            close_box(file,traf);
        }
        close_box(file,moof);
        size_t size=file->n-moof-8,mdat=open_box(file,"mdat");
        for(unsigned k=0;k<2;k++)for(unsigned i=0;i<layers;i++){
            store32(file->b+patch[i][k],(unsigned)(file->n-moof));
            raw(file,packets[i]+(f*2+k)*bytes[i],bytes[i]);
        }
        close_box(file,mdat);
        /* A failure on the last logical layer must roll back earlier tracks
         * and the clock. Retry the original fragment on the same index. */
        for(unsigned j=0;j<4;j++){
            uint8_t saved=file->b[bad[j]];
            file->b[bad[j]]=j==1?1:saved^1;
            assert(!sauti_aac_mp4_index_add_moof(index,moof,file->b+moof+8,size));
            assert(sauti_aac_mp4_index_count(index)==2*f);
            for(unsigned i=0;i<layers;i++){
                uint64_t off;uint32_t len;
                assert(!sauti_aac_mp4_layer_get(index,i,2*f,&off,&len));
            }
            file->b[bad[j]]=saved;
        }
        assert(sauti_aac_mp4_index_add_moof(index,moof,file->b+moof+8,size));
        assert(sauti_aac_mp4_index_count(index)==2*f+2);
    }
    sauti_aac_mp4_index_free(index);
}

static void stack_file(Buf *file,Spec sp,unsigned layers){
    Buf track;
    size_t patch[8],start[8],moov=0;
    uint8_t packets[8][96]={0};
    unsigned bytes[8];
    sp.sc_er=1;
    for(unsigned i=0;i<layers;i++){
        /* A pair of equal contributions, then successive powers of two.
         * The exact sum is the original book 1 spectrum for every depth. */
        unsigned shift=4*(layers-(i?i:1));
        sp.sc_vcb11=i&1;
        bytes[i]=0;
        for(unsigned k=0;k<sp.samples;k++){
            uint8_t *dst=packets[i]+k*bytes[i];
            unsigned pos=0;
            if(!i)emit_bits(dst,&pos,0,4);
            emit_bits(dst,&pos,1,6);
            if(sp.channel_config==2)emit_bits(dst,&pos,0,2);
            for(unsigned c=0;c<sp.channel_config;c++){
                if(!i)emit_bits(dst,&pos,0,2);
                emit_bits(dst,&pos,(c?88:100+k)-shift,8);
                emit_bits(dst,&pos,1,sp.sc_vcb11?5:4);
                emit_bits(dst,&pos,1,5);
                emit_bits(dst,&pos,0,1);
                emit_bits(dst,&pos,0x7f8,11);
            }
            bytes[i]=(pos+7)/8;
        }
        sp.sc_au=packets[i];sp.sc_size=bytes[i];sp.sc_track=i+1;
        build(&track,&sp);
        size_t begin=box_tag(&track,"trak")-4,end=box_tag(&track,sp.frag?"mvex":"mdat")-4;
        if(!i){
            file->n=0;
            raw(file,track.b,begin);
            moov=box_tag(file,"moov")-4;
        }
        patch[i]=file->n+box_tag(&track,"stco")+12-begin;
        start[i]=file->n;
        raw(file,track.b+begin,end-begin);
    }
    if(sp.frag){
        stack_fragments(file,moov,layers,sp.frame960?960:1024,bytes,packets);
        return;
    }
    close_box(file,moov);
    size_t mdat=open_box(file,"mdat");
    for(unsigned i=layers;i-->0;){
        store32(file->b+patch[i],(unsigned)file->n);
        raw(file,packets[i],bytes[i]*sp.samples);
    }
    close_box(file,mdat);
    SautiAacMp4Info info;
    SautiAacMp4Index *index=sauti_aac_mp4_scalable_index(file->b,file->n,&info);
    assert(index && sauti_aac_mp4_er_stack(index,NULL)==layers);
    sauti_aac_mp4_index_free(index);
    /* Damage the last dependency, ID, decode time, and layer number. */
    size_t last=start[layers-1];
    size_t fields[]={box_tag(&track,"dpnd")+7,box_tag(&track,"tkhd")+19,
                     box_tag(&track,"stts")+19,box_tag(&track,"esds")+32};
    for(unsigned j=0;j<4;j++){
        size_t at=last+fields[j]-(box_tag(&track,"trak")-4);
        uint8_t saved=file->b[at];
        if(j==3)assert((saved>>5)==layers-1);
        file->b[at]=j==3?(saved^32):j==1?1:j==0?layers:(saved^1);
        assert(!sauti_aac_mp4_scalable_index(file->b,file->n,&info));
#ifdef TEST_SCALABLE_MKS
        maktabasauti_open_params_t p={0};
        maktabasauti_decoder_t *d=NULL;
        p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
        assert(maktabasauti_io_from_memory(file->b,file->n,NULL,&p.io)==MAKTABASAUTI_OK);
        assert(maktabasauti_decoder_open(&p,&d)!=MAKTABASAUTI_OK && !d);
        p.io.close(p.io.user);
#endif
        file->b[at]=saved;
    }
}

#ifdef TEST_SCALABLE_MKS
static void stack_live_errors(Buf *file,unsigned n,unsigned channels,const float *expected){
    /* Target the last fragment, beyond the SDK's initial probe. */
    size_t dt=0;
    for(size_t i=16384;i+4<file->n;i++)if(!memcmp(file->b+i,"tfdt",4))dt=i;
    assert(dt && dt+16<file->n);
    for(unsigned corrupt=0;corrupt<2;corrupt++){
        if(corrupt)file->b[dt+15]^=1;
        else file->n--;
        LiveSource src={.file=file};
        maktabasauti_open_params_t p={0};
        maktabasauti_decoder_t *d=NULL;
        p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
        p.io.struct_size=sizeof p.io;p.io.user=&src;p.io.read=live_read;
        assert(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
        src.armed=1;
        unsigned limit=(corrupt?4:5)*n;
        size_t pos=0;
        for(unsigned tries=0;;tries++){
            assert(tries<1000);
            float pcm[377*2];
            size_t got=0;
            maktabasauti_result_t r=maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got);
            assert(got<=377 && pos+got<=limit);
            assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
            pos+=got;
            if(r==MAKTABASAUTI_E_WOULD_BLOCK)continue;
            if(r==MAKTABASAUTI_OK){assert(got);continue;}
            assert(r==(corrupt?MAKTABASAUTI_E_CORRUPT_DATA:MAKTABASAUTI_E_TRUNCATED));
            break;
        }
        assert(pos==limit && src.blocked);
        maktabasauti_decoder_close(d);
        if(corrupt)file->b[dt+15]^=1;
        else file->n++;
    }
}
#endif

static void scalable_mp4(unsigned channels, unsigned short_frame, unsigned mode, int iso, unsigned er,unsigned layers) {
    Spec sp={0};
    Buf f;
    uint8_t units[60];
    sp.samples=6; sp.rate_index=3; sp.channel_config=channels; sp.frame960=short_frame;
    if(mode){sp.frag=3;sp.frag_variant=mode-1;sp.live_gap=1;}
    unsigned hz=48000;
    if(iso>=0){
        assert(iso<3 && short_frame);
        hz=44100;
        sp.rate_index=4;
        sp.samples=2;
        if(mode)sp.frag=2;
        sp.sc_size=channels==1?8:14;
        for(unsigned k=0;k<2;k++)memcpy(units+k*sp.sc_size,tns_payload[iso],sp.sc_size);
        sp.sc_au=units;
    }else scalable_units(&sp,units,sizeof units);
    uint8_t repacked[6*24]={0};
    unsigned original_size=sp.sc_size;
    sp.sc_er=er!=0;
    sp.sc_vcb11=er && !(er&1); sp.sc_rvlc=er && er<=8 && ((er-1)&2);
    sp.sc_ep1=er>=9; sp.sc_hcr=sp.sc_ep1?er>=11:er>=5;
    if(er){
        sp.sc_size=er_units(&sp,repacked,iso>=0);
        sp.sc_au=repacked;
    }
    if(sp.sc_ep1){
        SautiAacMp4Info track={0};
        sp.sc_dependency=1;
        build(&f,&sp);
        assert(!sauti_aac_mp4_scalable_index(f.b,f.n,&track));
        sp.sc_dependency=0;
    }
    build(&f,&sp);
    if(sp.sc_ep1){
        SautiAacMp4Info track={0};
        SautiAacMp4Index *index=sauti_aac_mp4_scalable_index(f.b,f.n,&track);
        assert(index && track.aot==20 && track.ep_config==1);
        sauti_aac_mp4_index_free(index);
    }
    if(layers)stack_file(&f,sp,layers);
    Spec encoded=sp;
    sp.sc_size=original_size;
    sp.sc_au=units;
#ifdef TEST_SCALABLE_MKS
    maktabasauti_open_params_t p={0};
    maktabasauti_decoder_t *d=NULL;
    p.struct_size=sizeof p; p.abi_version=MAKTABASAUTI_ABI_VERSION;
    assert(maktabasauti_io_from_memory(f.b,f.n,NULL,&p.io)==MAKTABASAUTI_OK);
    assert(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};
    info.struct_size=sizeof info;
    assert(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
    assert(info.channels==channels && info.sample_rate==hz);
    assert(!strcmp(info.codec_profile,er?"ER Scalable":"Scalable"));
#endif
    SautiAacScalableState st;
    SautiAacScalableConfig cfg={sp.rate_index,channels,short_frame,19};
    assert(sauti_aac_scalable_init(&st,channels,sp.rate_index,0));
    unsigned n=short_frame?960:1024;
    float expected[6*2048], planar[2048], pcm[2*377];
    for(unsigned k=0;k<sp.samples;k++){
        assert(sauti_aac_scalable_decode(&st,sp.sc_au+k*sp.sc_size,sp.sc_size,&cfg,planar,NULL)==1);
        for(unsigned i=0;i<n;i++)for(unsigned c=0;c<channels;c++)
            expected[(k*n+i)*channels+c]=planar[c*n+i];
    }
    if(iso>=0){
        FILE *input=fopen(tns_files[iso],"rb");
        assert(input);
        for(unsigned k=0;k<sp.samples;k++){
            double signal=0,error=0;
            for(unsigned c=0;c<channels;c++)for(unsigned i=0;i<n;i++){
                double ref=reference_f32le(input)/32768.0;
                double diff=expected[(k*n+i)*channels+c]-ref;
                assert(fabs(diff)<=2e-14);
                signal+=ref*ref;
                error+=diff*diff;
            }
            assert(signal>0 && error<=signal*1e-13);
        }
        assert(fgetc(input)==EOF && !ferror(input));
        assert(fclose(input)==0);
    }
    assert(expected[0]!=0 && (channels==1 || expected[0]!=expected[1]));
    SautiDecoder dec;
    const SautiDecoderOps *const reg[]={&sauti_decoder_aac_mp4_native_ops};
    assert(sauti_legacy_decoder_open(&dec,reg,1,f.b,f.n));
    assert(dec.info.total_frames==sp.samples*n && dec.info.channels==channels && dec.info.sample_rate==hz);
    for(unsigned pass=0;pass<2;pass++){
        size_t pos=pass?n-19:0;
        if(pass)assert(sauti_legacy_decoder_seek(&dec,pos));
        size_t got;
        while((got=sauti_legacy_decoder_read(&dec,pcm,377))!=0){
            assert(pos+got<=sp.samples*n);
            assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
            pos+=got;
        }
        assert(pos==sp.samples*n);
    }
    sauti_legacy_decoder_close(&dec);
    assert(!sauti_legacy_decoder_open(&dec,reg,1,f.b,f.n-1));
#ifdef TEST_SCALABLE_MKS
    LiveSource src={.file=&f};
    unsigned retries=0;
    for(unsigned pass=0;pass<4;pass++){
        size_t pos=pass==1?n-19:0;
        if(pass==2)assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        if(pass==3){
            maktabasauti_decoder_close(d);
            d=NULL;
            memset(&p.io,0,sizeof p.io);
            p.io.struct_size=sizeof p.io;p.io.user=&src;p.io.read=live_read;
            if(layers && !mode){
                assert(maktabasauti_decoder_open(&p,&d)!=MAKTABASAUTI_OK && !d);
                break;
            }
            assert(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
            assert(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
            if(mode)assert(src.pos<f.n);
            src.armed=1;
            assert(!(info.flags&MAKTABASAUTI_STREAM_SEEKABLE));
            assert(maktabasauti_decoder_seek(d,n,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_E_NOT_SEEKABLE);
        }
        if(pass==1)assert(maktabasauti_decoder_seek(d,pos,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_OK);
        for(;;){
            size_t got=0;
            maktabasauti_result_t r=maktabasauti_decoder_read(d,pcm,377,MAKTABASAUTI_FORMAT_F32,&got);
            assert(got<=377 && pos+got<=sp.samples*n);
            assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
            pos+=got;
            if(r==MAKTABASAUTI_E_WOULD_BLOCK){
                assert(pass==3 && ++retries<1000);
                continue;
            }
            if(r==MAKTABASAUTI_EOF)break;
            assert(r==MAKTABASAUTI_OK && got);
        }
        assert(pos==sp.samples*n);
    }
    if(mode)assert(src.blocked && retries && src.pos==f.n);
    if(d)maktabasauti_decoder_close(d);
    if(layers && mode)stack_live_errors(&f,n,channels,expected);
#endif
    if(layers){
        corrupt_middle(&f,layers-1,n,channels,expected);
        printf("PASS ER stack %u layers %u channels %u samples %s\n",layers,channels,n,mode?"fMP4":"MP4");
        return;
    }
    if(iso<0){
        /* End on an AU boundary, one frame before it, or inside AU 3. */
        trimmed_end(encoded,n,channels,expected,0);
        trimmed_end(encoded,n,channels,expected,1);
        trimmed_end(encoded,n,channels,expected,n/2);
        corrupt_middle(&f,0,n,channels,expected);
    }
    if(er){
        /* Refuse unsupported tools, epConfig and nonzero ASC padding. */
        size_t i=0;
        while(i+6<=f.n && !(f.b[i]==5 && f.b[i+1]==4 && (f.b[i+2]>>3)==20))i++;
        assert(i+6<=f.n);
        for(unsigned bit=16;bit<32;bit++){
            if(bit==24 && !sp.sc_rvlc)continue;
            if(bit>=19 && bit<=21 && !(bit==20 && sp.sc_ep1))continue; /* VCB11, RVLC, HCR */
            uint8_t *byte=f.b+i+2+bit/8;
            *byte^=(uint8_t)(128u>>(bit%8));
            SautiAacMp4Info rejected;
            assert(!sauti_aac_mp4_scalable_index(f.b,f.n,&rejected));
            *byte^=(uint8_t)(128u>>(bit%8));
        }
    }
    if(sp.sc_vcb11){
        SautiAacMp4Info track={0};
        SautiAacMp4Index *index=sauti_aac_mp4_scalable_index(f.b,f.n,&track);
        uint64_t off;
        uint32_t size;
        assert(index && sauti_aac_mp4_index_get(index,0,&off,&size));
        sauti_aac_mp4_index_free(index);
        assert(off<=f.n && size<=f.n-off && size>=4);
        /* Replace the first five-bit section book with reserved book 12. */
        unsigned start=channels==1?20:22;
        for(unsigned j=0;j<5;j++){
            unsigned bit=start+j;
            uint8_t mask=(uint8_t)(128u>>(bit%8));
            uint8_t *byte=f.b+off+bit/8;
            if(12u&(16u>>j))*byte|=mask;
            else *byte&=(uint8_t)~mask;
        }
        assert(!sauti_legacy_decoder_open(&dec,reg,1,f.b,f.n));
#ifdef TEST_SCALABLE_MKS
        d=NULL;
        memset(&p.io,0,sizeof p.io);
        assert(maktabasauti_io_from_memory(f.b,f.n,NULL,&p.io)==MAKTABASAUTI_OK);
        assert(maktabasauti_decoder_open(&p,&d)!=MAKTABASAUTI_OK && !d);
        p.io.close(p.io.user);
#endif
    }
    printf("PASS %sScalable MP4 %u channels %u samples per AU, mode %u, ISO case %d, PCM and seek\n",sc_name(er),channels,n,mode,iso);
}
int main(void){
    for(unsigned layers=2;layers<=8;layers++)for(unsigned ch=1;ch<=2;ch++)for(unsigned flag=0;flag<=1;flag++)
        for(unsigned mode=0;mode<2;mode++)scalable_mp4(ch,flag,mode,-1,1,layers);
    for(unsigned er=0;er<13;er++){
        for(unsigned ch=1;ch<=2;ch++)for(unsigned flag=0;flag<=1;flag++)
            for(unsigned mode=0;mode<4;mode++)scalable_mp4(ch,flag,mode,-1,er,0);
        for(int iso=0;iso<3;iso++)for(unsigned mode=0;mode<4;mode++)
            scalable_mp4(iso?2:1,1,mode,iso,er,0);
    }
    static Buf f;Spec sp;uint8_t *adts=NULL;size_t al=0;SautiAacMp4Info info;
    memset(&sp,0,sizeof sp);sp.samples=5;sp.rate_index=3;sp.channel_config=1;
    /* poprawny plik: naglowki ADTS i tresc jednostek */
    build(&f,&sp);
    assert(sauti_aac_mp4_probe(f.b,f.n) && !sauti_aac_mp4_probe(f.b,8) && !sauti_aac_mp4_probe(NULL,100));
    assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1);
    assert(al==5u*(7u+4u) && info.aot==2 && info.rate_index==3 && info.sample_rate==48000 && info.channel_config==1 && info.sample_count==5 && info.skip_samples==0 && info.duration_samples==0);
    for(unsigned i=0;i<5;i++){
        const uint8_t *h=adts+i*11u;
        assert(h[0]==0xff && h[1]==0xf1 && (h[2]&0xc0)==0x40 && ((h[2]>>2)&15u)==3u && (((h[2]&1u)<<2)|(h[3]>>6))==1u);
        assert((((h[3]&3u)<<11)|(h[4]<<3)|(h[5]>>5))==11u);
        uint8_t au[4];make_au(au);assert(memcmp(h+7,au,4)==0);
    }
    free(adts);
    /* lista edycji (v0): pominiecie 1024 i dlugosc 3000 ms * 48 = 144000 > dostepne, wiec dlugosc 2000 ms = 96000 */
    sp.elst=1;sp.elst_media_time=1024;sp.elst_duration=2000;
    build(&f,&sp);adts=NULL;
    assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1 && info.skip_samples==1024 && info.duration_samples==96000);free(adts);
    /* adapter: dekoduje (cisza), przycina: 5 AU = 5120, skip 1024, edycja 3000 ms... */
    sp.elst_duration=60;                                  /* 60 ms = 2880 probek */
    build(&f,&sp);
    {   SautiDecoder dec;const SautiDecoderOps *const reg[]={&sauti_decoder_aac_mp4_native_ops};
        assert(sauti_legacy_decoder_open(&dec,reg,1,f.b,f.n));
        assert(dec.info.channels==1 && dec.info.sample_rate==48000 && dec.info.total_frames==2880);
        static float pcm[8192];size_t got=0,all=0;
        while((got=sauti_legacy_decoder_read(&dec,pcm,1000))>0){for(size_t i=0;i<got;i++)assert(pcm[i]==0.0f);all+=got;}
        assert(all==2880);
        assert(sauti_legacy_decoder_seek(&dec,100)&&sauti_legacy_decoder_read(&dec,pcm,5000)==2780);
        assert(!sauti_legacy_decoder_seek(&dec,2881) && sauti_legacy_decoder_seek(&dec,2880) && sauti_legacy_decoder_read(&dec,pcm,10)==0);
        sauti_legacy_decoder_close(&dec);
    }
    /* iTunSMPB bez listy edycji: wartosci w probkach rdzenia, adapter skaluje (tu LC: 1:1).  5 AU = 5120 probek; priming 0x400 = 1024, dlugosc 0xBB8 = 3000. */
    {   Spec g=sp;g.elst=0;g.smpb=" 00000000 00000400 00000100 0000000000000BB8 00000000 00000000";
        build(&f,&g);adts=NULL;
        assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1 && info.gapless==1u && info.gapless_priming==1024u && info.gapless_samples==3000u &&
               info.skip_samples==0u && info.duration_samples==0u);free(adts);
        SautiDecoder dec;const SautiDecoderOps *const reg[]={&sauti_decoder_aac_mp4_native_ops};
        assert(sauti_legacy_decoder_open(&dec,reg,1,f.b,f.n));
        assert(dec.info.total_frames==3000);
        static float pcm[8192];size_t got=0,all=0;
        while((got=sauti_legacy_decoder_read(&dec,pcm,1000))>0)all+=got;
        assert(all==3000);
        sauti_legacy_decoder_close(&dec);
        /* a lista edycji ma pierwszenstwo (dotychczasowe zachowanie, zwalidowane na korpusie): iTunSMPB jest wtedy ignorowany */
        g.elst=1;g.elst_media_time=1024;g.elst_duration=60;
        build(&f,&g);adts=NULL;
        assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1 && info.gapless==0u && info.skip_samples==1024u);free(adts);
        /* nieprawdopodobny priming (> 2^20) albo uszkodzony tekst: ignorowane, bez ciecia dzwieku */
        g.elst=0;g.smpb=" 00000000 7FFFFFFF 00000100 0000000000000BB8";
        build(&f,&g);adts=NULL;
        assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1 && info.gapless==0u);free(adts);
        g.smpb=" 00000000 zzzz 00000100";
        build(&f,&g);adts=NULL;
        assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1 && info.gapless==0u);free(adts);
    }
    /* odrzucenia: kazde daje 0 / NULL bez efektow ubocznych */
    Spec bad;
    bad=sp;bad.codec_alac=1;build(&f,&bad);assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==0 && adts==NULL);
    bad=sp;bad.drop_stco=1;build(&f,&bad);assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==0);
    bad=sp;bad.big_au=1;bad.samples=1;build(&f,&bad);assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==0);          /* AU 9000 B > 8184 */
    bad=sp;bad.stsz_truncated=1;build(&f,&bad);assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==0);   /* tabela krotsza niz liczba */
    bad=sp;bad.stco_far=1;build(&f,&bad);assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==0);         /* offset poza plikiem */
    bad=sp;bad.rate_index=15;build(&f,&bad);assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==0);      /* jawna czestotliwosc: nie w ADTS */
    build(&f,&sp);
    for(size_t cut=8;cut<f.n;cut+=37){assert(sauti_aac_mp4_to_adts(f.b,cut,&adts,&al,&info)==0||adts);free(adts);adts=NULL;}   /* uciecia: bez awarii (ASan) */
    memset(&f.b[4],'x',4);assert(!sauti_aac_mp4_probe(f.b,f.n));
    { SautiDecoder dec;const SautiDecoderOps *const reg[]={&sauti_decoder_aac_mp4_native_ops};
      assert(!sauti_legacy_decoder_open(&dec,reg,1,f.b,f.n)); }
    /* fragmentowany MP4 (moov bez probek + moof/traf/trun): trzy sposoby opisu rozmiarow i podstawy offsetow, kilka fragmentow */
    for(unsigned variant=0;variant<3u;variant++){
        Spec g;memset(&g,0,sizeof g);g.samples=6;g.rate_index=3;g.channel_config=1;g.frag=3;g.frag_variant=variant;
        build(&f,&g);adts=NULL;
        assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1 && info.sample_count==6u && al==6u*11u);
        for(unsigned i=0;i<6;i++){uint8_t au[4];make_au(au);assert(memcmp(adts+i*11u+7u,au,4)==0);}
        free(adts);
        SautiDecoder dec;const SautiDecoderOps *const reg[]={&sauti_decoder_aac_mp4_native_ops};
        assert(sauti_legacy_decoder_open(&dec,reg,1,f.b,f.n)&&dec.info.total_frames==6u*1024u);
        sauti_legacy_decoder_close(&dec);
        /* ucieta koncowka (ostatni fragment niepelny): kompletne fragmenty zostaja, jak w odtwarzaczach; 6 AU w 3 fragmentach po 2 */
        Buf cut=f;cut.n=f.n-30u;
        adts=NULL;assert(sauti_aac_mp4_to_adts(cut.b,cut.n,&adts,&al,&info)==1 && info.sample_count==4u && al==4u*11u);free(adts);
        /* data_offset wskazujacy poza plik: odrzucenie calego pliku (zadnego odczytu poza buforem) */
        Buf bad=f;
        for(size_t at=12u;at+8u<bad.n;at++)
            if(memcmp(bad.b+at,"trun",4)==0){const size_t o=at+4u+8u;bad.b[o]=0x7f;bad.b[o+1]=0xff;bad.b[o+2]=0xff;bad.b[o+3]=0xf0;if(variant==0u)break;}
        adts=NULL;assert(sauti_aac_mp4_to_adts(bad.b,bad.n,&adts,&al,&info)==0);
    }
    /* zwarte rozmiary (stz2: 4, 8, 16 bitow), esds w pudelku wave (QuickTime), ASC z rozszerzeniem SBR (Nero): ten sam wynik co zwykly plik */
    for(unsigned variant=0;variant<5;variant++){
        Spec g;memset(&g,0,sizeof g);g.samples=6;g.rate_index=3;g.channel_config=1;
        if(variant<3)g.stz2=variant==0?4u:variant==1?8u:16u;
        if(variant==3)g.qt_wave=1;
        if(variant==4){g.asc_ext=1;g.rate_index=6;}
        build(&f,&g);adts=NULL;
        assert(sauti_aac_mp4_to_adts(f.b,f.n,&adts,&al,&info)==1&&info.sample_count==6u&&al==(variant==0?3u*11u+3u*12u:6u*11u));
        const unsigned ri=variant==4?6u:3u;
        for(unsigned i=0,at=0;i<6;i++){uint8_t au[4];make_au(au);const uint8_t *h=adts+at;assert(((h[2]>>2)&15u)==ri&&memcmp(h+7,au,4)==0);at+=(variant==0&&(i&1u))?12u:11u;}
        if(variant==4)assert(info.aot==2u&&info.sample_rate==24000u);
        free(adts);
    }
    puts("PASS AAC MP4: demuxer ISO BMFF -> ADTS, lista edycji, adapter (dekodowanie, przyciecie, seek), odrzucenia");
    return 0;
}
