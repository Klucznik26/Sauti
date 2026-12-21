
/* Own bounded bridge appended after unchanged pinned ASAP C. */
static void matrix_pokey(const Pokey *p)
{
    for(int i=0;i<4;++i)printf("%02X %02X ",p->channels[i].audf,p->channels[i].audc);
    printf("%02X",p->audctl);
}
int main(int argc,char **argv)
{
    bool exporting=argc==4&&!strcmp(argv[1],"--export");
    if(!exporting&&argc!=3)return 2;
    const char *path=argv[exporting?2:1];FILE *f=fopen(path,"rb");if(!f)return 2;
    uint8_t data[65536];int n=(int)fread(data,1,sizeof data,f);int bad=ferror(f);
    if(fclose(f)||bad||n<1||n==65536)return 2;
    if(exporting){
        ASAPInfo *info=ASAPInfo_New();ASAPWriter *writer=ASAPWriter_New();
        if(!info||!writer)return 3;
        if(!ASAPInfo_Load(info,path,data,n))return 3;
        uint8_t const *output=ASAPWriter_WriteSap(writer,info,data,n);
        int size=ASAPWriter_GetOutputLength(writer);if(!output||size<1)return 3;
        f=fopen(argv[3],"wb");if(!f)return 3;
        bad=fwrite(output,1,size,f)!=(size_t)size;if(fclose(f)||bad)return 3;
        ASAPWriter_Delete(writer);ASAPInfo_Delete(info);return 0;
    }
    char *end;long frames=strtol(argv[2],&end,10);if(*end||frames<1||frames>10000)return 2;
    ASAP *s=ASAP_New();if(!s)return 3;
    if(!ASAP_Load(s,path,data,n)||!ASAP_PlaySong(s,0,-1)){ASAP_Delete(s);return 4;}
    for(int i=0;i<frames;++i){
        ASAP_Do6502Frame(s);matrix_pokey(&s->pokeys.basePokey);
        if(s->moduleInfo.channels==2){putchar(' ');matrix_pokey(&s->pokeys.extraPokey);}
        putchar('\n');
    }
    ASAP_Delete(s);return fflush(stdout)?5:0;
}
