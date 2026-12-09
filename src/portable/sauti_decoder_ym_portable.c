/* C odpowiednik sauti_decoder_ym.asm (patrz sauti_portable.h): wariant produkcyjny (autorska nominalna tablica DAC, bez SAUTI_YM_REFERENCE_DAC / SAUTI_YM_ENV_SAMPLE_BEFORE_TICK). */
#include "sauti_portable.h"
typedef struct { uint32_t phase, index, attack, alternate, hold, holding; } PortYmEnv;
/* Original nominal logarithmic DAC; same Q16 constants as NASM. */
static const uint16_t ym_dac[32] = { 0, 362, 431, 512, 609, 724, 861, 1024, 1218, 1448, 1722, 2048, 2435, 2896, 3444, 4096, 4871, 5793, 6889, 8192, 9742, 11585, 13777, 16384, 19484, 23170, 27554, 32768, 38967, 46340, 55108, 65535 };
/* Preserve the scalar accumulation order, even in the native SIMD kernel. */
double sauti_ym_fir_dot_asm(const double *coeff,const float *samples,size_t count){
    double sum=0.0;
    for(size_t i=0;i<count;i++)sum+=coeff[i]*(double)samples[i];
    return sum;
}
float sauti_ym_dc_block_asm(double *baseline,uint32_t node){
    double x=(double)(node&65535u)*0.00001525902189669642;
    double y=x-*baseline;
    *baseline+=y*0.001953125;
    return (float)y;
}
/* Nominal resistor-network candidate; Q16 conductance, no DC removal. */
static const uint32_t node_g[32]={0,191,227,271,322,383,456,543,647,771,919,1096,1307,1561,1864,2229,2668,3197,3838,4615,5563,6723,8153,9930,12157,14983,18624,23406,29851,38848,52034,72818};
uint32_t sauti_ym_mix_levels_asm(uint32_t a,uint32_t b,uint32_t c){
    uint64_t g=(uint64_t)node_g[a&31u]+node_g[b&31u]+node_g[c&31u];
    return (uint32_t)((g*UINT64_C(18611284650))/((g+65536u)*218454u));
}
uint32_t sauti_ym_mix_node_asm(const uint8_t *regs,const uint32_t *states,uint32_t noise,uint32_t env){
    uint32_t levels[3]={0};
    for(unsigned ch=0;ch<3;ch++){
        if(!(regs[7]&(1u<<ch)) && (states[ch]&0x80000000u))continue;
        if(!(regs[7]&(8u<<ch)) && !noise)continue;
        uint32_t v=regs[8+ch];
        levels[ch]=(v&16u)?env&31u:(v&15u)?(v&15u)*2u+1u:0u;
    }
    return sauti_ym_mix_levels_asm(levels[0],levels[1],levels[2]);
}
/* Right-shift representation of the hardware-observed 17-bit LFSR. */
uint32_t sauti_ym_noise_step_asm(uint32_t *phase, uint32_t *lfsr, uint32_t step, uint32_t period) {
    uint64_t limit, acc; uint32_t s;
    if (!period) period = 1u;
    limit = (uint64_t)period << 16;
    acc = (uint64_t)*phase + step;
    s = *lfsr & 0x1ffffu;
    if (!s) s = 1u;
    while (acc >= limit) {
        uint32_t feedback = ((s >> 3) ^ s) & 1u;
        acc -= limit;
        s = (s >> 1) | (feedback << 16);
    }
    *phase = (uint32_t)acc; *lfsr = s;
    return s & 1u;
}
/* Whole chip ticks, preserving elapsed count across period writes. */
void sauti_ym_tone_counter_asm(const uint8_t *regs, uint32_t *states, uint32_t ticks) {
    if (!ticks) return;
    for (unsigned ch=0;ch<3;ch++) {
        uint32_t p=(uint32_t)regs[2*ch]|((uint32_t)(regs[2*ch+1]&15u)<<8);
        if (!p) p=1;
        uint32_t count=states[ch]&4095u, low=states[ch]&0x80000000u;
        uint32_t first=count>=p?1u:p-count;
        if(ticks<first) count+=ticks;
        else {
            uint32_t remaining=ticks-first;
            if(((remaining/p)&1u)==0)low^=0x80000000u;
            count=remaining%p;
        }
        states[ch]=low|count;
    }
}
void sauti_ym_tone_step_asm(const uint8_t *regs, uint32_t *phase, uint32_t step, float *out, uint32_t noise_bit, uint32_t level) {
    float acc = 0.0f; unsigned ch;
    for (ch = 0; ch < 3u; ch++) {
        uint32_t period = (uint32_t)regs[2 * ch] | (((uint32_t)regs[2 * ch + 1] & 15u) << 8), inc, before, vol, dac; float amp; int tone_on;
        if (!period) period = 1u;
        inc = (uint32_t)(((uint64_t)step << 15) / period);
        before = phase[ch]; phase[ch] += inc;
        vol = regs[8 + ch];
        if (vol & 16u) vol = level & 31u;
        else { vol &= 15u; if (!vol) continue; vol = vol * 2u + 1u; }
        dac = ym_dac[vol];
        if (!dac) continue;
        amp = (float)dac * sp_u2f(0x36aaab55u);
        {   const uint32_t mixer = regs[7];
            tone_on = ((mixer >> ch) & 1u) || !(before & 0x80000000u);                      /* ton wylaczony w mikserze albo polfala dodatnia */
            if (!tone_on) { acc -= amp; continue; }
            if (((mixer >> (ch + 3u)) & 1u) || noise_bit) acc += amp; else acc -= amp; }
    }
    *out = acc;
}
void sauti_ym_env_init_asm(void *state, uint32_t shape) {
    PortYmEnv *e = (PortYmEnv *)state;
    shape &= 15u;
    e->phase = 0; e->index = 31u; e->attack = ((shape >> 2) & 1u) ? 31u : 0u;
    if (!(shape & 8u)) { e->alternate = (e->attack >> 4) & 1u; e->hold = 1u; }
    else { e->alternate = (shape >> 1) & 1u; e->hold = shape & 1u; }
    e->holding = 0;
}
uint32_t sauti_ym_env_step_asm(void *state, uint32_t step, uint32_t period) {
    PortYmEnv *e = (PortYmEnv *)state; uint64_t limit, acc;
    if (!period) period = 1u;
    limit = (uint64_t)period << 16;
    acc = (uint64_t)e->phase + step;
    while (acc >= limit) {
        acc -= limit;
        if (e->holding) continue;
        if (e->index) { e->index--; continue; }
        if (e->hold) { e->holding = 1u; if (e->alternate) e->attack ^= 31u; e->index = 0; }
        else { if (e->alternate) e->attack ^= 31u; e->index = 31u; }
    }
    e->phase = (uint32_t)acc;
    return e->index ^ e->attack;
}
/* Whole tick scheduler, using the existing shape stepper only on edges. */
uint32_t sauti_ym_env_counter_asm(void *state,uint32_t ticks,uint32_t period){
    PortYmEnv *e=(PortYmEnv *)state;
    if(!ticks)return e->index^e->attack;
    if(!period)period=1;
    uint32_t first=e->phase>=period?1u:period-e->phase;
    if(ticks<first){e->phase+=ticks;return e->index^e->attack;}
    uint32_t rest=ticks-first;
    uint32_t edges=1u+rest/period;
    e->phase=0;
    uint32_t level=sauti_ym_env_step_asm(state,edges<<16,1);
    e->phase=rest%period;
    return level;
}
float sauti_ym_drum_sample_asm(const uint8_t *p, uint32_t attr) {
    const uint32_t v = *p;
    if (attr & 4u) return (float)((int32_t)((v & 15u) * 2u) - 15) * 0.041666666666666664f;
    return (float)((attr & 2u) ? (int32_t)(int8_t)v : (int32_t)v - 128) * 0.002604166666666667f;
}
