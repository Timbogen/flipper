// Flipper: 1-bit pixel-art pinball.
//
// Internal resolution is 200x533, drawn into a 1-bit framebuffer and scaled by
// an integer factor to the display (x3 fills the 600x1600 bar display). Runs on a desktop for development and on a
// Raspberry Pi straight on the console (SDL2 KMS/DRM, no desktop needed).
//
//   flipper [--fullscreen] [--rotate 0|90|180|270] [--scale N] [--sound]
//           [--gpio] [--state-file PATH]
//
// Sound is off unless --sound is given. --gpio reads the arcade buttons from
// the Raspberry Pi's pins (build with `make GPIO=1`). --state-file writes
// "attract", "playing" or "over" to a file whenever that changes; the updater
// on the Pi uses it to restart only when nobody is playing.
//   flipper --selftest            run automated games without a window
//   flipper --screenshot out.bmp  render one frame to a file without a window

#include <SDL.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HAVE_GPIOD
#include <gpiod.h>
#endif

#define W 200
#define H 533
#define BALL_R 5.0
#define GRAVITY 520.0          // px/s^2
#define SUB_DT (1.0 / 480.0)   // fixed physics step
#define MAX_SPEED 1100.0
#define CX 93.0                // playfield centre line (lane sits right of it)
#define FLIP_R 3.5             // flipper half-thickness
#define FLIP_UP 26.0           // rad/s
#define FLIP_DOWN 16.0
#define PI 3.14159265358979323846

// Button numbers, used for a USB gamepad and for the Pi's GPIO pins.
enum { PAD_LEFT = 0, PAD_RIGHT = 1, PAD_START = 2, PAD_LAUNCH = 3, PAD_COUNT };

// The launch button charges while held; launch strength is how long it was held.
#define LAUNCH_CHARGE_TIME 0.9   // seconds of holding for full strength

static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double rad(double d) { return d * PI / 180.0; }
static double mir(double x) { return 2 * CX - x; }

// ---------------------------------------------------------------------------
// 1-bit framebuffer
// ---------------------------------------------------------------------------
static uint8_t buf[W * H];
static int shake_x;

static void pset(double fx, double fy, int c) {
    int x = (int)lround(fx) + shake_x, y = (int)lround(fy);
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    buf[y * W + x] = (uint8_t)c;
}
static void line(double fx0, double fy0, double fx1, double fy1, int c) {
    int x0 = (int)lround(fx0), y0 = (int)lround(fy0), x1 = (int)lround(fx1), y1 = (int)lround(fy1);
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        pset(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void rect(double x, double y, int w, int h, int c) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) pset(x + i, y + j, c);
}
static void frame(double x, double y, int w, int h, int c) {
    line(x, y, x + w - 1, y, c); line(x, y + h - 1, x + w - 1, y + h - 1, c);
    line(x, y, x, y + h - 1, c); line(x + w - 1, y, x + w - 1, y + h - 1, c);
}
static void disc(double fcx, double fcy, int r, int c) {
    int cx = (int)lround(fcx), cy = (int)lround(fcy);
    double r2 = r * r + r * 0.8;
    for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++)
        if (i * i + j * j <= r2) pset(cx + i, cy + j, c);
}
static void ring(double fcx, double fcy, int r, int c) {
    int cx = (int)lround(fcx), cy = (int)lround(fcy);
    double o2 = r * r + r * 0.8, i2 = (r - 1) * (r - 1) + (r - 1) * 0.8;
    for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) {
        int d = i * i + j * j;
        if (d <= o2 && d > i2) pset(cx + i, cy + j, c);
    }
}
static void capsule(double x1, double y1, double x2, double y2, double r, int c) {
    int minx = (int)floor(fmin(x1, x2) - r), maxx = (int)ceil(fmax(x1, x2) + r);
    int miny = (int)floor(fmin(y1, y2) - r), maxy = (int)ceil(fmax(y1, y2) + r);
    double dx = x2 - x1, dy = y2 - y1, l2 = dx * dx + dy * dy;
    if (l2 == 0) l2 = 1;
    for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
        double t = clampd(((x - x1) * dx + (y - y1) * dy) / l2, 0, 1);
        double ex = x - (x1 + dx * t), ey = y - (y1 + dy * t);
        if (ex * ex + ey * ey <= r * r) pset(x, y, c);
    }
}
static double tri_sign(double px, double py, double qx, double qy, double rx, double ry) {
    return (px - rx) * (qy - ry) - (qx - rx) * (py - ry);
}
static void dither_tri(double ax, double ay, double bx, double by, double cx, double cy) {
    int minx = (int)floor(fmin(ax, fmin(bx, cx))), maxx = (int)ceil(fmax(ax, fmax(bx, cx)));
    int miny = (int)floor(fmin(ay, fmin(by, cy))), maxy = (int)ceil(fmax(ay, fmax(by, cy)));
    for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
        if ((x + y) & 1) continue;
        double d1 = tri_sign(x, y, ax, ay, bx, by), d2 = tri_sign(x, y, bx, by, cx, cy), d3 = tri_sign(x, y, cx, cy, ax, ay);
        bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (!(neg && pos)) pset(x, y, 1);
    }
}

