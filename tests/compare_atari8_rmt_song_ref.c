/* Compare experimental song progression with an external player in SAP.
 * RAM offsets are parameters because they are specific to the driver. */
#include "../src/decoders/retro/atari8/atari8_rmt.h"
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

static bool num(const char *s, unsigned long max, unsigned long *out)
{
    char *end;
    unsigned long n;
    errno=0;
    if (!s || !*s || *s=='-') return false;
    n=strtoul(s,&end,0);
    if (errno || *end || n>max) return false;
    *out=n;
    return true;
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f=fopen(path,"rb");
    long n;
    uint8_t *p;
    bool ok;
    if (!f) return NULL;
    if (fseek(f,0,SEEK_END) || (n=ftell(f))<=0 || n>8L*1024*1024 ||
        fseek(f,0,SEEK_SET)) { fclose(f); return NULL; }
    p=malloc((size_t)n);
    if (!p) { fclose(f); return NULL; }
    ok=fread(p,1,(size_t)n,f)==(size_t)n;
    if (fclose(f)) ok=false;
    if (!ok) { free(p); return NULL; }
    *size=(size_t)n;
    return p;
}

int main(int argc, char **argv)
{
    unsigned long low,high,offset,rows;
    size_t rmt_size=0,sap_size=0;
    uint8_t *rmt=NULL,*sap=NULL;
    Atari8Sapb *ref=NULL;
    Atari8RmtInfo info;
    Atari8RmtSong song;
    unsigned long checked=0;
    int result=1;
    if (argc!=7 || !num(argv[3],65528,&low) || !num(argv[4],65528,&high) ||
        !num(argv[5],65528,&offset) || !num(argv[6],100000,&rows) || !rows) {
        fprintf(stderr,"usage: %s INPUT.rmt REFERENCE.sap PTRLO PTRHI OFFSET ROWS\n",argv[0]);
        return 2;
    }
    rmt=read_file(argv[1],&rmt_size);
    sap=read_file(argv[2],&sap_size);
    ref=malloc(sizeof(*ref));
    if (!rmt || !sap || !ref ||
        atari8_rmt_parse(rmt,rmt_size,&info)!=ATARI8_RMT_OK ||
        atari8_rmt_song_init(&song,&info,0)!=ATARI8_RMT_OK ||
        atari8_sapb_open(ref,sap,sap_size,0,48000,NULL,NULL)!=ATARI8_SAPB_OK)
        goto done;
    for (unsigned long i=0;i<rows;++i) {
        Atari8RmtSongRow row;
        if (atari8_rmt_song_next_row(&song,&row)!=ATARI8_RMT_OK) {
            fprintf(stderr,"Sauti failed at row %lu\n",i); goto done;
        }
        for (unsigned ch=0;ch<row.channels;++ch) {
            const Atari8RmtTrackCursor *cursor=&song.channel[ch];
            const uint8_t *ram=ref->machine.ram;
            uint16_t ptr=(uint16_t)(ram[low+ch] | ((uint16_t)ram[high+ch]<<8));
            if (!cursor->track.data) continue;
            if (ptr!=cursor->track.address || ram[offset+ch]!=(uint8_t)cursor->offset) {
                fprintf(stderr,"mismatch row %lu pattern %zu:%u channel %u: "
                        "Sauti %04x:%02zx reference %04x:%02x\n",i,row.sequence_line,
                        row.pattern_row,ch,(unsigned)cursor->track.address,cursor->offset,
                        (unsigned)ptr,(unsigned)ram[offset+ch]);
                goto done;
            }
            ++checked;
        }
        if (i+1u<rows)
            for (unsigned f=0;f<row.speed;++f)
                if (atari8_sapb_interval(ref)!=ATARI8_SAPB_OK) goto done;
    }
    printf("PASS: %lu song rows, %lu active channel positions\n",rows,checked);
    result=0;
done:
    free(ref); free(sap); free(rmt);
    return result;
}
