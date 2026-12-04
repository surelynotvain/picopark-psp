/* Screen coordinates (+y down). Allocation-free axis sweeps, intended for bounded
 * platformer rooms. Caller supplies bodies and equally-sized scratch for atomic
 * mover/push transactions. Rectangles start non-overlapping; no depenetration. */
#ifndef VCPE_PHYS2D_H
#define VCPE_PHYS2D_H
enum { VCPE_PHYS2D_SOLID=1, VCPE_PHYS2D_ONEWAY=2, VCPE_PHYS2D_PUSHABLE=4, VCPE_PHYS2D_ACTOR=8, VCPE_PHYS2D_DISABLED=16 };
enum { VCPE_PHYS2D_HIT_X=1, VCPE_PHYS2D_HIT_Y=2, VCPE_PHYS2D_BLOCKED=4 };
typedef struct { float x,y,w,h,vx,vy; unsigned flags; int ground,gravity,pushers; } VcpeBody2d;
typedef struct { VcpeBody2d *bodies,*scratch; int count; } VcpePhys2d;
typedef struct { float speed,gravity,jump,coyote,buffer,cut; float grace,queued; int jump_held; } VcpeCharacter2d;
int vcpe_phys2d_init(VcpePhys2d *w,VcpeBody2d *b,VcpeBody2d *scratch,int count);
/* One-way platforms block only motion in body's gravity direction. ignore=-1. */
int vcpe_phys2d_move(VcpePhys2d *w,int body,float dx,float dy,int ignore);
/* Returns 0 success, BLOCKED on obstacle/crush; blocked transactions restore all bodies. */
int vcpe_phys2d_mover(VcpePhys2d *w,int platform,float dx,float dy);
int vcpe_phys2d_push(VcpePhys2d *w,int body,float dx,int pushers);
void vcpe_phys2d_character(VcpePhys2d *w,int body,VcpeCharacter2d *c,float axis,int jump_pressed,int jump_held,float dt);
void vcpe_phys2d_ball(VcpePhys2d *w,int body,float gravity,float bounce,float dt,int substeps);
/* Buoyancy acceleration from submerged fraction; drag damps both axes. */
void vcpe_phys2d_water(VcpeBody2d *b,float surface,float gravity,float buoyancy,float drag,float dt);
/* Constrain body centre to a rope; removes outward radial velocity. Returns collision flags. */
int vcpe_phys2d_rope(VcpePhys2d *w,int body,float anchor_x,float anchor_y,float length);
#endif
