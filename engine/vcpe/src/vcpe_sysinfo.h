#ifndef VCPE_SYSINFO_H
#define VCPE_SYSINFO_H
#include <stdint.h>
/* Compact technical overlay. Requires PSP power/memory SDK; draw inside frame. */
void vcpe_sysinfo_draw(float x,float y,uint32_t color,float line_height);
#endif
