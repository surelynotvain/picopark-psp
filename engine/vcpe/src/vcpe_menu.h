/* Renderer-independent focus, actions, sliders/toggles and tabs. Feed pad-repeat
 * directions and edge-triggered accept/cancel; callbacks select sounds/drawing. */
#ifndef VCPE_MENU_H
#define VCPE_MENU_H
enum { VCPE_MENU_ACTION,VCPE_MENU_SLIDER,VCPE_MENU_TOGGLE,VCPE_MENU_TAB };
enum { VCPE_MENU_FOCUS=1,VCPE_MENU_CHANGE,VCPE_MENU_CONFIRM,VCPE_MENU_CANCEL };
typedef struct { int id,kind,disabled; float value,min,max,step; } VcpeMenuItem;
typedef struct { VcpeMenuItem *items; int count,focus,wrap; void (*event)(void *,int event,int id); void *user; } VcpeMenu;
int vcpe_menu_init(VcpeMenu *m,VcpeMenuItem *items,int count,void (*event)(void *,int,int),void *user);
int vcpe_menu_focus(VcpeMenu *m,int direction);
int vcpe_menu_hover(VcpeMenu *m,int index);
void vcpe_menu_input(VcpeMenu *m,int direction,int adjust,int confirm,int cancel);
#endif
