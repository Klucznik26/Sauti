
/* Bounded own bridge after unchanged ASAP C; observe RAM only after playback. */
int main(int argc,char **argv)
{
    if(argc!=2)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    unsigned char input[65536],pcm[8192];size_t size=fread(input,1,sizeof input,f);
    int bad=ferror(f);if(fclose(f)||bad||!size||size==sizeof input)return 2;
    ASAP *s=ASAP_New();if(!s)return 2;
    if(!ASAP_Load(s,argv[1],input,(int)size)||!ASAP_PlaySong(s,0,100)){ASAP_Delete(s);return 2;}
    int channels=ASAPInfo_GetChannels(ASAP_GetInfo(s)),total=0,nonzero=0;
    for(;;){int n=ASAP_Generate(s,pcm,sizeof pcm,ASAPSampleFormat_S16_L_E);if(n<0||total+n>100000){ASAP_Delete(s);return 2;}if(!n)break;total+=n;for(int i=0;i<n;++i)nonzero|=pcm[i];}
    int p=0x20|s->cpu.vdi|s->cpu.c|((s->cpu.nz|s->cpu.nz>>1)&0x80)|((s->cpu.nz&255)==0?2:0);
    printf("{\"frames\":%d,\"channels\":%d,\"ntsc\":%s,\"nonzero\":%s,\"pc\":%d,\"a\":%d,\"x\":%d,\"y\":%d,\"p\":%d,\"sp\":%d,\"ram\":[",total/(2*channels),channels,ASAPInfo_IsNtsc(ASAP_GetInfo(s))?"true":"false",nonzero?"true":"false",s->cpu.pc,s->cpu.a,s->cpu.x,s->cpu.y,p,s->cpu.s);
    for(int i=0;i<8;++i)printf("%s%u",i?",":"",s->cpu.memory[0x3000+i]);puts("]}");
    ASAP_Delete(s);return 0;
}
