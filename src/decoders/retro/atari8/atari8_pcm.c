#include "atari8_pcm.h"
#include "atari8_pokey_dac_kernel.h"
#include "atari8_pcm_fir_kernel.h"
#include "atari8_pcm_fir_table.h"
#include <string.h>

static const uint16_t weighted_dac_curve[413];
uint16_t atari8_pcm_pokey_dac(const Atari8Pokey *pokey)
{
    uint32_t audc=0;unsigned gates=0;
    for(unsigned ch=0;ch<4;++ch){
        audc|=(uint32_t)pokey->audc[ch]<<(8u*ch);
        unsigned bit=pokey->output[ch]^(ch<2u?pokey->filter_latch[ch]:0u);
        gates|=(bit&1u)<<ch;
    }
#ifdef SAUTI_POKEY_DAC_EXTERNAL
    unsigned weight=sauti_pokey_dac_weight(audc,gates);
#else
    unsigned weight=atari8_pokey_dac_weight_c(audc,gates);
#endif
    return weighted_dac_curve[weight];
}

bool atari8_pcm_init(Atari8Pcm *p, uint32_t clock_hz, uint32_t rate,
                     unsigned channels, bool dc_block)
{
    if (clock_hz != 1773447u && clock_hz != 1789773u) return false;
    return atari8_pcm_init_clock(p,clock_hz,rate,channels,dc_block);
}

bool atari8_pcm_init_clock(Atari8Pcm *p, uint32_t clock_hz, uint32_t rate,
                          unsigned channels, bool dc_block)
{
    if (!p || clock_hz < rate || rate < 8000u || rate > 192000u
        || (channels != 1 && channels != 2))
        return false;

    memset(p, 0, sizeof(*p));
    p->clock_hz = clock_hz;
    p->rate = rate;
    p->clock_units = clock_hz;
    p->cycle_units = rate;
    p->channels = channels;
    p->dc_block = dc_block;
    /* Backward-Euler first-order DC blocker, nominal 20 Hz cutoff. */
    p->alpha = (double)rate / ((double)rate + 125.66370614359173);
    return true;
}

bool atari8_pcm_init_ntsc_exact(Atari8Pcm *p, uint32_t rate,
                                  unsigned channels, bool dc_block)
{
    if (!atari8_pcm_init(p,1789773u,rate,channels,dc_block)) return false;
    p->clock_units=3579545u;
    p->cycle_units=rate*2u;
    return true;
}

static int16_t signed_sample(double x)
{
    if (x >= 32767.0)
        return 32767;
    if (x <= -32768.0)
        return -32768;
    return (int16_t)(x >= 0.0 ? x + 0.5 : x - 0.5);
}

static int64_t decode_signed_area(uint64_t value)
{
    /* Avoid implementation-defined uint64-to-int64 conversion. */
    return value<=INT64_MAX ? (int64_t)value : -1-(int64_t)(UINT64_MAX-value);
}

void atari8_pcm_set_band_limited(Atari8Pcm *p, bool enabled)
{
    p->band_limited=enabled; p->fine=0; p->newest=0; p->fine_phase=0;
    memset(p->history,0,sizeof p->history);
}

/* The same time units as below, with each frame split into eight. `phase`
 * keeps its meaning, because callers count frames from it.
 * `unit` converts a level to full scale 1. */
static bool feed_band_limited(Atari8Pcm *p,const int32_t levels[2],uint32_t cycles,double unit,double gain,int16_t frame[2])
{
    uint64_t units=(uint64_t)p->cycle_units*cycles,left=units*ATARI8_PCM_OVERSAMPLE; bool ready=false;
    units+=p->phase;
    p->phase=(uint32_t)(units>=p->clock_units ? units-p->clock_units : units);
    for (;;) {
        uint32_t room=p->clock_units-p->fine_phase,step=left<room ? (uint32_t)left : room;
        for (unsigned ch=0;ch<p->channels;++ch)
            p->area[ch]+=(uint64_t)((int64_t)levels[ch]*(int64_t)step);
        p->fine_phase+=step; left-=step;
        if (p->fine_phase<p->clock_units) return ready;
        p->fine_phase=0; p->fine=(uint8_t)((p->fine+1u)%ATARI8_PCM_OVERSAMPLE);
        for (unsigned ch=0;ch<p->channels;++ch) {
            float *at=p->history[ch]+p->newest;
            at[0]=at[ATARI8_PCM_TAPS]=(float)((double)decode_signed_area(p->area[ch])*unit/(double)p->clock_units);
            p->area[ch]=0;
        }
        p->newest=(uint16_t)((p->newest+1u)%ATARI8_PCM_TAPS);
        if (p->fine) continue;
        for (unsigned ch=0;ch<p->channels;++ch) {
#ifdef SAUTI_POKEY_DAC_EXTERNAL
            double x=(double)sauti_pcm_fir(p->history[ch]+p->newest,atari8_pcm_fir)*32767.0,y=x;
#else
            double x=(double)atari8_pcm_fir_c(p->history[ch]+p->newest,atari8_pcm_fir)*32767.0,y=x;
#endif
            if (p->dc_block) {
                y=p->alpha*(p->dc_state[ch]+x-p->previous[ch]);
                p->previous[ch]=x; p->dc_state[ch]=y;
            }
            frame[ch]=signed_sample(y*gain);
        }
        if (p->channels==1) frame[1]=0;
        ready=true;
    }
}

