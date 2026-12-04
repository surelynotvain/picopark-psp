#ifndef VCPE_ISO_H
#define VCPE_ISO_H
typedef struct { float x,y,half_width,half_height,elevation; } VcpeIso;
void vcpe_iso_project(const VcpeIso *v,float x,float y,float z,float out[2]);
int vcpe_iso_unproject(const VcpeIso *v,float x,float y,float z,float out[2]);
void vcpe_iso_outline(const VcpeIso *v,float x,float y,float z,float out[8]);
/* xy pairs -> screen-space strip of left/right pairs, 4 floats per vertex. */
int vcpe_iso_path(const VcpeIso *v,const float *xy,int count,float z,float width,float *strip,int capacity);
#endif
