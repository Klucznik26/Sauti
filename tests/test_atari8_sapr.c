#include "atari8_dac_reference.h"
#include "../src/decoders/retro/atari8/atari8_sapr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static void test_file(bool stereo, bool ntsc, bool nonlinear)
{
    uint8_t data[256];
    const char *header = stereo
        ? "SAP\r\nTYPE R\r\nSTEREO\r\nNTSC\r\nFASTPLAY 156\r\n\r\n"
        : "SAP\r\nNAME \"Test\"\r\nTYPE R\r\n\r\n";
    size_t h = strlen(header), stride = stereo ? 18 : 9;
    memcpy(data, header, h);
    memset(data + h, 0, stride * 3);
    for (unsigned i = 0; i < 3; ++i) {
        data[h + stride * i] = 71;
        data[h + stride * i + 1] = 0xaf;
        if (stereo) {
            data[h + stride * i + 9] = 95;
            data[h + stride * i + 10] = 0xa9;
        }
    }
    Atari8Sapr s;
    Atari8SaprInfo info;
    CHECK(atari8_sapr_parse(data, h + stride * 3, &info) == ATARI8_SAPR_OK);
    CHECK(info.data == data + h && info.frame_count == 3);
    CHECK(info.stereo == stereo && info.ntsc == ntsc);
    CHECK(info.cycles_per_frame == (stereo ? 156u : 312u) * 114u);
    CHECK(atari8_sapr_open(&s, data, h + stride * 3, 48000) == ATARI8_SAPR_OK);
    CHECK(s.nonlinear_mix);
    s.nonlinear_mix=nonlinear;
    uint64_t expected = (uint64_t)info.cycles_per_frame * 3u * 48000u
                      / s.core.pokey[0].clock_hz;
    unsigned count = 0, left = 0, right = 0;
    int16_t frame[2];
    Atari8SaprResult r;
    while ((r = atari8_sapr_next(&s, frame)) == ATARI8_SAPR_OK) {
        ++count;
        left += frame[0] != 0;
        right += frame[1] != 0;
    }
    CHECK(r == ATARI8_SAPR_EOF && count == expected && left > 0);
    CHECK(stereo ? right > 0 : right == 0);
    CHECK(atari8_sapr_next(&s, frame) == ATARI8_SAPR_EOF);
    CHECK(atari8_sapr_parse(data, h + stride * 3 - 1, &info) == ATARI8_SAPR_BAD_FORMAT);
    CHECK(atari8_sapr_parse(data, h, &info) == ATARI8_SAPR_BAD_FORMAT);
    for (size_t n = 0; n < h; ++n)
        CHECK(atari8_sapr_parse(data, n, &info) != ATARI8_SAPR_OK);
}

/* Toggle one left DAC against constant left bias. The right chip
 * has a distinct DAC sequence. Compare every output sample with a
 * direct per-cycle PCM oracle, independent of SAP-R frame application. */
static void test_dac_mixer(bool nonlinear)
{
    static const char header[]="SAP\r\nTYPE R\r\nSTEREO\r\nFASTPLAY 78\r\n\r\n";
    enum { count=32, stride=18 };
    uint8_t data[sizeof(header)-1+count*stride];
    const size_t h=sizeof(header)-1;
    memcpy(data,header,h);
    memset(data+h,0,count*stride);
    for (unsigned i=0;i<count;++i) {
        uint8_t *r=data+h+i*stride;
        r[1]=(uint8_t)(0x10u+((i&1u)?15u:0u));
        r[3]=r[5]=0x1f; /* left bias 30 */
        r[10]=(uint8_t)(0x10u+((i&2u)?8u:0u));
    }
    Atari8Sapr s;
    Atari8Pcm ref;
    CHECK(atari8_sapr_open(&s,data,sizeof(data),48000)==ATARI8_SAPR_OK);
    CHECK(s.nonlinear_mix);
    s.nonlinear_mix=nonlinear;
    CHECK(atari8_pcm_init(&ref,1773447u,48000u,2,true));
    atari8_pcm_set_band_limited(&ref,true);
    unsigned frames=0;
    for (unsigned i=0;i<count;++i) {
        const uint8_t level[2]={(uint8_t)(30u+((i&1u)?15u:0u)),
                                (uint8_t)((i&2u)?8u:0u)};
        const uint16_t analog[2]={atari8_test_dac_weight(206u+((i&1u)?103u:0u)),
                                  atari8_test_dac_weight((i&2u)?56u:0u)};
        for (uint32_t c=0;c<78u*114u;++c) {
            int16_t expected[2],actual[2];
            bool ready=nonlinear ? atari8_pcm_feed_u16(&ref,analog,expected)
                                 : atari8_pcm_feed(&ref,level,expected);
            if (ready) {
                CHECK(atari8_sapr_next(&s,actual)==ATARI8_SAPR_OK);
                CHECK(actual[0]==expected[0] && actual[1]==expected[1]);
                ++frames;
            }
        }
    }
    int16_t end[2];
    CHECK(frames==(uint64_t)count*78u*114u*48000u/1773447u);
    CHECK(atari8_sapr_next(&s,end)==ATARI8_SAPR_EOF);
}

