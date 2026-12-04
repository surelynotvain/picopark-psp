#ifndef VCPE_RPG_HELPERS_H
#define VCPE_RPG_HELPERS_H
#include <stddef.h>
/* Find <key: value> in a notetag line, case-sensitive; output is a borrowed slice. */
int vcpe_rpg_note_tag(const char *text,const char *key,const char **value,size_t *length);
int vcpe_rpg_difficulty_next(int current,int count,int direction);
/* Stock escape growth and bounded probability helper. */
float vcpe_rpg_escape_ratio(float troop_agility,float party_agility,int attempts);
int vcpe_rpg_escape_roll(float ratio,float random01);
#endif
