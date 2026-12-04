#ifndef VCPE_ANIMATOR2D_H
#define VCPE_ANIMATOR2D_H
#include <stdint.h>
typedef struct { int sprite; float duration; } VcpeFrame2d;
typedef struct { const VcpeFrame2d *frames; int count,loop; } VcpeClip2d;
/* from=-1 any state. Trigger bits are consumed only by a taken transition.
 * exit_time is normalized clip time; negative disables time condition. */
typedef struct { int from,to; uint32_t triggers; float exit_time; } VcpeTransition2d;
typedef struct { const VcpeClip2d *clips; int count,state; const VcpeTransition2d *transitions; int ntransitions; float time,speed; uint32_t triggers; int finished; } VcpeAnimator2d;
typedef struct { float time,value,in_tangent,out_tangent; } VcpeCurveKey;
int vcpe_animator2d_init(VcpeAnimator2d *a,const VcpeClip2d *clips,int count,const VcpeTransition2d *transitions,int ntransitions);
int vcpe_animator2d_play(VcpeAnimator2d *a,int state);
void vcpe_animator2d_tick(VcpeAnimator2d *a,float dt);
int vcpe_animator2d_sprite(const VcpeAnimator2d *a);
float vcpe_curve_sample(const VcpeCurveKey *keys,int count,float time,int hermite,int degrees);
/* Parent-before-child affine 2D bones, 6 floats [a,b,c,d,tx,ty]. */
int vcpe_bones2d_world(const int *parents,const float (*local)[6],float (*world)[6],int count);
void vcpe_skin2d_point(const float m[6],float x,float y,float out[2]);
#endif
