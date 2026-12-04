/* Generic instance/event runtime. Bounded caller-owned storage; inherited event
 * lookup, stable depth order, deferred removal, and eight tick-based alarms.
 * Spawned instances first step on the following tick. No game data dependency. */
#ifndef VCPE_OBJECT_H
#define VCPE_OBJECT_H
#include <stdint.h>
enum { VCPE_OBJECT_CREATE,VCPE_OBJECT_DESTROY,VCPE_OBJECT_BEGIN,VCPE_OBJECT_STEP,VCPE_OBJECT_END,VCPE_OBJECT_DRAW,VCPE_OBJECT_ALARM,VCPE_OBJECT_EVENTS };
typedef struct VcpeObjects VcpeObjects;
typedef void (*VcpeObjectFn)(VcpeObjects *,uint32_t id,int event,int argument,void *context);
typedef struct { int parent; VcpeObjectFn event[VCPE_OBJECT_EVENTS]; } VcpeObjectType;
typedef struct { uint32_t id,born; int type,depth,alarm[8]; float x,y,w,h; void *user; unsigned char alive; } VcpeObject;
struct VcpeObjects { VcpeObject *slots; uint32_t *order; const VcpeObjectType *types; int capacity,ntypes; uint32_t epoch; unsigned dispatch; int stepping; void *context; };
int vcpe_object_init(VcpeObjects *w,VcpeObject *slots,uint32_t *draw_order,int capacity,const VcpeObjectType *types,int ntypes,void *context);
uint32_t vcpe_object_spawn(VcpeObjects *w,int type,float x,float y,void *user);
VcpeObject *vcpe_object_get(VcpeObjects *w,uint32_t id);
void vcpe_object_destroy(VcpeObjects *w,uint32_t id);
void vcpe_object_event(VcpeObjects *w,uint32_t id,int event,int argument);
/* Explicitly invoke the nearest event implementation starting at type's parent. */
void vcpe_object_inherited(VcpeObjects *w,uint32_t id,int type,int event,int argument);
int vcpe_object_is(const VcpeObjects *w,int type,int ancestor);
void vcpe_object_step(VcpeObjects *w);
void vcpe_object_draw(VcpeObjects *w);
/* First AABB overlap of the requested type or descendant (-1 any), excluding id. */
uint32_t vcpe_object_meet(VcpeObjects *w,float x,float y,float width,float height,int type,uint32_t exclude);
#endif
