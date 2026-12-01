/* Compare sequence- and control-based duration estimates for local modules. */
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static bool probe(const char *path)
{
    FILE *f=fopen(path,"rb");
    if (!f) return false;
    if (fseek(f,0,SEEK_END)) { fclose(f); return false; }
    long size=ftell(f);
    if (size<=0 || size>8*1024*1024 || fseek(f,0,SEEK_SET)) { fclose(f); return false; }
    uint8_t *data=malloc((size_t)size);
    if (!data) { fclose(f); return false; }
    bool ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if (fclose(f)) ok=false;
    Atari8RmtInfo info;
    Atari8RmtStream *stream=NULL;
    Atari8RmtResult sequence=ATARI8_RMT_BAD_FORMAT, control=ATARI8_RMT_BAD_FORMAT;
    uint64_t a=0,b=0;
    if (ok && atari8_rmt_parse(data,(size_t)size,&info)==ATARI8_RMT_OK &&
        atari8_rmt_stream_open(&stream,data,(size_t)size,atari8_rmt_default_line(&info),48000,info.metadata_ntsc)==ATARI8_RMT_OK) {
        sequence=atari8_rmt_stream_set_cycle_limit(stream,1,100000);
        if (sequence==ATARI8_RMT_OK) ok=atari8_rmt_stream_length(stream,&a);
        control=atari8_rmt_stream_set_control_cycle_limit(stream,1,1000000);
        if (control==ATARI8_RMT_OK) ok=atari8_rmt_stream_length(stream,&b) && ok;
    } else ok=false;
    printf("%d %d %" PRIu64 " %" PRIu64 " %s\n",(int)sequence,(int)control,a,b,path);
    atari8_rmt_stream_close(stream);
    free(data);
    return ok;
}

int main(int argc, char **argv)
{
    bool ok=true;
    if (argc<2) return 2;
    for (int i=1;i<argc;++i) if (!probe(argv[i])) ok=false;
    return ok ? 0 : 1;
}
