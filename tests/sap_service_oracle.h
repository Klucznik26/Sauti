#ifndef SAP_SERVICE_ORACLE_H
#define SAP_SERVICE_ORACLE_H
#include <stdint.h>
typedef struct {
    uint8_t a,x,y,sp,p,stack[256],code[32];unsigned phase;
} SapServiceCase;
typedef struct {
    uint16_t pc;uint8_t a,x,y,sp,p,stack[256];unsigned cycles;
} SapServiceState;
typedef struct {SapServiceState entry,returned;unsigned entries;} SapServiceResult;
void *sap_service_oracle_new(void);
void sap_service_oracle_free(void *);
void sap_service_oracle_run(void *,const SapServiceCase *,SapServiceResult *);
#endif
