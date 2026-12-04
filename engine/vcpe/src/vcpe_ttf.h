/* VCPE TrueType text: the PSP rasterizes TrueType/OpenType (glyf) fonts itself at runtime, so text is laid out the
 * way a desktop does it instead of being baked into pictures on the PC:
 *   no hinting (letters keep the font's real shapes and spacing at small sizes)
 *   pen positions in quarter pixels (each glyph is rasterized at the sub-pixel offset it lands on)
 *   kerning from the font's GPOS/kern tables
 *   any string at any pixel size, including translations typed in later
 * Glyphs are cached as white-with-alpha T8 texels on two 512x512 pages and drawn as tinted quads through vcpe_gfx
 * (batched when batching is on). A page is recycled only when the frame being built has not used it.
 *
 *   VcpeTtf *f = vcpe_ttf_open(font_file_bytes, size);      // the bytes stay owned by the game, keep them
 *   inside vcpe_gfx_begin/end: vcpe_ttf_draw(f, 13, x, baseline_y, "Hello", color);
 *
 * Built on stb_truetype (public domain, shipped with the pspdev toolchain). No GSUB: ligatures are not formed. */
#ifndef VCPE_TTF_H
#define VCPE_TTF_H
#include <stdint.h>

typedef struct VcpeTtf VcpeTtf;

/* data: a .ttf/.otf (glyf outlines) in memory, kept alive by the caller. 0 if it is not a usable font */
VcpeTtf *vcpe_ttf_open(const void *data, uint32_t size);

/* 5.6: signed-distance-field fonts (e.g. a Unity TextMeshPro SDF atlas, when the build has no font file). Glyphs
 * are rasterized from the distance field at the exact pixel size and quarter-pixel phase they are drawn at, into the
 * same glyph cache, so small text keeps whole strokes (a downscaled picture of a big glyph drops them).
 * Atlas: 8-bit, top-down rows, 0.5 = the outline, `spread` atlas pixels of distance from 0.5 to 0 or 1. Glyph
 * metrics are in atlas pixels at `point` size: bx = pen to the rectangle's left, by = baseline up to its top. The
 * glyph table is sorted by codepoint. Everything stays owned by the caller. */
typedef struct {
    uint32_t cp;
    float adv, bx, by;
    float x, y, w, h;                /* the glyph's rectangle in the atlas (the outline box, no padding) */
} VcpeTtfSdfGlyph;
typedef struct {
    const uint8_t *atlas;
    int atlas_w, atlas_h;
    float point, spread;             /* the size the metrics are for; distance range in atlas pixels */
    float ascent, descent, line;     /* at `point`, descent negative */
    const VcpeTtfSdfGlyph *glyphs;
    int nglyphs;
} VcpeTtfSdf;
VcpeTtf *vcpe_ttf_open_sdf(const VcpeTtfSdf *sdf);

/* 5.6: coverage-to-alpha curve for every font: alpha = coverage^(1/gamma). 1 = linear; the default 1.45 thickens
 * the anti-aliased edges of small unhinted text, which reads thin and grey on the PSP's LCD. Set it before
 * drawing (it changes the shared palette). */
void vcpe_ttf_gamma(float gamma);
/* pixel metrics for an em size of px pixels (as FreeType's FT_Set_Pixel_Sizes): ascent rounded up the way FreeType
 * reports it, descent (negative), line height */
float vcpe_ttf_ascent(const VcpeTtf *f, float px);
float vcpe_ttf_descent(const VcpeTtf *f, float px);
float vcpe_ttf_line(const VcpeTtf *f, float px);
int vcpe_ttf_has(const VcpeTtf *f, uint32_t codepoint);
/* advance width of a UTF-8 string with kerning ('\n' not handled: one line) */
float vcpe_ttf_width(VcpeTtf *f, float px, const char *s);
/* draw one line; (x, y) = pen start on the baseline. Returns the advance width. Missing characters draw as '?' */
float vcpe_ttf_draw(VcpeTtf *f, float px, float x, float y, const char *s, uint32_t color);
void vcpe_ttf_xscale(float s);   /* squeeze the next lines horizontally (0..1; 1 = off) */
/* 4.0: rasterize these characters (UTF-8) at this size now, at every sub-pixel phase, e.g. behind the loading
 * screen before a dialog scene. Returns how many glyphs were rasterized. The cache holds two 512x512 pages: prewarm
 * what the next scene shows, not whole alphabets at many sizes */
int vcpe_ttf_prewarm(VcpeTtf *f, float px, const char *chars);
/* forget every cached glyph (both pages are cleared at the next use) */
void vcpe_ttf_cache_reset(void);
/* Allocated atlas texels, excluding lookup tables: initially 0, then 256 KiB, up to 512 KiB. */
uint32_t vcpe_ttf_resident_bytes(void);

extern int vcpe_stat_ttf_raster;   /* glyphs rasterized since the last vcpe_ttf_stat_reset (cache misses) */
void vcpe_ttf_stat_reset(void);

#endif
