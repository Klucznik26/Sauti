#include "../src/decoders/retro/atari8/atari8_lzss_custom.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
bool sauti_lzss_custom_match_reference(Atari8LzssCustomMatch *,uint32_t,unsigned,unsigned,unsigned);
static unsigned number(const char *p){char *end;unsigned long n=strtoul(p,&end,10);CHECK(*p&&!*end&&n<1000000);return (unsigned)n;}
static void compare_word(unsigned off,unsigned len,unsigned minimum,uint32_t word)
{
 Atari8LzssCustomMatch a,b,saved;memset(&a,0xa5,sizeof a);memcpy(&b,&a,sizeof b);memcpy(&saved,&a,sizeof a);
 bool x=sauti_lzss_custom_match(&a,word,off,len,minimum),y=sauti_lzss_custom_match_reference(&b,word,off,len,minimum);
 CHECK(x==y);if(x)CHECK(a.position==b.position&&a.length==b.length);
 else CHECK(!memcmp(&a,&saved,sizeof a)&&!memcmp(&b,&saved,sizeof b));
}
static void kernel(void)
{
 uint64_t cases=0;unsigned profiles=0;
 for(unsigned off=0;off<=12;++off)for(unsigned len=2;len<=16;++len){
  Atari8LzssCustomProfile p;if(!atari8_lzss_custom_profile(&p,off,len,1))continue;++profiles;
  for(unsigned m=1;m<=16;++m)for(uint32_t word=0;word<65536u;++word){compare_word(off,len,m,word);++cases;}
 }
 const unsigned bad_min[]={0,1,16,17};const uint32_t words[]={0,255,256,4095,4096,65535,65536,UINT32_MAX};
 for(unsigned off=0;off<=13;++off)for(unsigned len=0;len<=17;++len)for(unsigned m=0;m<4;++m)
 for(unsigned w=0;w<sizeof words/sizeof words[0];++w)compare_word(off,len,bad_min[m],words[w]);
 Atari8LzssCustomMatch out;CHECK(!sauti_lzss_custom_match(NULL,0,8,8,1));
 CHECK(sauti_lzss_custom_match(&out,0,0,16,16)&&out.position==0&&out.length==65551);
 CHECK(sauti_lzss_custom_match(&out,0xfff,12,4,2)&&out.position==4095&&out.length==17);
 CHECK(sauti_lzss_custom_match(&out,0xfff,7,5,2)&&out.position==127&&out.length==33);
 CHECK(sauti_lzss_custom_match(&out,0xff,4,4,2)&&out.position==15&&out.length==17);
 printf("PASS: custom LZSS match kernel: %u configurations, %llu exhaustive word/minimum comparisons plus invalid/spare/NULL/atomic and 65551-byte length boundaries\n",profiles,(unsigned long long)cases);
}
static void maximum(bool legacy)
{
 uint8_t data[32]={255};size_t n=1;
 for(int reg=8;reg>=0;--reg){if(legacy&&!reg)continue;data[n++]=(uint8_t)(reg?reg*7:5);}
 if(legacy){data[n++]=1;data[n++]=5;}else data[n++]=0;
 data[n++]=0;data[n++]=0;
 Atari8LzssCustomProfile p;CHECK(atari8_lzss_custom_profile(&p,0,16,16));
 uint8_t history[11];memset(history,0xa5,sizeof history);Atari8LzssCustom s;uint8_t out[9];
 CHECK(atari8_lzss_custom_open(&s,data,n,65552,&p,legacy,history+1,9)==ATARI8_LZSS16_OK);
 CHECK(atari8_lzss_custom_set_frames(&s,65552)==ATARI8_LZSS16_OK);
 for(unsigned frame=0;frame<65552;++frame){CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_OK);CHECK(out[0]==5);for(unsigned r=1;r<9;++r)CHECK(out[r]==r*7);}
 CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_EOF&&s.frames==65552);
 CHECK(history[0]==0xa5&&history[10]==0xa5);
 CHECK(atari8_lzss_custom_open(&s,data,n,65552,&p,legacy,history+1,9)==ATARI8_LZSS16_OK);
 CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_OK);
 CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_BAD_FORMAT); /* unresolved -e tail */
}
static void errors(void)
{
 Atari8LzssCustomProfile p;CHECK(atari8_lzss_custom_profile(&p,12,4,2));
 uint8_t *history=malloc(9u*p.window),*saved=malloc(9u*p.window);CHECK(history&&saved);memset(history,0xa5,9u*p.window);
 Atari8LzssCustom s,before;memset(&s,0xa5,sizeof s);memcpy(&before,&s,sizeof s);
 uint8_t data[]={0,5,4,3,2,1,7,8,9,5,255,11,12,13,14,15,16,17,18,0,255,255};
 CHECK(atari8_lzss_custom_open(&s,data,9,99,&p,false,history,9u*p.window)==ATARI8_LZSS16_BAD_FORMAT&&!memcmp(&s,&before,sizeof s));
 CHECK(atari8_lzss_custom_open(&s,data,sizeof data,99,&p,false,history,9u*p.window-1u)==ATARI8_LZSS16_BAD_FORMAT&&!memcmp(&s,&before,sizeof s));
 CHECK(atari8_lzss_custom_open(&s,data,sizeof data,99,&p,false,history,9u*p.window)==ATARI8_LZSS16_OK);
 CHECK(atari8_lzss_custom_set_frames(&s,10)==ATARI8_LZSS16_OK);uint8_t out[9],old[9];
 CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_OK);memcpy(saved,history,9u*p.window);memcpy(old,out,9);memcpy(&before,&s,sizeof s);
 CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_BAD_FORMAT&&!memcmp(out,old,9)&&!memcmp(history,saved,9u*p.window));
 before.terminal=ATARI8_LZSS16_BAD_FORMAT;CHECK(!memcmp(&s,&before,sizeof s));
 CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_BAD_FORMAT&&!memcmp(out,old,9));
 free(saved);free(history);
 puts("PASS: custom LZSS transactional history: 65551-byte matches/current+legacy, one-byte history, guards, missing history and atomic prehistory/terminal errors");
}
static uint8_t *file(const char *name,size_t *size)
{
 FILE *f=fopen(name,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&!fseek(f,0,SEEK_SET));
 uint8_t *p=malloc((size_t)n);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
int main(int argc,char **argv)
{
 if(argc==1){kernel();maximum(false);maximum(true);errors();return 0;}
 CHECK(argc==8);Atari8LzssCustomProfile p;CHECK(atari8_lzss_custom_profile(&p,number(argv[3]),number(argv[4]),number(argv[5])));
 bool legacy=!strcmp(argv[6],"legacy"),exact=!strcmp(argv[7],"exact");CHECK(legacy||!strcmp(argv[6],"current"));CHECK(exact||!strcmp(argv[7],"normal"));
 size_t packed_size,raw_size;uint8_t *packed=file(argv[1],&packed_size),*raw=file(argv[2],&raw_size),*history=malloc(9u*p.window);CHECK(history&&raw_size%9==0);
 Atari8LzssCustom s;CHECK(atari8_lzss_custom_open(&s,packed,packed_size,raw_size/9,&p,legacy,history,9u*p.window)==ATARI8_LZSS16_OK);
 if(exact)CHECK(atari8_lzss_custom_set_frames(&s,raw_size/9)==ATARI8_LZSS16_OK);
 uint8_t out[9];for(size_t i=0;i<raw_size/9;++i)CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_OK&&!memcmp(out,raw+9*i,9));
 CHECK(atari8_lzss_custom_next(&s,out)==ATARI8_LZSS16_EOF&&s.frames==raw_size/9);
 printf("PASS: custom registers offset=%u length=%u minimum=%u legacy=%u exact=%u frames=%llu\n",(unsigned)p.offset_bits,(unsigned)p.length_bits,(unsigned)p.min_match,(unsigned)legacy,(unsigned)exact,(unsigned long long)s.frames);
 free(history);free(raw);free(packed);return 0;
}
