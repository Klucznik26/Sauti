#include "../src/decoders/retro/atari8/atari8_rmt_voice.h"
#include "../src/decoders/retro/atari8/atari8_core.h"
#include "../src/decoders/retro/atari8/atari8_pcm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static bool write_fixture(const char *path)
{
    uint8_t f[6+0x33]={0};
    uint8_t *m=f+6;
    FILE *file;
    bool ok;
    f[0]=f[1]=0xff; f[3]=0x40; f[4]=0x32; f[5]=0x40;
    memcpy(m,"RMT4",4); m[4]=64; m[5]=4; m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x12; m[11]=0x40;
    m[12]=0x13; m[13]=0x40; m[14]=0x2b; m[15]=0x40;
    m[0x10]=0x14; m[0x11]=0x40; m[0x12]=0x27; m[0x13]=0x40;
    m[0x14]=12; m[0x15]=12; m[0x16]=16; m[0x17]=13;
    m[0x21]=0xff; m[0x22]=0x1a; m[0x23]=60;
    m[0x24]=0xff; m[0x25]=0x70; m[0x26]=0x80;
    m[0x27]=0xc0; m[0x28]=3; m[0x29]=0x3e; m[0x2a]=63;
    m[0x2b]=0; m[0x2c]=m[0x2d]=m[0x2e]=0xff;
    m[0x2f]=0xfe; m[0x30]=0; m[0x31]=0x2b; m[0x32]=0x40;
    file=fopen(path,"wb");
    if (!file) return false;
    ok=fwrite(f,1,sizeof(f),file)==sizeof(f);
    if (fclose(file)) ok=false;
    return ok;
}

static void test_note_table(void)
{
    uint8_t data[20]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[12]=0; data[13]=1;
    data[14]=data[17]=0xff; data[15]=data[18]=0x0a;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=13; instrument.table_loop=12;
    instrument.envelope_end=17; instrument.envelope_loop=14;
    instrument.table_control=1; /* each table value lasts two ticks */
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    const uint8_t relative[]={60,60,57,57,60,60};
    for (unsigned i=0;i<sizeof(relative);++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==relative[i]);
    instrument.table_control=0x40; /* accumulate note offsets */
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    const uint8_t cumulative[]={60,57,57,53,53,50};
    for (unsigned i=0;i<sizeof(cumulative);++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==cumulative[i]);
    instrument.table_control=0xc0; /* accumulate frequency offsets */
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    const uint8_t frequencies[]={60,61,61,62,62,63};
    for (unsigned i=0;i<sizeof(frequencies);++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==frequencies[i]);
    instrument.table_end=instrument.table_loop=12;
    data[12]=1;
    data[13]=data[16]=0xff; data[14]=data[17]=0x0a; data[15]=data[18]=0;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    /* For a single table entry, cumulative mode stays constant. */
    for (unsigned mode=0;mode<2;++mode) {
        instrument.table_control=(uint8_t)(mode ? 0xc0 : 0x40);
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
        for (unsigned i=0;i<8;++i)
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==(mode ? 61 : 57));
    }
    instrument.table_end=13;
    instrument.table_loop=14;
    instrument.envelope_end=17; instrument.envelope_loop=14;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_BAD_FORMAT);
}

static void test_legacy_instrument_layout(void)
{
    static const uint8_t commands[]={0x0a,0x1a,0x2a,0x4a,0x5a,0x6a,0x7a};
    for (unsigned length=1;length<=8;++length) {
        for (unsigned mode=0;mode<4;++mode) {
            uint8_t modern[128]={0}, legacy[128]={0};
            Atari8RmtInstrument a={0}, b;
            Atari8RmtVoice va,vb;
            Atari8RmtVoiceOutput oa,ob;
            a.data=modern; a.size=sizeof(modern);
            a.table_end=(uint8_t)(11u+length); a.table_loop=(uint8_t)(12u+length/2u);
            if (length==1u) a.table_loop=12;
            a.envelope_end=(uint8_t)(12u+length+3u*31u);
            a.envelope_loop=(uint8_t)(12u+length+3u*9u);
            a.table_control=(uint8_t)(mode*64u+1u); a.delay=3; a.vibrato=2; a.frequency_shift=1;
            for (unsigned i=0;i<length;++i) modern[12u+i]=legacy[i]=(uint8_t)(i%3u);
            for (unsigned i=0;i<32;++i) {
                unsigned x=12u+length+3u*i, y=16u+3u*i;
                modern[x]=legacy[y]=(uint8_t)(0xf0u|(i&15u));
                modern[x+1u]=legacy[y+1u]=commands[i%sizeof(commands)];
                modern[x+2u]=legacy[y+2u]=(uint8_t)(i+1u);
            }
            b=a; b.data=legacy; b.legacy_v0=true;
            CHECK(atari8_rmt_voice_init_note(&va,&a,24)==ATARI8_RMT_OK);
            CHECK(atari8_rmt_voice_init_note(&vb,&b,24)==ATARI8_RMT_OK);
            /* Compare instrument layout decoding from equal table state.
             * v0 initializes this state before PLAY; v1 normally starts it
             * in PLAY. Their startup timing is deliberately not equivalent. */
            va.table_value=modern[12];
            va.table_ticks=a.table_control&0x3fu;
            va.table_offset=length>1u ? 13u : 12u;
            for (unsigned tick=0;tick<160;++tick) {
                CHECK(atari8_rmt_voice_tick(&va,12,&oa)==ATARI8_RMT_OK);
                CHECK(atari8_rmt_voice_tick(&vb,12,&ob)==ATARI8_RMT_OK);
                CHECK(oa.audf==ob.audf && oa.audc==ob.audc && oa.audf_low==ob.audf_low &&
                      oa.filter_offset==ob.filter_offset && oa.linked==ob.linked && oa.filter==ob.filter);
            }
        }
    }
}

