/* PICO PARK Classic Edition for PSP: two players sharing the controls.
 * P1 blue: square/circle, triangle jump/enter, cross down.
 * P2 red: d-pad, up jump/enter. START pauses. SELECT (held) shows the VCPE performance overlay.
 * Vain's C Portable Engine 5.6: the boot load sits behind the standard VCPE loading screen. Every stage is resident
 * (217 KB of textures and the sound effects, read at boot), so a stage switch reads nothing and needs no loader. */
#include <pspkernel.h>
#include <pspctrl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "vcpe.h"
#include "vcpe_input.h"
#include "vcpe_load.h"
#include "vcpe_mem.h"
#include "vcpe_hud.h"
#include "pp.h"

PSP_MODULE_INFO("PICO PARK", PSP_MODULE_USER, 0, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);

#define GAME_VERSION "0.12 (two players)"
#define FAIL_TITLE "PICO PARK could not start"
#define SAME_BUILD "Copy EBOOT.PBP, GAME.PAK and MUSIC.PAK again, all three from the same download."
#define VOICES 12

/* start-up and status lines: on stdout (the emulator log) and in PICOPARK.LOG next to the EBOOT, where the
 * engine's own lines (loader, fatal errors) land too */
static void logmsg(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("%s\n", buf);
    vcpe_log("%s", buf);
}

/* raw PSP buttons this frame, as our bits */
enum { B_UP = 1, B_DOWN = 2, B_LEFT = 4, B_RIGHT = 8, B_CROSS = 16, B_CIRCLE = 32, B_SQUARE = 64, B_TRIANGLE = 128,
       B_START = 256, B_SELECT = 512, B_L = 1024, B_R = 2048 };
static unsigned held, pressed;

enum { ST_TITLE, ST_SELECT, ST_PLAY, ST_PAUSE, ST_CLEAR };
static int state = ST_TITLE, stage_sel = 0, pause_sel = 0;
static float st_t;

/* ------------------------------------------------------------------ save */
typedef struct { uint32_t magic; uint8_t cleared[32]; uint32_t best[32]; uint32_t score[32]; } Save;
static Save save;

static void save_load(void)
{
    /* Retain previous two-controller progress; discard the removed mode's slot. */
    typedef struct { uint32_t magic; uint8_t cleared[2][32]; uint32_t best[2][32]; } LegacySave;
    char p[300];
    vcpe_path(p, sizeof p, "SAVE.DAT");
    memset(&save, 0, sizeof save);
    FILE *f = fopen(p, "rb");
    if (f) {
        uint32_t magic = 0;
        fread(&magic, sizeof magic, 1, f);
        rewind(f);
        if (magic == 0x32504B50u) {
            if (fread(&save, 1, sizeof save, f) != sizeof save)
                memset(&save, 0, sizeof save);
        } else if (magic == 0x31504B50u) {
            LegacySave previous;
            if (fread(&previous, 1, sizeof previous, f) == sizeof previous) {
                memcpy(save.cleared, previous.cleared[1], sizeof save.cleared);
                memcpy(save.best, previous.best[1], sizeof save.best);
            }
        }
        fclose(f);
    }
    save.magic = 0x32504B50u;
}

static void save_write(void)
{
    if (vcpe_autotest)
        return;
    char p[300];
    vcpe_path(p, sizeof p, "SAVE.DAT");
    FILE *f = fopen(p, "wb");
    if (f) {
        fwrite(&save, 1, sizeof save, f);
        fclose(f);
    }
}

/* ------------------------------------------------------------------ sound */
/* Jingles (stage clear, fanfares, the whistle, death, failure) play instead of the music, like the original's:
 * the music is muted while one sounds and fades back in afterwards. Gameplay blips play over it. */
#define JINGLE_VOICE (VOICES - 1)
static int next_voice;
static float mus_level = 1.0f;          /* 0 muted .. 1 full */

static int is_jingle(int id)
{
    return id == SFX_CLEAR || id == SFX_FANF01 || id == SFX_FANF02 || id == SFX_WHISTLE || id == SFX_WIN ||
           id == SFX_HIT || id == SFX_POWERDOWN;
}

