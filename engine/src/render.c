/* Drawing the stage on the PSP: the map as cream blocks with an orange outline on their open edges (like the stage
 * icons of the original), the actors from the sprite atlas, the stage's displays. World -> screen: x 0.375,
 * y 0.375 after the stage's offsetY (and the camera on the tall stages). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "vcpe.h"
#include "pp.h"
#ifdef PP_ALT
#include <pspgu.h>
#include <pspkernel.h>
#endif

#define S WORLD_SCALE
#define COL_BG      0xFFFFFFFFu   /* ABGR: the original level colours (atlas tiles): white room */
#define COL_FILL    0xFFA5D8FFu   /* cream 255,216,165 */
#define COL_EDGE    0xFF4D86FFu   /* orange 255,134,77 */
#define COL_DARK    0xFF404040u
#define COL_WHITE   0xFFFFFFFFu

float world_sx(float wx) { return wx * S; }
float world_sy(float wy) { return (wy + W_.def->offy - W_.cam_y) * S + 1; }

void spr_draw(int spr, float sx, float sy, int flip, uint32_t color)
{
    const SpriteDef *s = &g_sprites[spr];
    if (!vcpe_bind_page(s->page))
        return;
    float x0 = floorf(sx - s->ax + 0.5f), y0 = floorf(sy - s->ay + 0.5f);
    if (flip)
        vcpe_quad(x0, y0, x0 + s->w, y0 + s->h, s->x + s->w, s->y, s->x, s->y + s->h, color);
    else
        vcpe_quad(x0, y0, x0 + s->w, y0 + s->h, s->x, s->y, s->x + s->w, s->y + s->h, color);
}

/* a sprite stretched over a world box (frames, lamps) */
static void spr_box_world(int spr, float x, float y, float w, float h, uint32_t color)
{
    const SpriteDef *s = &g_sprites[spr];
    if (!vcpe_bind_page(s->page))
        return;
    float x0 = floorf(world_sx(x) + 0.5f), y0 = floorf(world_sy(y) + 0.5f);
    float x1 = floorf(world_sx(x + w) + 0.5f), y1 = floorf(world_sy(y + h) + 0.5f);
    vcpe_quad(x0, y0, x1, y1, s->x, s->y, s->x + s->w, s->y + s->h, color);
}

void spr_draw_world(int spr, float wx, float wy, int flip, uint32_t color)
{
    spr_draw(spr, world_sx(wx), world_sy(wy), flip, color);
}

void text_draw(float x, float y, const char *s, uint32_t color, float scale)
{
    vcpe_font_draw(&g_font, x, y, s, -1, color, scale);
}

float text_width(const char *s, float scale) { return vcpe_font_width(&g_font, s, -1, scale); }

void text_draw_c(float cx, float y, const char *s, uint32_t color, float scale)
{
    vcpe_font_draw(&g_font, floorf(cx - text_width(s, scale) / 2 + 0.5f), y, s, -1, color, scale);
}

/* ------------------------------------------------------------------ the map, as rectangles (rebuilt when it changes) */
typedef struct { int16_t x, y, w, h; uint32_t c; } MapRect;
static MapRect rects[2600];
static int nrects;

static int solid(int x, int y)
{
    if (x < 0 || x >= W_.W || y < 0 || y >= W_.H) return 0;
    int c = W_.chip[x * W_.H + y];
    if (c >= MC_DLU && c <= MC_DRD) return 0;      /* the green pipes are sprites, not wall */
    return W_.solidmap[x * W_.H + y];
}
static int chip(int x, int y) { return W_.chip[x * W_.H + y]; }
static int is_brick(int c) { return c >= MC_BR1 && c <= MC_BR5; }

