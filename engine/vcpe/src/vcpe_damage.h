#ifndef VCPE_DAMAGE_H
#define VCPE_DAMAGE_H
#include <stdint.h>
typedef struct { float x,y,vx,vy,age,life; int value; uint32_t color; } VcpeDamage;
/* Draw using callback. Add reuses the oldest when full; caller owns font/format. */
int vcpe_damage_add(VcpeDamage *pool,int count,float x,float y,int value,uint32_t color,float life);
void vcpe_damage_tick(VcpeDamage *pool,int count,float dt,float gravity);
int vcpe_damage_draw(const VcpeDamage *pool,int count,void (*draw)(void *,float,float,int,uint32_t),void *user);
#endif
