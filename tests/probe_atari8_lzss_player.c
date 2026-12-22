/* External unchanged dmsc player measurement. RTC byte ticks release the
 * original polling loop; no claim about real frame or POKEY-write timing. */
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "../src/decoders/retro/atari8/atari8_lzss16.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);return 1;}}while(0)
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static uint8_t regs[9];static unsigned writes;
static void observe(void *context,uint64_t cycle,uint16_t address,uint8_t value){
 (void)context;(void)cycle;if(address>=0xd200&&address<=0xd208){regs[address-0xd200]=value;++writes;}
}
static uint8_t *readall(const char *path,size_t *size){
 FILE *f=fopen(path,"rb");if(!f)return NULL;
 if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long n=ftell(f);if(n<=0||n>65536||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
 uint8_t *p=malloc((size_t)n);if(!p){fclose(f);return NULL;}*size=(size_t)n;
 if(fread(p,1,*size,f)!=*size||fclose(f)){free(p);return NULL;}return p;
}
int main(int argc,char **argv){
 CHECK(argc==9||(argc==10&&!strcmp(argv[9],"--legacy")));bool legacy=argc==10;
 size_t xs,ps,es;uint8_t *x=readall(argv[1],&xs),*packed=readall(argv[2],&ps),*expected=readall(argv[3],&es);CHECK(x&&packed&&expected&&es%9==0);
 unsigned bits=(unsigned)strtoul(argv[4],NULL,10),start=(unsigned)strtoul(argv[5],NULL,16),entry=(unsigned)strtoul(argv[6],NULL,16),delay=(unsigned)strtoul(argv[7],NULL,16),end=(unsigned)strtoul(argv[8],NULL,16);
 Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,false,false,8000,false,NULL,NULL));
 for(size_t at=0;at<xs;){CHECK(xs-at>=2);unsigned first=word(x+at);at+=2;if(first==65535)continue;CHECK(xs-at>=2);unsigned last=word(x+at);at+=2;CHECK(last>=first&&last-first+1<=xs-at);CHECK(atari8_machine_load(m,(uint16_t)first,x+at,last-first+1));at+=last-first+1;}
 m->count_only=true;m->cpu.pc=(uint16_t)start;m->observe_pokey_write=observe;
 Atari8Lzss16 native;CHECK(atari8_lzss16_open_version(&native,packed,ps,es/9,bits,legacy)==ATARI8_LZSS16_OK);
 unsigned frames=0,ticks=0;uint64_t instructions=0;bool initial_entry=true;
 for(;;){
  /* Legacy's first loop entry precedes its first decoded row. Current
   * players have already written all nine initial literals at this point. */
  if(legacy&&initial_entry&&m->cpu.pc==entry){initial_entry=false;}
  else if(m->cpu.pc==entry||m->cpu.pc==end){
   uint8_t row[9];CHECK(frames<es/9&&atari8_lzss16_next(&native,row)==ATARI8_LZSS16_OK);
   if(memcmp(row,regs,9)||memcmp(row,expected+frames*9,9)){
    fprintf(stderr,"row=%u native/external/expected:",frames);for(unsigned i=0;i<9;++i)fprintf(stderr," %02x/%02x/%02x",row[i],regs[i],expected[frames*9+i]);fputc('\n',stderr);CHECK(false);
   }
   ++frames;if(m->cpu.pc==end)break;
  }
  if(m->cpu.pc==delay){++m->ram[20];++ticks;}
  CHECK(++instructions<5000000&&atari8_machine_step(m)==ATARI8_MACHINE_OK);
 }
 uint8_t row[9];CHECK(frames==es/9&&atari8_lzss16_next(&native,row)==ATARI8_LZSS16_EOF);
 printf("PASS: original LZSS%u 6502 player: %u register frames, %u POKEY writes, %u RTC releases, %llu CPU instructions; exact native/original/canonical bytes and common logical EOF\n",bits,frames,writes,ticks,(unsigned long long)instructions);
 free(m);free(x);free(packed);free(expected);return 0;
}
