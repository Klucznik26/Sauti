/* Optional real-file check of a caller-supplied RMT duration and start line.
 * Music files are supplied externally; this tests EOF, not PCM fidelity. */
#include "maktabasauti/maktabasauti_codec.h"
#include <stdbool.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_rmt_desc;
typedef struct {
    uint8_t *data; size_t size;
    const char *line, *duration, *rate;
} Input;
static void *MAKTABASAUTI_CALL allocate(void *user,size_t size)
{ (void)user; return malloc(size); }
static void MAKTABASAUTI_CALL release(void *user,void *data)
{ (void)user; free(data); }
static maktabasauti_result_t MAKTABASAUTI_CALL map(void *user,maktabasauti_reader_t *reader,
    const uint8_t **data,size_t *size)
{
    Input *input=user; (void)reader; *data=input->data; *size=input->size;
    return MAKTABASAUTI_OK;
}
static const char *MAKTABASAUTI_CALL option(void *user,const char *key)
{
    Input *input=user;
    if (!strcmp(key,"rmt.start_line")) return input->line;
    if (!strcmp(key,"rmt.duration_ms")) return input->duration;
    if (!strcmp(key,"sample_rate")) return input->rate;
    return NULL;
}
int main(int argc,char **argv)
{
    if (argc!=5) {
        fprintf(stderr,"usage: %s file.rmt start_line duration_ms sample_rate\n",argv[0]);
        return 2;
    }
    char *end; errno=0; unsigned long duration=strtoul(argv[3],&end,10);
    if (errno || !*argv[3] || *end || duration>UINT32_MAX) return 2;
    errno=0; unsigned long rate=strtoul(argv[4],&end,10);
    if (errno || !*argv[4] || *end || rate<8000 || rate>192000) return 2;
    uint64_t expected=(uint64_t)duration*rate/1000u;
    FILE *file=fopen(argv[1],"rb");
    if (!file || fseek(file,0,SEEK_END)) return 2;
    long length=ftell(file);
    if (length<=0 || length>8*1024*1024 || fseek(file,0,SEEK_SET)) { fclose(file); return 2; }
    Input input={0}; input.size=(size_t)length; input.line=argv[2]; input.duration=argv[3]; input.rate=argv[4];
    input.data=malloc(input.size);
    if (!input.data) { fclose(file); return 2; }
    bool loaded=fread(input.data,1,input.size,file)==input.size;
    if (fclose(file)) loaded=false;
    if (!loaded) { free(input.data); return 2; }
    maktabasauti_host_t host={0}; host.struct_size=sizeof host; host.user=&input;
    host.alloc=allocate; host.free=release; host.map=map; host.option=option;
    maktabasauti_stream_info_t info; void *state=NULL;
    maktabasauti_result_t result=maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&host,NULL,&info,&state);
    if (result!=MAKTABASAUTI_OK) {
        fprintf(stderr,"open failed: %d\n",(int)result); free(input.data); return 1;
    }
    if ((info.channels!=1 && info.channels!=2) || info.sample_rate!=rate || info.total_frames!=expected) {
        fprintf(stderr,"unexpected stream information\n");
        maktabasauti_rmt_desc.close(state); free(input.data); return 1;
    }
    int16_t pcm[4096*2]; uint64_t total=0; size_t produced;
    do {
        result=maktabasauti_rmt_desc.read(state,pcm,4096,&produced);
        total+=produced;
    } while (result==MAKTABASAUTI_OK && produced);
    bool ok=result==MAKTABASAUTI_EOF && total==expected;
    printf("%s: duration=%s ms, rate=%s, frames=%llu expected=%llu status=%d\n",
        ok ? "PASS" : "FAIL",input.duration,input.rate,(unsigned long long)total,
        (unsigned long long)info.total_frames,(int)result);
    maktabasauti_rmt_desc.close(state); free(input.data);
    return ok ? 0 : 1;
}
