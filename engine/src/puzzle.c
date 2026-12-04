/* The two-player falling block puzzle (levels 19 and 22). The source two-player map, spawn cells,
 * fall-speed thresholds and floor lock delay are generated alongside the stages. */
#include <string.h>
#include "pp.h"
#define P (W_.pz)
#define DT (1.0f / 60)
/* Native puzzle type 1: L and straight triominoes, rotated about their root cell. */
static const int8_t shapes[2][4][3][2] = {
    {{{0,0},{0,1},{1,0}}, {{0,0},{-1,0},{0,1}}, {{0,0},{0,-1},{-1,0}}, {{0,0},{1,0},{0,-1}}},
    {{{-1,0},{0,0},{1,0}}, {{0,-1},{0,0},{0,1}}, {{1,0},{0,0},{-1,0}}, {{0,1},{0,0},{0,-1}}}
};
static unsigned rnd(void) { P.seed = P.seed * 1103515245u + 12345u; return P.seed >> 16; }
int puzzle_inlet_wall(int x, int y)
{
    const PuzzleDef *d = W_.def->puzzle;
    return d && x >= 0 && x < PZ_W && y >= 0 && y < PZ_H && d->wall[y][x];
}
static int cell_at(int x, int y, int skip)
{
    if (x < 0 || x >= P.cols || y < 0 || y >= PZ_H) return 1;
    if (puzzle_inlet_wall(x, y) || P.cell[y][x]) return 1;
    for (int q = 0; q < PLAYER_COUNT; q++) {
        if (q == skip || P.piece[q] < 0) continue;
        for (int k = 0; k < 3; k++)
            if (P.px[q] + shapes[P.piece[q]][P.rot[q]][k][0] == x && P.py[q] + shapes[P.piece[q]][P.rot[q]][k][1] == y) return 1;
    }
    return 0;
}
static int fits(int p, int piece, int rot, int x, int y)
{
    for (int k = 0; k < 3; k++)
        if (cell_at(x + shapes[piece][rot][k][0], y + shapes[piece][rot][k][1], p)) return 0;
    return 1;
}
static int fits_solid(int piece, int rot, int x, int y)
{
    for (int k = 0; k < 3; k++) {
        int cx = x + shapes[piece][rot][k][0], cy = y + shapes[piece][rot][k][1];
        if (cx < 0 || cx >= P.cols || cy < 0 || cy >= PZ_H) return 0;
        if (puzzle_inlet_wall(cx, cy) || P.cell[cy][cx]) return 0;
    }
    return 1;
}
static int spawn(int p)
{
    const PuzzleDef *d = W_.def->puzzle;
    if (!fits(p, P.next[p], 0, d->spawn_x[p], d->spawn_y[p])) {
        P.piece[p] = -1;
        return 0;
    }
    P.piece[p] = P.next[p]; P.next[p] = (int)(rnd() % 2);
    P.rot[p] = 0; P.px[p] = d->spawn_x[p]; P.py[p] = d->spawn_y[p];
    P.fall_t[p] = P.lock_t[p] = P.move_t[p] = 0;
    return 1;
}
void puzzle_start(int endless, int target)
{
    memset(&P, 0, sizeof P);
    P.active = 1; P.endless = endless; P.target = target; P.cols = PZ_W;
    P.seed = 777u + (unsigned)W_.index;
    for (int p = 0; p < PLAYER_COUNT; p++) P.piece[p] = -1;
    for (int p = 0; p < PLAYER_COUNT; p++) { P.next[p] = rnd() % 2; spawn(p); }
}
static void lock_piece(int p)
{
    for (int k = 0; k < 3; k++) {
        int x = P.px[p]+shapes[P.piece[p]][P.rot[p]][k][0], y = P.py[p]+shapes[P.piece[p]][P.rot[p]][k][1];
        if (y >= 0 && y < PZ_H && x >= 0 && x < P.cols) P.cell[y][x] = (uint8_t)(1+p);
    }
    P.piece[p] = -1;
    int cleared = 0;
    for (int y = PZ_H-1; y >= 4; y--) {
        int full = 1;
        for (int x = 0; x < P.cols; x++) if (!P.cell[y][x]) { full = 0; break; }
        if (!full) continue;
        memmove(&P.cell[1][0], &P.cell[0][0], (size_t)y * sizeof P.cell[0]);
        memset(P.cell[0], 0, sizeof P.cell[0]);
        /* Settled blocks follow a disappearing row too; fixed inlet walls stay in the map. */
        for (int q = 0; q < PLAYER_COUNT; q++) if (P.piece[q] >= 0 && P.py[q] < y) P.py[q]++;
        cleared++; y++;
    }
    P.lines += cleared; P.score = P.lines;
    if (cleared) world_play_sfx(SFX_SHOOT); else world_play_sfx(SFX_BLIP);
    if (!P.endless && P.lines >= P.target) { P.done = 1; world_play_sfx(SFX_FANF02); return; }
    if (P.piece[1 - p] < 0) spawn(1 - p);
    spawn(p);
    if (P.piece[0] < 0 && P.piece[1] < 0) { P.done = P.failed = 1; world_play_sfx(SFX_POWERDOWN); }
}
void puzzle_update(void)
{
    if (!P.active || P.done) return;
    const PuzzleDef *d = W_.def->puzzle;
    float fall = d->fall[0].seconds;
    for (int i = 1; i < d->nfall; i++) if (P.lines >= d->fall[i].lines) fall = d->fall[i].seconds;
    float lock_delay = fall > d->lock_delay ? fall : d->lock_delay;
    for (int p = 0; p < PLAYER_COUNT; p++) {
        if (P.piece[p] < 0) { spawn(p); continue; }
        unsigned in = g_input[p], pr = g_pressed[p];
        if (pr & IN_JUMP) {
            int r = (P.rot[p]+1)%4;
            if (fits(p, P.piece[p], r, P.px[p], P.py[p])) { P.rot[p] = r; world_play_sfx(SFX_SELECT); }
        }
        int dir = (in & IN_LEFT) ? -1 : (in & IN_RIGHT) ? 1 : 0;
        if (pr & (IN_LEFT|IN_RIGHT)) P.move_t[p] = -0.068f;
        if (dir) {
            P.move_t[p] += DT;
            if ((pr & (IN_LEFT|IN_RIGHT)) || P.move_t[p] >= 0.066f) {
                if (P.move_t[p] > 0) P.move_t[p] = 0;
                if (fits(p, P.piece[p], P.rot[p], P.px[p]+dir, P.py[p])) P.px[p] += dir;
            }
        }
        if (!fits_solid(P.piece[p], P.rot[p], P.px[p], P.py[p]+1)) {
            P.lock_t[p] += DT;
            if (P.lock_t[p]+0.00001f >= lock_delay || ((in & IN_DOWN) && P.lock_t[p]+0.00001f >= 0.12f)) {
                lock_piece(p);
                if (P.done) return;
            }
        } else if (!fits(p, P.piece[p], P.rot[p], P.px[p], P.py[p]+1)) {
            P.lock_t[p] = 0;
            P.fall_t[p] = 0;
        } else {
            P.lock_t[p] = 0;
            P.fall_t[p] += (in & IN_DOWN) ? DT*10 : DT;
            if (P.fall_t[p]+0.00001f >= fall) { P.fall_t[p] = 0; P.py[p]++; }
        }
    }
    if (P.piece[0] < 0 && P.piece[1] < 0) { P.done = P.failed = 1; world_play_sfx(SFX_POWERDOWN); }
}
int puzzle_piece_cells(int p, int xy[4][2])
{
    if (p < 0 || p >= PLAYER_COUNT || P.piece[p] < 0) return 0;
    for (int k=0;k<3;k++) { xy[k][0]=P.px[p]+shapes[P.piece[p]][P.rot[p]][k][0]; xy[k][1]=P.py[p]+shapes[P.piece[p]][P.rot[p]][k][1]; }
    return 3;
}
int puzzle_preview_cells(int p, int xy[4][2])
{
    if (p < 0 || p >= PLAYER_COUNT || P.piece[p] < 0) return 0;
    for (int k=0;k<3;k++) { xy[k][0]=shapes[P.next[p]][0][k][0]; xy[k][1]=shapes[P.next[p]][0][k][1]; }
    return 3;
}
