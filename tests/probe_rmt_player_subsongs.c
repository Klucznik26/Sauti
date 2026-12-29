/* Compare the SDL decoder adapter with explicitly selected sequence lines.
 * Arguments: [--profiles | --capture DIR] module.rmt line0 line1 ... (zero-based lines).
 * --mapped-profiles module.rmt FIRST-LAST:line ... uses hex XEX addresses. */
#include "sauti_decoder_rmt.h"
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NDEBUG
#error "RMT player comparisons require assertions"
#endif

/* Capture the actual player path to its declared EOF, without an externally
 * imposed TIME. Each subtrack gets a separate interleaved S16LE file. */
static void capture(SautiDecoder *d,const char *dir,unsigned song) {
    char path[4096];
    int len=snprintf(path,sizeof path,"%s/%u.raw",dir,song);
    assert(len>0 && (size_t)len<sizeof path);
    assert(d->info.sample_rate==48000 && d->info.total_frames>0 &&
           d->info.total_frames<=48000ull*3600);
    FILE *f=fopen(path,"wbx");
    assert(f);
    float samples[1026],tail[1026];
    unsigned channels=d->info.channels;
    assert(channels==1 || channels==2);
    size_t n=0;
    for(uint64_t pos=0;pos<d->info.total_frames;pos+=n){
        uint64_t remaining=d->info.total_frames-pos;
        n=sauti_legacy_decoder_read(d,samples,513);
        assert(n==(remaining<513?remaining:513));
        unsigned char buf[2052];
        for(size_t j=0;j<n*channels;++j){
            float value=samples[j]*32768.0f;
            assert(value>=-32768 && value<=32767 && (int)value==value);
            uint16_t bits=(uint16_t)(int)value;
            buf[2*j]=(unsigned char)bits;
            buf[2*j+1]=(unsigned char)(bits>>8);
        }
        assert(fwrite(buf,2*channels,n,f)==n);
    }
    assert(!fclose(f));
    assert(!sauti_legacy_decoder_read(d,tail,1));
    assert(sauti_legacy_decoder_seek(d,d->info.total_frames-n));
    assert(sauti_legacy_decoder_read(d,tail,513)==n);
    assert(!memcmp(samples,tail,n*channels*sizeof(float)));
    assert(!sauti_legacy_decoder_read(d,tail,1));
    printf("EOF %u %u %llu\n",song,channels,(unsigned long long)d->info.total_frames);
    fflush(stdout);
}