static void test_time_metadata(void)
{
    static const char header[]="SAP\r\nTYPE R\r\nTIME 00:01.25 LOOP\r\n\r\n";
    uint8_t data[sizeof(header)-1+9]={0};
    memcpy(data,header,sizeof(header)-1);
    Atari8Sapr s;
    CHECK(atari8_sapr_open(&s,data,sizeof(data),48000)==ATARI8_SAPR_OK);
    CHECK(s.info.time.status==ATARI8_SAP_TIME_VALID &&
          s.info.time.duration_ms==1250u && s.info.time.loop);
    unsigned frames=0;
    int16_t frame[2];
    while (atari8_sapr_next(&s,frame)==ATARI8_SAPR_OK) ++frames;
    CHECK(frames==(uint64_t)312u*114u*48000u/1773447u);
    CHECK(s.terminal==ATARI8_SAPR_EOF);
    /* Register count controls playback even when TIME declares one ms. */
    static const char short_header[]="SAP\r\nTYPE\tR  \r\nNAME  \" A  B \" \t\r\nTIME\t0.001 LOOP  \r\n\r\n";
    uint8_t short_data[sizeof(short_header)-1+9]={0};
    memcpy(short_data,short_header,sizeof(short_header)-1);
    CHECK(atari8_sapr_open(&s,short_data,sizeof short_data,48000)==ATARI8_SAPR_OK);
    CHECK(s.info.time.status==ATARI8_SAP_TIME_VALID && s.info.time.duration_ms==1 && s.info.time.loop);
    CHECK(!strcmp(s.info.metadata.name.value," A  B ") && s.total_frames==frames);
    const char *invalid[]={"100","1.","1.1234","1.2x","0:60","1.2 LOOP LOOP","-1","1 2"};
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;++i) {
        uint8_t raw[128]={0};
        int n=snprintf((char *)raw,sizeof raw,"SAP\r\nTYPE R\r\nTIME %s\r\n\r\n",invalid[i]);
        CHECK(n>0 && (size_t)n+9<=sizeof raw);
        CHECK(atari8_sapr_open(&s,raw,(size_t)n+9,48000)==ATARI8_SAPR_OK);
        CHECK(s.info.time.status==ATARI8_SAP_TIME_INVALID && !s.info.time.loop && s.total_frames==frames);
    }
    static const char inner_tab[]="SAP\r\nTYPE R\r\nNAME \"A\tB\"\r\n\r\n123456789";
    CHECK(atari8_sapr_open(&s,(const uint8_t *)inner_tab,sizeof inner_tab-1,48000)==ATARI8_SAPR_BAD_FORMAT);
    static const char duplicate[]="SAP\r\nTYPE R\r\nTIME 00:01\r\nTIME 00:02\r\n\r\n";
    uint8_t dup[sizeof(duplicate)-1+9]={0};
    memcpy(dup,duplicate,sizeof(duplicate)-1);
    Atari8SaprInfo info;
    CHECK(atari8_sapr_parse(dup,sizeof(dup),&info)==ATARI8_SAPR_OK);
    CHECK(info.time.status==ATARI8_SAP_TIME_INVALID);
}

