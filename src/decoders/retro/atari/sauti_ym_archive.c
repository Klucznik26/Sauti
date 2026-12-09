/* Native in-memory YM archive wrapper. No filesystem extraction. */
#include "sauti_ym_archive.h"
#include "sauti_ym_lha_native.h"
#include <stdlib.h>

int sauti_ym_unpack_lha(const uint8_t *data,size_t size,
                        uint8_t **out,size_t *out_size){
 if(!out||!out_size)return -1;
 *out=NULL;*out_size=0;
 size_t raw=0;
 int r=sauti_ym_lha_size(data,size,&raw);
 if(r!=1)return r;
 uint8_t *buf=malloc(raw);
 if(!buf)return -1;
 if(sauti_ym_lha_decode(data,size,buf,raw)!=1){free(buf);return -1;}
 *out=buf;*out_size=raw;
 return 1;
}
