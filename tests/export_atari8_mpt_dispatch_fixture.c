/* Own active MD1/MD2 fixture; no reference player or music is bundled.
 * C11 fopen("wbx") preserves existing files. Use a new output directory.
 * Eight PLAYs precede STOP and exercise sample ownership/cancellation,
 * MD1 D8/D15 and both MD2 sampler channels with complete 16-slot banks. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "mpt_startup_fixture.h"

static void save(const char *directory,const char *name,const uint8_t *p,size_t n)
{
    char path[4096];
    int length=snprintf(path,sizeof path,"%s/%s",directory,name);
    if(length<0||(size_t)length>=sizeof path){fputs("output path too long\n",stderr);exit(1);}
    FILE *f=fopen(path,"wbx");
    if(!f){perror(path);exit(1);}
    bool ok=fwrite(p,1,n,f)==n;
    if(fclose(f))ok=false;
    if(!ok){perror(path);exit(1);}
    printf("%s: %zu bytes\n",name,n);
}

int main(int argc,char **argv)
{
    if(argc!=2){fprintf(stderr,"usage: %s NEW_DIRECTORY\n",argv[0]);return 2;}
    uint8_t music[4096],bank[8224];
    size_t n=mpt_startup_music(music),b=mpt_md1_fixture_bank(bank,16);
    save(argv[1],"active.md1",music,n);
    save(argv[1],"active.md2",music,n);
    save(argv[1],"active.d8",bank,b);
    save(argv[1],"active.d15",bank,b);
    return 0;
}
