// Flipper: 1-bit pixel-art pinball, a racing game, Comb, Floe, Abyss, Glim, Kettle, Tump, Magpie, Plop and Umzug in colour.
//
// VOID renders at 720x1540. The first 120 pixels belong to the scoreboard;
// the table below is laid out as 600x1200 art (three art pixels per physics
// unit) and drawn enlarged to 710x1420.
//   flipper [--fullscreen] [--rotate 0|90|180|270] [--scale N] [--sound]
//           [--gpio] [--state-file PATH] [--settings PATH] [--race | --comb | --floe | --abyss | --glim | --kettle | --tump | --magpie | --plop | --umzug]
//
// Without --rotate, a full-screen picture is turned by 90 degrees when the
// panel reports a landscape mode. Sound is off unless --sound is given. --gpio reads the arcade buttons from
// the Raspberry Pi's pins (build with `make GPIO=1`). --state-file writes
// "attract", "playing" or "over" to a file whenever that changes; the updater
// on the Pi uses it to restart only when nobody is playing. --settings names the
// helper program for the settings menu (see settings.h). The menu also switches to
// the other games, GRAND PRIX (racer.h), COMB (comb.h), FLOE
// (floe.h), ABYSS (abyss.h), GLIM (glim.h), KETTLE (kettle.h), TUMP (tump.h) and
// MAGPIE (magpie.h), PLOP (plop.h) and UMZUG (umzug.h); --race, --comb,
// --floe, --abyss, --glim, --kettle, --tump, --magpie, --plop and --umzug start with them.
//   flipper --selftest            run automated games without a window
//   flipper --screenshot out.bmp  render one frame to a file without a window

#define _GNU_SOURCE
#include <SDL.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HAVE_GPIOD
#include <gpiod.h>
#endif

#define W 720
#define H 1540
#define HEADER 120             // scoreboard height on the panel
#define ART_W 600              // the artwork's own width
#define ART_H 1600             // table art ends here (400 offset + 1200 table)
#define UNIT 3                 // art pixels per continuous table unit
#define TABLE_S ((H - HEADER) / 1200.0)   // panel pixels per art pixel on the table
#define CORE_Y 376.0
#define RAIDER_COOLDOWN .75
#define BALL_R 5.0
#define GRAVITY 520.0          // table units per simulation second squared
// Run 5% more ball steps per second without changing collision distances.
// Timers and flippers use elapsed time, including the scoop animation.
#define TICK_HZ 504
#define SUB_DT (1.0 / TICK_HZ)
#define BALL_DT (1.0 / 480.0)
// Keep the calibrated plunger and real-time timers independent of free flight.
#define PACE .606
#define GUIDED_PACE .60
#define MAX_SPEED 625.0
#define CX 93.0                // playfield centre line (lane sits right of it)
#define FLIP_R 3.5             // flipper half-thickness
#define FLIP_UP 26.0           // rad/s
#define FLIP_DOWN 16.0
#define PI 3.14159265358979323846

// Button numbers, used for a USB gamepad and for the Pi's GPIO pins.
enum { PAD_LEFT = 0, PAD_RIGHT = 1, PAD_START = 2, PAD_LAUNCH = 3, PAD_COUNT };

static bool has_menu;            // a menu exists, so show its three bars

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

// Artwork is drawn in its own coordinate space and placed on the panel by
// this transform. The table keeps its 600x1200 art layout below a 400 pixel
// offset (three art pixels per table unit) and is enlarged to fill the panel.
static double art_s = 1, art_x, art_y;
static void art_space(double s, double x, double y) { art_s = s; art_x = x; art_y = y; }
static void panel_space(void) { art_space(1, 0, 0); }
static void table_space(void) { art_space(TABLE_S, (W - ART_W * TABLE_S) / 2, HEADER - 400 * TABLE_S); }
static void title_space(void) { art_space((double)W / ART_W, 0, 0); }
static double ax(double x) { return art_x + art_s * x; }
static double ay(double y) { return art_y + art_s * y; }