/* Literal startup sequences derived from historical rmtplayr.a65:
 * InitOfNewSetInstrumentsOnly preloads entry zero; InstrumentsEffects
 * decrements the initial counter before advancing to subsequent entries. */
static void test_legacy_table_startup(void)
{
    uint8_t bytes[22]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    static const uint8_t relative[]={60,57,57,60,60,57};
    static const uint8_t cumulative[]={61,61,62,62,63,63};
    bytes[1]=1; bytes[16]=bytes[19]=0xff;
    bytes[17]=bytes[20]=0x0a;
    instrument.data=bytes; instrument.size=sizeof bytes;
    instrument.legacy_v0=true;
    instrument.table_end=13; instrument.table_loop=12;
    instrument.envelope_end=17; instrument.envelope_loop=14;
    instrument.table_control=1;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    for (unsigned i=0;i<sizeof relative;++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==relative[i]);
    instrument.table_control=0xc0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    for (unsigned i=0;i<sizeof cumulative;++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==cumulative[i]);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    bytes[0]=1;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    for (unsigned i=0;i<16;++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==61);
}

static void test_command7_audctl(void)
{
    uint8_t bytes[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    Atari8RmtTuning tuning={0};
    instrument.data=bytes; instrument.size=sizeof(bytes);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    instrument.audctl=4;
    bytes[13]=bytes[16]=0xff; bytes[14]=bytes[17]=0x7a;
    bytes[15]=0x80; bytes[18]=0xff;
    tuning.present=ATARI8_RMT_COMMAND7_AUDCTL;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
          voice.audctl==0x80 && voice.note==24 && out.audc==0xaf);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
          voice.audctl==0x80 && voice.note==24 && out.audc==0xff);
    bytes[15]=0xfe;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
          voice.audctl==0x80 && voice.note==24 && out.audc==0xaf);
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && voice.note==0xfe);
}

static void test_frequency_modulation(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff; data[14]=data[17]=0x0a;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    instrument.delay=2; instrument.frequency_shift=1;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    const uint8_t expected[]={60,61,62,63,64};
    for (unsigned i=0;i<sizeof(expected);++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==expected[i]);
    instrument.vibrato=4;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_UNSUPPORTED);
    instrument.delay=0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    for (unsigned i=0;i<5;++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==60);
    instrument.delay=2; instrument.frequency_shift=0; instrument.vibrato=3;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    const uint8_t vib[]={60,61,62,62,61,60,59,58,58,59,60,61};
    for (unsigned i=0;i<sizeof(vib);++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==vib[i]);
}

static void test_standard_distortions(void)
{
    static const uint8_t distortions[]={0,2,4,8,10};
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned i=0;i<sizeof(distortions);++i) {
        data[14]=data[17]=distortions[i];
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK &&
              atari8_rmt_voice_tick(&voice,12,&out)==ATARI8_RMT_OK &&
              out.audf==60 && out.audc==(uint8_t)((distortions[i]<<4)|12));
    }
    data[14]=data[17]=0x6a; data[15]=0; data[18]=255;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    for (unsigned i=0;i<4;++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
              out.audf==60 && out.audc==0xaf);
}