// 3x5 bitmap font
static const char *glyph(char ch) {
    static const char *letters[26] = {
        "010101111101101", "110101110101110", "011100100100011", "110101101101110", "111100110100111",
        "111100110100100", "011100101101011", "101101111101101", "111010010010111", "001001001101010",
        "101101110101101", "100100100100111", "101111111101101", "110101101101101", "010101101101010",
        "110101110100100", "010101101110011", "110101110101101", "011100010001110", "111010010010010",
        "101101101101111", "101101101101010", "101101111111101", "101101010101101", "101101010010010",
        "111001010100111" };
    static const char *digits[10] = {
        "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
        "111100111001111", "111100111101111", "111001001001001", "111101111101111", "111101111001111" };
    if (ch >= 'A' && ch <= 'Z') return letters[ch - 'A'];
    if (ch >= '0' && ch <= '9') return digits[ch - '0'];
    if (ch == '-') return "000000111000000";
    if (ch == '!') return "010010010000010";
    return NULL;
}
static void text(const char *s, double x, double y, int sc, int c) {
    for (; *s; s++, x += 4 * sc) {
        const char *g = glyph(*s);
        if (!g) continue;
        for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++)
            if (g[j * 3 + i] == '1') rect(x + i * sc, y + j * sc, sc, sc, c);
    }
}
static int text_w(const char *s, int sc) { return (int)strlen(s) * 4 * sc - sc; }
static void text_c(const char *s, double y, int sc, double cx) { text(s, lround(cx - text_w(s, sc) / 2.0), y, sc, 1); }

// ---------------------------------------------------------------------------
// Sound: synthesized square-wave bleeps, no assets
// ---------------------------------------------------------------------------
#define RATE 44100
#define VOICES 16
enum { SQUARE, SAW };
typedef struct { bool active; double f0, f1, dur, vol, t, phase; int type; } Voice;
static Voice voices[VOICES];
static SDL_AudioDeviceID audio_dev;

static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    Sint16 *out = (Sint16 *)stream;
    int n = len / 2;
    for (int i = 0; i < n; i++) {
        double s = 0;
        for (int k = 0; k < VOICES; k++) {
            Voice *v = &voices[k];
            if (!v->active) continue;
            v->t += 1.0 / RATE;
            if (v->t < 0) continue;            // still in its start delay
            double p = v->t / v->dur;
            if (p >= 1) { v->active = false; continue; }
            v->phase += v->f0 * pow(v->f1 / v->f0, p) / RATE;
            v->phase -= floor(v->phase);
            double wave = v->type == SQUARE ? (v->phase < 0.5 ? 1.0 : -1.0) : 2 * v->phase - 1;
            s += wave * v->vol * pow(0.001 / v->vol, p);
        }
        out[i] = (Sint16)(clampd(s, -1, 1) * 30000);
    }
}
static void tone(double f0, double f1, double dur, double vol, int type, double delay) {
    if (!audio_dev) return;
    SDL_LockAudioDevice(audio_dev);
    for (int k = 0; k < VOICES; k++) if (!voices[k].active) {
        voices[k] = (Voice){ true, f0, f1 < 1 ? 1 : f1, dur, vol, -delay, 0, type };
        break;
    }
    SDL_UnlockAudioDevice(audio_dev);
}
static void sfx_flip(void)   { tone(160, 50, 0.05, 0.14, SQUARE, 0); }
static void sfx_bumper(void) { tone(880, 220, 0.09, 0.12, SQUARE, 0); }
static void sfx_sling(void)  { tone(520, 140, 0.06, 0.12, SQUARE, 0); }
static void sfx_target(void) { tone(660, 660, 0.05, 0.12, SQUARE, 0); tone(990, 990, 0.07, 0.12, SQUARE, 0.05); }
static void sfx_bank(void)   { const double f[] = { 523, 659, 784, 1047 }; for (int i = 0; i < 4; i++) tone(f[i], f[i], 0.09, 0.12, SQUARE, i * 0.08); }
static void sfx_launch(double p) { tone(120, 300 + 700 * p, 0.18, 0.12, SQUARE, 0); }
static void sfx_drain(void)  { tone(400, 50, 0.6, 0.14, SQUARE, 0); }
static void sfx_tick(void)   { tone(900, 500, 0.012, 0.03, SQUARE, 0); }
static void sfx_start(void)  { const double f[] = { 392, 523, 784 }; for (int i = 0; i < 3; i++) tone(f[i], f[i], 0.1, 0.12, SQUARE, i * 0.1); }
static void sfx_tilt(void)   { tone(110, 70, 0.7, 0.16, SAW, 0); }
static void sfx_nudge(void)  { tone(90, 60, 0.05, 0.1, SQUARE, 0); }

