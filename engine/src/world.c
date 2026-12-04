/* Two-player port of the stages, from the original stage tables and the original game's code.
 * Physics and actors are plain C so the same logic runs in PSP and CPU checks.
 * Moving solids carry riders; the source actor coordinates retain their original anchors. */
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "pp.h"
#include "native_values.h"
#include "vcpe_input.h"

World W_;
uint32_t g_input[MAX_PLAYERS], g_pressed[MAX_PLAYERS];

#define A (W_.a)
#define DT (1.0f / 60)
#define GRAV N_GRAVITY        /* per update^2 */
#define JUMP_V N_JUMP       /* held jump adds thrust for the next thirteen ticks */
#define WALK N_WALK
#define MAXFALL N_FALL_LIMIT
#define PUSH 1.0f         /* box speed */
#define PW 32.0f
#define PH 46.0f
/* Contact skin: float rounding leaves resting contacts a few ulps apart or overlapping. Anything closer than
 * this counts as touching, not overlapping, so a hair of overlap can never let the next move pass through. */
#define SKIN 0.01f

void world_play_sfx(int sfx)
{
    if (W_.nsfx < 8)
        W_.sfx_req[W_.nsfx++] = sfx;
}

static int streq(const char *a, const char *b) { return a && b && !strcmp(a, b); }
int stage_is(const char *name) { return streq(W_.def->name, name); }

/* ------------------------------------------------------------------ collision */
static int chip_solid(int c) { return c != MC_NON; }   /* the green pipes too: they are jumped over */

static int map_solid(int tx, int ty)
{
    if (tx < 0 || tx >= W_.W)
        return 1;
    if (ty < 0 || ty >= W_.H)
        return 0;                 /* open above the top and below the bottom (pits) */
    return W_.solidmap[tx * W_.H + ty];
}

static int rect_map(float x, float y, float w, float h)
{
    int x0 = (int)floorf((x + SKIN) / TILE), x1 = (int)floorf((x + w - SKIN) / TILE);
    int y0 = (int)floorf((y + SKIN) / TILE), y1 = (int)floorf((y + h - SKIN) / TILE);
    for (int tx = x0; tx <= x1; tx++)
        for (int ty = y0; ty <= y1; ty++)
            if (map_solid(tx, ty))
                return 1;
    return 0;
}

static int overlaps(const Actor *b, float x, float y, float w, float h)
{
    return x < b->x + b->w - SKIN && x + w > b->x + SKIN &&
           y < b->y + b->h - SKIN && y + h > b->y + SKIN;
}

static int touch(const Actor *a, const Actor *b) { return overlaps(b, a->x, a->y, a->w, a->h); }

/* what blocks actor i at this box: -2 the map, an actor index, -1 nothing. ignore: one more actor to skip */
static int blocker(int i, float x, float y, float w, float h, int ignore)
{
    if (rect_map(x, y, w, h))
        return -2;
    for (int j = 0; j < W_.na; j++) {
        if (j == i || j == ignore)
            continue;
        const Actor *b = &A[j];
        if (!b->alive || !b->solid || b->hidden)
            continue;
        if (b->body && b->ground == i)
            continue;                 /* what rides on it moves with it (carry), it never blocks it */
        if (!overlaps(b, x, y, w, h))
            continue;
        if (b->oneway) {              /* blocks only something coming from above it */
            const Actor *s = &A[i];
            if (s->y + s->h > b->y + 0.5f)
                continue;
        }
        return j;
    }
    return -1;
}

/* Sweep to the actual contact surface, retaining subpixel coordinates. The
 * old one-unit stepping left a fractional gap and made stacks jitter. */
static void clip_axis(const Actor *a, int axis, float x, float y, float w, float h,
                      int id, float *delta, int *hit)
{
    if (axis ? (a->x >= x+w-SKIN || a->x+a->w <= x+SKIN) : (a->y >= y+h-SKIN || a->y+a->h <= y+SKIN)) return;
    float low = axis ? a->y : a->x, size = axis ? a->h : a->w;
    float ob = axis ? y : x, extent = axis ? h : w;
    float gap = *delta > 0 ? ob-(low+size) : ob+extent-low;
    /* a gap within the skin is a contact (it may be a hair negative): stop there instead of passing through */
    if ((*delta > 0 && gap >= -SKIN && gap <= *delta) ||
        (*delta < 0 && gap <= SKIN && gap >= *delta)) { *delta=gap; *hit=id; }
}

#ifdef PP_ALT
/* demo collision: the move goes in 1/16-unit slices and every slice is tested against the whole map and every
 * actor (no broad phase yet). TODO: one swept test over the tiles in range, like the release build. */
#define SLICE (1.0f / 16)
static int move_axis(int i, float delta, int ignore, int axis)
{
    Actor *a=&A[i];
    if (delta == 0) return -1;
    float left=delta;
    while (left != 0) {
        float d = fabsf(left) > SLICE ? copysignf(SLICE, left) : left;
        float swept=d;
        int hit=-1;
        for(int tx=0;tx<W_.W;tx++) for(int ty=0;ty<W_.H;ty++)
            if(map_solid(tx,ty)) clip_axis(a,axis,tx*TILE,ty*TILE,TILE,TILE,-2,&swept,&hit);
        if(axis ? (a->y+d<0 || a->y+a->h+d>W_.H*TILE) : (a->x+d<0 || a->x+a->w+d>W_.W*TILE)) {
            int x0=(int)floorf((a->x + (axis ? 0 : fminf(0,d)))/TILE), x1=(int)floorf((a->x+a->w + (axis ? 0 : fmaxf(0,d)))/TILE);
            int y0=(int)floorf((a->y + (axis ? fminf(0,d) : 0))/TILE), y1=(int)floorf((a->y+a->h + (axis ? fmaxf(0,d) : 0))/TILE);
            for(int tx=x0;tx<=x1;tx++) for(int ty=y0;ty<=y1;ty++)      /* the walls outside the map */
                if((tx<0 || tx>=W_.W || ty<0 || ty>=W_.H) && map_solid(tx,ty)) clip_axis(a,axis,tx*TILE,ty*TILE,TILE,TILE,-2,&swept,&hit);
        }
        for(int j=0;j<W_.na;j++) {
            const Actor *b=&A[j];
            if(j==i || j==ignore || !b->alive || !b->solid || b->hidden || (b->body && b->ground==i)) continue;
            if(b->oneway && (!axis || d<=0 || a->y+a->h>b->y)) continue;
            clip_axis(a,axis,b->x,b->y,b->w,b->h,j,&swept,&hit);
        }
        if(axis) a->y+=swept; else a->x+=swept;
        if(hit!=-1) return hit;
        left-=d;
    }
    return -1;
}
#else
static int move_axis(int i, float delta, int ignore, int axis)
{
    Actor *a=&A[i];
    if (delta == 0) return -1;
    float swept=delta;
    int hit=-1;
    int x0=(int)floorf((a->x + (axis ? 0 : fminf(0,delta)))/TILE);
    int x1=(int)floorf((a->x+a->w + (axis ? 0 : fmaxf(0,delta)))/TILE);
    int y0=(int)floorf((a->y + (axis ? fminf(0,delta) : 0))/TILE);
    int y1=(int)floorf((a->y+a->h + (axis ? fmaxf(0,delta) : 0))/TILE);
    for(int tx=x0;tx<=x1;tx++) for(int ty=y0;ty<=y1;ty++)
        if(map_solid(tx,ty)) clip_axis(a,axis,tx*TILE,ty*TILE,TILE,TILE,-2,&swept,&hit);
    for(int j=0;j<W_.na;j++) {
        const Actor *b=&A[j];
        if(j==i || j==ignore || !b->alive || !b->solid || b->hidden || (b->body && b->ground==i)) continue;
        if(b->oneway && (!axis || delta<=0 || a->y+a->h>b->y)) continue;
        clip_axis(a,axis,b->x,b->y,b->w,b->h,j,&swept,&hit);
    }
    if(axis) a->y+=swept; else a->x+=swept;
    return hit;
}
#endif
static int move_x(int i,float dx,int ignore) { return move_axis(i,dx,ignore,0); }
static int move_y(int i,float dy,int ignore) { return move_axis(i,dy,ignore,1); }

/* what stands on actor i is carried by its motion (and what stands on that, ...) */
static void carry(int i, float dx, float dy, int depth)
{
    if (depth > 12 || (dx == 0 && dy == 0))
        return;
    for (int j = 0; j < W_.na; j++) {
        Actor *r = &A[j];
        if (j == i || !r->alive || !r->body || r->hidden || r->ground != i)
            continue;
        float x0 = r->x, y0 = r->y;
        if (dy < 0) { move_y(j, dy, i); move_x(j, dx, i); }
        else { move_x(j, dx, i); move_y(j, dy, i); }
        carry(j, r->x - x0, r->y - y0, depth + 1);
    }
}

/* can a moving solid going to (nx, ny) shove every body in its way (not its riders) without crushing it? */
static int path_clear(int i, float nx, float ny)
{
    Actor *a = &A[i];
    float dx = nx - a->x, dy = ny - a->y;
    for (int j = 0; j < W_.na; j++) {
        const Actor *b = &A[j];
        if (j == i || !b->alive || !b->body || b->hidden || b->dead_state || b->ground == i) continue;
        if (!overlaps(b, nx, ny, a->w, a->h)) continue;
        float px = 0, py = 0;
        if (dy > 0) py = ny + a->h - b->y;
        else if (dy < 0) py = ny - (b->y + b->h);
        else if (dx > 0) px = nx + a->w - b->x;
        else px = nx - (b->x + b->w);
        if (blocker(j, b->x + px, b->y + py, b->w, b->h, i) != -1) return 0;
    }
    return 1;
}

/* a moving solid (lift, bridge, wall): carries its riders, shoves bodies in its way */
static void solid_move_to(int i, float nx, float ny)
{
    Actor *a = &A[i];
    float dx = nx - a->x, dy = ny - a->y;
    if (dx == 0 && dy == 0)
        return;
    a->x = nx;
    a->y = ny;
    a->mdx += dx;
    a->mdy += dy;
    carry(i, dx, dy, 0);
    for (int j = 0; j < W_.na; j++) {
        Actor *b = &A[j];
        if (!b->alive || !b->body || b->hidden || b->ground == i || !overlaps(a, b->x, b->y, b->w, b->h))
            continue;
        if (dy < 0 && b->y + b->h > a->y && b->y < a->y)   { float d = a->y - (b->y + b->h); move_y(j, d, i); b->ground = i; }
        else if (dy > 0)                                   { float d = a->y + a->h - b->y; move_y(j, d, i); }
        else if (dx > 0)                                   { float d = a->x + a->w - b->x; move_x(j, d, i); }
        else if (dx < 0)                                   { float d = a->x - (b->x + b->w); move_x(j, d, i); }
    }
}

