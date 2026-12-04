#ifndef VCPE_RNG_H
#define VCPE_RNG_H
#include "vcpe_math.h"
/* Generic bounded discrepancy roll, not a claim of matching any game's RNG.
 * credit carries expected successes minus actual successes, clamped to [-1,1]. */
typedef struct { float credit, strength; } VcpeBalancedRng;
int vcpe_rng_balanced(VcpeRng *r,VcpeBalancedRng *b,float probability);
/* Nonnegative weights, zero-total/invalid input -> -1. */
int vcpe_rng_weighted(VcpeRng *r,const float *weights,int count);
#endif