static void test_text_metadata(void)
{
    static const char header[]="SAP\r\nTYPE R\r\nNAME \"Stereo song\"\r\nAUTHOR \"\"\r\nDATE \"1995\"\r\n\r\n";
    uint8_t data[sizeof(header)-1+9]={0};
    memcpy(data,header,sizeof(header)-1);
    Atari8SaprInfo info;
    CHECK(atari8_sapr_parse(data,sizeof(data),&info)==ATARI8_SAPR_OK);
    CHECK(info.metadata.name.present && !info.metadata.name.truncated &&
          !strcmp(info.metadata.name.value,"Stereo song"));
    CHECK(info.metadata.author.present && info.metadata.author.value[0]=='\0');
    CHECK(info.metadata.date.present && !strcmp(info.metadata.date.value,"1995"));
}

static void test_seek(bool stereo, bool nonlinear)
{
    const char *header=stereo ?
        "SAP\r\nTYPE R\r\nSTEREO\r\nNTSC\r\nFASTPLAY 78\r\n\r\n" :
        "SAP\r\nTYPE R\r\nFASTPLAY 78\r\n\r\n";
    enum { registers=12, capacity=4096 };
    uint8_t data[512];
    size_t h=strlen(header), stride=stereo ? 18u : 9u;
    memcpy(data,header,h);
    memset(data+h,0,registers*stride);
    for (unsigned i=0;i<registers;++i) {
        uint8_t *p=data+h+i*stride;
        p[0]=(uint8_t)(31u+i*7u);
        p[1]=(uint8_t)((i&1u)?0xaf:0x8c);
        p[2]=17; p[3]=0x48;
        if(stereo) {
            p[9]=(uint8_t)(93u-i*3u);
            p[10]=0xa7; p[11]=21; p[12]=0x89;
        }
    }
    Atari8Sapr s;
    uint32_t rate=44100;
    CHECK(atari8_sapr_open(&s,data,h+registers*stride,rate)==ATARI8_SAPR_OK);
    s.nonlinear_mix=nonlinear;
    uint64_t total=(uint64_t)registers*78u*114u*rate/s.pcm.clock_hz;
    CHECK(total>200 && total<capacity && atari8_sapr_length(&s)==total);
    CHECK(atari8_sapr_tell(&s)==0);
    int16_t reference[capacity][2], sample[2];
    for(uint64_t i=0;i<total;++i) {
        CHECK(atari8_sapr_next(&s,reference[i])==ATARI8_SAPR_OK);
        CHECK(atari8_sapr_tell(&s)==i+1);
    }
    CHECK(atari8_sapr_next(&s,sample)==ATARI8_SAPR_EOF);
    const uint64_t targets[]={0,17,total/2,total-1,31,total,0};
    for(unsigned k=0;k<sizeof(targets)/sizeof(targets[0]);++k) {
        uint64_t target=targets[k];
        CHECK(atari8_sapr_seek(&s,target)==ATARI8_SAPR_OK);
        CHECK(atari8_sapr_tell(&s)==target && s.nonlinear_mix==nonlinear);
        CHECK(atari8_sapr_seek(&s,total+1)==ATARI8_SAPR_BAD_FORMAT);
        CHECK(atari8_sapr_tell(&s)==target);
        if(target==total) {
            CHECK(atari8_sapr_next(&s,sample)==ATARI8_SAPR_EOF);
        } else {
            uint64_t end=target+37<total ? target+37 : total;
            for(uint64_t i=target;i<end;++i) {
                CHECK(atari8_sapr_next(&s,sample)==ATARI8_SAPR_OK);
                CHECK(sample[0]==reference[i][0] && sample[1]==reference[i][1]);
            }
        }
    }
    CHECK(atari8_sapr_seek(&s,0)==ATARI8_SAPR_OK);
    for(uint64_t i=0;i<total;++i) {
        CHECK(atari8_sapr_next(&s,sample)==ATARI8_SAPR_OK);
        CHECK(sample[0]==reference[i][0] && sample[1]==reference[i][1]);
    }
    CHECK(atari8_sapr_next(&s,sample)==ATARI8_SAPR_EOF);
}

