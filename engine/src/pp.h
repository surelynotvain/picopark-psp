/* PICO PARK (Classic Edition) for the PSP, on Vain's C Portable Engine.
 * The stages are the original's (stage scripts, converted by tools/pack.py); the actors' behaviour is rebuilt here
 * with private native-code observations): world units are the original's 1280 x 720 screen, 60 updates a second. */
#ifndef PP_H
#define PP_H
#include <stdint.h>
#include "ppdata.h"

#define MAX_ACTORS 320
#define MAX_PLAYERS 2
#define PLAYER_COUNT 2
#define TILE 32

/* actors this port adds (not in the stage tables) */
enum { AK_X_BALL = AK_COUNT, AK_X_LASER, AK_X_BRBALL, AK_X_PAN };   /* AK_X_PAN: a pan of the seesaw's balance */

/* per-player input bits */
enum { IN_LEFT = 1, IN_RIGHT = 2, IN_JUMP = 4, IN_UP = 8, IN_DOWN = 16 };

typedef struct {
    uint8_t kind, alive, solid, body;   /* solid: blocks bodies; body: falls and is pushed (players, boxes) */
    uint8_t hidden, oneway;             /* hidden: not drawn and not colliding; oneway: only blocks from above */
    float x, y, w, h;                   /* box: top-left corner, size */
    float vx, vy;
    float mdx, mdy;                     /* moved this update (riders follow) */
    int jump_ticks, jump_owner, rope_pulled;
    float coyote;
    int dead_state;
    float dead_time;
    int ground;                         /* what it stands on: actor index, -2 the map, -1 nothing */
    float p[24];                        /* the stage's numbers for it */
    const char *sarg;                   /* its string parameters ("Gate", "LaserBallPitcher"...) */
    const char *arg;
    float t, f0, f1, f2, f3, f4;        /* state */
    int i0, i1, i2, i3;
    int ctl, ctl_max;                   /* players: input allowance (0x430 / 0x42c); 0 = no control (roulette) */
} Actor;

/* the falling-block puzzle (tetris01, switch_puzzle00, el_switch_puzzle00) */
#define PZ_W 15
#define PZ_H 18
typedef struct {
    int active, endless, done, failed;
    int cols;
    uint8_t cell[PZ_H][PZ_W];           /* 0 empty, 1 + colour */
    int piece[MAX_PLAYERS], next[MAX_PLAYERS], rot[MAX_PLAYERS], px[MAX_PLAYERS], py[MAX_PLAYERS];
    float fall_t[MAX_PLAYERS], move_t[MAX_PLAYERS], lock_t[MAX_PLAYERS];
    int lines, target, score;
    unsigned seed;
} Puzzle;

typedef struct {
    const StageDef *def;
    int index;
    Actor a[MAX_ACTORS];
    int na;
    int players[MAX_PLAYERS];           /* actor index of each player */
    int nplayers;
    uint8_t chip[64 * 64];              /* the map, x * H + y (bricks can break) */
    uint8_t *solidmap;                  /* 1 where the map is solid */
    int W, H;
    int map_dirty;                      /* the renderer rebuilds its map shapes */
    float time;                         /* the stage timer (s) */
    int cleared, finished, clear_t, entered;      /* entered: players inside the door */
    int door_open;
    float cam_y;                        /* tall stages */
    int frame;
    int retry;                          /* asks the game to restart the stage */
    float retry_left;                   /* coin stage countdown (s), < 0: none */
    float timeup_t;                     /* since the countdown ran out ("TIME UP" slides in), < 0: not yet */
    int coins_done;                     /* CoinObserver: every coin taken, the key was told to show */
    int light, light_dead;              /* traffic light: 0 green 1 yellow 2 red */
    float light_t;
    int balls_in, balls_need;           /* volleyball */
    float pitch_t;
    float plank[4][3];                  /* seesaw planks: pivot x, y, shape (SeesawParent first, then the Seesaws) */
    int nplank;
    float plank_w;                      /* the planks' angular velocity this update (rad per update) */
    float battle_left;                  /* battle stage countdown */
    int battle_phase;                   /* 0 play, 1 FINISH sweep, 2 line rise, 3 pause, 4 result window */
    float battle_t, battle_line_y, battle_target_y;
    int winner;                         /* >=0 player index, -2 draw */
    Puzzle pz;
    uint32_t best_score;
    int sfx_req[8], nsfx;               /* sounds to play this update */
} World;

extern World W_;
extern uint32_t g_input[MAX_PLAYERS];       /* held */
extern uint32_t g_pressed[MAX_PLAYERS];     /* pressed this update */

void world_load(int stage);
void world_reset_checkpoints(void);
void world_update(void);
void world_draw(void);
void world_play_sfx(int sfx);
const char *stage_title(int stage);
int stage_is(const char *name);
int world_plank(int k, float *x0, float *y0, float *x1, float *y1);   /* seesaw plank k's ends, 0: none */

/* puzzle.c */
void puzzle_start(int endless, int target);
void puzzle_update(void);
int puzzle_piece_cells(int p, int xy[4][2]);
int puzzle_preview_cells(int p, int xy[4][2]);
void puzzle_draw(float top);   /* render.c */

/* drawing helpers (render.c) */
void spr_draw(int spr, float sx, float sy, int flip, uint32_t color);
void spr_draw_world(int spr, float wx, float wy, int flip, uint32_t color);
float world_sx(float wx);
float world_sy(float wy);
void text_draw(float x, float y, const char *s, uint32_t color, float scale);
void text_draw_c(float cx, float y, const char *s, uint32_t color, float scale);
float text_width(const char *s, float scale);
#endif
