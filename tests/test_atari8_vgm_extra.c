#include "../src/decoders/retro/atari8/atari8_vgm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vgm_extra_fixture.h"
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} }while(0)
#ifdef VGM_LIBVGM_REFERENCE
extern void vgm_libvgm_metadata(const uint8_t *,size_t,uint32_t[2],uint16_t[2]);
#endif
static unsigned effective(unsigned raw,unsigned base)
{ return raw&0x8000u?(base*(raw&0x7fffu)+128u)/256u:raw; }
static void parsed(const uint8_t *p,size_t n,Atari8VgmInfo *info)
{
    CHECK(atari8_vgm_parse(p,n,info)==ATARI8_VGM_OK);
#ifdef VGM_LIBVGM_REFERENCE
    uint32_t clock[2];uint16_t volume[2];
    vgm_libvgm_metadata(p,n,clock,volume);
    CHECK(info->clock_hz==(clock[0]&0x3fffffffu));
    CHECK(info->second_clock_hz==(clock[1]&0x3fffffffu));
    CHECK(info->chip_volume[0]==volume[0]);
    if(info->dual_pokey)CHECK(info->chip_volume[1]==volume[1]);
#endif
}
static void metadata(void)
{
    uint8_t p[512];Atari8VgmInfo info;
    unsigned cases=0;
    /* Exhaust all 16-bit volume words; first match, ignored high flag bits,
     * unknown/linked chips and duplicate clock handling occur in each case. */
    for(unsigned dual=0;dual<2;++dual)for(unsigned raw=0;raw<65536;++raw){
        size_t n=vgm_extra_fixture(p,1789772,1773447,(uint16_t)raw,(uint16_t)(65535-raw));
        if(!dual){vgm_x32(p+0xb0,1789772);for(size_t i=256;i<n;){uint8_t op=p[i];if(op==0xbb){p[i+1]&=0x7f;i+=3;}else i+=op==0x61?3:1;}}
        parsed(p,n,&info);CHECK(info.chip_volume[0]==effective(raw,dual?128:256));
        CHECK(info.second_clock_hz==(dual?1773447u:0));
        if(dual)CHECK(info.chip_volume[1]==effective(65535-raw,128));
        ++cases;
    }
    size_t n=vgm_extra_fixture(p,1789772,1773447,0x8100,128);
    /* Main header ends at extra start: its nonzero clock table bytes must
     * not be interpreted as foreign clocks at C0 and beyond. */
    parsed(p,n,&info);CHECK(info.chip_volume[0]==128&&info.chip_volume[1]==128);
    for(unsigned version=0x170;version<=0x171;++version){
        vgm_x32(p+8,version);parsed(p,n,&info);
    }
    for(unsigned size=4;size<=16;++size){
        vgm_extra_fixture(p,1789772,1773447,0x8100,128);vgm_x32(p+0xc0,size);
        parsed(p,n,&info);CHECK(info.second_clock_hz==(size>=8?1773447u:1789772u));
        CHECK(info.chip_volume[0]==128);
    }
    /* Empty lists and null pointers are valid neutral extensions. */
    vgm_extra_fixture(p,1789772,1773447,64,256);p[0xcc]=p[0xdc]=0;parsed(p,n,&info);
    CHECK(info.second_clock_hz==1789772&&info.chip_volume[0]==128&&info.chip_volume[1]==128);
    vgm_x32(p+0xc4,0);vgm_x32(p+0xc8,0);parsed(p,n,&info);
    /* Extra headers may start later than C0. Move both header and lists;
     * offsets remain relative to each individual pointer field. */
    vgm_extra_fixture(p,1789772,1773447,64,256);
    memmove(p+0xd0,p+0xc0,0x2d);memset(p+0xc0,0,16);vgm_x32(p+0xbc,20);
    parsed(p,n,&info);CHECK(info.second_clock_hz==1773447&&info.chip_volume[0]==64&&info.chip_volume[1]==256);
    vgm_extra_fixture(p,1789772,0x40000000u|1773447,64,256);
    parsed(p,n,&info);CHECK(info.second_clock_hz==1773447);
    /* A table for an absent second chip is metadata, not activation. */
    vgm_x32(p+0xb0,1789772);vgm_x32(p+0xd3,UINT32_MAX);
    for(size_t i=256;i<n;){uint8_t op=p[i];if(op==0xbb){p[i+1]&=0x7f;i+=3;}else i+=op==0x61?3:1;}
    parsed(p,n,&info);CHECK(info.second_clock_hz==0&&info.chip_volume[0]==64);
    /* Maximum counted tables, with active entries at the very end. */
    uint8_t large[8192];memset(large,0,sizeof large);
    vgm_extra_fixture(p,1789772,1773447,64,256);memcpy(large,p,0xc0);
    memcpy(large+4096,p+256,n-256);size_t big_n=4096+n-256;
    vgm_x32(large+4,(uint32_t)big_n-4);vgm_x32(large+0x34,4096-0x34);
    vgm_x32(large+0x1c,4096+12-0x1c);vgm_x32(large+0xc0,12);
    vgm_x32(large+0xc4,0x200-0xc4);vgm_x32(large+0xc8,0x800-0xc8);
    large[0x200]=large[0x800]=255;
    for(unsigned i=0;i<255;++i){large[0x201+i*5]=0xff;large[0x801+i*4]=0xff;}
    large[0x201+254*5]=0x1e;vgm_x32(large+0x202+254*5,1773447);
    large[0x801+253*4]=0x1e;large[0x803+253*4]=64;
    large[0x801+254*4]=0x1e;large[0x802+254*4]=1;large[0x804+254*4]=1;
    parsed(large,big_n,&info);CHECK(info.second_clock_hz==1773447&&info.chip_volume[0]==64&&info.chip_volume[1]==256);
    for(unsigned bad=0;bad<15;++bad){
        vgm_extra_fixture(p,1789772,1773447,64,256);
        Atari8VgmResult expected=ATARI8_VGM_BAD_FORMAT;
        switch(bad){
        case 0:vgm_x32(p+0xbc,1);break;
        case 1:vgm_x32(p+0xbc,UINT32_MAX);break;
        case 2:vgm_x32(p+0xbc,256-0xbc);break;
        case 3:vgm_x32(p+0xc0,3);break;
        case 4:vgm_x32(p+0xc0,65);break;
        case 5:vgm_x32(p+0xc4,UINT32_MAX);break;
        case 6:vgm_x32(p+0xc8,UINT32_MAX);break;
        case 7:p[0xcc]=255;break;
        case 8:p[0xdc]=255;break;
        case 9:vgm_x32(p+0xc4,256-0xc4);break;
        case 10:vgm_x32(p+0xc8,255-0xc8);p[255]=1;break;
        case 11:vgm_x32(p+0xd3,0);expected=ATARI8_VGM_UNSUPPORTED;break;
        case 12:vgm_x32(p+0xd3,20000001);expected=ATARI8_VGM_UNSUPPORTED;break;
        case 13:vgm_x32(p+0xd3,0x80000000u|1773447);expected=ATARI8_VGM_UNSUPPORTED;break;
        case 14:vgm_x32(p+8,0x161);expected=ATARI8_VGM_UNSUPPORTED;break;
        }
        memset(&info,0xa5,sizeof info);Atari8VgmInfo old=info;
        CHECK(atari8_vgm_parse(p,n,&info)==expected);CHECK(!memcmp(&info,&old,sizeof info));
    }
    printf("PASS: VGM extra-header metadata: %u exhaustive mono/dual volume words, bounded relative pointers, versions, duplicate/absent/linked entries, atomic failures\n",cases);
}
static void project(uint8_t *p,size_t n,unsigned chip,uint32_t clock)
{
    vgm_x32(p+0xbc,0);memset(p+0xc0,0,64);vgm_x32(p+0xb0,clock);
    for(size_t i=256;i<n;){uint8_t op=p[i];if(op==0xbb){if((p[i+1]>>7)!=chip)p[i]=0x40;else p[i+1]&=0x7f;i+=3;}else i+=op==0x61?3:1;}
}
static void pcm(void)
{
    static const uint32_t clocks[][2]={{1789772,1773447},{1773447,1789773},{192000,20000000},{20000000,192000},{1789772,1789772}};
    static const uint32_t rates[]={8000,44100,48000,192000};
    static const uint16_t volumes[][2]={{0x8100,128},{64,256},{0,0x8001},{0x7fff,0xffff},{0x8080,64}};
    unsigned cases=0;uint64_t frames=0;
    for(unsigned c=0;c<5;++c)for(unsigned r=0;r<4;++r)for(unsigned v=0;v<5;++v)for(unsigned mode=0;mode<3;++mode){
        uint8_t p[512],m[2][512];size_t n=vgm_extra_fixture(p,clocks[c][0],clocks[c][1],volumes[v][0],volumes[v][1]);p[0x7c]=0xff;
        Atari8Vgm dual,mono[2];CHECK(atari8_vgm_open(&dual,p,n,rates[r])==ATARI8_VGM_OK);
        for(unsigned ch=0;ch<2;++ch){memcpy(m[ch],p,n);project(m[ch],n,ch,clocks[c][ch]);CHECK(atari8_vgm_open(&mono[ch],m[ch],n,rates[r])==ATARI8_VGM_OK);}
        if(mode==1){CHECK(atari8_vgm_set_loops(&dual,2)==ATARI8_VGM_OK);for(unsigned ch=0;ch<2;++ch)CHECK(atari8_vgm_set_loops(&mono[ch],2)==ATARI8_VGM_OK);}
        if(mode==2){CHECK(atari8_vgm_set_infinite(&dual)==ATARI8_VGM_OK);for(unsigned ch=0;ch<2;++ch)CHECK(atari8_vgm_set_infinite(&mono[ch])==ATARI8_VGM_OK);}
        uint64_t count=mode==2?rates[r]/15u:dual.length;CHECK(count<20000);
        int16_t *history=malloc((size_t)count*2*sizeof *history);CHECK(history);
        for(uint64_t i=0;i<count;++i){int16_t out[2];CHECK(atari8_vgm_next(&dual,out)==ATARI8_VGM_OK);
            for(unsigned ch=0;ch<2;++ch){int16_t one[2];mono[ch].gain=mono[ch].lane_gain[0]*effective(volumes[v][ch],128)/128.0;
                CHECK(atari8_vgm_next(&mono[ch],one)==ATARI8_VGM_OK);CHECK(out[ch]==one[0]);history[i*2+ch]=out[ch];}
            ++frames;
        }
        if(mode!=2){int16_t out[2]={123,456};CHECK(atari8_vgm_next(&dual,out)==ATARI8_VGM_EOF&&out[0]==123&&out[1]==456);}
        Atari8Vgm before=dual;CHECK(atari8_vgm_seek(&dual,dual.length==UINT64_MAX?dual.seek_limit+1:dual.length+1)!=ATARI8_VGM_OK);CHECK(!memcmp(&before,&dual,sizeof dual));
        uint64_t targets[]={count/2,0,count-1};
        for(unsigned j=0;j<3;++j){CHECK(atari8_vgm_seek(&dual,targets[j])==ATARI8_VGM_OK);int16_t out[2];CHECK(atari8_vgm_next(&dual,out)==ATARI8_VGM_OK);CHECK(!memcmp(out,history+targets[j]*2,sizeof out));}
        free(history);++cases;
    }
    printf("PASS: VGM extra-header PCM: %u dual versus projected mono configurations, %llu frames, independent clocks/gains, finite/infinite loops, reset/seek/EOF\n",cases,(unsigned long long)frames);
}
static void mono_pcm(void)
{
    static const uint16_t volumes[]={0,1,128,256,32767,0x8001,0x8080,0x8100,0xffff};
    static const uint32_t rates[]={8000,44100,48000,192000};
    unsigned cases=0;uint64_t frames=0;
    for(unsigned r=0;r<4;++r)for(unsigned v=0;v<sizeof volumes/sizeof volumes[0];++v){
        uint8_t p[512],plain[512];size_t n=vgm_extra_fixture(p,1789772,1773447,volumes[v],128);
        memcpy(plain,p,n);project(plain,n,0,1789772);
        /* Keep the extra header while using only chip zero's command stream. */
        memcpy(p+256,plain+256,n-256);vgm_x32(p+0xb0,1789772);
        p[0x7c]=plain[0x7c]=0x20;
        Atari8Vgm actual,expected;CHECK(atari8_vgm_open(&actual,p,n,rates[r])==ATARI8_VGM_OK);
        CHECK(atari8_vgm_open(&expected,plain,n,rates[r])==ATARI8_VGM_OK);
        expected.gain*=effective(volumes[v],256)/256.0;
        for(uint64_t i=0;i<actual.length;++i){int16_t a[2],b[2];
            CHECK(atari8_vgm_next(&actual,a)==ATARI8_VGM_OK&&atari8_vgm_next(&expected,b)==ATARI8_VGM_OK);
            CHECK(a[0]==b[0]&&a[1]==0&&b[1]==0);++frames;
        }
        int16_t out[2];CHECK(atari8_vgm_next(&actual,out)==ATARI8_VGM_EOF);
        CHECK(atari8_vgm_seek(&actual,0)==ATARI8_VGM_OK);
        Atari8Vgm fresh;CHECK(atari8_vgm_open(&fresh,p,n,rates[r])==ATARI8_VGM_OK);
        int16_t again[2];CHECK(atari8_vgm_next(&actual,out)==ATARI8_VGM_OK&&atari8_vgm_next(&fresh,again)==ATARI8_VGM_OK);
        CHECK(!memcmp(out,again,sizeof out));++cases;
    }
    printf("PASS: VGM mono extra-header PCM: %u configurations, %llu frames, absolute/relative/mute/clip, four rates, EOF/reset\n",cases,(unsigned long long)frames);
}
int main(int argc,char **argv)
{
    CHECK(argc==1||(argc==2&&(!strcmp(argv[1],"--metadata-only")||!strcmp(argv[1],"--mono-only"))));
    setvbuf(stdout,NULL,_IOLBF,0);
    if(argc==1||!strcmp(argv[1],"--metadata-only"))metadata();
    if(argc==1)pcm();
    if(argc==1||!strcmp(argv[1],"--mono-only"))mono_pcm();
    return 0;
}
