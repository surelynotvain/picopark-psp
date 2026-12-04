#ifndef VCPE_COOK_CHECKPOINT_H
#define VCPE_COOK_CHECKPOINT_H
#include <stdint.h>
typedef struct { uint32_t source_crc,source_size,phase,item,offset,output_crc; } VcpeCookCheckpoint;
int vcpe_cook_checkpoint_save(const char *name,const VcpeCookCheckpoint *state,uint32_t version);
/* 1 valid/resumed, 0 absent, negative corrupt or source doesn't match. */
int vcpe_cook_checkpoint_load(const char *name,VcpeCookCheckpoint *state,uint32_t source_crc,uint32_t version);
void vcpe_cook_checkpoint_remove(const char *name);
#endif