// ---------------------------------------------------------------------------
// Table
// ---------------------------------------------------------------------------
typedef struct { double x1, y1, x2, y2, e, kick, flash; bool on; int target; } Seg;
typedef struct { bool lit; int bank, seg; } Target;
typedef struct { int t[3]; double flash; } Bank;
typedef struct { double x, y; int r; double flash; } Bumper;
typedef struct { double px, py, len, rest, act, angle, w; bool pressed; } Flipper;

#define MAX_SEGS 128
static Seg segs[MAX_SEGS];
static int nsegs, gate, sling[2];
static Target targets[6];
static Bank banks[2];
static Bumper bumpers[3] = { { 65, 215, 11, 0 }, { 121, 215, 11, 0 }, { 93, 261, 11, 0 } };
// Rollover lanes under the arch: guide posts at these x positions, lane i lies
// between guide i and i+1. Lit lanes move with the flippers (lane change).
#define LANE_Y 150.0
static const double lane_guide[4] = { 40, 75, 111, 146 };
static bool lanes[3];
static double lanes_flash;
static Flipper flippers[2];
static struct { double x, y, vx, vy; bool active; } ball;

static int seg(double x1, double y1, double x2, double y2, double e, double kick) {
    segs[nsegs] = (Seg){ x1, y1, x2, y2, e, kick, 0, true, -1 };
    return nsegs++;
}
// A segment plus its mirror image; returns the index of the left one (the mirror is +1).
static int seg_m(double x1, double y1, double x2, double y2, double kick) {
    int i = seg(x1, y1, x2, y2, 0.4, kick);
    seg(mir(x1), y1, mir(x2), y2, 0.4, kick);
    return i;
}
static void build_table(void) {
    // top arch from the left wall over to the outer lane wall
    const int n = 28;
    for (int i = 0; i < n; i++) {
        double a = PI + PI * i / n, b = PI + PI * (i + 1) / n;
        seg(100 + 96 * cos(a), 110 + 82 * sin(a), 100 + 96 * cos(b), 110 + 82 * sin(b), 0.3, 0);
    }
    seg(4, 110, 4, 120, 0.4, 0);
    seg_m(4, 120, 4, 395, 0);                          // side walls (right one separates the lane)
    seg_m(4, 395, 15, 417, 0); seg_m(15, 417, 4, 425, 0); // deflectors above the outlanes
    seg_m(4, 425, 4, 533, 0);
    seg(196, 110, 196, 533, 0.4, 0);                   // outer lane wall
    seg(182, 516, 196, 516, 0.2, 0);                   // lane floor (plunger tip)
    gate = seg(182, 120, 196, 108, 0.4, 0);            // one-way gate, closes after launch
    segs[gate].on = false;
    for (int i = 0; i < 4; i++) seg(lane_guide[i], LANE_Y - 14, lane_guide[i], LANE_Y + 12, 0.4, 0); // rollover guides
    seg_m(19, 435, 19, 467, 0); seg_m(19, 467, 57, 483, 0); // inlane guides
    seg_m(35, 417, 35, 457, 0); seg_m(35, 457, 56, 469, 0); // slingshot backs
    sling[0] = seg_m(35, 417, 56, 469, 260); sling[1] = sling[0] + 1;
    seg_m(4, 315, 9, 325, 0); seg_m(9, 369, 4, 379, 0); // ramps so the ball cannot rest on a target bank
    for (int k = 0; k < 3; k++) {
        double y = 325 + 16 * k;
        int s = seg_m(9, y, 9, y + 12, 0);
        for (int side = 0; side < 2; side++) {
            int t = side * 3 + k;
            targets[t] = (Target){ false, side, s + side };
            segs[s + side].target = t;
            banks[side].t[k] = t;
        }
    }
    flippers[0] = (Flipper){ 56, 487, 28, rad(28), rad(-28), rad(28), 0, false };
    flippers[1] = (Flipper){ mir(56), 487, 28, rad(152), rad(208), rad(152), 0, false };
}

// ---------------------------------------------------------------------------
// Game state
// ---------------------------------------------------------------------------
enum { ATTRACT, PLAYING, OVER };
static struct {
    int state, score, hi, ball_no, mult;
    bool tilt;
    double nudges[3]; int n_nudges;
    double shake, msg_t, time;
    char msg[24];
} game;
static bool persist_hi = true;

static char *hi_path(void) {
    static char path[1024];
    char *dir = SDL_GetPrefPath("flipper", "flipper");
    if (!dir) return NULL;
    snprintf(path, sizeof path, "%shighscore", dir);
    SDL_free(dir);
    return path;
}
static void load_hi(void) {
    char *p = hi_path(); FILE *f = p ? fopen(p, "r") : NULL;
    if (f) { if (fscanf(f, "%d", &game.hi) != 1) game.hi = 0; fclose(f); }
}
static void save_hi(void) {
    if (!persist_hi) return;
    char *p = hi_path(); FILE *f = p ? fopen(p, "w") : NULL;
    if (f) { fprintf(f, "%d\n", game.hi); fclose(f); }
}