static bool feed_scaled(Atari8Pcm *p, const uint16_t levels[2],
                        unsigned scale, double gain, int16_t frame[2])
{
    /* Use integer time units; cycle_units per cycle and clock_units per
     * frame support fractional clocks without rounding. Split a cycle at
     * the frame boundary. */
    if (p->band_limited) {
        int32_t wide[2]={levels[0],p->channels==2u ? levels[1] : 0};
        return feed_band_limited(p,wide,1u,1.0/scale,gain,frame);
    }
    uint32_t remaining = p->clock_units - p->phase;
    if (p->cycle_units < remaining) {
        for (unsigned ch = 0; ch < p->channels; ++ch)
            p->area[ch] += (uint64_t)levels[ch] * p->cycle_units;
        p->phase += p->cycle_units;
        return false;
    }

    uint32_t tail = p->cycle_units - remaining;
    uint64_t denominator = (uint64_t)p->clock_units * scale;
    for (unsigned ch = 0; ch < p->channels; ++ch) {
        uint64_t integral = p->area[ch] + (uint64_t)levels[ch] * remaining;
        uint64_t scaled = integral * 32767u;
        if (p->dc_block) {
            double x = (double)scaled / (double)denominator;
            double y = p->alpha * (p->dc_state[ch] + x - p->previous[ch]);
            p->previous[ch] = x;
            p->dc_state[ch] = y;
            frame[ch] = signed_sample(y * gain);
        } else {
            frame[ch] = gain==1.0 ? (int16_t)((scaled + denominator / 2u) / denominator)
                : signed_sample((double)scaled / (double)denominator * gain);
        }
        p->area[ch] = (uint64_t)levels[ch] * tail;
    }
    if (p->channels == 1)
        frame[1] = 0;
    p->phase = tail;
    return true;
}

/* Preserve the exact legacy integer integrator and scaling. */
bool atari8_pcm_feed(Atari8Pcm *p, const uint8_t levels[2], int16_t frame[2])
{
    uint16_t wide[2]={levels[0],p->channels==2 ? levels[1] : 0};
    return feed_scaled(p,wide,60u,1.0,frame);
}

bool atari8_pcm_feed_u16(Atari8Pcm *p, const uint16_t levels[2], int16_t frame[2])
{
    return feed_scaled(p,levels,65535u,1.0,frame);
}

bool atari8_pcm_feed_u16_gain(Atari8Pcm *p, const uint16_t levels[2],
    double gain, int16_t frame[2])
{ return feed_scaled(p,levels,65535u,gain,frame); }

uint32_t atari8_pcm_cycles_to_frame(const Atari8Pcm *p)
{ return (uint32_t)(((uint64_t)(p->clock_units-p->phase)+p->cycle_units-1u)/p->cycle_units); }
bool atari8_pcm_feed_u16_run(Atari8Pcm *p, const uint16_t levels[2],
    uint32_t cycles, double gain, int16_t frame[2])
{
    if (p->band_limited) {
        int32_t wide[2]={levels[0],p->channels==2u ? levels[1] : 0};
        return feed_band_limited(p,wide,cycles,1.0/65535u,gain,frame);
    }
    bool ready=false;
    while (cycles--) ready=feed_scaled(p,levels,65535u,gain,frame);
    return ready;
}

/* Alternate signed input path. Legacy unsigned feeds retain their exact
 * integer arithmetic above. int32 level * uint32 clock fits signed 64 bits. */
bool atari8_pcm_feed_s32(Atari8Pcm *p, const int32_t levels[2], int16_t frame[2])
{
    if (p->band_limited) return feed_band_limited(p,levels,1u,1.0/65535.0,1.0,frame);
    uint32_t remaining=p->clock_units-p->phase;
    if(p->cycle_units<remaining){
        for(unsigned ch=0;ch<p->channels;++ch)p->area[ch]=(uint64_t)(decode_signed_area(p->area[ch])+(int64_t)levels[ch]*p->cycle_units);
        p->phase+=p->cycle_units;return false;
    }
    uint32_t tail=p->cycle_units-remaining;
    for(unsigned ch=0;ch<p->channels;++ch){
        int64_t integral=decode_signed_area(p->area[ch])+(int64_t)levels[ch]*remaining;
        double x=(double)integral*32767.0/((double)p->clock_units*65535.0);
        double y=x;
        if(p->dc_block){y=p->alpha*(p->dc_state[ch]+x-p->previous[ch]);p->previous[ch]=x;p->dc_state[ch]=y;}
        frame[ch]=signed_sample(y);
        p->area[ch]=(uint64_t)((int64_t)levels[ch]*tail);
    }
    if(p->channels==1)frame[1]=0;
    p->phase=tail;return true;
}

