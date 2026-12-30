#include "maktabasauti/maktabasauti_rmt_v2.h"
#include "rmt_v2_song_fixture.h"
#include <stdlib.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static const char tags[][5]={"TUN0","PLR9","ABC5","TUN0"};
static const size_t lengths[]={0,8188,4,2};
typedef struct {
    const uint8_t *base;
    size_t offsets[4], count, cancel;
} State;

static maktabasauti_result_t MAKTABASAUTI_CALL visit(void *user,
    const uint8_t tag[4],size_t offset,const uint8_t *payload,size_t length)
{
    State *s=user;
    size_t i=s->count++;
    CHECK(i<4 && offset==s->offsets[i] && length==lengths[i]);
    CHECK(payload==s->base+offset && tag==payload-4 && !memcmp(tag,tags[i],4));
    for(size_t j=0;j<length;++j) CHECK(payload[j]==(uint8_t)(i+j));
    return s->count==s->cancel ? MAKTABASAUTI_E_CANCELLED : MAKTABASAUTI_OK;
}

int main(void)
{
    uint8_t data[9000];
    State s={0};
    s.base=data;
    size_t n=rmt_v2_song_fixture(data,8,1,1);
    CHECK(maktabasauti_rmt_v2_visit_extensions(NULL,n,visit,&s)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    CHECK(maktabasauti_rmt_v2_visit_extensions(data,n,NULL,&s)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    CHECK(maktabasauti_rmt_v2_visit_extensions(data,n,visit,&s)==MAKTABASAUTI_OK && !s.count);
    for(size_t i=0;i<4;++i){
        rmt_v2_word(data+n,0xe000);
        rmt_v2_word(data+n+2,0xe003u+(unsigned)lengths[i]);
        memcpy(data+n+4,tags[i],4);
        n+=8;
        s.offsets[i]=n;
        for(size_t j=0;j<lengths[i];++j)data[n++]=(uint8_t)(i+j);
        CHECK(maktabasauti_rmt_v2_visit_extensions(data,n-1,visit,&s)==MAKTABASAUTI_E_CORRUPT_DATA);
        CHECK(!s.count);
    }
    data[s.offsets[3]-1]='?';
    CHECK(maktabasauti_rmt_v2_visit_extensions(data,n,visit,&s)==MAKTABASAUTI_E_CORRUPT_DATA && !s.count);
    data[s.offsets[3]-1]='0';
    s.cancel=2;
    CHECK(maktabasauti_rmt_v2_visit_extensions(data,n,visit,&s)==MAKTABASAUTI_E_CANCELLED && s.count==2);
    s.count=s.cancel=0;
    CHECK(maktabasauti_rmt_v2_visit_extensions(data,n,visit,&s)==MAKTABASAUTI_OK && s.count==4);
    puts("PASS: SDK v2 opaque extensions, borrowed spans, cancellation and atomic validation");
    return 0;
}