static void test_linked_bass(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff; data[14]=data[17]=6;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned note=0;note<=60;++note) {
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,(uint8_t)note)==ATARI8_RMT_OK);
        voice.channel=1;
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked && out.audc==0xcf);
        unsigned divisor=((unsigned)out.audf<<8 | out.audf_low)+7u;
        CHECK(divisor%3u!=0u && divisor%5u!=0u);
    }
    const uint8_t check_notes[]={0,1,5,13,27,28,41,44,60};
    const uint16_t check_dividers[]={0x0df2,0x0d33,0x0a8c,0x06ae,0x02f4,0x02c8,0x014e,0x0115,0x006a};
    for (unsigned i=0;i<sizeof(check_notes);++i) {
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,check_notes[i])==ATARI8_RMT_OK);
        voice.channel=1;
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
              (((unsigned)out.audf<<8)|out.audf_low)==check_dividers[i]);
    }
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && !out.linked && out.audc==0xcf);
    uint8_t bass8;
    bass8=95; /* standard-driver fallback; approximate helper stays independent */
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked);
    CHECK(atari8_rmt_voice_tick(&voice,0,&out)==ATARI8_RMT_OK && !out.linked &&
          out.audf==bass8 && out.audc==0xc0);
    Atari8RmtVoiceOutput base;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    CHECK(atari8_rmt_voice_tick(&voice,15,&base)==ATARI8_RMT_OK && base.linked);
    CHECK(base.audf==0x03 && base.audf_low==0x84);
    uint16_t physical;
    CHECK(atari8_rmt_approx_bass16_frequency(24,&physical)==ATARI8_RMT_OK && physical==0x038a);
    for (unsigned command=1;command<=4;++command) {
        if (command==3) continue;
        data[14]=(uint8_t)((command<<4)|6u); data[15]=2;
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
        voice.channel=1;
        for (unsigned tick=0;tick<5;++tick) {
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
                  out.audf==base.audf && out.audf_low==base.audf_low && out.audc==0xcf);
        }
    }
    data[14]=0x76; data[15]=0x80;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf==base.audf && out.audf_low==base.audf_low && out.audc==0xff);
    data[14]=0x46; data[15]=2; data[17]=0x0a;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf==base.audf && out.audf_low==base.audf_low);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && !out.linked && out.audf==62);
    data[14]=data[17]=6; data[15]=0;
    instrument.delay=1; instrument.frequency_shift=2; instrument.vibrato=3;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    for (unsigned tick=0;tick<5;++tick)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
              out.audf==base.audf && out.audf_low==base.audf_low);
    instrument.delay=0; instrument.frequency_shift=0; instrument.vibrato=0;
    data[14]=0x57; data[15]=0; data[17]=0x0b; data[18]=0;
    uint8_t target=95;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf==base.audf && out.audf_low==base.audf_low);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && !out.linked && out.audf==target);
    data[15]=0x12;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && !out.linked && out.audf==4);
}

static void test_direct_bass(void)
{
    const uint8_t distortions[]={6,12,14}, parameters[]={0,1,60,255};
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out, first={0};
    data[13]=data[16]=0xff;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned ch=0;ch<4;++ch) for (unsigned d=0;d<3;++d)
        for (unsigned p=0;p<4;++p) {
            data[14]=data[17]=(uint8_t)(0x10u|distortions[d]);
            data[15]=data[18]=parameters[p];
            CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
            voice.channel=(uint8_t)ch;
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0xcf);
            if (distortions[d]==6u && (ch&1u)) {
                CHECK(out.linked);
                if (!p) first=out;
                else CHECK(out.audf==first.audf && out.audf_low==first.audf_low);
            } else CHECK(!out.linked && out.audf==parameters[p]);
        }
}

static void test_portamento(void)
{
    uint8_t data[22]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=data[19]=0xff;
    data[14]=0x5b; data[15]=0;       /* initialize at note 24 */
    data[17]=0x3b; data[18]=12;      /* transpose to note 36 */
    data[20]=0x5b; data[21]=0x12;    /* move by two per tick */
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=19; instrument.envelope_loop=16;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    const uint8_t expected[]={60,60,58,56,54,52};
    for (unsigned i=0;i<sizeof(expected);++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==expected[i]);
    data[18]=(uint8_t)-12; /* descend in pitch, so divider increases */
    data[21]=0x23; /* three every other tick */
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,36)==ATARI8_RMT_OK);
    const uint8_t up[]={29,29,29,32,32,35};
    for (unsigned i=0;i<sizeof(up);++i)
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==up[i]);
}

static void test_portamento_frequency_table(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[12]=2; data[13]=data[16]=0xff;
    data[14]=0x5a; data[15]=0;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    instrument.table_control=0x80;
    for (unsigned command=0;command<8;++command) {
        data[17]=(uint8_t)((command<<4)|0x0b);
        data[18]=(uint8_t)(command==7 ? 0x80 : 2);
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==62);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
              out.audf==(command==4 ? 64 : 62));
    }
    /* A portamento flag before its first target has been established does
     * not itself apply the frequency table to the initial zero value. */
    data[14]=0x0b; data[15]=0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==0);
    /* Joined command 5 initializes the target for the following unjoined
     * portamento step, including the frequency-table offset. */
    data[14]=0x56; data[15]=0; data[17]=0x0b; data[18]=0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && !out.linked && out.audf==97);
}

