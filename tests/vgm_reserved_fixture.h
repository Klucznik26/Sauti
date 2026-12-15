#ifndef VGM_RESERVED_FIXTURE_H
#define VGM_RESERVED_FIXTURE_H
/* Test oracle table from the VGM 1.71 wire specification, independent of
 * the decoder's range classifier. Payload deliberately contains controls. */
static const unsigned vgm_reserved_ranges[][3]={{0x32,0x3e,1},{0x40,0x4e,2},
    {0xc9,0xcf,3},{0xd7,0xdf,3},{0xe2,0xff,4}};
static inline size_t vgm_reserved_bytes(uint8_t *out)
{
    const uint8_t bytes[]={0x66,0xbb,0x61,0xff};size_t n=0;
    for(unsigned range=0;range<5;++range)for(unsigned op=vgm_reserved_ranges[range][0];op<=vgm_reserved_ranges[range][1];++op){
        out[n++]=(uint8_t)op;for(unsigned i=0;i<vgm_reserved_ranges[range][2];++i)out[n++]=bytes[i];}
    return n;
}
#endif