static void external_frames(void)
{
    const unsigned scanlines[]={1,156,312},rates[]={8000,44100};unsigned cases=0;
    for(unsigned stereo=0;stereo<2;stereo++)for(unsigned ntsc=0;ntsc<2;ntsc++)
        for(unsigned speed=0;speed<3;speed++)for(unsigned rate=0;rate<2;rate++){
            uint8_t data[256];int h=snprintf((char *)data,sizeof data,"SAP\r\nTYPE R\r\n%s%sFASTPLAY %u\r\n\r\n",
                stereo?"STEREO\r\n":"",ntsc?"NTSC\r\n":"",scanlines[speed]);CHECK(h>0);
            size_t stride=stereo?18u:9u;memset(data+h,0,3u*stride);
            for(unsigned frame=0;frame<3;frame++)for(unsigned ch=0;ch<(stereo?2u:1u);ch++){
                data[h+frame*stride+ch*9u]=(uint8_t)(71u+frame*19u+ch*7u);
                data[h+frame*stride+ch*9u+1u]=(uint8_t)(0xafu-frame*2u);
            }
            Atari8Sapr ordinary,external;
            CHECK(atari8_sapr_open(&ordinary,data,(size_t)h+3u*stride,rates[rate])==ATARI8_SAPR_OK);
            CHECK(atari8_sapr_open_frames(&external,3,scanlines[speed]*114u,ntsc!=0,stereo!=0,rates[rate])==ATARI8_SAPR_OK);
            CHECK(external.total_frames==ordinary.total_frames);
            for(;;){
                int16_t expected[2],actual[2]={1234,5678};Atari8SaprResult result;
                do{
                    result=atari8_sapr_next(&external,actual);
                    if(result==ATARI8_SAPR_NEEDS_FRAME){
                        CHECK(actual[0]==1234&&actual[1]==5678);
                        Atari8Sapr saved=external;
                        CHECK(atari8_sapr_queue_frame(&external,data+h,stride-1u)==ATARI8_SAPR_BAD_FORMAT);
                        CHECK(!memcmp(&external,&saved,sizeof saved));
                        CHECK(atari8_sapr_seek(&external,0)==ATARI8_SAPR_UNSUPPORTED&&!memcmp(&external,&saved,sizeof saved));
                        CHECK(atari8_sapr_queue_frame(&external,data+h+external.next_frame*stride,stride)==ATARI8_SAPR_OK);
                        saved=external;
                        CHECK(atari8_sapr_queue_frame(&external,data+h,stride)==ATARI8_SAPR_BAD_FORMAT&&!memcmp(&external,&saved,sizeof saved));
                    }
                }while(result==ATARI8_SAPR_NEEDS_FRAME);
                Atari8SaprResult reference=atari8_sapr_next(&ordinary,expected);
                CHECK(result==reference);
                if(result==ATARI8_SAPR_EOF)break;
                CHECK(result==ATARI8_SAPR_OK&&actual[0]==expected[0]&&actual[1]==expected[1]);
            }
            CHECK(external.position==external.total_frames&&external.next_frame==3);
            CHECK(atari8_sapr_queue_frame(&external,data+h,stride)==ATARI8_SAPR_BAD_FORMAT);
            ++cases;
        }
    printf("PASS: SAP R external register source: %u mono/stereo/PAL/NTSC/rate/interval cases, identical PCM and queue guards\n",cases);
}
int main(void)
{
    test_seek(false,false);
    test_seek(false,true);
    test_seek(true,false);
    test_seek(true,true);
    external_frames();
    test_text_metadata();
    test_time_metadata();
    CHECK(atari8_pokey_curve[0]==0 && atari8_pokey_curve[60]==65535u);
    for (unsigned i=1;i<=60;++i)
        CHECK(atari8_pokey_curve[i]>atari8_pokey_curve[i-1]);
    CHECK(atari8_pokey_curve[60]-atari8_pokey_curve[45]<
          atari8_pokey_curve[15]-atari8_pokey_curve[0]);
    test_dac_mixer(false);
    test_dac_mixer(true);
    test_file(false, false, false);
    test_file(true, true, false);
    test_file(false, false, true);
    test_file(true, true, true);
    const uint8_t bad[] = "SAP\r\nTYPE R\r\nFASTPLAY 999999999999\r\n\r\n123456789";
    const uint8_t other[] = "SAP\r\nTYPE B\r\n";
    Atari8SaprInfo i;
    CHECK(atari8_sapr_parse(bad, sizeof(bad)-1, &i) == ATARI8_SAPR_BAD_FORMAT);
    CHECK(atari8_sapr_parse(other, sizeof(other)-1, &i) == ATARI8_SAPR_UNSUPPORTED);
    puts("PASS: experimental Atari8 SAP-R");
    return 0;
}
