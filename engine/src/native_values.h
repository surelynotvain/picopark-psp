/* Private Classic executable measurements. Rectangles are relative to the
 * source actor origin, never the trimmed sprite. See docs/native-fidelity.md. */
#ifndef PP_NATIVE_VALUES_H
#define PP_NATIVE_VALUES_H
#define N_GRAVITY 0.65f       /* 140215f6c */
#define N_JUMP 5.1f           /* 1400d25d0 */
#define N_WALK 3.0f           /* 1400d0c80, 1400d2640 */
#define N_FALL_LIMIT 19.5f    /* 14021d5f0 */
#define N_AIR_DAMPING 0.98f   /* 14021e088, disabled-control motion only */
#define N_COYOTE 0.07f        /* 3d8f5c29 in 1400d8f40 */
#define N_ROPE_PULL 0.2f      /* 140b3f184 */
#define N_ROPE_WEIGHT 0.5f    /* 1400a8130 */
#define N_ROPE_Y_LIMIT 20.15f /* 140217e18 */
#define N_BALL_RADIUS 12.0f   /* 1400153c0, 1400158b0 */
#define N_BALL_MASS 50.0f     /* 14009fae0 */
#define N_PLAYER_MASS 100.0f  /* 1400d0c80 */
#define N_BALL_RESTITUTION 1.2f /* 140216864 */
#define N_BALL_WAIT 0.5f      /* 1400a0e70 */
typedef struct { float x, y, w, h; } NativeRect;
static const NativeRect N_PLAYER = {-16,-47,32,46};   /* 14021d600 */
static const NativeRect N_GOAL = {-24,-32,48,32};     /* 14021a540 */
static const NativeRect N_KEY = {-16,-28,32,56};      /* 14021d100 */
static const NativeRect N_COIN = {-11,-19,22,38};     /* 14021a190 */
static const NativeRect N_SPRING = {-16,-34,32,34};   /* 14021cfa0 */
static const NativeRect N_LIFT = {-92,67,194,18};     /* 14021ce10 */
static const NativeRect N_UPDOWN = {-59,-9,118,18};   /* 140219170 */
static const NativeRect N_CATERPILLAR = {-24,-13,48,26}; /* 14021dab0 */
static const NativeRect N_SPIKY = {-28,-22,56,48};    /* 14021dc00 */
static const NativeRect N_BLINK = {1,1,30,30};        /* 140216150 */
static const NativeRect N_JAR = {-22,-62,44,60};      /* 140215aa0 */
#endif
