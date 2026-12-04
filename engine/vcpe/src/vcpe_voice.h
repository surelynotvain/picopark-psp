/* Optional sound-policy layer. Callbacks isolate engine policy from a game's
 * sound table and hardware mixer. Voices are allocated from a caller-selected
 * range so music loops can reserve channels. */
#ifndef VCPE_VOICE_H
#define VCPE_VOICE_H
#include <stdint.h>
#define VCPE_VOICE_AMBIENTS 4
typedef struct { int (*start)(void *,int,float,int,int); int (*active)(void *,int); void (*stop)(void *,int); void (*gain)(void *,int,int); void (*music_scale)(void *,int,int); void *user; } VcpeVoiceOps;
typedef struct { int handle,sound,priority,loop,age,gain; } VcpeVoiceSlot;
typedef struct { VcpeVoiceOps ops; VcpeVoiceSlot *slots; int count,first,last,age,jingle_duck; int ambient[VCPE_VOICE_AMBIENTS],ambient_to[VCPE_VOICE_AMBIENTS]; float fade[VCPE_VOICE_AMBIENTS]; } VcpeVoice;
int vcpe_voice_policy_init(VcpeVoice *v,VcpeVoiceSlot *slots,int count,int first,int last,const VcpeVoiceOps *ops);
int vcpe_voice_policy_play(VcpeVoice *v,int sound,int priority,float pitch,int loop,int gain);
void vcpe_voice_policy_stop(VcpeVoice *v,int handle);
void vcpe_voice_policy_jingle(VcpeVoice *v,int sound,float duck);
int vcpe_voice_policy_ambient(VcpeVoice *v,int lane,int sound,float seconds);
void vcpe_voice_policy_tick(VcpeVoice *v,float dt);
#endif
