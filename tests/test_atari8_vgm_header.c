/* VGM overlapping header bytes are zero, not command bytes or an absent
 * whole word. vgmspec171.txt header-size rule; no reference code imported. */
#include "../src/decoders/retro/atari8/atari8_vgm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void put32(uint8_t *p,uint32_t v)
{for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(i*8));}
static size_t image(uint8_t *p,size_t start,unsigned version,uint32_t clock,bool loop)
{
 static const uint8_t body[]={0xbb,0,71,0xbb,1,0xaf,0x61,17,0,
  0xbb,0,93,0x61,37,0,0xbb,1,0xa7,0x61,41,0,0x66};
 memset(p,0,512);memcpy(p,"Vgm ",4);put32(p+4,(uint32_t)(start+sizeof body-4u));put32(p+8,version);
 put32(p+0x34,(uint32_t)(start-0x34));put32(p+0xb0,clock);put32(p+0x18,95);
 if(loop){put32(p+0x1c,(uint32_t)(start+9u-0x1c));put32(p+0x20,78);}
 memcpy(p+start,body,sizeof body);return start+sizeof body;
}
static void refuse(const uint8_t *p,size_t size,Atari8VgmResult expected)
{
 Atari8VgmInfo info,before;memset(&info,0xa5,sizeof info);before=info;
 CHECK(atari8_vgm_parse(p,size,&info)==expected&&!memcmp(&info,&before,sizeof info));
}
static void validation(void)
{
 const unsigned versions[]={0x161,0x170,0x171};
 const size_t clocks[]={0xb4,0xb8,0xc0,0xc4,0xc8,0xcc,0xd0,0xd8,0xdc,0xe0};unsigned cases=0;
 for(unsigned v=0;v<3;++v)for(unsigned j=0;j<sizeof clocks/sizeof clocks[0];++j)
 for(unsigned bytes=1;bytes<=3;++bytes){
  uint8_t data[512];size_t size=image(data,clocks[j]+bytes,versions[v],1773447,false);Atari8VgmInfo info;
  CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_OK&&info.clock_hz==1773447);++cases;
  for(unsigned k=0;k<bytes;++k){data[clocks[j]+k]=1;refuse(data,size,ATARI8_VGM_UNSUPPORTED);data[clocks[j]+k]=0;++cases;}
  if(versions[v]<0x170||clocks[j]<0xc0)continue;
  size_t base=clocks[j]+bytes;size=image(data,0x180,versions[v],1773447,false);
  put32(data+0xbc,(uint32_t)(base-0xbc));put32(data+base,4);
  CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_OK);++cases;
  for(unsigned k=0;k<bytes;++k){data[clocks[j]+k]=1;refuse(data,size,ATARI8_VGM_UNSUPPORTED);data[clocks[j]+k]=0;++cases;}
 }
 for(unsigned v=0;v<3;++v)for(unsigned bytes=1;bytes<=3;++bytes){
  uint8_t data[512];size_t size=image(data,0xbc+bytes,versions[v],1773447,false);Atari8VgmInfo info;
  CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_OK);++cases;
  /* A partial but nonzero extra-header offset cannot name an object before
   * this data start; missing upper bytes do not erase its low byte. */
  for(unsigned k=0;k<bytes;++k){data[0xbc+k]=4;refuse(data,size,versions[v]<0x170?ATARI8_VGM_UNSUPPORTED:ATARI8_VGM_BAD_FORMAT);data[0xbc+k]=0;++cases;}
 }
 printf("PASS: VGM zero-extended partial fields: %u boundary cases, data/extra-header cuts, other-chip refusal, partial extra pointers and atomic errors\n",cases);
}
static void playback(void)
{
 const unsigned versions[]={0x161,0x170,0x171},clocks[]={1512000,1773447,1789773,0xffffff},rates[]={8000,44100,48000,192000};
 unsigned cases=0;uint64_t total=0;
 for(unsigned v=0;v<3;++v)for(unsigned c=0;c<4;++c)for(unsigned r=0;r<4;++r)for(unsigned mode=0;mode<3;++mode){
  uint8_t full[512],compact[512];size_t a=image(full,256,versions[v],clocks[c],true),b=image(compact,0xb3,versions[v],clocks[c],true);
  Atari8Vgm x,y;CHECK(atari8_vgm_open(&x,full,a,rates[r])==ATARI8_VGM_OK&&atari8_vgm_open(&y,compact,b,rates[r])==ATARI8_VGM_OK);
  CHECK(y.info.clock_hz==clocks[c]&&!y.info.dual_pokey&&y.info.start==0xb3&&x.info.ticks==y.info.ticks&&x.info.loop_ticks==y.info.loop_ticks);
  if(mode==2){CHECK(atari8_vgm_set_infinite(&x)==ATARI8_VGM_OK&&atari8_vgm_set_infinite(&y)==ATARI8_VGM_OK);}
  else CHECK(atari8_vgm_set_loops(&x,mode?2:0)==ATARI8_VGM_OK&&atari8_vgm_set_loops(&y,mode?2:0)==ATARI8_VGM_OK);
  size_t length=mode==2?1024u:(size_t)x.length;CHECK(length&&length<2048);int16_t reference[2048][2],pcm[2];
  for(size_t j=0;j<length;++j){CHECK(atari8_vgm_next(&x,reference[j])==ATARI8_VGM_OK&&atari8_vgm_next(&y,pcm)==ATARI8_VGM_OK);
   CHECK(!memcmp(pcm,reference[j],sizeof pcm)&&!memcmp(&x.core,&y.core,sizeof x.core)&&x.ticks==y.ticks&&x.cycle==y.cycle);}
  if(mode!=2)CHECK(atari8_vgm_next(&y,pcm)==ATARI8_VGM_EOF);
  const size_t targets[]={0,length/2,length-1};for(unsigned k=0;k<3;++k){CHECK(atari8_vgm_seek(&y,targets[k])==ATARI8_VGM_OK);
   CHECK(atari8_vgm_next(&y,pcm)==ATARI8_VGM_OK&&!memcmp(pcm,reference[targets[k]],sizeof pcm));}
  if(mode!=2){CHECK(atari8_vgm_seek(&y,length)==ATARI8_VGM_OK&&atari8_vgm_next(&y,pcm)==ATARI8_VGM_EOF);
   CHECK(atari8_vgm_seek(&y,length+1)==ATARI8_VGM_BAD_FORMAT&&y.position==length);}
  ++cases;total+=length;
 }
 printf("PASS: compact VGM POKEY clock: %u configurations, %llu exact PCM frames; three versions, four clocks/rates, finite/infinite loops, core/timeline, reset/seek/EOF\n",cases,(unsigned long long)total);
}
int main(void){validation();playback();return 0;}
