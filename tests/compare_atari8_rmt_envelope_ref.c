/* Compare one externally supplied driver's envelope position at each tick.
 * SAP is generated externally from RMT; RAM offsets are driver-specific. */
#include "../src/decoders/retro/atari8/atari8_rmt.h"
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

static bool number(const char *s, unsigned long max, unsigned long *out)
{
    char *end;
    unsigned long v;
    errno=0;
    if (!s || !*s || *s=='-') return false;
    v=strtoul(s,&end,0);
    if (errno || *end || v>max) return false;
    *out=v;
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
    unsigned long index,low,high,offset,ticks;
    size_t rmt_size=0,sap_size=0;
    uint8_t *rmt=NULL,*sap=NULL;
    Atari8Sapb *ref=NULL;
    Atari8RmtInfo info;
    Atari8RmtInstrument instrument;
    Atari8RmtEnvelopeCursor cursor;
    int result=1;
    if (argc!=8 || !number(argv[3],63,&index) || !number(argv[4],65535,&low) ||
        !number(argv[5],65535,&high) || !number(argv[6],65535,&offset) ||
        !number(argv[7],100000,&ticks) || !ticks) {
        fprintf(stderr,"usage: %s INPUT.rmt REFERENCE.sap INSTR PTRLO PTRHI OFFSET TICKS\n",argv[0]);
        return 2;
    }
    rmt=read_file(argv[1],&rmt_size); sap=read_file(argv[2],&sap_size);
    ref=malloc(sizeof(*ref));
    if (!rmt || !sap || !ref || atari8_rmt_parse(rmt,rmt_size,&info)!=ATARI8_RMT_OK ||
        atari8_rmt_instrument(&info,index,&instrument)!=ATARI8_RMT_OK ||
        atari8_rmt_envelope_init(&cursor,&instrument)!=ATARI8_RMT_OK ||
        atari8_sapb_open(ref,sap,sap_size,0,48000,NULL,NULL)!=ATARI8_SAPB_OK)
        goto done;
    for (unsigned long i=0;i<ticks;++i) {
        Atari8RmtEnvelopeStep step;
        const uint8_t *ram=ref->machine.ram;
        uint16_t ptr=(uint16_t)(ram[low] | ((uint16_t)ram[high]<<8));
        if (ptr!=instrument.address ||
            atari8_rmt_envelope_next(&cursor,&step)!=ATARI8_RMT_OK ||
            cursor.offset!=ram[offset]) {
            fprintf(stderr,"mismatch tick %lu: Sauti %04x:%02zx reference %04x:%02x\n",
                    i,(unsigned)instrument.address,cursor.offset,(unsigned)ptr,
                    (unsigned)ram[offset]);
            goto done;
        }
        if (i+1u<ticks && atari8_sapb_interval(ref)!=ATARI8_SAPB_OK) goto done;
    }
    printf("PASS: %lu envelope positions match reference instrument %lu\n",ticks,index);
    result=0;
done:
    free(ref); free(sap); free(rmt);
    return result;
}
