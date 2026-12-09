/* Test-only LH5 reference comparison. libarchive is an independent oracle,
 * never part of the native decoder. Header offsets follow the LHA format
 * description at https://psx-spx.consoledev.net/dev/ps1/cdr/cdromfileformats/compression/
 * No files are extracted to disk; no archive filenames are interpreted. */
#include "sauti_lh5.h"
#include "sauti_ym_lha_native.h"
#include <archive.h>
#include <archive_entry.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned le16(const uint8_t *p){return (unsigned)p[0]|((unsigned)p[1]<<8);}
static uint32_t le32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
/* Test locator only. libarchive validates the reference archive separately.
 * Level 1's skip size includes the extension chain; levels 0/2 do not. */
static int locate(const uint8_t *p,size_t n,size_t *off,size_t *packed,size_t *raw,unsigned *crc){
    if(n<24||memcmp(p+2,"-lh5-",5))return 0;
    *packed=le32(p+7);*raw=le32(p+11);
    if(!*raw||*raw>(32u<<20))return 0;
    unsigned level=p[20];
    if(level==0||level==1){
        *off=(size_t)p[0]+2;
        size_t ci=22u+p[21];
        if(*off>n||*off<ci+2u)return 0;
        *crc=le16(p+ci);
        if(level==1){
            if(*off<ci+5u)return 0;
            unsigned ext=le16(p+*off-2);
            while(ext){
                if(ext<3||ext>n-*off||ext>*packed)return 0;
                *off+=ext;*packed-=ext;
                ext=le16(p+*off-2);
            }
        }
    }else if(level==2){
        *off=le16(p);
        if(*off<26||*off>n)return 0;
        *crc=le16(p+21);
    }else return 0;
    return *packed>0&&*packed<=n-*off;
}
static int compare(const char *path){
    FILE *f=fopen(path,"rb");
    uint8_t *src=NULL,*native=NULL,*ref=NULL;
    struct archive *a=NULL;
    struct archive_entry *entry=NULL;
    size_t off=0,packed=0,raw=0,used=0,n=0;
    unsigned crc=0;
    int ok=0;
    const char *why="cannot read input";
    if(!f)goto done;
    if(fseek(f,0,SEEK_END))goto done;
    long len=ftell(f);
    if(len<=0||len>(16L<<20)||fseek(f,0,SEEK_SET))goto done;
    n=(size_t)len;src=malloc(n);
    if(!src||fread(src,1,n,f)!=n)goto done;
    why="unsupported or malformed LH5 header (levels 0/1/2)";
    if(!locate(src,n,&off,&packed,&raw,&crc))goto done;
    why="allocation failed";
    native=malloc(raw);ref=malloc(raw);
    if(!native||!ref)goto done;
    a=archive_read_new();if(!a)goto done;
    why="reference archive rejected";
    if(archive_read_support_filter_none(a)!=ARCHIVE_OK||
       archive_read_support_format_lha(a)!=ARCHIVE_OK||
       archive_read_open_memory(a,src,n)!=ARCHIVE_OK||
       archive_read_next_header(a,&entry)!=ARCHIVE_OK||
       archive_entry_size(entry)!=(int64_t)raw)goto done;
    while(used<raw){
        la_ssize_t k=archive_read_data(a,ref+used,raw-used);
        if(k<=0||(size_t)k>raw-used)goto done;
        used+=(size_t)k;
    }
    uint8_t extra;
    if(archive_read_data(a,&extra,1)!=0||
       archive_read_next_header(a,&entry)!=ARCHIVE_EOF)goto done;
    why="reference CRC16 disagrees with archive";
    if(sauti_lha_crc16(ref,raw)!=crc)goto done;
    why="native LH5 decoder rejected payload";
    if(!sauti_lh5_decode(src+off,packed,native,raw))goto done;
    why="native bytes differ from reference";
    if(memcmp(native,ref,raw)){
        size_t i=0;while(i<raw&&native[i]==ref[i])++i;
        fprintf(stderr,"first difference at %zu: native=%02x ref=%02x\n",i,(unsigned)native[i],(unsigned)ref[i]);
        goto done;
    }
    why="native CRC16 disagrees with archive";
    if(sauti_lha_crc16(native,raw)!=crc)goto done;
    if(src[20]==0 && raw>=4 && (!memcmp(ref,"YM2!",4)||!memcmp(ref,"YM3!",4)||!memcmp(ref,"YM3b",4)||!memcmp(ref,"YM5!",4)||!memcmp(ref,"YM6!",4))){
        size_t declared=0;
        why="native YM LHA parser rejected header or payload";
        if(sauti_ym_lha_size(src,n,&declared)!=1||declared!=raw||sauti_ym_lha_decode(src,n,native,raw)!=1)goto done;
        why="native YM LHA output differs from reference";
        if(memcmp(native,ref,raw))goto done;
        printf("PASS: %s native LHA level 0, packed=%zu raw=%zu CRC16=%04x byte-identical\n",path,packed,raw,crc);
    }else{
        printf("PASS: %s level=%u packed=%zu raw=%zu CRC16=%04x byte-identical (raw LH5 only)\n",path,(unsigned)src[20],packed,raw,crc);
        size_t prefix=raw<16u?raw:16u;
        printf("  Unpacked prefix hex:");
        for(size_t i=0;i<prefix;i++)printf(" %02x",(unsigned)ref[i]);
        printf(" | ASCII: ");
        for(size_t i=0;i<prefix;i++)putchar(ref[i]>=32u&&ref[i]<=126u?(int)ref[i]:'.');
        putchar('\n');
    }
    ok=1;
done:
    if(!ok)fprintf(stderr,"FAIL: %s: %s\n",path,why);
    if(a)archive_read_free(a);
    free(ref);free(native);free(src);
    if(f)fclose(f);
    return ok;
}
int main(int argc,char **argv){
    if(argc<2){fprintf(stderr,"usage: %s archive.lzh [archive.ym ...]\n",argv[0]);return 2;}
    unsigned failures=0;
    for(int i=1;i<argc;i++)if(!compare(argv[i]))++failures;
    return failures?1:0;
}