static void sfx(int id)
{
    if (id < 0 || id >= NUM_SFX) return;
    if (is_jingle(id)) {                 /* its own voice, so the mute lasts exactly as long as it does */
        vcpe_voice_start(JINGLE_VOICE, id, 1.0f, 0);
        mus_level = 0;
        vcpe_music_scale(0, 256);
        return;
    }
    for (int k = 0; k < JINGLE_VOICE; k++) {
        int v = (next_voice + k) % JINGLE_VOICE;
        if (!vcpe_voice_active(v)) {
            vcpe_voice_start(v, id, 1.0f, 0);
            next_voice = v + 1;
            return;
        }
    }
    vcpe_voice_start(next_voice % JINGLE_VOICE, id, 1.0f, 0);
    next_voice++;
}

static void music_duck_update(float dt)
{
    float want = vcpe_voice_active(JINGLE_VOICE) ? 0.0f : 1.0f;
    if (want <= 0) mus_level = 0;
    else if (mus_level < 1) mus_level = fminf(1, mus_level + dt / 0.35f);   /* quick fade back in */
    vcpe_music_scale((int)(mus_level * 256 + 0.5f), 256);
}

static void music(int track)
{
    if (vcpe_music_current() != track) {
        vcpe_music_stop_now();
        vcpe_music_play(track);
    }
}

/* ------------------------------------------------------------------ input */
static unsigned btn_from(const char *s)
{
    static const struct { const char *n; unsigned b; } m[] = {{"up", B_UP}, {"down", B_DOWN}, {"left", B_LEFT},
        {"right", B_RIGHT}, {"ok", B_CROSS}, {"x", B_CROSS}, {"back", B_CIRCLE}, {"o", B_CIRCLE}, {"sq", B_SQUARE},
        {"tr", B_TRIANGLE}, {"start", B_START}, {"select", B_SELECT}};
    unsigned b = 0;
    char buf[32];
    snprintf(buf, sizeof buf, "%s", s);
    for (char *t = strtok(buf, "+"); t; t = strtok(0, "+"))
        for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++)
            if (!strcmp(t, m[i].n)) b |= m[i].b;
    return b;
}

static int test_stage = -1;
static int test_command(const char *cmd, const char *arg, int num, int num2, const char *line, unsigned *h)
{
    (void)num; (void)num2; (void)line; (void)h;
    if (!strcmp(cmd, "players")) {
        if (atoi(arg) != PLAYER_COUNT) printf("[pp] only two-player play is supported\n");
        return VCPE_CMD_NEXT;
    }
    if (!strcmp(cmd, "stage")) { test_stage = atoi(arg); return VCPE_CMD_NEXT; }
    if (!strcmp(cmd, "where")) {
        for (int p = 0; p < W_.nplayers; p++) {
            int i = W_.players[p];
            if (i >= 0) printf("[pp] p%d %.1f %.1f ground %d hidden %d\n", p, W_.a[i].x + W_.a[i].w / 2, W_.a[i].y + W_.a[i].h, W_.a[i].ground, W_.a[i].hidden);
        }
        printf("[pp] door %d entered %d cleared %d t %.2f\n", W_.door_open, W_.entered, W_.cleared, W_.time);
        return VCPE_CMD_NEXT;
    }
    return VCPE_CMD_UNKNOWN;
}

static void read_input(void)
{
    static unsigned prev;
    unsigned h = 0;
    if (vcpe_autotest) {
        vcpe_test_step(&h);
    } else {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned b = pad.Buttons;
        if (b & PSP_CTRL_UP) h |= B_UP;
        if (b & PSP_CTRL_DOWN) h |= B_DOWN;
        if (b & PSP_CTRL_LEFT) h |= B_LEFT;
        if (b & PSP_CTRL_RIGHT) h |= B_RIGHT;
        if (b & PSP_CTRL_CROSS) h |= B_CROSS;
        if (b & PSP_CTRL_CIRCLE) h |= B_CIRCLE;
        if (b & PSP_CTRL_SQUARE) h |= B_SQUARE;
        if (b & PSP_CTRL_TRIANGLE) h |= B_TRIANGLE;
        if (b & PSP_CTRL_START) h |= B_START;
        if (b & PSP_CTRL_SELECT) h |= B_SELECT;
        if (b & PSP_CTRL_LTRIGGER) h |= B_L;
        if (b & PSP_CTRL_RTRIGGER) h |= B_R;
        /* the stick controls player 2 too (with a dead zone) */
        if (pad.Lx < 128 - 80) h |= B_LEFT;
        if (pad.Lx > 128 + 80) h |= B_RIGHT;
        if (pad.Ly < 128 - 90) h |= B_UP;
        if (pad.Ly > 128 + 90) h |= B_DOWN;
    }
    pressed = h & ~prev;
    held = prev = h;
}

