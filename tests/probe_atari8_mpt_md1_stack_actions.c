/* Original-CPU stack boundary oracle for every MD1 modulation/action path.
 * Reuse the external-loader and comparison helpers; no player is bundled. */
#define main md1_instruction_oracle_main
#include "probe_atari8_mpt_md1_exec_reference.c"
#undef main
int main(int argc,char **argv)
{
    CHECK(argc==3);size_t size;uint8_t *code=file(argv[1],&size);labels(argv[2]);
    unsigned cases=0,calls=0;
    for(unsigned channel=0;channel<4;++channel)for(unsigned mode=0;mode<8;++mode)
    for(unsigned action=0;action<8;++action)for(unsigned delay=0;delay<2;++delay)
    for(unsigned filter=0;filter<2;++filter){
        uint8_t music[4096],bytes[8224];
        const uint8_t note[]={0x40,12,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe},pause[]={0xfe,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe};
        const uint8_t *patterns[4];size_t lengths[4];
        const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
        for(unsigned ch=0;ch<4;++ch){patterns[ch]=ch==channel?note:pause;lengths[ch]=ch==channel?sizeof note:sizeof pause;}
        size_t ms=mpt_sequence_fixture(music,patterns,lengths,tracks,8,1),bs=mpt_md1_fixture_bank(bytes,2);
        unsigned off=(music[6]|(unsigned)music[7]<<8)-0x4000u+6u;
        for(unsigned i=0;i<16;++i){music[off+2u*i]=0xaf;music[off+2u*i+1u]=(uint8_t)action;}
        music[off+32]=(uint8_t)((mode<<4)|3u);music[off+33]=(uint8_t)delay;
        /* This paused-call oracle supplies no RANDOM timestamps. Mask
         * action 7 to zero; the timed grid separately checks nonzero masks
         * with its independently calculated RANDOM reads. */
        music[off+35]=(uint8_t)(filter?6u:0u);music[off+40]=(uint8_t)(action==7?0u:5u);
        Atari8Mpt module;Atari8MptBank bank;Atari8MptMd1Player player;Atari8MptMd1Stack stack;
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,0,64)==ATARI8_MPT_OK);
        Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,false,false,48000,true,NULL,NULL));
        m->count_only=true;load(m,code,size);
        uint8_t cold[ATARI8_MPT_MD1_RESIDENT_SIZE];memcpy(cold,m->ram+sym[PLAY]-3u,sizeof cold);
        Atari8MptMd1Resident resident;
        CHECK(atari8_mpt_md1_resident_open(&resident,cold,sizeof cold,(uint16_t)sym[PLAY],&player)==ATARI8_MPT_OK);
        CHECK(atari8_machine_load(m,module.load_address,music+6,ms-6));
        CHECK(atari8_machine_load(m,0x3000,bytes,32));
        for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
        CHECK(atari8_mpt_md1_stack_open(&stack,NULL,m->cpu.sp)==ATARI8_MPT_OK);
        const unsigned commands[]={0,3,2};
        for(unsigned i=0;i<3;++i){unsigned cmd=commands[i];m->cpu.a=(uint8_t)cmd;
            m->cpu.x=cmd==3?0x30:(cmd==0?(uint8_t)(module.load_address>>8):0);m->cpu.y=cmd==0?(uint8_t)module.load_address:0;
            CHECK(atari8_machine_call(m,(uint16_t)sym[INIT],200000)==ATARI8_MACHINE_OK);
            CHECK(atari8_mpt_md1_stack_init_call(&stack,cmd,(uint16_t)sym[INIT],0xffff)==ATARI8_MPT_OK);stack_compare(&stack,m,0);
        }
        m->ram[0x100u|m->cpu.sp--]=0xff;m->ram[0x100u|m->cpu.sp--]=0xfe;
        m->cpu.a=5;m->cpu.x=m->cpu.y=0;m->cpu.pc=(uint16_t)sym[INIT];
        while(m->cpu.pc!=sym[J7])CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
        CHECK(atari8_mpt_md1_stack_sampler(&stack,(uint16_t)sym[INIT],0xffff)==ATARI8_MPT_OK);stack_compare(&stack,m,0);
        Atari8MptMd1Exec entry;CHECK(atari8_mpt_md1_exec_open(&entry,&bank,(uint16_t)sym[INIT],m->master_cycles,false)==ATARI8_MPT_OK);
        resident_compare(&resident,&entry,m,0,true);
        const uint8_t wrapper[]={8,0x48,0x8a,0x48,0x98,0x48,0x20,(uint8_t)sym[PLAY],(uint8_t)(sym[PLAY]>>8),0x68,0xa8,0x68,0xaa,0x68,0x40};
        CHECK(atari8_machine_load(m,0x200,wrapper,sizeof wrapper));
        Atari8MptBassTable bass={m->ram+sym[BASS_LOW],m->ram+sym[BASS_HIGH],256};bool activated=false;
        for(unsigned call=0;call<4;++call){
            Atari8MptMd1Player before=player;Atari8MptMd1PlayerFrame frame;uint8_t random[4]={0};
            Atari8MptResult result=atari8_mpt_md1_player_step(&player,random,&bass,&frame);
            if(result!=ATARI8_MPT_OK)fprintf(stderr,"action fixture result=%u channel=%u mode=%u action=%u delay=%u filter=%u call=%u\n",(unsigned)result,channel,mode,action,delay,filter,call);
            CHECK(result==ATARI8_MPT_OK);
            activated|=frame.music.registers.envelopes[channel].active;
            CHECK(atari8_mpt_md1_stack_play(&stack,&entry,&before,&frame,(uint16_t)sym[PLAY],0x200)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_resident_play(&resident,&before,&player,&frame)==ATARI8_MPT_OK);
            m->ram[0x100u|m->cpu.sp--]=(uint8_t)(entry.pc>>8);m->ram[0x100u|m->cpu.sp--]=(uint8_t)entry.pc;
            m->cpu.pc=0x200;unsigned instructions=0;
            while(m->cpu.pc!=entry.pc||m->cpu.sp!=stack.sp){CHECK(++instructions<50000);CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);}
            if(memcmp(stack.bytes,m->ram+0x100,256))fprintf(stderr,"action fixture channel=%u mode=%u action=%u delay=%u filter=%u call=%u\n",channel,mode,action,delay,filter,call);
            stack_compare(&stack,m,call);CHECK(m->cpu.a==entry.a&&m->cpu.x==entry.x&&m->cpu.y==entry.y&&m->cpu.p==entry.flags);++calls;
            resident_compare(&resident,&entry,m,call,true);
        }
        CHECK(activated);++cases;free(m);
    }
    free(code);printf("PASS: original MD1 PLAY stack/resident actions: %u configurations, %u complete stack/SP/resident comparisons, all four channels, eight modes/actions, zero/nonzero delay and filter; action 7 zero-masked, explicit paused sampler, no grid/PCM claim\n",cases,calls);return 0;
}
