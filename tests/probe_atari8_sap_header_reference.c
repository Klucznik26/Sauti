/* Compare complete executable headers with an unmodified external ASAP. */
#include "asap.h"
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
/* Optional real ASMA files, one path per line on stdin. */
static void corpus(void)
{
    char path[4096];
    static uint8_t data[8u*1024u*1024u+1u];
    unsigned files=0,songs=0;
    while (fgets(path,sizeof path,stdin)) {
        size_t len=strcspn(path,"\n");
        CHECK(path[len]=='\n' && len);
        path[len]=0;
        FILE *file=fopen(path,"rb");
        CHECK(file);
        size_t n=fread(data,1,sizeof data,file);
        CHECK(!ferror(file) && n<sizeof data && !fclose(file));
        ASAPInfo *ref=ASAPInfo_New();
        CHECK(ref && ASAPInfo_Load(ref,path,data,(int)n));
        Atari8SapbInfo info;
        CHECK(atari8_sapb_parse(data,n,&info)==ATARI8_SAPB_OK);
        CHECK(info.songs==(unsigned)ASAPInfo_GetSongs(ref));
        CHECK(info.default_song==(unsigned)ASAPInfo_GetDefaultSong(ref));
        CHECK(info.interval==114u*(unsigned)ASAPInfo_GetPlayerRateScanlines(ref));
        CHECK(info.ntsc==ASAPInfo_IsNtsc(ref) && 1+info.stereo==ASAPInfo_GetChannels(ref));
        for (unsigned i=0;i<info.songs;++i) {
            int ms=ASAPInfo_GetDuration(ref,(int)i);
            if (ms<0) CHECK(info.time[i].status==ATARI8_SAP_TIME_ABSENT);
            else CHECK(info.time[i].status==ATARI8_SAP_TIME_VALID && info.time[i].duration_ms==(unsigned)ms);
            CHECK(info.time[i].loop==ASAPInfo_GetLoop(ref,(int)i));
            ++songs;
        }
        ASAPInfo_Delete(ref);
        ++files;
    }
    CHECK(!ferror(stdin) && files);
    printf("PASS: original ASAP metadata for %u SAP files, %u subsongs\n",files,songs);
}

int main(int argc,char **argv)
{
    CHECK(argc==1 || (argc==2 && !strcmp(argv[1],"--corpus")));
    if (argc==2) {
        corpus();
        return 0;
    }
    const char *fields[]={"INIT 2000\r\nPLAYER 2000","MUSIC 2000\r\nPLAYER 2000","INIT 2000","INIT 2000"};
    const char *seps[]={" ","   ","\t"," \t "};
    const char *times[]={"0","0.025","1.2","09.01","59","60","99.999","1:02.3","99:59.999"};
    const uint8_t segment[]={255,255,0,32,6,32,96,96,96,96,96,96,96};
    unsigned cases=0;
    for (unsigned kind=0;kind<4;++kind)
    for (unsigned sep=0;sep<4;++sep)
    for (unsigned time=0;time<sizeof times/sizeof *times;++time)
    for (unsigned loop=0;loop<2;++loop) {
        uint8_t data[512];
        const char *s=seps[sep];
        int n=snprintf((char *)data,sizeof data,
            "SAP\r\nTYPE%s%c%s\r\n%s\r\nNAME%s\"Two  words\"%s\r\nSONGS%s2%s\r\nDEFSONG%s1%s\r\n"
            "NTSC%s\r\nSTEREO%s\r\nFASTPLAY%s131%s\r\nTIME 1:00\r\nTIME%s%s%s%s\r\n",
            s,"BCDS"[kind],s,fields[kind],s,s,s,s,s,s,s,s,s,s,s,times[time],loop?" LOOP":"",s);
        CHECK(n>0 && (size_t)n+sizeof segment<sizeof data);
        memcpy(data+n,segment,sizeof segment);
        n+=(int)sizeof segment;
        ASAPInfo *ref=ASAPInfo_New();
        CHECK(ref && ASAPInfo_Load(ref,"test.sap",data,n));
        Atari8SapbInfo info;
        CHECK(atari8_sapb_parse(data,(size_t)n,&info)==ATARI8_SAPB_OK);
        CHECK(info.type=="BCDS"[kind] && info.songs==(unsigned)ASAPInfo_GetSongs(ref));
        CHECK(info.default_song==(unsigned)ASAPInfo_GetDefaultSong(ref));
        CHECK(info.interval==114u*(unsigned)ASAPInfo_GetPlayerRateScanlines(ref));
        CHECK(info.ntsc==ASAPInfo_IsNtsc(ref) && info.stereo && ASAPInfo_GetChannels(ref)==2);
        CHECK(!strcmp(info.metadata.name.value,ASAPInfo_GetTitle(ref)));
        for (int i=0;i<2;++i) {
            CHECK(info.time[i].status==ATARI8_SAP_TIME_VALID);
            CHECK(info.time[i].duration_ms==(unsigned)ASAPInfo_GetDuration(ref,i));
            CHECK(info.time[i].loop==ASAPInfo_GetLoop(ref,i));
        }
        ASAPInfo_Delete(ref);
        ++cases;
    }
    printf("PASS: %u original ASAP B/C/D/S header comparisons, two subsongs each\n",cases);
    return 0;
}
