/* Occupancy grid and rotated multi-cell shapes. cells=-1 empty; allowed mask
 * permits nonrectangular bags. Nested container traversal is cycle checked. */
#ifndef VCPE_GRIDBAG_H
#define VCPE_GRIDBAG_H
#include <stdint.h>
typedef struct { int width,height; int *cells; const uint8_t *allowed; } VcpeGridbag;
typedef struct { int x,y; } VcpeGridCell;
int vcpe_gridbag_init(VcpeGridbag *b,int width,int height,int *cells,const uint8_t *allowed);
int vcpe_gridbag_fits(const VcpeGridbag *b,const VcpeGridCell *shape,int count,int x,int y,int turns,int ignore_id);
int vcpe_gridbag_place(VcpeGridbag *b,const VcpeGridCell *shape,int count,int x,int y,int turns,int id);
void vcpe_gridbag_remove(VcpeGridbag *b,int id);
int vcpe_gridbag_auto(VcpeGridbag *b,const VcpeGridCell *shape,int count,int id,int *x,int *y,int *turns);
/* Unique orthogonal neighbours (out truncated to capacity, returns full count). */
int vcpe_gridbag_adjacent(const VcpeGridbag *b,int id,int *out,int capacity);
/* 1 descendant, 0 unrelated, -1 invalid/cyclic hierarchy. */
int vcpe_gridbag_contains(const int *parents,int count,int ancestor,int child);
#endif
