/* 2D cameras use x/y and z=0. Position/zoom smoothing and shake are separate;
 * deterministic cosmetic RNG never consumes the gameplay stream. */
#ifndef VCPE_CAM_H
#define VCPE_CAM_H
#include "vcpe_math.h"
typedef struct { float position[3],target[3],offset[3],zoom,target_zoom,follow_rate,shake,shake_left,shake_duration; VcpeRng rng; } VcpeCam;
typedef struct { float time,position[3],zoom; } VcpeCamKey;
void vcpe_cam_init(VcpeCam *c,uint32_t seed);
void vcpe_cam_shake(VcpeCam *c,float amplitude,float seconds);
void vcpe_cam_tick(VcpeCam *c,float dt);
void vcpe_cam_view(const VcpeCam *c,float position[3]);
/* Sorted absolute-time keys; clamp outside sequence. Sets position and target. */
int vcpe_cam_sequence(VcpeCam *c,const VcpeCamKey *keys,int count,float time);
#endif