static void add_rect(int x, int y, int w, int h, uint32_t c)
{
    if (nrects < (int)(sizeof rects / sizeof rects[0]))
        rects[nrects++] = (MapRect){(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, c};
}

static void build_map(void)
{
    static const uint32_t brick_col[5] = {0xFFD8E070u, 0xFF80E080u, 0xFF6098F0u, 0xFFE070E0u, 0xFFF0B060u};
    nrects = 0;
    for (int y = 0; y < W_.H; y++)
        for (int x = 0; x < W_.W;) {
            int c = chip(x, y);
            if (!solid(x, y) || is_brick(c)) { x++; continue; }
            int x1 = x;
#ifdef PP_ALT
            x1 = x + 1;                    /* demo: one rectangle per tile (TODO: merge runs) */
#else
            while (x1 < W_.W && solid(x1, y) && !is_brick(chip(x1, y))) x1++;
#endif
            add_rect(x * TILE, y * TILE, (x1 - x) * TILE, TILE, COL_FILL);
            x = x1;
        }
    for (int y = 0; y < W_.H; y++)
        for (int x = 0; x < W_.W; x++) {
            int c = chip(x, y);
            if (!solid(x, y)) continue;
            if (is_brick(c)) {       /* a dark-edged square with a light core */
                uint32_t bc = brick_col[c - MC_BR1];
                add_rect(x * TILE + 1, y * TILE + 1, TILE - 2, TILE - 2, 0xFF404040u);
                add_rect(x * TILE + 4, y * TILE + 4, TILE - 8, TILE - 8, bc);
                add_rect(x * TILE + 10, y * TILE + 10, TILE - 20, TILE - 20, 0xFF404040u);
                add_rect(x * TILE + 12, y * TILE + 12, TILE - 24, TILE - 24, bc);
                continue;
            }
            /* outlines on the edges facing open space; a lone block (MC_BLK) has its own all round */
            int blk = c == MC_BLK;
            #define OPEN(xx, yy) (!solid(xx, yy) || (blk != (chip(xx, yy) == MC_BLK)))
            if (OPEN(x, y - 1) && y > 0) add_rect(x * TILE, y * TILE, TILE, 3, COL_EDGE);
            if (OPEN(x, y + 1) && y < W_.H - 1) add_rect(x * TILE, y * TILE + TILE - 3, TILE, 3, COL_EDGE);
            if (OPEN(x - 1, y) && x > 0) add_rect(x * TILE, y * TILE, 3, TILE, COL_EDGE);
            if (OPEN(x + 1, y) && x < W_.W - 1) add_rect(x * TILE + TILE - 3, y * TILE, 3, TILE, COL_EDGE);
            if (blk) {               /* each lone block on its own */
                if (chip(x, y - 1) == MC_BLK) add_rect(x * TILE, y * TILE, TILE, 2, COL_EDGE);
                if (chip(x - 1, y) == MC_BLK) add_rect(x * TILE, y * TILE, 2, TILE, COL_EDGE);
            }
            #undef OPEN
            /* round the outer corners (one pixel on the PSP) */
            for (int dy = -1; dy <= 1; dy += 2)
                for (int dx = -1; dx <= 1; dx += 2) {
                    if (x + dx < 0 || x + dx >= W_.W || y + dy < 0 || y + dy >= W_.H) continue;
                    if (solid(x + dx, y) || solid(x, y + dy) || solid(x + dx, y + dy)) continue;
                    int cx = dx < 0 ? x * TILE : x * TILE + TILE - 3, cy = dy < 0 ? y * TILE : y * TILE + TILE - 3;
                    add_rect(cx, cy, 3, 3, COL_BG);
                    add_rect(cx - dx * 3, cy - dy * 3, 3, 3, COL_EDGE);
                }
        }
    W_.map_dirty = 0;
}

#ifdef PP_ALT
/* demo renderer for the room: rasterised on the CPU into a texture every frame, each pixel testing the map
 * rectangles of its tile row and the rows next to it (the rounded corners reach over), last one wins.
 * TODO: draw the rectangles with the GE again once the look is final. */
static uint32_t map_tex[512 * 272] __attribute__((aligned(64)));

static void raster_map(void)
{
    vcpe_gfx_gpu_wait();   /* VCPE pipeline: the GE may still read last frame's texture */
    static int16_t sx0[2600], sy0[2600], sx1[2600], sy1[2600];
    static uint32_t col[2600];
    static int16_t row_list[2600];
    for (int i = 0; i < nrects; i++) {          /* world -> screen, rounded like fill_world */
        sx0[i] = (int16_t)floorf(world_sx(rects[i].x) + 0.5f);
        sy0[i] = (int16_t)floorf(world_sy(rects[i].y) + 0.5f);
        sx1[i] = (int16_t)floorf(world_sx(rects[i].x + rects[i].w) + 0.5f);
        sy1[i] = (int16_t)floorf(world_sy(rects[i].y + rects[i].h) + 0.5f);
        if (sx1[i] <= sx0[i]) sx1[i] = sx0[i] + 1;
        if (sy1[i] <= sy0[i]) sy1[i] = sy0[i] + 1;
        col[i] = rects[i].c;
    }
    uint32_t bg = COL_BG;
    int band_y1 = -1, n = 0;
    for (int y = 0; y < 272; y++) {
        if (y >= band_y1) {                     /* the rectangles of this tile row */
            int ty = (int)floorf((y - 1) / S / TILE + (W_.cam_y - W_.def->offy) / TILE);
            band_y1 = (int)floorf(world_sy((ty + 1) * TILE) + 0.5f);
            if (band_y1 <= y) band_y1 = y + 1;
            int near0 = (int)floorf(world_sy((ty - 1) * TILE) + 0.5f), near1 = (int)floorf(world_sy((ty + 2) * TILE) + 0.5f);
            n = 0;
            for (int i = 0; i < nrects; i++)
                if (sy0[i] < near1 && sy1[i] > near0) row_list[n++] = (int16_t)i;
        }
        uint32_t *out = map_tex + y * 512;
        for (int x = 0; x < 480; x++) {
            uint32_t c = bg;
            for (int k = 0; k < n; k++) {
                int i = row_list[k];
                if (x >= sx0[i] && x < sx1[i] && y >= sy0[i] && y < sy1[i]) c = col[i];
            }
            out[x] = c;
        }
    }
    sceKernelDcacheWritebackRange(map_tex, sizeof map_tex);
}

static void draw_map_tex(void)
{
    vcpe_gfx_flush();      /* VCPE batching: send the queued engine draws before the raw sceGu calls */
    vcpe_blend(0);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 512, 512, 512, map_tex);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    vcpe_quad(0, 0, 480, 272, 0, 0, 480, 272, 0xFFFFFFFFu);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);    /* back to what the sprites expect */
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    vcpe_unbind();         /* the engine's page cache must bind its own texture again */
    vcpe_gfx_state_reset();
}
#endif

static void fill_world(float x, float y, float w, float h, uint32_t c)
{
    float fx0 = floorf(world_sx(x) + 0.5f), fy0 = floorf(world_sy(y) + 0.5f);
    float fx1 = floorf(world_sx(x + w) + 0.5f), fy1 = floorf(world_sy(y + h) + 0.5f);
    if (fx1 <= fx0) fx1 = fx0 + 1;
    if (fy1 <= fy0) fy1 = fy0 + 1;
    if (fy1 < 0 || fy0 > 272) return;
    vcpe_fill(fx0, fy0, fx1 - fx0, fy1 - fy0, c);
}

/* a solid thing drawn like the map: cream with an orange outline */
static void block_world(float x, float y, float w, float h)
{
    fill_world(x, y, w, h, COL_EDGE);
    if (w > 8 && h > 8)
        fill_world(x + 3, y + 3, w - 6, h - 6, COL_FILL);
}

