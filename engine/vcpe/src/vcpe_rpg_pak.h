/* Validated views into an RPG Maker (RGSS) BSPK v2 section archive. Data stays
 * caller-owned; all offsets are checked against total size and sections may not overlap. */
#ifndef VCPE_RPG_PAK_H
#define VCPE_RPG_PAK_H
#include <stddef.h>
#include <stdint.h>
typedef struct { char name[9]; uint32_t offset,size; } VcpeRpgSection;
typedef struct { const uint8_t *data; uint32_t size,stamp; int count; VcpeRpgSection sections[30]; } VcpeRpgPak;
int vcpe_rpg_pak_open(VcpeRpgPak *p,const void *data,size_t size);
const void *vcpe_rpg_pak_section(const VcpeRpgPak *p,const char *name,uint32_t *size);
/* Generic sorted {u32 id,float scale} records; return 1 found, 0 absent, -1 malformed. */
int vcpe_rpg_pak_image_scale(const void *records,uint32_t bytes,uint32_t id,float *scale);
/* Generic sorted {u32 image id,u32 track index} map; missing -> -1. */
int vcpe_rpg_pak_track_index(const void *records,uint32_t bytes,uint32_t image);
#endif