static void test_linked_direct_reuses_resolved_note(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtTuning tuning={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[12]=2; data[13]=data[16]=0xff;
    data[14]=0x16; data[17]=0x06;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    tuning.present=ATARI8_RMT_TUNING_BASS16;
    for (unsigned i=0;i<61;++i) tuning.bass16[i]=(uint16_t)(0x1200u+i);
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1; voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked && out.audf_low==24);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked && out.audf_low==26);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked && out.audf_low==26);
    /* The joined direct command bypasses invalid-note muting and writes
     * zero to both dividers while keeping the waveform and volume. */
    data[14]=0x16;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1; voice.resolved_note=145;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf_low==0 && out.audf==0 && out.audc==0xcf);
    instrument.table_control=0x80;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1; voice.resolved_note=145; voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf_low==24 && out.audf==0x12 && out.audc==0xcf);
}

static void test_linked_set_note_frequency_table(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtTuning tuning={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff; data[14]=data[17]=0x76;
    data[15]=data[18]=18;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    tuning.present=ATARI8_RMT_TUNING_BASS16;
    for (unsigned i=0;i<61;++i) tuning.bass16[i]=(uint16_t)(0x1200u+i);
    for (unsigned frequency_table=0;frequency_table<2;++frequency_table) {
        instrument.table_control=frequency_table ? 0x80u : 0u;
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,28)==ATARI8_RMT_OK);
        voice.channel=1; voice.tuning=&tuning;
        for (unsigned tick=0;tick<3;++tick)
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
                  out.audf_low==(frequency_table ? 28 : 18));
        CHECK(voice.note==18);
    }
    instrument.table_control=0x80u;
    for (unsigned command=0;command<8;++command) {
        data[14]=data[17]=(uint8_t)((command<<4)|6u);
        data[15]=data[18]=2;
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,28)==ATARI8_RMT_OK);
        voice.channel=1; voice.tuning=&tuning;
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
              out.linked && out.audf_low==28);
    }
}

static void test_out_of_range_notes(void)
{
    const uint8_t distortions[]={0,6,10,12,14};
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff; data[15]=data[18]=255;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    instrument.delay=1; instrument.vibrato=3;
    for (unsigned channel=0;channel<4;++channel)
        for (unsigned i=0;i<sizeof(distortions);++i)
            for (unsigned porta=0;porta<2;++porta) {
                data[14]=data[17]=(uint8_t)(0x70u|distortions[i]|porta);
                CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
                voice.channel=(uint8_t)channel;
                CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
                      !out.linked && out.audc==0 && out.audf==(uint8_t)(1u+
                      (!porta && (distortions[i]==6 || distortions[i]==12) ? 7u : 0u)));
            }
}

static void test_portamento_overflow_frequency_table(void)
{
    static const uint8_t notes[]={61,62,63,64};
    static const uint8_t distortion[]={0,6,14};
    static const uint8_t expected[3][4]={{1,0,0,13},{9,8,7,255},{2,1,0,243}};
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff; data[14]=0x7a;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    instrument.table_control=0x80;
    for (unsigned d=0;d<3;++d) for (unsigned n=0;n<4;++n) {
        data[15]=notes[n]; data[17]=(uint8_t)(0x51u|distortion[d]);
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,34)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0 &&
              out.audf==expected[d][n]);
    }
    /* Reach 128 with command 3: command 7's 0x80 parameter means DAC. */
    data[14]=0x3a; data[15]=94; data[17]=0x57;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,34)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==243);
    data[17]=0x5f;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,34)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==13);
    data[15]=158; data[17]=0x57;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,34)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==13);
    /* Overflow beyond the last divider table reaches the 16x16 volume
     * multiplication table, with different offsets by distortion. */
    for (unsigned d=0;d<2;++d) {
        unsigned base=d ? 192u : 128u, count=d ? 64u : 128u;
        data[17]=(uint8_t)(d ? 0x5f : 0x51);
        for (unsigned i=0;i<count;++i) {
            data[15]=(uint8_t)(base+i-34u);
            CHECK(atari8_rmt_voice_init_note(&voice,&instrument,34)==ATARI8_RMT_OK);
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0 &&
                  out.audf==((i>>4)*(i&15u)+7u)/15u);
        }
    }
    /* An empty optional tuning is equivalent to no override. */
    Atari8RmtTuning empty={0};
    data[15]=94; data[17]=0x57;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,34)==ATARI8_RMT_OK);
    voice.tuning=&empty;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==243);
    /* Explicit overflow tables cover the full 61..255 note range and
     * take precedence over the built-in driver's memory-layout model. */
    {
        Atari8RmtTuning tuning={0};
        tuning.present=ATARI8_RMT_TUNING_OVERFLOW; tuning.overflow_mask=1u<<5;
        tuning.overflow[5][0]=42; tuning.overflow[5][194]=25;
        data[14]=0x3a; data[17]=0x5b; data[18]=0;
        for (unsigned i=0;i<2;++i) {
            data[15]=(uint8_t)(i ? 255u : 61u);
            CHECK(atari8_rmt_voice_init_note(&voice,&instrument,0)==ATARI8_RMT_OK);
            voice.tuning=&tuning;
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0 && out.audf==(i ? 25u : 42u));
        }
        tuning.overflow_mask=0; data[15]=61;
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,0)==ATARI8_RMT_OK);
        voice.tuning=&tuning;
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==1);
    }
    data[15]=94; data[17]=0x57;
    empty.present=ATARI8_RMT_HOLD_LINKED_VOICE|ATARI8_RMT_MUTE_LINKED_DAC|ATARI8_RMT_LINKED_FILTER_PRIORITY;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,34)==ATARI8_RMT_OK);
    voice.tuning=&empty;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audc==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==243);
}