/* the PSP's buttons -> each player's controls */
static VcpeInput inputs[MAX_PLAYERS];

static void sample_players(void)
{
    unsigned in[MAX_PLAYERS] = {0, 0};
    /* P1 (blue): square / circle, triangle jumps, cross down; P2 (red): the d-pad, up jumps */
    if (held & B_SQUARE) in[0] |= IN_LEFT;
    if (held & B_CIRCLE) in[0] |= IN_RIGHT;
    if (held & B_TRIANGLE) in[0] |= IN_JUMP | IN_UP;
    if (held & B_CROSS) in[0] |= IN_DOWN;
    if (held & B_LEFT) in[1] |= IN_LEFT;
    if (held & B_RIGHT) in[1] |= IN_RIGHT;
    if (held & B_UP) in[1] |= IN_JUMP | IN_UP;
    if (held & B_DOWN) in[1] |= IN_DOWN;
    for (int p = 0; p < MAX_PLAYERS; p++)
        vcpe_input_sample(&inputs[p], in[p]);
}

static void map_players(void)
{
    for (int p = 0; p < MAX_PLAYERS; p++) {
        g_input[p] = inputs[p].held;
        g_pressed[p] = vcpe_input_pressed(&inputs[p]);
    }
}

static void reset_inputs(void)
{
    for (int p = 0; p < MAX_PLAYERS; p++)
        vcpe_input_reset(&inputs[p], inputs[p].held);
}

/* ------------------------------------------------------------------ flow */
static void start_stage(int s)
{
    if (!W_.retry) world_reset_checkpoints();
    stage_sel = s;
    world_load(s);
    W_.best_score = save.score[s];
    reset_inputs();
    state = ST_PLAY;
    st_t = 0;
    music(MUS_BGM);
}

static void clear_done(void)
{
    int s = W_.index;
    uint32_t t = (uint32_t)(W_.time * 100);
    if (W_.def->kind == 2) {
        if ((uint32_t)W_.pz.score > save.score[s]) save.score[s] = W_.pz.score;
    } else {
        save.cleared[s] = 1;
        if (W_.def->kind == 0 && (!save.best[s] || t < save.best[s])) save.best[s] = t;
    }
    save_write();
}

/* ------------------------------------------------------------------ screens */
#define ORANGE 0xFF4D86FFu
#define CREAM  0xFFA5D8FFu
#define WHITE  0xFFFFFFFFu
#define BG     0xFFFFFFFFu
#define GREY   0xFF9A9A9Au
#define DARK   0xFF404040u

#ifndef PP_ALT
static void draw_logo(float y)
{
    /* P I C O   P A R K (the atlas letters) */
    static const int xs[8] = {0, 30, 45, 75, 119, 149, 179, 209};
    float x0 = 240 - 128;
    for (int i = 0; i < 8; i++)
        spr_draw(SPR_LOGO0 + i, x0 + xs[i] * 1.0f, y, 0, WHITE);
}

static void draw_title(void)
{
    vcpe_fill(0, 0, 480, 272, BG);
    draw_logo(70);
    if (((int)(st_t * 2)) % 2 == 0)
        text_draw_c(240, 170, "PRESS START", ORANGE, 1.0f);
    text_draw_c(240, 192, "TWO PLAYERS", ORANGE, 1.0f);
    text_draw_c(240, 208, "P1: SQUARE / CIRCLE   TRIANGLE JUMP", DARK, 0.75f);
    text_draw_c(240, 222, "P2: D-PAD   UP JUMP", DARK, 0.75f);
    text_draw_c(240, 254, "PSP DEMAKE " GAME_VERSION, GREY, 0.65f);
    /* a cat walks along the bottom */
    float x = fmodf(st_t * 60, 560) - 40;
    spr_draw(SPR_CAT0_0 + 1 + ((int)(st_t * 10)) % 4, x, 236, 0, WHITE);
    spr_draw(SPR_CAT0_0 + NUM_CAT_FRAMES + 1 + ((int)(st_t * 10 + 2)) % 4, x - 30, 236, 0, WHITE);
}

