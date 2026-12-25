// FLOE, the fourth game: an airship over the polar sea. The ice is melting; let down the
// rope, lift the animals off their floes and bring them to the lighthouse. Nobody shoots.
//   left, right   fly                 both for a second: settings menu
//   START         rise while held, else the airship sinks slowly; it floats on water
//   LAUNCH        let the rope down while held
// Lengths are fat pixels, times seconds. x grows to the right with the lighthouse in the
// middle, heights are above the sea. Drawn with the fat pixels and the palette of racer.h.
enum { SEA_W = 1500, HOME_X = 750, SEA_Y = 408, MAP_Y = 452, SKY_TOP = 40, FLOE_CEILING = 250, CLOUD_H = 318,
       FLOES = 8, ANIMALS = FLOES*2, BASKET = 6, SHIPS = 3, CLOUDS = 4, GULLS = 3, SPOUTS = 2 };
#define FLOE_SPEED 112.0
#define FLOE_RISE 80.0
#define FLOE_SINK 46.0
#define ROPE_MAX 74.0
#define ROPE_MIN 9.0
#define WARN_TIME 1.4          // a cloud flickers this long before it strikes
#define SWIM_TIME 18.0         // then an animal swims off by itself
enum { ON_ICE, SWIMMING, IN_BASKET, SAFE_HOME, SWAM_OFF };
typedef struct { int state, kind, ice; double x, t; } Animal;
static struct {
    int state, score, hi, night, ships, face, haul;
    double time, clock, x, y, vx, vy, turn, cam, gone, safe, rope, ang, swing, hop, msg_t, done, gull_t;
    Animal who[ANIMALS];
    struct { double x, w, life, full; } ice[FLOES];
    struct { double x, dir, charge, bolt, rest; } cloud[CLOUDS];
    struct { bool on; double x, h, dir, t; } gull[GULLS];
    struct { bool on; double x, dir; } spout[SPOUTS];
    bool was[PAD_COUNT], record;
    unsigned seed;
    char msg[24];
} floe;

static double floe_chance(void) { return noise(++floe.seed)%1000/1000.0; }
static void floe_say(const char *s) { snprintf(floe.msg, sizeof floe.msg, "%s", s); floe.msg_t = 1.8; }
static int animals(int state) { int n = 0; for (int i = 0; i < ANIMALS; i++) n += floe.who[i].state == state; return n; }
static void save_floe(void) {
    FILE *f = persist_hi ? data_file("floe", "w") : NULL;
    if (f) { fprintf(f, "%d\n", floe.hi); fclose(f); }
}
static void load_floe(void) {
    FILE *f = data_file("floe", "r");
    if (f) { if (fscanf(f, "%d", &floe.hi) != 1 || floe.hi < 0) floe.hi = 0; fclose(f); }
}
static double ice_half(int i) { return floe.ice[i].w*(.4+.6*fmax(0, floe.ice[i].life/floe.ice[i].full))/2; }
static void floe_launch(void) {
    floe.x = HOME_X; floe.y = 96; floe.vx = floe.vy = floe.ang = floe.swing = 0;
    floe.rope = ROPE_MIN; floe.safe = 2; floe.gone = 0;
}
static void new_night(void) {
    int order[FLOES];
    for (int i = 0; i < FLOES; i++) order[i] = i;
    for (int i = FLOES-1; i > 0; i--) { int k = (int)(floe_chance()*(i+1)), q = order[i]; order[i] = order[k]; order[k] = q; }
    for (int i = 0; i < FLOES; i++) {
        int far = i%4+1;
        floe.ice[i].x = HOME_X+(i < 4 ? -1 : 1)*(far*165+floe_chance()*30);
        floe.ice[i].w = 64+floe_chance()*22;
        floe.ice[i].life = floe.ice[i].full = (64+order[i]*15)*pow(.93, floe.night-1);
        for (int k = 0; k < 2; k++) floe.who[i*2+k] = (Animal){ .state = ON_ICE, .kind = (i+k+floe.night)%3, .ice = i, .x = floe.ice[i].x+(k ? 9 : -9) };
    }
    memset(floe.cloud, 0, sizeof floe.cloud); memset(floe.gull, 0, sizeof floe.gull); memset(floe.spout, 0, sizeof floe.spout);
    for (int i = 0; i < CLOUDS; i++) { floe.cloud[i].x = 160+i*390+floe_chance()*60; floe.cloud[i].dir = i%2 ? 1 : -1; floe.cloud[i].rest = 5; }
    for (int i = 0; i < SPOUTS && i < floe.night-1; i++) { floe.spout[i].on = true; floe.spout[i].x = i ? 200 : 1300; floe.spout[i].dir = i ? 1 : -1; }
    floe.gull_t = 9; floe.done = 0; floe.haul = 0;
    floe_launch();
    char s[24];
    snprintf(s, sizeof s, "NIGHT %d", floe.night);
    floe_say(floe.night > 1 ? s : "HOLD RED FOR THE ROPE");
}
static void start_floe(void) {
    int hi = floe.hi;
    unsigned seed = floe.seed+(unsigned)SDL_GetPerformanceCounter();
    bool was[PAD_COUNT];
    memcpy(was, floe.was, sizeof was);
    memset(&floe, 0, sizeof floe);
    memcpy(floe.was, was, sizeof was);
    floe.hi = hi; floe.seed = seed;
    floe.state = PLAYING; floe.ships = SHIPS; floe.night = 1; floe.face = 1; floe.turn = 1;
    new_night();
    floe.cam = floe.x-RW/2;
}
static void floe_title(void) { floe.state = ATTRACT; floe.time = 0; }
static void floe_over(void) {
    floe.state = OVER; floe.time = 0;
    floe.record = floe.score > floe.hi;
    if (floe.record) { floe.hi = floe.score; save_floe(); }
    sfx_drain();
}
static void overboard(Animal *a, double x) { a->state = SWIMMING; a->x = clampd(x, 20, SEA_W-20); a->t = SWIM_TIME; }
static void floe_crash(void) {
    if (floe.safe > 0 || floe.gone > 0) return;
    floe.gone = 2.2; floe.ships--; floe.haul = 0;
    // Whoever was aboard swims, and can still be picked up.
    int k = 0;
    for (int i = 0; i < ANIMALS; i++) if (floe.who[i].state == IN_BASKET) { overboard(&floe.who[i], floe.x+(k%2 ? 1 : -1)*(8+k*7)); k++; }
    floe_say(k ? "THEY CAN SWIM!" : "AIRSHIP LOST");
    sfx_tilt();
}
static void hook_at(double *x, double *h) { *x = floe.x+sin(floe.ang)*(floe.rope+6); *h = fmax(0, floe.y-cos(floe.ang)*floe.rope); }

