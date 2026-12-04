/* Node runner with UTF-8 typewriter, timed subtitles, choices and event/cutscene
 * callbacks. Data is caller-owned. next=-1 ends. Choice labels are localized by
 * the consumer; no renderer, audio or game schema is imposed. */
#ifndef VCPE_DIALOGUE_H
#define VCPE_DIALOGUE_H
#include <stddef.h>
enum { VCPE_DIALOGUE_LINE,VCPE_DIALOGUE_WAIT,VCPE_DIALOGUE_EVENT,VCPE_DIALOGUE_CHOICE,VCPE_DIALOGUE_END };
typedef struct { const char *label; int next; } VcpeDialogueChoice;
typedef struct { int kind,next,speaker,event; const char *text; float seconds,chars_per_second; const VcpeDialogueChoice *choices; int count; } VcpeDialogueNode;
typedef struct { const VcpeDialogueNode *nodes; int count,index,finished,error; float elapsed,characters; size_t visible_bytes; int visible_chars; void (*event)(void *,int); void *user; } VcpeDialogue;
int vcpe_dialogue_start(VcpeDialogue *d,const VcpeDialogueNode *nodes,int count,int first,void (*event)(void *,int),void *user);
/* At most 64 automatic transitions per update; cyclic malformed data -> error. */
void vcpe_dialogue_tick(VcpeDialogue *d,float dt,int advance);
int vcpe_dialogue_choose(VcpeDialogue *d,int choice);
const VcpeDialogueNode *vcpe_dialogue_node(const VcpeDialogue *d);
#endif