static void draw_select(void)
{
    vcpe_fill(0, 0, 480, 272, BG);
    char b[64];
    snprintf(b, sizeof b, "2 PLAYERS");
    text_draw(12, 8, b, ORANGE, 1.0f);
    text_draw_c(240, 8, "STAGE SELECT", DARK, 1.0f);
    for (int s = 0; s < NUM_STAGES; s++) {       /* the original's thumbnails (seq_setting.lua) */
        int col = s % 6, row = s / 6;
        float x = 18 + col * 76, y = 26 + row * 53;
        uint32_t edge = s == stage_sel ? ORANGE : 0xFF9CC2E0u;
        vcpe_fill(x, y, 72, 52, edge);
        vcpe_fill(x + 2, y + 2, 68, 48, s == stage_sel ? CREAM : WHITE);
        spr_draw(SPR_ICON0 + s, x + 2, y + 2, 0, WHITE);
        if (g_stages[s].kind == 0) snprintf(b, sizeof b, "%d", s + 1);
        else snprintf(b, sizeof b, "%s", g_stages[s].kind == 1 ? "VS" : "EX");
        text_draw_c(x + 61, y + 4, b, s == stage_sel ? ORANGE : DARK, 1.0f);
        if (save.cleared[s])
            spr_draw(SPR_CROWN, x + 61, y + 44, 0, WHITE);
    }
    text_draw_c(240, 240, stage_title(stage_sel), ORANGE, 1.1f);
    if (g_stages[stage_sel].kind == 2) {
        snprintf(b, sizeof b, "BEST SCORE %u", (unsigned)save.score[stage_sel]);
        text_draw_c(240, 254, b, DARK, 0.9f);
    } else if (save.best[stage_sel]) {
        uint32_t t = save.best[stage_sel];
        snprintf(b, sizeof b, "BEST %02u:%02u.%02u", (unsigned)(t / 6000), (unsigned)(t / 100 % 60), (unsigned)(t % 100));
        text_draw_c(240, 254, b, DARK, 0.9f);
    }
}

#endif

static void draw_pause(void)
{
    vcpe_fill(0, 0, 480, 272, 0x80FFFFFF);
    vcpe_fill(140, 80, 200, 110, ORANGE);
    vcpe_fill(143, 83, 194, 104, WHITE);
    static const char *const opts[3] = {"CONTINUE", "RETRY", "STAGE SELECT"};
    for (int i = 0; i < 3; i++)
        text_draw_c(240, 96 + i * 28, opts[i], i == pause_sel ? ORANGE : GREY, 1.3f);
}

static void draw_clear(void)
{
    /* like the original: an orange "CLEAR" slides in from the left and settles in the middle of the room */
    float u = st_t / 0.45f;
    if (u > 1) u = 1;
    u = 1 - (1 - u) * (1 - u) * (1 - u);
    float x = 75 + (240 - 75) * u;
    uint32_t alpha = (uint32_t)(255 * (u < 0.3f ? u / 0.3f : 1)) << 24;
    spr_draw(W_.finished ? SPR_TXT_GAMEOVER : SPR_TXT_CLEAR, floorf(x + 0.5f), 145, 0, alpha | 0x004D86FFu);
    if (W_.finished) {
        char b[32];
        snprintf(b, sizeof b, "SCORE %d", W_.pz.score);
        text_draw_c(240, 152, b, (alpha & 0xFF000000u) | 0x004D86FFu, 1.0f);
    }
}

#ifdef PP_ALT
/* ------------------------------------------------------------------ demo build (-DPP_ALT)
 * Levels 1 and 2 behind placeholder menus. Debug rewind: the stage is snapshotted every second of game time;
 * hold L and press R to step back. TODO: ring buffer (the snapshots are never freed yet). */
#define ALT_STAGES 2
#ifndef SNAP_EVERY
#define SNAP_EVERY 60                   /* updates between rewind snapshots (one a second) */
#endif
static int alt_sel, show_fps, fps_frames, fps_shown, upd_us;
static SceInt64 fps_t0;
static World **snaps;
static int nsnaps, snap_cap, snap_ticks;

static void draw_title_alt(void)
{
    vcpe_fill(0, 0, 480, 272, 0xFF000000u);
    text_draw(8, 8, "START", WHITE, 1.0f);
}

static void draw_select_alt(void)
{
    static const char *const items[ALT_STAGES] = {"LEVEL 1", "LEVEL 2"};
    vcpe_fill(0, 0, 480, 272, 0xFF000000u);
    for (int i = 0; i < ALT_STAGES; i++) {
        if (i == alt_sel) vcpe_fill(9, 11 + i * 16, 5, 6, WHITE);     /* the cursor (the font has no '>') */
        text_draw(20, 8 + i * 16, items[i], i == alt_sel ? WHITE : GREY, 1.0f);
    }
}

