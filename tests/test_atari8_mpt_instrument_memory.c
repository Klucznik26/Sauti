/* Explicit immutable external instrument views; no repair of module bytes. */
#include "../src/decoders/retro/atari8/atari8_mpt.h"
#include "mpt_sequence_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void reject(const uint8_t *p,size_t size,const Atari8MptInstrumentMemory *memory,Atari8MptResult expected)
{
 Atari8Mpt out,before;memset(&out,0xa5,sizeof out);before=out;
 CHECK(atari8_mpt_parse_instruments(p,size,ATARI8_MPT_MPT,memory,&out)==expected&&!memcmp(&out,&before,sizeof out));
}
int main(void)
{
 uint8_t p[4096],saved[4096],storage[256];
 const uint8_t notes[]={0x40,6};const uint8_t *patterns[]={notes,notes,notes,notes};
 const size_t sizes[]={2,2,2,2};const uint8_t tracks[4][8]={{0,0,254,0},{1,0,254,0},{2,0,254,0},{3,0,254,0}};
 size_t size=mpt_sequence_fixture(p,patterns,sizes,tracks,1,2);
 Atari8Mpt original,m;CHECK(atari8_mpt_parse(p,size,ATARI8_MPT_MPT,&original)==ATARI8_MPT_OK);
 CHECK(atari8_mpt_parse_instruments(p,size,ATARI8_MPT_MPT,NULL,&m)==ATARI8_MPT_OK&&!memcmp(&m,&original,sizeof m));
 size_t legacy=original.size-(size_t)(original.instruments[0].data-original.data);
 CHECK(atari8_mpt_instrument_available(&original,0)==legacy&&atari8_mpt_instrument_available(&original,32)==0);
 /* Keep an internal alias so removing instrument 0's internal pointer does
  * not change the layout boundary between track 3 and object data. */
 mpt_put16(p+8,original.instruments[0].address);
 for(unsigned i=0;i<sizeof storage;++i)storage[i]=(uint8_t)(i*17u+3u);
 unsigned cases=0;const unsigned addresses[]={0x200,0x9000,0x90f1,0xffd0};
 for(unsigned a=0;a<4;++a)for(unsigned variant=0;variant<2;++variant){
  mpt_put16(p+6,addresses[a]);memcpy(saved,p,size);
  Atari8MptInstrumentMemory memory={storage,48,(uint16_t)addresses[a]};
  CHECK(atari8_mpt_parse(p,size,(Atari8MptVariant)variant,&m)==ATARI8_MPT_BAD_FORMAT);
  CHECK(atari8_mpt_parse_instruments(p,size,(Atari8MptVariant)variant,&memory,&m)==ATARI8_MPT_OK);
  CHECK(m.instruments[0].data==storage&&m.instruments[0].address==addresses[a]&&m.instruments[0].size==48);
  CHECK(atari8_mpt_instrument_available(&m,0)==48&&atari8_mpt_instrument_available(&m,1)==legacy);
  CHECK(m.track_length[3]==original.track_length[3]&&!memcmp(p,saved,size));
  for(unsigned bad=2;bad<4;++bad)CHECK(atari8_mpt_parse_instruments(p,size,(Atari8MptVariant)bad,&memory,&m)==ATARI8_MPT_UNSUPPORTED);
  for(unsigned i=0;i<sizeof storage;++i)CHECK(storage[i]==(uint8_t)(i*17u+3u));
  ++cases;
 }
 mpt_put16(p+6,0x9011);Atari8MptInstrumentMemory memory={storage,sizeof storage,0x9000};
 CHECK(atari8_mpt_parse_instruments(p,size,ATARI8_MPT_MPT,&memory,&m)==ATARI8_MPT_OK);
 CHECK(m.instruments[0].data==storage+17&&atari8_mpt_instrument_available(&m,0)==sizeof storage-17);
 memory.size=64;reject(p,size,&memory,ATARI8_MPT_BAD_FORMAT);memory.size=65;
 CHECK(atari8_mpt_parse_instruments(p,size,ATARI8_MPT_MPT,&memory,&m)==ATARI8_MPT_OK);
 memory.data=NULL;reject(p,size,&memory,ATARI8_MPT_BAD_FORMAT);memory.data=storage;
 memory.size=0;reject(p,size,&memory,ATARI8_MPT_BAD_FORMAT);
 const Atari8MptInstrumentMemory invalid[]={
  {storage,48,0x1ff},{storage,49,0xffd0},{storage,48,0xcff0},{storage,48,0xd200},
  {storage,48,0xd7ff},{storage,48,0x4000},{storage,48,0x4100},{storage,65537,0x9000}};
 for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];++i)reject(p,size,&invalid[i],ATARI8_MPT_BAD_FORMAT);
 /* Host storage may alias input bytes even though guest ranges are disjoint;
  * the resource's own bound still wins over the larger module allocation. */
 memory=(Atari8MptInstrumentMemory){p+100,48,0x9000};mpt_put16(p+6,0x9000);
 CHECK(atari8_mpt_parse_instruments(p,size,ATARI8_MPT_MPT,&memory,&m)==ATARI8_MPT_OK);
 CHECK(m.instruments[0].data==p+100&&atari8_mpt_instrument_available(&m,0)==48);
 memory=(Atari8MptInstrumentMemory){storage,48,0x9000};mpt_put16(p+6,0x9000);
 mpt_put16(p+0x46,0x9000);reject(p,size,&memory,ATARI8_MPT_BAD_FORMAT);
 printf("PASS: MPT external instrument memory: %u MPT/MPD boundary profiles, exact physical addresses/data, suffix bounds, no mutation, strict default, atomic refusal of missing/I/O/overlapping/wrapped resources and external patterns\n",cases);
 return 0;
}
