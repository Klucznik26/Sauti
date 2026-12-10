#include "../src/decoders/retro/atari8/atari8_vgz.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static uint8_t *load(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>=0&&!fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)n+1u);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static void guards(const uint8_t *p,size_t n)
{for(size_t i=0;i<16;i++)CHECK(p[i]==0xa5&&p[16+n+i]==0xa5);}
static void kernel(void)
{
    uint8_t a[ATARI8_VGZ_WORKSPACE+32],b[ATARI8_VGZ_WORKSPACE];
    const size_t cursor[]={0,1,7,255,256,32760,32767},distance[]={1,2,3,7,15,16,31,255,256,257,32767,32768};unsigned cases=0;
    for(size_t c=0;c<7;c++)for(size_t d=0;d<12;d++)for(size_t n=3;n<=258;n++){
        memset(a,0xa5,sizeof a);for(size_t i=0;i<sizeof b;i++)a[16+i]=b[i]=(uint8_t)(i*13u+(i>>8));
        size_t dst=cursor[c],src=(dst-distance[d])&32767u;
        for(size_t i=0;i<n;i++){b[dst]=b[src];dst=(dst+1u)&32767u;src=(src+1u)&32767u;}
        sauti_vgz_match(a+16,cursor[c],distance[d],n);
        CHECK(!memcmp(a+16,b,sizeof b));guards(a,sizeof b);++cases;
    }
    printf("PASS: VGZ overlap kernel: %u distance/length/wrap cases\n",cases);
}
int main(int argc,char **argv)
{
    if(argc==1){kernel();return 0;}CHECK(argc==3);
    size_t n;uint8_t *in=load(argv[1],&n),work[ATARI8_VGZ_WORKSPACE+32];memset(work,0xa5,sizeof work);
    size_t written=SIZE_MAX;Atari8VgzResult r=atari8_vgz_decode(in,n,NULL,0,8u*1024u*1024u,work+16,ATARI8_VGZ_WORKSPACE,&written);
    if(!strcmp(argv[2],"-bad")){CHECK(r!=ATARI8_VGZ_OK&&written==SIZE_MAX);guards(work,ATARI8_VGZ_WORKSPACE);free(in);return 0;}
    size_t expected_size;uint8_t *expected=load(argv[2],&expected_size);
    CHECK(r==ATARI8_VGZ_OK&&written==expected_size);guards(work,ATARI8_VGZ_WORKSPACE);
    uint8_t *out=malloc(expected_size+32u);CHECK(out);memset(out,0xa5,expected_size+32u);written=SIZE_MAX;
    CHECK(atari8_vgz_decode(in,n,out+16,expected_size,expected_size,work+16,ATARI8_VGZ_WORKSPACE,&written)==ATARI8_VGZ_OK);
    CHECK(written==expected_size&&!memcmp(out+16,expected,expected_size));guards(out,expected_size);guards(work,ATARI8_VGZ_WORKSPACE);
    if(expected_size){
        written=SIZE_MAX;out[16+expected_size-1u]=0xa5;
        CHECK(atari8_vgz_decode(in,n,out+16,expected_size-1u,expected_size,work+16,ATARI8_VGZ_WORKSPACE,&written)==ATARI8_VGZ_LIMIT&&written==SIZE_MAX);
        CHECK(out[16+expected_size-1u]==0xa5);
        CHECK(atari8_vgz_decode(in,n,NULL,0,expected_size-1u,work+16,ATARI8_VGZ_WORKSPACE,&written)==ATARI8_VGZ_LIMIT&&written==SIZE_MAX);
    }
    /* A cut may end at a complete gzip-member boundary: then it is a valid
     * prefix. Otherwise no successful length may be published. */
    for(size_t cut=0;cut<n;cut+=n/13u+1u){
        written=SIZE_MAX;r=atari8_vgz_decode(in,cut,out+16,expected_size,expected_size,work+16,ATARI8_VGZ_WORKSPACE,&written);
        if(r==ATARI8_VGZ_OK)CHECK(written<=expected_size&&!memcmp(out+16,expected,written));
        else CHECK(written==SIZE_MAX);
        guards(out,expected_size);guards(work,ATARI8_VGZ_WORKSPACE);
    }
    free(out);free(expected);free(in);return 0;
}