static void test_custom_tuning(void)
{
    Atari8RmtTuning tuning={0};
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    tuning.present=ATARI8_RMT_TUNING_PURE|ATARI8_RMT_TUNING_BASS_C|
                   ATARI8_RMT_TUNING_BASS_E|ATARI8_RMT_TUNING_BASS16;
    for (unsigned note=0;note<=60;++note) {
        tuning.pure[note]=(uint8_t)(note+1u);
        tuning.bass_c[note]=(uint8_t)(note+64u);
        tuning.bass_e[note]=(uint8_t)(note+128u);
        tuning.bass16[note]=(uint16_t)(0x1200u+note);
    }
    data[13]=data[16]=0xff;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned note=0;note<=60;++note) {
        const uint8_t distortions[]={10,12,14,6};
        const uint8_t expected[]={tuning.pure[note],tuning.bass_c[note],tuning.bass_e[note],(uint8_t)(tuning.bass16[note]>>8)};
        for (unsigned i=0;i<4;++i) {
            data[14]=data[17]=distortions[i];
            CHECK(atari8_rmt_voice_init_note(&voice,&instrument,(uint8_t)note)==ATARI8_RMT_OK);
            voice.channel=1; voice.tuning=&tuning;
            CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==expected[i]);
            CHECK(i!=3 || (out.linked && out.audf_low==(uint8_t)tuning.bass16[note]));
        }
    }
    data[14]=0x57; data[15]=0; data[17]=0x0b;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1; voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==tuning.bass_c[24]);
    const uint8_t defaults[]={0x00,0x02,0x04,0x4a,0x08,0x0a,0x1c,0x2c};
    tuning.present|=ATARI8_RMT_TUNING_DISPATCH|ATARI8_RMT_TUNING_PER_DISTORTION;
    memcpy(tuning.dispatch,defaults,sizeof(defaults));
    tuning.per_distortion_mask=1u<<1; tuning.per_distortion[1][24]=7;
    data[14]=data[17]=2; data[15]=data[18]=0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==7 && out.audc==0x2f);
    data[14]=data[17]=6;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && !out.linked &&
          out.audf==tuning.pure[24] && out.audc==0xaf);
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1; voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf_low==(uint8_t)tuning.bass16[24] && out.audc==0xaf);
    tuning.present|=ATARI8_RMT_TUNING_PER_DISTORTION16;
    for (unsigned i=0;i<8;++i) {
        tuning.dispatch[i]=0x4a;
        tuning.per_distortion16_mask=(uint8_t)(1u<<i);
        tuning.per_distortion16[i][24]=(uint16_t)(0x3400u+i);
        data[14]=data[17]=(uint8_t)(2u*i);
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
        voice.channel=1; voice.tuning=&tuning;
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
              out.audf==0x34 && out.audf_low==i);
        tuning.per_distortion16_mask=0;
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
        voice.channel=1; voice.tuning=&tuning;
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
              out.audf==0x12 && out.audf_low==24);
    }
    memcpy(tuning.dispatch,defaults,sizeof(defaults));
    data[14]=data[17]=6;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
    voice.channel=1; voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,0,&out)==ATARI8_RMT_OK && !out.linked &&
          out.audf==tuning.pure[24] && out.audc==0xa0);
    tuning.present|=ATARI8_RMT_TUNING_SILENT8|ATARI8_RMT_TUNING_SILENT16;
    tuning.silent8[3]=5; tuning.silent16[3]=0x02c0; tuning.silent16_mask=1u<<3;
    data[14]=data[17]=6; data[15]=data[18]=1;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,60)==ATARI8_RMT_OK);
    voice.channel=1; voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf_low==0xc0 && out.audf==2 && out.audc==0);
    data[14]=data[17]=7;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,60)==ATARI8_RMT_OK);
    voice.channel=1; voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.linked &&
          out.audf_low==0xc0 && out.audf==0 && out.audc==0);
    data[14]=data[17]=6;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,60)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && !out.linked && out.audf==5 && out.audc==0);
}

