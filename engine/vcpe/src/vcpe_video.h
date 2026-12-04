/* VCPE video: full-motion video without the firmware's MPEG modules. tools/vcpe_video.py turns anything ffmpeg reads
 * into a VCV1 clip: 8-bit palette frames, each the XOR with the previous one as an LZ4 block. Decoding is plain C and
 * costs little CPU. Short clips (menus, transitions) can live in RAM and switch instantly; long ones stream from the
 * PAK one frame at a time. Sound is separate: start a vcpe_audio music track or sound effect along with the clip.
 *
 *   vcpe_video_buffers(w, h);                          // once: largest clip; all clips share the picture
 *   static VcpeVideo v;                                // static or memalign(64): it holds the aligned palette
 *   vcpe_video_open_mem(&v, blob, size, loop);         // or vcpe_video_open_pak(&v, off, size, loop)
 *   each update: if (vcpe_video_update(&v, dt)) ...it ended (never with loop)...
 *   each draw:   vcpe_video_draw(&v, 0, 0, VCPE_SCR_W, VCPE_SCR_H);   // vcpe_video_draw.c, the GE half
 *   vcpe_video_close(&v);
 *
 * This file and vcpe_video.c are plain C (host tests); only vcpe_video_draw.c talks to the GE. */
#ifndef VCPE_VIDEO_H
#define VCPE_VIDEO_H
#include <stdint.h>

typedef struct {
    char magic[4];
    uint16_t w, h;
    float fps;
    uint32_t frames, max_frame;
    uint32_t palette[256];       /* RGBA, the GE's 8888 byte order */
} VcpeVideoHeader;               /* 1044 bytes, then u32 offset[frames + 1] */

typedef struct {
    const uint8_t *mem;          /* whole clip in RAM, or 0: streamed */
    uint32_t pak_off, size;
    VcpeVideoHeader head;
    uint32_t clut[256] __attribute__((aligned(64)));   /* the GE reads this copy: head.palette is not aligned */
    uint32_t *table;             /* streamed clips: allocated; in RAM: points into the clip */
    uint8_t *picture;            /* w * h palette indexes, the GE's texture; shared, from vcpe_video_buffers */
    uint8_t *work;               /* one decompressed frame */
    uint8_t *cmp;                /* streamed: one compressed frame */
    int cmp_owned, table_owned;
    int frame;                   /* decoded frame, -1 before the first */
    int loop, ended, changed;
    float clock;
} VcpeVideo;

/* Picture and work buffers for clips up to w x h (allocated once, kept). 0: out of memory. Call before opening. */
int vcpe_video_buffers(int w, int h);
/* 0 ok, -1 not VCV1 or damaged, -2 out of memory, -3 larger than vcpe_video_buffers, -4 read failed */
int vcpe_video_open_mem(VcpeVideo *v, const void *blob, uint32_t size, int loop);
int vcpe_video_open_pak(VcpeVideo *v, uint32_t pak_off, uint32_t size, int loop);
/* Advance by dt seconds. Late frames are decoded, not dropped (each needs the one before), at most 4 per call; then
 * the clock is pulled back, so a slow card slows the clip down instead of stalling the game. 1: finished. */
int vcpe_video_update(VcpeVideo *v, float dt);
void vcpe_video_rewind(VcpeVideo *v);
void vcpe_video_close(VcpeVideo *v);
void vcpe_video_draw(VcpeVideo *v, float x, float y, float w, float h);   /* inside vcpe_gfx_begin/end, bilinear */
/* the LZ4 block decoder: bytes written, -1 on damaged input (never writes past dst_cap) */
int vcpe_lz4_decode(const uint8_t *src, int src_n, uint8_t *dst, int dst_cap);
#endif
