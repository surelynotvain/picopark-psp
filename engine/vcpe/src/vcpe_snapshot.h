/* Fixed-budget rewind storage. Serialized states must include RNG/input/tick;
 * pointer-rich live structs are not portable snapshots. Pop removes newest. */
#ifndef VCPE_SNAPSHOT_H
#define VCPE_SNAPSHOT_H
#include <stddef.h>
#include <stdint.h>
typedef struct { unsigned char *data; size_t stride, capacity, count, next; } VcpeSnapshot;
int vcpe_snapshot_init(VcpeSnapshot *r,void *memory,size_t bytes,size_t state_bytes);
void vcpe_snapshot_clear(VcpeSnapshot *r);
int vcpe_snapshot_push(VcpeSnapshot *r,const void *state);
int vcpe_snapshot_pop(VcpeSnapshot *r,void *state);
int vcpe_snapshot_peek(const VcpeSnapshot *r,size_t age,void *state);
uint32_t vcpe_replay_hash(const void *data,size_t bytes,uint32_t hash);
#endif