static void say(const char *msg, double t) { snprintf(game.msg, sizeof game.msg, "%s", msg); game.msg_t = t; }
static void add_score(int n) { game.score += n * game.mult; }

static void new_ball(void) {
    ball.x = 189; ball.y = 510; ball.vx = ball.vy = 0; ball.active = true;
    segs[gate].on = false; game.tilt = false; game.n_nudges = 0;
}
static void start_game(void) {
    game.state = PLAYING; game.score = 0; game.ball_no = 1; game.mult = 1;
    for (int b = 0; b < 2; b++) banks[b].flash = 0;
    for (int t = 0; t < 6; t++) targets[t].lit = false;
    for (int i = 0; i < 3; i++) lanes[i] = false;
    new_ball(); say("BALL 1", 1.5); sfx_start();
}
static void ball_lost(void) {
    ball.active = false; sfx_drain();
    if (game.ball_no >= 3) {
        game.state = OVER; game.time = 0;
        if (game.score > game.hi) { game.hi = game.score; save_hi(); }
    } else {
        char m[24];
        game.ball_no++; new_ball();
        snprintf(m, sizeof m, "BALL %d", game.ball_no); say(m, 1.5);
    }
}
static bool in_lane(void) { return ball.active && ball.x > 182 && ball.y > 499 && fabs(ball.vy) < 40; }

static void launch(double strength) {
    if (game.state != PLAYING || !in_lane()) return;
    strength = clampd(strength, 0.05, 1);
    ball.vy = -(350 + 750 * strength);
    sfx_launch(strength);
}
static void nudge(int dir) {
    if (game.state != PLAYING || game.tilt || !ball.active) return;
    ball.vx += dir * 70; ball.vy -= 40;
    game.shake = 0.12; sfx_nudge();
    int n = 0;                                   // keep only nudges from the last 2.5 s
    for (int i = 0; i < game.n_nudges; i++)
        if (game.time - game.nudges[i] < 2.5) game.nudges[n++] = game.nudges[i];
    game.nudges[n++] = game.time; game.n_nudges = n;
    if (n >= 3) { game.tilt = true; game.n_nudges = 0; say("TILT", 2.5); sfx_tilt(); }
}
static void press_start(void) {
    if (game.state == ATTRACT || (game.state == OVER && game.time > 1)) start_game();
}
// Ball rolled through rollover lane i
static void on_lane(int i) {
    if (lanes_flash > 0) return;
    if (lanes[i]) { add_score(100); sfx_tick(); return; }
    lanes[i] = true; add_score(1000); sfx_target();
    if (lanes[0] && lanes[1] && lanes[2]) {
        char m[24];
        add_score(10000);
        if (game.mult < 9) game.mult++;
        lanes_flash = 0.9;
        for (int k = 0; k < 3; k++) lanes[k] = false;
        snprintf(m, sizeof m, "LANES X%d", game.mult); say(m, 1.5); sfx_bank();
    }
}
// Flipper buttons shift the lit lanes, so the player can aim for the dark one
static void lane_change(int dir) {
    if (game.state != PLAYING) return;
    bool l[3] = { lanes[0], lanes[1], lanes[2] };
    for (int i = 0; i < 3; i++) lanes[i] = l[(i - dir + 3) % 3];
}
static void on_target(int ti) {
    Target *t = &targets[ti]; Bank *b = &banks[t->bank];
    if (b->flash > 0) return;
    if (t->lit) { add_score(50); sfx_tick(); return; }
    t->lit = true; add_score(500); sfx_target();
    if (targets[b->t[0]].lit && targets[b->t[1]].lit && targets[b->t[2]].lit) {
        char m[24];
        add_score(5000);
        if (game.mult < 9) game.mult++;
        b->flash = 0.9;
        for (int k = 0; k < 3; k++) targets[b->t[k]].lit = false;
        snprintf(m, sizeof m, "BONUS X%d", game.mult); say(m, 1.5); sfx_bank();
    }
}

