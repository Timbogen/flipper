// Browser build of the game: the rules, physics and artwork come unchanged
// from game/flipper.c. build.py passes everything above its "Headless modes"
// section as game.inc, which leaves out the desktop window and the Pi's GPIO.
#include "game.inc"

enum { LEFT = 1, RIGHT = 2, START = 4, LAUNCH = 8 };
#define EXPORT(name) __attribute__((export_name(#name))) name

static int held, shown;
static bool pilot = true;
static double charge, acc, flip_t[2], rest_t[2], over_t;
static unsigned shots;

uint8_t *EXPORT(pixels)(void) { return buf; }
int EXPORT(buttons)(void) { return shown; }      // what the cabinet's buttons should show
int EXPORT(playing)(void) { return game.state == PLAYING; }
int EXPORT(score)(void) { return game.score; }

void EXPORT(init)(void) {
    persist_hi = false;
    build_table();
    start_game();
}

// Hand the table to the visitor with a fresh game, or back to the autopilot.
void EXPORT(control)(int human) {
    pilot = !human;
    held = 0; charge = 0; over_t = 0;
    start_game();
}

void EXPORT(input)(int mask) {
    if (!pilot && (mask & START) && !(held & START)) press_start();
    held = mask;
}

// Flip when a falling ball comes within reach, launch near half power.
static int autopilot(double dt) {
    int mask = 0;
    if (game.state != PLAYING) {
        if ((over_t += dt) > 3) { over_t = 0; start_game(); }
        return 0;
    }
    for (int side = 0; side < 2; side++) {
        rest_t[side] -= dt;
        for (int i = 0; i < live; i++) {
            const Ball *b = &balls[i];
            double x = side ? mir(b->x) : b->x;
            if (b->active && !b->pipe && !b->tunnel && b->vy > 0 && b->y > 462 && b->y < 500 &&
                x > 56 && x < CX + 2 && rest_t[side] <= 0) { flip_t[side] = .16; rest_t[side] = .3; }
        }
        if ((flip_t[side] -= dt) > 0) mask |= side ? RIGHT : LEFT;
    }
    static const double power[] = { .5, .78, .55, .95, .5 };
    if (in_lane() && charge < power[shots % 5]) mask |= LAUNCH;
    else if (charge > 0) shots++;
    return mask;
}

static void play(double dt) {
    dt = clampd(dt, 0, .05);
    int now = pilot ? autopilot(dt) : held;
    if ((now & LAUNCH) && in_lane()) charge = fmin(1, charge + dt / LAUNCH_CHARGE_TIME);
    else if (charge > 0) { launch(charge); charge = 0; }
    for (int side = 0; side < 2; side++) {
        bool down = !game.tilt && (now & (side ? RIGHT : LEFT));
        if (down && !flippers[side].pressed) lane_change(side ? 1 : -1);
        flippers[side].pressed = down;
    }
    shown = now;
    for (acc += dt; acc >= SUB_DT; acc -= SUB_DT) step(SUB_DT);
}

void EXPORT(frame)(double dt) {
    play(dt);
    render(charge);
}

// Play ahead without drawing, for a first picture with a ball in play.
void EXPORT(skip)(int frames) {
    while (frames-- > 0) play(1.0 / 60);
    render(charge);
}
