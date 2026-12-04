/* Caller-owned asset residency/TTL planner. It never loads or frees bytes: use
 * the dry-run eviction list to make a loading-window swap safe, then notify it
 * after successful load/unload. Pinned assets are never candidates. */
#ifndef VCPE_RESIDENCY_H
#define VCPE_RESIDENCY_H
#include <stdint.h>
typedef struct { uint32_t id,scene,bytes,last_seen,ttl,refs; unsigned live; } VcpeResidentAsset;
typedef struct { VcpeResidentAsset *assets; int capacity; uint32_t frame,budget,resident_bytes,evictions,misses; } VcpeResidency;
int vcpe_residency_init(VcpeResidency *r,VcpeResidentAsset *assets,int capacity,uint32_t budget);
void vcpe_residency_frame(VcpeResidency *r);
int vcpe_residency_add(VcpeResidency *r,uint32_t id,uint32_t scene,uint32_t bytes,uint32_t ttl);
int vcpe_residency_touch(VcpeResidency *r,uint32_t id);
int vcpe_residency_pin(VcpeResidency *r,uint32_t id);
int vcpe_residency_unpin(VcpeResidency *r,uint32_t id);
int vcpe_residency_drop(VcpeResidency *r,uint32_t id);
/* IDs must already be registered. Dry pass returns evictions, -1 if it cannot fit. */
int vcpe_residency_plan(const VcpeResidency *r,const uint32_t *wanted,int count,uint32_t budget,uint32_t *evict,int capacity);
uint32_t vcpe_residency_collect(VcpeResidency *r);
#endif