static void test_high_pure_fallback(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff; data[14]=data[17]=10;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned note=42;note<=60;++note) {
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,(uint8_t)note)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==62u-note);
    }
    const uint8_t notes[]={5,6,36,39};
    const int correction[]={-1,1,-1,-1};
    for (unsigned i=0;i<4;++i) {
        uint8_t equal;
        CHECK(atari8_rmt_equal_pure_frequency(notes[i],&equal)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,notes[i])==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
              out.audf==(uint8_t)((int)equal+correction[i]));
    }
}

static void test_standard_bass_c(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    /* Exhaustive standard-driver reference across the supported note range. */
    const uint8_t dividers[]={
        191,182,170,161,152,143,137,128,242,230,218,206,
        191,182,170,161,152,143,137,128,122,113,107,101,
        95,92,86,80,77,71,68,62,60,56,53,50,
        47,45,42,40,37,35,33,31,29,28,26,24,
        23,22,20,19,18,17,16,15,14,13,12,11,
        10
    };
    data[13]=data[16]=0xff; data[14]=data[17]=12;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned note=0;note<sizeof(dividers);++note) {
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,(uint8_t)note)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
              out.audf==dividers[note] && out.audc==0xcf);
    }
}

static void test_standard_bass_e(void)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    /* Exhaustive standard-driver reference across the supported note range. */
    const uint8_t dividers[]={
        255,241,228,216,202,192,181,171,162,153,142,135,
        127,121,115,112,102,97,90,85,82,75,72,67,
        63,60,57,55,51,48,45,42,40,37,36,33,
        31,30,28,27,25,23,22,21,19,18,17,16,
        15,14,13,12,11,10,9,8,7,6,5,4,
        3
    };
    data[13]=data[16]=0xff; data[14]=data[17]=14;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned note=0;note<sizeof(dividers);++note) {
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,(uint8_t)note)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
              out.audf==dividers[note] && out.audc==0xcf);
    }
}

static void test_dac_distortion_tuning(void)
{
    uint8_t data[19]={0};
    const uint8_t expected[]={60,60,60,95,60,60,95,63};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    Atari8RmtVoiceOutput out;
    data[13]=data[16]=0xff;
    data[15]=data[18]=0x80;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    for (unsigned i=0;i<8;++i) {
        data[14]=data[17]=(uint8_t)(0x70u+2u*i);
        CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK &&
              !out.linked && out.audf==expected[i] && out.audc==0xff);
    }
}

static void test_custom_dispatch(void)
{
    static const uint8_t defaults[]={0x00,0x02,0x04,0x3c,0x08,0x0a,0x1c,0x2c};
    uint8_t left[19]={0}, right[19]={0};
    Atari8RmtInstrument a={0}, b={0};
    Atari8RmtTuning tuning={0};
    Atari8RmtVoice first,second;
    Atari8RmtVoiceOutput x,y;
    left[13]=left[16]=right[13]=right[16]=0xff;
    a.data=left; a.size=sizeof(left); a.table_end=a.table_loop=12;
    a.envelope_end=16; a.envelope_loop=13; b=a; b.data=right;
    tuning.present=ATARI8_RMT_TUNING_DISPATCH;
    for (unsigned source=0;source<8;++source) for (unsigned target=0;target<8;++target)
        for (unsigned channel=0;channel<4;++channel) for (unsigned porta=0;porta<2;++porta)
            for (unsigned command=0;command<8;++command) {
                memcpy(tuning.dispatch,defaults,sizeof(defaults)); tuning.dispatch[source]=defaults[target];
                left[14]=left[17]=(uint8_t)((command<<4)|(source<<1)|porta);
                right[14]=right[17]=(uint8_t)((command<<4)|(target<<1)|porta);
                left[15]=left[18]=right[15]=right[18]=(uint8_t)(command==7 ? 0x80 : 2);
                CHECK(atari8_rmt_voice_init_note(&first,&a,24)==ATARI8_RMT_OK);
                CHECK(atari8_rmt_voice_init_note(&second,&b,24)==ATARI8_RMT_OK);
                first.channel=second.channel=(uint8_t)channel; first.tuning=&tuning;
                for (unsigned tick=0;tick<3;++tick) {
                    CHECK(atari8_rmt_voice_tick(&first,15,&x)==ATARI8_RMT_OK);
                    CHECK(atari8_rmt_voice_tick(&second,15,&y)==ATARI8_RMT_OK);
                    CHECK(x.audf==y.audf && x.audc==y.audc && x.audf_low==y.audf_low &&
                          x.linked==y.linked && x.filter==y.filter);
                }
            }
    tuning.dispatch[0]=0x50;
    CHECK(!atari8_rmt_tuning_valid(&tuning));
}