static int cat_sprite(int color, int frame) { return SPR_CAT0_0 + color * NUM_CAT_FRAMES + frame; }

static void text_world_c(float wx, float wy, const char *s, uint32_t c, float scale)
{
    text_draw_c(world_sx(wx), world_sy(wy), s, c, scale);
}

/* the original's framed number displays */
/* "%02d.%02d" with the original's clamps (whole seconds 0..99, the hundredths truncated), at 32 px:
 * align 0 centred on x, 1 ending at x, -1 starting at x; the text is centred on y */
static void stopwatch_text(float x, float y, const char *pre, float v, const char *post, uint32_t c, int align)
{
    char b[32];
    int s = (int)v, cs = (int)(v * 100) % 100;
    if (s < 0) s = 0; else if (s > 99) s = 99;
    if (cs < 0) cs = -cs;
    snprintf(b, sizeof b, "%s%02d.%02d%s", pre, s, cs, post);
    float w = text_width(b, 1.0f) / S;                  /* the font is baked at 12 px = 32 world units */
    text_world_c(align == 0 ? x : align > 0 ? x - w / 2 : x + w / 2, y - 16, b, c, 1.0f);
}

static void framed_world(float cx, float y, const char *s, uint32_t c)
{
    float w = text_width(s, 1.0f) / S + 24;
    spr_box_world(SPR_SWFRAME, cx - w / 2, y, w, 40, COL_WHITE);
    text_world_c(cx, y + 9, s, c, 1.0f);
}

/* the falling-block well, in the stage like the original: cream, the inlets on top, the lines still to go */
int puzzle_inlet_wall(int x, int y);
void puzzle_draw(float top)
{
    (void)top;
    if (!W_.pz.active && !W_.pz.endless && W_.def->type != 2) return;
    static const uint32_t fill[2] = {0xFFF6B068u, 0xFF8C8CF7u}, edge[2] = {0xFFD08030u, 0xFF5A5AD0u};   /* P1 blue, P2 coral */
    const float cs = 24, x0 = 456, y0 = 96;
    /* The puzzle's own map (54 x 23 chips of 24 from the room's top-left) is wall all round the well, drawn like the
     * room's chips: the fill, and an edge where a chip faces open space (L19/L22 videos: the room above the floor is
     * all wall but the well, its four inlets and the counter's slot). */
    const PuzzleDef *d = W_.def->puzzle;
    static const PuzzleDef *built;
    static MapRect pr[700];
    static int npr;
    if (d && d->full && built != d) {
        int fw = d->full_w, fh = d->full_h;
        #define FS(xx, yy) ((xx) < 0 || (xx) >= fw || (yy) < 0 || (yy) >= fh || d->full[(yy) * fw + (xx)])
        npr = 0;
        for (int y = 0; y < fh; y++)
            for (int x = 0; x < fw;) {
                if (!FS(x, y)) { x++; continue; }
                int x1 = x;
                while (x1 < fw && FS(x1, y)) x1++;
                if (npr < 700) pr[npr++] = (MapRect){(int16_t)(x * cs), (int16_t)(y * cs), (int16_t)((x1 - x) * cs), (int16_t)cs, COL_FILL};
                x = x1;
            }
        for (int y = 0; y < fh; y++)
            for (int x = 0; x < fw; x++) {
                if (!FS(x, y) || npr > 696) continue;
                int X = x * cs, Y = y * cs, C = cs;
                if (!FS(x, y - 1)) pr[npr++] = (MapRect){(int16_t)X, (int16_t)Y, (int16_t)C, 3, COL_EDGE};
                if (!FS(x, y + 1)) pr[npr++] = (MapRect){(int16_t)X, (int16_t)(Y + C - 3), (int16_t)C, 3, COL_EDGE};
                if (!FS(x - 1, y)) pr[npr++] = (MapRect){(int16_t)X, (int16_t)Y, 3, (int16_t)C, COL_EDGE};
                if (!FS(x + 1, y)) pr[npr++] = (MapRect){(int16_t)(X + C - 3), (int16_t)Y, 3, (int16_t)C, COL_EDGE};
            }
        #undef FS
        built = d;
    }
    if (d && d->full)
        for (int k = 0; k < npr; k++) fill_world(pr[k].x, pr[k].y, pr[k].w, pr[k].h, pr[k].c);
    else {
        const float w = PZ_W * cs;
        fill_world(x0 - 3, y0 - 3, w + 6, PZ_H * cs + 6, COL_EDGE);
        fill_world(x0, y0, w, PZ_H * cs, COL_BG);
    }
    for (int y = 0; y < PZ_H; y++)
        for (int x = 0; x < W_.pz.cols; x++)
            if (W_.pz.cell[y][x]) {
                int c = (W_.pz.cell[y][x] - 1) & 1;
                fill_world(x0 + x * cs, y0 + y * cs, cs, cs, edge[c]);
                fill_world(x0 + x * cs + 3, y0 + y * cs + 3, cs - 6, cs - 6, fill[c]);
            }
    for (int p = 0; p < W_.nplayers; p++) {
        int xy[4][2];
        int count = puzzle_piece_cells(p, xy);
        for (int k = 0; k < count; k++)
            if (xy[k][1] >= 0) {
                fill_world(x0 + xy[k][0] * cs, y0 + xy[k][1] * cs, cs, cs, edge[p & 1]);
                fill_world(x0 + xy[k][0] * cs + 3, y0 + xy[k][1] * cs + 3, cs - 6, cs - 6, fill[p & 1]);
            }
    }
    char b[32];
    if (W_.pz.endless) snprintf(b, sizeof b, "%d", W_.pz.score);
    else snprintf(b, sizeof b, "%d", W_.pz.target - W_.pz.lines > 0 ? W_.pz.target - W_.pz.lines : 0);
    if (d && d->full)   /* the map's slot is the frame; the number centred on (infoX, infoY) = (636, 48) at size 48 */
        text_world_c(636, 48 - 17.5f * 1.5f, b, COL_EDGE, 1.5f);   /* digits measured centred 17.5 x scale below y */
    else
        framed_world(640, 26, b, COL_EDGE);
}

