/* Inspect local modules without starting replay. Arguments are files, not directories. */
#include "../src/decoders/retro/atari8/atari8_rmt.h"
#include <stdio.h>
#include <string.h>

static int inspect(const char *path)
{
    static unsigned char data[8*1024*1024+1];
    FILE *f=fopen(path,"rb");
    if(!f){perror(path);return 1;}
    size_t n=fread(data,1,sizeof data,f);
    int failed=ferror(f);
    if(fclose(f)||failed||n==sizeof data){
        fprintf(stderr,"Unreadable or over 8 MiB: %s\n",path);
        return 1;
    }
    if(n<14 || (memcmp(data+6,"RMT4",4)&&memcmp(data+6,"RMT8",4))){
        printf("other\t%s\n",path);
        return 0;
    }
    if(data[13]!=2){
        printf("header-%u\t%s\n",(unsigned)data[13],path);
        return 0;
    }
    Atari8RmtV2Inspection info;
    Atari8RmtResult r=atari8_rmt_v2_inspect(data,n,&info);
    if(r!=ATARI8_RMT_OK){
        printf("v2-unverified-%d\t%s\n",(int)r,path);
        return 0;
    }
    printf("v2\t%s\n",path);
    size_t offset=0;
    Atari8RmtV2Segment s;
    while((r=atari8_rmt_v2_segment_next(&info,&offset,&s))==ATARI8_RMT_OK)
        printf("%.3s%c\t%zu\t%zu\t%s\n",(const char *)s.type,s.version,
               (size_t)(s.data-data),s.size,path);
    return r!=ATARI8_RMT_EOF;
}

int main(int argc,char **argv)
{
    if(argc<2)return 2;
    int failed=0;
    for(int i=1;i<argc;++i)failed|=inspect(argv[i]);
    return failed;
}
