/* Compare sequence- and control-based duration estimates for local modules. */
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Compare the opt-in v1 limit with the SDK's default single cycle.
 * One record per recovered song. Never count an unknown length as zero. */
static bool reported_limits(const uint8_t *data,size_t size,const char *path)
{
    Atari8RmtInfo info;
    Atari8RmtSubsongs songs;
    if (atari8_rmt_parse(data,size,&info)!=ATARI8_RMT_OK || info.version!=1u ||
        atari8_rmt_subsongs_recover(&info,&songs)!=ATARI8_RMT_OK || !songs.count)
        return false;
    for (size_t i=0;i<songs.count;++i) {
        size_t line=songs.start_lines[i];
        Atari8RmtStream *stream=NULL;
        Atari8RmtSongTime time;
        uint64_t before,after;
        if (atari8_rmt_stream_open(&stream,data,size,line,48000,false)!=ATARI8_RMT_OK)
            return false;
        if (atari8_rmt_stream_set_cycle_limit(stream,1,100000)!=ATARI8_RMT_OK ||
            !atari8_rmt_stream_length(stream,&before) ||
            atari8_rmt_song_time(&info,line,&time)!=ATARI8_RMT_OK) {
            atari8_rmt_stream_close(stream);
            return false;
        }
        bool capped=atari8_rmt_stream_try_reported_limit(stream);
        bool known=atari8_rmt_stream_length(stream,&after);
        atari8_rmt_stream_close(stream);
        uint64_t reported=(uint64_t)time.duration_ms*48;
        bool candidate=!time.loops && reported && reported<before;
        if (!known || (capped ? (!candidate || after!=reported) : after!=before)) return false;
        printf("%s %zu %zu %" PRIu64 " %" PRIu64 " %" PRIu64 " %s\n",
               capped?"CAP":candidate?"KEEP":"SAME",i,line,before,after,reported,path);
    }
    return true;
}

static bool probe(const char *path,bool reported)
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
    if (reported) {
        ok=ok && reported_limits(data,(size_t)size,path);
        free(data);
        return ok;
    }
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
    bool reported=argc>1 && !strcmp(argv[1],"--reported");
    int first=reported?2:1;
    if (argc<=first) return 2;
    for (int i=first;i<argc;++i) if (!probe(argv[i],reported)) {
        fprintf(stderr,"Cannot verify length: %s\n",argv[i]);
        ok=false;
    }
    return ok ? 0 : 1;
}