/* a lift rising by dy keeps this much room above everyone on it (they can still hop off; nobody is pinned) */
static int headroom_ok(int i, float dy, float room, int depth)
{
    if (depth > 12)
        return 1;
    for (int j = 0; j < W_.na; j++) {
        const Actor *r = &A[j];
        if (j == i || !r->alive || !r->body || r->hidden || r->ground != i)
            continue;
        if (blocker(j, r->x, r->y + dy - room, r->w, r->h + room, i) != -1)
            return 0;
        if (!headroom_ok(j, dy, room, depth + 1))
            return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ queries */
static int is_player(int j)
{
    int k = A[j].kind;
    return k == AK_PLAYER || k == AK_MULTIPLAYER || k == AK_MAJORITYPLAYER;
}
static int shared_cat(const Actor *a) { return a->kind == AK_MULTIPLAYER || a->kind == AK_MAJORITYPLAYER; }

static int player_riders(int i)
{
    int n = 0;
    for (int j = 0; j < W_.na; j++)
        if (A[j].alive && A[j].body && !A[j].hidden && A[j].ground == i)
            n += (is_player(j) ? (shared_cat(&A[j]) ? W_.nplayers : 1) : 0) + player_riders(j);
    return n;
}

static int pressed_on(const Actor *s)   /* a body standing on (touching the top of) a plate */
{
    for (int j = 0; j < W_.na; j++) {
        const Actor *b = &A[j];
        if (!b->alive || !b->body || b->hidden)
            continue;
        if (b->x + b->w > s->x + 2 && b->x < s->x + s->w - 2 && fabsf(b->y + b->h - (s->y + s->h)) < 6)
            return 1;
    }
    return 0;
}

static int find_kind(int kind)
{
    for (int i = 0; i < W_.na; i++)
        if (A[i].kind == kind && A[i].alive)
            return i;
    return -1;
}

static int sw_tick;                  /* the stopwatches' shared "select" tick (the global at 140b4cc60) */

static void reveal_hidden_keys(void)
{
    for (int i = 0; i < W_.na; i++)
        if (A[i].kind == AK_KEY && A[i].alive && (A[i].hidden || A[i].i3)) {
            A[i].hidden = 0;         /* SideActionKey message 9 (1400cf520): it just shows, with no sound */
            A[i].i3 = 0;
        }
}

/* ------------------------------------------------------------------ players */
static void respawn_player(int i)
{
    Actor *a = &A[i];
    int warped = 0;
    for (int j = 0; j < W_.na; j++)
        if (A[j].kind == AK_WARP && A[j].alive && overlaps(&A[j], a->x, a->y - 64, a->w, a->h + 128)) {
            /* Warp contact 1400ccfc0: message 7 to target (arg2, arg3) plus spacing (arg4, arg5) times a counter
             * (0x3f0, from 0) that then becomes counter % players + 1, so two cats land at +0, +1, +2, +1, ... */
            a->x = A[j].p[4] + A[j].i0 * A[j].p[6] - a->w / 2;
            a->y = A[j].p[5] + A[j].i0 * A[j].p[7] - a->h;
            A[j].i0 = A[j].i0 % (W_.nplayers > 0 ? W_.nplayers : 1) + 1;
            warped = 1;
            break;
        }
    if (!warped) {
        a->x = a->f1 - a->w / 2;     /* the start point (or the last checkpoint) */
        a->y = a->f2 - a->h;
    }
    for (int n = 0; n < 4 && blocker(i, a->x, a->y, a->w, a->h, -1) >= 0; n++)
        a->y -= a->h + 2;            /* someone is already there: drop in above them */
    a->vx = a->vy = 0;
    a->ground = -1;
    a->i2 = 30;                      /* blink */
}

/* 1400d8c00: one second in the dead pose, then -9 velocity and .65
 * gravity with collision disabled; the stage retries after the fall. */
static void kill_player(int i)
{
    Actor *a=&A[i];
    if(a->dead_state || a->i2>0) return;
    a->dead_state=1; a->dead_time=0;
    a->vx=a->vy=0; a->solid=0; a->ground=-1;
    a->jump_ticks=0; a->coyote=0;
    world_play_sfx(SFX_HIT);
}

/* 1400e77e0 / 1400d2080: threshold ceil(n * 0.7) / n to start, 0.5 * threshold while held */
static unsigned majority_in(const Actor *a)
{
    int n = W_.nplayers > 0 ? W_.nplayers : 1;
    float thresh = ceilf(n * 0.7f) / n;
    unsigned prev = (unsigned)a->i3, res = 0;
    for (uint32_t bit = 1; bit <= IN_DOWN; bit <<= 1) {
        int votes = 0;
        for (int p = 0; p < n; p++) votes += (g_input[p] & bit) != 0;
        float share = (float)votes / n;
        if (share >= ((prev & bit) ? thresh * 0.5f : thresh)) res |= bit;
    }
    return res;
}

static unsigned player_in(const Actor *a)
{
    if (W_.pz.active || a->dead_state || a->ctl == 0)   /* 1400d2370: no input while 0x430 is 0 */
        return 0;                    /* the players are busy with the puzzle */
    if (a->kind == AK_MULTIPLAYER)
        return vcpe_input_union(g_input, W_.nplayers);
    if (a->kind == AK_MAJORITYPLAYER)
        return majority_in(a);
    return g_input[a->i0];
}

static unsigned player_pressed(const Actor *a)
{
    if (W_.pz.active || a->dead_state || a->ctl == 0)
        return 0;
    if (a->kind == AK_MULTIPLAYER) {
        unsigned m = 0;
        for (int p = 0; p < W_.nplayers; p++)
            m |= g_pressed[p];
        return m;
    }
    if (a->kind == AK_MAJORITYPLAYER) {
        unsigned now = player_in(a), was = (unsigned)a->i3;
        return now & ~was;
    }
    return g_pressed[a->i0];
}

/* ------------------------------------------------------------------ pushing */
static int push_chain(int target, int dir, int depth)
{
    if (depth > 10)
        return 0;
    const Actor *t = &A[target];
    int n = 0;
    for (int j = 0; j < W_.na; j++) {
        const Actor *p = &A[j];
        if (!p->alive || p->hidden || !is_player(j) || j == target)
            continue;
        int pushing = (player_in(p) & (dir > 0 ? IN_RIGHT : IN_LEFT)) != 0;
        if (!pushing)
            continue;
        if (p->y >= t->y + t->h - 4 || p->y + p->h <= t->y + 4)
            continue;
        float gap = dir > 0 ? t->x - (p->x + p->w) : p->x - (t->x + t->w);
        if (gap > 1.5f || gap < -1.0f)
            continue;
        int behind = push_chain(j, dir, depth + 1);
        n += (shared_cat(p) ? W_.nplayers : 1) + behind;
    }
    return n;
}

static int box_need(const Actor *b)
{
    int need = b->i0;
    if (need > W_.nplayers) need = W_.nplayers;
    return need < 1 ? 1 : need;
}

/* Boxes transmit a push through other boxes and carry their riders. The
 * strength still has to satisfy every box in the chain. */
static int shove_body(int i, float dx, int ignore, int strength, int depth)
{
    if (depth > 12) return 0;
    Actor *a = &A[i];
    /* everything in the way moves first (a box can touch a cat and another box at once) */
    for (int tries = 0;; tries++) {
        int hit = blocker(i, a->x + dx, a->y, a->w, a->h, ignore);
        if (hit == -1) break;
        if (hit == -2 || tries >= 8) return 0;
        if (!A[hit].body || (!is_player(hit) && box_need(&A[hit]) > strength)) return 0;
        if (!shove_body(hit, dx, i, strength, depth + 1)) return 0;
    }
    a->x += dx;
    carry(i, dx, 0, 0);
    return 1;
}

/* ------------------------------------------------------------------ load */
static int new_actor(int kind)
{
    if (W_.na >= MAX_ACTORS)
        return -1;
    Actor *a = &A[W_.na];
    memset(a, 0, sizeof *a);
    a->kind = (uint8_t)kind;
    a->alive = 1;
    a->ground = -1;
    a->arg = "";
    a->sarg = "";
    return W_.na++;
}

static void native_rect(Actor *a, float x, float y, NativeRect r)
{
    a->x=x+r.x; a->y=y+r.y; a->w=r.w; a->h=r.h;
}

static void make_key(Actor *a, float cx, float cy)
{
    a->kind = AK_KEY;
    native_rect(a,cx,cy,N_KEY);
    a->f1 = a->x; a->f2 = a->y;      /* home */
    a->i0 = -1;                      /* holder */
}

static int rects_at_x(float x)
{
    int n = 0;
    for (int i = 0; i < W_.na; i++)
        if (A[i].kind == AK_RECT && A[i].p[0] == x) n++;
    return n;
}

/* the Link's blocks: the farthest is (n - 1) sizes out less what they slid; the box covers origin .. farthest */
static void gate_shape(Actor *a)
{
    float far = fmaxf(0, a->f0 * (a->i2 - 1) - a->f3);
    int horiz = fabsf(a->f2) <= 1.1920929e-7f;
    float bw = horiz ? a->f0 + 1 : a->f0, bh = horiz ? a->f0 : a->f0 + 1;
    a->x = a->p[0] + fminf(0, a->f1 * far); a->w = fabsf(a->f1 * far) + bw;
    a->y = a->p[1] + fminf(0, a->f2 * far); a->h = fabsf(a->f2 * far) + bh;
}

static void add_actor(const ActorRow *r)
{
    float x = r->v[0], y = r->v[1];
    int n = W_.nplayers;
    switch (r->kind) {      /* rows this port leaves out */
    case AK_SEESAW:          /* geared to the SeesawParent (1400c7940, ratio -1): only its plank is kept */
        if (W_.nplank < 4) { W_.plank[W_.nplank][0] = x; W_.plank[W_.nplank][1] = y; W_.plank[W_.nplank][2] = r->v[2]; W_.nplank++; }
        return;
    case AK_GHOSTPLAYER: case AK_BREAKOUTSYNCAREA: case AK_PUZZLEPREDICTPROXY:
    case AK_HEIGHTJUDGE: case AK_COINOBSERVER:
        return;
    case AK_RECT:
        if (stage_is("stage_bound00") && rects_at_x(x) > 0)
            return;                  /* the bigger variants are for more players */
        break;
    case AK_WATCH:
        if (find_kind(AK_WATCH) >= 0)
            return;
        break;
    case AK_KEY:
        if (streq(r->arg, "Only2") && n < 2)
            return;
        break;
    default:
        break;
    }
    int idx = new_actor(r->kind);
    if (idx < 0)
        return;
    Actor *a = &A[idx];
    a->arg = r->arg;
    a->sarg = r->sarg;
    memcpy(a->p, r->v, sizeof a->p);
    switch (r->kind) {
    case AK_PLAYER:
    case AK_BREAKOUTPLAYER:
    case AK_MULTIPLAYER:
    case AK_MAJORITYPLAYER: {
        int shared = r->kind == AK_MULTIPLAYER || r->kind == AK_MAJORITYPLAYER;
        int pid = shared ? 0 : atoi(r->arg) - 1;
        if (pid < 0 || pid >= n || (shared && find_kind(r->kind) != idx)) { W_.na--; return; }
        a->kind = shared ? r->kind : AK_PLAYER;
        a->i0 = pid;
        a->body = a->solid = 1;
        native_rect(a,x,y,N_PLAYER);
        a->f1 = x; a->f2 = y;
        a->i1 = r->v[2] > 0 ? -1 : 1;     /* facing */
        a->ctl = a->ctl_max = 1;          /* 1400d0c80: 0x42c = 1 */
        if (shared)
            for (int p = 0; p < n; p++) W_.players[p] = idx;
        else
            W_.players[pid] = idx;
        break;
    }
    case AK_KEY:
        make_key(a, x + (n-2)*(int)r->v[3], y + n*0.8f*(int)r->v[2]); /* 1400cefc0 */
        if (r->v[4] > 0)
            a->hidden = 1;           /* shows up when the stage's task is done */
        break;
    case AK_BREAKOUTKEY:             /* SideActionKey type 1 (1400ced40 / update 1400cf250): not shown until no brick */
        make_key(a, x, y);
        a->i3 = 1;
        a->hidden = 1;
        break;
    case AK_LASERBALLPITCHER:        /* SideActionBallPitcher type 1 (1400a0ab0 / 1400a0c70): speed v[3] (default 5) */
        a->f0 = a->f1 = r->v[3] != 0 ? r->v[3] : 5.0f;
        a->i0 = -1;                  /* the live ball */
        a->i1 = 1;                   /* the first update is skipped (0x3ec) */
        break;
    case AK_LASERKEYBOX: {           /* SideActionLaserKeyBox (1400bdca0): the jar, collider (-22,-62,44,60), type 5 */
        native_rect(a, x, y, N_JAR);
        a->solid = 1;
        a->i0 = 0;                   /* balls caught (0x3fc) */
        a->i2 = 0;                   /* break fade (0x3f8) */
        a->i3 = -1;                  /* its key (made at init, put in the stage when the jar breaks) */
        int m = n - 1 ? n - 1 : 1;   /* 1400be7d0: the speed factor for the player count (arg players-1, at least 1) */
        a->f0 = r->v[2 + m];
        break;
    }
    case AK_GOAL:
        native_rect(a,x,y,N_GOAL);
        break;
    case AK_KEYGOAL:                 /* SideActionKeyProxyGoal (1400b0330): the key's catch rect (-24,-64,48,64) */
        a->w = 48; a->h = 64;
        a->x = x - 24; a->y = y - 64;
        break;
    case AK_WARP:
        a->x = x; a->y = y; a->w = r->v[2]; a->h = r->v[3];
        break;
    case AK_BRIDGE:
        /* SideActionLink: v[2] tiles growing along (v[3], v[4]) from the tile at (x, y). int(v[5] * (10 - k) * .1)
         * of them start pushed in (k from the game state; 4 of 11 in the original's jump00, i.e. k = 5) */
        a->solid = 1;
        a->h = TILE;
        a->f0 = r->v[2];
        a->f2 = r->v[2] - (r->v[5] > 0 ? (int)(r->v[5] * 0.5f + 0.0001f) : 0);
        if (a->f2 < 0) a->f2 = 0;
        a->f1 = a->f2;
        a->i0 = r->v[3] < 0 ? -1 : 1;
        a->w = a->f1 * TILE;
        a->x = a->i0 < 0 ? x + TILE - a->w : x; a->y = y;
        a->hidden = a->w <= 0;
        break;
    case AK_SWITCH:
    case AK_PHYSICSSWITCH:
        a->w = 48; a->h = 10;
        a->x = x - 24; a->y = y - 10;
        if (!strncmp(r->arg, "StopWatch", 9) && atoi(r->arg + 9) > n)
            a->hidden = 1;
        break;
    case AK_DEADSWITCH:
        a->w = 48; a->h = 10;
        a->x = x - 24; a->y = y - 10;
        break;
    case AK_SMALLBOX: case AK_BIGBOX: case AK_TALLBOX: case AK_NORMALBOX: {
        /* the stage's number: the share of the players (%) it takes to push it */
        float w = 46, h = 46;
        int need = (int)ceilf(r->v[2] * n / 100.0f - 0.001f);
        if (need < 1) need = 1;
        if (r->kind == AK_BIGBOX) { w = 94; h = 126; }
        if (r->kind == AK_TALLBOX) { w = 78; h = 669; }   /* a pillar up to the ceiling */
        if (r->kind == AK_NORMALBOX) { w = h = 94; }
        a->body = a->solid = 1;
        a->w = w; a->h = h;
        a->x = x - w / 2 - (r->kind == AK_SMALLBOX ? 1 : 0); a->y = y - h - 1;
        a->i0 = need;
        a->i1 = 1;                   /* pushable */
        break;
    }
    case AK_WEIGHTEDLIFT:
    case AK_WEIGHTEDLIFTEX:
        a->solid = 1;
        native_rect(a,x,y,N_LIFT);
        a->f0 = a->y;
        break;
    case AK_UPDOWNLIFT:              /* the orange bar (factory 1400dddd2: spawn Y offset by arg3 * players) */
        a->solid = 1;
        native_rect(a,x,y + r->v[5] * n,N_UPDOWN);
        a->f0 = a->y;
        break;
    case AK_MOVEWALL:
        a->solid = 1;
        a->w = 16; a->h = (r->v[4] > 0 ? r->v[4] : 260) - 2;
        a->x = x - 8; a->y = y - a->h - 1;
        a->f0 = a->x; a->i0 = 0;
        break;
    case AK_RECT:                    /* (x, y): its bottom-left corner (jump04's step peeks out of the pit) */
        a->solid = 1;
        a->x = x; a->y = y - r->v[3]; a->w = r->v[2]; a->h = r->v[3];
        break;
    case AK_JUMPSTAND:
        a->solid = a->oneway = 1;    /* walked through, bounces whatever lands on it */
        native_rect(a,x,y,N_SPRING);
        break;
    case AK_COIN:
        native_rect(a,x,y,N_COIN);
        break;
    case AK_GATE: {                  /* "Gate" is SideActionLink type 1 (factory 1400df048, ctor 1400b82a0): v[2] blocks of
                                      * v[5] (0: 32) in the direction (v[3], v[4]) from (x, y), each 33 x 32 along it;
                                      * block k sits (v[2] - 1 - k) sizes out (init 1400b8640) */
        float dx = r->v[3], dy = r->v[4], l = hypotf(dx, dy);
        if (l > 0) { dx /= l; dy /= l; } else dx = 1;
        a->solid = 1;
        a->i2 = r->v[2] > 0 ? (int)r->v[2] : 1;
        a->f0 = r->v[5] > 0 ? r->v[5] : 32;
        a->f1 = dx; a->f2 = dy;
        a->f3 = 0;                   /* how far the blocks have slid home */
        a->i0 = 0;                   /* 0 shut, 1 opening (message 9), 3 open */
        gate_shape(a);
        break;
    }
    case AK_BLINKBLOCK:
        a->solid = 1;
        native_rect(a,x,y,N_BLINK);
        break;
    case AK_CHECKPOINT:
        a->w = 32; a->h = 64;
        a->x = x - 16; a->y = y - 64;
        break;
    case AK_STEPENEMY:
    case AK_UPDOWNENEMY:
        native_rect(a,x,y,r->kind == AK_STEPENEMY ? N_CATERPILLAR : N_SPIKY);
        a->i0 = r->kind == AK_STEPENEMY ? (r->v[2] < 0 ? -1 : 1) : 0;
        a->f0 = a->y;
        /* The caterpillar is a solid body (1400d6520): a cat can stand on it. The spiky one is a sensor. */
        if (r->kind == AK_STEPENEMY) a->solid = 1;
        break;
    case AK_DIRGHOST:
        /* SideActionGhost made with dir 1 (factory 1400e0784, ctor 1400ba8f0, setup 1400bad80). Its body and its
         * touch rect are both (-21,-99,42,56) from the origin (14021a3b0). arg0 is the share of the players that
         * must look at it to stop it (0x3fc, 0 when not given), arg1 > 0 turns it left, arg2 its speed (0x404,
         * 1.3 unless given). It starts stopped, facing up (0x990 = 0). */
        a->w = 42; a->h = 56;
        a->x = x - 21; a->y = y - 99;
        a->f0 = r->v[2];
        a->f1 = r->v[4] > 0 ? r->v[4] : 1.3f;
        a->i1 = r->v[3] > 0 ? -1 : 1;
        a->i0 = 0; a->i2 = 0; a->i3 = 0;
        a->f2 = 0; a->f3 = 0; a->f4 = 1;
        a->ctl = 0;                  /* 0x408 bits: 4 fading (the key went in), 8 frozen (left the screen) */
        break;
    case AK_DAMAGERECT:
        a->x = x; a->y = y; a->w = r->v[2]; a->h = r->v[3];
        break;
    case AK_WIND:                    /* source collision strip: (-1280,-60,1280,16) */
        a->w = 1280; a->h = 16;
        a->x = x - 1280; a->y = y + r->v[2] * n - 60;
        a->f1 = x;
        break;
    case AK_STOPWATCH:               /* SideActionStopWatch (1400c7d90, setup 1400c8740): frame (-82,-32,164,64) */
        a->w = 164; a->h = 64;
        a->x = x - 82; a->y = y - 32;
        if (atoi(r->arg) > n) a->hidden = 1;
        a->f0 = a->f1 = r->v[2] >= 1 ? (int)r->v[2] : 0;   /* time 0x3fc = start 0x400 = (int)arg0 */
        a->i0 = 0;                   /* 0x3f8: 1 stopped, 2 run out */
        sw_tick = 0;                 /* the global at 140b4cc60 */
        break;
    case AK_COOPSTOPWATCH:           /* SideActionCoopStopWatch (1400a5480): same frame */
        a->w = 164; a->h = 64;
        a->x = x - 82; a->y = y - 32;
        a->f1 = r->v[2 + (n > 1 ? n - 1 : 0)] * n;   /* upper 0x3f4 = arg[players-1] x players (0.80 for two) */
        a->f2 = r->v[2];             /* lower 0x3f8 = arg0 */
        a->f0 = 0;                   /* the total shown (0x3e8) */
        a->f3 = 0;                   /* failure wait (0x3fc) */
        a->i0 = 0;                   /* frame: 0 orange, 1 blue (done), 2 pink (failed) */
        a->i3 = 1;                   /* 0x400 bit 0, set at init: "a watch runs" */
        a->i1 = 0;                   /* 0x400 bit 2: a watch is at zero */
        a->i2 = 0;                   /* the text colour last chosen (0: the watches' orange) */
        break;
    case AK_ROULETTE:                /* SideActionRoulette (1400c5c30): only when arg0 <= the player count (factory) */
        if (r->v[2] > n) { W_.na--; return; }
        a->solid = 1;
        a->w = 46; a->h = 58;        /* sprite (-23,-29,46,58); collider type 7 */
        a->x = x - 23; a->y = y - 29;
        a->i0 = 1;                   /* spinning (0x3f8 bit 0 clear) */
        a->i1 = 0;                   /* the shown symbol (0x3fc) starts at the first */
        a->i2 = (int)r->v[3];        /* the winning symbol (0x408 = arg1, the 7) */
        a->i3 = 0;                   /* symbols */
        for (const char *q = r->sarg; q && *q; q = strchr(q, '|') ? strchr(q, '|') + 1 : 0) a->i3++;
        a->f0 = 0;                   /* spin time (0x400) */
        a->f1 = -1;                  /* bump start (0x404) */
        break;
    case AK_RETRYTIMER:              /* SideActionTimer type 2 (setup 1400cb800): v[2] + players * v[3] seconds */
        W_.retry_left = r->v[2] + r->v[3] * n;
        break;
    case AK_SWITCHTIMER:
        W_.battle_left = r->v[2];
        break;
    case AK_BALLBOX: {               /* the key's jar: a ball into it lets the key out */
        if (r->v[4] > 0) { W_.na--; return; }
        native_rect(a,x,y,N_JAR);
        a->solid = a->oneway = 1;
        W_.balls_need += 1;
        int k = new_actor(AK_KEY);
        if (k >= 0) { make_key(&A[k], x, y - 30); A[k].hidden = 1; }
        break;
    }
    case AK_BOUNDBALLPITCHER:
        if (r->v[2 + n - 1] <= 0) { W_.na--; return; }
        a->f0 = r->v[2 + n - 1] * 0.1f; /* per-player launch speed, 1400a0c70 */
        a->i0 = -1; /* live projectile handle */
        a->i1 = 1;  /* native skips first update */
        break;
    case AK_SEESAWPARENT:            /* a kinematic plank on a pin at (x, y), shape v[2] (1400c7660) */
        a->f1 = (r->v[4] - r->v[3]) * 0.5f;   /* half length */
        if (W_.nplank < 4) { W_.plank[W_.nplank][0] = x; W_.plank[W_.nplank][1] = y; W_.plank[W_.nplank][2] = r->v[2]; W_.nplank++; }
        break;
    case AK_BALANCE:                 /* two pans (x -+ half its width): the heavier one goes down, the planks tilt */
        for (int side = -1; side <= 1; side += 2) {
            int k = new_actor(AK_X_PAN);
            if (k < 0) break;
            Actor *pn = &A[k];
            pn->alive = 1; pn->solid = 1;           /* BalanceUnit (140099920): collider (-97,-7,194,14), type 2 */
            pn->arg = pn->sarg = "";
            pn->w = 194; pn->h = 14;
            pn->x = x + side * r->v[2] * 0.5f - 97; pn->y = y - 7;
            pn->f0 = pn->y;                         /* f1 offset (0x3fc), f2 target (0x3f8), f3 speed (0x400) */
            pn->f3 = 1; pn->f4 = r->v[2];           /* f4: the balance's width */
            pn->i0 = side;
        }
        break;
    default:
        break;
    }
}

const char *stage_title(int stage)
{
    return stage >= 0 && stage < NUM_STAGES ? g_stages[stage].title : "";
}

static int spawn_ball(int kind, float x, float y, float vx, float vy, float r);

static int cp_stage = -1, cp_active = 0;
static float cp_x = 0, cp_y = 0;

void world_reset_checkpoints(void)
{
    cp_stage = -1;
    cp_active = 0;
}

void world_load(int stage)
{
    const int nplayers = PLAYER_COUNT;
    if (stage < 0 || stage >= NUM_STAGES) stage = 0;
    if (cp_stage != stage) cp_active = 0;
    static uint8_t solid[64 * 64];
    const StageDef *d = &g_stages[stage];
    memset(&W_, 0, sizeof W_);
    W_.def = d;
    W_.index = stage;
    W_.nplayers = nplayers;
    W_.W = d->w;
    W_.H = d->h;
    W_.solidmap = solid;
    W_.retry_left = -1;
    W_.timeup_t = -1;
    W_.coins_done = 0;
    W_.winner = -1;
    const uint8_t *m = d->map;
    for (int i = 0; i < d->w * d->h && i < 64 * 64; i++) {
        W_.chip[i] = m[i];
        solid[i] = (uint8_t)chip_solid(m[i]);
    }
    W_.map_dirty = 1;
    for (int p = 0; p < MAX_PLAYERS; p++)
        W_.players[p] = -1;
    srand(1234 + stage);
    for (int r = 0; r < d->nrows; r++)
        add_actor(&d->rows[r]);
    for (int r = 0; r < d->nrows; r++)          /* 1400dc940: every BreakoutPlayer row brings a ball */
        if (d->rows[r].kind == AK_BREAKOUTPLAYER) {
            int k = spawn_ball(AK_X_BRBALL, d->rows[r].v[0], d->rows[r].v[1] - 120, 0, 0, 12);
            if (k >= 0) A[k].f0 = 1;
        }
    int closed = 0;
    for (int i = 0; i < W_.na; i++)
        if (A[i].kind == AK_KEY || A[i].kind == AK_BALLBOX || A[i].kind == AK_LASERKEYBOX)
            closed = 1;
    W_.door_open = !closed;
    if (cp_active && cp_stage == stage) {
        for (int i = 0; i < W_.na; i++) {
            if (is_player(i)) {
                A[i].f1 = cp_x; A[i].f2 = cp_y;
                A[i].x = cp_x - A[i].w / 2;
                A[i].y = cp_y - A[i].h;
            } else if (A[i].kind == AK_CHECKPOINT &&
                       fabsf((A[i].x + A[i].w / 2) - cp_x) < 2 &&
                       fabsf((A[i].y + A[i].h) - cp_y) < 2) {
                A[i].i0 = 1;
            }
        }
    }
    if (d->type == 2 || stage_is("stage_switch_puzzle00") || stage_is("stage_el_switch_puzzle00"))
        puzzle_start(stage_is("stage_el_switch_puzzle00"), 10);
}

/* ------------------------------------------------------------------ moving solids */
/* Balance (140099fa0): the pans part by (right - left) riders over half the players, at most tan(7 deg) * width / 2;
 * the planks take the angle of the lower pan over half the width (SeesawParent sets it as its angle, the geared
 * Seesaws follow it, pin limits +-10 deg). */
static void balance_update(int li)
{
    Actor *L = &A[li], *R = 0;
    for (int j = 0; j < W_.na; j++)
        if (j != li && A[j].alive && A[j].kind == AK_X_PAN) { R = &A[j]; break; }
    if (!R) return;
    float half = W_.nplayers * 0.5f;
    float diff = (player_riders((int)(R - A)) - player_riders(li)) / (half > 0 ? half : 1);
    if (diff < -1) diff = -1;
    if (diff > 1) diff = 1;
    float off = fabsf(diff) > 1.1920929e-7f ? -diff * tanf(0.12217305f) * L->f4 * 0.5f : 0;
    L->f2 = off; R->f2 = -off;
    float sp = fmaxf(fabsf(diff), 0.2f);
    if (diff != 0) {
        Actor *o;
        if (diff < 0) { if (L->f2 - L->f1 < 0) sp = 0.2f; o = R; }
        else          { if (R->f2 - R->f1 < 0) sp = 0.2f; o = L; }
        if (o->f2 - o->f1 > 0) sp = 0.2f;
    }
    L->f3 = R->f3 = sp;
    int s = find_kind(AK_SEESAWPARENT);
    if (s >= 0) {
        float m = fmaxf(fabsf(L->f1), fabsf(R->f1));
        float ang = atan2f(R->f1 < 0 ? -m : m, L->f4 * 0.5f);
        if (ang > 0.17453292f) ang = 0.17453292f;
        if (ang < -0.17453292f) ang = -0.17453292f;
        W_.plank_w = ang - A[s].f0;
        A[s].f0 = ang;
    }
}

static void update_kinematic(int i)
{
    Actor *a = &A[i];
    switch (a->kind) {
    case AK_BRIDGE: {
        /* 1400b8b10: its switch pressed (message 9) slides the pushed-in tiles out to full length; released
         * (message 10) they slide back in */
        int held = 0;
        for (int j = 0; j < W_.na; j++)
            if (A[j].kind == AK_SWITCH && streq(A[j].arg, "Bridge") && A[j].i0)
                held = 1;
        float target = held ? a->f0 : a->f2;
        float speed = 1.0f / 8;
        if (a->f1 < target) a->f1 = fminf(target, a->f1 + speed);
        if (a->f1 > target) a->f1 = fmaxf(target, a->f1 - speed);
        int segs = (int)ceilf(a->f1 - 0.001f);
        float nw = segs * TILE, nx = a->i0 < 0 ? a->p[0] + TILE - nw : a->p[0];
        if (nw > a->w || a->hidden) {    /* a tile only grows back into empty space (never into a cat) */
            for (int j = 0; j < W_.na; j++)
                if (A[j].alive && A[j].body && !A[j].hidden && !A[j].dead_state && overlaps(&A[j], nx, a->y, nw, a->h)) {
                    a->f1 = a->hidden ? 0 : a->w / TILE;
                    nw = a->hidden ? 0 : a->w; nx = a->x; segs = (int)(nw / TILE);
                    break;
                }
        }
        a->w = nw;
        a->x = nx;
        a->hidden = segs <= 0;
        break;
    }
    case AK_WEIGHTEDLIFT:
    case AK_WEIGHTEDLIFTEX: {
        int need = (int)ceilf(a->p[3] * W_.nplayers / 100.0f);
        int minimum = a->kind == AK_WEIGHTEDLIFT && a->p[5] > 0 ? (int)a->p[5] : 2;
        if (need < minimum) need = minimum;
        int on = player_riders(i);
        a->i3 = need > on ? need - on : 0;
        float range = a->p[2];
        float speed = 1.0f;
        if (a->kind == AK_WEIGHTEDLIFTEX) {
            /* Base travel plus the adjustment at (player count + 1), not a per-rider table. */
            range += (int)a->p[3 + W_.nplayers];
            speed = a->p[4] > 0 ? a->p[4] : 1.0f;
        } else range += a->p[4] * W_.nplayers;
        float target = on >= need ? a->f0 + range : a->f0;
        if (a->kind == AK_WEIGHTEDLIFT && a->p[6] > 0 && on < need) target = a->y;
        float dy = fmaxf(-speed, fminf(speed, target - a->y));
        if (dy < 0 && !headroom_ok(i, dy, 0, 0)) dy = 0;
        if (dy != 0 && !path_clear(i, a->x, a->y + dy)) dy = 0;
        solid_move_to(i, a->x, a->y + dy);
        break;
    }
    case AK_UPDOWNLIFT: {
        /* 1400d79c0: on blockage, wait to the mirrored sine phase instead
         * of freezing the oscillator indefinitely against a ceiling. */
        float phase=a->f2;
        if(a->i0) {
            phase=a->f1;
            if(fabsf(a->f4)<=0.00000011920929f) {
                float base=phase>2.5f ? 2.5f : 0;
                a->f4=2.5f-2*(phase-base);
                if(a->f4<0) a->f4+=5;
            }
            a->f3+=DT;
            if(a->f3>=a->f4) { phase+=a->f4; a->f3=a->f4=0; }
        } else { a->f3=a->f4=0; }
        a->i0=0; a->f1=phase;
        float speed=a->p[4]>0 ? a->p[4] : 1;
        a->f2=phase+DT*speed;
        if(a->f2>5) a->f2-=5;
        float range=(int)a->p[2]+(int)a->p[3]*W_.nplayers;
        if(range==0) range=-70;
        float dy=a->f0+range*sinf(a->f2*6.2831854820251465f/5)-a->y;
        if(rect_map(a->x,a->y+dy,a->w,a->h) ||
           (dy<0 && !headroom_ok(i,dy,0,0)) || !path_clear(i,a->x,a->y+dy)) a->i0=1;
        else {
            /* jump04's fan stands on this lift and rides it (reference video L18). SideActionWind has no update of
             * its own (140056950), so the lift carries it: a wind whose source sits on the lift's top moves too. */
            for (int w = 0; w < W_.na; w++)
                if (A[w].alive && A[w].kind == AK_WIND &&
                    A[w].f1 >= a->x && A[w].f1 <= a->x + a->w && fabsf((A[w].y + 60) - a->y) < 4)
                    A[w].y += dy;
            solid_move_to(i,a->x,a->y+dy);
        }
        break;
    }
    case AK_MOVEWALL: {
        a->t += DT;
        float extent = a->p[2] != 0 ? a->p[2] : 50;
        if (a->i0 == 0 && a->t >= 1.5f) {
            float trigger = a->p[3] != 0 ? a->p[3] : 96;
            float left = a->p[0] + fminf(0, trigger) + 10;   /* sensor (min(w,0)+10, -h+1, |w|, h-2), 1400d0310 */
            for (int q = 0; q < W_.na; q++)
                if (is_player(q) && !A[q].hidden && A[q].x < left + fabsf(trigger) &&
                    A[q].x + A[q].w > left && A[q].y < a->y + a->h && A[q].y + A[q].h > a->y) {
                    a->i0 = 2; a->t = 0; break;
                }
        }
        if (a->i0 == 1 && a->t >= 1.5f) { a->i0 = 2; a->t = 0; }
        if (a->i0 == 2) {
            float dx = extent > 0 ? 2 : -2;
            float nx = a->x + dx;     /* 1400d0610: steps of 2 until |offset| > |extent| (no clamp) */
            if (fabsf(nx - a->f0) > fabsf(extent)) { a->i0 = 3; a->t = 0; }
            if (path_clear(i, nx, a->y)) solid_move_to(i, nx, a->y);
        } else if (a->i0 == 3 && a->t >= 1.5f) {
            float dx = extent > 0 ? -1.5f : 1.5f;
            float nx = a->x + dx;
            if ((dx < 0 && nx <= a->f0) || (dx > 0 && nx >= a->f0)) {
                nx = a->f0; a->i0 = 1; a->t = 0;
            }
            if (path_clear(i, nx, a->y)) solid_move_to(i, nx, a->y);
        }
        break;
    }
    case AK_GATE:
        /* Link update 1400b8a80: once a key is held it sends itself 9; every LinkBlock (1400b7ea0) then slides to the
         * first block's place at 1 a tick (no sound) */
        if (!a->i0)
            for (int k = 0; k < W_.na; k++)
                if (A[k].alive && A[k].kind == AK_KEY && A[k].i0 >= 0 && streq(A[k].sarg, "Gate")) { a->i0 = 1; break; }
        if (a->i0 == 1) {
            a->f3 += 1;
            if (a->f3 >= a->f0 * (a->i2 - 1)) { a->f3 = a->f0 * (a->i2 - 1); a->i0 = 3; }
            gate_shape(a);
        }
        break;
    case AK_X_PAN: {                 /* follows the balance's tilt */
        if (a->i0 < 0) balance_update(i);       /* the left pan runs the Balance for both */
        float d = a->f2 - a->f1;                /* 140099a00: toward the target, at most f3 an update */
        if (fabsf(d) > 1.1920929e-7f) {
            float step = fminf(fabsf(d), a->f3) * (d < 0 ? -1.0f : 1.0f);
            if (path_clear(i, a->x, a->y + step)) { solid_move_to(i, a->x, a->y + step); a->f1 += step; }
        }
        break;
    }
    case AK_BLINKBLOCK:
        /* 14009e130, every 1 s (0x3f8): shown -> gone; gone -> shown and solid unless a body is inside. Then it is
         * drawn but not solid (i0) and the clock is not reset, so the next update takes it away again: it skips
         * that appearance after a one-update flash */
        a->t += DT;
        if (a->t >= 1.0f) {
            if (a->hidden && !a->i0) {
                int inside = 0;
                for (int j = 0; j < W_.na; j++)
                    if (j != i && A[j].alive && A[j].body && !A[j].hidden && !A[j].dead_state && touch(&A[j], a))
                        inside = 1;
                if (inside) { a->i0 = 1; break; }
                a->hidden = 0;
            } else { a->hidden = 1; a->i0 = 0; }
            a->t = 0;
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ bodies */
static void update_body(int i)
{
    Actor *a = &A[i];
    float x0 = a->x, y0 = a->y;
    int player = is_player(i);
    if(a->dead_state) {
        if(a->dead_state==1) {
            a->dead_time+=DT;
            if(a->dead_time>=1) { a->dead_state=2; a->vy=-9; }
        } else { a->vy+=GRAV; a->y+=a->vy; }
        if(a->y+47>2880) W_.retry=1; /* native 720 / stage scale(1) * 4 */
        return;
    }
    /* Native gravity is applied before input; a fresh jump replaces its resulting velocity. */
    a->vy = fminf(MAXFALL, a->vy + GRAV);
    if (player) {
        unsigned in = player_in(a), pr = player_pressed(a);
        if (a->ground != -1) a->coyote = N_COYOTE;
        else if (a->coyote > 0) a->coyote -= DT;
        int can_jump = a->ground != -1 || a->coyote > 0 || (a->jump_ticks > 0 && a->jump_ticks < 14);
        if (a->kind == AK_MULTIPLAYER) {
            /* Control passes to the next participant after each jump; airborne jumps are allowed (1400c25a0). */
            in = g_input[a->i0] & ~IN_JUMP;
            if (a->jump_owner >= 0 && !(g_input[a->jump_owner] & IN_JUMP)) a->jump_owner = -1;
            if (a->jump_owner >= 0) in |= g_input[a->jump_owner] & (IN_LEFT | IN_RIGHT | IN_JUMP);
            pr = g_pressed[a->i0]; can_jump = 1;
        }
        if (a->ground != -1) a->rope_pulled = 0;
        a->vx = a->rope_pulled ? a->vx * N_AIR_DAMPING : 0;
        if (!a->rope_pulled && (in & IN_LEFT)) { a->vx = -WALK; a->i1 = -1; }
        if (!a->rope_pulled && (in & IN_RIGHT)) { a->vx = WALK; a->i1 = 1; }
        if ((pr & IN_JUMP) && can_jump) {
            a->jump_ticks = a->vy < -JUMP_V ? 14 : 1;
            a->vx = 0; /* native vector setter replaces both components */
            a->vy = fminf(a->vy, -JUMP_V);
            a->coyote = 0;
            a->jump_owner = a->i0;
            if (a->kind == AK_MULTIPLAYER) a->i0 = (a->i0 + 1) % PLAYER_COUNT;
            a->ground = -1;
            world_play_sfx(SFX_JUMP);
        } else if ((in & IN_JUMP) && a->jump_ticks > 0 && a->jump_ticks < 14) {
            a->vy -= JUMP_V * (1 - a->jump_ticks / 14.0f) * 0.2f;
            a->jump_ticks++;
        } else a->jump_ticks = 0;
        if (a->i2 > 0) a->i2--;
    } else if (a->i1) {              /* a box: pushed by enough players */
        int r = push_chain(i, 1, 0), l = push_chain(i, -1, 0), need = box_need(a);
        a->vx = r >= need ? PUSH : l >= need ? -PUSH : 0;
        a->i2 = r > l ? r : l;
    }
    /* Wind force is selected by total player count and added to vx before collision (1400d8f40). */
    if (player)
        for (int j = 0; j < W_.na; j++)
            if (A[j].kind == AK_WIND && overlaps(&A[j], a->x, a->y, a->w, a->h))
                a->vx += A[j].p[2 + PLAYER_COUNT - 1];
    int box_carried = 0;
    if (!player && a->vx != 0) {
        float xy[MAX_ACTORS][2];
        for (int k = 0; k < W_.na; k++) { xy[k][0] = A[k].x; xy[k][1] = A[k].y; }
        if (shove_body(i, a->vx, -1, a->i2, 0)) box_carried = 1;
        else {
            for (int k = 0; k < W_.na; k++) { A[k].x = xy[k][0]; A[k].y = xy[k][1]; }
            a->vx = 0;
        }
    } else if (a->vx != 0) {
        int hit = move_x(i, a->vx, -1);
        if (hit >= 0 && !player && A[hit].body)
            a->vx = 0;
    }
    float vy = a->vy;
    int hit = move_y(i, a->vy, -1);
    if (hit != -1) {
        if (vy > 0) {
            a->ground = hit;
            a->f3 = 0;
            a->f4 = 0;
            int loaded = 0;   /* 1400cea90 launches what rests on top of it (contacts with normal (0,-1) only, so not a
                               * cat pressed against its side) unless something rests on that body's head (140174120) */
            if (hit >= 0 && A[hit].kind == AK_JUMPSTAND)
                for (int j = 0; j < W_.na; j++)
                    if (j != i && A[j].alive && A[j].body && !A[j].hidden && A[j].ground == i) { loaded = 1; break; }
            if (hit >= 0 && A[hit].kind == AK_JUMPSTAND && !loaded) {   /* springs */
                a->vy = A[hit].p[2];   /* ctor 1400ce7c0 keeps (0, arg0): a velocity, not a target height */
                a->jump_ticks = 0;
                a->ground = -1;
                /* JumpStand 1400cea90 sends message 0 with (0, jumpVelo): the default state (1400d8f40) takes it as a
                 * jump with that speed and no hold boost, playing "jump" */
                world_play_sfx(SFX_JUMP);
            } else {
                a->vy = 0;
            }
        } else {
            a->vy = 0;
            if (hit >= 0 && A[hit].kind == AK_ROULETTE) {   /* 1400c60f0: a reel hit from below */
                Actor *rl = &A[hit];
                world_play_sfx(SFX_BOUND);
                if (rl->i0) {
                    rl->i0 = 0;          /* stops on the symbol it shows */
                    rl->f1 = W_.time;    /* the .25 s bump */
                    if (player && a->ctl > 0) a->ctl--;
                }
            }
        }
    } else if (vy > 0) {
        a->ground = -1;
    }
    a->mdx = a->x - x0;
    a->mdy = a->y - y0;
    carry(i, box_carried ? 0 : a->mdx, a->mdy, 0);
    if (a->y > W_.H * TILE + 64) {   /* fell off the stage */
        if (player) {
            int warp = find_kind(AK_WARP) >= 0;
            if (warp) respawn_player(i);
            else kill_player(i);
        } else {
            a->alive = 0;
        }
    }
}

/* ------------------------------------------------------------------ keys, switches, coins, door */
static void update_items(void)
{
    for (int i = 0; i < W_.na; i++) {
        Actor *k = &A[i];
        if (k->kind != AK_KEY || !k->alive || k->hidden)
            continue;
        k->t += DT;
        if (k->i0 < 0) {
            k->y = k->f2; /* no source idle sine motion */
            if (k->i3)
                continue;            /* locked */
            for (int p = 0; p < W_.na; p++)
                /* 1400cf5e0: a player's body (shape 1) or a ghost's body (shape 9) takes it */
                if ((is_player(p) || (A[p].kind == AK_DIRGHOST && A[p].alive && !(A[p].ctl & 12))) &&
                    !A[p].hidden && !A[p].dead_state && touch(&A[p], k)) {
                    k->i0 = p;
                    world_play_sfx(SFX_GET);
                    break;
                }
        } else {
            Actor *h = &A[k->i0];
            float tx = h->x + (h->i1 < 0 ? h->w : 0) - N_KEY.w/2;
            float ty = h->y + N_KEY.y + k->p[6];
            if (h->kind == AK_DIRGHOST) {    /* a ghost's shape has no carry offset: the key goes to its origin */
                tx = h->x + 21 + N_KEY.x;
                ty = h->y + 99 + N_KEY.y + k->p[6];
            }
            k->x += (tx - k->x) * 0.1f;
            k->y += (ty - k->y) * 0.1f;
            for (int g = 0; g < W_.na; g++) {   /* a "Gate" key opens its Link when picked up and the door as well */
                Actor *d = &A[g];
                if (!d->alive) continue;
                if (!W_.door_open && (d->kind == AK_GOAL || d->kind == AK_KEYGOAL) && touch(k, d)) {
                    W_.door_open = 1;
                    k->alive = 0;
                    if (h->kind == AK_DIRGHOST) h->ctl |= 4;   /* 1400cf250 state 2: message 0x18, it fades */
                    world_play_sfx(SFX_POWERUP);
                }
            }
        }
    }
    for (int i = 0; i < W_.na; i++)
        if ((A[i].kind == AK_SWITCH || A[i].kind == AK_DEADSWITCH) && !A[i].hidden) {
            int on = pressed_on(&A[i]);
            if (on && !A[i].i0) world_play_sfx(SFX_SWITCH);
            A[i].i1 = A[i].i0;
            A[i].i0 = on;
        }
    /* coins: when the last one is taken, the hidden key shows up */
    int coins = 0, coins_left = 0;
    for (int i = 0; i < W_.na; i++)
        if (A[i].kind == AK_COIN) {
            coins++;
            if (!A[i].alive) continue;
            coins_left++;
            for (int p = 0; p < W_.na; p++)
                if (is_player(p) && !A[p].hidden && !A[p].dead_state && touch(&A[p], &A[i])) {
                    A[i].alive = 0;
                    coins_left--;
                    world_play_sfx(SFX_COIN);
                    break;
                }
        }
    if (coins && !coins_left && !W_.coins_done) {   /* CoinObserver 1400b9ed0: message 13 to "Key", no sound; the
                                                      * countdown goes on (the reference video) */
        W_.coins_done = 1;
        reveal_hidden_keys();
    }
    /* hazards, checkpoints */
    for (int p = 0; p < W_.na; p++) {
        if (!is_player(p) || A[p].hidden || A[p].dead_state) continue;
        Actor *pl = &A[p];
        for (int i = 0; i < W_.na; i++) {
            Actor *e = &A[i];
            if (!e->alive || e->hidden) continue;
            if (e->kind == AK_STEPENEMY) {
                /* 1400d6c70: a contact with a side part kills (message 4); one from above does nothing, so a cat
                 * can stand on it. It is solid, so a side contact is the two side by side with one moving into
                 * the other (dropping off its end while both move apart is not a contact). */
                int beside = pl->y + pl->h > e->y + 4 && pl->y < e->y + e->h - 1;   /* not just a corner */
                int on_left = fabsf(pl->x + pl->w - e->x) <= 1, on_right = fabsf(pl->x - (e->x + e->w)) <= 1;
                if (beside && ((on_left && (pl->vx > 0 || e->i0 < 0)) || (on_right && (pl->vx < 0 || e->i0 > 0))))
                    kill_player(p);
                continue;
            }
            if (!touch(pl,e)) continue;
            if (e->kind == AK_WARP) respawn_player(p);
            if (e->kind == AK_DAMAGERECT || e->kind == AK_UPDOWNENEMY)
                kill_player(p);
            if (e->kind == AK_CHECKPOINT && !e->i0) {
                e->i0 = 1;
                cp_stage = W_.index; cp_active = 1;
                cp_x = e->x + e->w / 2; cp_y = e->y + e->h;
                world_play_sfx(SFX_WHISTLE);
                for (int q = 0; q < W_.na; q++)
                    if (is_player(q)) { A[q].f1 = cp_x; A[q].f2 = cp_y; }
            }
        }
    }
    /* the door: once open, everyone goes in (up or jump in front of it) */
    for (int g = 0; g < W_.na; g++) {
        if (A[g].kind != AK_GOAL || !W_.door_open) continue;
        for (int p = 0; p < W_.na; p++) {
            Actor *pl = &A[p];
            if (!is_player(p) || pl->hidden || !pl->alive || pl->dead_state) continue;
            if (!touch(pl,&A[g])) continue;
            if (player_pressed(pl) & IN_UP) {
                pl->hidden = 1;
                pl->solid = 0;
                W_.entered += shared_cat(pl) ? W_.nplayers : 1;
                world_play_sfx(SFX_SELECT2);
            }
        }
    }
    if (!W_.cleared && W_.entered >= W_.nplayers) {
        W_.cleared = 1;
        W_.clear_t = 0;
        world_play_sfx(SFX_CLEAR);
    }
}

/* ------------------------------------------------------------------ creatures */
static void update_enemies(void)
{
    for (int i = 0; i < W_.na; i++) {
        Actor *e = &A[i];
        if (!e->alive) continue;
        if (e->kind == AK_STEPENEMY) {
            /* 1400d6a40: speed 1, gravity .65, falls off ledges. 1400d6c70: it turns at a wall, and at an actor
             * unless that one moves the same way; a player it walks into dies (message 4). */
            e->vx = (float)e->i0;
            int hit = move_x(i,e->vx,-1);
            if (hit >= 0 && is_player(hit) && !A[hit].dead_state && A[hit].y + A[hit].h <= e->y + 4) {
                /* a cat that only clips its top corner is pushed up onto it (the smaller overlap is vertical: a
                 * contact from above), then the caterpillar goes on */
                Actor *pl = &A[hit];
                if (move_y(hit, e->y - (pl->y + pl->h), -1) == -1) {
                    if (pl->vy > 0) pl->vy = 0;
                    pl->ground = i;
                    hit = move_x(i, e->vx, -1);
                }
            }
            if (hit == -2 || (hit >= 0 && A[hit].vx * e->vx <= 0)) e->i0 = -e->i0;
            if (hit >= 0 && is_player(hit) && !A[hit].dead_state) kill_player(hit);
            e->vy += GRAV;
            if(move_y(i,e->vy,-1) != -1) e->vy=0;
        } else if (e->kind == AK_UPDOWNENEMY) {
            /* 1400d7420: wait 2s, rise -50 over 2.5s, wait 2s, fall 2.5s. */
            if(e->i0==0 || e->i0==2) {
                if(e->t >= 2.0f) { e->i0++; e->t=0; }
                else e->t+=DT;
            } else {
                if(e->t >= 2.5f) { e->f1=e->i0==1 ? -50 : 0; e->i0=(e->i0+1)%4; e->t=0; }
                else { e->t+=DT; e->f1=-50*(e->i0==1 ? e->t/2.5f : 1-e->t/2.5f); }
            }
            e->y=e->f0+e->f1;
        } else if (e->kind == AK_DIRGHOST) {
            /* SideActionGhost::update state 1 (1400baeb0 -> 1400bb600). Players who face it are watching
             * (1400bb9a0: d = player - ghost, facing right counts when d.x < 0). It sets off in its arrow's direction
             * when nobody watches and stops when at least max(1, (int)(players * arg0)) do; while stopped the arrow
             * turns up -> right -> down -> left once a second. It flies through the map. */
            if (e->ctl & 8) continue;
            float ox = e->x + 21, oy = e->y + 99;
            int total = 0, watch = 0;
            for (int p = 0; p < W_.na; p++) {
                if (!is_player(p) || A[p].hidden || A[p].dead_state) continue;
                total++;
                float dx = A[p].x + A[p].w / 2 - ox;
                if (dx < 0 ? A[p].i1 > 0 : A[p].i1 <= 0) watch++;
            }
            e->i3 = watch;
            int need = (int)(total * e->f0);
            if (need == 0) need = 1;
            if (!e->i0) { if (watch == 0) e->i0 = 1; }
            else if (watch >= need) e->i0 = 0;
            float vx = 0, vy = 0;
            if (!e->i0) {
                e->f2 += DT;
                if (e->f2 >= 1) { e->i2 = (e->i2 + 1) & 3; e->f2 = 0; }
            } else {
                static const float dir[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};   /* 140b4cb70 */
                vx = dir[e->i2][0] * e->f1; vy = dir[e->i2][1] * e->f1;
                e->f2 = 0;
            }
            if (!(e->ctl & 4)) {
                if (oy > 820 || oy < 42 || ox > 1280 || ox < -25) {   /* off the screen: the stage starts over */
                    e->ctl |= 8;
                    W_.retry = 1;
                    continue;
                }
            } else if ((e->f4 -= 0.1f) < 0) {                       /* the key went in: fade out */
                e->alive = 0;
                continue;
            }
            e->x += vx; e->y += vy;
            for (int p = 0; p < W_.na; p++)                         /* its touch rect: message 4, the player dies */
                if (is_player(p) && !A[p].hidden && !A[p].dead_state && overlaps(e, A[p].x, A[p].y, A[p].w, A[p].h))
                    kill_player(p);
        }
    }
}

/* Native two-player specialization of 1400a8a70/1400a8d70. Compute both
 * corrections from one snapshot, then apply to position AND velocity. */
static void update_rope(void)
{
    int r=find_kind(AK_DISTANCECONSTRAINT);
    if(r<0) return;
    int ids[2]={W_.players[0],W_.players[1]};
    if(ids[0]<0 || ids[1]<0 || ids[0]==ids[1]) return;
    float corrections[2][2]={{0,0},{0,0}};
    for(int k=0;k<2;k++) {
        Actor *a=&A[ids[k]], *b=&A[ids[1-k]];
        if(!a->alive || a->hidden || !b->alive || a->dead_state || b->dead_state) continue;
        float dx=b->x-a->x,dy=b->y-a->y,d=hypotf(dx,dy),L=A[r].p[2];
        if(d<=L || d==0) continue;
        float ux=dx/d,uy=dy/d;
        float gravity_weight=A[r].p[3] != 0 ? A[r].p[3] : N_ROPE_WEIGHT;
        float af=a->ground==-1 ? (player_riders(ids[k])+1)*gravity_weight : 0;
        float bf=b->ground==-1 ? (player_riders(ids[1-k])+1)*gravity_weight : 0;
        float self=fmaxf(0,-uy*af),other=fmaxf(0,uy*bf);
        float weight=b->hidden ? 1 : 1-(self+1)/(self+other+2);
        dx=ux*(d-L)*weight*N_ROPE_PULL; dy=uy*(d-L)*weight*N_ROPE_PULL;
        float sx=dx<0 ? -1 : dx>0 ? 1 : 0, sy=dy<0 ? -1 : dy>0 ? 1 : 0;
        int redirected=0;
        if(sx && blocker(ids[k],a->x+sx,a->y,a->w,a->h,ids[1-k])!=-1) {
            dy+=fabsf(dx)*sy; dx=0; redirected=sy<0;
        }
        if(sy && blocker(ids[k],a->x,a->y+sy,a->w,a->h,ids[1-k])!=-1) {
            /* For two players the native min(1,1.2/(count+1)) has count=0. */
            dx+=fabsf(dy)*sx; dy=0;
        }
        if((player_in(a)&(IN_LEFT|IN_RIGHT)) && dx*a->vx<0 && fabsf(a->vx)<fabsf(dx)+0.1f)
            dx=-copysignf(fmaxf(0,fabsf(a->vx)-0.1f),a->vx);
        if(dy < -0.1f && a->ground==-1) a->rope_pulled=1;
        if((redirected && dy>a->vy) || (dy<0 && a->ground!=-1 && dy+GRAV>0)) dy=0;
        corrections[k][0]=dx; corrections[k][1]=fmaxf(-N_ROPE_Y_LIMIT,fminf(N_ROPE_Y_LIMIT,dy));
    }
    for(int k=0;k<2;k++) {
        Actor *a=&A[ids[k]];
        float dx=corrections[k][0],dy=corrections[k][1];
        move_x(ids[k],dx,ids[1-k]); move_y(ids[k],dy,ids[1-k]);
        a->vx+=dx; a->vy+=dy;
        if(dy<0) a->ground=-1;
    }
}

/* ------------------------------------------------------------------ stage mechanics */
static void update_stopwatch(void)
{
    /* SideActionStopWatch (update 1400c7f50, messages 1400c8100) and SideActionCoopStopWatch (update 1400a5610,
     * messages 1400a57b0, test 1400a5cb0). Every watch counts down from its 10 while it is not stopped; its switch
     * sends 9 (stop) when pressed and 10 (go on) when let go (Switch 1400c8b10). Once no watch runs, the coop display
     * checks the total: above arg0 and below arg[players-1] x players, with no watch at zero -> 9 to the Key and blue
     * for good. Otherwise pink, and 2 s later the 0x14 broadcast: every watch back to its start, every switch up. */
    int coop = find_kind(AK_COOPSTOPWATCH);
    if (coop < 0) return;
    Actor *c = &A[coop];
    for (int i = 0; i < W_.na; i++) {        /* the switches' messages, named "StopWatch<k>" */
        Actor *s = &A[i];
        if (s->kind != AK_SWITCH || s->hidden || strncmp(s->arg, "StopWatch", 9) || s->i0 == s->i1) continue;
        for (int j = 0; j < W_.na; j++)
            if (A[j].kind == AK_STOPWATCH && streq(A[j].arg, s->arg + 9)) {
                if (s->i0) A[j].i0 |= 1; else A[j].i0 &= ~1;
            }
    }
    float sum = 0;
    int running = 0, zero = 0;
    for (int j = 0; j < W_.na; j++) {
        Actor *w = &A[j];
        if (w->kind != AK_STOPWATCH || w->hidden) continue;
        float old = w->f0, t = (w->i0 & 1) ? old : old - DT;
        if (t < 0) t = 0;
        w->f0 = t;
        if (t <= 1.1920929e-7f && !(w->i0 & 2)) w->i0 |= 2;
        int sec = (int)(t - 0.01f);
        if (t > 1.1920929e-7f && (int)(old - 0.01f) != sec && sw_tick != sec) {   /* one "select" a second */
            world_play_sfx(SFX_SELECT);
            sw_tick = sec;
        }
        if (!(w->i0 & 3)) running = 1;              /* 0x12 to the coop */
        if (t <= 1.1920929e-7f) zero = 1;           /* 0xf: the time, flag 4 at zero */
        sum += t;
    }
    c->f0 = sum;
    c->t += DT;
    if (c->i0 == 1) {                               /* done: the flags stick from here on */
        c->i3 |= running; c->i1 |= zero;
    } else {
        c->i3 = running; c->i1 = zero;
    }
    /* the draw's text colour (1400a5850): picked only while no watch runs, 1 blue / 2 light red; otherwise the font
     * keeps the orange the watches drew with (0) */
    c->i2 = c->i3 ? 0 : (c->f2 < sum && sum < c->f1 && !c->i1) ? 1 : 2;
    if (c->i0 == 1) return;
    if (running) { c->i0 = 0; c->f3 = 0; return; }
    if (c->f2 < sum && sum < c->f1 && !zero) {
        c->i0 = 1;
        c->i3 = c->i1 = 0;
        reveal_hidden_keys();
        return;
    }
    c->i0 = 2;
    c->f3 += DT;
    if (c->f3 < 2.0f) return;
    for (int j = 0; j < W_.na; j++) {               /* 0x14 */
        Actor *a = &A[j];
        if (a->kind == AK_STOPWATCH) { a->f0 = a->f1; a->i0 &= ~3; }
        else if (a->kind == AK_SWITCH && !strncmp(a->arg, "StopWatch", 9)) a->i0 = 0;   /* pressed again next update */
    }
    sw_tick = 0;
    c->i0 = 0; c->f3 = 0;
}

static void update_traffic_light(void)
{
    int t = find_kind(AK_TRAFFICLIGHT);
    if (t < 0) return;
    int d = find_kind(AK_DEADSWITCH);
    if (d >= 0 && A[d].i0 && !A[d].i1) {
        W_.retry = 1;                    /* the upstairs switch is a trap */
        world_play_sfx(SFX_HIT);
    }
    W_.light_t += DT;
    int red = W_.light == 2;
    float duration = red ? 7 : 10;
    if (W_.light_t + 0.0001f >= duration) {
        W_.light_t = 0;
        red = !red;
    }
    /* The same lamp flashes during its last 3.2 seconds; there is no yellow phase. */
    W_.light = red ? 2 : 0;
    if (red)
        for (int p = 0; p < W_.na; p++)
            if (is_player(p) && !A[p].hidden && A[p].vx * A[p].vx + A[p].vy * A[p].vy >= 0.05f)
                kill_player(p);
}

/* SideActionRoulette (1400c5f10): a spinning reel steps to its next symbol every .5 s; a stopped one stays.
 * SideActionRouletteManager (1400c6530): on its first update every player may stop ceil(reels / players) reels
 * (0x42c / 0x430, no control at 0). Once every reel stopped: all on their 7 -> "win", the key (message 9) and one
 * more control for everyone (0x1b); otherwise "blip" and every reel spins again at once, the allowances refilled
 * (0x14). */
static void update_roulette(void)
{
    int mgr = find_kind(AK_ROULETTEMANAGER);
    if (mgr < 0) return;
    Actor *m = &A[mgr];
    int reels = 0, stopped = 0, hits = 0;
    for (int i = 0; i < W_.na; i++) {
        Actor *r = &A[i];
        if (r->kind != AK_ROULETTE || !r->alive) continue;
        reels++;
        if (r->i0) {
            r->f0 += DT;
            if (r->f0 >= 0.5f) { r->f0 = 0; r->i1 = (r->i1 + 1) % (r->i3 > 0 ? r->i3 : 1); }
        } else {
            stopped++;
            hits += r->i1 == r->i2;
        }
    }
    if (m->i0 == 1 || !reels) return;
    if (!m->i1) {                    /* first update */
        m->i1 = 1;
        int each = (reels + W_.nplayers - 1) / W_.nplayers;
        for (int p = 0; p < W_.na; p++)
            if (is_player(p)) A[p].ctl = A[p].ctl_max = each;
    }
    if (stopped < reels) return;
    if (hits == reels) {
        m->i0 = 1;
        world_play_sfx(SFX_WIN);
        reveal_hidden_keys();
        for (int p = 0; p < W_.na; p++)
            if (is_player(p) && A[p].ctl < A[p].ctl_max) A[p].ctl++;
    } else {
        world_play_sfx(SFX_BLIP);
        for (int i = 0; i < W_.na; i++) {
            if (A[i].kind == AK_ROULETTE) A[i].i0 = 1;
            if (is_player(i)) A[i].ctl = A[i].ctl_max;
        }
    }
}

static void update_battle(void)
{
    if (find_kind(AK_SWITCHTIMER) < 0 || W_.cleared) return;
    if (W_.battle_phase == 0) {
        float was = W_.battle_left;
        W_.battle_left -= DT;
        if (W_.battle_left < 10 && (int)(was - 0.01f) != (int)(W_.battle_left - 0.01f))
            world_play_sfx(SFX_SELECT);
        if (W_.battle_left <= 0) {
            W_.battle_left = 0;
            for (int i = 0; i < W_.na; i++)
                if (A[i].kind == AK_BLINKBLOCK) { A[i].alive = 0; A[i].hidden = 1; A[i].solid = 0; A[i].i0 = 0; }
            world_play_sfx(SFX_WHISTLE);
            float best_y = 720.0f;
            for (int p = 0; p < W_.nplayers; p++) {
                int i = W_.players[p];
                if (i >= 0 && A[i].alive && !A[i].hidden && A[i].y < best_y) best_y = A[i].y;
            }
            W_.battle_target_y = best_y + 10.0f;
            W_.battle_line_y = 720.0f;
            W_.battle_phase = 1;
            W_.battle_t = 0;
        }
        return;
    }
    if (W_.battle_phase == 1) {          /* 1400ac210 / 1400ac5c0: "FINISH" slides across x = 0..1920 at 426.67 px/s */
        W_.battle_t += DT;
        if (W_.battle_t * (1280.0f / 3.0f) > 1920.0f) {
            W_.battle_phase = 2;
            W_.battle_t = 0;
        }
    } else if (W_.battle_phase == 2) {   /* 1400bcd30: HeightJudge line sweeps up at 72 px/s */
        W_.battle_line_y -= 72.0f * DT;
        if (W_.battle_line_y <= W_.battle_target_y) {
            W_.battle_line_y = W_.battle_target_y;
            W_.battle_phase = 3;
            W_.battle_t = 0;
        }
    } else if (W_.battle_phase == 3) {   /* 1400bcd30: 0.5 s pause, then highest frozen player wins or ties */
        W_.battle_t += DT;
        if (W_.battle_t > 0.5f) {
            float best_y = 720.0f;
            int best_p = -1, tie = 0;
            for (int p = 0; p < W_.nplayers; p++) {
                int i = W_.players[p];
                if (i < 0 || !A[i].alive || A[i].hidden) continue;
                if (best_p < 0 || A[i].y < best_y - 1.1920929e-7f) {
                    best_y = A[i].y;
                    best_p = p;
                    tie = 0;
                } else if (fabsf(A[i].y - best_y) <= 1.1920929e-7f) {
                    tie = 1;
                }
            }
            if (best_p < 0 || tie) {
                W_.winner = -2;
                world_play_sfx(SFX_POWERDOWN);
            } else {
                W_.winner = best_p;
                world_play_sfx(SFX_FANF01);
            }
            W_.battle_phase = 4;
            W_.battle_t = 0;
        }
    } else if (W_.battle_phase == 4) {   /* 1400ac210: Winner / Draw popup, then clear or retry */
        W_.battle_t += DT;
        if (W_.battle_t >= 2.5f) {
            if (W_.winner >= 0) { W_.cleared = 1; world_play_sfx(SFX_CLEAR); }
            else W_.retry = 1;
        }
    }
}

/* balls: the volleyball, the laser balls, the seesaw balls, the breakout ball */
static int spawn_ball(int kind, float x, float y, float vx, float vy, float r)
{
    int n = 0;
    for (int i = 0; i < W_.na; i++)
        if (A[i].kind == kind && A[i].alive) n++;
    if (n >= 6) return -1;
    int idx = -1;
    for (int i = 0; i < W_.na; i++)
        if (!A[i].alive && A[i].kind >= AK_X_BALL && A[i].kind != AK_X_PAN) { idx = i; break; }
    if (idx < 0) idx = new_actor(kind);
    if (idx < 0) return -1;
    Actor *b = &A[idx];
    memset(b, 0, sizeof *b);
    b->kind = (uint8_t)kind;
    b->alive = 1;
    b->ground = -1;
    b->arg = b->sarg = "";
    b->w = b->h = r * 2;
    b->x = x - r; b->y = y - r;
    b->vx = vx; b->vy = vy;
    return idx;
}

/* the seesaw's planks (seesaw00: three, staggered, tilting together): endpoints of plank k, 0 when none */
int world_plank(int k, float *x0, float *y0, float *x1, float *y1)
{
    static const float shape[3][2] = {{-300, 600}, {-300, 450}, {-150, 450}};   /* 14021b9e0: x, width (y -10, h 20) */
    int s = find_kind(AK_SEESAWPARENT);
    if (s < 0 || k < 0 || k >= W_.nplank) return 0;
    float c = cosf(A[s].f0), sn = sinf(A[s].f0);
    int sh = (int)W_.plank[k][2];
    if (sh < 0 || sh > 2) sh = 0;
    float px = W_.plank[k][0], py = W_.plank[k][1], l0 = shape[sh][0], l1 = shape[sh][0] + shape[sh][1];
    *x0 = px + c * l0; *y0 = py + sn * l0;
    *x1 = px + c * l1; *y1 = py + sn * l1;
    return 1;
}

/* Circle/rectangle contact for BoundBall's native sphere collider. Normal
 * points out of the obstacle. Substeps prevent the 19-unit shot skipping cats. */
static int circle_contact(Actor *b,float x,float y,float w,float h,float *nx,float *ny,float *depth)
{
    float r=b->w/2,cx=b->x+r,cy=b->y+r;
    float qx=fmaxf(x,fminf(x+w,cx)),qy=fmaxf(y,fminf(y+h,cy));
    float dx=cx-qx,dy=cy-qy,d=hypotf(dx,dy);
    if(d>=r) return 0;
    if(d>0) { *nx=dx/d; *ny=dy/d; *depth=r-d; }
    else {
        float ds[4]={cx-x,x+w-cx,cy-y,y+h-cy}; int side=0;
        for(int k=1;k<4;k++) if(ds[k]<ds[side]) side=k;
        *nx=side<2 ? (side==0 ? -1 : 1) : 0;
        *ny=side>=2 ? (side==2 ? -1 : 1) : 0; *depth=r+ds[side];
    }
    return 1;
}

/* 1400a0290, BoundBall contact. A map tile reflects the normal speed (dropped under 1.2) and a floor (normal down)
 * starts the 30-update death. Another body (mass 0x148) gives ((m - M e) vn + M (1 + e) ov) / (m + M), e = 1.2,
 * also dropped under 1.2; "bound2" over -6 upwards. Resting on a player (vertical speed 0 after it) counts 0x3fc. */
static void bound_impact(Actor *b,const Actor *other,float nx,float ny)
{
    float vn=b->vx*nx+b->vy*ny;
    float ov=other ? other->vx*nx+other->vy*ny : 0;
    if(vn>=ov) return;
    float next;
    if(other) {
        float mass=N_PLAYER_MASS;
        next=((N_BALL_MASS-mass*N_BALL_RESTITUTION)*vn +
              mass*(1+N_BALL_RESTITUTION)*ov)/(N_BALL_MASS+mass);
    } else next=-vn;
    if(fabsf(next)<N_BALL_RESTITUTION) next=0;
    b->vx+=(next-vn)*nx; b->vy+=(next-vn)*ny;
    if(other && b->vy < -6) world_play_sfx(SFX_BOUND2);
    if(!other && ny==-1) { b->i0=30; b->vx=b->vy=0; world_play_sfx(SFX_BALL_HIT); }
    else if(other && other->body && fabsf(b->vy)<=1.1920929e-7f) b->i3++;
}

/* SideActionBallKeyBox contact (1400bdaf0): a ball touching the jar within 5 of its x is sent message 11
 * (14009ffe0): it starts its 30-update end sinking at 3 a tick with no collisions, centred on the jar, and the jar
 * hands out its key (x, y - 30). */
static void ballbox_catch(Actor *b,Actor *box)
{
    float r=b->w/2;
    box->i0=1; box->i1=30;               /* the jar fades (1400bd810: 30..20) and is gone at 0 */
    b->i0=30; b->i2=1; b->vx=0; b->vy=3; b->x=box->p[0]-r;
    W_.balls_in++;
    if(W_.balls_in>=W_.balls_need) reveal_hidden_keys();
}

static void update_bound_ball(int i)
{
    Actor *b=&A[i];
    if(b->i0>0) {                        /* the end: in a jar it keeps sinking */
        if(b->i2) b->y+=b->vy;
        if(--b->i0==0) b->alive=0;
        return;
    }
    /* 14009fcb0: resting on a player (0x3fc) for a second update ends it; on something, rolling loses 5% a tick */
    if(b->i3) {
        if(fabsf(b->vy)>1.1920929e-7f) b->i3=0;
        else { if(b->i3>1) { b->i0=30; b->vx=b->vy=0; return; } b->i3++; }
    }
    if(b->f3>0) { if(b->f3>1) b->vx*=0.95f; }
    b->vy+=GRAV;
    int steps=(int)ceilf(fmaxf(fabsf(b->vx),fabsf(b->vy))/(N_BALL_RADIUS/2));
    if(steps<1) steps=1;
    int below=0;
    for(int n=0;n<steps && !b->i0 && b->alive;n++) {
        float old_y=b->y,old_vy=b->vy;
        b->x+=b->vx/steps; b->y+=b->vy/steps;
        int tx0=(int)floorf(b->x/TILE),tx1=(int)floorf((b->x+b->w)/TILE);
        int ty0=(int)floorf(b->y/TILE),ty1=(int)floorf((b->y+b->h)/TILE);
        for(int j=-1;j<W_.na;j++) {
            if(j==i) continue;
            Actor *ob=j>=0 ? &A[j] : NULL;
            if(ob && (!ob->alive || ob->hidden || (!ob->solid && !is_player(j)) || ob->dead_state)) continue;
            int x0=ob ? 0 : tx0,x1=ob ? 0 : tx1,y0=ob ? 0 : ty0,y1=ob ? 0 : ty1;
            for(int tx=x0;tx<=x1;tx++) for(int ty=y0;ty<=y1;ty++) {
                if(!ob && !map_solid(tx,ty)) continue;
                float nx,ny,depth;
                if(circle_contact(b,ob ? ob->x : tx*TILE,ob ? ob->y : ty*TILE,
                                  ob ? ob->w : TILE,ob ? ob->h : TILE,&nx,&ny,&depth)) {
                    if(ob && ob->oneway && (ny!=-1 || old_y+b->h>ob->y)) continue;
                    if(ob && ob->kind==AK_BALLBOX && !ob->i0 && fabsf(b->x+b->w/2-ob->p[0])<=5) {
                        ballbox_catch(b,ob);
                        break;
                    }
                    b->x+=nx*depth; b->y+=ny*depth;
                    /* 1400a0290 restores vertical energy after position correction. */
                    b->vy=copysignf(sqrtf(fmaxf(0,old_vy*old_vy+2*GRAV*(b->y-old_y))),old_vy);
                    if(ny<-0.7f) below=1;
                    bound_impact(b,ob,nx,ny);
                }
            }
            if(b->i0) break;
        }
    }
    b->f3=below ? b->f3+1 : 0;
    if(b->y>W_.H*TILE+b->h || b->x < -b->w || b->x>W_.W*TILE) b->alive=0;
}

/* PhysicsBall (1400bf570 / 1400bf630) in the Box2D world (gravity 980 px/s^2, 100 px a metre): radius 12,
 * friction .1, restitution .5, density .2, angular damping .5. It rolls on the seesaw planks (boxes 20 thick on their
 * pins) inside the PhysicsArea's edge chain; touching the area's top or bottom edge starts its 30-update end
 * (from 15 it stops colliding). Box2D's contact solver is reduced to one circle contact per shape. */
static void update_physics_ball(int i)
{
    Actor *b = &A[i];
    if (b->i0 > 0) {                             /* ending: i0 30 -> 0, drawn growing and fading from 20 */
        if (--b->i0 <= 0) { b->alive = 0; return; }
        if (b->i0 < 15) return;
    }
    /* gravity scale 1: the 0.5 in 1400bf570 goes to body+0xa4, b2Body::m_angularDamping (the reference video's fall
     * measures 0.27 units/tick^2 = 980 px/s^2) */
    const float G = 980.0f / 3600, R = 12, VTH = 100.0f / 60;   /* b2_velocityThreshold 1 m/s */
    const float MU = 0.14142136f;                /* sqrt(.1 * .2): the ball's friction with Box2D's default */
    b->vy += G;
    b->f2 *= 1.0f / (1.0f + DT * 0.5f);          /* b2Island::Solve: w *= 1 / (1 + h * angularDamping) */
    float cx = b->x + R + b->vx, cy = b->y + R + b->vy;
    int area = find_kind(AK_PHYSICSAREA);
    float ax0 = 240, ay0 = 32, ax1 = 1040, ay1 = 482;
    if (area >= 0) { ax0 = A[area].p[0] + A[area].p[2]; ay0 = A[area].p[1] + A[area].p[3];
                     ax1 = ax0 + A[area].p[4]; ay1 = ay0 + A[area].p[5]; }
    int sp = find_kind(AK_SEESAWPARENT);
    for (int pass = 0; pass < 8; pass++) {
        int hit = 0;
        float nx = 0, ny = 0, pen = 0, svx = 0, svy = 0;
        for (int k = 0; k < W_.nplank && sp >= 0; k++) {          /* planks: oriented boxes */
            static const float shape[3][2] = {{-300, 600}, {-300, 450}, {-150, 450}};
            int sh = (int)W_.plank[k][2]; if (sh < 0 || sh > 2) sh = 0;
            float c = cosf(A[sp].f0), sn = sinf(A[sp].f0), px = W_.plank[k][0], py = W_.plank[k][1];
            float rx = cx - px, ry = cy - py, lx = c * rx + sn * ry, ly = -sn * rx + c * ry;
            float qx = fmaxf(shape[sh][0], fminf(shape[sh][0] + shape[sh][1], lx)), qy = fmaxf(-10, fminf(10, ly));
            float dx = lx - qx, dy = ly - qy, d = sqrtf(dx * dx + dy * dy);
            if (d >= R) continue;
            float lnx, lny;
            if (d > 1e-4f) { lnx = dx / d; lny = dy / d; }
            else { lnx = 0; lny = ly < 0 ? -1 : 1; d = -(10 - fabsf(ly)); }
            float p = R - d;
            if (p <= pen) continue;
            hit = 1; pen = p;
            nx = c * lnx - sn * lny; ny = sn * lnx + c * lny;
            float wx = cx - nx * R - px, wy = cy - ny * R - py;    /* the plank's surface velocity there */
            svx = -W_.plank_w * wy; svy = W_.plank_w * wx;
        }
        if (cx - R < ax0 && ax0 - (cx - R) > pen) { hit = 2; pen = ax0 - (cx - R); nx = 1; ny = 0; svx = svy = 0; }
        if (cx + R > ax1 && cx + R - ax1 > pen) { hit = 2; pen = cx + R - ax1; nx = -1; ny = 0; svx = svy = 0; }
        if (cy - R < ay0 && ay0 - (cy - R) > pen) { hit = 3; pen = ay0 - (cy - R); nx = 0; ny = 1; svx = svy = 0; }
        if (cy + R > ay1 && cy + R - ay1 > pen) { hit = 3; pen = cy + R - ay1; nx = 0; ny = -1; svx = svy = 0; }
        if (!hit) break;
        if (hit == 3 && !b->i0) b->i0 = 30;      /* an edge with a vertical normal (1400bf630) */
        cx += nx * pen; cy += ny * pen;
        float rvx = b->vx - svx, rvy = b->vy - svy, vn = rvx * nx + rvy * ny;
        if (vn < 0) {
            float jn = (vn < -VTH ? -0.5f * vn : 0) - vn;
            b->vx += nx * jn; b->vy += ny * jn;
            float tx = -ny, ty = nx;              /* friction on the contact point (disc: I = m r^2 / 2) */
            float slip = (rvx * tx + rvy * ty) - b->f2 * R;
            float jt = -slip / 3, lim = MU * jn;
            if (jt > lim) jt = lim;
            if (jt < -lim) jt = -lim;
            b->vx += tx * jt; b->vy += ty * jt;
            b->f2 -= 2 * jt / R;
        }
    }
    b->x = cx - R; b->y = cy - R;
    int sw = find_kind(AK_PHYSICSSWITCH);
    if (sw >= 0 && !A[sw].i0 && overlaps(&A[sw], b->x, b->y, b->w, b->h + 4)) {
        A[sw].i0 = 1;
        world_play_sfx(SFX_SWITCH);
        reveal_hidden_keys();
    }
}


/* BreakoutBall (140054790 / 140054c10 / 140054f90). Each BreakoutPlayer row brings one, 120 above its feet, whether a
 * player joined on that row or not; it waits there with no velocity and no gravity. Every update its velocity is
 * normalised to 4 px times the multiplier (1, doubled by the special brick, at most 2). Map contacts reflect it
 * (v - 2(v.n)n); a brick (chips 30..34) becomes chip 1; chip 34 doubles every ball and turns the other 34s into 31s.
 * Hitting a non-brick from above (normal y = 1, not chip 2 or 23..25) starts the 180-update death: no velocity, no
 * contacts, the first ten updates grow by 1.05^(11 - phase) and fade, then it is gone. No new ball comes in the
 * co-op stage (the respawn callback is only set for the battle teams). A player (mass 100 against the ball's 1) sets
 * the normal speed to 2 vp.n - vb.n; two balls (equal mass) swap their normal speeds. "bound" plays at most every
 * 3 updates. */
#define BR_SPEED 4.0f
static void breakout_contact(Actor *b, float nx, float ny, float d1, float d2)
{
    float vn = 2 * d2 - d1;
    b->vx += nx * (vn - d1); b->vy += ny * (vn - d1);
    if (b->vx * b->vx + b->vy * b->vy <= 1.1920929e-07f) { b->vx = -nx; b->vy = -ny + 0.05f; }
    float l = sqrtf(b->vx * b->vx + b->vy * b->vy);
    b->vx *= BR_SPEED * b->f0 / l; b->vy *= BR_SPEED * b->f0 / l;
}

static void breakout_bound(Actor *b)
{
    if (b->i2 == 0 && b->vx * b->vx + b->vy * b->vy >= 0.01f) { world_play_sfx(SFX_BOUND); b->i2 = 3; }
}

/* the contact normal from the ball towards the other body, as Box2D's manifolds give it: the ball is a circle
 * (radius 12, 140054790), a cat a box. Against the box's face the normal is the face's; past a corner it points from
 * the corner to the ball's centre, so a cat's corner sends the ball off at an angle. Two balls: centre to centre. */
static int breakout_normal(const Actor *b, const Actor *o, float *nx, float *ny, float *pen)
{
    float r = b->w / 2, cx = b->x + r, cy = b->y + r;
    if (o->kind == AK_X_BRBALL) {
        float dx = o->x + o->w / 2 - cx, dy = o->y + o->h / 2 - cy, d = sqrtf(dx * dx + dy * dy), rr = r + o->w / 2;
        if (d >= rr || d <= 0) return 0;
        *nx = dx / d; *ny = dy / d; *pen = rr - d;
        return 1;
    }
    float qx = fmaxf(o->x, fminf(o->x + o->w, cx)), qy = fmaxf(o->y, fminf(o->y + o->h, cy));
    float dx = qx - cx, dy = qy - cy, d = sqrtf(dx * dx + dy * dy);
    if (d >= r) return 0;
    if (d > 1e-4f) { *nx = dx / d; *ny = dy / d; *pen = r - d; return 1; }
    float px = (r + o->w / 2) - fabsf(o->x + o->w / 2 - cx), py = (r + o->h / 2) - fabsf(o->y + o->h / 2 - cy);
    if (px < py) { *nx = o->x + o->w / 2 > cx ? 1.0f : -1.0f; *ny = 0; *pen = px; }
    else { *nx = 0; *ny = o->y + o->h / 2 > cy ? 1.0f : -1.0f; *pen = py; }
    return 1;
}

static void update_breakout_ball(int i)
{
    Actor *b = &A[i];
    if (b->i2) b->i2--;
    if (b->i0) {                                  /* dying */
        if (--b->i0 == 0) b->alive = 0;
        return;
    }
    float l = sqrtf(b->vx * b->vx + b->vy * b->vy);
    if (l > 0) { b->vx *= BR_SPEED * b->f0 / l; b->vy *= BR_SPEED * b->f0 / l; }
    for (int axis = 0; axis < 2 && !b->i0; axis++) {
        float d = axis ? b->vy : b->vx;
        if (d == 0) continue;
        float nx = b->x + (axis ? 0 : d), ny = b->y + (axis ? d : 0);
        int tx0 = (int)floorf(nx / TILE), tx1 = (int)floorf((nx + b->w - 0.01f) / TILE);
        int ty0 = (int)floorf(ny / TILE), ty1 = (int)floorf((ny + b->h - 0.01f) / TILE);
        int hit = 0, die = 0;
        for (int tx = tx0; tx <= tx1; tx++)
            for (int ty = ty0; ty <= ty1; ty++) {
                if (!map_solid(tx, ty)) continue;
                hit = 1;
                int in = tx >= 0 && tx < W_.W && ty >= 0 && ty < W_.H;
                int c = in ? W_.chip[tx * W_.H + ty] : 0;
                if (c >= MC_BR1 && c <= MC_BR5) {
                    if (c == MC_BR5) {
                        for (int k = 0; k < W_.na; k++)
                            if (A[k].alive && A[k].kind == AK_X_BRBALL) A[k].f0 = fminf(A[k].f0 * 2, 2.0f);
                        for (int k = 0; k < W_.W * W_.H; k++)
                            if (W_.chip[k] == MC_BR5) W_.chip[k] = MC_BR2;
                    }
                    W_.chip[tx * W_.H + ty] = MC_NON;
                    W_.solidmap[tx * W_.H + ty] = 0;
                    W_.map_dirty = 1;
                } else if (axis && d > 0 && c != MC_BLK && !(c >= MC_BWL && c <= MC_BWR))
                    die = 1;
            }
        if (!hit) { b->x = nx; b->y = ny; continue; }
        if (axis) b->vy = -b->vy; else b->vx = -b->vx;
        breakout_bound(b);
        if (die) { b->i0 = 180; b->vx = b->vy = 0; }
    }
    if (b->i0) return;
    for (int p = 0; p < W_.na; p++) {
        Actor *o = &A[p];
        int ball = o->kind == AK_X_BRBALL && p > i && !o->i0;
        if (!o->alive || o->hidden || (!is_player(p) && !ball)) continue;
        float nx, ny, pen;
        if (!breakout_normal(b, o, &nx, &ny, &pen)) continue;
        float d1 = b->vx * nx + b->vy * ny, d2 = o->vx * nx + o->vy * ny;
        if (d2 > d1) continue;                    /* parting */
        if (ball) {                               /* equal masses: the normal speeds swap */
            b->vx += nx * (d2 - d1); b->vy += ny * (d2 - d1);
            o->vx += nx * (d1 - d2); o->vy += ny * (d1 - d2);
            b->x -= nx * pen / 2; b->y -= ny * pen / 2; o->x += nx * pen / 2; o->y += ny * pen / 2;
        } else {
            breakout_contact(b, nx, ny, d1, d2);
            if (!rect_map(b->x - nx * pen, b->y - ny * pen, b->w, b->h)) { b->x -= nx * pen; b->y -= ny * pen; }
        }
        breakout_bound(b);
    }
}

/* ------------------------------------------------------------------ laser00: the bottle shoots balls at the jar
 * SideActionBallPitcher type 1 (1400a0e70 / 1400a1120): one ball at a time, the next one the update after the last
 * is gone; it comes out 20 along the bottle's direction (v[2] degrees clockwise from up), waits .5 s, then flies
 * straight on at the pitcher's speed (no gravity). SideActionLaserBall (1400b7360 / 1400b7880 / 1400b76e0): any
 * contact (a cat, the jar, a wall) pops it: "ball_hit", no collision, 30 updates (the first ten grow 1.05^(11-k)
 * and fade). It does not hurt the cats (it only messages its target, which laser00's pitcher does not set).
 * SideActionLaserKeyBox (1400be100 / 1400be020 / 1400bdfb0): a ball in the jar counts; the first two change its
 * picture and multiply the pitcher's speed by the factor for the player count (message 0x15); from the third the
 * jar fades out over 40 updates and lets its key out 30 above it. Message 0x25 (count back to 0, pitcher speed
 * back, 0x16) is never sent in this stage. */
static void laser_jar_hit(int j)
{
    Actor *J = &A[j];
    J->i0++;
    if (J->i0 < 3) {
        int p = find_kind(AK_LASERBALLPITCHER);
        if (p >= 0) A[p].f0 *= J->f0;
    }
    if (J->i0 > 2) {
        J->i2 = 40;
        if (J->i3 < 0) {
            int k = new_actor(AK_KEY);
            if (k >= 0) { make_key(&A[k], J->p[0], J->p[1] - 30); J->i3 = k; }
        } else if (A[J->i3].alive && A[J->i3].i0 < 0) {
            make_key(&A[J->i3], J->p[0], J->p[1] - 30);
        }
    }
}

static void update_laser_ball(int i)
{
    Actor *b = &A[i];
    if (b->i0 > 0) {                         /* popping */
        if (--b->i0 == 0) b->alive = 0;
        return;
    }
    if (b->f4 > 0) {                         /* waiting at the bottle's mouth */
        b->f4 -= DT;
        if (b->f4 > 0) return;
        b->f4 = 0;
        b->vx = b->f2; b->vy = b->f3;
    }
    int steps = (int)ceilf(fmaxf(fabsf(b->vx), fabsf(b->vy)) / 6);
    if (steps < 1) steps = 1;
    for (int s = 0; s < steps; s++) {
        b->x += b->vx / steps; b->y += b->vy / steps;
        int hit = -1;
        float nx, ny, depth;
        int tx0 = (int)floorf(b->x / TILE), tx1 = (int)floorf((b->x + b->w) / TILE);
        int ty0 = (int)floorf(b->y / TILE), ty1 = (int)floorf((b->y + b->h) / TILE);
        for (int tx = tx0; tx <= tx1 && hit == -1; tx++)
            for (int ty = ty0; ty <= ty1 && hit == -1; ty++)
                if (map_solid(tx, ty) && circle_contact(b, tx * TILE, ty * TILE, TILE, TILE, &nx, &ny, &depth)) hit = -2;
        for (int j = 0; j < W_.na && hit == -1; j++) {
            Actor *o = &A[j];
            if (j == i || !o->alive || o->hidden || o->dead_state) continue;
            if (!is_player(j) && !(o->solid && !o->oneway)) continue;
            if (circle_contact(b, o->x, o->y, o->w, o->h, &nx, &ny, &depth)) hit = j;
        }
        if (hit == -1) continue;
        b->i0 = 30;
        b->vx = b->vy = 0;
        world_play_sfx(SFX_BALL_HIT);
        if (hit >= 0 && A[hit].kind == AK_LASERKEYBOX) laser_jar_hit(hit);
        return;
    }
    if (b->x < -64 || b->x > W_.W * TILE + 64 || b->y > W_.H * TILE + 64) b->alive = 0;
}

static void update_laser_pitchers(void)
{
    for (int i = 0; i < W_.na; i++) {
        Actor *p = &A[i];
        if (p->kind == AK_LASERKEYBOX && p->alive && p->i2 > 0 && --p->i2 == 0) p->alive = 0;
        if (p->kind != AK_LASERBALLPITCHER || !p->alive) continue;
        if (p->i1) { p->i1 = 0; continue; }
        if (p->i0 < 0) {
            float ang = p->p[2] * 0.017453292519943295f, dx = sinf(ang), dy = -cosf(ang);
            if (fabsf(dx) < 0.000001f) dx = 0;
            if (fabsf(dy) < 0.000001f) dy = 0;
            int k = spawn_ball(AK_X_LASER, p->p[0] + dx * 20, p->p[1] + dy * 20, 0, 0, N_BALL_RADIUS);
            if (k >= 0) { A[k].f2 = dx * p->f0; A[k].f3 = dy * p->f0; A[k].f4 = N_BALL_WAIT; }
            p->i0 = k;
        } else if (!A[p->i0].alive || A[p->i0].kind != AK_X_LASER) {
            p->i0 = -1;
        }
    }
}

static void update_balls(void)
{
    /* One live shot per native pitcher; its numeric table is speed, not time. */
    for(int i=0;i<W_.na;i++) {
        Actor *p=&A[i];
        if(p->kind!=AK_BOUNDBALLPITCHER || !p->alive || W_.balls_in>=W_.balls_need) continue;
        if(p->i1) { p->i1=0; continue; }
        if(p->i0>=0 && A[p->i0].alive) continue;
        float angle=p->p[2]*0.017453292519943295f,dx=sinf(angle),dy=-cosf(angle);
        if(fabsf(dx)<0.000001f) dx=0;
        if(fabsf(dy)<0.000001f) dy=0;
        int k=spawn_ball(AK_X_BALL,p->p[0]+dx*20,p->p[1]+dy*20,dx*p->f0,dy*p->f0,N_BALL_RADIUS);
        p->i0=k;
        if(k>=0) { A[k].f4=N_BALL_WAIT; world_play_sfx(SFX_SHOOT); }
    }
    update_laser_pitchers();
    /* the seesaw */
    int ss = find_kind(AK_SEESAWPARENT);
    if (ss >= 0) {
        /* PhysicsBallPitcher (1400a0e70): one ball at a time, the next as soon as the last is gone; it points at
         * v[2] degrees from up (180: down), 20 out of the muzzle, speed v[2 + players - 1] * 0.1 handed to Box2D
         * as px/s (1401475a0 * 0.01 m) */
        int bp = find_kind(AK_PHYSICSBALLPITCHER);
        if (bp >= 0) {
            Actor *pt = &A[bp];
            int live = 0;
            for (int k = 0; k < W_.na; k++) if (A[k].alive && A[k].kind == AK_X_BALL) live = 1;
            if (!pt->i1) pt->i1 = 1;                 /* the first update is skipped (0x3ec) */
            else if (!live) {
                float ang = pt->p[2] * 3.14159265f / 180;   /* (0,-1) turned clockwise (1400f5590) */
                float dx = sinf(ang), dy = -cosf(ang);
                float sp = pt->p[2 + W_.nplayers - 1] * 0.1f / 60;
                int k = spawn_ball(AK_X_BALL, pt->p[0] + dx * 20, pt->p[1] + dy * 20, dx * sp, dy * sp, 12);
                if (k >= 0) A[k].i1 = 1;             /* a Box2D ball (PhysicsBall) */
            }
        }
    }
    int brick_left = -1;
    for (int i = 0; i < W_.na; i++)          /* a jar that took its ball: 30 updates, then gone (1400bd810) */
        if (A[i].alive && A[i].kind == AK_BALLBOX && A[i].i1 > 0 && --A[i].i1 == 0) A[i].alive = 0;
    for (int i = 0; i < W_.na; i++) {
        Actor *b = &A[i];
        if (!b->alive || b->kind < AK_X_BALL || b->kind == AK_X_PAN) continue;
        b->t += DT;
        if (b->kind == AK_X_LASER) { update_laser_ball(i); continue; }
        if(b->f4>0) { b->f4-=DT; if(b->f4>0) continue; b->hidden=0; }
        if (b->kind == AK_X_BALL && b->i1) { update_physics_ball(i); continue; }
        if (b->kind == AK_X_BALL) { update_bound_ball(i); continue; }
        if (b->kind == AK_X_BRBALL) update_breakout_ball(i);
    }
    /* breakout: every brick gone frees the key */
    if (find_kind(AK_BREAKOUTKEY) >= 0 || stage_is("stage_breakout00")) {
        brick_left = 0;
        for (int k = 0; k < W_.W * W_.H; k++)
            if (W_.chip[k] >= MC_BR1 && W_.chip[k] <= MC_BR5) brick_left++;
        if (!brick_left)                 /* 1401915f0(chips 30..35) == 0: the key shows (no sound) */
            for (int i = 0; i < W_.na; i++)
                if (A[i].kind == AK_KEY && A[i].i3) { A[i].i3 = 0; A[i].hidden = 0; }
    }
}

/* Safety net: a body left inside a solid (a lift or wall pushing it, a bridge growing back) is moved out along the
 * shallower axis when that spot is free. Otherwise contacts would treat the overlap as open space and let the two
 * pass into each other. */
static void depenetrate(void)
{
    for (int i = 0; i < W_.na; i++) {
        Actor *a = &A[i];
        if (!a->alive || !a->body || a->hidden || a->dead_state || !a->solid) continue;
        for (int pass = 0; pass < 2; pass++) {
            float bx = 0, by = 0, bw = 0, bh = 0;
            int j = blocker(i, a->x, a->y, a->w, a->h, -1);
            if (j == -1) break;
            if (j >= 0) {
                if (A[j].oneway) break;
                bx = A[j].x; by = A[j].y; bw = A[j].w; bh = A[j].h;
            } else {                         /* the map: the first solid tile it overlaps */
                int found = 0;
                for (int tx = (int)floorf((a->x + SKIN) / TILE); !found && tx <= (int)floorf((a->x + a->w - SKIN) / TILE); tx++)
                    for (int ty = (int)floorf((a->y + SKIN) / TILE); !found && ty <= (int)floorf((a->y + a->h - SKIN) / TILE); ty++)
                        if (map_solid(tx, ty)) { bx = tx * TILE; by = ty * TILE; bw = bh = TILE; found = 1; }
                if (!found) break;
            }
            float left = a->x + a->w - bx, right = bx + bw - a->x, up = a->y + a->h - by, down = by + bh - a->y;
            float best = fminf(fminf(left, right), fminf(up, down));
            if (best > 24) break;            /* deeply inside: leave it (crushed), do not teleport */
            float nx = a->x, ny = a->y;
            if (best == up) ny -= up;
            else if (best == left) nx -= left;
            else if (best == right) nx += right;
            else ny += down;
            if (blocker(i, nx, ny, a->w, a->h, j >= 0 ? j : -1) != -1) break;
            a->x = nx; a->y = ny;
        }
    }
}

static int body_cmp(const void *x, const void *y)
{
    const Actor *a = &A[*(const int *)x], *b = &A[*(const int *)y];
    float ba = a->y + a->h, bb = b->y + b->h;
    if (ba != bb) return ba > bb ? -1 : 1;
    return (is_player((int)(a - A)) ? 1 : 0) - (is_player((int)(b - A)) ? 1 : 0);
}

void world_update(void)
{
    W_.nsfx = 0;
    W_.frame++;
    if (W_.cleared || W_.finished) {
        W_.clear_t++;
        return;
    }
    if (W_.battle_phase > 0) {
        update_battle();
        return;
    }
    W_.time += DT;
    if (W_.pz.active || W_.def->type == 2) {
        puzzle_update();
        if (W_.pz.done && W_.pz.active) {
            W_.pz.active = 0;
            if (W_.pz.endless) { W_.finished = 1; world_play_sfx(SFX_POWERDOWN); return; }
            if (W_.pz.failed) { W_.retry = 1; return; }
            if (W_.def->type == 2) { W_.cleared = 1; world_play_sfx(SFX_CLEAR); return; }
            reveal_hidden_keys();
        }
        if (W_.def->type == 2) return;
    }
    /* RetryTimer (1400cad70): counts down until the clear; under 10 s "select" on every whole second; at 0 "blip",
     * message 3 to everyone (the cats die, so the stage starts again) and "TIME UP" slides in */
    if (W_.retry_left > 0 && !W_.cleared) {
        float was = W_.retry_left;
        W_.retry_left = fmaxf(0, W_.retry_left - DT);
        if (W_.retry_left < 10 && (int)(was - 0.01f) != (int)(W_.retry_left - 0.01f)) world_play_sfx(SFX_SELECT);
        if (W_.retry_left <= 1.1920929e-7f) {
            W_.retry_left = 0;
            W_.timeup_t = 0;
            world_play_sfx(SFX_BLIP);
            for (int p = 0; p < W_.na; p++)
                if (is_player(p) && A[p].alive && !A[p].dead_state && !A[p].hidden) kill_player(p);
        }
    } else if (W_.timeup_t >= 0) W_.timeup_t += DT;
    for (int i = 0; i < W_.na; i++) {
        A[i].mdx = A[i].mdy = 0;
        if (A[i].alive && !A[i].body)
            update_kinematic(i);
    }
    int order[MAX_ACTORS], n = 0;
    for (int i = 0; i < W_.na; i++)
        if (A[i].alive && A[i].body && !A[i].hidden)
            order[n++] = i;
    qsort(order, n, sizeof order[0], body_cmp);
    for (int k = 0; k < n; k++)
        update_body(order[k]);
    update_rope();
    update_enemies();
    update_balls();
    update_items();
    update_stopwatch();
    update_traffic_light();
    update_roulette();
    update_battle();
    depenetrate();
    for (int i = 0; i < W_.na; i++)          /* the majority cat's input, for next update's presses */
        if (A[i].kind == AK_MAJORITYPLAYER) A[i].i3 = (int)player_in(&A[i]);
    /* tall stages: the camera follows the players' average height */
    if (W_.H * TILE > 760) {
        float sum = 0;
        int c = 0;
        for (int p = 0; p < W_.na; p++)
            if (is_player(p) && !A[p].hidden) { sum += A[p].y; c++; }
        if (c) {
            float want = sum / c - 360;
            float maxy = W_.H * TILE - 720;
            if (want < 0) want = 0;
            if (want > maxy) want = maxy;
            W_.cam_y += (want - W_.cam_y) * 0.1f;
        }
    }
}