// One panel pixel.
static void dot(int x, int y, int c) {
    x += shake_x;
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    buf[y * W + x] = (uint8_t)c;
}
static void fill(int x0, int y0, int x1, int y1, int c) {
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) dot(x, y, c);
}
static void pset(double fx, double fy, int c) { dot((int)lround(ax(fx)), (int)lround(ay(fy)), c); }
static void line(double fx0, double fy0, double fx1, double fy1, int c) {
    int x0 = (int)lround(ax(fx0)), y0 = (int)lround(ay(fy0)), x1 = (int)lround(ax(fx1)), y1 = (int)lround(ay(fy1));
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        dot(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
// Neighbouring rectangles share their rounded edges, so rows drawn one art
// pixel at a time stay closed at any scale.
static void rect(double x, double y, double w, double h, int c) {
    fill((int)lround(ax(x)), (int)lround(ay(y)), (int)lround(ax(x + w)), (int)lround(ay(y + h)), c);
}
static void disc(double fcx, double fcy, double r, int c) {
    int cx = (int)lround(ax(fcx)), cy = (int)lround(ay(fcy));
    double R = r * art_s, r2 = R * R + R * 0.8;
    int n = (int)ceil(R);
    for (int j = -n; j <= n; j++) for (int i = -n; i <= n; i++)
        if (i * i + j * j <= r2) dot(cx + i, cy + j, c);
}
static void ring(double fcx, double fcy, double r, int c) {
    int cx = (int)lround(ax(fcx)), cy = (int)lround(ay(fcy));
    double R = r * art_s, I = R - art_s;
    double o2 = R * R + R * 0.8, i2 = I * I + I * 0.8;
    int n = (int)ceil(R);
    for (int j = -n; j <= n; j++) for (int i = -n; i <= n; i++) {
        int d = i * i + j * j;
        if (d <= o2 && d > i2) dot(cx + i, cy + j, c);
    }
}
static unsigned noise(unsigned x);
static void stroke(double x1, double y1, double x2, double y2, double r, int c, double opacity) {
    x1 = ax(x1); y1 = ay(y1); x2 = ax(x2); y2 = ay(y2); r *= art_s;
    int minx = (int)floor(fmin(x1, x2) - r), maxx = (int)ceil(fmax(x1, x2) + r);
    int miny = (int)floor(fmin(y1, y2) - r), maxy = (int)ceil(fmax(y1, y2) + r);
    double dx = x2 - x1, dy = y2 - y1, l2 = dx * dx + dy * dy;
    if (l2 == 0) l2 = 1;
    for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
        double t = clampd(((x - x1) * dx + (y - y1) * dy) / l2, 0, 1);
        double ex = x - (x1 + dx * t), ey = y - (y1 + dy * t);
        if (ex*ex + ey*ey > r*r) continue;
        // A fixed threshold per pixel fades a 1-bit stroke without flicker.
        if (opacity >= 1 || (noise(x+y*W)&255) < opacity*256) dot(x,y,c);
    }
}
static void capsule(double x1, double y1, double x2, double y2, double r, int c) {
    stroke(x1,y1,x2,y2,r,c,1);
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
// Glyph cells are whole panel pixels. Text enlarged with the artwork keeps
// its centre, with the cell size rounded to the nearest pixel.
static void text(const char *s, double x, double y, int sc, int c) {
    int d = (int)lround(sc * art_s), n = (int)strlen(s);
    double slack = sc * art_s - d;
    int x0 = (int)lround(ax(x - .5) + .5 + (4 * n - 1) * slack / 2);
    int y0 = (int)lround(ay(y - .5) + .5 + 5 * slack / 2);
    for (; *s; s++, x0 += 4 * d) {
        const char *g = glyph(*s);
        if (!g) continue;
        for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++)
            if (g[j * 3 + i] == '1') fill(x0 + i * d, y0 + j * d, x0 + (i + 1) * d, y0 + (j + 1) * d, c);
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
static volatile double engine_hz;     // the racing car's engine, 0 while it is silent

static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    Sint16 *out = (Sint16 *)stream;
    int n = len / 2;
    for (int i = 0; i < n; i++) {
        double s = 0, hz = engine_hz;
        static double turn;
        if (hz > 0) { turn += hz / RATE; turn -= floor(turn); s = .05 * (2 * turn - 1) + (fmod(turn * 3, 1) < .5 ? .025 : -.025); }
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

#define MAX_SEGS 1024
static Seg segs[MAX_SEGS];
static int nsegs, gate, gate_end, pocket_gate, sling[2];
static int deck_left, deck_right;
static Target targets[6];
static Bank banks[2];
static Bumper bumpers[] = {
    {94,261,11,0}, {132,258,11,0}, {112,295,11,0}, {21,187,8,0},
    {12,361,5,0}, {34,366,5,0}, {23,388,5,0}
};
// Rollover lanes under the arch: guide posts at these x positions, lane i lies
// between guide i and i+1. Lit lanes move with the flippers (lane change).
#define LANE_Y 213.0
static const double lane_guide[4] = { 36, 75, 111, 142 };
static bool lanes[3];
static double lanes_flash;
static Flipper flippers[2];
typedef struct {
    double x, y, vx, vy;
    bool active;
    double tunnel, pull_in;
    int pipe;  // 0 on the table, otherwise route index + 1
    double travel, speed, launch_clock;
    double entry_dx, entry_dy, entry_distance;
    bool pipe_lock, elevated;   // elevated: in the left pocket (see in_pocket)
    double underpass, chute_x, chute_y;
    int pocket_hits;
} Ball;
static Ball balls[3];
static int live;
#define SCOOP_X 53
#define SCOOP_Y 250
#define SCOOP_RADIUS 9.5
#define SCOOP_COOLDOWN 1.5
#define PULL_TIME .85
#define RETURN_TIME (PULL_TIME + .25)

static int seg(double x1, double y1, double x2, double y2, double e, double kick) {
    if (nsegs >= MAX_SEGS) abort();
    segs[nsegs] = (Seg){ x1, y1, x2, y2, e, kick, 0, true, -1 };
    return nsegs++;
}
// A segment plus its mirror image; returns the index of the left one (the mirror is +1).
static int seg_m(double x1, double y1, double x2, double y2, double kick) {
    int i = seg(x1, y1, x2, y2, 0.4, kick);
    seg(mir(x1), y1, mir(x2), y2, 0.4, kick);
    return i;
}
// Orbit rails separate the fast outside lanes from the pop bumpers.
typedef struct { double x, y; } Point;
enum { LEFT_ORBIT, RIGHT_ORBIT, HAIRPIN, ROUTES };
#define SPIN_Y 259
#define CHUTE_TIME .28
#define POCKET_X 43.25
#define POCKET_Y 349
#define RAIL_OFFSET 8.5
#define POCKET_GATE_Y 337       // one-way gate where the hairpin ends
#define RETURN_Y 434            // the pocket's return lane becomes the inlane
#define TUNNEL_X 39.5           // a ball touching the dotted line drops into the tunnel

#define DROP_Y 409
static const double letters_x[] = {59,82,105,128};
static const Point stars[] = {{103,160}, {114,186}, {141,173}};

// The artwork and the ball sample the same centerline. Distance along each
// route is measured in table units, independent of the spacing of the bends.
static const Point pipes[ROUTES][9] = {
    {{58.9,355},{51.9,336},{42.5,313},{27,288},{25,259},{24,235},{28,213},{36,199},{49,192}},
    {{141,337},{155,318},{168,297},{173.5,284},{173.5,259},{173.5,226},{166,211},{151,202},{135,197}},
    {{76.65,355},{69.65,336},{61,313},{48,302},{32,300},{19,307},{15,318},{17,331},{23,345}}
};
// Replace bends with tangent quadratic arcs. Both the physics and the
// renderer use the resulting points, including the straight runs between arcs.
enum { ARC_STEPS = 10, PATH_CAP = 2 + 7*(ARC_STEPS+1) };
typedef struct { Point p[PATH_CAP]; int count; } Path;
static Path routes[ROUTES];
static Point wall_top, wall_bottom;

static double ramp_width(int side, double distance) {
    // Taper only the mouths so the bends retain their original clearance.
    double flare = clampd(1-distance/50,0,1);
    double adjustment = side == RIGHT_ORBIT ? 2 : side == HAIRPIN ? -.7 : 0;
    return RAIL_OFFSET + adjustment*flare*flare;
}
static int ramp_start[ROUTES], ramp_end[ROUTES];
static int divider_start, divider_end;
static double gate_fade;
#define GATE_FADE_TIME .4
static double lengths[ROUTES][PATH_CAP];

static Point lerp(Point a, Point b, double t) {
    return (Point){a.x+t*(b.x-a.x), a.y+t*(b.y-a.y)};
}

static Point trim(Point corner, Point end, double reach) {
    return lerp(corner,end,fmin(.5,reach/hypot(end.x-corner.x,end.y-corner.y)));
}

static Path rounded(const Point *points, int count, double reach) {
    if (count < 2 || count > 9) abort();
    Path path = {0};
    path.p[path.count++] = points[0];
    for (int i = 1; i < count-1; i++) {
        Point c = points[i];
        Point a = trim(c,points[i-1],reach), b = trim(c,points[i+1],reach);
        for (int j = 0; j <= ARC_STEPS; j++) {
            double t = (double)j/ARC_STEPS;
            Point p = lerp(lerp(a,c,t),lerp(c,b,t),t);
            Point prev = path.p[path.count-1];
            if (hypot(p.x-prev.x,p.y-prev.y) > 1e-6) path.p[path.count++] = p;
        }
    }
    path.p[path.count++] = points[count-1];
    return path;
}

static void wall(Path path, bool mirror) {
    for (int i = 1; i < path.count; i++) {
        Point a = path.p[i-1], b = path.p[i];
        if (mirror) seg_m(a.x,a.y,b.x,b.y,0);
        else seg(a.x,a.y,b.x,b.y,.4,0);
    }
}

static double pipe_length(int side) {
    return lengths[side][routes[side].count-1];
}

static Point pipe_position(int side, double distance) {
    const Path *path = &routes[side];
    for (int i = 1; i < path->count; i++) {
        if (distance > lengths[side][i]) continue;
        double start = lengths[side][i-1];
        return lerp(path->p[i-1],path->p[i],(distance-start)/(lengths[side][i]-start));
    }
    return path->p[path->count-1];
}

// Blend the two sides of the raised exit into the vertical cabinet wall
// and target bank. The renderer samples the same edges as the colliders.
static Point ramp_edge(int side, double d, int edge) {
    Point p = pipe_position(side,d);
    Point a = pipe_position(side,fmax(0,d-2)), b = pipe_position(side,d+2);
    double scale = edge*ramp_width(side,d)/hypot(b.x-a.x,b.y-a.y);
    Point rail = {p.x+(a.y-b.y)*scale, p.y+(b.x-a.x)*scale};
    if (side == HAIRPIN) {
        double remaining = pipe_length(side)-d;
        double t = clampd(1-remaining/32,0,1);
        double lateral = edge > 0 ? clampd((49-remaining)/22,0,1) : t;
        rail.x += ((edge > 0 ? 4 : POCKET_X)-rail.x)*lateral*lateral*(3-2*lateral);
        rail.y += (POCKET_Y+(p.y-pipes[HAIRPIN][8].y)-rail.y)*t*t*(3-2*t);
    }
    // Patrol flares into the same curved wall as the raised pocket.
    if (edge < 0 && (side == LEFT_ORBIT || (side == HAIRPIN && d > pipe_length(side)-60))) {
        if (side == LEFT_ORBIT) {
            double t = clampd(1-d/34,0,1);
            rail.y -= (pipes[side][0].y+scale*(b.x-a.x)-POCKET_Y)*t*t;
        }
        double rise = POCKET_Y-rail.y;
        double blend = clampd((rail.y-309)/10,0,1);
        double wall_x = POCKET_X-.0105*rise*rise;
        rail.x += (wall_x-rail.x)*blend*blend*(3-2*blend);
        // Roll the inside lip around the crossing with a tangent curve.
        if (side == HAIRPIN && pipe_length(side)-d > 28) {
            double u = clampd((pipe_length(side)-d-28)/30,0,1);
            Point start = {POCKET_X-.0105*30*30,319};
            Point control = {start.x-6.1,309.3};
            Point end = {36.5,309.3};
            if (u < 1) rail = lerp(lerp(start,control,u),lerp(control,end,u),u);
        }
    }
    return rail;
}

static void close_gate(bool closed) {
    gate_fade = 0;
    for (int i = gate; i < gate_end; i++) segs[i].on = closed;
}

// The exact same segments are drawn and tested for collisions. Leave both
// ends open so a ball can also roll back down a ramp under gravity.
static void build_ramp(int side) {
    Path *route = &routes[side];
    *route = rounded(pipes[side],SDL_arraysize(pipes[side]),30);
    for (int i = 1; i < route->count; i++) {
        Point a = route->p[i-1], b = route->p[i];
        lengths[side][i] = lengths[side][i-1] + hypot(b.x-a.x,b.y-a.y);
    }
    ramp_start[side] = nsegs;
    for (int edge = -1; edge <= 1; edge += 2) {
        Path rail = {0};
        for (int i = 0; i < route->count; i++)
            rail.p[rail.count++] = ramp_edge(side,lengths[side][i],edge);
        // The outside rail doubles as the shooter wall. Join the gate and
        // lower target bank at points on the rail, eliminating the extra lane.
        if (side == RIGHT_ORBIT && edge == 1) {
            wall_top = rail.p[rail.count-1];
            wall_bottom = rail.p[0];
        }
        // The right edge of Patrol also bounds the hairpin up to the bridge.
        // Branch the raised rail from that same vertex, avoiding a narrow gap.
        if (side == LEFT_ORBIT && edge == 1) {
            divider_start = nsegs;
            divider_end = divider_start;
            while (divider_end-divider_start < rail.count && rail.p[divider_end-divider_start].y > 322) divider_end++;
            if (divider_end-divider_start >= rail.count-1) abort();
        }
        if (side == HAIRPIN && edge == -1) {
            Point join = {segs[divider_end].x1,segs[divider_end].y1};
            int first = 0;
            while (first < rail.count && rail.p[first].x > join.x-1) first++;
            if (!first || first == rail.count) abort();
            rail.p[0] = join;
            memmove(rail.p+1,rail.p+first,(rail.count-first)*sizeof(Point));
            rail.count -= first-1;
        }
        wall(rail,false);
    }
    ramp_end[side] = nsegs;
}

#define FLOOR_Y 550             // side walls end below the picture, where a ball is lost
static void build_table(void) {
    for (int side = 0; side < ROUTES; side++) build_ramp(side);
    // top arch from the left wall over to the outer lane wall
    const int n = 84;
    for (int i = 0; i < n; i++) {
        double a = PI + PI * i / n, b = PI + PI * (i + 1) / n;
        seg(100 + 96 * cos(a), 198 + 60 * sin(a), 100 + 96 * cos(b), 198 + 60 * sin(b), 0.3, 0);
    }
    seg(4, 198, 4, 208, 0.4, 0);
    seg(4,208,4,FLOOR_Y,.4,0);
    const Point right[] = {wall_bottom,{155,350},{155,396},{182,405},{171,417},{182,425},{182,FLOOR_Y}};

    wall(rounded(right,SDL_arraysize(right),9),false);
    // The raised deck feeds the left inlane behind the slingshot.
    pocket_gate = seg(4,POCKET_GATE_Y,POCKET_X,POCKET_GATE_Y,.25,0);
    const Point bank_wall[] = {{POCKET_X,POCKET_Y},{POCKET_X,395},{34,401}};
    wall(rounded(bank_wall,SDL_arraysize(bank_wall),5),false);
    // The return lane leads into the inlane. Only the tunnel reaches the
    // left outlane behind it.
    const Point left_edge[] = {{4,395},{19,422},{19,435}};
    deck_left = nsegs;
    wall(rounded(left_edge,SDL_arraysize(left_edge),10),false);
    deck_right = nsegs;
    seg(34,401,34,418,.4,0);
    seg(34,418,39,418,.4,0);
    seg(39,418,39,421,.4,0);
    seg(196, 198, 196, FLOOR_Y, 0.4, 0);               // outer lane wall
    seg(182, 516, 196, 516, 0.2, 0);                   // lane floor (plunger tip)
    // The closed one-way gate curves into the shooter wall.
    double join = 11*PI/n;
    const Point door[] = {wall_top,{167,183},{100+96*cos(join),198-60*sin(join)}};
    gate = nsegs;
    wall(rounded(door,SDL_arraysize(door),7),false);
    gate_end = nsegs;
    close_gate(false);
    for (int i = 1; i < 3; i++) seg(lane_guide[i], LANE_Y - 14, lane_guide[i], LANE_Y + 12, 0.4, 0); // rollover guides
    const Point inlane[] = {{19,435},{19,467},{57,483}};
    const Point sling_back[] = {{42,424},{39,418},{35,423},{35,455},{38,460},{54,470},{58,467},{56,461}};
    wall(rounded(inlane,SDL_arraysize(inlane),12),true);
    wall(rounded(sling_back,SDL_arraysize(sling_back),6),true);
    sling[0] = seg_m(42,424,56,461,225); sling[1] = sling[0]+1;
    for (int k = 0; k < 3; k++) {
        for (int side = 0; side < 2; side++) {
            int t = side * 3 + k;
            double y = side ? 349+15*k : 358+13*k;
            double x = side ? 151 : POCKET_X+4;
            int s = seg(x,y,x,y+(side ? 12 : 10),.4,0);
            targets[t] = (Target){ false, side, s };
            segs[s].target = t;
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
    bool tilt, skill, save_available;
    double save_time, jackpot;
    int hits, scans, relays, sector;
    int assignment, remaining, rank;
    double deadline;
    bool down[4], shield;
    unsigned collected;
    double star_flash;
    double rotor_angle, rotor_speed;
    double launch_power, launch_fade;
    double spin[2], shield_flash, drops_flash, returns[2];
    int last_spin;
    double combo;
    int locks, bank_mask, jackpots, armor;
    double boss_time, boss_flash;
    bool extra, extra_awarded;
    double frenzy, scoop_flash;
    bool scanned[6];
    double nudges[3]; int n_nudges;
    double shake, msg_t, time;
    char msg[24];
} game;
static bool persist_hi = true;

static FILE *data_file(const char *name, const char *mode) {
    char path[1024], *dir = SDL_GetPrefPath("flipper", "flipper");
    if (!dir) return NULL;
    snprintf(path, sizeof path, "%s%s", dir, name);
    SDL_free(dir);
    return fopen(path, mode);
}
static void load_hi(void) {
    FILE *f = data_file("highscore", "r");
    if (f) { if (fscanf(f, "%d", &game.hi) != 1) game.hi = 0; fclose(f); }
}
static void save_hi(void) {
    if (!persist_hi) return;
    FILE *f = data_file("highscore", "w");
    if (f) { fprintf(f, "%d\n", game.hi); fclose(f); }
}

static void say(const char *msg, double t) { snprintf(game.msg, sizeof game.msg, "%s", msg); game.msg_t = t; }
static void add_score(int n) {
    if (!game.tilt) game.score = SDL_min(99999999, game.score + n * game.mult);
}

enum { PULSES = 6, SCANS = 3, RELAYS = 3, LOCK_GOAL = 3 };

enum { PATROL, INTERCEPT, RANK_LIGHTS = 8 };
static const char *const ranks[] = {
    "CADET", "PILOT", "ACE", "MAJOR", "CAPTAIN", "COMMANDER", "ADMIRAL", "MARSHAL", "LEGEND"
};

// Choose a timed assignment by riding a ramp. Other shots still count
// toward the sector, but cannot replace or extend the active assignment.
static void accept_assignment(int side) {
    if (game.remaining || game.tilt || game.armor || game.jackpot > 0) return;
    game.assignment = side;
    game.remaining = side == PATROL ? 4 : 2;
    game.deadline = 30;
    say(side == PATROL ? "PATROL" : "INTERCEPT", 1);
}

static void assignment_hit(int kind) {
    if (game.tilt || game.armor || game.jackpot > 0 || !game.remaining || game.assignment != kind) return;
    if (--game.remaining) return;
    game.deadline = 0;
    add_score(20000);
    if (game.rank < RANK_LIGHTS) {
        char msg[24];
        snprintf(msg,sizeof msg,"RANK UP  %s",ranks[++game.rank]);
        say(msg,2);
    } else say("MISSION BONUS",1.5);
    sfx_bank();
}

static void reset_missions(void) {
    game.hits = game.scans = game.relays = 0;
    memset(game.scanned, 0, sizeof game.scanned);
    game.jackpot = 0;
}

// All three objectives advance in parallel during a turn.
static void advance(int *progress, int goal) {
    if (game.tilt || game.armor || *progress >= goal) return;
    if (++*progress != goal) return;
    add_score(5000);
    if (game.mult < 9) game.mult++;
    say("MISSION CLEAR", 1.4);
    sfx_bank();
    if (game.hits == PULSES && game.scans == SCANS && game.relays == RELAYS) {
        game.jackpot = 25;
        say("CORE OPEN", 1.4);
    }
}

static double boss_x(void) {
    return CX + 29*sin(game.boss_time*2.15);
}

// The hull and canopy share one hit timer across all balls.
static bool raider_contact(Ball *b) {
    double x = b->x-boss_x(), y = b->y-CORE_Y;
    double dx = x-clampd(x,-10,10), dy = y;
    double gap = hypot(dx,dy)-5;
    if (hypot(x,y+3)-7 < gap) {
        dx = x;
        dy = y+3;
        gap = hypot(dx,dy)-7;
    }
    if (gap > BALL_R) return false;
    double d = hypot(dx,dy);
    double nx = d ? dx/d : 0, ny = d ? dy/d : (b->vy > 0 ? -1 : 1);
    double normal = b->vx*nx+b->vy*ny;
    double kick = clampd(-normal*.7,155,255)-normal;
    b->vx += nx*kick;
    b->vy += ny*kick;
    if (ny > .9 && fabs(b->vx)<100) b->vx = b->x < CX ? 155 : -155;
    return true;
}

static void core_step(Ball *moving, double prev_y) {
    if (game.armor && !game.tilt && !game.boss_flash && raider_contact(moving)) {
        game.boss_flash = RAIDER_COOLDOWN;
        game.shake = .1;
        if (--game.armor) {
            add_score(10000);
            sfx_bumper();
        } else {
            add_score(75000);
            say("RAIDER DOWN", 2);
            sfx_bank();
        }
        return;
    }
    if (game.jackpot <= 0 || !segs[gate].on || game.tilt) return;
    if (prev_y >= CORE_Y && moving->y < CORE_Y && fabs(moving->x - CX) <= 23) {
        add_score(50000);
        game.sector++;
        game.armor = 3;
        game.boss_time = 0;
        game.boss_flash = RAIDER_COOLDOWN; // Let the jackpot shot clear the spawn.
        reset_missions();
        say("VOID JACKPOT", 2);
        sfx_start();
    }
}

static void new_ball(void) {
    live = 1;
    balls[0] = (Ball){0};
    game.launch_fade = 0;
    game.frenzy = game.scoop_flash = 0;
    game.combo = 0;
    game.skill = true; game.save_available = true; game.save_time = 0;
    balls[0].x = 189; balls[0].y = 510; balls[0].vx = balls[0].vy = 0; balls[0].active = true;
    close_gate(false); game.tilt = false; game.n_nudges = 0;
}
// A save continues the turn. An earned extra ball starts a fresh one.
static void reset_turn(void) {
    reset_missions();
    game.assignment = game.remaining = 0;
    game.deadline = 0;
    game.boss_time = game.boss_flash = 0;
    game.armor = 0;
    game.locks = game.bank_mask = game.jackpots = 0;
    game.shield = false;
    game.collected = 0;
    game.star_flash = game.shield_flash = game.drops_flash = lanes_flash = 0;
    memset(game.down, 0, sizeof game.down);
    memset(game.spin, 0, sizeof game.spin);
    memset(game.returns, 0, sizeof game.returns);
    memset(lanes, 0, sizeof lanes);
    for (int b = 0; b < 2; b++) banks[b].flash = 0;
    for (int t = 0; t < 6; t++) targets[t].lit = false;
}

static void start_game(void) {
    game.time = game.shake = 0;
    game.rotor_angle = game.rotor_speed = 0;
    game.extra = game.extra_awarded = false;
    game.sector = 1;
    game.rank = 0;
    reset_turn();
    for (size_t i = 0; i < SDL_arraysize(bumpers); i++) bumpers[i].flash = 0;
    for (int i = 0; i < 2; i++) segs[sling[i]].flash = 0;
    game.state = PLAYING; game.score = 0; game.ball_no = 1; game.mult = 1;
    new_ball(); say("BALL 1", 1.5); sfx_start();
}
static void end_game(int state) {
    reset_turn();
    live = 0;
    balls[0].active = false;
    game.state = state; game.time = 0;
    if (game.score > game.hi) { game.hi = game.score; save_hi(); }
}
static void ball_lost(void) {
    if (game.save_time > 0 && !game.tilt) {
        new_ball();
        game.save_available = game.skill = false;
        say("BALL SAVED", 1.5);
        return;
    }
    reset_turn();
    if (game.extra) {
        game.extra = false;
        new_ball();
        say("EXTRA BALL", 1.8);
        return;
    }
    live = 0;
    balls[0].active = false; sfx_drain();
    if (game.ball_no >= 3) {
        end_game(OVER);
    } else {
        char m[24];
        game.ball_no++; new_ball();
        snprintf(m, sizeof m, "BALL %d", game.ball_no); say(m, 1.5);
    }
}
static bool in_lane(void) { return balls[0].active && balls[0].x > 182 && balls[0].y > 499 && fabs(balls[0].vy) < 40; }

static void launch(double strength) {
    if (game.state != PLAYING || game.tilt || !in_lane()) return;
    game.launch_power = strength;
    game.launch_fade = 1;
    strength = clampd(strength, 0.05, 1);
    // A repeatable release point keeps the skill shot independent of
    // plunger bounce. Higher speeds ride the arch past all three lanes.
    balls[0].x = 189; balls[0].y = 511; balls[0].vx = 0;
    balls[0].vy = -(613 + 30 * strength);
    sfx_launch(strength);
}
static void nudge(int dir) {
    if (game.state != PLAYING || game.tilt || !balls[0].active || !segs[gate].on) return;
    for (int i = 0; i < live; i++) {
        if (balls[i].pipe || balls[i].tunnel || balls[i].underpass) continue;
        balls[i].vx += dir * 70; balls[i].vy -= 40;
    }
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
    if (game.tilt) return;
    if (game.skill && i == 1) { add_score(2500); say("SKILL SHOT", 1.3); }
    game.skill = false;
    if (lanes_flash > 0) return;
    if (lanes[i]) { add_score(100); sfx_tick(); return; }
    advance(&game.relays, RELAYS);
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
    if (game.tilt || b->flash > 0) return;
    assignment_hit(INTERCEPT);
    if (!game.armor && !game.scanned[ti] && game.scans < SCANS) {
        game.scanned[ti] = true;
        advance(&game.scans, SCANS);
    }
    if (t->lit) { add_score(50); sfx_tick(); return; }
    t->lit = true; add_score(500); sfx_target();
    if (targets[b->t[0]].lit && targets[b->t[1]].lit && targets[b->t[2]].lit) {
        char m[24];
        add_score(5000);
        if (game.mult < 9) game.mult++;
        b->flash = 0.9;
        for (int k = 0; k < 3; k++) targets[b->t[k]].lit = false;
        snprintf(m, sizeof m, "BONUS X%d", game.mult); say(m, 1.5); sfx_bank();
        game.bank_mask |= 1 << t->bank;
        if (game.bank_mask == 3 && !game.extra_awarded) {
            game.extra = game.extra_awarded = true;
            say("EXTRA BALL LIT", 2);
            sfx_start();
        }
    }
}

// ---------------------------------------------------------------------------
// Physics
// ---------------------------------------------------------------------------
static void hit_seg(Ball *moving, Seg *s) {
    if (moving->y < fmin(s->y1,s->y2)-BALL_R || moving->y > fmax(s->y1,s->y2)+BALL_R ||
        moving->x < fmin(s->x1,s->x2)-BALL_R || moving->x > fmax(s->x1,s->x2)+BALL_R) return;
    double dx = s->x2 - s->x1, dy = s->y2 - s->y1;
    double t = clampd(((moving->x - s->x1) * dx + (moving->y - s->y1) * dy) / (dx * dx + dy * dy), 0, 1);
    double nx = moving->x - (s->x1 + dx * t), ny = moving->y - (s->y1 + dy * t);
    double d2 = nx * nx + ny * ny;
    if (d2 >= BALL_R * BALL_R || d2 == 0) return;
    double d = sqrt(d2); nx /= d; ny /= d;
    moving->x += nx * (BALL_R - d); moving->y += ny * (BALL_R - d);
    double vn = moving->vx * nx + moving->vy * ny;
    if (vn >= 0) return;
    double e = vn > -25 ? 0 : s->e;
    moving->vx -= (1 + e) * vn * nx; moving->vy -= (1 + e) * vn * ny;
    if (s->kick > 0 && vn < -40) {
        moving->vx += nx * s->kick; moving->vy += ny * s->kick;
        s->flash = 0.1; add_score(10); sfx_sling();
    } else if (s->target >= 0 && vn < -25) on_target(s->target);
    else if (vn < -220) sfx_tick();
    if (s == &segs[pocket_gate] && vn < -25) s->flash = .3;
}
static void hit_bumper(Ball *moving, Bumper *b) {
    double nx = moving->x - b->x, ny = moving->y - b->y;
    double d2 = nx * nx + ny * ny, rr = BALL_R + b->r;
    if (d2 >= rr * rr || d2 == 0) return;
    double d = sqrt(d2); nx /= d; ny /= d;
    moving->x += nx * (rr - d); moving->y += ny * (rr - d);
    double vn = moving->vx * nx + moving->vy * ny;
    if (vn >= 0) return;
    // Retain some incoming momentum instead of making every rebound identical.
    double rebound = 286 + fmin(65,-vn*.16);
    // Let the pocket play a short burst, then settle into the return chute.
    if (b >= &bumpers[4]) {
        moving->pocket_hits++;
        rebound = moving->pocket_hits <= 3 ? 150 : 50;
    }
    moving->vx += (rebound - vn) * nx; moving->vy += (rebound - vn) * ny;
    // The gaps beside the outer pocket bumpers are too narrow for the ball:
    // once they are soft, tip it back over the bumper instead of cradling it.
    if (b >= &bumpers[4] && moving->pocket_hits > 3 && ny < 0 && (moving->x-b->x)*(b->x-POCKET_X/2) > 0
        && b->y < 380) moving->vx = b->x < POCKET_X/2 ? 60 : -60;
    if (b >= &bumpers[4] && moving->pocket_hits > 3 && vn > -45) return;
    assignment_hit(PATROL);
    advance(&game.hits, PULSES);
    b->flash = 0.1; add_score(game.frenzy > 0 ? 1500 : 100); sfx_bumper();
}
static void update_flipper(Flipper *f, double dt) {
    double target = f->pressed ? f->act : f->rest, diff = target - f->angle;
    if (diff == 0) { f->w = 0; return; }
    double speed = f->pressed ? FLIP_UP : FLIP_DOWN, dir = diff > 0 ? 1 : -1;
    if (fabs(diff) <= speed * dt) { f->angle = target; f->w = 0; }
    else { f->angle += dir * speed * dt; f->w = dir * speed; }
}
static void hit_flipper(Ball *moving, Flipper *f) {
    double dx = cos(f->angle) * f->len, dy = sin(f->angle) * f->len;
    double t = clampd(((moving->x - f->px) * dx + (moving->y - f->py) * dy) / (f->len * f->len), 0, 1);
    double cx = f->px + dx * t, cy = f->py + dy * t;
    double nx = moving->x - cx, ny = moving->y - cy;
    double d2 = nx * nx + ny * ny, rr = BALL_R + FLIP_R;
    if (d2 >= rr * rr || d2 == 0) return;
    double d = sqrt(d2); nx /= d; ny /= d;
    moving->x += nx * (rr - d); moving->y += ny * (rr - d);
    double svx = -f->w * (cy - f->py), svy = f->w * (cx - f->px); // surface velocity at contact
    double vn = (moving->vx - svx) * nx + (moving->vy - svy) * ny;
    if (vn >= 0) return;
    double e = vn > -25 ? 0 : 0.4;
    moving->vx -= (1 + e) * vn * nx; moving->vy -= (1 + e) * vn * ny;
}
static void spinner(Ball *moving, int side) {
    if (game.spin[side] > .65) return;
    game.spin[side] = .9;
    int turns = 1 + (int)(fabs(moving->vy)/120);
    add_score(250*turns);
    for (int j = 0; j < turns; j++)
        tone(550+60*j, 390, .025, .06, SQUARE, j*.055);
    if (game.combo > 0 && game.last_spin != side) {
        add_score(7500);
        game.frenzy = 12;
        say("BUMPER FRENZY", 1.3);
        sfx_bank();
    }
    game.last_spin = side;
    game.combo = 5;
}

// Hit switches disappear immediately. Keep them down until the shield fires
// so they cannot pop back up inside a ball.
static void drop_target(Ball *moving, int i) {
    double dx = moving->x-letters_x[i], dy = moving->y-DROP_Y;
    if (game.down[i] || dx*dx+dy*dy > 121) return;
    game.down[i] = true;
    moving->vx *= .85; moving->vy *= .85;
    add_score(750);
    sfx_target();
    for (int j = 0; j < 4; j++) if (!game.down[j]) return;
    game.shield = true;
    game.drops_flash = 1;
    add_score(10000);
    say("SHIELD ARMED", 1.5);
    sfx_bank();
}

static void shield_step(Ball *moving, double prev_y) {
    for (int i = 0; i < 4; i++) drop_target(moving, i);
    if (game.shield && prev_y < 516 && moving->y >= 516 && fabs(moving->x-CX) <= 23) {
        game.shield = false;
        memset(game.down, 0, sizeof game.down);
        game.shield_flash = .45;
        moving->vy = -425;
        moving->vx = moving->x < CX ? 105 : -105;
        say("SHIELD SAVE", 1);
        sfx_launch(.7);
    }
}

static void field_timers(double dt) {
    if (segs[gate].on) gate_fade = fmin(1,gate_fade+dt/GATE_FADE_TIME);
    game.rotor_angle = fmod(game.rotor_angle + (1.2+game.rotor_speed)*dt, 2*PI);
    game.rotor_speed *= exp(-3*dt);
    if (game.remaining && segs[gate].on && !game.tilt && !game.armor &&
        !game.jackpot && (game.deadline -= dt) <= 0) {
        game.remaining = 0;
        game.deadline = 0;
        say("MISSION EXPIRED",1);
    }
    game.frenzy = fmax(0, game.frenzy-dt);
    game.scoop_flash = fmax(0, game.scoop_flash-dt);
    game.star_flash = fmax(0, game.star_flash-dt);
    game.combo = fmax(0, game.combo-dt);
    game.shield_flash = fmax(0, game.shield_flash-dt);
    game.drops_flash = fmax(0, game.drops_flash-dt);
    for (int side = 0; side < 2; side++) {
        game.spin[side] = fmax(0, game.spin[side]-dt);
        game.returns[side] = fmax(0, game.returns[side]-dt);
    }
}

static void field_step(Ball *moving, double prev_y) {
    if (game.tilt || !segs[gate].on) return;
    if (moving->y > 454) { moving->pipe_lock = false; moving->pocket_hits = 0; }
    if (moving->y < 205 && !game.star_flash) {
        for (int i = 0; i < 3; i++) {
            if ((game.collected & (1u<<i)) || hypot(moving->x-stars[i].x,moving->y-stars[i].y)>10) continue;
            game.collected |= 1u<<i;
            add_score(500);
            sfx_target();
            if (game.collected == 7) {
                game.star_flash = 1.2;
                game.collected = 0;
                add_score(15000);
                say("STAR SWEEP",1.3);
                sfx_bank();
            }
        }
    }
    // Suspend the entire VOID mission, including an already armed shield.
    if (live == 1) shield_step(moving, prev_y);
    for (int side = 0; side < 2; side++) {
        double x = side ? mir(moving->x) : moving->x;
        if (fabs(moving->x-pipes[side][4].x) < RAIL_OFFSET && (prev_y < SPIN_Y) != (moving->y < SPIN_Y))
            spinner(moving, side);
        if (x > 19 && x < 35 && prev_y < 448 && moving->y >= 448 && !game.returns[side]) {
            game.returns[side] = .7;
            add_score(500);
            sfx_tick();
        }
    }
    // A cold ramp still transports a ball across the bridge, without a bonus.
    for (int side = 0; side < ROUTES; side++) {
        Point entry = pipes[side][0], next = pipes[side][1];
        double dx = next.x-entry.x, dy = next.y-entry.y;
        double along = ((moving->x-entry.x)*dx + (moving->y-entry.y)*dy)/hypot(dx,dy);
        double across = ((moving->x-entry.x)*dy - (moving->y-entry.y)*dx)/hypot(dx,dy);
        double clearance = ramp_width(side,along)-BALL_R+.5;
        if (side == LEFT_ORBIT && across > 0) clearance += 4.5*(1-clampd(along/18,0,1));
        if (along >= 0 && along < 12 && fabs(across) <= clearance &&
            moving->vx*dx + moving->vy*dy > 0) {
            if (!moving->pipe_lock) {
                if (side != HAIRPIN) accept_assignment(side);
                else say("BONUS POCKET",1);
                add_score(side == HAIRPIN ? 5000 : 2000);
            }
            moving->pipe = side+1;
            moving->pipe_lock = true;
            moving->travel = moving->entry_distance = along;
            Point center = pipe_position(side,along);
            moving->entry_dx = moving->x-center.x;
            moving->entry_dy = moving->y-center.y;
            moving->speed = 215 + 85*tanh(hypot(moving->vx,moving->vy)/420);
            tone(160,1500,.4,.11,SAW,0);
            return;
        }
    }
}

static void ride_pipe(Ball *b, double dt) {
    int side = b->pipe-1;
    double prev = b->y;
    b->travel += dt*b->speed*.78;
    Point p = pipe_position(side,b->travel);
    // Ease glancing shots onto the centerline over the entrance straight.
    double weight = clampd(1-(b->travel-b->entry_distance)/14,0,1);
    b->x = p.x + weight*b->entry_dx;
    b->y = p.y + weight*b->entry_dy;
    b->vy = (p.y-prev)/dt;
    if (side != HAIRPIN && prev >= SPIN_Y && p.y < SPIN_Y && !game.tilt) spinner(b,side);
    if (b->travel < pipe_length(side)) return;
    b->pipe = 0;
    if (side == HAIRPIN) {
        b->elevated = true;
        b->vx = b->speed*.29;
        b->vy = b->speed*.68;
        return;
    }
    if (side == LEFT_ORBIT) {
        // A shallow feed across the top drops the ball between the lane posts.
        b->vx = 105 + (b->speed-215)*.23;
        b->vy = -48;
    } else {
        b->vx = -b->speed*.56;
        b->vy = -b->speed*.62;
    }
}

// The scoop routes a ball under the playfield, releasing it above the lanes.
// The third lock releases two more balls. Reserve the top exits until clear.
static void capture(Ball *b) {
    b->pull_in = PULL_TIME;
    b->tunnel = RETURN_TIME;
    b->vx = b->vy = 0;
    game.scoop_flash = SCOOP_COOLDOWN;
    if (live > 1) {
        game.jackpots++;
        add_score(25000*SDL_min(game.jackpots, 5));
        say("SUPER JACKPOT",1.3);
    } else if (++game.locks == LOCK_GOAL) {
        game.locks = game.jackpots = 0;
        game.save_time = game.shield_flash = game.drops_flash = 0;
        balls[1] = (Ball){.active=true, .tunnel=RETURN_TIME+.30};
        balls[2] = (Ball){.active=true, .tunnel=RETURN_TIME+.60};
        live = 3;
        say("MULTIBALL",2);
    } else {
        add_score(5000);
        char msg[24];
        snprintf(msg,sizeof msg,"LOCK %d OF %d",game.locks,LOCK_GOAL);
        say(msg,1.4);
    }
    sfx_start();
}

static void release_ball(Ball *b, double dt) {
    b->pull_in = fmax(0, b->pull_in-dt);
    b->tunnel -= dt;
    if (b->tunnel > 0) return;
    int lane = (int)(b-balls);
    double x = (lane_guide[lane]+lane_guide[lane+1])/2;
    for (int i = 0; i < live; i++) {
        Ball *other = &balls[i];
        if (other != b && !other->tunnel && hypot(x-other->x,190-other->y)<13) {
            b->tunnel = .05;
            return;
        }
    }
    // Aim each serve clear of the scoop so an unattended return cannot loop.
    static const double serve_vx[] = {-30, 20, -28};
    *b = (Ball){.x=x, .y=190, .vx=serve_vx[lane], .vy=125, .active=true};
}

static void collide_pair(Ball *a, Ball *b) {
    if (a->underpass || b->underpass || a->elevated != b->elevated || a->tunnel || b->tunnel || a->pipe || b->pipe) return;
    double dx = b->x-a->x, dy = b->y-a->y;
    double d = hypot(dx,dy);
    if (d >= 2*BALL_R) return;
    double nx = d ? dx/d : 1, ny = d ? dy/d : 0;
    double overlap = BALL_R-d/2;
    a->x -= nx*overlap; a->y -= ny*overlap;
    b->x += nx*overlap; b->y += ny*overlap;
    double closing = (a->vx-b->vx)*nx + (a->vy-b->vy)*ny;
    if (closing <= 0) return;
    double impulse = .96*closing;
    a->vx -= impulse*nx; a->vy -= impulse*ny;
    b->vx += impulse*nx; b->vy += impulse*ny;
}

static void move_ball(Ball *moving, double dt);

static void step(double dt) {
    game.time += dt;
    game.launch_fade = fmax(0,game.launch_fade-dt/.22);
    game.msg_t = fmax(0, game.msg_t - dt);
    game.shake = fmax(0, game.shake - dt);
    for (int i = 0; i < 2; i++) segs[sling[i]].flash = fmax(0, segs[sling[i]].flash - dt);
    segs[pocket_gate].flash = fmax(0, segs[pocket_gate].flash - dt);
    for (size_t i = 0; i < SDL_arraysize(bumpers); i++) bumpers[i].flash = fmax(0, bumpers[i].flash - dt);
    for (int i = 0; i < 2; i++) banks[i].flash = fmax(0, banks[i].flash - dt);
    lanes_flash = fmax(0, lanes_flash - dt);

    game.save_time = fmax(0, game.save_time - dt);
    if (game.state == OVER && game.time > 12) game.state = ATTRACT;
    for (size_t i = 0; i < SDL_arraysize(flippers); i++) update_flipper(&flippers[i], dt);
    if (!live) return;
    field_timers(dt);
    if (game.armor && segs[gate].on) game.boss_time += dt;
    game.boss_flash = fmax(0, game.boss_flash-dt);
    if (game.jackpot > 0 && segs[gate].on && !game.tilt && (game.jackpot -= dt) <= 0) {
        reset_missions();
        say("CORE CLOSED", 1.5);
    }
    for (int i = 0; i < live; i++)
        for (int j = i+1; j < live; j++) collide_pair(&balls[i], &balls[j]);
    // New balls are served on the next tick. Compact only after all moves.
    int count = live;
    for (int i = 0; i < count; i++) move_ball(&balls[i], dt);
    for (int i = live-1; i >= 0; i--) {
        if (balls[i].tunnel || balls[i].y <= (double)ART_H / UNIT + 12) continue;
        if (live == 1) { ball_lost(); break; }
        balls[i] = balls[--live];
        if (live == 1) say("SINGLE BALL", 1);
    }
}

// Ground-level balls follow the long orbit under the raised hairpin.
// Use its actual width and centerline for reverse travel as well.
static bool under_bridge(const Ball *b) {
    if (b->y < 281 || b->y > 337 || b->x > 64) return false;
    const Path *orbit = &routes[LEFT_ORBIT];
    for (int i = 1; i < orbit->count; i++) {
        Point a = orbit->p[i-1], c = orbit->p[i];
        if (b->y > a.y || b->y < c.y) continue;
        double x = lerp(a,c,(b->y-a.y)/(c.y-a.y)).x;
        return b->x < x + RAIL_OFFSET;  // The outside lane also passes under the deck.
    }
    return false;
}

// The pocket behind the left targets and the return lane below it. A ball
// belongs here however it got in: off the hairpin, down the cabinet wall below
// the bridge, or back up the inlane.
static bool in_pocket(const Ball *b) {
    if (b->x >= POCKET_X || b->y < POCKET_GATE_Y+BALL_R+1 || b->y >= RETURN_Y) return false;
    if (b->y > 398 && b->x > 34) return false;          // the tunnel mouth
    for (int i = deck_left; i < deck_right; i++) {      // the outlane below the return
        const Seg *g = &segs[i];
        if (b->y >= g->y1 && b->y <= g->y2 && b->x < g->x1+(b->y-g->y1)*(g->x2-g->x1)/(g->y2-g->y1)) return false;
    }
    return true;
}

static void move_ball(Ball *moving, double dt) {
    if (moving->tunnel) { release_ball(moving,dt); return; }
    dt = BALL_DT;
    // A short curved chute under the deck ends between the two drain rails.
    if (moving->underpass > 0) {
        moving->underpass = fmax(0,moving->underpass-dt);
        double t = 1-moving->underpass/CHUTE_TIME;
        moving->x = 11.5+(moving->chute_x-11.5)*(1-t)*(1-t);
        moving->y = moving->chute_y+(435-moving->chute_y)*t*t;
        moving->vx = 0;
        moving->vy = 300;
        return;
    }
    if (moving->pipe) { ride_pipe(moving,dt); return; }
    // Slow the launch without changing the integration steps used by skill shots.
    if (!segs[gate].on) {
        moving->launch_clock += GUIDED_PACE;
        if (moving->launch_clock < 1) return;
        moving->launch_clock -= 1;
    } else dt *= moving->elevated ? GUIDED_PACE : PACE;
    double prev_y = moving->y;
    moving->vy += GRAVITY * dt;
    moving->x += moving->vx * dt; moving->y += moving->vy * dt;
    if (!game.tilt && !game.scoop_flash && hypot(moving->x-SCOOP_X,moving->y-SCOOP_Y) <= SCOOP_RADIUS) {
        capture(moving);
        return;
    }
    // The free-spinning paddle absorbs speed on each downward crossing,
    // independently of the return switch's scoring cooldown.
    if (moving->x > 19 && moving->x < 35 && prev_y < 448 && moving->y >= 448) {
        double absorbed = fmax(0,moving->vy-75)*.68;
        moving->vy -= absorbed;
        game.rotor_speed = fmin(23,game.rotor_speed+absorbed*.1);
    }
    core_step(moving, prev_y);
    field_step(moving, prev_y);
    if (moving->pipe) return;
    if (moving->y > LANE_Y + 18 && moving->x < 182) game.skill = false;
    if (prev_y < LANE_Y && moving->y >= LANE_Y)
        for (int i = 0; i < 3; i++)
            if (moving->x > lane_guide[i] && moving->x < lane_guide[i + 1]) on_lane(i);
    if (!moving->elevated) moving->elevated = in_pocket(moving);
    bool below = !moving->elevated && ((moving->y >= POCKET_GATE_Y && moving->x < POCKET_X) || under_bridge(moving));
    for (int i = 0; i < nsegs; i++) {
        if (!segs[i].on) continue;
        if (!moving->elevated && i == pocket_gate) continue;
        if (i >= ramp_start[HAIRPIN] && i < ramp_end[HAIRPIN] && below) continue;
        hit_seg(moving, &segs[i]);
    }
    if (moving->elevated && moving->y >= RETURN_Y) moving->elevated = false;
    if (!moving->elevated && moving->x > 34 && moving->x <= TUNNEL_X && moving->vx < 0 &&
        moving->y >= 401 && moving->y <= 418) {
        moving->underpass = CHUTE_TIME;
        moving->chute_x = moving->x;
        moving->chute_y = moving->y;
    }
    for (size_t i = 0; i < SDL_arraysize(bumpers); i++)
        if (moving->elevated == (i >= 4)) hit_bumper(moving, &bumpers[i]);
    for (size_t i = 0; i < SDL_arraysize(flippers); i++) hit_flipper(moving, &flippers[i]);
    double sp = hypot(moving->vx, moving->vy);
    if (segs[gate].on && sp > MAX_SPEED) { moving->vx *= MAX_SPEED / sp; moving->vy *= MAX_SPEED / sp; }
    if (!segs[gate].on && moving->x < 172) {
        close_gate(true);
        if (game.save_available) game.save_time = 6;
    }

}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------
#include "display.h"

// VOID and the menu only use the first two colours, the other games all of them.
enum { BLACK, WHITE, TAR, DARK, GREY, STONE, ASPHALT1, ASPHALT2, SHADE, NAVY, BLUE, SKY1, SKY2, SKY3, MAUVE, RED,
       ORANGE, SALMON, PINK, YELLOW, SAND, CREAM, BROWN, ROOF, GRASS1, GRASS2, GREEN, PINEGREEN, LIME, HILL, CYAN, PURPLE, COLOURS };
static const Uint32 palette[COLOURS] = {
    0xFF000000, 0xFFFFFFFF, 0xFF1C1C24, 0xFF3C3C48, 0xFF747480, 0xFFB0B0B8, 0xFF54545C, 0xFF5C5C64, 0xFF402838, 0xFF101850,
    0xFF1848C0, 0xFF4088F0, 0xFF80B8F8, 0xFFC0E0F8, 0xFF7868A0, 0xFFE01820, 0xFFF07818, 0xFFF89080, 0xFFF0A8C0, 0xFFF8E030,
    0xFFD0A860, 0xFFF0DCA8, 0xFF704820, 0xFFB04830, 0xFF38A038, 0xFF309030, 0xFF287830, 0xFF104820, 0xFF80E040, 0xFF407858, 0xFF30D0E8, 0xFFA040D0,
};
static void to_pixels(Uint32 *px) {
    for (int i = 0; i < W * H; i++) px[i] = palette[buf[i]];
}

// ---------------------------------------------------------------------------
// Headless modes
// ---------------------------------------------------------------------------
#include "racer.h"
#include "comb.h"
#include "floe.h"
#include "abyss.h"
#include "glim.h"
#include "kettle.h"
#include "tump.h"
#include "magpie.h"
#include "plop.h"
#include "umzug.h"
#include "games.h"
#include "settings.h"

static bool rules_test(void) {
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "Failed: %s\n", #expr); return false; } } while (0)
    start_game();
    close_gate(true);
    CHECK(gate_fade == 0);
    field_timers(GATE_FADE_TIME/2);
    CHECK(gate_fade == .5);
    field_timers(GATE_FADE_TIME);
    CHECK(gate_fade == 1);
    balls[0] = (Ball){.active=true,.x=27,.y=447.9,.vy=300};
    step(SUB_DT);
    CHECK(balls[0].vy > 75 && balls[0].vy < 150 && game.rotor_speed > 0);
    CHECK(segs[divider_end].x1 == segs[ramp_start[HAIRPIN]].x1);
    CHECK(segs[divider_end].y1 == segs[ramp_start[HAIRPIN]].y1);

    // A ground ball rolling back down the orbit must pass below the bridge.
    start_game();
    close_gate(true);
    balls[0] = (Ball){.active=true,.x=27,.y=288,.vx=65,.vy=185};
    for (int tick=0; tick<TICK_HZ && balls[0].y<355; tick++) step(SUB_DT);
    CHECK(balls[0].y >= 355 && fabs(balls[0].x-pipes[LEFT_ORBIT][0].x)<6);

    // A shot from the right sling can run under the deck and drain.
    start_game();
    close_gate(true);
    balls[0] = (Ball){.active=true,.x=120,.y=432,.vx=210,.vy=-55};
    bool kicked = false, crossed = false, drained = false;
    for (int i=0; i<3*TICK_HZ && game.ball_no==1; i++) {
        step(SUB_DT);
        kicked |= segs[sling[1]].flash > 0;
        crossed |= balls[0].underpass > 0;
        drained |= balls[0].x < 19 && balls[0].y > 460;
    }
    CHECK(kicked && crossed && drained && game.ball_no == 2);
    Ball high = {.elevated=true,.x=25,.y=410,.vx=100};
    Ball low = {.x=30,.y=410,.vx=-100};
    collide_pair(&high,&low);
    CHECK(high.vx == 100 && low.vx == -100);

    const Seg *outer = &segs[ramp_end[HAIRPIN]-1];
    const Seg *inner = &segs[ramp_end[HAIRPIN]-routes[HAIRPIN].count];
    CHECK(outer->x2 == 4 && inner->x2 == segs[pocket_gate+1].x1);
    CHECK(inner->y2 == segs[pocket_gate+1].y1);

    const Seg *mouth = &segs[ramp_start[LEFT_ORBIT]];
    CHECK(mouth->x1 == inner->x2 && mouth->y1 == inner->y2);
    balls[0] = (Ball){.active=true,.x=52,.y=360,.vy=-200};
    for (int i=0; i<80 && !balls[0].pipe; i++) step(SUB_DT);
    CHECK(balls[0].pipe == LEFT_ORBIT+1);

    // A ball driven back up the inlane plays the pocket's bumpers and stays below its gate.
    for (int speed = 150; speed <= 600; speed += 50) {
        start_game();
        close_gate(true);
        balls[0] = (Ball){.active=true,.x=27,.y=462,.vy=-speed};
        for (int tick = 0; tick < 5*TICK_HZ && balls[0].y < 470; tick++) {
            step(SUB_DT);
            CHECK(balls[0].y >= POCKET_GATE_Y+BALL_R-1 && (balls[0].y >= RETURN_Y || balls[0].elevated));
        }
        CHECK(speed < 400 || game.hits);
    }

    // Strike each visible rail segment from inside and outside at full speed.
    for (int side = 0; side < ROUTES; side++) {
        CHECK(ramp_end[side] > ramp_start[side]);
        for (double d = 0; d < pipe_length(side); d += .5) {
            Point p = pipe_position(side,d);
            Ball probe = {.x=p.x,.y=p.y};
            for (int i = 0; i < nsegs; i++) {
                if (side == LEFT_ORBIT && i >= ramp_start[HAIRPIN] && i < ramp_end[HAIRPIN]) continue;
                if (side == HAIRPIN && (i == pocket_gate || (i >= ramp_start[LEFT_ORBIT] && i < ramp_end[LEFT_ORBIT]))) continue;
                hit_seg(&probe,&segs[i]);
            }
            CHECK(probe.x == p.x && probe.y == p.y);
        }
        for (int i = ramp_start[side]; i < ramp_end[side]; i++) {
            Seg *rail = &segs[i];
            CHECK(rail->on && rail->target < 0);
            double dx = rail->x2-rail->x1, dy = rail->y2-rail->y1;
            double x = (rail->x1+rail->x2)/2, y = (rail->y1+rail->y2)/2;
            for (int sign = -1; sign <= 1; sign += 2) {
                double nx = sign*dy/hypot(dx,dy), ny = -sign*dx/hypot(dx,dy);
                double offset = BALL_R - PACE*MAX_SPEED*BALL_DT;
                Ball test = {.x=x+offset*nx,.y=y+offset*ny,.vx=-MAX_SPEED*nx,.vy=-MAX_SPEED*ny};
                hit_seg(&test,rail);
                CHECK(test.vx*nx+test.vy*ny > 0);
                CHECK((test.x-x)*nx+(test.y-y)*ny >= BALL_R-1e-6);
            }
        }
    }
    start_game();
    close_gate(true);
    for (int side = 0; side < 2; side++) {
        Point entry = pipes[side][0];
        balls[0] = (Ball){.active=true,.x=entry.x,.y=entry.y,.vy=-120};
        step(SUB_DT);
        CHECK(balls[0].pipe == side+1 && balls[0].pipe_lock);
        for (int tick = 0; tick < 720 && balls[0].pipe; tick++) step(SUB_DT);
        CHECK(!balls[0].pipe && balls[0].x == pipes[side][8].x && balls[0].vy < 0);
        CHECK(game.spin[side] > 0 && game.combo > 0);
        int score = game.score;
        balls[0].x = entry.x; balls[0].y = entry.y; balls[0].vx = 0; balls[0].vy = -120;
        step(SUB_DT);
        CHECK(balls[0].pipe == side+1 && game.score == score);
        balls[0].pipe = 0;
    }
    CHECK(game.frenzy > 0);
    int before = game.score;
    for (int i = 0; i < 3; i++) {
        balls[0].x = stars[i].x; balls[0].y = stars[i].y;
        step(SUB_DT);
    }
    CHECK(game.score == before+16500 && game.star_flash > 0);
    for (int i = 0; i < 4; i++) {
        balls[0].x = letters_x[i]; balls[0].y = DROP_Y;
        step(SUB_DT);
        CHECK(game.down[i] && game.shield == (i == 3));
    }
    CHECK(balls[0].pipe_lock);
    balls[0].x = CX; balls[0].y = 460; step(SUB_DT);
    CHECK(!balls[0].pipe_lock);
    balls[0].x = CX; balls[0].y = 515.9; balls[0].vy = 120;
    step(SUB_DT);
    CHECK(!game.shield && balls[0].vy < 0 && game.ball_no == 1);
    for (int i = 0; i < 4; i++) CHECK(!game.down[i]);
    balls[0].y = 515.9; balls[0].vy = 120;
    step(SUB_DT);
    CHECK(balls[0].vy > 0);

    // A glancing shot can clear the lip before it settles between the rails.
    for (int side = LEFT_ORBIT; side <= HAIRPIN; side++) {
        start_game();
        close_gate(true);
        Point p = pipe_position(side,8);
        balls[0] = (Ball){.active=true,.x=p.x+3,.y=p.y,.vy=-175};
        step(SUB_DT);
        CHECK(balls[0].pipe == side+1 && balls[0].travel >= 5);
        step(SUB_DT);
        CHECK(fabs(balls[0].x-p.x-3) < 1);
    }

    // Follow the exits through free flight across the speed range.
    for (int side = 0; side < ROUTES; side++) {
        for (int speed = 100; speed <= 1100; speed += 100) {
            start_game();
            close_gate(true);
            Point entry = pipes[side][0];
            balls[0] = (Ball){.active=true, .x=entry.x, .y=entry.y, .vy=-speed};
            step(SUB_DT);
            CHECK(balls[0].pipe == side+1);
            for (int tick = 0; tick < 720 && balls[0].pipe; tick++) step(SUB_DT);
            CHECK(!balls[0].pipe);
            for (int tick = 0; tick < 160; tick++) step(SUB_DT);
            if (side == LEFT_ORBIT) {
                CHECK(!game.hits && balls[0].x > 68);
                for (int tick=0; tick<TICK_HZ && !game.relays; tick++) step(SUB_DT);
                CHECK(game.relays == 1);
            }
            else if (side == RIGHT_ORBIT) CHECK((game.collected & 2) || game.star_flash > 0);
            else {
                CHECK(game.score >= 5000);
                for (int tick = 0; tick < TICK_HZ*8 && balls[0].elevated; tick++) {
                    CHECK(balls[0].x < POCKET_X && balls[0].y >= 337);
                    step(SUB_DT);
                }
                CHECK(!balls[0].elevated && balls[0].y < 435 && !balls[0].underpass);
                for (int tick=0; tick<960 && !game.returns[0]; tick++) step(SUB_DT);
                CHECK(game.returns[0] && balls[0].x < 35);
            }
        }
    }

    start_game();
    accept_assignment(PATROL);
    accept_assignment(INTERCEPT);
    assignment_hit(INTERCEPT);
    CHECK(game.remaining == 4 && game.assignment == PATROL);
    for (int i = 0; i < 4; i++) assignment_hit(PATROL);
    CHECK(game.rank == 1 && game.score == 20000 && !game.remaining);
    accept_assignment(INTERCEPT);
    field_timers(31);
    CHECK(game.remaining == 2 && game.deadline == 30);
    close_gate(true);
    game.jackpot = 25;
    field_timers(31);
    assignment_hit(INTERCEPT);
    CHECK(game.remaining == 2 && game.deadline == 30);
    game.jackpot = 0;
    field_timers(31);
    CHECK(!game.remaining && game.rank == 1);
    accept_assignment(INTERCEPT);
    on_target(0); on_target(1);
    CHECK(game.rank == 2 && !game.remaining);
    for (int i = 0; i < RANK_LIGHTS; i++) {
        accept_assignment(INTERCEPT);
        assignment_hit(INTERCEPT); assignment_hit(INTERCEPT);
    }
    CHECK(game.rank == RANK_LIGHTS && !game.remaining);
    balls[0] = (Ball){.active=true,.x=90,.y=390,.vx=1100};
    step(SUB_DT);
    CHECK(fabs(hypot(balls[0].vx,balls[0].vy)-MAX_SPEED)<.001);

    // Test the actual launch path at three representative charge levels.
    const double strengths[] = { 1, .5, .1 };
    for (int i = 0; i < 3; i++) {
        start_game();
        launch(strengths[i]);
        for (int tick = 0; tick < 5*TICK_HZ && !game.relays; tick++) step(SUB_DT);
        CHECK(lanes[i] && game.relays == 1);
        CHECK(game.score >= (i == 1 ? 3500 : 1000));
    }
    game.locks = LOCK_GOAL-1;
    accept_assignment(PATROL);
    game.collected = 3;
    game.down[0] = game.shield = targets[0].lit = true;
    game.bank_mask = 1;
    ball_lost();
    CHECK(game.ball_no == 1 && !game.save_available && !game.skill);
    CHECK(game.locks == LOCK_GOAL-1 && game.remaining && game.shield && game.relays == 1);
    ball_lost();
    CHECK(game.ball_no == 2 && !game.relays && !lanes[2]);
    CHECK(!game.locks && !game.remaining && !game.deadline && !game.collected);
    CHECK(!game.shield && !game.down[0] && !targets[0].lit && !game.bank_mask);
    on_lane(2);
    CHECK(game.relays == 1);
    on_lane(0); on_lane(1);
    CHECK(game.relays == RELAYS && game.mult == 3);
    on_target(0); on_target(0); on_target(1); on_target(2);
    CHECK(game.scans == SCANS && game.mult == 5 && !game.jackpot);
    for (int i = 0; i < PULSES; i++) advance(&game.hits, PULSES);
    CHECK(game.jackpot == 25 && game.mult == 6);
    step(SUB_DT);
    CHECK(game.jackpot == 25);
    close_gate(true);
    balls[0].x = CX; balls[0].y = CORE_Y - .1; balls[0].vy = 200;
    step(SUB_DT);
    CHECK(game.jackpot > 0 && game.sector == 1);
    int score = game.score;
    balls[0].vy = -200;
    step(SUB_DT);
    CHECK(!game.jackpot && game.sector == 2 && game.score == score + 300000);
    CHECK(!game.hits && !game.scans && !game.relays);
    CHECK(game.armor == 3);
    on_lane(0);
    CHECK(game.relays == 0);
    const Point contacts[] = {{0,-14},{-19,0},{19,0},{0,9}};
    for (int i = 0; i < 4; i++) {
        game.armor = 3;
        game.boss_flash = 0;
        double x = contacts[i].x, y = contacts[i].y;
        Ball shot = {.x=boss_x()+x,.y=CORE_Y+y,.vx=-10*x,.vy=-10*y};
        core_step(&shot,shot.y);
        CHECK(game.armor == 2 && shot.vx*x+shot.vy*y > 0);
        core_step(&shot,shot.y);
        CHECK(game.armor == 2);
    }
    for (int i = 1; i >= 0; i--) {
        balls[0] = (Ball){.active=true,.x=100,.y=250};
        while (game.boss_flash > 0) step(SUB_DT);
        balls[0].x = boss_x(); balls[0].y = CORE_Y+9;
        balls[0].vx = 0; balls[0].vy = -125;
        step(SUB_DT);
        CHECK(game.armor == i && balls[0].vy > 0);
    }
    game.jackpot = SUB_DT;
    step(SUB_DT);
    CHECK(!game.jackpot && game.sector == 2);
    game.mult = 9;
    for (int i = 0; i < PULSES; i++) advance(&game.hits, PULSES);
    CHECK(game.mult == 9);
    nudge(1); nudge(-1); nudge(1);
    score = game.score;
    add_score(1000);
    CHECK(game.tilt && game.score == score);
    ball_lost();
    CHECK(!game.tilt && game.ball_no == 3);
    ball_lost();
    CHECK(game.state == OVER && game.hi == score);
    game.time = 2;
    press_start();
    CHECK(game.ball_no == 1 && game.mult == 1 && !game.hits && !game.score);
    // Three scoop shots start multiball. Verify staggered serves and that
    // simultaneous drains only cost a turn once all balls are gone.
    close_gate(true);
    balls[0] = (Ball){.active=true,.x=SCOOP_X+10,.y=SCOOP_Y,.vy=120};
    step(SUB_DT);
    CHECK(!balls[0].tunnel && !game.locks);
    for (int i = 0; i < LOCK_GOAL; i++) {
        balls[0].vx = 0; balls[0].vy = i ? -120 : 120;
        balls[0].x = SCOOP_X; balls[0].y = SCOOP_Y + (i ? 9 : -9);
        step(SUB_DT);
        CHECK(balls[0].tunnel > 0 && live == (i == 2 ? 3 : 1));
        CHECK(game.locks == (i+1)%3);
        for (int t = 0; t < TICK_HZ/2; t++) step(SUB_DT);
        CHECK(balls[0].pull_in > 0 && balls[1].pull_in == 0 && balls[2].pull_in == 0);
        for (int t = 0; t < TICK_HZ*2/5; t++) step(SUB_DT);
        CHECK(!balls[0].pull_in && balls[0].tunnel > 0);
        for (int t = 0; t < TICK_HZ*21/100; t++) step(SUB_DT);
        CHECK(!balls[0].tunnel && game.scoop_flash > 0);
        if (live == 1) {
            Ball early = {.x=SCOOP_X,.y=SCOOP_Y,.vy=120};
            move_ball(&early,SUB_DT);
            CHECK(!early.tunnel);
            for (int t=0; t<TICK_HZ*2/5; t++) step(SUB_DT);
            CHECK(!game.scoop_flash);
        }
    }
    CHECK(balls[1].tunnel && balls[2].tunnel);
    CHECK(!game.save_time);
    for (int i=0; i<4; i++) {
        Ball probe = {.x=letters_x[i],.y=DROP_Y,.vy=100};
        field_step(&probe,DROP_Y-1);
        CHECK(!game.down[i] && probe.vy == 100);
    }
    CHECK(!game.shield);
    game.shield = true;
    Ball drain = {.x=CX,.y=516,.vy=125};
    field_step(&drain,515);
    CHECK(game.shield && drain.vy > 0);
    for (int t = 0; t < TICK_HZ*5/8; t++) step(SUB_DT);
    CHECK(live == 3 && !balls[1].tunnel && !balls[2].tunnel);
    balls[1].vx = 120; balls[1].vy = 0; balls[1].x = SCOOP_X-9; balls[1].y = SCOOP_Y;
    step(SUB_DT);
    Ball second = {.x=SCOOP_X+9,.y=SCOOP_Y,.vx=-120};
    move_ball(&second,SUB_DT);
    CHECK(game.jackpots == 1 && !second.tunnel);
    game.hits = 2;
    balls[0].y = balls[2].y = 550;
    step(SUB_DT);
    CHECK(live == 1 && game.ball_no == 1 && balls[0].tunnel && game.hits == 2);
    field_step(&drain,515);
    CHECK(!game.shield && drain.vy < 0);
    balls[0].tunnel = 0; balls[0].y = 550;
    step(SUB_DT);
    CHECK(game.ball_no == 2);
    for (int i = 0; i < 6; i++) on_target(i);
    CHECK(game.extra && !game.hits);
    game.armor = 1;
    game.locks = 2;
    game.rank = 2;
    score = game.score;
    ball_lost();
    CHECK(!game.armor && !game.locks && !game.scans && !game.scanned[0]);
    CHECK(game.score == score && game.rank == 2 && game.extra_awarded);
    CHECK(!game.extra && game.ball_no == 2);
    Ball a = {.x=90,.vx=100}, b = {.x=99,.vx=-100};
    collide_pair(&a,&b);
    CHECK(a.vx < 0 && b.vx > 0 && b.x-a.x >= 2*BALL_R);
    game.armor = 2;
    game.boss_flash = .2;
    game.boss_time = 3;
    game.save_time = 0;
    ball_lost();
    CHECK(game.ball_no == 3 && !game.armor && !game.boss_flash && !game.boss_time);
    close_gate(true);
    step(SUB_DT);
    CHECK(!game.armor && !game.jackpot);

    // A return should reach the lower field without automatically locking again.
    start_game();
    close_gate(true);
    balls[0] = (Ball){.active=true,.x=SCOOP_X+9,.y=SCOOP_Y,.vx=-120};
    step(SUB_DT);
    CHECK(game.locks == 1 && balls[0].tunnel);
    for (int i=0; i<TICK_HZ*6 && balls[0].y<454; i++) step(SUB_DT);
    CHECK(live == 1 && game.locks == 1 && balls[0].y >= 454);
    puts("rules passed");
    return true;
#undef CHECK
}

// Did the ball's centre pass through this wall?
static bool crossed(const Ball *a, const Ball *b, const Seg *s) {
    double wx = s->x2-s->x1, wy = s->y2-s->y1, dx = b->x-a->x, dy = b->y-a->y;
    return (wx*(a->y-s->y1)-wy*(a->x-s->x1)) * (wx*(b->y-s->y1)-wy*(b->x-s->x1)) < 0
        && (dx*(s->y1-a->y)-dy*(s->x1-a->x)) * (dx*(s->y2-a->y)-dy*(s->x2-a->x)) < 0;
}

// Fire balls from all over the table with busy flippers. None may pass a wall,
// sink into a bumper, leave the cabinet or stay in one place.
static bool leak_test(void) {
    unsigned n = 0;
#define RANDOM(a,b) ((a)+((b)-(a))*(noise(++n)%10007/10007.))
    static const Point from[] = {{27,460},{11.5,500},{10,320},{23,345},{70,430},{93,330},{160,430},{95,180},{120,480}};
    for (int shot = 0; shot < 540; shot++) {
        start_game();
        close_gate(true);
        live = shot%4 == 3 ? 3 : 1;
        for (int i = 0; i < live; i++) {
            Point p = from[(shot+i)%SDL_arraysize(from)];
            double angle = RANDOM(0,2*PI), speed = RANDOM(50,MAX_SPEED);
            balls[i] = (Ball){.active=true,.x=p.x,.y=p.y,.vx=speed*cos(angle),.vy=speed*sin(angle)};
        }
        double rest = 0, rx = 0, ry = 0;
        for (int tick = 0; tick < 12*TICK_HZ && game.ball_no == 1; tick++) {
            if (tick%60 == 0) for (int i = 0; i < 2; i++) flippers[i].pressed = RANDOM(0,1) < .5;
            Ball old[3];
            int count = live;
            memcpy(old, balls, sizeof old);
            step(SUB_DT);
            if (live != count || game.ball_no != 1) continue;
            for (int k = 0; k < live; k++) {
                const Ball *a = &old[k], *b = &balls[k];
                if (a->tunnel || a->pipe || a->underpass || b->tunnel || b->pipe || b->underpass || (a->y > 530 && b->y < 530)) continue;
                bool bad = !isfinite(b->x+b->y) || b->x < 7 || b->x > 193;
                for (int i = 0; i < nsegs && !bad; i++) {
                    bool bridge = i >= ramp_start[HAIRPIN] && i < ramp_end[HAIRPIN];
                    if (!segs[i].on || (!b->elevated && (i == pocket_gate || (bridge && under_bridge(b))))) continue;
                    bad = crossed(a,b,&segs[i]);
                }
                for (size_t i = 0; i < SDL_arraysize(bumpers); i++)
                    bad |= hypot(b->x-bumpers[i].x,b->y-bumpers[i].y) < bumpers[i].r+BALL_R-2.5;
                if (bad) {
                    fprintf(stderr,"Leak in shot %d: (%.2f,%.2f) to (%.2f,%.2f)\n",shot,a->x,a->y,b->x,b->y);
                    return false;
                }
            }
            if (hypot(balls[0].x-rx,balls[0].y-ry) > 6 || balls[0].tunnel) { rx = balls[0].x; ry = balls[0].y; rest = 0; }
            else if ((rest += SUB_DT) > 6) { fprintf(stderr,"Ball stuck at (%.1f,%.1f)\n",rx,ry); return false; }
        }
    }
    flippers[0].pressed = flippers[1].pressed = false;
    puts("walls hold");
    return true;
#undef RANDOM
}

// Tells the updater whether someone is playing.
#define ABANDONED 600            // seconds without a button before a waiting game no longer counts
static const char *state_file;
static double untouched;         // seconds since the last button or tap
static int player_state(void) {
    // The open menu counts as playing: no restart while someone types a password.
    if (!settings_open() && play_state() != PLAYING) return play_state();
    return untouched < ABANDONED ? PLAYING : ATTRACT;
}

// Plays Comb through its buttons and by itself.
static bool comb_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"comb_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, fire[PAD_COUNT] = { [PAD_LAUNCH] = true };
    const bool left[PAD_COUNT] = { [PAD_LEFT] = true };
    app = COMB_GAME;
    comb_title();
    comb_input(none, false, .01); comb_input(start, false, .01);
    CHECK(play_state() == PLAYING);
    // Neighbours know each other, in even and in odd columns.
    for (int c = 3; c < 5; c++) for (int d = 0; d < 6; d++) {
        int u, v, x, y;
        comb_beside(c, 5, d, &u, &v); comb_beside(u, v, (d+3)%6, &x, &y);
        CHECK(x == c && y == 5);
    }
    // Six turns bring every shape back.
    for (int shape = 0; shape < 3; shape++) {
        Trio t = comb.now = (Trio){ .shape = shape, .c = 4, .r = 5, .col = { 1, 2, 3 } };
        for (int i = 0; i < 6; i++) CHECK(turn_trio());
        CHECK(!memcmp(&t, &comb.now, sizeof t));
    }
    // START turns once per press. LAUNCH drops within a fraction of a second.
    comb_input(none, false, .001);
    for (int i = 0; i < 5; i++) comb_input(start, false, .001);
    CHECK(comb.now.turn == 1);
    comb.now = (Trio){ .shape = 0, .turn = 0, .c = 2, .r = 1, .col = { 1, 2, 3 } };       // one above the pivot, one right of it
    comb_input(none, false, .001);
    int frames = 0;
    for (; !comb.cell[COMB_H-1][2] && frames < 60; frames++) comb_input(fire, false, 1/60.);
    CHECK(frames >= 8 && frames <= 25);
    for (int i = 0; i < 40; i++) comb_input(fire, false, 1/60.);
    CHECK(comb.cell[COMB_H-1][2] == 1 && comb.cell[COMB_H-2][2] == 2 && comb.cell[COMB_H-1][3] == 3 && comb.drop <= 0);
    // It starts briskly and only gets faster.
    CHECK(comb_pace(1) < .65);
    for (int i = 1; i < 20; i++) CHECK(comb_pace(i+1) <= comb_pace(i));
    // A held flipper runs to the wall. A paused game stands still.
    memset(comb.cell, 0, sizeof comb.cell);
    comb.now = (Trio){ .shape = 0, .c = 6, .r = 3, .col = { 1, 2, 3 } };
    comb_input(none, false, .001); comb_input(left, false, .001);
    CHECK(comb.now.c == 5);
    for (int i = 0; i < 60; i++) comb_input(left, false, .01);
    CHECK(comb.now.c == 0);
    Trio still = comb.now;
    for (int i = 0; i < 500; i++) comb_input(left, true, .01);
    CHECK(!memcmp(&still, &comb.now, sizeof still));
    // Three of a colour stay, a fourth makes honey, and what lies above comes down.
    start_comb();
    comb.cell[COMB_H-1][0] = comb.cell[COMB_H-1][1] = comb.cell[COMB_H-1][2] = 1;
    CHECK(!find_ripe());
    comb.cell[COMB_H-2][0] = 1; comb.cell[COMB_H-3][0] = 2;
    CHECK(find_ripe() == 4);
    comb.chain = 1; take_honey();
    CHECK(comb.cell[COMB_H-1][0] == 2 && !comb.cell[COMB_H-2][0] && !comb.cell[COMB_H-1][1] && comb.honey == 4 && comb.score == 40);
    // Jelly takes the colour that helps.
    memset(comb.cell, 0, sizeof comb.cell); memset(comb.off, 0, sizeof comb.off);
    comb.cell[COMB_H-1][4] = comb.cell[COMB_H-1][5] = comb.cell[COMB_H-1][6] = 3; comb.cell[COMB_H-2][4] = ROYAL;
    CHECK(find_ripe() == 4 && comb.cell[COMB_H-2][4] == 3);
    // The robot lasts, and dropping everything in one place ends the game.
    start_comb();
    comb.seed = 1;
    int trios = 0;
    for (; trios < 700 && comb.state == PLAYING; trios++) { comb_robot(); comb_settle(); }
    printf("comb: %d trios, %d cells of honey, level %d, score %d\n", trios, comb.honey, comb.level, comb.score);
    CHECK(comb.honey > 800 && comb.level == 20);
    start_comb();
    comb.hi = 0;
    for (int i = 0; i < 60*900 && comb.state == PLAYING; i++) comb_input(none, false, 1/60.);
    CHECK(play_state() == OVER && comb.hi == comb.score);
    comb_input(start, false, .01);
    CHECK(play_state() == OVER);                           // not before one second
    for (int i = 0; i < 110; i++) comb_input(none, false, .01);
    comb_input(start, false, .01);
    CHECK(play_state() == PLAYING);
    // Taking the pictures for the menu leaves nothing behind.
    game.hi = 123; comb.hi = 45; floe.hi = 67; aby.hi = 89; glim.hi = 12; ket.hi = 34; tump.hi = 56; mag.hi = 78; plop.hi = 4; van.hi = 90; race.choice = SPA; app = VOID_GAME;
    bool keep = persist_hi;
    take_shots();
    CHECK(game.hi == 123 && comb.hi == 45 && floe.hi == 67 && aby.hi == 89 && glim.hi == 12 && ket.hi == 34 && tump.hi == 56 && mag.hi == 78 && plop.hi == 4 && van.hi == 90 && race.choice == SPA && app == VOID_GAME && persist_hi == keep);
    demo_glim();
    CHECK(glim.score >= 6 && glim.state == PLAYING);       // even with a button held before
    glim_title();
    CHECK(game.state == ATTRACT && race.state == ATTRACT && comb.state == ATTRACT && floe.state == ATTRACT && aby.state == ATTRACT && glim.state == ATTRACT && ket.state == ATTRACT && tump.state == ATTRACT && mag.state == ATTRACT && plop.state == ATTRACT && van.state == ATTRACT && !live);
    game.hi = comb.hi = floe.hi = aby.hi = glim.hi = ket.hi = tump.hi = mag.hi = plop.hi = van.hi = 0;
    return true;
#undef CHECK
}

// Flies Floe through its buttons and by itself.
static bool floe_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"floe_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, up[PAD_COUNT] = { [PAD_START] = true }, rope[PAD_COUNT] = { [PAD_LAUNCH] = true };
    const double dt = 1/60.;
    app = FLOE_GAME;
    floe_title();
    floe_input(none, false, dt); floe_input(up, false, dt);
    CHECK(play_state() == PLAYING && animals(ON_ICE) == ANIMALS && floe.ships == SHIPS);
    // It rises while START is held, sinks without harm and floats.
    for (int i = 0; i < 60*8; i++) floe_input(up, false, dt);
    CHECK(floe.y == FLOE_CEILING);
    double still = floe.y;
    for (int i = 0; i < 100; i++) floe_input(up, true, dt);
    CHECK(floe.y == still);
    floe.x = floe.ice[0].x; floe.gull_t = 1e9;
    for (int i = 0; i < CLOUDS; i++) floe.cloud[i].rest = 1e9;
    for (int i = 0; i < 60*8; i++) floe_input(none, false, dt);
    CHECK(floe.y == 12 && floe.ships == SHIPS);
    // Both animals of a floe come up the rope and are let down at home.
    start_floe();
    floe.gull_t = 1e9;
    for (int i = 0; i < CLOUDS; i++) floe.cloud[i].rest = 1e9;
    floe.x = floe.ice[0].x;
    for (int i = 0; i < 60*3; i++) { floe.y = 60; floe.vy = 0; floe_input(rope, false, dt); }
    CHECK(animals(IN_BASKET) == 2 && floe.rope == ROPE_MAX);
    floe.x = HOME_X;
    for (int i = 0; i < 60; i++) { floe.y = 90; floe.vy = 0; floe_input(rope, false, dt); }
    CHECK(animals(SAFE_HOME) == 2 && floe.score == 225);
    // No more than six fit in.
    for (int i = 0; i < BASKET; i++) floe.who[i].state = IN_BASKET;
    floe.who[8].state = SWIMMING; floe.who[8].t = 9; floe.who[8].x = floe.x = 300;
    for (int i = 0; i < 60; i++) { floe.y = 60; floe.vy = 0; floe_input(rope, false, dt); }
    CHECK(animals(IN_BASKET) == BASKET && floe.who[8].state == SWIMMING);
    // Lightning gives a warning, costs the airship, and whoever was aboard swims.
    floe.safe = 0; floe.cloud[0].x = floe.x; floe.cloud[0].rest = 0;
    floe_input(none, false, dt);
    CHECK(floe.cloud[0].charge > 1);
    for (int i = 0; i < 60*1.6; i++) floe_input(none, false, dt);
    CHECK(floe.gone > 0 && floe.ships == SHIPS-1 && !animals(IN_BASKET) && animals(SWIMMING) == BASKET+1);
    for (int i = 0; i < 60*2.4; i++) floe_input(none, false, dt);
    CHECK(floe.gone <= 0 && fabs(floe.x-HOME_X) < 1 && floe.safe > 1);
    // A melting floe puts its animals into the water, and in the end they swim off.
    floe.ice[7].life = .01;
    floe_input(none, false, dt); floe_input(none, false, dt);
    CHECK(floe.who[14].state == SWIMMING && floe.who[15].state == SWIMMING);
    for (int i = 0; i < 60*(SWIM_TIME+1); i++) floe_input(none, false, dt);
    CHECK(floe.who[14].state == SWAM_OFF);
    // The last airship ends the game.
    floe.ships = 1; floe.safe = 0; floe.gone = 0; floe.hi = 5; floe.score = 6;
    floe_crash();
    for (int i = 0; i < 60*2.4; i++) floe_input(none, false, dt);
    CHECK(play_state() == OVER && floe.record && floe.hi == 6);
    // The robot gets through the first night.
    int won = 0, home = 0;
    for (int run = 0; run < 6; run++) {
        bool b[PAD_COUNT];
        start_floe();
        floe.seed = 100u*(unsigned)run+1; new_night();
        int i = 0;
        for (; i < 60*400 && floe.state == PLAYING && floe.done <= 0; i++) {
            floe_robot(b); floe_input(b, false, dt);
            CHECK(floe.x >= 30 && floe.x <= SEA_W-30 && floe.y <= FLOE_CEILING && floe.cam >= -1 && floe.cam <= SEA_W-RW+1);
            CHECK(animals(IN_BASKET) <= BASKET);
        }
        home += animals(SAFE_HOME); won += floe.done > 0 && animals(SAFE_HOME)*2 >= ANIMALS;
        printf("floe: %d safe, %d gone, %d ships, %d s, score %d\n", animals(SAFE_HOME), animals(SWAM_OFF), floe.ships, i/60, floe.score);
        if (floe.done > 0) { for (i = 0; i < 60*5; i++) floe_input(none, false, dt); CHECK(floe.night == 2 || floe.state == OVER); }
    }
    CHECK(won >= 5 && home > 6*11);
    floe.hi = 0;
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Plays Abyss through its buttons and by itself.
static bool abyss_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"abyss_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, fire[PAD_COUNT] = { [PAD_LAUNCH] = true };
    const bool left[PAD_COUNT] = { [PAD_LEFT] = true };
    const double dt = 1/60.;
    app = ABYSS_GAME;
    aby_title();
    aby_input(none, false, dt); aby_input(start, false, dt);
    CHECK(play_state() == PLAYING && aby.stage == 1 && aby.left == SUBS && aby.bombs == 2);
    // All of them find their place, each its own.
    aby.dive = 1e9; aby.safe = 1e9;
    for (int i = 0; i < 60*22; i++) aby_input(none, false, dt);
    for (int i = 0; i < SHOAL; i++) {
        const Creature *e = &aby.fish[i];
        CHECK(e->state == PARKED && e->x > 8 && e->x < RW-8 && e->y > ABY_TOP+8 && e->y < 200);
        for (int k = 0; k < i; k++) CHECK(hypot(e->x-aby.fish[k].x, e->y-aby.fish[k].y) > 12);
    }
    // The submarine stays inside, a paused game stands still, a held button keeps shooting.
    for (int i = 0; i < 180; i++) aby_input(left, false, dt);
    CHECK(aby.x == 10);
    double still = aby.clock;
    aby_input(left, true, dt);
    CHECK(aby.clock == still);
    aby.x = aby.fish[0].x;
    for (int i = 0; i < 180; i++) aby_input(fire, false, dt);
    CHECK(aby.hits > 0 && aby.score >= 50);
    // A bomb hits whoever flies and nobody else.
    Creature *angler = NULL, *jelly = NULL;
    for (int i = 0; i < SHOAL; i++) {
        if (aby.fish[i].kind == ANGLER && !angler) angler = &aby.fish[i];
        if (aby.fish[i].kind == JELLY && aby.fish[i].state == PARKED) jelly = &aby.fish[i];
    }
    int parked = 0, after = 0;
    for (int i = 0; i < SHOAL; i++) parked += aby.fish[i].state == PARKED;
    jelly->state = DIVING; jelly->t = 1; jelly->y = 250;
    aby_input(none, false, dt); aby_input(start, false, dt);
    for (int i = 0; i < SHOAL; i++) after += aby.fish[i].state == PARKED;
    CHECK(jelly->state == DEAD && after == parked-1 && aby.bombs == 1);
    // The light takes the submarine; the next one frees it and they swim as two.
    aby.safe = 0; aby.x = 120;
    angler->state = BEAMING; angler->beam = true; angler->t = 0; angler->x = 120; angler->y = BEAM_Y; angler->hp = 2;
    for (int i = 0; i < 60*4 && !angler->carries; i++) aby_input(none, false, dt);
    CHECK(angler->carries && aby.left == SUBS-1);
    for (int i = 0; i < 60*3; i++) aby_input(none, false, dt);
    CHECK(aby.gone <= 0);
    angler->hp = 1; hit_fish(angler);
    for (int i = 0; i < 60*5 && !aby.twin; i++) aby_input(none, false, dt);
    CHECK(aby.twin && aby.left == SUBS-1);
    // A hit costs half of the twin, the next one the submarine.
    aby.safe = 0; aby_hit(aby.x+8);
    CHECK(!aby.twin && aby.left == SUBS-1 && aby.gone <= 0);
    aby.safe = 0; aby_hit(aby.x);
    CHECK(aby.left == SUBS-2 && aby.gone > 0);
    // The last one ends the game.
    aby.gone = 0; aby.safe = 0; aby.left = 1; aby.hi = 5;
    aby_hit(aby.x);
    for (int i = 0; i < 60*BACK_TIME+3; i++) aby_input(none, false, dt);
    CHECK(play_state() == OVER && aby.record && aby.hi == aby.score);
    // The robot gets past the first bonus stage, and nothing ever leaves the rails.
    int far = 0;
    for (int run = 0; run < 6; run++) {
        bool b[PAD_COUNT];
        start_abyss();
        aby.seed = 100u*(unsigned)run+1;
        int i = 0;
        for (; i < 60*400 && aby.state == PLAYING && aby.stage < 8; i++) {
            aby_robot(b); aby_input(b, false, dt);
            CHECK(aby.x >= 10 && aby.x <= RW-10 && aby.stage_t < 200);
            for (int k = 0; k < SHOAL; k++) CHECK(isfinite(aby.fish[k].x) && fabs(aby.fish[k].x-RW/2) < 260 && fabs(aby.fish[k].y-RH/2) < 340);
        }
        far += aby.stage >= 4;
        printf("abyss: stage %d after %d s, score %d\n", aby.stage, i/60, aby.score);
    }
    CHECK(far >= 4);
    aby.hi = 0;
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Flies Glim through its buttons and by itself.
static bool glim_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"glim_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true };
    const double dt = 1/60.;
    app = GLIM_GAME;
    glim_title();
    glim_input(none, false, dt); glim_input(start, false, dt);
    CHECK(play_state() == PLAYING && glim.ready);
    for (int i = 0; i < 600; i++) glim_input(none, false, dt);
    CHECK(glim.ready && glim.score == 0);                  // it waits for the first beat
    // Every button beats once per press, and a paused game stands still.
    for (int pad = 0; pad < PAD_COUNT; pad++) {
        bool b[PAD_COUNT] = { false };
        b[pad] = true;
        glim.y = 200; glim.vy = 100;
        glim_input(none, false, dt); glim_input(b, false, dt);
        CHECK(glim.vy < -150 && !glim.ready);
        for (int i = 0; i < 30; i++) glim_input(b, false, dt);
        CHECK(glim.vy > 0);
    }
    double still = glim.y;
    glim_input(start, true, dt);
    CHECK(glim.y == still);
    // Five drops make a light, which takes one bump. The next one ends the game.
    start_glim();
    glim.ready = false;
    for (int i = 0; i < DEW; i++) {
        glim.gate[0].x = GLIM_X; glim.gate[0].dew = true; glim.y = glim.gate[0].y; glim.vy = 0;
        glim_input(none, false, 1/120.);
    }
    CHECK(glim.light && !glim.drops);
    glim.y = glim.gate[0].y+glim.gate[0].gap/2+5;
    glim_input(none, false, 1/120.);
    CHECK(glim.state == PLAYING && !glim.light && glim.safe > 1);
    glim.safe = 0; glim.score = 3; glim.hi = 2;
    glim_input(none, false, 1/120.);
    CHECK(play_state() == OVER && glim.record && glim.hi == 3);
    for (int i = 0; i < 20; i++) glim_input(i%2 ? start : none, false, dt);
    CHECK(play_state() == OVER);                           // not by hammering on
    for (int i = 0; i < 60; i++) glim_input(none, false, dt);
    glim_input(start, false, dt);
    CHECK(play_state() == PLAYING);
    // Every gate can be reached and passed.
    int sum = 0;
    for (int run = 0; run < 8; run++) {
        start_glim();
        glim.seed = 100u*(unsigned)run+1;
        bool held = false;
        for (int i = 0; i < 60*300 && glim.state == PLAYING && glim.score < 100; i++) {
            bool b[PAD_COUNT] = { [PAD_LEFT] = held = !held && glim_robot() };
            glim_input(b, false, dt);
            for (int k = 0; k < GATES; k++) CHECK(gate_y(&glim.gate[k])-glim.gate[k].gap/2 > GLIM_TOP+20 && gate_y(&glim.gate[k])+glim.gate[k].gap/2 < MOSS_Y-20);
        }
        sum += glim.score;
    }
    printf("glim: %d gates on average\n", sum/8);
    CHECK(sum >= 8*60);
    glim.hi = 0;
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Flies Kettle through its buttons and by itself.
static bool ket_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"ket_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, fire[PAD_COUNT] = { [PAD_LAUNCH] = true };
    const double dt = 1/60.;
    app = KETTLE_GAME;
    ket_title();
    ket_input(none, false, dt); ket_input(start, false, dt);
    CHECK(play_state() == PLAYING && ket.lid);
    // Steam lifts it to the ceiling, without it sinks to the floor; neither hurts.
    ket.next = 1e9;
    for (int i = 0; i < 240; i++) ket_input(start, false, dt);
    CHECK(ket.y == KET_TOP+KET_SIZE+4 && ket.state == PLAYING);
    double still = ket.way;
    ket_input(start, true, dt);
    CHECK(ket.way == still);
    for (int i = 0; i < 240; i++) ket_input(none, false, dt);
    CHECK(ket.y == KET_FLOOR-KET_SIZE && ket.lid && ket.score > 50);
    // Sugar fills the whistle, which clears the way. Without one the button does nothing.
    ket_input(fire, false, dt); ket_input(none, false, dt);
    CHECK(ket.blow <= 0 && !ket.whistles);
    for (int i = 0; i < SUGAR; i++) { add_cube(KET_X, ket.y); ket_input(none, false, dt); }
    CHECK(ket.whistles == 1 && !ket.sugar);
    ket.thing[0] = (Thing){ .kind = COG, .x = 150, .y = ket.y, .r = 20 };
    ket_input(fire, false, dt);
    CHECK(!ket.whistles && ket.thing[0].drop > 0);
    for (int i = 0; i < 180; i++) ket_input(none, false, dt);
    CHECK(!ket.thing[0].kind && ket.lid && ket.state == PLAYING);
    // The first bump takes the lid, which comes back later; the second one is the end.
    ket.thing[0] = (Thing){ .kind = COG, .x = KET_X, .y = ket.y, .r = 20 };
    ket_input(none, false, dt);
    CHECK(!ket.lid && ket.safe > 1.5 && ket.state == PLAYING);
    ket.thing[0].kind = NO_THING;
    ket.way = (ket.lid_way+1)*10;
    ket_input(none, false, dt);
    CHECK(ket.lid);
    ket.lid = false; ket.lid_way = 1e9; ket.safe = 0; ket.hi = 1;
    ket.thing[0] = (Thing){ .kind = COG, .x = KET_X, .y = ket.y, .r = 20 };
    ket_input(none, false, dt);
    CHECK(play_state() == OVER && ket.record && ket.hi == ket.score);
    for (int i = 0; i < 60; i++) ket_input(none, false, dt);
    ket_input(start, false, dt);
    CHECK(play_state() == PLAYING);
    // There is always a way through.
    int sum = 0;
    for (int run = 0; run < 6; run++) {
        bool b[PAD_COUNT];
        start_ket();
        ket.seed = 100u*(unsigned)run+1;
        for (int i = 0; i < 60*200 && ket.state == PLAYING && ket.score < 1500; i++) {
            ket_robot(b); ket_input(b, false, dt);
            CHECK(ket.y >= KET_TOP && ket.y <= KET_FLOOR);
        }
        sum += ket.score;
    }
    printf("kettle: %d m on average\n", sum/6);
    CHECK(sum >= 6*900);
    demo_ket();
    CHECK(ket.state == PLAYING && ket.score > 110);
    ket_title();
    ket.hi = 0;
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Digs and builds in Tump through its buttons and by itself.
static bool tump_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"tump_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, up[PAD_COUNT] = { [PAD_START] = true }, dig[PAD_COUNT] = { [PAD_LAUNCH] = true };
    const bool right[PAD_COUNT] = { [PAD_RIGHT] = true }, side[PAD_COUNT] = { [PAD_RIGHT] = true, [PAD_LAUNCH] = true }, bridge[PAD_COUNT] = { [PAD_RIGHT] = true, [PAD_START] = true };
    const double dt = 1/60.;
    app = TUMP_GAME;
    tump_title();
    tump_input(none, false, dt); tump_input(up, false, dt); tump_input(none, false, dt);
    CHECK(play_state() == PLAYING && tump.hearts == HEARTS);
    // Red digs down, with a flipper to the side; START comes back up on heaped earth.
    for (int r = GRASS; r < GRASS+6; r++) for (int c = 0; c < TUMP_W; c++) tump.cell[r][c] = EARTH;
    int soil = tump.soil;
    for (int i = 0; i < 200 && tump.r < GRASS+2; i++) tump_input(dig, false, dt);
    CHECK(tump.r == GRASS+2 && tump.c == SHOP-3 && tump.soil == soil+6);
    for (int i = 0; i < 100 && tump.c < SHOP-1; i++) tump_input(side, false, dt);
    CHECK(tump.c == SHOP-1 && tump.r == GRASS+2);
    tump.t = 0; tump.cell[GRASS+1][tump.c] = SHROOM;
    for (int i = 0; i < 200 && tump.r > GRASS-2; i++) tump_input(up, false, dt);   // the next rise has begun
    for (int i = 0; i < 20; i++) tump_input(none, false, dt);
    // Even where a mushroom was left standing.
    CHECK(tump.r == GRASS-3 && tump_at(tump.c, GRASS-2) == HEAP && tump_at(tump.c, GRASS+2) == HEAP);
    // A bridge holds over the edge, and nothing moves in a pause.
    int c = tump.c;
    for (int i = 0; i < 80 && tump.c < c+3; i++) tump_input(bridge, false, dt);
    CHECK(tump.c == c+3 && tump.r == GRASS-3);
    double left = tump.left;
    for (int i = 0; i < 60; i++) tump_input(right, true, dt);
    CHECK(tump.left == left && tump.c == c+3);
    // No earth, no heap. A long fall hurts, a short one does not.
    tump.t = 0; tump.soil = 0; tump.c = 3; tump.r = GRASS-5;
    for (int i = 0; i < 60; i++) tump_input(none, false, dt);
    CHECK(tump.r == GRASS-1 && tump.hearts == HEARTS);
    for (int i = 0; i < 60; i++) tump_input(up, false, dt);
    CHECK(tump.r == GRASS-1);
    tump.t = 0; tump.r = GRASS-12;
    for (int i = 0; i < 90; i++) tump_input(none, false, dt);
    CHECK(tump.r == GRASS-1 && tump.hearts == HEARTS-1);
    // Stone needs copper claws, and the workshop makes them.
    tump.cell[GRASS][3] = STONES;
    for (int i = 0; i < 90; i++) tump_input(dig, false, dt);
    CHECK(tump.cell[GRASS][3] == STONES);
    tump.t = 0; tump.copper = NEED; tump.c = SHOP-3; tump.cell[GRASS][SHOP-3] = EARTH;
    for (int i = 0; i < 60; i++) tump_input(right, false, dt);
    CHECK(tump.claws == 1 && tump.copper == 0);
    CHECK(dig_time(STONES, 1) > 0 && dig_time(DEEP, 1) < 0 && dig_time(DEEP, 2) > 0 && dig_time(ROCK, 2) < 0);
    // The moon wants all three stars.
    tump.stars = STARS-1; tump.t = 0; tump.c = tump.moon_c; tump.r = tump.moon_r;
    tump_arrive();
    CHECK(tump.won <= 0);
    tump.stars = STARS; tump_arrive();
    CHECK(tump.won > 0);
    for (int i = 0; i < 60*6; i++) tump_input(none, false, dt);
    CHECK(tump.night == 2 && !tump.stars && !tump.claws);
    // Sunrise ends the game.
    tump.hi = 1; tump.left = .01;
    tump_input(none, false, dt);
    CHECK(play_state() == OVER && tump.record && tump.hi == tump.score);
    // Every ground can be finished; six of them, two in later nights.
    int won = 0;
    for (int run = 0; run < 6; run++) {
        bool b[PAD_COUNT];
        start_tump();
        tump.seed = 100u*(unsigned)run+1; tump.night = run < 4 ? 1 : run; new_ground();
        int i = 0;
        for (; i < 60*620 && tump.state == PLAYING && tump.won <= 0; i++) {
            tump_robot(b); tump_input(b, false, dt);
            CHECK(tump.c >= 0 && tump.c < TUMP_W && tump.r >= 0 && tump.r < ROCK_AT && tump.soil >= 0);
        }
        won += tump.won > 0;
        printf("tump: night %d, %s after %d s, %d stars, claws %d, %d hearts, score %d\n", tump.night, tump.won > 0 ? "moon" : "lost", i/60, tump.stars, tump.claws, tump.hearts, tump.score);
    }
    CHECK(won >= 5);
    demo_tump();
    CHECK(tump.state == PLAYING && tump.copper >= 4);
    tump_title();
    tump.hi = 0;
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Plays Magpie through its buttons, alone and in a duel, and checks every question.
static bool mag_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"mag_test:%d: %s (%d)\n",__LINE__,#condition,at); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, right[PAD_COUNT] = { [PAD_RIGHT] = true };
    const bool both[PAD_COUNT] = { [PAD_LEFT] = true, [PAD_RIGHT] = true };
    const double dt = 1/60.;
    int at = 0, many[4] = { 0 };
    // Everything fits on its card, and no answer or question stands there twice.
    for (at = 0; at < MAG_Q; at++) {
        const Question *q = &questions[at];
        CHECK(q->level >= 1 && q->level <= 3 && mag_wrap(q->ask, 214, 0, 0, 2, -1) <= 6);
        CHECK(!q->fact || mag_wrap(q->fact, 208, 0, 0, 1, -1) <= 4);
        for (int i = 0; i < 4; i++) { CHECK(mag_len(q->answer[i], NULL) <= 16); for (int k = 0; k < i; k++) CHECK(strcmp(q->answer[i], q->answer[k])); }
        for (int i = 0; i < at; i++) CHECK(strcmp(q->ask, questions[i].ask));
        many[q->level]++;
    }
    for (at = 0; at < MAG_G; at++) { const Guess *g = &guesses[at]; CHECK(g->from < g->right && g->right < g->to && mag_wrap(g->ask, 214, 0, 0, 2, -1) <= 6); }
    for (at = 0; at < MAG_F; at++) CHECK(mag_len(flags[at].land, NULL) <= 16);
    printf("magpie: %d questions (%d easy, %d medium, %d hard), %d guesses, %d flags\n", MAG_Q, many[1], many[2], many[3], MAG_G, MAG_F);
    app = MAGPIE_GAME;
    mag.players = 1; mag_title();
    mag_input(none, false, dt); mag_input(start, false, dt); mag_input(none, false, dt);
    CHECK(play_state() == PLAYING && mag.players == 1 && mag.feathers == FEATHERS);
    // A right answer pays, a wrong one costs a feather, and both flippers together count as none.
    for (int i = 0; i < 90; i++) mag_input(none, false, dt);
    CHECK(mag.phase == MAG_ASK && mag.kind == MAG_CHOICE);
    for (int i = 0; i < 60; i++) mag_input(both, false, dt);
    for (int i = 0; i < 30; i++) mag_input(right, false, dt);
    mag_input(none, false, dt);
    CHECK(mag.phase == MAG_ASK);
    double left = mag.left;
    for (int i = 0; i < 60; i++) mag_input(start, true, dt);
    CHECK(mag.left == left);
    mag_input(none, false, dt);
    for (int k = 0; k < 4; k++) mag.order[k] = (k+3)%4;                 // the right one is on the right flipper
    mag_input(right, false, dt); mag_input(none, false, dt);
    for (int i = 0; i < 12; i++) mag_input(none, false, dt);
    CHECK(mag.phase == MAG_SHOW && mag.picked == PAD_RIGHT && mag.good && mag.score[0] >= 100 && mag.treasures == 1);
    for (int i = 0; i < 60*9; i++) mag_input(none, false, dt);
    CHECK(mag.turn == 1 && mag.phase == MAG_ASK);
    for (int i = 0; i < 60*26; i++) mag_input(none, false, dt);
    CHECK(mag.phase == MAG_SHOW && mag.picked == -1 && mag.feathers == FEATHERS-1);
    // Guessing: the flippers stay within the range, exact is best.
    for (at = 0; at < MAG_G; at++) {
        mag.turn = 4; mag_next(); mag.id = at; mag.phase = MAG_ASK; mag.value = guesses[at].from;
        CHECK(mag.kind == MAG_GUESS);
        mag_input(none, false, dt); mag_input(right, false, dt);
        CHECK(mag.value == guesses[at].from+guesses[at].step);
        for (int i = 0; i < 60*12; i++) mag_input(right, false, dt);
        CHECK(mag.value == guesses[at].to && mag.phase == MAG_ASK);
        mag.value = guesses[at].right; mag.feathers = 3;
        mag_input(none, false, dt); mag_input(start, false, dt); mag_input(none, false, dt);
        CHECK(mag.phase == MAG_SHOW && mag.good && mag.gained >= 400);
    }
    at = 0;
    // Guessing blindly ends the game soon, knowing everything goes on.
    for (int smart = 0; smart < 2; smart++) {
        mag.players = 1; start_mag(); mag.seed = 5; mag.hi = 0;
        int asked = 0;
        for (int i = 0; i < 60*900 && mag.state == PLAYING && asked < 60; i++) {
            bool b[PAD_COUNT] = { false };
            if (mag.phase == MAG_ASK && mag.t > .5 && !mag.was[PAD_START] && !mag.was[PAD_LAUNCH]) {
                if (smart) { if (mag.kind == MAG_GUESS) mag.value = guesses[mag.id].right; else for (int k = 0; k < 4; k++) if (mag_right(k) && k != PAD_START) { int q = mag.order[k]; mag.order[k] = mag.order[PAD_START]; mag.order[PAD_START] = q; break; } }
                b[PAD_START] = true; asked++;
            }
            mag_input(b, false, dt);
        }
        CHECK(smart ? asked == 60 && mag.feathers == FEATHERS : play_state() == OVER && mag.hi == mag.score[0]);
    }
    // A duel has twelve turns and then a result; it leaves the record alone.
    mag.hi = 0; mag.players = 2; start_mag();
    for (int i = 0; i < 60*900 && mag.state == PLAYING; i++) mag_input(i%40 ? none : start, false, dt);
    CHECK(play_state() == OVER && mag.turn == DUEL_TURNS-1 && !mag.hi && !mag.record);
    mag.players = 1; mag_title();
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Lets the frogs of Plop fight each other and checks hops, bumps, the menu and both kinds of match.
static bool plop_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"plop_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, left[PAD_COUNT] = { [PAD_LEFT] = true }, right[PAD_COUNT] = { [PAD_RIGHT] = true };
    const bool both[PAD_COUNT] = { [PAD_LEFT] = true, [PAD_RIGHT] = true };
    const double dt = 1/60.;
    app = PLOP_GAME;
    plop.players = 1; plop_title();
    plop_input(none, false, dt); plop_input(right, false, dt);
    CHECK(plop.players == 2);
    plop_input(none, false, dt); plop_input(start, false, dt);
    CHECK(play_state() == PLAYING && plop.phase == PLOP_READY);
    while (plop.phase == PLOP_READY) plop_input(none, false, dt);
    // A hop lands where the ring was, at any strength; the aim rests while the button is held.
    for (int k = 0; k < 4; k++) {
        plop_round(); plop.phase = PLOP_FIGHT; plop.fly_t = 99;
        plop.frog[0] = (Frog){ .x = -90, .spin = 1 }; plop.frog[1] = (Frog){ .y = 90 };
        for (int i = 0; i < 6+k*14; i++) plop_input(left, false, dt);
        double load = plop.frog[0].load, a = plop.frog[0].a;
        CHECK(plop.frog[0].state == PLOP_LOAD && a == 0 && load > 0);
        for (int i = 0; i < 90; i++) plop_input(none, false, dt);
        CHECK(plop.frog[0].state == PLOP_SIT && fabs(plop.frog[0].x+90-plop_reach(load)) < 6);
    }
    // A hop from the side drives the other one towards the edge and leaves it dizzy.
    plop_round(); plop.phase = PLOP_FIGHT; plop.fly_t = 99;
    plop.frog[0] = (Frog){ .x = 20, .spin = 1 }; plop.frog[1] = (Frog){ .x = 74, .a = PI, .spin = 1 };
    for (int i = 0; i < 45; i++) plop_input(left, false, dt);
    bool dizzy = false;
    for (int i = 0; i < 300 && plop.phase != PLOP_READY; i++) { plop_input(none, false, dt); dizzy |= plop.frog[1].state == PLOP_DIZZY; }
    CHECK(dizzy && plop.wins[0] == 1 && !plop.wins[1]);
    // Both into the water is nobody's point.
    plop.phase = PLOP_FIGHT; plop.frog[0].x = -200; plop.frog[1].x = 200;
    for (int i = 0; i < 60*2; i++) plop_input(none, false, dt);
    CHECK(plop.over && plop.winner == -1 && plop.wins[0] == 1 && !plop.wins[1]);
    // The menu: both flippers are the players' own here, START opens it, and the frogs stand still.
    const char *old = helper;
    helper = "/nonexistent";
    settings_input(none, dt);
    for (int i = 0; i < 180; i++) settings_input(both, dt);
    CHECK(!settings_open());
    settings_input(none, dt); settings_input(start, dt);
    CHECK(settings_open() && menu.focus == PLOP_GAME);
    double t = plop.t;
    for (int i = 0; i < 60; i++) plop_input(both, true, dt);
    CHECK(plop.t == t);
    while (job.kind) { job_poll(); SDL_Delay(1); }
    helper = old;
    memset(&menu, 0, sizeof menu);
    // Matches between robots end, are fair, and the better one wins; the rivals get harder.
    int first = 0, rounds[2] = { 0, 0 };
    double longest = 0;
    for (int m = 0; m < 60; m++) {
        plop.players = 2; start_plop(); plop.seed = (unsigned)m*977;
        for (int i = 0; i < 60*900 && plop.state == PLAYING; i++) {
            bool b[PAD_COUNT] = { false };
            if (plop.phase == PLOP_FIGHT) { b[PAD_LEFT] = plop_robot(0, .6, dt); b[PAD_RIGHT] = plop_robot(1, .6, dt); longest = fmax(longest, plop.t); }
            plop_input(b, false, dt);
            for (int k = 0; k < 2; k++) CHECK(isfinite(plop.frog[k].x) && isfinite(plop.frog[k].vy) && plop.r >= 0);
        }
        CHECK(play_state() == OVER && SDL_max(plop.wins[0], plop.wins[1]) == 5 && !plop.record);
        first += plop.wins[0] == 5; rounds[0] += plop.wins[0]; rounds[1] += plop.wins[1];
    }
    printf("plop: left wins %d of 60, rounds %d to %d, longest round %.0f s; a middling player beats", first, rounds[0], rounds[1], longest);
    CHECK(first > 15 && first < 45 && longest < 70);
    int beaten[8] = { 0 };
    for (int r = 0; r < PLOP_RIVALS; r++) {
        for (int m = 0; m < 40; m++) {
            plop.players = 1; start_plop(); plop.seed = (unsigned)m*733; plop.rival = r;
            for (int i = 0; i < 60*900 && plop.state == PLAYING && plop.phase != PLOP_NEXT; i++) {
                bool b[PAD_COUNT] = { [PAD_RIGHT] = plop.phase == PLOP_FIGHT && plop_robot(0, .5, dt) };
                plop_input(b, false, dt);
            }
            beaten[r] += plop.rival > r;
        }
        printf(" %s %d%%", rivals[r].name, beaten[r]*100/40);
    }
    printf("\n");
    CHECK(beaten[0] >= 32 && beaten[0] > beaten[PLOP_RIVALS-1] && beaten[PLOP_RIVALS-1] >= 2);
    // Beating the last one makes a champion and a record; nobody there ends it all.
    plop.hi = 0; plop.players = 1; start_plop(); plop.rival = PLOP_RIVALS-1; plop.wins[0] = 2;
    plop.phase = PLOP_FIGHT; plop.frog[1].x = 200;
    for (int i = 0; i < 60*4; i++) plop_input(none, false, dt);
    CHECK(play_state() == OVER && plop.hi == PLOP_RIVALS && plop.record);
    plop.players = 2; start_plop();
    for (int i = 0; i < 60*(DESERTED+2); i++) plop_input(none, false, dt);
    CHECK(play_state() == ATTRACT);
    plop.hi = 0; plop.players = 1; plop_title();
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Packs the removal van: turning, dropping, full rows, the piano on the boxes and whole games.
static bool van_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"van_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, fire[PAD_COUNT] = { [PAD_LAUNCH] = true }, left[PAD_COUNT] = { [PAD_LEFT] = true };
    app = UMZUG_GAME;
    van_title();
    van_input(none, false, .01); van_input(start, false, .01);
    CHECK(play_state() == PLAYING);
    // Four turns bring every load back, inside its own box all the way.
    for (int k = 1; k < LOADS; k++) {
        van.now = (Piece){ .kind = k, .x = 2, .y = 6 };
        for (int i = 0; i < 4; i++) {
            CHECK(van_turn());
            bool seen[5][5] = { { false } };
            for (int c = 0; c < loads[k].n; c++) { int x, y; van_cell(&van.now, c, &x, &y); x -= van.now.x; y -= van.now.y; CHECK(x >= 0 && y >= 0 && x < 5 && y < 5 && !seen[y][x]); seen[y][x] = true; }
        }
        CHECK(van.now.x == 2 && van.now.y == 6 && !van.now.turn);
    }
    // Every load comes along sooner or later, in the given numbers.
    int many[LOADS] = { 0 }, all = 0;
    for (int k = 1; k < LOADS; k++) all += loads[k].often;
    van.left = 0;
    for (int i = 0; i < all; i++) many[van_draw().kind]++;
    for (int k = 1; k < LOADS; k++) CHECK(many[k] == loads[k].often);
    // START turns once per press, a held flipper runs to the wall, a pause holds everything.
    van.now = (Piece){ .kind = CHAIR, .x = 5, .y = 2 };
    van_input(none, false, .001);
    for (int i = 0; i < 5; i++) van_input(start, false, .001);
    CHECK(van.now.turn == 1);
    van_input(none, false, .001);
    for (int i = 0; i < 60; i++) van_input(left, false, .01);
    CHECK(van.now.x == 0);
    Piece still = van.now;
    for (int i = 0; i < 300; i++) van_input(fire, true, .01);
    CHECK(!memcmp(&still, &van.now, sizeof still));
    van_input(none, false, .001);
    // LAUNCH is quick but can be seen. A carpet and a lamp lying down fill a row.
    memset(van.cell, 0, sizeof van.cell); van.score = van.rows = 0; van.trip = 1;
    van.now = (Piece){ .kind = CARPET, .x = 0 }; van.next = (Piece){ .kind = LAMP, .turn = 1, .x = 5 };
    int frames = 0;
    for (; !van.cell[VAN_H-1][0].kind && frames < 60; frames++) van_input(fire, false, 1/60.);
    CHECK(frames >= 8 && frames <= 28 && van.now.kind == LAMP);
    van.cell[VAN_H-2][0] = (Stowed){ BOX, 0, 0, 999 };
    van_settle();
    CHECK(van.rows == 1 && van.cell[VAN_H-1][0].id == 999 && !van.cell[VAN_H-1][5].kind && van.score >= 100);
    // The piano goes through boxes down to the floor, but not through anything else.
    memset(van.cell, 0, sizeof van.cell);
    for (int y = VAN_H-2; y < VAN_H; y++) for (int x = 0; x < 3; x++) van.cell[y][x] = (Stowed){ BOX, 0, 0, 1000+y*9+x };
    van.now = (Piece){ .kind = PIANO };
    van_settle();
    CHECK(van.cell[VAN_H-1][2].kind == PIANO && van.cell[VAN_H-2][0].kind == PIANO && van.cell[VAN_H-2][2].kind == NO_LOAD);
    memset(van.cell, 0, sizeof van.cell);
    van.cell[VAN_H-1][0] = (Stowed){ BOX, 0, 0, 1 }; van.cell[VAN_H-1][1] = (Stowed){ LAMP, 1, 0, 2 };
    van.now = (Piece){ .kind = PIANO };
    van_settle();
    CHECK(van.cell[VAN_H-1][0].kind == BOX && van.cell[VAN_H-2][0].kind == PIANO);
    CHECK(van_pace(1) < .7);
    for (int i = 1; i < 30; i++) CHECK(van_pace(i+1) <= van_pace(i));
    // Someone careful gets far, someone careless is done soon, and the record is kept.
    int rows[6];
    for (int g = 0; g < 6; g++) {
        start_van(); van.seed = (unsigned)g*311; van.left = 0;
        for (int i = 0; i < 400 && van.state == PLAYING; i++) { van_robot(); van_settle(); }
        rows[g] = van.rows;
        for (int y = 0; y < VAN_H; y++) CHECK(!van.full[y]);
    }
    printf("umzug: a careful player carries out %d %d %d %d %d %d rows with 400 loads\n", rows[0], rows[1], rows[2], rows[3], rows[4], rows[5]);
    for (int g = 0; g < 6; g++) CHECK(rows[g] >= 25);
    van.hi = 0; start_van();
    for (int i = 0; i < 60*200 && van.state == PLAYING; i++) van_input(i%30 ? none : fire, false, 1/60.);
    CHECK(play_state() == OVER && van.record && van.hi == van.score && van.hi > 0);
    van.hi = 0; van_title();
    app = VOID_GAME;
    return true;
#undef CHECK
}

// Lets the robot drive the laps everywhere, then checks the rules around it.
static bool race_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"race_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    for (int track = 0; track < CIRCUITS; track++) {
        race.choice = track;
        start_race();
        CHECK(road.pieces < MAX_PIECES && fabs(road.turn[0]) < 4);
        for (int i = 0; i < road.pieces; i++)
            CHECK(isfinite(road.bend[i]) && fabs(road.height[i]-road.height[(i+1)%road.pieces]) < 2.5 && road.pace[i] > 8);
        double before = race.me.at, slowest = V_MAX;
        int crashes = 0; bool down = false;
        const bool none[PAD_COUNT] = { false }, gas[PAD_COUNT] = { [PAD_START] = true };
        for (int i = 0; i < 120; i++) race_step(gas, RACE_DT);
        CHECK(race.me.at == before && race.clock == 0);    // the lights hold everyone
        while (race.time < START_LIGHTS) race_step(none, RACE_DT);
        for (int i = 0; race.state == PLAYING && i < 120*600; i++) {
            int dir; bool g, k;
            robot(.93, &dir, &g, &k);
            race_step((bool[PAD_COUNT]){ [PAD_LEFT] = dir < 0, [PAD_RIGHT] = dir > 0, [PAD_START] = g, [PAD_LAUNCH] = k }, RACE_DT);
            CHECK(isfinite(race.me.v) && isfinite(race.me.x));
            crashes += race.me.out > 0 && !down; down = race.me.out > 0;
            if (race.clock > 20 && !down && race.ghost <= 0) slowest = fmin(slowest, race.me.v);
        }
        CHECK(race.state == OVER && race.laps == LAPS && race.place >= 1 && race.place <= RIVALS+1);
        CHECK(race.best_lap[track] > 0 && slowest > 3);
        double last = 0;
        for (int i = 0; i < RIVALS; i++) last = i ? fmin(last, race.rival[i].at) : race.rival[i].at;
        printf("%-10s laps %.1f %.1f  total %.1f  place %d  clean %d%d  crashes %d  last rival %.1f laps\n", circuits[track].name,
               race.lap[0], race.lap[1], race.me.done, race.place, race.clean[0], race.clean[1], crashes, last/road.len);
        CHECK(last > 1.4*road.len && crashes <= 1);
        // Hands off in the tightest bend: the car goes straight on, off the road or into the wall.
        int tight = 0;
        for (int i = 0; i < road.pieces; i++) if (fabs(road.bend[i]) > fabs(road.bend[tight])) tight = i;
        start_race();
        race.time = START_LIGHTS;
        for (int i = 0; i < RIVALS; i++) race.rival[i].at = -1e4;
        race.me.at = tight*SEG_M-30; race.me.x = 0; race.me.v = 40;
        for (int i = 0; i < 120*2; i++) race_step(none, RACE_DT);
        CHECK(race.dirty);
        // Far too fast, even full lock does not save it. At the right speed it does.
        for (int fast = 0; fast < 2; fast++) {
            start_race();
            race.time = START_LIGHTS;
            for (int i = 0; i < RIVALS; i++) race.rival[i].at = -1e4;
            race.me.at = tight*SEG_M-30; race.me.v = corner_speed(road.bend[tight])*(fast ? 2 : .95);
            for (int i = 0; i < 120*1.5; i++) {
                int dir = fast ? road.bend[tight] > 0 ? -1 : 1 : race.me.x > .6 ? -1 : race.me.x < -.6;
                if (fast && fabs(road.bend[piece(race.me.at)]) < .01) dir = 0;
                race_step((bool[PAD_COUNT]){ [PAD_LEFT] = dir < 0, [PAD_RIGHT] = dir > 0 }, RACE_DT);
            }
            CHECK(race.dirty == (fast == 1));
        }
        // Nothing slows a rolling car much but the brake.
        start_race();
        race.time = START_LIGHTS;
        for (int i = 0; i < RIVALS; i++) race.rival[i].at = -1e4;
        race.me.v = 40; drive(0, false, false, 1); CHECK(race.me.v > 37);
        race.me.v = 40; race.me.out = 0; drive(0, false, true, 1); CHECK(race.me.v < 5);
        // Running into a slower car wrecks both, and the race goes on.
        start_race();
        race.time = START_LIGHTS;
        race.me.v = 50; race.me.x = race.rival[6].x; race.me.at = race.rival[6].at-CAR_L-1;
        for (int i = 0; i < 12; i++) race_step(none, RACE_DT);
        CHECK(race.me.out > 0 && race.rival[6].out > 0 && race.bit[0].life > 0);
        for (int i = 0; i < 120*3; i++) race_step(none, RACE_DT);
        CHECK(race.me.out == 0 && race.rival[6].out <= 0 && race.ghost > 0);
        for (int i = 0; i < 60; i++) race_step(gas, RACE_DT);
        CHECK(race.ghost > 0 && race.me.v == 0);           // no throttle while it blinks
        for (int i = 0; i < 120; i++) race_step(gas, RACE_DT);
        CHECK(race.ghost == 0 && race.me.v > 3);
        wreck(&race.rival[0], BLUE);                       // rivals pay the same penalty
        for (int i = 0; i < 120*3; i++) race_step(none, RACE_DT);
        CHECK(race.rival[0].out == 0 && race.rival[0].wait > 0 && race.rival[0].v == 0);
        for (int i = 0; i < 120*2; i++) race_step(none, RACE_DT);
        CHECK(race.rival[0].wait <= 0 && race.rival[0].v > 3);
        // A sign flies off, a tree does not.
        if (track != MONACO) for (int want = 0; want < 2; want++) {
            int id = 60;
            while (id < road.pieces && (want ? road.object[id][1] < PINE || road.object[id][1] > PALM :
                   road.object[id][1] != BOARD && road.object[id][1] != SIGN_LEFT)) id++;
            CHECK(id < road.pieces);
            start_race();
            unsigned seed; double w, h;
            race.me.x = object_place(id, 1, &seed, &w, &h); race.me.v = 40;
            hit_scenery(id);
            CHECK(want ? race.me.out > 0 && road.object[id][1] : race.me.out == 0 && !road.object[id][1] && race.me.v < 40);
        }
        // Flat out without steering must leave the road, and stay near it.
        start_race();
        while (race.time < START_LIGHTS) race_step(none, RACE_DT);
        for (int i = 0; i < 120*60; i++) race_step(gas, RACE_DT);
        CHECK(race.dirty && race.laps < 2 && fabs(race.me.x) < 22);
    }
    // The menu switches games, and takes both flippers during a race.
    const char *old = helper;
    helper = "/nonexistent";
    app = VOID_GAME;
    game.state = ATTRACT;
    open_settings();
    CHECK(menu.screen == MENU_GAMES && menu.focus == VOID_GAME && menu.count == GAMES+2);
    act(&menu.items[RACE_GAME]);
    CHECK(app == RACE_GAME && !settings_open() && play_state() == ATTRACT);
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, right[PAD_COUNT] = { [PAD_RIGHT] = true };
    const bool both[PAD_COUNT] = { [PAD_LEFT] = true, [PAD_RIGHT] = true };
    race.choice = SPA;
    race_input(right, false, .01); race_input(right, false, .01);
    CHECK(race.choice == HOCKENHEIM);
    race_input(none, false, .01);
    race_input(start, false, .01);
    CHECK(play_state() == PLAYING && road.circuit == HOCKENHEIM && player_state() == PLAYING);
    settings_input(none, .01); settings_input(start, .01);
    CHECK(!settings_open());                               // START is the throttle
    for (int i = 0; i < 110; i++) settings_input(both, .01);
    CHECK(settings_open() && settings_pause(.01));
    CHECK(menu.screen == MENU_GAMES && menu.focus == RACE_GAME);
    act(&menu.items[COMB_GAME]);                         // a running race asks first
    CHECK(menu.screen == MENU_CONFIRM && app == RACE_GAME && menu.items[1].arg == COMB_GAME);
    act(&menu.items[0]);
    CHECK(menu.screen == MENU_GAMES);
    act(&menu.items[menu.focus]);                          // the running game goes on
    CHECK(!settings_open() && settings_pause(RESUME_TIME/2) && play_state() == PLAYING);
    settings_pause(RESUME_TIME);
    for (int i = 0; i < DESERTED*100+200; i++) race_input(none, false, .01);
    CHECK(play_state() == ATTRACT);
    act(&(Item){ .act = DO_RESET });
    CHECK(!race.best_lap[SPA]);
    act(&(Item){ .act = DO_GAME, .arg = VOID_GAME });
    CHECK(app == VOID_GAME && play_state() == ATTRACT);
    while (job.kind) { job_poll(); SDL_Delay(1); }
    helper = old;
    memset(&menu, 0, sizeof menu);
    return true;
#undef CHECK
}

// Drives the settings menu with the buttons, without a helper program.
static bool settings_test(void) {
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"settings_test:%d: %s\n",__LINE__,#condition); return false; } } while (0)
    char name[33];
    unescape(name, sizeof name, "Caf\\xc3\\xa9 \\\"1\\\"\\\\");
    CHECK(!strcmp(name, "Caf\xc3\xa9 \"1\"\\"));
    strcpy(job.out, "-40\tsecure\tHome\n-50\tsecure\tHome\n-60\topen\tCafe\nbroken\n");
    show(MENU_NETWORKS, 0);
    finish_job(JOB_SCAN);
    CHECK(menu.nets == 2 && menu.net[0].secure && !menu.net[1].secure && menu.count == 4);
    act(&menu.items[0]);
    CHECK(menu.screen == MENU_KEYS && !strcmp(menu.chosen.ssid, "Home"));
    // Every printable character can be typed, on one page or another.
    bool seen[127] = { false };
    for (menu.page = 0; menu.page < 3; menu.page++) {
        layout();
        for (int i = 0; i < menu.count; i++) {
            const Item *it = &menu.items[i];
            CHECK(it->x >= 0 && it->x+it->w <= W && it->y+it->h <= H);
            if (it->act == DO_KEY) seen[it->arg] = true;
        }
    }
    for (int c = 32; c < 127; c++) CHECK(seen[c]);
    menu.page = 0;
    show(MENU_KEYS, 10);
    for (int i = 0; i < 7; i++) settings_input((bool[PAD_COUNT]){ [PAD_START] = i%2 == 0 }, .01);
    CHECK(!strcmp(menu.pass, "qqqq"));
    act(&menu.items[menu.count-1]);
    CHECK(menu.screen == MENU_KEYS);           // too short to connect
    settings_input((bool[PAD_COUNT]){ false }, .01);
    settings_input((bool[PAD_COUNT]){ [PAD_LAUNCH] = true }, .01);
    CHECK(menu.items[menu.focus].arg == 'a');
    settings_input((bool[PAD_COUNT]){ [PAD_RIGHT] = true }, .01);
    CHECK(menu.items[menu.focus].arg == 's');
    for (int i = 0; i < 100; i++) act(&menu.items[menu.focus]);
    CHECK(strlen(menu.pass) == 63);            // the longest Wi-Fi password
    settings_tap(menu.items[menu.count-1].x+5, menu.items[menu.count-1].y+5);
    CHECK(menu.screen == MENU_CONNECTING);
    strcpy(job.out, "password\n");
    finish_job(JOB_CONNECT);
    CHECK(menu.screen == MENU_RESULT && !strcmp(menu.result, "Wrong password"));
    memset(&menu, 0, sizeof menu);

    // Mid-game START or the three bars open the menu; the game stands still until
    // it is closed and the countdown is over.
    const char *old = helper;
    helper = "/nonexistent";
    const bool none[PAD_COUNT] = { false }, start[PAD_COUNT] = { [PAD_START] = true }, fire[PAD_COUNT] = { [PAD_LAUNCH] = true };
    start_game();
    settings_input(fire, .01);
    CHECK(!settings_open() && !settings_pause(.01));       // LAUNCH shoots the ball
    settings_input(none, .01);
    settings_input(start, .01);
    CHECK(settings_open() && settings_pause(.01));
    menu.idle = MENU_TIMEOUT+1;
    settings_step(.01);
    CHECK(settings_open());                                // a paused game waits
    CHECK(player_state() == PLAYING);
    untouched = ABANDONED;
    CHECK(player_state() == ATTRACT);                      // but not forever for an update
    untouched = 0;
    settings_input(none, .01);
    settings_input(fire, .01);
    CHECK(!settings_open() && !settings_pause(.01));       // ball still in the lane
    balls[0].x = 90; balls[0].y = 300;
    settings_tap(W-30, 30);
    CHECK(settings_open());
    act(&(Item){ .act = DO_CLOSE });
    CHECK(!settings_open() && settings_pause(RESUME_TIME/2) && settings_pause(RESUME_TIME/2) && !settings_pause(.01));
    settings_tap(W/2, H-20);
    CHECK(!settings_open());                               // the hint is only on the title screen

    // Leaving the game asks first and keeps a new high score.
    game.score = 500; game.hi = 100;
    open_settings();
    CHECK(menu.items[GAMES].act == DO_MAIN && menu.items[GAMES+1].act == DO_CLOSE);
    act(&menu.items[GAMES]);
    CHECK(menu.screen == MENU_MAIN && menu.items[0].act == DO_ASK && menu.items[0].arg == DO_LEAVE);
    settings_input(none, .01); settings_input(fire, .01);
    CHECK(menu.screen == MENU_GAMES);                      // LAUNCH goes back one screen
    act(&menu.items[GAMES]);
    act(&menu.items[0]);
    CHECK(menu.screen == MENU_CONFIRM && menu.items[menu.focus].act == DO_MAIN);
    act(&menu.items[0]);
    CHECK(menu.screen == MENU_MAIN && game.state == PLAYING);
    act(&menu.items[0]);
    act(&menu.items[1]);
    CHECK(!settings_open() && game.state == ATTRACT && !live && game.hi == 500 && !settings_pause(.01));
    act(&(Item){ .act = DO_RESET });
    CHECK(game.hi == 0 && menu.screen == MENU_MAIN);
    strcpy(job.out, "updates\toff\nupdate\tcurrent\n");
    finish_job(JOB_STATUS);
    CHECK(!menu.updates && !strcmp(update_text(), "Up to date"));
    act(&(Item){ .act = DO_CLOSE });
    settings_input(none, .01);
    settings_input(fire, .01);
    CHECK(settings_open() && !settings_pause(.01));
    while (job.kind) { job_poll(); SDL_Delay(1); }
    game.hi = 0;
    helper = old;
    memset(&menu, 0, sizeof menu);
    return true;
#undef CHECK
}

// Plays automated games with a crude flipper policy and fails if a ball gets
// stuck or the simulation produces nonsense.
static int selftest(void) {
    const double strengths[] = { 0.55, 0.7, 0.85, 1.0, 0.6, 0.95, 0.75, 0.65 };
    int failures = !rules_test() + !leak_test() + !settings_test() + !race_test() + !comb_test() + !floe_test() + !abyss_test() + !glim_test() + !ket_test() + !tump_test() + !mag_test() + !plop_test() + !van_test();
    for (int g = 0; g < 8; g++) {
        start_game();
        int stuck = 0, max_stuck = 0, launches = 0;
        double lx = 0, ly = 0, t = 0;
        for (long i = 0; i < 600L * TICK_HZ && game.state == PLAYING; i++) {
            t = i * SUB_DT;
            if (balls[0].x > 182 && balls[0].y > 504 && fabs(balls[0].vy) < 5) { launch(strengths[g]); launches++; }
            bool pulse = (i % 200) < 90;
            flippers[0].pressed = pulse && balls[0].y > 469 && balls[0].x < CX && balls[0].x > 45;
            flippers[1].pressed = pulse && balls[0].y > 469 && balls[0].x >= CX && balls[0].x < mir(45);
            step(SUB_DT);
            if (i % TICK_HZ == 0) {
                stuck = (hypot(balls[0].x - lx, balls[0].y - ly) < 2 && balls[0].x < 182) ? stuck + 1 : 0;
                if (stuck > max_stuck) max_stuck = stuck;
                lx = balls[0].x; ly = balls[0].y;
            }
        }
        bool bad = max_stuck > 20 || game.state != OVER || !isfinite(balls[0].x) || !isfinite(balls[0].y) || launches < 3;
        printf("game %d: strength %.2f  score %6d  x%d  %3.0fs  launches %d  max_stuck %ds  %s\n",
               g + 1, strengths[g], game.score, game.mult, t, launches, max_stuck, bad ? "FAIL" : "ok");
        failures += bad;
    }
    printf(failures ? "SELFTEST FAILED (%d)\n" : "selftest passed\n", failures);
    return failures ? 1 : 0;
}
static int screenshot(const char *path) {
    static Uint32 px[W * H];
    start_game(); launch(0.55);
    for (int i = 0; i < 1420; i++) step(SUB_DT);
    if (app == RACE_GAME) demo_race();
    if (app == COMB_GAME) demo_comb();
    if (app == FLOE_GAME) demo_floe();
    if (app == ABYSS_GAME) demo_abyss();
    if (app == GLIM_GAME) demo_glim();
    if (app == KETTLE_GAME) demo_ket();
    if (app == TUMP_GAME) demo_tump();
    if (app == MAGPIE_GAME) demo_mag();
    if (app == PLOP_GAME) demo_plop();
    if (app == UMZUG_GAME) demo_van();
    if (fat()) render_fat(); else render(0);
    to_pixels(px);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(px, W, H, 32, W * 4, SDL_PIXELFORMAT_ARGB8888);
    if (!s || SDL_SaveBMP(s, path) != 0) { fprintf(stderr, "screenshot failed: %s\n", SDL_GetError()); return 1; }
    SDL_FreeSurface(s);
    return 0;
}

// ---------------------------------------------------------------------------
// Buttons on the Raspberry Pi's GPIO pins: each switch connects its pin to
// ground, the pins have pull-ups, so pressed reads low. Every signal pin sits
// right next to a ground pin, so both plugs of a button share one row.
// ---------------------------------------------------------------------------
#ifdef HAVE_GPIOD
static const unsigned int gpio_lines[PAD_COUNT] = {
    [PAD_LEFT] = 5,     // pin 29, ground on 30
    [PAD_RIGHT] = 13,   // pin 33, ground on 34
    [PAD_START] = 7,    // pin 26, ground on 25
    [PAD_LAUNCH] = 21,  // pin 40, ground on 39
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

static void write_state(void) {
    static int last = -1;
    int state = player_state();
    if (!state_file || state == last) return;
    last = state;
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s.tmp", state_file);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fputs(state == PLAYING ? "playing\n" : state == OVER ? "over\n" : "attract\n", f);
    fclose(f);
    rename(tmp, state_file);
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(int argc, char **argv) {
    bool fullscreen = false, sound = false, use_gpio = false;
    int rotate = -1, scale = 1;    // rotate -1: turn the picture when the panel reports a landscape mode
    build_table();

    int wanted = -1;               // the game asked for on the command line, else the one played last
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--race")) wanted = app = RACE_GAME;
        else if (!strcmp(argv[i], "--comb")) wanted = app = COMB_GAME;
        else if (!strcmp(argv[i], "--floe")) wanted = app = FLOE_GAME;
        else if (!strcmp(argv[i], "--abyss")) wanted = app = ABYSS_GAME;
        else if (!strcmp(argv[i], "--glim")) wanted = app = GLIM_GAME;
        else if (!strcmp(argv[i], "--kettle")) wanted = app = KETTLE_GAME;
        else if (!strcmp(argv[i], "--tump")) wanted = app = TUMP_GAME;
        else if (!strcmp(argv[i], "--magpie")) wanted = app = MAGPIE_GAME;
        else if (!strcmp(argv[i], "--plop")) wanted = app = PLOP_GAME;
        else if (!strcmp(argv[i], "--umzug")) wanted = app = UMZUG_GAME;
        else if (!strcmp(argv[i], "--selftest")) { persist_hi = false; return selftest(); }
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) { persist_hi = false; return screenshot(argv[i + 1]); }
        else if (!strcmp(argv[i], "--fullscreen")) fullscreen = true;
        else if (!strcmp(argv[i], "--sound")) sound = true;
        else if (!strcmp(argv[i], "--gpio")) use_gpio = true;
        else if (!strcmp(argv[i], "--state-file") && i + 1 < argc) state_file = argv[++i];
        else if (!strcmp(argv[i], "--settings") && i + 1 < argc) { helper = argv[++i]; has_menu = true; }
        else if (!strcmp(argv[i], "--rotate") && i + 1 < argc) rotate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
        else { fprintf(stderr, "usage: %s [--fullscreen] [--rotate 0|90|180|270] [--scale N] [--sound] [--gpio] [--state-file PATH] [--settings PATH] [--race | --comb | --floe | --abyss | --glim | --kettle | --tump | --magpie | --plop | --umzug] | --selftest | --screenshot out.bmp\n", argv[0]); return 2; }
    }
    if (scale < 1) scale = 1;
    bool sideways = rotate == 90 || rotate == 270;

    if (SDL_Init(SDL_INIT_VIDEO | (sound ? SDL_INIT_AUDIO : 0) | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    int ww = (sideways ? H : W) * scale, wh = (sideways ? W : H) * scale;
    SDL_Rect bounds;
    if (!fullscreen && !SDL_GetDisplayUsableBounds(0, &bounds)) {
        double fit = fmin(1, fmin(bounds.w * .94 / ww, bounds.h * .94 / wh));
        ww = lround(ww * fit); wh = lround(wh * fit);
    }
    SDL_Window *win = SDL_CreateWindow("VOID - Deep Space Pinball", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh,
                                       SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren && win) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "video setup: %s\n", SDL_GetError()); return 1; }
    SDL_Texture *small = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, RW, RH);
    if (small) SDL_SetTextureScaleMode(small, SDL_ScaleModeNearest);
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

    signal(SIGPIPE, SIG_IGN);
    load_hi();
    load_choice();
    load_times();
    load_comb();
    load_floe();
    load_abyss();
    load_glim();
    load_ket();
    load_tump();
    load_mag();
    load_plop();
    load_van();
    if (wanted >= 0) app = wanted;
    take_shots();
    SDL_Joystick *joy = NULL;
    bool kb_left = false, kb_right = false, kb_launch = false, kb_start = false, pad_prev[8] = { false };
    bool launch_was_held = false, mute[PAD_COUNT] = { false };
    double charge = 0;
    static Uint32 px[W * H];
    Uint64 last = SDL_GetPerformanceCounter();
    double acc = 0, fit = 1;
    int ow = W, oh = H, angle = 0;             // how the picture sits on the panel

    for (bool running = true; running;) {
        Uint64 c = SDL_GetPerformanceCounter();
        double dt = (double)(c - last) / SDL_GetPerformanceFrequency();
        last = c;
        if (dt > 0.05) dt = 0.05;

        double tap_x = 0, tap_y = 0;           // in panel pixels from the top left
        bool tapped = false;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            else if (ev.type == SDL_JOYDEVICEADDED && !joy) joy = SDL_JoystickOpen(ev.jdevice.which);
            else if (ev.type == SDL_JOYDEVICEREMOVED && joy && ev.jdevice.which == SDL_JoystickInstanceID(joy)) {
                SDL_JoystickClose(joy); joy = NULL;
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                int mw, mh;
                SDL_GetWindowSize(win, &mw, &mh);
                tap_x = (double)ev.button.x * ow / mw; tap_y = (double)ev.button.y * oh / mh;
                tapped = true;
            } else if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
                bool down = ev.type == SDL_KEYDOWN;
                if (down && ev.key.repeat) continue;
                switch (ev.key.keysym.scancode) {
                case SDL_SCANCODE_ESCAPE: if (down) running = false; break;
                case SDL_SCANCODE_LEFT: case SDL_SCANCODE_Z: case SDL_SCANCODE_LSHIFT: kb_left = down; break;
                case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_M: case SDL_SCANCODE_RSHIFT: kb_right = down; break;
                case SDL_SCANCODE_X: if (down && !settings_pause(0)) nudge(1); break;
                case SDL_SCANCODE_N: if (down && !settings_pause(0)) nudge(-1); break;
                case SDL_SCANCODE_RETURN: kb_start = down; break;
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
        b[PAD_LEFT] |= kb_left; b[PAD_RIGHT] |= kb_right; b[PAD_START] |= kb_start; b[PAD_LAUNCH] |= kb_launch;
#ifdef __linux__
        double u, v;
        if (touch_read(&u, &v)) {
            // A portrait touch grid already matches the picture; a landscape one matches the panel.
            tapped = true;
            if (touch_portrait && ow > oh) { double t = u; u = 1-v; v = t; }
            tap_x = u * ow; tap_y = v * oh;
        }
#endif
        untouched = tapped || b[PAD_LEFT] || b[PAD_RIGHT] || b[PAD_START] || b[PAD_LAUNCH] ? 0 : untouched + dt;
        bool in_menu = settings_open();
        settings_input(b, dt);
        if (tapped) {
            double x = (tap_x - ow / 2.0) / fit, y = (tap_y - oh / 2.0) / fit, t = x;
            if (angle == 90) { x = y; y = -t; }
            else if (angle == 180) { x = -x; y = -y; }
            else if (angle == 270) { x = -y; y = t; }
            settings_tap(x + W / 2.0, y + H / 2.0);
        }
        settings_step(dt);
        // The press that opens or closes the menu must not reach the game.
        // Neither may a button that is still held once the menu has closed.
        in_menu |= settings_open();
        for (int i = 0; i < PAD_COUNT; i++) {
            mute[i] = in_menu || (mute[i] && b[i]);
            if (mute[i]) b[i] = false;
        }
        bool paused = settings_pause(dt);
        if (app == RACE_GAME) race_input(b, in_menu || paused, dt);
        else engine_hz = 0;
        if (app == COMB_GAME) comb_input(b, in_menu || paused, dt);
        if (app == FLOE_GAME) floe_input(b, in_menu || paused, dt);
        if (app == ABYSS_GAME) aby_input(b, in_menu || paused, dt);
        if (app == GLIM_GAME) glim_input(b, in_menu || paused, dt);
        if (app == KETTLE_GAME) ket_input(b, in_menu || paused, dt);
        if (app == TUMP_GAME) tump_input(b, in_menu || paused, dt);
        if (app == MAGPIE_GAME) mag_input(b, in_menu || paused, dt);
        if (app == PLOP_GAME) plop_input(b, in_menu || paused, dt);
        if (app == UMZUG_GAME) van_input(b, in_menu || paused, dt);
        for (int i = 0; fat() && i < PAD_COUNT; i++) b[i] = false;   // VOID rests meanwhile
        if (b[PAD_START] && !pad_prev[PAD_START]) press_start();
        memcpy(pad_prev, b, sizeof b);

        // Launch button: charge while held, fire on release.
        bool launch_held = b[PAD_LAUNCH];
        if (in_menu) charge = 0;               // opening the menu cancels a shot
        else if (launch_held && in_lane()) charge = fmin(1, charge + dt / LAUNCH_CHARGE_TIME);
        else if (launch_was_held) { launch(charge); charge = 0; }
        launch_was_held = launch_held;

        bool l = !game.tilt && b[PAD_LEFT], r = !game.tilt && b[PAD_RIGHT];
        if ((l && !flippers[0].pressed) || (r && !flippers[1].pressed)) sfx_flip();
        if (l && !flippers[0].pressed) lane_change(-1);
        if (r && !flippers[1].pressed) lane_change(1);
        flippers[0].pressed = l; flippers[1].pressed = r;

        if (!paused && !fat()) for (acc += dt; acc >= SUB_DT; acc -= SUB_DT) step(SUB_DT);

        write_state();
        // The other games are small pictures, which the graphics chip can enlarge by itself.
        bool small_picture = small && fat() && !settings_open() && menu.resume <= 0;
        if (small_picture) {
            paint_fat(); small_overlay();
            small_pixels(px);
            SDL_UpdateTexture(small, NULL, px, RW * 4);
        } else {
            if (settings_open()) draw_settings();
            else { if (fat()) render_fat(); else render(charge); draw_overlay(); }
            to_pixels(px);
            preview_pixels(px);
            SDL_UpdateTexture(tex, NULL, px, W * 4);
        }

        SDL_GetRendererOutputSize(ren, &ow, &oh);
        angle = rotate >= 0 ? rotate : fullscreen && ow > oh ? 90 : 0;
        bool turned = angle == 90 || angle == 270;
        fit = fmin((double)ow / (turned ? H : W), (double)oh / (turned ? W : H));
        int dw = lround(W * fit), dh = lround(H * fit);
        SDL_Rect dst = { (ow - dw) / 2, (oh - dh) / 2, dw, dh };
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderCopyEx(ren, small_picture ? small : tex, NULL, &dst, angle, NULL, SDL_FLIP_NONE);
        SDL_RenderPresent(ren);
    }

    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    SDL_Quit();
    return 0;
}
