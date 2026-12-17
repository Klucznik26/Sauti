#ifndef ATARI8_LZSS_TEST_INPUT_H
#define ATARI8_LZSS_TEST_INPUT_H
/* Shared transport harness; canonical Host/register fixtures are included first. */
typedef struct {
    Host base;size_t position,available,chunk,error_at,seek_error;bool eof,seekable;
    unsigned reads,maps,closes;bool fail_restore;
} Input;
static int64_t MAKTABASAUTI_CALL input_read(void *context,maktabasauti_reader_t *reader,void *data,size_t capacity)
{
    Input *p=context;(void)reader;++p->reads;
    if(p->error_at&&p->position>=p->error_at)return MAKTABASAUTI_E_IO;
    if(p->position==p->available)return p->eof?0:MAKTABASAUTI_E_WOULD_BLOCK;
    size_t n=p->available-p->position;if(n>capacity)n=capacity;if(n>p->chunk)n=p->chunk;
    if(p->error_at&&p->position+n>p->error_at)n=p->error_at-p->position;
    memcpy(data,p->base.data+p->position,n);p->position+=n;return (int64_t)n;
}
static int64_t MAKTABASAUTI_CALL input_seek(void *context,maktabasauti_reader_t *reader,int64_t offset,int whence)
{
    Input *p=context;(void)reader;
    if(!p->seekable)return MAKTABASAUTI_E_NOT_SEEKABLE;
    if(p->seek_error&&offset==(int64_t)p->seek_error)return MAKTABASAUTI_E_IO;
    if(p->fail_restore&&offset>0)return MAKTABASAUTI_E_IO;
    if(whence||offset<0||(uint64_t)offset>p->base.size)return MAKTABASAUTI_E_OUT_OF_RANGE;
    p->position=(size_t)offset;return offset;
}
static uint32_t MAKTABASAUTI_CALL input_flags(void *context,maktabasauti_reader_t *reader)
{Input *p=context;(void)reader;return p->seekable?MAKTABASAUTI_INPUT_SEEKABLE:0;}
static maktabasauti_result_t MAKTABASAUTI_CALL forbidden_map(void *context,maktabasauti_reader_t *reader,const uint8_t **data,size_t *size)
{Input *p=context;(void)reader;(void)data;(void)size;++p->maps;return MAKTABASAUTI_E_IO;}
static maktabasauti_host_t stream_host(Input *p)
{
    maktabasauti_host_t h=host_for(&p->base);h.user=p;h.read=input_read;h.seek=input_seek;h.input_flags=input_flags;h.map=forbidden_map;return h;
}
#endif
