#ifndef VCPE_SCRIM_H
#define VCPE_SCRIM_H
#include <stdint.h>
/* PSP RGBA colour 0xAABBGGRR. Caller draws inside a VCPE frame. */
void vcpe_scrim_fade(uint32_t color,float alpha);
void vcpe_scrim_letterbox(uint32_t color,float fraction);
void vcpe_scrim_vignette(uint32_t color,float strength,int bands);
#endif