static void test_low_unmodulated_frequency_table(void)
{
    uint8_t bytes[19]={0}; Atari8RmtInstrument instrument={0};
    Atari8RmtTuning tuning={0}; Atari8RmtVoice voice; Atari8RmtVoiceOutput out;
    static const uint8_t dispatch[]={0,2,4,2,8,10,12,12};
    bytes[13]=bytes[16]=0xff; bytes[14]=14; bytes[15]=1;
    bytes[17]=0x1e; bytes[18]=17;
    instrument.data=bytes; instrument.size=sizeof(bytes); instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13; instrument.table_control=0x80;
    tuning.present=ATARI8_RMT_LOW_UNMODULATED|ATARI8_RMT_TUNING_PER_DISTORTION|ATARI8_RMT_TUNING_ODD_DISTORTION|ATARI8_RMT_TUNING_DISPATCH;
    tuning.low_unmodulated_mask=tuning.per_distortion_mask=0x80;
    tuning.odd_distortion_mask=0x80; tuning.odd_distortion[7][9]=55;
    tuning.per_distortion[7][9]=22; tuning.per_distortion[7][10]=33;
    tuning.per_distortion[7][59]=44; memcpy(tuning.dispatch,dispatch,sizeof(dispatch));
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,9)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==22 && (out.audc&15)==15);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==22 && (out.audc&15)==15);
    bytes[15]=0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,9)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,0,&out)==ATARI8_RMT_OK && out.audf==55 && (out.audc&15)==0);
    bytes[15]=17;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,59)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && (out.audc&15)==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==44 && (out.audc&15)==15);
    /* A player-specific note-table convention can resume an invalid note
     * with a supplied direct-command divider. */
    instrument.table_control=0; bytes[15]=1;
    tuning.present|=ATARI8_RMT_LOW_INVALID_DIRECT;
    tuning.low_invalid_direct_mask=0x80; tuning.low_invalid_direct[7]=237;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,60)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && (out.audc&15)==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==237 && (out.audc&15)==15);
    tuning.low_invalid_direct_mask=0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,60)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && (out.audc&15)==0);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && (out.audc&15)==0);
    /* A low-channel portamento target uses the odd-channel divider even
     * while its own output is using the special low-channel table. */
    instrument.table_control=0x40; bytes[12]=1; bytes[14]=0x5f; bytes[15]=0;
    bytes[17]=0x7b; bytes[18]=17;
    tuning.low_invalid_direct_mask=0; tuning.per_distortion[7][31]=31;
    tuning.odd_distortion[7][31]=42;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,30)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==31 && voice.porta_target==42 && voice.porta_current==42);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==42);
    /* A preceding note command changes the portamento target, while the
     * low-channel divider continues to use the original track note. */
    instrument.table_control=0x80; bytes[12]=0; bytes[14]=0x3e; bytes[15]=252;
    bytes[17]=0x5e; bytes[18]=0;
    tuning.per_distortion[7][21]=33; tuning.odd_distortion[7][17]=95;
    tuning.odd_distortion[7][21]=75;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,21)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==33);
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && out.audf==33 && voice.porta_target==95);
    /* A silenced invalid note still writes the portamento divider. */
    instrument.table_control=0; instrument.delay=1; instrument.frequency_shift=255;
    bytes[12]=254; bytes[14]=0xff; bytes[15]=255;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,58)==ATARI8_RMT_OK);
    voice.tuning=&tuning;
    CHECK(atari8_rmt_voice_tick(&voice,15,&out)==ATARI8_RMT_OK && (out.audc&15)==0 && out.audf==255);
}