/* the majority stages' gamepad sign (atlas 224,320: 40 x 20 pixels, 4 world units each), drawn pixel by pixel so it
 * stays crisp; each d-pad arm fills from the centre with the share of players pressing it, the button from the bottom */
static const char *const GAMEPAD[20] = {
    ".######################################.",
    "##oooooooooooooooooooooooooooooooooooo##",
    "#oooooooooooooooooooooooooooooooooooooo#",
    "#oooooo######oooooooooooooooooooooooooo#",
    "#oooooo#....#oooooooooooooooooooooooooo#",
    "#oooooo#....#oooooooooooooooo######oooo#",
    "#oooooo#....#ooooooooooooooo#......#ooo#",
    "#oo#####....#####oooooooooo#........#oo#",
    "#oo#............#oooooooooo#........#oo#",
    "#oo#............#oooooooooo#........#oo#",
    "#oo#............#oooooooooo#........#oo#",
    "#oo#............#oooooooooo#........#oo#",
    "#oo#####....#####oooooooooo#........#oo#",
    "#oooooo#....#ooooooooooooooo#......#ooo#",
    "#oooooo#....#oooo###ooo###ooo######oooo#",
    "#oooooo#....#oooo#.#ooo#.#ooooooooooooo#",
    "#oooooo######oooo###ooo###ooooooooooooo#",
    "#oooooooooooooooooooooooooooooooooooooo#",
    "##oooooooooooooooooooooooooooooooooooo##",
    ".######################################.",
};

static void draw_vote_pad(float gx, float gy)
{
    char g[20][41];
    for (int r = 0; r < 20; r++) memcpy(g[r], GAMEPAD[r], 41);
    int votes[5] = {0, 0, 0, 0, 0};                 /* left, right, up, down, jump */
    for (int p = 0; p < W_.nplayers; p++) {
        unsigned in = g_input[p];
        votes[0] += (in & IN_LEFT) != 0; votes[1] += (in & IN_RIGHT) != 0;
        votes[2] += (in & IN_UP) != 0; votes[3] += (in & IN_DOWN) != 0; votes[4] += (in & IN_JUMP) != 0;
    }
    int n = W_.nplayers > 0 ? W_.nplayers : 1;
    for (int d = 0; d < 4; d++) {
        int k = (4 * votes[d] + n - 1) / n;         /* cells of the arm's 4, from the centre */
        for (int c = 0; c < k; c++)
            for (int w = 0; w < 4; w++) {
                if (d == 0) g[8 + w][7 - c] = '#';
                if (d == 1) g[8 + w][12 + c] = '#';
                if (d == 2) g[7 - c][8 + w] = '#';
                if (d == 3) g[12 + c][8 + w] = '#';
            }
    }
    int rows = (8 * votes[4] + n - 1) / n;          /* the button's 8 rows, from the bottom */
    for (int r = 14 - rows; r < 14; r++)
        for (int c = 28; c < 36; c++)
            if (g[r][c] == '.') g[r][c] = '#';
    float x0 = floorf(world_sx(gx) + 0.5f), y0 = floorf(world_sy(gy) + 0.5f), k = 4 * S;
    for (int r = 0; r < 20; r++) {
        float ya = floorf(y0 + r * k + 0.5f), yb = floorf(y0 + (r + 1) * k + 0.5f);
        for (int c = 0; c < 40;) {
            int e = c;
            while (e < 40 && g[r][e] == g[r][c]) e++;
            float xa = floorf(x0 + c * k + 0.5f), xb = floorf(x0 + e * k + 0.5f);
            uint32_t col = g[r][c] == '#' ? COL_EDGE : g[r][c] == 'o' ? COL_FILL : COL_BG;
            if (!(g[r][c] == '.' && (r == 0 || r == 19)))   /* the rounded corners stay transparent */
                vcpe_fill(xa, ya, xb - xa, yb - ya, col);
            c = e;
        }
    }
}

/* SideActionBallPitcher (1400a0c70): the bottle (-23,-38,46,58) turned by the angle about the origin; away from
 * straight down (170..190) it lies on the stand (-25,-4,52,40) */
static void draw_pitcher(const Actor *a)
{
    float x = a->p[0], y = a->p[1];
    int deg = ((int)lrintf(a->p[2] / 90.0f) * 90 % 360 + 360) % 360;
    if (a->p[2] < 170 || a->p[2] > 190) spr_box_world(SPR_STAND, x - 25, y - 4, 52, 40, COL_WHITE);
    switch (deg) {
    case 0:   spr_box_world(SPR_BOTTLE, x - 23, y - 38, 46, 58, COL_WHITE); break;
    case 90:  spr_box_world(SPR_BOTTLE_R90, x - 20, y - 23, 58, 46, COL_WHITE); break;
    case 180: spr_box_world(SPR_BOTTLE_R180, x - 23, y - 20, 46, 58, COL_WHITE); break;
    default:  spr_box_world(SPR_BOTTLE_R270, x - 38, y - 23, 58, 46, COL_WHITE); break;
    }
}

static void reel_symbol(const Actor *r, char *out)
{
    const char *s = r->sarg;
    for (int k = 0; k < r->i1 && s; k++) { s = strchr(s, '|'); if (s) s++; }
    out[0] = s ? s[0] : '?';
    out[1] = 0;
}

