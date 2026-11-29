/* External-driver diagnostic: compare a single track's byte cursor at player
 * boundaries. The SAP must be generated separately from the RMT input.
 * Guest RAM locations are supplied explicitly and are reference-specific. */
#include "../src/decoders/retro/atari8/atari8_rmt.h"
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

static bool number(const char *s, unsigned long max, unsigned long *out)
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
    if (!f) return NULL;
    if (fseek(f,0,SEEK_END) || (n=ftell(f))<=0 || n>8L*1024*1024 ||
        fseek(f,0,SEEK_SET)) { fclose(f); return NULL; }
    p=malloc((size_t)n);
    if (!p) { fclose(f); return NULL; }
    bool ok=fread(p,1,(size_t)n,f)==(size_t)n;
    if (fclose(f)) ok=false;
    if (!ok) { free(p); return NULL; }
    *size=(size_t)n;
    return p;
}

int main(int argc, char **argv)
{
    unsigned long trackno, ptrlo, ptrhi, cursoraddr, frames, rows;
    size_t rmt_size, sap_size;
    uint8_t *rmt, *sap;
    Atari8Sapb *reference;
    Atari8RmtInfo info;
    Atari8RmtTrack track;
    Atari8RmtTrackCursor cursor;
    unsigned long matched=0;
    int result=1;
    if (argc!=9 || !number(argv[3],253,&trackno) ||
        !number(argv[4],65535,&ptrlo) || !number(argv[5],65535,&ptrhi) ||
        !number(argv[6],65535,&cursoraddr) ||
        !number(argv[7],255,&frames) || !frames ||
        !number(argv[8],256,&rows) || !rows) {
        fprintf(stderr,"usage: %s INPUT.rmt REFERENCE.sap TRACK PTRLO PTRHI OFFSET FRAMESPERROW ROWS\n",argv[0]);
        return 2;
    }
    rmt=read_file(argv[1],&rmt_size);
    sap=read_file(argv[2],&sap_size);
    reference=malloc(sizeof(*reference));
    if (!rmt || !sap || !reference) goto done;
    if (atari8_rmt_parse(rmt,rmt_size,&info)!=ATARI8_RMT_OK ||
        atari8_rmt_track(&info,trackno,&track)!=ATARI8_RMT_OK || !track.data ||
        atari8_sapb_open(reference,sap,sap_size,0,48000,NULL,NULL)!=ATARI8_SAPB_OK)
        goto done;
    atari8_rmt_track_cursor_init(&cursor,&track);
    for (unsigned long row=0;row<rows;++row) {
        Atari8RmtRow decoded;
        uint8_t *ram=reference->machine.ram;
        uint16_t ptr=(uint16_t)(ram[ptrlo] | ((uint16_t)ram[ptrhi]<<8));
        if (ptr!=track.address) {
            fprintf(stderr,"reference left track at row %lu: address %04x\n",row,(unsigned)ptr);
            break;
        }
        if (atari8_rmt_track_next_row(&cursor,&decoded)!=ATARI8_RMT_OK || decoded.ended)
            break;
        if ((uint8_t)cursor.offset!=ram[cursoraddr]) {
            fprintf(stderr,"mismatch row %lu: Sauti=%zu reference=%u\n",row,
                    cursor.offset,(unsigned)ram[cursoraddr]);
            goto done;
        }
        ++matched;
        if (row+1u<rows)
            for (unsigned long f=0;f<frames;++f)
                if (atari8_sapb_interval(reference)!=ATARI8_SAPB_OK) goto done;
    }
    if (matched!=rows) {
        fprintf(stderr,"incomplete comparison: %lu of %lu requested rows\n",matched,rows);
        goto done;
    }
    printf("PASS: %lu track rows match reference cursor (track %lu)\n",matched,trackno);
    result=0;
done:
    free(reference); free(sap); free(rmt);
    return result;
}