// ---------------------------------------------------------------------------
// Physics
// ---------------------------------------------------------------------------
static void hit_seg(Seg *s) {
    double dx = s->x2 - s->x1, dy = s->y2 - s->y1;
    double t = clampd(((ball.x - s->x1) * dx + (ball.y - s->y1) * dy) / (dx * dx + dy * dy), 0, 1);
    double nx = ball.x - (s->x1 + dx * t), ny = ball.y - (s->y1 + dy * t);
    double d2 = nx * nx + ny * ny;
    if (d2 >= BALL_R * BALL_R || d2 == 0) return;
    double d = sqrt(d2); nx /= d; ny /= d;
    ball.x += nx * (BALL_R - d); ball.y += ny * (BALL_R - d);
    double vn = ball.vx * nx + ball.vy * ny;
    if (vn >= 0) return;
    double e = vn > -25 ? 0 : s->e;
    ball.vx -= (1 + e) * vn * nx; ball.vy -= (1 + e) * vn * ny;
    if (s->kick > 0 && vn < -40) {
        ball.vx += nx * s->kick; ball.vy += ny * s->kick;
        s->flash = 0.1; add_score(10); sfx_sling();
    } else if (s->target >= 0 && vn < -25) on_target(s->target);
    else if (vn < -220) sfx_tick();
}
static void hit_bumper(Bumper *b) {
    double nx = ball.x - b->x, ny = ball.y - b->y;
    double d2 = nx * nx + ny * ny, rr = BALL_R + b->r;
    if (d2 >= rr * rr || d2 == 0) return;
    double d = sqrt(d2); nx /= d; ny /= d;
    ball.x += nx * (rr - d); ball.y += ny * (rr - d);
    double vn = ball.vx * nx + ball.vy * ny;
    if (vn >= 0) return;
    ball.vx += (320 - vn) * nx; ball.vy += (320 - vn) * ny;
    b->flash = 0.1; add_score(100); sfx_bumper();
}
static void update_flipper(Flipper *f, double dt) {
    double target = f->pressed ? f->act : f->rest, diff = target - f->angle;
    if (diff == 0) { f->w = 0; return; }
    double speed = f->pressed ? FLIP_UP : FLIP_DOWN, dir = diff > 0 ? 1 : -1;
    if (fabs(diff) <= speed * dt) { f->angle = target; f->w = 0; }
    else { f->angle += dir * speed * dt; f->w = dir * speed; }
}
static void hit_flipper(Flipper *f) {
    double dx = cos(f->angle) * f->len, dy = sin(f->angle) * f->len;
    double t = clampd(((ball.x - f->px) * dx + (ball.y - f->py) * dy) / (f->len * f->len), 0, 1);
    double cx = f->px + dx * t, cy = f->py + dy * t;
    double nx = ball.x - cx, ny = ball.y - cy;
    double d2 = nx * nx + ny * ny, rr = BALL_R + FLIP_R;
    if (d2 >= rr * rr || d2 == 0) return;
    double d = sqrt(d2); nx /= d; ny /= d;
    ball.x += nx * (rr - d); ball.y += ny * (rr - d);
    double svx = -f->w * (cy - f->py), svy = f->w * (cx - f->px); // surface velocity at contact
    double vn = (ball.vx - svx) * nx + (ball.vy - svy) * ny;
    if (vn >= 0) return;
    double e = vn > -25 ? 0 : 0.4;
    ball.vx -= (1 + e) * vn * nx; ball.vy -= (1 + e) * vn * ny;
}
static void step(double dt) {
    for (int i = 0; i < 2; i++) update_flipper(&flippers[i], dt);
    if (!ball.active) return;
    double prev_y = ball.y;
    ball.vy += GRAVITY * dt;
    ball.x += ball.vx * dt; ball.y += ball.vy * dt;
    if (prev_y < LANE_Y && ball.y >= LANE_Y)
        for (int i = 0; i < 3; i++)
            if (ball.x > lane_guide[i] && ball.x < lane_guide[i + 1]) on_lane(i);
    for (int i = 0; i < nsegs; i++) if (segs[i].on) hit_seg(&segs[i]);
    for (int i = 0; i < 3; i++) hit_bumper(&bumpers[i]);
    for (int i = 0; i < 2; i++) hit_flipper(&flippers[i]);
    double sp = hypot(ball.vx, ball.vy);
    if (sp > MAX_SPEED) { ball.vx *= MAX_SPEED / sp; ball.vy *= MAX_SPEED / sp; }
    if (!segs[gate].on && ball.x < 172) segs[gate].on = true;
    if (ball.y > H + 12) ball_lost();
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------
static void render(double pull) {
    char s[32];
    memset(buf, 0, sizeof buf);
    shake_x = game.shake > 0 ? (((int)(game.time * 40)) % 2 ? 1 : -1) : 0;

    for (int i = 0; i < nsegs; i++) {
        Seg *g = &segs[i];
        if (!g->on || g->target >= 0) continue;
        line(g->x1, g->y1, g->x2, g->y2, 1);
        if (g->flash > 0) { line(g->x1 + 1, g->y1, g->x2 + 1, g->y2, 1); line(g->x1 - 1, g->y1, g->x2 - 1, g->y2, 1); }
    }
    dither_tri(35, 417, 35, 457, 56, 469);
    dither_tri(mir(35), 417, mir(35), 457, mir(56), 469);
    for (int i = 0; i < 3; i++) {                    // rollover lane lights
        double lx = (lane_guide[i] + lane_guide[i + 1]) / 2;
        bool blink = lanes_flash > 0 && ((int)(lanes_flash * 12)) % 2 == 0;
        if (lanes[i] || blink) disc(lx, LANE_Y, 3, 1); else ring(lx, LANE_Y, 3, 1);
    }

    for (int t = 0; t < 6; t++) {
        Bank *b = &banks[targets[t].bank]; Seg *g = &segs[targets[t].seg];
        bool blink = b->flash > 0 && ((int)(b->flash * 12)) % 2 == 0;
        if (targets[t].lit || blink) rect(g->x1 < CX ? 5 : g->x1, g->y1, 5, 13, 1);
        else line(g->x1, g->y1, g->x2, g->y2, 1);
    }
    for (int i = 0; i < 3; i++) {
        Bumper *b = &bumpers[i];
        ring(b->x, b->y, b->r, 1);
        disc(b->x, b->y, b->flash > 0 ? b->r : 3, 1);
    }
    for (int i = 0; i < 2; i++) {
        Flipper *f = &flippers[i];
        capsule(f->px, f->py, f->px + cos(f->angle) * f->len, f->py + sin(f->angle) * f->len, FLIP_R, 1);
        pset(f->px, f->py, 0);
    }

    int py = 518 + (int)lround(pull * 12);           // plunger
    rect(185, py, 9, 2, 1); rect(188, py + 2, 3, H - py - 2, 1);

    if (ball.active) { disc(ball.x, ball.y, (int)BALL_R, 1); pset(ball.x - 2, ball.y - 2, 0); }

    shake_x = 0;                                     // HUD does not shake
    snprintf(s, sizeof s, "%07d", game.score > 9999999 ? 9999999 : game.score);
    text_c(s, 6, 2, 100);
    if (game.state == PLAYING) {
        text("BALL", 6, 22, 1, 1);
        snprintf(s, sizeof s, "%d", game.ball_no); text(s, 10, 30, 2, 1);
        snprintf(s, sizeof s, "X%d", game.mult); text(s, 178, 26, 2, 1);
    }
    if (game.state == ATTRACT || game.state == OVER) {
        rect(20, 286, 146, 84, 0); frame(20, 286, 146, 84, 1); frame(22, 288, 142, 80, 1);
        if (game.state == ATTRACT) text_c("FLIPPER", 298, 4, CX);
        else {
            text_c("GAME OVER", 296, 2, CX);
            snprintf(s, sizeof s, "%07d", game.score); text_c(s, 312, 2, CX);
        }
        if (((int)(game.time * 2)) % 2 == 0) text_c("PRESS START", 332, 1, CX);
        snprintf(s, sizeof s, "HI %07d", game.hi); text_c(s, 350, 1, CX);
    } else if (game.msg_t > 0) {
        int w = text_w(game.msg, 2) + 12;
        rect(CX - w / 2.0, 312, w, 20, 0); frame(CX - w / 2.0, 312, w, 20, 1);
        text_c(game.msg, 317, 2, CX);
    }
}
static void to_pixels(Uint32 *px) {
    for (int i = 0; i < W * H; i++) px[i] = buf[i] ? 0xFFFFFFFFu : 0xFF000000u;
}

// ---------------------------------------------------------------------------
// Headless modes
// ---------------------------------------------------------------------------
// Plays automated games with a crude flipper policy and fails if a ball gets
// stuck or the simulation produces nonsense.
static int selftest(void) {
    const double strengths[] = { 0.55, 0.7, 0.85, 1.0, 0.6, 0.95, 0.75, 0.65 };
    int failures = 0;
    for (int g = 0; g < 8; g++) {
        start_game();
        int stuck = 0, max_stuck = 0, launches = 0;
        double lx = 0, ly = 0, t = 0;
        for (long i = 0; i < 600L * 480 && game.state == PLAYING; i++) {
            t = i / 480.0;
            if (ball.x > 182 && ball.y > 504 && fabs(ball.vy) < 5) { launch(strengths[g]); launches++; }
            bool pulse = (i % 200) < 90;
            flippers[0].pressed = pulse && ball.y > 469 && ball.x < CX && ball.x > 45;
            flippers[1].pressed = pulse && ball.y > 469 && ball.x >= CX && ball.x < mir(45);
            step(SUB_DT);
            if (i % 480 == 0) {
                stuck = (hypot(ball.x - lx, ball.y - ly) < 2 && ball.x < 182) ? stuck + 1 : 0;
                if (stuck > max_stuck) max_stuck = stuck;
                lx = ball.x; ly = ball.y;
            }
        }
        bool bad = max_stuck > 20 || game.state != OVER || !isfinite(ball.x) || !isfinite(ball.y) || launches < 3;
        printf("game %d: strength %.2f  score %6d  x%d  %3.0fs  launches %d  max_stuck %ds  %s\n",
               g + 1, strengths[g], game.score, game.mult, t, launches, max_stuck, bad ? "FAIL" : "ok");
        failures += bad;
    }
    printf(failures ? "SELFTEST FAILED (%d)\n" : "selftest passed\n", failures);
    return failures ? 1 : 0;
}
static int screenshot(const char *path) {
    static Uint32 px[W * H];
    start_game(); launch(0.8);
    for (int i = 0; i < 480 * 1.2; i++) step(SUB_DT);
    render(0); to_pixels(px);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(px, W, H, 32, W * 4, SDL_PIXELFORMAT_ARGB8888);
    if (!s || SDL_SaveBMP(s, path) != 0) { fprintf(stderr, "screenshot failed: %s\n", SDL_GetError()); return 1; }
    SDL_FreeSurface(s);
    return 0;
}

// ---------------------------------------------------------------------------
// Buttons on the Raspberry Pi's GPIO pins: each switch connects its pin to
// ground (pin 39), the pins have pull-ups, so pressed reads low.
// ---------------------------------------------------------------------------
#ifdef HAVE_GPIOD
static const unsigned int gpio_lines[PAD_COUNT] = {
    [PAD_LEFT] = 6,     // pin 31
    [PAD_RIGHT] = 13,   // pin 33
    [PAD_START] = 19,   // pin 35
    [PAD_LAUNCH] = 26,  // pin 37
};
static struct gpiod_line_request *gpio_req;

static bool gpio_open(void) {
    struct gpiod_chip *chip = gpiod_chip_open("/dev/gpiochip0");
    if (!chip) { perror("gpiochip0"); return false; }
    struct gpiod_line_settings *ls = gpiod_line_settings_new();
    struct gpiod_line_config *lc = gpiod_line_config_new();
    struct gpiod_request_config *rc = gpiod_request_config_new();
    if (ls && lc && rc) {
        gpiod_line_settings_set_direction(ls, GPIOD_LINE_DIRECTION_INPUT);
        gpiod_line_settings_set_bias(ls, GPIOD_LINE_BIAS_PULL_UP);
        gpiod_line_settings_set_active_low(ls, true);
        gpiod_line_config_add_line_settings(lc, gpio_lines, PAD_COUNT, ls);
        gpiod_request_config_set_consumer(rc, "flipper");
        gpio_req = gpiod_chip_request_lines(chip, rc, lc);
    }
    gpiod_request_config_free(rc);
    gpiod_line_config_free(lc);
    gpiod_line_settings_free(ls);
    gpiod_chip_close(chip);
    if (!gpio_req) perror("gpio request");
    return gpio_req != NULL;
}
static void gpio_read(bool *b) {
    enum gpiod_line_value v[PAD_COUNT];
    if (!gpio_req || gpiod_line_request_get_values(gpio_req, v) != 0) return;
    for (int i = 0; i < PAD_COUNT; i++) b[i] = b[i] || v[i] == GPIOD_LINE_VALUE_ACTIVE;
}
#endif

// Tells the updater whether someone is playing.
static const char *state_file;
static void write_state(void) {
    static int last = -1;
    if (!state_file || game.state == last) return;
    last = game.state;
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s.tmp", state_file);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fputs(game.state == PLAYING ? "playing\n" : game.state == OVER ? "over\n" : "attract\n", f);
    fclose(f);
    rename(tmp, state_file);
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(int argc, char **argv) {
    bool fullscreen = false, sound = false, use_gpio = false;
    int rotate = 0, scale = 2;
    build_table();

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--selftest")) { persist_hi = false; return selftest(); }
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) { persist_hi = false; return screenshot(argv[i + 1]); }
        else if (!strcmp(argv[i], "--fullscreen")) fullscreen = true;
        else if (!strcmp(argv[i], "--sound")) sound = true;
        else if (!strcmp(argv[i], "--gpio")) use_gpio = true;
        else if (!strcmp(argv[i], "--state-file") && i + 1 < argc) state_file = argv[++i];
        else if (!strcmp(argv[i], "--rotate") && i + 1 < argc) rotate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
        else { fprintf(stderr, "usage: %s [--fullscreen] [--rotate 0|90|180|270] [--scale N] [--sound] [--gpio] [--state-file PATH] | --selftest | --screenshot out.bmp\n", argv[0]); return 2; }
    }
    if (scale < 1) scale = 1;
    bool sideways = rotate == 90 || rotate == 270;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    int ww = (sideways ? H : W) * scale, wh = (sideways ? W : H) * scale;
    SDL_Window *win = SDL_CreateWindow("Flipper", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh,
                                       SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren && win) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "video setup: %s\n", SDL_GetError()); return 1; }
    if (fullscreen) SDL_ShowCursor(SDL_DISABLE);

    SDL_AudioSpec want = { 0 };
    want.freq = RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 512; want.callback = audio_cb;
    if (sound) {
        audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
        if (audio_dev) SDL_PauseAudioDevice(audio_dev, 0);
        else fprintf(stderr, "no audio: %s\n", SDL_GetError());
    }

