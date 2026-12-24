// Renders game scenes for the video from the real rules in game/flipper.c.
// Usage: capture <scene> log | capture <scene> dump <first> <count> <zoom>
//   log   prints one line per 60 Hz frame, to pick a window
//   dump  writes 1080x1920 8-bit grey frames to stdout, following the ball
#include "game.inc"
enum { OW = 1080, OH = 1920 };
static double charge, acc, flip_t[2], rest_t[2];
static unsigned shots;

static void pilot(double dt) {   // same idea as the website's autopilot
    bool down[2];
    for (int side = 0; side < 2; side++) {
        rest_t[side] -= dt;
        for (int i = 0; i < live; i++) {
            const Ball *b = &balls[i];
            double x = side ? mir(b->x) : b->x;
            if (b->active && !b->pipe && !b->tunnel && b->vy > 0 && b->y > 462 && b->y < 500 &&
                x > 56 && x < CX + 2 && rest_t[side] <= 0) { flip_t[side] = .16; rest_t[side] = .3; }
        }
        down[side] = (flip_t[side] -= dt) > 0;
        if (down[side] && !flippers[side].pressed) lane_change(side ? 1 : -1);
        flippers[side].pressed = down[side];
    }
    static const double power[] = { .5, .78, .55, .95, .5 };
    if (in_lane() && charge < power[shots % 5]) charge = fmin(1, charge + dt / LAUNCH_CHARGE_TIME);
    else if (charge > 0) { shots++; launch(charge); charge = 0; }
}

// The stippled planet and stars from the website (the shader in site/main.js).
// Usage: capture space dump <first> <count> <x> <y> <radius>
static float grain(int px, int py) {
    uint32_t x = (uint32_t)(px + 4096) + (uint32_t)(py + 65536) * 8192u;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (x & 65535u) / 65536.f;
}
static int space(int first, int count, double px, double py, double radius) {
    enum { CELL = 4 };
    static uint8_t out[OW * OH];
    double R = floor(radius / CELL);
    for (int f = first; f < first + count; f++) {
        double time = f / 60. * 3;
        int ox = px / CELL, oy = (py - f * .25) / CELL;
        for (int cy = 0; cy < OH / CELL; cy++) for (int cx = 0; cx < OW / CELL; cx++) {
            float star = grain(cx, cy);
            bool lit = star < .0012 && sin(time * .7 + star * 90000) > -.75;
            int x = cx - ox, y = cy - oy;
            double u = x / R, v = y / R, d = 1 - u * u - v * v;
            if (d > 0) {
                double z = sqrt(d), a = v * 200 + 50 * u - 30 * z + 2 * sin(16 * u + time * .12);
                double albedo = .68 + .18 * sin(a * .11 + time * .05) + .1 * sin(a * .4 - time * .08);
                double glow = (-.65 * u - .65 * v - .39 * z) * albedo + .17 * exp(-z * 18);
                lit = grain(x, y) < glow || d < 3 / R;
            }
            double tilted = v + .25 * u, e = hypot(u, tilted / .14);
            if (d < 0 || tilted > 0) {
                double k = (e - 1.52) / .038, near = floor(k + .5), width = hypot(u, tilted / .0196) / e / R / .038;
                if (near >= 0 && near <= 5 && fabs(k - near) < .5 * width) lit = grain(x + 77, y + 77) < .62;
            }
            for (int i = 0; i < CELL; i++) memset(out + (cy * CELL + i) * OW + cx * CELL, lit ? 255 : 0, CELL);
        }
        fwrite(out, 1, sizeof out, stdout);
    }
    return 0;
}

int main(int argc, char **argv) {
    if (!strcmp(argv[1], "space")) return space(atoi(argv[3]), atoi(argv[4]), atof(argv[5]), atof(argv[6]), atof(argv[7]));
    const char *scene = argv[1];
    bool dump = !strcmp(argv[2], "dump");
    int first = dump ? atoi(argv[3]) : 0, count = dump ? atoi(argv[4]) : 3600;
    double zoom = dump ? atof(argv[5]) : 1, cx = W / 2., cy = H / 2.;
    persist_hi = false;
    build_table();
    start_game();
    if (!strcmp(scene, "multi")) game.locks = 2;
    static uint8_t out[OW * OH];
    for (int f = 0; f < first + count; f++) {
        double dt = 1. / 60;
        if (game.state != PLAYING) start_game();
        if (f == 200 && !strcmp(scene, "multi")) { balls[0].pipe = 0; capture(&balls[0]); }
        if (f == 200 && !strcmp(scene, "raider")) { game.sector = 2; game.armor = 3; game.mult = 4; game.score = 612300; }
        int score = game.score, armor = game.armor;
        pilot(dt);
        for (acc += dt; acc >= SUB_DT; acc -= SUB_DT) step(SUB_DT);
        const Ball *b = &balls[0];
        double vw = OW / zoom, vh = OH / zoom;
        double tx = live ? b->x * UNIT : W / 2., ty = live ? b->y * UNIT + (H - ART_H) : H / 2.;
        tx = vw >= W ? W / 2. : clampd(tx, vw / 2, W - vw / 2);
        ty = vh >= H ? H / 2. : clampd(ty, vh / 2, H - vh / 2);
        double k = f <= first ? 1 : .09;
        cx += (tx - cx) * k; cy += (ty - cy) * k;
        if (!dump) {
            printf("%d t%.2f live%d x%.0f y%.0f pipe%d tun%d +%d armor%d>%d ball%d %s\n", f, f / 60., live,
                   b->x, b->y, b->pipe != 0, b->tunnel > 0, game.score - score, armor, game.armor, game.ball_no, game.msg_t > 0 ? game.msg : "");
            continue;
        }
        if (f < first) continue;
        render(charge);
        for (int y = 0; y < OH; y++) for (int x = 0; x < OW; x++) {
            int sum = 0;
            for (int s = 0; s < 4; s++) {
                int u = (int)floor(cx + (x + .25 + .5 * (s & 1) - OW / 2) / zoom);
                int v = (int)floor(cy + (y + .25 + .5 * (s >> 1) - OH / 2) / zoom);
                if (u >= 0 && u < W && v >= 0 && v < H && buf[v * W + u]) sum++;
            }
            out[y * OW + x] = (uint8_t)(sum * 255 / 4);
        }
        fwrite(out, 1, sizeof out, stdout);
    }
}