static void out_of_memory(void)
{
    vcpe_audio_shutdown();
    vcpe_gfx_shutdown();
    vcpe_fatal("PICO PARK stopped", "You ran out of memory.\n\nVersion: " GAME_VERSION);
}

static void snapshot(void)
{
    if (nsnaps == snap_cap) {
        int cap = snap_cap ? snap_cap * 2 : 64;
        World **n = realloc(snaps, cap * sizeof *n);
        if (!n) out_of_memory();
        snaps = n;
        snap_cap = cap;
    }
    World *w = malloc(sizeof *w);
    if (!w) out_of_memory();
    memcpy(w, &W_, sizeof *w);
    snaps[nsnaps++] = w;
}

static void rewind_one(void)
{
    for (int k = nsnaps - 1; k >= 0; k--)
        if (snaps[k]->def == W_.def && snaps[k]->index == W_.index) {
            uint8_t *solid = W_.solidmap;
            memcpy(&W_, snaps[k], sizeof W_);
            W_.solidmap = solid;
            for (int t = 0; t < W_.W * W_.H; t++)        /* bricks may have broken since */
                solid[t] = W_.chip[t] != MC_NON;
            W_.map_dirty = 1;
            nsnaps = k;                                   /* TODO: free the ones after it */
            return;
        }
}

static void draw_fps(void)              /* hold SELECT: frame rate and frame time */
{
    char t[48];
    snprintf(t, sizeof t, "%2d FPS  %4.1f ms", fps_shown, vcpe_stat_frame_us / 1000.0f);
    vcpe_fill(2, 2, 200, 14, 0xA0000000);
    vcpe_font_draw(&g_font, 5, 3, t, -1, 0xFF00FF00, 1.0f);
}
#endif

/* ------------------------------------------------------------------ start-up checks */
/* MUSIC.PAK has no header: it must be there and have the size this EBOOT was built with (tools/pack.py) */
static void check_music(void)
{
    char p[300], msg[400];
    vcpe_require_file("MUSIC.PAK", FAIL_TITLE, SAME_BUILD);
    vcpe_path(p, sizeof p, "MUSIC.PAK");
    SceUID fd = sceIoOpen(p, PSP_O_RDONLY, 0);
    int size = fd >= 0 ? sceIoLseek32(fd, 0, PSP_SEEK_END) : -1;
    if (fd >= 0)
        sceIoClose(fd);
    if (size != (int)MUSIC_SIZE) {
        snprintf(msg, sizeof msg, "MUSIC.PAK does not match this EBOOT.PBP: it has %d bytes, this version needs %u "
                 "(an incomplete copy, or a file from another version).\n\n" SAME_BUILD, size, (unsigned)MUSIC_SIZE);
        vcpe_fatal(FAIL_TITLE, msg);
    }
}

/* boot: GAME.PAK (checked against this build), all sprite pages and sound effects, behind the standard VCPE loading
 * screen with its startup animation. It appears only if the load takes longer than the engine's 150 ms. */
static void boot_load(void)
{
    char p[300];
    vcpe_loading_boot_anim(1);
    vcpe_loading_begin(g_bundles[0].size + SFX_SIZE);
    int st = vcpe_step_begin("Checking GAME.PAK and MUSIC.PAK");
    vcpe_pak_open_checked("GAME.PAK", FAIL_TITLE, "PPPK", PAK_SIZE, PAK_STAMP);
    check_music();
    vcpe_step_end(st, 1);
    if (vcpe_bundle_load(0) < 0) {
        snprintf(p, sizeof p, "The pictures in GAME.PAK could not be read (free memory: %d KB). The memory stick may "
                 "have read errors, or a plugin may be using memory: try again with plugins off.", vcpe_heap_kb());
        vcpe_fatal(FAIL_TITLE, p);
    }
    st = vcpe_step_begin("Loading %d sound effects", NUM_SFX);
    vcpe_path(p, sizeof p, "MUSIC.PAK");
    vcpe_audio_init(p, VOICES, SFX_OFF, SFX_SIZE, g_sfx, NUM_SFX, g_music);
    vcpe_sfx_gain(256);
    vcpe_music_gain(200);
    vcpe_step_end(st, 1);
    save_load();
    vcpe_loading_end();
    vcpe_loading_boot_anim(0);
}