#ifdef HAVE_GPIOD
    if (use_gpio && !gpio_open()) fprintf(stderr, "buttons on GPIO not available\n");
#else
    if (use_gpio) fprintf(stderr, "built without GPIO support (make GPIO=1)\n");
#endif

    load_hi();
    SDL_Joystick *joy = NULL;
    bool kb_left = false, kb_right = false, kb_launch = false, pad_prev[8] = { false };
    bool launch_was_held = false;
    double charge = 0;
    static Uint32 px[W * H];
    Uint64 last = SDL_GetPerformanceCounter();
    double acc = 0;

    for (bool running = true; running;) {
        Uint64 c = SDL_GetPerformanceCounter();
        double dt = (double)(c - last) / SDL_GetPerformanceFrequency();
        last = c;
        if (dt > 0.05) dt = 0.05;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            else if (ev.type == SDL_JOYDEVICEADDED && !joy) joy = SDL_JoystickOpen(ev.jdevice.which);
            else if (ev.type == SDL_JOYDEVICEREMOVED && joy && ev.jdevice.which == SDL_JoystickInstanceID(joy)) {
                SDL_JoystickClose(joy); joy = NULL;
            } else if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
                bool down = ev.type == SDL_KEYDOWN;
                if (down && ev.key.repeat) continue;
                switch (ev.key.keysym.scancode) {
                case SDL_SCANCODE_ESCAPE: if (down) running = false; break;
                case SDL_SCANCODE_LEFT: case SDL_SCANCODE_Z: case SDL_SCANCODE_LSHIFT: kb_left = down; break;
                case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_M: case SDL_SCANCODE_RSHIFT: kb_right = down; break;
                case SDL_SCANCODE_X: if (down) nudge(1); break;
                case SDL_SCANCODE_N: if (down) nudge(-1); break;
                case SDL_SCANCODE_RETURN: if (down) press_start(); break;
                case SDL_SCANCODE_SPACE: case SDL_SCANCODE_DOWN:
                    kb_launch = down; break;
                default: break;
                }
            }
        }

        // Arcade buttons: GPIO pins on the Pi, or a USB gamepad
        bool b[8] = { false };
        if (joy) {
            int nb = SDL_JoystickNumButtons(joy);
            for (int i = 0; i < 8 && i < nb; i++) b[i] = SDL_JoystickGetButton(joy, i);
        }
