#ifndef COVOX_CPU_ORACLE_H
#define COVOX_CPU_ORACLE_H
#include <stdint.h>
typedef struct {
    uint16_t pc,target,pointer;
    uint8_t code[3],zp,indirect,a,x,y,carry,old;
    unsigned phase;
} CovoxCpuCase;
typedef struct {unsigned cycle;uint16_t address;uint8_t value;} CovoxCpuWrite;
typedef struct {
    unsigned cycles,count;CovoxCpuWrite writes[4];
    uint16_t pc;uint8_t a,x,y,sp,ram;
} CovoxCpuResult;
void *covox_cpu_oracle_new(void);
void covox_cpu_oracle_free(void *state);
void covox_cpu_oracle_run(void *state,const CovoxCpuCase *input,CovoxCpuResult *out);
#endif