/* ------------------------------------------------------------------ main */
int main(int argc, char *argv[])
{
    vcpe_sys_init(argc, argv);
    int small = vcpe_mem_32mb();   /* measure the heap before anything is allocated */
    vcpe_log_open("PICOPARK.LOG");
    static const VcpeTestHooks hooks = {btn_from, test_command, 0, 0, 0};
    vcpe_test_load(&hooks);        /* before the boot load: test runs show its loading screen and snap it */
    logmsg("[pp] PICO PARK PSP %s, VCPE %s, %s, heap %d KB", GAME_VERSION, VCPE_VERSION,
           small ? "32 MB (PSP-1000)" : "64 MB", vcpe_heap_kb());
    vcpe_gfx_tables(g_pages, g_bundles, 1);
    vcpe_gfx_init();
    vcpe_gfx_pipeline(1);          /* the GE draws a frame while the next one updates */
    vcpe_gfx_batch(1);             /* consecutive fills and quads go out as one draw */
    if (vcpe_autotest)
        vcpe_loading_show_after(0);
    boot_load();
    if (vcpe_autotest) {
        char mr[200];
        vcpe_mem_report(mr, sizeof mr, "boot");
        logmsg("[pp] boot loaded, loading screen frames %d, %s", vcpe_loading_shown(), mr);
        if (vcpe_loading_shown())
            vcpe_test_snap("BOOT");
        vcpe_loading_show_after(150);
    }
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    music(MUS_BGM);
    SceInt64 last = sceKernelGetSystemTimeWide();
    float acc = 0;
    int frame = 0;
    while (vcpe_running) {
        read_input();
        sample_players();
        SceInt64 now = sceKernelGetSystemTimeWide();
        float dt = vcpe_autotest ? 1.0f / 60 : (now - last) / 1000000.0f;
        if (dt > 0.1f) dt = 0.1f;
        last = now;
        st_t += dt;
        vcpe_perf_update_begin();
        music_duck_update(dt);
        if (test_stage >= 0) { start_stage(test_stage); test_stage = -1; }

        switch (state) {
        case ST_TITLE:
            if (pressed & (B_START | B_CROSS)) { sfx(SFX_START); state = ST_SELECT; st_t = 0; }
            break;
#ifdef PP_ALT
        case ST_SELECT:
            if (pressed & B_UP) alt_sel = (alt_sel + ALT_STAGES - 1) % ALT_STAGES;
            if (pressed & B_DOWN) alt_sel = (alt_sel + 1) % ALT_STAGES;
            if (pressed & (B_CROSS | B_START)) { sfx(SFX_START); start_stage(alt_sel); acc = 0; }
            if (pressed & B_CIRCLE) state = ST_TITLE;
            break;
#else
        case ST_SELECT:
            if (pressed & B_LEFT && stage_sel > 0) { stage_sel--; sfx(SFX_SELECT); }
            if (pressed & B_RIGHT && stage_sel < NUM_STAGES - 1) { stage_sel++; sfx(SFX_SELECT); }
            if (pressed & B_UP && stage_sel >= 6) { stage_sel -= 6; sfx(SFX_SELECT); }
            if (pressed & B_DOWN && stage_sel + 6 < NUM_STAGES) { stage_sel += 6; sfx(SFX_SELECT); }
            if (pressed & (B_CROSS | B_START)) { sfx(SFX_START); start_stage(stage_sel); acc = 0; }
            if (pressed & B_CIRCLE) state = ST_TITLE;
            break;
#endif
        case ST_PLAY:
            if (pressed & B_START) { state = ST_PAUSE; pause_sel = 0; sfx(SFX_SELECT06); break; }
#ifdef PP_ALT
            if ((held & B_L) && (pressed & B_R)) rewind_one();
#endif
            acc += dt;
            if (acc > 0.1f) acc = 0.1f;
            while (acc >= 1.0f / 60) {      /* the stage runs at 60 updates a second whatever the frame rate */
                acc -= 1.0f / 60;
                map_players();
#ifdef PP_ALT
                SceInt64 u0 = sceKernelGetSystemTimeWide();
#endif
                world_update();
#ifdef PP_ALT
                upd_us = (int)(sceKernelGetSystemTimeWide() - u0);
#endif
#ifdef PP_ALT
                if (++snap_ticks >= SNAP_EVERY) { snap_ticks = 0; snapshot(); }
#endif
                for (int i = 0; i < W_.nsfx; i++) sfx(W_.sfx_req[i]);
                pressed &= ~(B_UP | B_TRIANGLE | B_CROSS | B_CIRCLE | B_SQUARE | B_L | B_R);   /* consumed by the first update */
            }
            if (W_.retry) { start_stage(W_.index); break; }      /* the coin stage's countdown ran out */
            if ((W_.cleared || W_.finished) && W_.clear_t > 40) { clear_done(); state = ST_CLEAR; st_t = 0; }
            break;
        case ST_PAUSE:
            if (pressed & (B_UP)) { pause_sel = (pause_sel + 2) % 3; sfx(SFX_SELECT); }
            if (pressed & (B_DOWN)) { pause_sel = (pause_sel + 1) % 3; sfx(SFX_SELECT); }
            if (pressed & (B_START | B_CIRCLE)) { reset_inputs(); state = ST_PLAY; }
            if (pressed & B_CROSS) {
                if (pause_sel == 0) { reset_inputs(); state = ST_PLAY; }
                if (pause_sel == 1) start_stage(W_.index);
                if (pause_sel == 2) state = ST_SELECT;
            }
            break;
        case ST_CLEAR:
            W_.clear_t++;
            if (st_t > 1.0f && (pressed & (B_CROSS | B_START | B_UP | B_TRIANGLE))) {
                if (W_.finished) start_stage(W_.index);
#ifdef PP_ALT
                else if (W_.index + 1 < ALT_STAGES) { stage_sel = W_.index + 1; start_stage(stage_sel); }
#else
                else if (W_.index + 1 < NUM_STAGES) { stage_sel = W_.index + 1; start_stage(stage_sel); }
#endif
                else state = ST_SELECT;
            }
            break;
        }
        vcpe_perf_update_end();

        vcpe_gfx_begin(0xFF000000);
        vcpe_filter(0);   /* linear, as the sprites are drawn in the original: the loading screen and the SELECT
                           * overlay leave the GE on nearest, and the engine only forgets its cached filter */
        switch (state) {
#ifdef PP_ALT
        case ST_TITLE: draw_title_alt(); break;
        case ST_SELECT: draw_select_alt(); break;
#else
        case ST_TITLE: draw_title(); break;
        case ST_SELECT: draw_select(); break;
#endif
        case ST_PLAY: world_draw(); break;
        case ST_PAUSE: world_draw(); draw_pause(); break;
        case ST_CLEAR: world_draw(); draw_clear(); break;
        }
#ifdef PP_ALT
        show_fps = (held & B_SELECT) != 0;
        if (show_fps) draw_fps();
#else
        if (held & B_SELECT)
            vcpe_hud_perf();   /* hold SELECT: frame rate, update and draw times, free memory (read off real hardware) */
#endif
        vcpe_gfx_end();
#ifdef PP_ALT
        fps_frames++;
        if (now - fps_t0 >= 1000000) {
            fps_shown = fps_frames; fps_frames = 0; fps_t0 = now;
            if (vcpe_autotest) printf("[pp] fps %d frame %.1f ms update %.1f ms snaps %d\n", fps_shown, vcpe_stat_frame_us / 1000.0f, upd_us / 1000.0f, nsnaps);
        }
#endif
        if (vcpe_autotest && ++frame % 60 == 0 && (state == ST_PLAY || state == ST_CLEAR)) {
            printf("[pp] f%d stage %d t %.1f door %d entered %d cleared %d finished %d score %d", frame, W_.index, W_.time, W_.door_open, W_.entered, W_.cleared, W_.finished, W_.pz.score);
            for (int q = 0; q < W_.nplayers; q++) {
                int i = W_.players[q];
                if (i >= 0) printf(" p%d(%.0f,%.0f%s)", q, W_.a[i].x + W_.a[i].w / 2, W_.a[i].y + W_.a[i].h, W_.a[i].hidden ? " in" : "");
            }
            printf("\n");
        }
        if (vcpe_autotest && frame % 600 == 0) {
            char pl[200];
            vcpe_perf_line(pl, sizeof pl);
            logmsg("[pp] perf f%d %s", frame, pl);
        }
        vcpe_test_frame_end();
    }
    vcpe_audio_shutdown();
    vcpe_gfx_shutdown();
    vcpe_log_close();
    sceKernelExitGame();
    return 0;
}