static void floe_weather(double dt) {
    for (int i = 0; i < SDL_min(CLOUDS, 1+floe.night); i++) {
        double d = floe.x-floe.cloud[i].x;
        if (floe.cloud[i].bolt > 0) {
            if (fabs(d) < 15) floe_crash();
            if ((floe.cloud[i].bolt -= dt) <= 0) floe.cloud[i].rest = fmax(2.5, 6-floe.night*.5);
        } else if (floe.cloud[i].charge > 0) {
            if ((floe.cloud[i].charge -= dt) <= 0) { floe.cloud[i].bolt = .3; sfx_launch(1); }
        } else {
            floe.cloud[i].x += floe.cloud[i].dir*(13+2*floe.night)*dt;
            if (floe.cloud[i].x < 30 || floe.cloud[i].x > SEA_W-30) { floe.cloud[i].x = clampd(floe.cloud[i].x, 30, SEA_W-30); floe.cloud[i].dir = -floe.cloud[i].dir; }
            floe.cloud[i].rest -= dt;
            // The lighthouse keeps them from striking close by.
            if (floe.cloud[i].rest <= 0 && fabs(d) < 62 && floe.gone <= 0 && fabs(floe.cloud[i].x-HOME_X) > 95) floe.cloud[i].charge = WARN_TIME;
        }
    }
    for (int i = 0; i < SPOUTS; i++) if (floe.spout[i].on) {
        floe.spout[i].x += floe.spout[i].dir*(20+3*floe.night)*dt;
        double from = i ? 60 : HOME_X+130, to = i ? HOME_X-130 : SEA_W-60;
        if (floe.spout[i].x < from || floe.spout[i].x > to) { floe.spout[i].x = clampd(floe.spout[i].x, from, to); floe.spout[i].dir = -floe.spout[i].dir; }
        if (fabs(floe.x-floe.spout[i].x) < 17 && floe.y < 104) floe_crash();
    }
    if ((floe.gull_t -= dt) <= 0) {
        for (int i = 0; i < GULLS; i++) if (!floe.gull[i].on) {
            double dir = floe_chance() < .5 ? -1 : 1;
            floe.gull[i].on = true; floe.gull[i].dir = dir; floe.gull[i].t = 0;
            floe.gull[i].x = floe.cam+(dir > 0 ? -20 : RW+20); floe.gull[i].h = clampd(floe.y+floe_chance()*50-10, 60, FLOE_CEILING);
            break;
        }
        floe.gull_t = fmax(3, 9-floe.night)+floe_chance()*4;
    }
    for (int i = 0; i < GULLS; i++) if (floe.gull[i].on) {
        floe.gull[i].t += dt; floe.gull[i].x += floe.gull[i].dir*82*dt;
        double h = floe.gull[i].h+14*sin(floe.gull[i].t*2.4);
        if (fabs(floe.gull[i].x-floe.cam-RW/2) > RW) floe.gull[i].on = false;
        if (floe.gone > 0 || floe.safe > 0 || fabs(floe.gull[i].x-floe.x) > 24 || fabs(h-floe.y-16) > 17) continue;
        // A bump shakes the basket: one falls out and swims.
        floe.safe = 1.4; floe.vx += floe.gull[i].dir*70;
        for (int k = 0; k < ANIMALS; k++) if (floe.who[k].state == IN_BASKET) { overboard(&floe.who[k], floe.x); floe_say("ONE FELL OUT!"); break; }
        sfx_sling();
    }
}
static void floe_animals(double dt) {
    double hx, hh;
    hook_at(&hx, &hh);
    floe.hop = fmax(0, floe.hop-dt);
    bool here = floe.gone <= 0;
    for (int i = 0; i < FLOES; i++) floe.ice[i].life = fmax(0, floe.ice[i].life-dt);
    for (int i = 0; i < ANIMALS; i++) {
        Animal *a = &floe.who[i];
        if (a->state == ON_ICE) {
            if (floe.ice[a->ice].life <= 0) { overboard(a, a->x); continue; }
            double mid = floe.ice[a->ice].x, half = ice_half(a->ice)-5;
            if (here && fabs(hx-a->x) < 60 && hh < 60) a->x += clampd(hx-a->x, -32*dt, 32*dt);
            a->x = clampd(a->x, mid-half, mid+half);
        } else if (a->state == SWIMMING) {
            if (here && fabs(hx-a->x) < 50) a->x += clampd(hx-a->x, -15*dt, 15*dt);
            if ((a->t -= dt) <= 0) { a->state = SWAM_OFF; continue; }
        } else continue;
        if (!here || fabs(hx-a->x) > 14 || hh > 17 || floe.hop > 0 || floe.done > 0) continue;
        if (animals(IN_BASKET) >= BASKET) { if (floe.msg_t <= 0) floe_say("BASKET IS FULL"); continue; }
        a->state = IN_BASKET; floe.hop = .42;
        sfx_target();
    }
    if (here && fabs(hx-HOME_X) < 32 && hh < 44 && floe.hop <= 0) {
        for (int i = 0; i < ANIMALS; i++) if (floe.who[i].state == IN_BASKET) {
            floe.who[i].state = SAFE_HOME; floe.hop = .24;
            floe.score = SDL_min(9999999, floe.score+100+25*floe.haul); floe.haul++;         // full baskets pay more
            sfx_tick(); sfx_target();
            break;
        }
        if (!animals(IN_BASKET)) floe.haul = 0;
    }
}
static void floe_step(const bool *b, double dt) {
    floe.time += dt; floe.clock += dt;
    floe.msg_t = fmax(0, floe.msg_t-dt);
    if (floe.state != PLAYING) return;
    floe.safe = fmax(0, floe.safe-dt);
    if (floe.gone > 0) {
        floe.vy -= 60*dt; floe.y = fmax(-20, floe.y+floe.vy*dt);
        if ((floe.gone -= dt) <= 0) { if (floe.ships <= 0) { floe_over(); return; } floe_launch(); }
    } else {
        int dir = b[PAD_RIGHT]-b[PAD_LEFT];
        if (dir) floe.face = dir;
        double before = floe.vx;
        floe.vx += (dir*FLOE_SPEED-floe.vx)*(1-exp(-(dir ? 2.6 : 3.2)*dt));
        floe.vy += ((b[PAD_START] ? FLOE_RISE : -FLOE_SINK)-floe.vy)*(1-exp(-4*dt));
        floe.x += floe.vx*dt; floe.y += floe.vy*dt;
        if (floe.x < 30 || floe.x > SEA_W-30) { floe.x = clampd(floe.x, 30, SEA_W-30); floe.vx = 0; }
        double low = fabs(floe.x-HOME_X) < 26 ? 34 : 12;                        // the rock, or the sea
        if (floe.y < low) { floe.y = low; floe.vy = fmax(0, floe.vy); }
        if (floe.y > FLOE_CEILING) { floe.y = FLOE_CEILING; floe.vy = fmin(0, floe.vy); }
        floe.rope = clampd(floe.rope+(b[PAD_LAUNCH] ? 105 : -130)*dt, ROPE_MIN, ROPE_MAX);
        // The rope swings behind the airship.
        floe.swing += (-22*floe.ang-3.2*floe.swing)*dt-(floe.vx-before)*.018;
        floe.ang = clampd(floe.ang+floe.swing*dt, -.8, .8);
    }
    floe.turn += clampd(floe.face-floe.turn, -5*dt, 5*dt);
    double look = clampd(floe.x+floe.vx*.35-RW/2, 0, SEA_W-RW);
    floe.cam += (look-floe.cam)*(1-exp(-3.5*dt));
    floe_weather(dt);
    floe_animals(dt);
    if (floe.done > 0) {
        if ((floe.done -= dt) > 0) return;
        if (animals(SAFE_HOME)*2 < ANIMALS) { floe_over(); return; }
        floe.night++; new_night();
        return;
    }
    if (floe.gone > 0 || animals(ON_ICE)+animals(SWIMMING)+animals(IN_BASKET)) return;
    int home = animals(SAFE_HOME);
    floe.done = 4; floe.score = SDL_min(9999999, floe.score+home*50*floe.night);
    if (home == ANIMALS) { if (floe.ships < SHIPS+1) floe.ships++; floe_say("ALL ARE SAFE!"); sfx_bank(); }
    else if (home*2 >= ANIMALS) { floe_say("WELL DONE"); sfx_start(); }
    else floe_say("TOO FEW ARE SAFE");
}
// Buttons as held right now; paused while the menu is open or counting down.
static void floe_input(const bool *b, bool paused, double dt) {
    bool start = b[PAD_START] && !floe.was[PAD_START];
    memcpy(floe.was, b, sizeof floe.was);
    if (paused) return;
    if (floe.state != PLAYING && start && (floe.state == ATTRACT || floe.time > 1)) { start_floe(); sfx_start(); }
    for (double rest = fmin(dt, .25); rest > 1e-9; rest -= 1/60.) floe_step(b, fmin(rest, 1/60.));
}
// Flies to whoever needs it most. For the self test and the picture in the menu.
static void floe_robot(bool *b) {
    memset(b, 0, sizeof(bool)*PAD_COUNT);
    if (floe.gone > 0 || floe.state != PLAYING) return;
    double goal = HOME_X, least = 1e9, hx, hh;
    hook_at(&hx, &hh);
    int full = animals(IN_BASKET);
    if (full < BASKET) for (int i = 0; i < ANIMALS; i++) {
        const Animal *a = &floe.who[i];
        double d = fabs(a->x-floe.x), left = a->state == SWIMMING ? a->t : a->state == ON_ICE ? floe.ice[a->ice].life+SWIM_TIME : 0;
        if (left <= 0 || d > left*90) continue;
        double cost = d+left*1.2+(full >= 4 ? 260 : 0);
        if (cost < least) { least = cost; goal = a->x; }
    }
    if (full && least > 330) goal = HOME_X;
    double d = goal-floe.x, height = fabs(d) < 40 ? goal == HOME_X ? 84 : 58 : 96;
    int dir = fabs(d+(goal-hx)*.4-floe.vx*.4) < 6 ? 0 : d-floe.vx*.4 > 0 ? 1 : -1;
    for (int i = 0; i < SPOUTS; i++) if (floe.spout[i].on && fabs(floe.spout[i].x-floe.x) < 85) { height = 132; if (floe.y < 112 && (floe.spout[i].x-floe.x)*dir > 0) dir = -dir; }
    for (int i = 0; i < CLOUDS; i++) if ((floe.cloud[i].charge > 0 || floe.cloud[i].bolt > 0) && fabs(floe.cloud[i].x-floe.x) < 34) dir = floe.x > floe.cloud[i].x ? 1 : -1;
    b[PAD_LEFT] = dir < 0; b[PAD_RIGHT] = dir > 0;
    b[PAD_START] = floe.y+floe.vy*.25 < height;
    b[PAD_LAUNCH] = fabs(d) < 45;
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static const char *const floe_art[3][8] = {
    { "O......O.", "OO....OO.", "OOOOOOOO.", "OBOOOOBO.", "OOWBBWOO.", ".WWWWWW.O", ".OOOOOOOW", ".O.OO.O.." },       // a fox
    { ".........", "..SSSS...", ".SSSSSS..", ".BSSSSB..", ".SSBBSS..", ".SSSSSSS.", "SSSCCSSSS", "S.CCCC..S" },       // a seal pup
    { "..BBBB...", ".BBBBBB..", ".WBWWBW..", ".WWOOWW..", ".BWRRWB..", "BBWWWWBB.", "B.WWWW.B.", "..O..O..." },       // a puffin
};
static void put_animal(int x, int y, int kind, bool flip) {           // y is where the feet are
    for (int pass = 0; pass < 2; pass++) for (int j = 0; j < 8; j++) for (int i = 0; i < 9; i++) {
        char ch = floe_art[kind][j][i];
        if (ch == '.') continue;
        int u = x+(flip ? 4-i : i-4), v = y-8+j;
        if (!pass) { box(u-1, v, u+2, v+1, BLACK); box(u, v-1, u+1, v+2, BLACK); continue; }
        rdot(u, v, ch == 'O' ? ORANGE : ch == 'W' ? WHITE : ch == 'B' ? TAR : ch == 'S' ? STONE : ch == 'C' ? CREAM : RED);
    }
}
static void put_airship(int x, int y, double turn, double tilt, bool torn, double t) {     // y is the floor of the basket
    int top = y-31, wide = 25;
    for (int v = -13; v <= 13; v++) for (int u = -wide; u <= wide; u++) {
        double d = u*u/(double)(wide*wide)+v*v/169.0;
        int w = (int)lround(u*tilt);
        if (d > 1) continue;
        int c = d > .88 ? BLACK : abs(v) < 4 ? CREAM : v < -8 ? SALMON : v > 8 ? SHADE : RED;
        if (torn && (u+v*2+60)%9 < 3) c = BLACK;
        rdot(x+u, top+v+w, c);
    }
    // Fins at the stern, a propeller behind the basket.
    int back = turn > 0 ? -1 : 1, sx = x+(int)lround(-turn*24), sy = top+(int)lround(-turn*24*tilt);
    for (int k = 0; k < 8; k++) { box(SDL_min(sx, sx+back*k), sy-4-k, SDL_max(sx, sx+back*k)+1, sy-3-k, YELLOW); box(SDL_min(sx, sx+back*k), sy+4+k, SDL_max(sx, sx+back*k)+1, sy+5+k, ORANGE); }
    rline(x-9, top+12, x-7, y-9, 1, STONE); rline(x+9, top+12, x+7, y-9, 1, STONE);
    box(x-10, y-9, x+11, y+1, BLACK); box(x-9, y-8, x+10, y, BROWN); box(x-9, y-8, x+10, y-6, SAND);
    for (int k = -7; k < 9; k += 4) box(x+k, y-6, x+k+1, y, SHADE);
    int px = x+back*13, spin = (int)(t*30)%3;
    box(SDL_min(px, x), y-5, SDL_max(px, x), y-4, STONE);
    box(px, y-5-spin*3, px+1, y-3+spin*3, WHITE);
}
static void put_aurora(double t, double cam) {
    static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    for (int y = SKY_TOP; y < SEA_Y; y++) {
        double u = (y-SKY_TOP)/(double)(SEA_Y-SKY_TOP);
        for (int x = 0; x < RW; x++) { double v = u*2.2+bayer[y&3][x&3]/16.0; rb[y][x] = (uint8_t)(v < 1 ? BLACK : v < 2.55 ? NAVY : HILL); }
    }
    for (int i = 0; i < 70; i++) { int x = (int)(noise((unsigned)i)%RW), y = SKY_TOP+(int)(noise((unsigned)i+500)%230); rdot(x, y, i%6 ? STONE : WHITE); }
    // Three curtains of light, each hanging from a slow wave.
    static const uint8_t light[3][3] = { { LIME, GRASS1, PINEGREEN }, { CYAN, SKY1, BLUE }, { PINK, PURPLE, NAVY } };
    for (int k = 2; k >= 0; k--) for (int x = 0; x < RW; x++) {
        double q = x+cam*.12+k*190, y0 = 96+k*34+22*sin(q*.021+t*.22+k)+9*sin(q*.057-t*.35), tall = 58+26*sin(q*.043+t*.5+k*2)+9*sin(q*.31);
        for (int v = 0; v < tall; v++) {
            double u = v/tall;
            if (bayer[((int)y0+v)&3][x&3] < 15*(1-u)*(1-u)) rdot(x, (int)y0+v, light[k][u < .12 ? 0 : u < .4 ? 1 : 2]);
        }
    }
    // Icebergs on the horizon.
    for (int x = 0; x < RW; x++) {
        double q = x+cam*.35;
        int h = (int)(18+13*sin(q*.031)+9*fabs(sin(q*.083))+5*fabs(sin(q*.21)));
        box(x, SEA_Y-h, x+1, SEA_Y, GREY); box(x, SEA_Y-h, x+1, SEA_Y-h+3, SKY3);
        if (sin(q*.031+.9)*cos(q*.12) > .1) box(x, SEA_Y-h+3, x+1, SEA_Y-h/2, STONE);
    }
}
static void put_lighthouse(int x, double t) {
    if (x < -160 || x > RW+160) return;
    // Two beams sweep around.
    double a = cos(t*.9);
    for (int k = -1; k <= 1; k += 2) for (int d = 9; d < 125; d++) {
        double w = 1+d*.13*fabs(a);
        int u = x+36+(int)lround(k*d*a);
        for (int v = (int)-w; v <= (int)w; v++) if ((u+v+d*2)%3 == 0) rdot(u, SEA_Y-104+v, CREAM);
    }
    for (int v = 0; v < 27; v++) { int half = 62-abs(13-v)/3-(26-v)/2; box(x-half, SEA_Y-26+v, x+half, SEA_Y-25+v, v < 3 ? WHITE : (v*7+half)%11 < 2 ? GREY : DARK); }
    for (int v = 0; v < 70; v++) { int half = 7+v/14; box(x+36-half, SEA_Y-96+v, x+36+half, SEA_Y-95+v, v/14%2 ? WHITE : RED); box(x+36+half-3, SEA_Y-96+v, x+36+half, SEA_Y-95+v, v/14%2 ? STONE : SHADE); }
    box(x+27, SEA_Y-98, x+45, SEA_Y-96, BLACK); box(x+30, SEA_Y-109, x+42, SEA_Y-98, YELLOW); box(x+33, SEA_Y-108, x+39, SEA_Y-99, WHITE);
    for (int v = 0; v < 6; v++) box(x+31+v, SEA_Y-110-v, x+41-v, SEA_Y-109-v, RED);
    // A cabin with a light in the window, and a mark to aim at.
    box(x-55, SEA_Y-42, x-31, SEA_Y-26, BROWN); box(x-48, SEA_Y-37, x-40, SEA_Y-30, YELLOW);
    for (int v = 0; v < 8; v++) box(x-59+v, SEA_Y-42-v, x-27-v, SEA_Y-41-v, v > 4 ? WHITE : ROOF);
    box(x-15, SEA_Y-27, x+16, SEA_Y-25, YELLOW);
}
static void paint_floe(void) {
    char s[40];
    bool title = floe.state == ATTRACT;
    double t = floe.clock+(title ? floe.time : 0);
    int cam = title ? HOME_X-RW/2 : (int)lround(floe.cam);
    clip0 = SKY_TOP; clip1 = MAP_Y;
    put_aurora(t, cam);
    if (!title) for (int i = 0; i < SPOUTS; i++) if (floe.spout[i].on) {
        for (int v = 0; v < 116; v++) { double w = 3+v*.12+2*sin(v*.3+t*9); int x = (int)lround(floe.spout[i].x-cam+5*sin(v*.06+t*3)); for (int u = (int)-w; u <= w; u++) if ((u*3+v+(int)(t*50))%5 < 3) rdot(x+u, SEA_Y-v, (u+v)%4 ? SKY2 : WHITE); }
    }
    put_lighthouse(HOME_X-cam, t);
    for (int y = SEA_Y; y < MAP_Y; y++) for (int x = 0; x < RW; x++) {
        double w = sin((x+cam)*.11+t*1.4+y*2.6)+sin((x+cam)*.043-t*.8+y*1.7);
        rb[y][x] = (uint8_t)(y == SEA_Y ? SKY3 : w > 1.8 ? SKY1 : w > 1.1 ? BLUE : NAVY);
    }
    if (!title) for (int i = 0; i < FLOES; i++) if (floe.ice[i].life > 0) {
        int x = (int)lround(floe.ice[i].x)-cam, half = (int)ice_half(i);
        bool low = floe.ice[i].life < 15 && (int)(t*6)%2;
        for (int v = 0; v < 9; v++) { int h = half-v*v/6; box(x-h, SEA_Y-4+v, x+h, SEA_Y-3+v, v < 3 ? low ? SALMON : WHITE : v < 6 ? SKY3 : SKY2); }
    }
    double hx = 0, hh = 0;
    hook_at(&hx, &hh);
    for (int i = 0; !title && i < ANIMALS; i++) {
        const Animal *a = &floe.who[i];
        int x = (int)lround(a->x)-cam, bob = (int)lround(1.5*sin(t*4+i*2));
        if (x < -20 || x > RW+20) continue;
        if (a->state == ON_ICE) put_animal(x, SEA_Y-3-(fabs(hx-a->x) < 60 && (int)(t*7+i)%2), a->kind, hx < a->x);
        if (a->state == SWIMMING && (a->t > 5 || (int)(t*8)%3)) { put_animal(x, SEA_Y+4+bob, a->kind, hx < a->x); box(x-7, SEA_Y+bob, x+8, SEA_Y+4+bob, ORANGE); box(x-3, SEA_Y+bob, x+4, SEA_Y+4+bob, WHITE); }
    }
    for (int i = 0, k = 0; !title && i < ANIMALS; i++) if (floe.who[i].state == SAFE_HOME) { put_animal(HOME_X-cam-26+k%8*11-(k/8)*5, SEA_Y-26+k/8*6, floe.who[i].kind, k%2); k++; }
    if (title) put_airship(RW/2-30+(int)(16*sin(floe.time*.5)), 262+(int)(6*sin(floe.time*1.3)), 1, 0, false, t);
    else if (!(floe.safe > 0 && floe.gone <= 0 && (int)(t*10)%2)) {
        int x = (int)lround(floe.x)-cam, y = SEA_Y-(int)lround(floe.y);
        if (floe.gone <= 0) {
            rline(x, y, hx-cam, SEA_Y-hh, 1, SAND);
            int u = (int)lround(hx)-cam, v = SEA_Y-(int)lround(hh);
            box(u-4, v-2, u+5, v+2, BLACK); box(u-3, v-1, u+4, v+1, YELLOW);
            for (int i = 0, k = 0; i < ANIMALS; i++) if (floe.who[i].state == IN_BASKET) { put_animal(x-8+k%3*8, y-5-k/3*4, floe.who[i].kind, floe.face < 0); k++; }
        }
        if (floe.y > -10) put_airship(x, y, floe.turn, floe.vx*.0012, floe.gone > 0, t);
    }
    for (int i = 0; !title && i < GULLS; i++) if (floe.gull[i].on) {
        int x = (int)lround(floe.gull[i].x)-cam, y = SEA_Y-(int)lround(floe.gull[i].h+14*sin(floe.gull[i].t*2.4)), up = (int)lround(5*sin(t*11+i));
        rline(x, y, x-10, y-up, 2, WHITE); rline(x, y, x+10, y-up, 2, WHITE); box(x-4, y-1, x+5, y+3, WHITE); box(x-3, y+2, x+4, y+3, STONE);
        box(x+(floe.gull[i].dir > 0 ? 5 : -7), y, x+(floe.gull[i].dir > 0 ? 8 : -4), y+2, ORANGE);
    }
    for (int i = 0; !title && i < SDL_min(CLOUDS, 1+floe.night); i++) {
        int x = (int)lround(floe.cloud[i].x)-cam, y = SEA_Y-CLOUD_H;
        bool warn = floe.cloud[i].charge > 0 && (int)(t*12)%2;
        if (floe.cloud[i].bolt > 0) {
            double u = x;
            for (int v = y+12; v < SEA_Y; v += 12) { double w = x+(floe_art[0][v/12%8][0] == 'O' ? 6 : -6)*(v+12 < SEA_Y); rline(u, v, w, v+12, 5, YELLOW); rline(u, v, w, v+12, 2, WHITE); u = w; }
        }
        // While it gathers strength a dotted line shows where it will strike.
        if (floe.cloud[i].charge > 0) for (int v = y+14; v < SEA_Y; v += 9) box(x, v+(int)(t*30)%9, x+2, v+4+(int)(t*30)%9, YELLOW);
        for (int k = 0; k < 6; k++) { int r = 11+(int)(noise((unsigned)(k+i*9))%7), u = x-32+k*13; for (int v = -r; v <= SDL_min(r, 10); v++) for (int w = -r; w <= r; w++) if (v*v+w*w <= r*r) rdot(u+w, y+v, warn ? CREAM : v < -r/2 ? STONE : v < 4 ? GREY : DARK); }
    }
    clip0 = 0; clip1 = RH;
    box(0, 0, RW, SKY_TOP-1, BLACK); box(0, SKY_TOP-1, RW, SKY_TOP, CYAN);
    if (title) {
        box(0, 90, RW, 168, BLACK); box(0, 90, RW, 92, CYAN); box(0, 166, RW, 168, CYAN);
        rtext_c("FLOE", RW/2+3, 111, 6, BLUE); rtext_c("FLOE", RW/2, 108, 6, WHITE);
        box(0, MAP_Y, RW, RH, BLACK);
        box(18, 300, 222, 424, BLACK);
        snprintf(s, sizeof s, "BEST %d", floe.hi);
        rtext_c(s, RW/2, 308, 1, YELLOW);
        if (fmod(floe.time, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 325, 2, WHITE);
        rtext_c("SAVE THEM FROM THE ICE", RW/2, 354, 1, CYAN);
        rtext_c("FLIPPERS FLY", RW/2, 372, 1, STONE);
        rtext_c("HOLD START TO RISE", RW/2, 388, 1, STONE);
        rtext_c("HOLD RED FOR THE ROPE", RW/2, 404, 1, STONE);
        return;
    }
    rtext("SCORE", 6, 4, 1, CYAN);
    snprintf(s, sizeof s, "%d", floe.score);
    rtext(s, 6, 17, 2, WHITE);
    rtext("NIGHT", 100, 4, 1, CYAN);
    snprintf(s, sizeof s, "%d", floe.night);
    rtext(s, 100, 17, 2, WHITE);
    rtext("SHIPS", 150, 4, 1, CYAN);
    for (int i = 0; i < floe.ships; i++) { int x = 150+i*18; for (int v = -4; v <= 4; v++) { int h = (int)(7*sqrt(1-v*v/20.0)); box(x+7-h, 20+v, x+8+h, 21+v, abs(v) < 2 ? CREAM : RED); } box(x+5, 26, x+10, 29, SAND); }
    // The whole sea in small: floes turn yellow and red before they melt.
    box(0, MAP_Y, RW, RH, BLACK); box(0, MAP_Y, RW, MAP_Y+1, CYAN);
    #define ON_MAP(x) (8+(int)((x)*224/SEA_W))
    box(8, MAP_Y+16, 232, MAP_Y+17, BLUE);
    box(ON_MAP(floe.cam), MAP_Y+5, ON_MAP(floe.cam+RW), MAP_Y+6, GREY); box(ON_MAP(floe.cam), MAP_Y+20, ON_MAP(floe.cam+RW), MAP_Y+21, GREY);
    for (int i = 0; i < FLOES; i++) {
        int n = 0;
        for (int k = 0; k < 2; k++) n += floe.who[i*2+k].state == ON_ICE;
        double left = floe.ice[i].life;
        if (left > 0) box(ON_MAP(floe.ice[i].x)-3, MAP_Y+14, ON_MAP(floe.ice[i].x)+4, MAP_Y+17, !n ? GREY : left > 45 ? WHITE : left > 20 ? YELLOW : RED);
    }
    for (int i = 0; i < ANIMALS; i++) if (floe.who[i].state == SWIMMING && (int)(t*6)%2) box(ON_MAP(floe.who[i].x)-1, MAP_Y+17, ON_MAP(floe.who[i].x)+2, MAP_Y+20, ORANGE);
    box(ON_MAP(HOME_X)-1, MAP_Y+8, ON_MAP(HOME_X)+2, MAP_Y+16, YELLOW);
    for (int i = 0; i < SPOUTS; i++) if (floe.spout[i].on) box(ON_MAP(floe.spout[i].x), MAP_Y+9, ON_MAP(floe.spout[i].x)+1, MAP_Y+16, SKY2);
    if (floe.gone <= 0) { int x = ON_MAP(floe.x), y = MAP_Y+13-(int)(floe.y*.03); box(x-3, y-2, x+4, y+1, RED); }
    #undef ON_MAP
    static const char *const names[4] = { "ON ICE", "BASKET", "SAFE", "GONE" };
    const int count[4] = { animals(ON_ICE)+animals(SWIMMING), animals(IN_BASKET), animals(SAFE_HOME), animals(SWAM_OFF) };
    static const uint8_t tint[4] = { WHITE, YELLOW, LIME, STONE };
    for (int i = 0; i < 4; i++) { rtext(names[i], 8+i*60, MAP_Y+28, 1, CYAN); snprintf(s, sizeof s, i == 1 ? "%d/6" : "%d", count[i]); rtext(s, 8+i*60, MAP_Y+40, 2, tint[i]); }
    if (floe.state == PLAYING && floe.msg_t > 0) { int size = strlen(floe.msg) > 17 ? 1 : 2, w = rtext_w(floe.msg, size); box(RW/2-w/2-6, 48, RW/2+w/2+6, 70, BLACK); rtext_c(floe.msg, RW/2, size == 1 ? 55 : 52, size, YELLOW); }
    if (floe.state == OVER && floe.time > .4) {
        box(40, 180, 200, 300, CYAN); box(42, 182, 198, 298, BLACK);
        rtext_c("GAME OVER", RW/2, 194, 2, SALMON);
        snprintf(s, sizeof s, "%d", floe.score);
        rtext_c(s, RW/2, 220, 3, WHITE);
        if (floe.record) rtext_c("NEW BEST", RW/2, 254, 1, LIME);
        if (floe.time > 1 && fmod(floe.time, 1.2) < .9) rtext_c("PRESS START", RW/2, 274, 2, YELLOW);
    }
}
