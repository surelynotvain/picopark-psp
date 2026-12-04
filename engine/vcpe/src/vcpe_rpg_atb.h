#ifndef VCPE_RPG_ATB_H
#define VCPE_RPG_ATB_H
typedef struct { float gauge,speed; int ready,active; } VcpeRpgAtbMember;
typedef struct { VcpeRpgAtbMember *members; int count,mode,cursor; float threshold; } VcpeRpgAtb;
enum { VCPE_RPG_ATB_WAIT,VCPE_RPG_ATB_SEMI,VCPE_RPG_ATB_FULL };
int vcpe_rpg_atb_init(VcpeRpgAtb *a,VcpeRpgAtbMember *m,int count,float threshold,int mode);
void vcpe_rpg_atb_tick(VcpeRpgAtb *a,float dt,int message_or_animation_wait);
int vcpe_rpg_atb_next(VcpeRpgAtb *a);
void vcpe_rpg_atb_consume(VcpeRpgAtb *a,int member,float delay);
void vcpe_rpg_atb_clear(VcpeRpgAtb *a,int member);
#endif