static void draw_overlay(void)
{
    if (W_.battle_phase == 1) {
        const char *s = "FINISH";
        float x = world_sx(W_.battle_t * (1280.0f / 3.0f)) - text_width(s, 1.5f);
        text_draw(x, world_sy(360) - 10, s, COL_EDGE, 1.5f);
        return;
    }
    if (W_.battle_phase >= 2)
        fill_world(0, W_.battle_line_y - 2, 1280, 4, 0xFF040404u);
    if (W_.battle_phase == 4) {
        static const uint32_t win_col[2] = {0xFFFFBF7Fu, 0xFF8C8CFFu};
        uint32_t col = W_.winner >= 0 ? win_col[W_.winner & 1] : COL_EDGE;
        float x = 516, y = 276, w = 248, h = 168;
        fill_world(x - 3, y - 3, w + 6, h + 6, 0xFF202020u);
        fill_world(x, y, w, h, col);
        fill_world(x + 6, y + 26, w - 12, h - 32, COL_BG);
        fill_world(x + w - 22, y + 6, 14, 14, 0xFF202020u);
        fill_world(x + w - 19, y + 9, 8, 8, col);
        if (W_.winner >= 0) {
            spr_draw_world(cat_sprite(W_.winner, 0), 640, 368, 0, COL_WHITE);
            text_world_c(640, 396, "WINNER", 0xFF202020u, 1.0f);
        } else {
            text_world_c(640, 356, "DRAW", 0xFF202020u, 1.1f);
        }
    }
}

