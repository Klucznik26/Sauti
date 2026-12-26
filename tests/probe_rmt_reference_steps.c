/* Standalone external test process only. Compile with the user's diagnostic
 * ASAP library. Sauti itself never links to this runner or library. */
#include <asap-asapscan.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>

static int number(const char *arg,int limit) {
    char *end;
    errno=0;
    long n=strtol(arg,&end,10);
    if(errno || end==arg || *end || n<0 || n>limit) return -1;
    return (int)n;
}
int main(int argc,char **argv) {
    int skctl=argc==5 && !strcmp(argv[4],"--skctl");
    if(argc!=4 && !skctl) return 2;
    int song=number(argv[2],255),ticks=number(argv[3],120000);
    if(song<0 || ticks<1) return 2;
    FILE *f=fopen(argv[1],"rb");
    if(!f) return 2;
    static uint8_t bytes[8*1024*1024+1];
    size_t size=fread(bytes,1,sizeof bytes,f);
    int valid=!ferror(f) && size && size<sizeof bytes;
    if(fclose(f) || !valid) return 2;
    ASAP *ref=ASAP_New();
    if(!ref) return 2;
    int status=1;
    if(ASAP_Load(ref,argv[1],bytes,(int)size) && ASAP_PlaySong(ref,song,-1)){
        int chips=ASAPInfo_GetChannels(ASAP_GetInfo(ref));
        if(chips==1 || chips==2){
            for(int i=0;i<ticks;++i){
                ASAP_StepPlayer(ref);
                printf("%d:",i);
                for(int chip=0;chip<chips;++chip)
                    for(int offset=0;offset<=8;++offset)
                        printf(" %02X",ASAP_GetPokeyRegisterShadow(ref,chip,offset));
                if(skctl)
                    for(int chip=0;chip<chips;++chip)
                        printf(" %02X",ASAP_GetPokeyRegisterShadow(ref,chip,15));
                putchar('\n');
            }
            if(!fflush(stdout) && !ferror(stdout)) status=0;
        }
    }
    ASAP_Delete(ref);
    return status;
}
