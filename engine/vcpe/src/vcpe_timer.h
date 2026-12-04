/* Caller-owned pool, no allocation. Tick from the simulation clock. Callbacks may
 * cancel/add timers; newly added timers do not run until the next tick. No recursive tick. */
#ifndef VCPE_TIMER_H
#define VCPE_TIMER_H
#include <stdint.h>
typedef void (*VcpeTimerFn)(void *user);
typedef struct { double left, interval; VcpeTimerFn fn; void *user; uint32_t id, born; } VcpeTimerSlot;
typedef struct { VcpeTimerSlot *slots; unsigned count; uint32_t serial, epoch; int ticking; } VcpeTimerPool;
int vcpe_timers_init(VcpeTimerPool *p,VcpeTimerSlot *slots,unsigned count);
uint32_t vcpe_timers_after(VcpeTimerPool *p,double delay,double interval,VcpeTimerFn fn,void *user);
int vcpe_timers_cancel(VcpeTimerPool *p,uint32_t id);
void vcpe_timers_tick(VcpeTimerPool *p,double dt);
#endif
