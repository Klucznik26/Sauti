/* No native state, expected rows or phase selection. Exercise fixed delays. */
int main(void){
 unsigned high=0,low=0;
 for(int channel=0;channel<4;++channel)for(int delay=1;delay<=56;++delay){
  ASAP *s=ASAP_New();if(!s)return 2;PokeyPair_Initialize(&s->pokeys,false,false,48000);
  PokeyPair_Poke(&s->pokeys,0xd20f,0,0);
  for(int c=0;c<4;++c){PokeyPair_Poke(&s->pokeys,0xd200+2*c,0,0);PokeyPair_Poke(&s->pokeys,0xd201+2*c,0xa0,0);}
  PokeyPair_Poke(&s->pokeys,0xd20f,3,64);
  Pokey_GenerateUntilCycle(&s->pokeys.basePokey,&s->pokeys,64+delay);
  PokeyChannel *ch=&s->pokeys.basePokey.channels[channel];int out=ch->out,delta=ch->delta;
  if(delta!=0||s->pokeys.basePokey.audctl!=0)return 3;
  PokeyPair_Poke(&s->pokeys,0xd201+2*channel,0xa3,64+delay);
  int dac=s->pokeys.basePokey.sumDACInputs;
  if(dac!=0||ch->out!=out||ch->delta!=-3)return 4;
  printf("ZERO %d %d %d %d %d %d %d\n",channel,delay,out,delta,ch->delta,dac,out?3:0);
  if(out)++high;else ++low;ASAP_Delete(s);
 }
 printf("TOTAL %u %u\n",high,low);return high&&low?0:5;
}
