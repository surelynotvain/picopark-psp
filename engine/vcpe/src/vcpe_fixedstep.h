/* Bounded fixed simulation clock. Feed wall seconds once per render; take steps
 * until empty. Pause discards wall time; scale affects simulation only. */
#ifndef VCPE_FIXEDSTEP_H
#define VCPE_FIXEDSTEP_H
#include <stdint.h>
typedef struct { double step, accumulator, time, dropped; float scale; unsigned max_steps, ready; uint64_t ticks; int paused; } VcpeFixedstep;
int vcpe_fixedstep_init(VcpeFixedstep *c, double hz, unsigned max_steps);
unsigned vcpe_fixedstep_begin(VcpeFixedstep *c, double wall_seconds);
int vcpe_fixedstep_take(VcpeFixedstep *c);
float vcpe_fixedstep_alpha(const VcpeFixedstep *c);
#endif
