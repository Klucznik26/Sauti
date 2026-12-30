/* Optional independent ISO BMFF writer for the FDK comparison. */
#include "maktabasauti/maktabasauti.h"
#include <libavformat/avformat.h>

static void check_mux(const Writer *units,unsigned count,const uint8_t asc[4],
                      unsigned hz,unsigned channels,unsigned n,const float *expected,
                      int fragmented){
    AVFormatContext *mux=NULL;
    assert(avformat_alloc_output_context2(&mux,NULL,"mp4",NULL)>=0 && mux);
    AVStream *stream=avformat_new_stream(mux,NULL);
    assert(stream);
    stream->time_base=(AVRational){1,(int)hz};
    AVCodecParameters *par=stream->codecpar;
    par->codec_type=AVMEDIA_TYPE_AUDIO;
    par->codec_id=AV_CODEC_ID_AAC;
    par->sample_rate=hz;
    par->frame_size=n;
    av_channel_layout_default(&par->ch_layout,channels);
    par->extradata=av_mallocz(4+AV_INPUT_BUFFER_PADDING_SIZE);
    assert(par->extradata);
    memcpy(par->extradata,asc,4);
    par->extradata_size=4;
    assert(avio_open_dyn_buf(&mux->pb)>=0);
    AVDictionary *opts=NULL;
    if(fragmented)
        assert(av_dict_set(&opts,"movflags","empty_moov+default_base_moof+frag_custom",0)==0);
    assert(avformat_write_header(mux,&opts)>=0 && !opts);
    assert(stream->time_base.num==1 && stream->time_base.den==(int)hz);
    AVPacket *pkt=av_packet_alloc();
    assert(pkt);
    for(unsigned k=0;k<count;k++){
        if(fragmented && k && k%5==0)assert(av_write_frame(mux,NULL)>=0);
        assert(av_new_packet(pkt,(units[k].pos+7)/8)==0);
        memcpy(pkt->data,units[k].data,pkt->size);
        pkt->pts=pkt->dts=k*n;
        pkt->duration=n;
        pkt->flags=AV_PKT_FLAG_KEY;
        assert(av_write_frame(mux,pkt)>=0);
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    assert(av_write_trailer(mux)>=0);
    uint8_t *file=NULL;
    int size=avio_close_dyn_buf(mux->pb,&file);
    assert(size>0);
    mux->pb=NULL;
    avformat_free_context(mux);

    maktabasauti_open_params_t p={0};
    maktabasauti_decoder_t *d=NULL;
    p.struct_size=sizeof p;
    p.abi_version=MAKTABASAUTI_ABI_VERSION;
    assert(maktabasauti_io_from_memory(file,size,NULL,&p.io)==MAKTABASAUTI_OK);
    assert(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};
    info.struct_size=sizeof info;
    assert(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
    assert(info.channels==channels && info.sample_rate==hz);
    assert(!strcmp(info.codec_profile,"ER Scalable"));
    assert(info.total_frames==count*n);
    for(unsigned pass=0;pass<3;pass++){
        size_t pos=pass==1?(count>14?14:count-1)*n+17:0;
        if(pass==1)assert(maktabasauti_decoder_seek(d,pos,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_OK);
        if(pass==2)assert(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        for(;;){
            size_t got=0;
            float pcm[2*509];
            maktabasauti_result_t r=maktabasauti_decoder_read(d,pcm,509,MAKTABASAUTI_FORMAT_F32,&got);
            assert(got<=509 && pos+got<=count*n);
            assert(!memcmp(pcm,expected+pos*channels,got*channels*sizeof(float)));
            pos+=got;
            if(r==MAKTABASAUTI_EOF)break;
            assert(r==MAKTABASAUTI_OK && got);
        }
        assert(pos==count*n);
        uint64_t actual=0;
        assert(maktabasauti_decoder_seek(d,pos,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==pos);
        assert(maktabasauti_decoder_seek(d,pos+1,MAKTABASAUTI_SEEK_EXACT,NULL)==MAKTABASAUTI_E_OUT_OF_RANGE);
        float last[2];
        size_t got=1;
        assert(maktabasauti_decoder_read(d,last,1,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_EOF && !got);
    }
    maktabasauti_decoder_close(d);
    av_free(file);
}