/* Original quantized approximation to the hardware transfer curve
 * documented by Avery Lee, Altirra Hardware Reference Manual, E.2.
 * Uniform digital DAC weights for now. Normalize at total level 60;
 * apply before averaging and AC coupling, not to output PCM.
 * Curve: f(x)=x up to .14, else .14+(1-exp(-2.85*(x-.14)))/2.85.
 * LUT generated from f(i/60)/f(1), not from emulator source. */
const uint16_t atari8_pokey_curve[61]={
    0, 2371, 4742, 7114, 9485, 11856, 14227, 16598, 18970, 21321,
    23572, 25718, 27765, 29716, 31578, 33353, 35045, 36659, 38198, 39666,
    41066, 42401, 43673, 44887, 46045, 47148, 48201, 49205, 50162, 51075,
    51945, 52775, 53567, 54322, 55041, 55728, 56382, 57007, 57602, 58170,
    58711, 59227, 59719, 60189, 60636, 61063, 61470, 61859, 62229, 62582,
    62918, 63239, 63546, 63837, 64116, 64381, 64634, 64876, 65106, 65326,
    65535
};


/* E.2 combined curve of weighted channel bits, normalized at weight412.
 * Independently generated from f(w/412)/f(1); same positive U16 scale as
 * the legacy curve, no fitted gain and no runtime floating-point setup. */
static const uint16_t weighted_dac_curve[413]={
    0,345,691,1036,1381,1727,2072,2417,2763,3108,3453,3799,
    4144,4489,4835,5180,5525,5870,6216,6561,6906,7252,7597,7942,
    8288,8633,8978,9324,9669,10014,10360,10705,11050,11396,11741,12086,
    12432,12777,13122,13468,13813,14158,14504,14849,15194,15540,15885,16230,
    16575,16921,17266,17611,17957,18302,18647,18993,19338,19683,20029,20372,
    20713,21052,21388,21722,22054,22383,22710,23035,23358,23678,23996,24312,
    24626,24938,25247,25555,25860,26163,26464,26763,27060,27355,27648,27939,
    28228,28515,28799,29082,29363,29642,29919,30195,30468,30739,31009,31276,
    31542,31806,32068,32329,32587,32844,33099,33353,33604,33854,34102,34348,
    34593,34836,35077,35317,35555,35791,36026,36259,36490,36720,36949,37175,
    37400,37624,37846,38067,38286,38503,38719,38934,39147,39358,39569,39777,
    39984,40190,40395,40598,40799,40999,41198,41396,41592,41786,41980,42172,
    42363,42552,42740,42927,43112,43297,43480,43661,43842,44021,44199,44376,
    44551,44726,44899,45071,45241,45411,45579,45747,45913,46078,46241,46404,
    46566,46726,46885,47044,47201,47357,47512,47666,47818,47970,48121,48271,
    48419,48567,48714,48859,49004,49148,49290,49432,49573,49712,49851,49989,
    50126,50262,50396,50530,50664,50796,50927,51057,51187,51315,51443,51570,
    51696,51821,51945,52069,52191,52313,52433,52553,52673,52791,52908,53025,
    53141,53256,53371,53484,53597,53709,53820,53930,54040,54149,54257,54365,
    54471,54577,54682,54787,54891,54994,55096,55198,55298,55399,55498,55597,
    55695,55793,55890,55986,56081,56176,56270,56364,56457,56549,56641,56732,
    56822,56912,57001,57089,57177,57264,57351,57437,57523,57608,57692,57776,
    57859,57941,58023,58105,58186,58266,58346,58425,58504,58582,58659,58737,
    58813,58889,58965,59040,59114,59188,59261,59334,59407,59479,59550,59621,
    59691,59761,59831,59900,59968,60036,60104,60171,60238,60304,60370,60435,
    60500,60564,60628,60691,60754,60817,60879,60941,61002,61063,61124,61184,
    61244,61303,61362,61420,61478,61536,61593,61650,61706,61762,61818,61873,
    61928,61983,62037,62091,62144,62197,62250,62302,62354,62406,62457,62508,
    62558,62609,62658,62708,62757,62806,62854,62902,62950,62998,63045,63092,
    63138,63184,63230,63276,63321,63366,63411,63455,63499,63543,63586,63629,
    63672,63714,63757,63799,63840,63882,63923,63963,64004,64044,64084,64124,
    64163,64202,64241,64280,64318,64356,64394,64431,64469,64506,64542,64579,
    64615,64651,64687,64723,64758,64793,64828,64862,64896,64931,64964,64998,
    65031,65064,65097,65130,65163,65195,65227,65259,65290,65321,65353,65384,
    65414,65445,65475,65505,65535
};