void world_draw(void)
{
#ifdef PP_ALT
    W_.map_dirty = 1;                      /* demo: rebuilt every draw until bricks/bridges flag their changes */
#endif
    if (W_.map_dirty)
        build_map();
    vcpe_fill(0, 0, 480, 272, COL_BG);
    if (W_.def->type == 2) {               /* the pure puzzle stage */
        puzzle_draw(0);
        draw_overlay();
        return;
    }
#ifdef PP_ALT
    raster_map();
    draw_map_tex();
#else
    for (int i = 0; i < nrects; i++)
        fill_world(rects[i].x, rects[i].y, rects[i].w, rects[i].h, rects[i].c);
#endif
    for (int i = 0; i < W_.na; i++) {              /* the purple spiky ones live in the pipes: drawn under them */
        const Actor *a = &W_.a[i];
        if (a->alive && !a->hidden && a->kind == AK_UPDOWNENEMY)
            spr_draw_world(SPR_SPIKY0 + (W_.frame / 10) % 3, a->x + a->w / 2, a->y + a->h, 0, COL_WHITE);
    }
    for (int x = 0; x < W_.W; x++)                 /* the green pipes (2 x 2 chips) */
        for (int y = 0; y < W_.H; y++)
            if (chip(x, y) == MC_DLU)
                spr_draw_world(SPR_PIPE, x * TILE + TILE, y * TILE + 2 * TILE, 0, COL_WHITE);

    /* the puzzle's map and well (switch puzzles): under the actors, so the BestScore over the wall still shows */
    if (W_.pz.active || W_.pz.endless)
        puzzle_draw(0);
    /* back layer */
    for (int i = 0; i < W_.na; i++) {
        const Actor *a = &W_.a[i];
        if (!a->alive || a->hidden) continue;
        float cx = a->x + a->w / 2, by = a->y + a->h;
        char b[32];
        switch (a->kind) {
        case AK_GOAL:
            spr_draw_world(W_.door_open ? SPR_DOOR_OPEN : SPR_DOOR, cx, by, 0, COL_WHITE);
            break;
        case AK_KEYGOAL:                 /* the pipe the key goes into (a map chip), an arrow over it */
            /* 1400b0330: the arrow sprite turned -0x4000 (down), centred 100 above the origin; no update */
            spr_box_world(SPR_ARROWC_D, a->p[0] - 15, a->p[1] - 115, 30, 30, COL_WHITE);
            break;
        case AK_SWITCH:
        case AK_DEADSWITCH:
        case AK_PHYSICSSWITCH:
            spr_draw_world(a->i0 ? SPR_SWITCH_DOWN : SPR_SWITCH, cx, by, 0, COL_WHITE);
            if (a->kind == AK_DEADSWITCH)
                spr_draw_world(SPR_DONTPRESS, cx, by - 30, 0, COL_WHITE);
            break;
        case AK_COIN:
            spr_draw_world(SPR_COIN + (W_.frame / 8 + i) % 3, cx, by+1, 0, COL_WHITE);
            break;
        case AK_CHECKPOINT:
            spr_draw_world(SPR_FLAG, cx, by, 0, COL_WHITE);
            if (a->i0) text_world_c(cx, by - 92, "CHECK", COL_EDGE, 0.7f);
            break;
        case AK_WIND:                    /* the fan (facing left) with its wind lines */
            spr_draw_world(SPR_FAN, a->f1, a->y + 60, 0, COL_WHITE);
            for (int k = 0; k < 3; k++)
                spr_draw_world(SPR_WINDFX, a->f1 - 70 - fmodf(W_.frame * 2.0f + k * 40, 120), a->y + 8 + (k - 1) * 4, 0, COL_WHITE);
            break;
        case AK_BALLBOX: {               /* the key's jar; the still arrow over it (tip 96 above the jar's foot, as the
                                          * reference video measures) stays until the jar is gone */
            if (!a->i0) spr_draw_world(SPR_KEYJAR, cx, by, 0, COL_WHITE);
            else if (a->i1 > 20)         /* 1400bd810: alpha (t - 20) / 10, the key is out on its own */
                spr_draw_world(SPR_JAR, cx, by, 0, ((uint32_t)(255 * (a->i1 - 20) / 10) << 24) | 0xFFFFFFu);
            spr_draw_world(SPR_ARROWD, cx, a->p[1] - 87, 0, COL_WHITE);
            break;
        }
        case AK_LASERBALLPITCHER: case AK_BOUNDBALLPITCHER:
            draw_pitcher(a);
            break;
        case AK_PHYSICSBALLPITCHER:      /* the chute the balls drop from */
            fill_world(a->p[0] - 12, 32, 24, a->p[1] - 20, COL_EDGE);
            fill_world(a->p[0] - 20, a->p[1] + 2, 40, 10, COL_EDGE);
            break;
        case AK_MAJORITYCONTROLLER:      /* the pad the majority steers, showing the votes */
            draw_vote_pad(a->p[0] - 80, a->p[1] + 4);
            break;
        case AK_LASERKEYBOX: {           /* the jar with the key, cracking with each ball (14021a6d0), sprite (-23,-62,46,62) */
            int k = a->i0 < 2 ? a->i0 : 2;
            float al = a->i2 <= 0 || a->i2 > 30 ? 1.0f : a->i2 < 20 ? 0.0f : (a->i2 - 20) / 10.0f;
            spr_box_world(SPR_LJAR0 + k, a->p[0] - 23, a->p[1] - 62, 46, 62, ((uint32_t)(255 * al) << 24) | 0xFFFFFFu);
            break;
        }
        case AK_STOPWATCH:               /* SideActionStopWatch draw (1400c8380): "%02d.%02d" in 0xffff864d, size 32 */
            spr_box_world(SPR_SWF0, a->p[0] - 82, a->p[1] - 32, 164, 64, COL_WHITE);
            stopwatch_text(a->p[0], a->p[1], "", a->f0, "", 0xFF4D86FFu, 0);
            break;
        case AK_COOPSTOPWATCH: {         /* SideActionCoopStopWatch draw (1400a5850): "00.00 <" [total] "< 00.80" */
            /* the text colour is only picked while no watch runs: blue in the window, light red out of it; else it
             * keeps the watches' orange */
            uint32_t col = a->i2 == 1 ? 0xFFFF8F1Fu : a->i2 == 2 ? 0xFF8C8CFFu : 0xFF4D86FFu;
            spr_box_world(a->i0 == 1 ? SPR_SWF2 : a->i0 == 2 ? SPR_SWF1 : SPR_SWF0, a->p[0] - 82, a->p[1] - 32, 164, 64, COL_WHITE);
            stopwatch_text(a->p[0], a->p[1], "", a->f0, "", col, 0);
            stopwatch_text(a->p[0] - 100, a->p[1], "", a->f2, " <", col, 1);
            stopwatch_text(a->p[0] + 100, a->p[1], "< ", a->f1, "", col, -1);
            break;
        }
        case AK_TRAFFICLIGHT: {          /* 1400cbfb0: GO #459ae0/#00003c, STOP #ff8c8c/#3c0000; 1400cbde0: flash every 0.2s under 3.2s */
            float lx = a->p[0] - 64, ly = a->p[1] + 4;
            float rem = (W_.light == 2 ? 7.0f : 10.0f) - W_.light_t;
            int blink = (rem < 3.2f) && (((int)floorf((3.2f - rem) / 0.2f)) & 1);
            uint32_t go = (!W_.light_dead && W_.light == 0 && !blink) ? 0xFFE09A45u : 0xFF3C0000u;
            uint32_t stop = (!W_.light_dead && W_.light == 2 && !blink) ? 0xFF8C8CFFu : 0xFF00003Cu;
            spr_box_world(SPR_LIGHTFRAME, lx, ly, 128, 80, COL_WHITE);
            spr_box_world(SPR_DOT, lx + 18, ly + 18, 44, 44, go);
            spr_box_world(SPR_DOT, lx + 66, ly + 18, 44, 44, stop);
            break;
        }
        case AK_TEXT:
            if (a->sarg && a->sarg[0]) text_world_c(a->p[0], a->p[1], a->sarg, COL_EDGE, 1.2f);
            break;
        case AK_SWITCHTIMER: {           /* the framed "00:20" countdown */
            int t = (int)ceilf(W_.battle_left > 0 ? W_.battle_left : 0);
            snprintf(b, sizeof b, "%02d:%02d", t / 60, t % 60);
            framed_world(a->p[0], a->p[1] - 34, b, COL_EDGE);
            break;
        }
        case AK_RETRYTIMER: {            /* SideActionTimer draw (1400cb280): "%02d:%02d" of the seconds rounded up,
                                          * size 32, centred on (x, y) in the 164 x 64 frame (the reference video) */
            int t = (int)ceilf(W_.retry_left > 0 ? W_.retry_left : 0);
            snprintf(b, sizeof b, "%02d:%02d", t / 60, t % 60);
            spr_box_world(SPR_SWF0, a->p[0] - 82, a->p[1] - 32, 164, 64, COL_WHITE);
            text_world_c(a->p[0], a->p[1] - 16, b, COL_EDGE, 1.0f);
            break;
        }
        case AK_BESTSCORE: {             /* SideActionBestScore draw (14009b7c0): right-aligned "BEST:%u" */
            snprintf(b, sizeof b, "BEST:%u", (unsigned)W_.best_score);
            float w = text_width(b, 1.0f) / S;
            text_world_c(a->p[0] - w / 2, a->p[1] - 16, b, COL_EDGE, 1.0f);
            break;
        }
        default:
            break;
        }
    }
    /* solids */
    for (int i = 0; i < W_.na; i++) {
        const Actor *a = &W_.a[i];
        if (!a->alive || (a->hidden && !(a->kind == AK_BLINKBLOCK && a->i0))) continue;
        switch (a->kind) {
        case AK_WEIGHTEDLIFT: case AK_WEIGHTEDLIFTEX: {   /* the plank with its number sign on a post */
            char b[8];
            spr_draw_world(SPR_LIFTSIGN, a->x + 97, a->y + 17, 0, COL_WHITE);
            snprintf(b, sizeof b, "%d", a->i3);
            text_draw_c(world_sx(a->x + 97), world_sy(a->y - 60), b, COL_EDGE, 1.0f);
            break;
        }
        case AK_UPDOWNLIFT:              /* the orange bar */
            spr_box_world(SPR_OBAR, a->x-1, a->y-1, 120, 20, COL_WHITE);
            break;
        case AK_GATE: {                  /* the Link's blocks (UV 320,608 32 x 32 on 33 x 32), each slid home by f3 */
            int horiz = fabsf(a->f2) <= 1.1920929e-7f;
            float bw = horiz ? a->f0 + 1 : a->f0, bh = horiz ? a->f0 : a->f0 + 1;
            for (int k = 0; k < a->i2; k++) {
                float o = fmaxf(0, a->f0 * (a->i2 - 1 - k) - a->f3);
                spr_box_world(SPR_LINK, a->p[0] + a->f1 * o, a->p[1] + a->f2 * o, bw, bh, COL_WHITE);
            }
            break;
        }
        case AK_BRIDGE:                  /* rows of tiles */
            for (float t = 0; t < a->w - 1; t += TILE)
                for (float u = 0; u < a->h - 1; u += TILE)
                    block_world(a->x + t, a->y + u, fminf(TILE, a->w - t), fminf(TILE, a->h - u));
            break;
        case AK_BLINKBLOCK:
            block_world(a->x-1,a->y-1,32,32);
            break;
        case AK_MOVEWALL: case AK_RECT:
            block_world(a->x, a->y, a->w, a->h);
            break;
        case AK_X_PAN:                   /* the balance's pans */
            block_world(a->x, a->y, a->w, a->h);
            break;
        case AK_JUMPSTAND:               /* the orange hourglass */
            spr_draw_world(SPR_HOURGLASS, a->x + a->w / 2, a->y + a->h + 2, 0, COL_WHITE);
            break;
        case AK_ROULETTE: {              /* the frame (320,368 23x29) and its symbol, bumped up for .25 s (1400c5f10) */
            char s[2];
            float bump = 0, t = a->f1 >= 0 ? W_.time - a->f1 : 1;
            if (t < 0.25f) bump = -sinf(t * 4 * 3.14159265f) * 10;
            spr_box_world(SPR_REELBOX, a->x, a->y, a->w, a->h, COL_WHITE);
            reel_symbol(a, s);
            text_world_c(a->x + a->w / 2, a->y + 18 + bump, s, COL_EDGE, 1.3f);
            break;
        }
        case AK_SMALLBOX: case AK_BIGBOX: case AK_TALLBOX: case AK_NORMALBOX: {   /* white, outlined, the players missing */
            fill_world(a->x, a->y, a->w, a->h, COL_EDGE);
            fill_world(a->x + 4, a->y + 4, a->w - 8, a->h - 8, COL_WHITE);
            int need = a->i0 < W_.nplayers ? a->i0 : W_.nplayers;
            char b[32];
            int left = need - a->i2;
            if (left < 0) left = 0;
            snprintf(b, sizeof b, "%d", left);
            text_draw_c(world_sx(a->x + a->w / 2), world_sy(a->y + a->h / 2) - 6, b, COL_EDGE, a->h < 60 ? 0.8f : 1.0f);
            break;
        }
        case AK_SEESAWPARENT: {           /* the thick orange planks, along their angle */
            float x0, y0, x1, y1;
            for (int k = 0; world_plank(k, &x0, &y0, &x1, &y1); k++)
                for (float t = 0; t <= 1.0f; t += 0.01f)
                    fill_world(x0 + (x1 - x0) * t - 4, y0 + (y1 - y0) * t - 8, 9, 16, COL_EDGE);
            break;
        }
        default:
            break;
        }
    }
    /* creatures and balls */
    for (int i = 0; i < W_.na; i++) {
        const Actor *a = &W_.a[i];
        if (!a->alive || a->hidden) continue;
        float cx = a->x + a->w / 2, by = a->y + a->h;
        switch (a->kind) {
        case AK_STEPENEMY:               /* the green caterpillar */
            spr_draw_world(SPR_CATERP0 + (W_.frame / 16) % 2, cx, by+1, a->i0 > 0, COL_WHITE);
            break;
        case AK_DIRGHOST: {
            /* SideActionGhost (dir): bobs sin(2t) * 8 (1400baf20); body on (-25,-100,50,58), eyes open while it goes;
             * the bubble 102 up, its arrow 142 up turned to where it goes; the number of players watching it in
             * 18-unit type at (+4, -61) (+2 from ten, 1400bbd70); fades by 0.1 a tick once the key went in */
            float ox = a->x + 21, oy = a->y + 99 + sinf(2 * W_.frame / 60.0f) * 8;
            uint32_t tint = ((uint32_t)(255 * fmaxf(0, fminf(1, a->f4))) << 24) | 0xFFFFFFu;
            static const int arrow[4] = {SPR_ARROWC_U, SPR_ARROWC_R, SPR_ARROWC_D, SPR_ARROWC};
            spr_box_world(a->i0 ? SPR_GHOST_GO : SPR_GHOST_STOP, ox - 25, oy - 100, 50, 58, tint);
            spr_box_world(SPR_GBUBBLE, ox - 32, oy - 166, 64, 64, tint);
            spr_box_world(arrow[a->i2 & 3], ox - 15, oy - 157, 30, 30, tint);
            char nb[8];
            snprintf(nb, sizeof nb, "%d", a->i3);
            text_world_c(ox + (a->i3 > 9 ? 2 : 4), oy - 61 - 9, nb, (COL_EDGE & 0xFFFFFFu) | (tint & 0xFF000000u), 18 / 32.0f);
            break;
        }
        case AK_X_BALL:
        case AK_X_BRBALL: {
            float scale=1; uint32_t tint=COL_WHITE;
            if(a->i0>0) {
                int phase=a->i0-(a->kind==AK_X_BALL?20:170);   /* 140054c10: the breakout ball's death lasts 180 */
                if(phase<0) break;
                /* 14009fcb0: first ten ticks expand and fade; remove at thirty. */
                scale=powf(1.05f,(float)(11-phase));
                tint=((uint32_t)(255*phase/10)<<24)|0xFFFFFFu;
            }
            float w=a->w*scale,h=a->h*scale;
            /* BoundBall / PhysicsBall: the white ball with the orange rim (272,496); the co-op BreakoutBall
             * (140054790 with 0, from 140057a00): the orange dot (256,512) */
            spr_box_world(a->kind==AK_X_BRBALL ? SPR_ODOT : SPR_PBALL,cx-w/2,a->y+a->h/2-h/2,w,h,tint);
            break;
        }
        case AK_X_LASER: {               /* the orange ball (256,512 12x12); popping: grows 1.05^(11-k) and fades (1400b7360) */
            float sc = 1; uint32_t tint = COL_WHITE;
            if (a->i0 > 0) {
                int ph = a->i0 - 20;
                if (ph < 0) break;
                sc = powf(1.05f, (float)(11 - ph));
                tint = ((uint32_t)(255 * ph / 10) << 24) | 0xFFFFFFu;
            }
            spr_box_world(SPR_ODOT, cx - a->w * sc / 2, a->y + a->h / 2 - a->h * sc / 2, a->w * sc, a->h * sc, tint);
            break;
        }
        default:
            break;
        }
    }
    /* the rope between the cats */
    for (int i = 0; i < W_.na; i++)
        if (W_.a[i].kind == AK_DISTANCECONSTRAINT && W_.nplayers > 1 && W_.players[0] >= 0 && W_.players[1] >= 0) {
            const Actor *p0 = &W_.a[W_.players[0]], *p1 = &W_.a[W_.players[1]];
            if (p0->hidden || p1->hidden) break;
            float ax = p0->x + p0->w / 2, ay = p0->y + p0->h * 0.6f, bx = p1->x + p1->w / 2, by2 = p1->y + p1->h * 0.6f;
            for (float t = 0; t <= 1.0f; t += 0.02f)
                fill_world(ax + (bx - ax) * t - 2, ay + (by2 - ay) * t - 2, 4, 4, 0xFF7FA8FFu);
            break;
        }
    /* players */
    for (int i = 0; i < W_.na; i++) {
        const Actor *a = &W_.a[i];
        if (!a->alive || a->hidden) continue;
        if (a->kind != AK_PLAYER && a->kind != AK_MULTIPLAYER && a->kind != AK_MAJORITYPLAYER) continue;
        if (a->i2 > 0 && (a->i2 / 3) % 2) continue;      /* respawn blink */
        int frame = 0;
        if (a->ground == -1) frame = 3;
        else if (fabsf(a->mdx) > 0.5f) frame = 1 + (W_.frame / 6) % 4;
        if(a->dead_state) frame=19;
        int color = (a->kind == AK_PLAYER || a->kind == AK_MULTIPLAYER) ? a->i0 : (a->kind == AK_MAJORITYPLAYER ? 4 : 0);
        spr_draw_world(cat_sprite(color, frame), a->x + a->w / 2, a->y + a->h + 1, a->i1 < 0, COL_WHITE);
        if (stage_is("stage_breakout00"))          /* breakout: hard hats */
            spr_draw_world(SPR_HARDHAT, a->x + a->w / 2, a->y + 14, a->i1 < 0, COL_WHITE);
    }
    /* keys (in front) */
    for (int i = 0; i < W_.na; i++) {
        const Actor *a = &W_.a[i];
        if (!a->alive || a->hidden || a->kind != AK_KEY) continue;
        spr_draw_world(SPR_KEY, a->x + a->w / 2, a->y + a->h - 4, 0, a->i3 ? 0xFF909090u : COL_WHITE);
    }
    /* players above the top of the screen: a marker in their colour */
    for (int p = 0; p < W_.nplayers; p++) {
        int i = W_.players[p];
        if (i < 0 || W_.a[i].hidden) continue;
        const Actor *a = &W_.a[i];
        if (world_sy(a->y + a->h) < 0) spr_draw(SPR_ARR_R0 + p * 2, world_sx(a->x + a->w / 2), 14, 0, COL_WHITE);
    }
    /* the stage timer */
    for (int i = 0; i < W_.na; i++)
        if (W_.a[i].kind == AK_WATCH) {
            int t = (int)(W_.time * 100);
            char b[32];
            snprintf(b, sizeof b, "TIME %02d:%02d.%02d", t / 6000 % 100, t / 100 % 60, t % 100);
            /* SideActionWatch (setup 1400cd7a0, draw 1400cd800): the text starts at the actor's own position, at
             * the font size in arg0 (32 unless given; some stages use 28), the cell's top at its y (L1/L14 videos). */
            float sc = (W_.a[i].p[2] > 0 ? W_.a[i].p[2] : 32) / 32.0f;
            text_draw(floorf(world_sx(W_.a[i].p[0]) + 0.5f), floorf(world_sy(W_.a[i].p[1]) + 0.5f), b, COL_EDGE, sc);
            break;
        }
    /* RetryTimer ran out (1400cb280, flag 4): "TIME UP", size 32, centred, sliding from the left edge to the middle
     * of the screen over a second */
    if (W_.timeup_t >= 0)
        text_draw_c(floorf(240 * fminf(W_.timeup_t, 1.0f) + 0.5f), 136 - 6, "TIME UP", COL_EDGE, 1.0f);
    draw_overlay();
}