#ifdef HAVE_GPIOD
        gpio_read(b);
#endif
        bool pad_left = b[PAD_LEFT], pad_right = b[PAD_RIGHT], pad_launch = b[PAD_LAUNCH];
        if (b[PAD_START] && !pad_prev[PAD_START]) press_start();
        memcpy(pad_prev, b, sizeof b);

        // Launch button: charge while held, fire on release.
        bool launch_held = kb_launch || pad_launch;
        if (launch_held) charge = fmin(1, charge + dt / LAUNCH_CHARGE_TIME);
        else if (launch_was_held) { launch(charge); charge = 0; }
        launch_was_held = launch_held;

        bool l = !game.tilt && (kb_left || pad_left), r = !game.tilt && (kb_right || pad_right);
        if ((l && !flippers[0].pressed) || (r && !flippers[1].pressed)) sfx_flip();
        if (l && !flippers[0].pressed) lane_change(-1);
        if (r && !flippers[1].pressed) lane_change(1);
        flippers[0].pressed = l; flippers[1].pressed = r;

        for (acc += dt; acc >= SUB_DT; acc -= SUB_DT) step(SUB_DT);

        game.time += dt;
        game.msg_t = fmax(0, game.msg_t - dt);
        game.shake = fmax(0, game.shake - dt);
        for (int i = 0; i < 2; i++) segs[sling[i]].flash = fmax(0, segs[sling[i]].flash - dt);
        for (int i = 0; i < 3; i++) bumpers[i].flash = fmax(0, bumpers[i].flash - dt);
        for (int i = 0; i < 2; i++) banks[i].flash = fmax(0, banks[i].flash - dt);
        lanes_flash = fmax(0, lanes_flash - dt);

        write_state();
        render(charge);
        to_pixels(px);
        SDL_UpdateTexture(tex, NULL, px, W * 4);

        // Largest integer scale that fits, centred, optionally rotated for a sideways-mounted panel.
        int ow, oh;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        int s = sideways ? SDL_min(ow / H, oh / W) : SDL_min(ow / W, oh / H);
        if (s < 1) s = 1;
        SDL_Rect dst = { (ow - W * s) / 2, (oh - H * s) / 2, W * s, H * s };
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderCopyEx(ren, tex, NULL, &dst, rotate, NULL, SDL_FLIP_NONE);
        SDL_RenderPresent(ren);
    }

    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    SDL_Quit();
    return 0;
}