int main(int argc, char **argv)
{
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice, saved;
    Atari8RmtVoiceOutput output, before;
    Atari8Core core;
    Atari8Pcm pcm;
    unsigned nonzero=0, frames=0;
    test_note_table();
    test_legacy_instrument_layout();
    test_legacy_table_startup();
    test_command7_audctl();
    test_frequency_modulation();
    test_standard_distortions();
    test_linked_bass();
    test_direct_bass();
    test_portamento();
    test_portamento_frequency_table();
    test_linked_direct_reuses_resolved_note();
    test_linked_set_note_frequency_table();
    test_out_of_range_notes();
    test_portamento_overflow_frequency_table();
    test_custom_tuning();
    test_high_pure_fallback();
    test_standard_bass_c();
    test_standard_bass_e();
    test_dac_distortion_tuning();
    test_custom_dispatch();
    test_low_unmodulated_frequency_table();
    uint8_t frequency;
    CHECK(atari8_rmt_equal_pure_frequency(0,&frequency)==ATARI8_RMT_OK && frequency==243);
    CHECK(atari8_rmt_equal_pure_frequency(24,&frequency)==ATARI8_RMT_OK && frequency==60);
    CHECK(atari8_rmt_equal_pure_frequency(48,&frequency)==ATARI8_RMT_OK && frequency==14);
    CHECK(atari8_rmt_equal_pure_frequency(60,&frequency)==ATARI8_RMT_OK && frequency==7);
    CHECK(atari8_rmt_equal_pure_frequency(61,&frequency)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_approx_bass_frequency(32,14,&frequency)==ATARI8_RMT_OK && frequency==40);
    for (unsigned note=0;note<=60u;++note) {
        CHECK(atari8_rmt_approx_bass_frequency((uint8_t)note,12,&frequency)==ATARI8_RMT_OK &&
              (frequency+1u)%3u==0u && (frequency+1u)%5u!=0u);
        CHECK(atari8_rmt_approx_bass_frequency((uint8_t)note,14,&frequency)==ATARI8_RMT_OK &&
              (frequency+1u)%3u!=0u && (frequency+1u)%5u!=0u);
    }
    CHECK(atari8_rmt_approx_bass_frequency(0,10,&frequency)==ATARI8_RMT_BAD_FORMAT);
    data[13]=0xff; data[14]=0x1a; data[15]=60; /* direct, pure */
    data[16]=0xff; data[17]=0x70; data[18]=0x80; /* DAC */
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    CHECK(atari8_rmt_voice_init(&voice,&instrument)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK &&
          output.audf==0x3c && output.audc==0xaf);
    CHECK(atari8_rmt_voice_init(&voice,&instrument)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,12,&output)==ATARI8_RMT_OK &&
          output.audf==60 && output.audc==0xac);
    atari8_core_reset(&core,false,false);
    CHECK(atari8_core_write(&core,0xd200,output.audf));
    CHECK(atari8_core_write(&core,0xd201,output.audc));
    CHECK(atari8_pcm_init(&pcm,core.pokey[0].clock_hz,48000,1,false));
    for (unsigned cycle=0;cycle<35468u;++cycle) {
        uint8_t levels[2]; int16_t frame[2];
        atari8_core_levels(&core,levels);
        if (atari8_pcm_feed(&pcm,levels,frame)) {
            ++frames;
            nonzero+=frame[0]!=0;
        }
        atari8_core_step(&core,1);
    }
    CHECK(frames>900 && nonzero>100);
    CHECK(atari8_rmt_voice_tick(&voice,7,&output)==ATARI8_RMT_OK &&
          output.audf==243 && output.audc==0xf7);
    data[14]=0x2a; data[15]=0xff;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK &&
          output.audf==59 && output.audc==0xaf);
    data[14]=0x3a; data[15]=1; data[17]=0x3a; data[18]=1;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audf==57 &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audf==53);
    data[14]=0x7a; data[15]=24;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,12)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK &&
          output.audf==60 && voice.note==24);
    data[17]=0x07; voice.channel=4; saved=voice; before=output;
    CHECK(atari8_rmt_voice_tick(&voice,12,&output)==ATARI8_RMT_BAD_FORMAT &&
          memcmp(&voice,&saved,sizeof(saved))==0 && memcmp(&output,&before,sizeof(before))==0);
    voice.channel=0;
    data[14]=0x4a; data[15]=1; data[17]=0x2a; data[18]=2;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audf==61 &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audf==63 &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audf==62 &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audf==64);
    data[14]=0x0a; data[15]=12;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,12)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK &&
          output.audf==60 && output.audc==0xaf);
    data[14]=0x0e; data[15]=0;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,32)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK &&
          output.audf==40 && output.audc==0xcf);
    data[14]=0x0a;
    data[15]=0xff;
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,1)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audf==243);
    CHECK(atari8_rmt_voice_init_note(&voice,&instrument,0)==ATARI8_RMT_OK &&
          atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK && output.audc==0);
    data[12]=1;
    CHECK(atari8_rmt_voice_init(&voice,&instrument)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_voice_tick(&voice,16,&output)==ATARI8_RMT_BAD_FORMAT);
    /* The table, envelope and shift advance before phase validation.
     * Invalid modulation must not commit any of that work. */
    voice.effects_enabled=true;
    voice.effect_delay=1;
    voice.envelope.instrument.frequency_shift=7;
    voice.envelope.instrument.vibrato=3;
    voice.vibrato_phase=10;
    memcpy(&saved,&voice,sizeof saved);
    memcpy(&before,&output,sizeof before);
    CHECK(atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_BAD_FORMAT &&
          !memcmp(&saved,&voice,sizeof saved) && !memcmp(&before,&output,sizeof before));
    voice.vibrato_phase=9;
    CHECK(atari8_rmt_voice_tick(&voice,15,&output)==ATARI8_RMT_OK &&
          voice.vibrato_phase==0 && voice.frequency_shift==7 && voice.effect_delay==0);
    CHECK(argc<=2 && (argc==1 || write_fixture(argv[1])));
    puts("PASS: experimental RMT direct-frequency voice");
    return 0;
}