int main(int argc,char **argv) {
    const char *dir=NULL;
    int mapped=argc>=4 && !strcmp(argv[1],"--mapped-profiles");
    int profiles=mapped || (argc>=4 && !strcmp(argv[1],"--profiles"));
    if(profiles){--argc;++argv;}
    else if(argc>=5 && !strcmp(argv[1],"--capture")){dir=argv[2];argc-=2;argv+=2;}
    assert(argc>=3);
    FILE *f=fopen(argv[1],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    long length=ftell(f);
    assert(length>0);
    rewind(f);
    uint8_t *bytes=malloc((size_t)length);
    assert(bytes && fread(bytes,1,(size_t)length,f)==(size_t)length);
    fclose(f);
    SautiDecoder d={0};
    const SautiDecoderOps *ops[]={&sauti_decoder_rmt_ops};

    unsigned count=(unsigned)argc-2,selected=999;
    SautiRmtSong songs[256];
    assert(count<=256 && length>=22);
    unsigned base=bytes[2]+256u*bytes[3];
    if(mapped){
        for(unsigned i=0;i<count;i++){
            unsigned first,last,line;
            char extra;
            assert(sscanf(argv[2+i],"%4x-%4x:%3u%c",&first,&last,&line,&extra)==3);
            assert(first>=base && first+15<=last && last-base+7<=(unsigned long)length && line<=255);
            songs[i]=(SautiRmtSong){first,last,line,0};
        }
        assert(sauti_rmt_open_map(bytes,(size_t)length,songs,count,0,&d));
    }else assert(sauti_legacy_decoder_open(&d,ops,1,bytes,(size_t)length));
    assert(sauti_rmt_subsongs(&d,&selected)==count && selected==0);
    const char *names[]={"default","staggered","staggered-40","staggered-41"};
    const Atari8RmtWriteTiming modes[]={RMT_WRITES_SIMULTANEOUS,RMT_WRITES_STAGGERED,
                                       RMT_WRITES_40,RMT_WRITES_41};
    unsigned total=profiles ? (bytes[13]==1 ? (d.info.channels==1 ? 4u : 3u) : 2u) : 1u;
    for(unsigned p=0;p<total;++p){
        for(unsigned i=0;i<count;++i){
            SautiDecoder next={0};
            assert(sauti_rmt_prepare(&d,i,&next));
            assert(sauti_rmt_subsongs(&next,&selected)==count && selected==i);
            Atari8RmtStream *stream=NULL;
            unsigned line=mapped ? songs[i].line : (unsigned)strtoul(argv[i+2],NULL,10);
            uint8_t *image=bytes;
            size_t size=(size_t)length;
            if(mapped){
                /* Standalone XEX image for the selected member. */
                unsigned first=songs[i].first,last=songs[i].last;
                size=last-first+7;
                image=malloc(size);
                assert(image);
                image[0]=image[1]=255;
                image[2]=(uint8_t)first; image[3]=(uint8_t)(first>>8);
                image[4]=(uint8_t)last; image[5]=(uint8_t)(last>>8);
                memcpy(image+6,bytes+6+(first-base),size-6);
            }
            assert(atari8_rmt_stream_open(&stream,image,size,line,48000,false)==ATARI8_RMT_OK);
            assert(!strcmp(sauti_rmt_profile(&next),names[p]));
            assert(atari8_rmt_stream_set_startup(stream,p!=0,p!=0)==ATARI8_RMT_OK);
            assert(atari8_rmt_stream_set_write_timing(stream,modes[p])==ATARI8_RMT_OK);
            float samples[1024];
            int16_t raw[512][2];
            enum { window=48*512 };
            float reference[window*2];
            size_t frames=next.info.total_frames && next.info.total_frames<window ?
                          (size_t)next.info.total_frames : window;
            for(size_t offset=0;offset<frames;offset+=512){
                size_t got=0,n=sauti_legacy_decoder_read(&next,samples,512);
                assert(n==(frames-offset<512 ? frames-offset : 512));
                memcpy(reference+offset*next.info.channels,samples,n*next.info.channels*sizeof(float));
                assert(atari8_rmt_stream_read(stream,raw,n,&got)==ATARI8_RMT_OK && got==n);
                for(size_t j=0;j<n;++j)
                    for(unsigned c=0;c<next.info.channels;++c)
                        assert(samples[j*next.info.channels+c]==raw[j][c]/32768.0f);
            }
            atari8_rmt_stream_close(stream);
            if(mapped) free(image);
            if(profiles){
                /* Rewind from the end of the window, then jump forward and
                 * back. Cross a 512-frame read boundary with a different size. */
                size_t targets[]={frames>512 ? 511 : frames/2,frames>73 ? frames-73 : 0,0};
                for(unsigned j=0;j<3;j++){
                    size_t pos=targets[j],n=frames-pos<137 ? frames-pos : 137;
                    assert(sauti_legacy_decoder_seek(&next,pos));
                    assert(sauti_legacy_decoder_read(&next,samples,n)==n);
                    assert(!memcmp(samples,reference+pos*next.info.channels,n*next.info.channels*sizeof(float)));
                }
            }
            if(dir){
                assert(sauti_legacy_decoder_seek(&next,0));
                capture(&next,dir,i);
            }
            sauti_legacy_decoder_close(&next);
            if(profiles) printf("SEEK 3 frames %zu\n",frames);
            printf("PASS player subsong %u line %u profile %s\n",i,line,names[p]);
        }
        if(profiles){
            SautiDecoder changed={0};
            assert(sauti_rmt_prepare_next_profile(&d,&changed));
            sauti_legacy_decoder_close(&d);
            d=changed;
        }
    }
    assert(!strcmp(sauti_rmt_profile(&d),"default"));
    sauti_legacy_decoder_close(&d);
    free(bytes);
    return 0;
}
