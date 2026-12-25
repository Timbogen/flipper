// GLIM, the sixth game: a firefly on its way through the forest at night, between thorny
// vines from above and giant mushrooms from below. Drawn with the fat pixels and the
// palette of racer.h.
//   any button    one beat of the wings        both flippers for a second: settings menu
// Five drops of dew make a light that saves it from one bump. Lengths are fat pixels,
// y grows downwards, times are seconds.
enum { GATES = 4, GLIM_X = 72, GLIM_TOP = 40, MOSS_Y = 484, GATE_STEP = 134, GATE_HALF = 11, DEW = 5 };
#define GLIM_FALL 560.0
#define GLIM_BEAT 196.0        // speed upwards after a beat
#define GLIM_SIZE 5.0          // smaller than it looks
typedef struct { double x, y, gap, swing, phase; bool passed, dew; } Gate;
static struct {
    int state, score, hi, drops;
    double time, clock, y, vy, way, beat, safe, pop, msg_t;
    Gate gate[GATES];
    bool was[PAD_COUNT], ready, light, record;
    unsigned seed;
    char msg[24];
} glim;

static double glim_chance(void) { return noise(++glim.seed)%1000/1000.0; }
static void glim_say(const char *s) { snprintf(glim.msg, sizeof glim.msg, "%s", s); glim.msg_t = 1.4; }
static void save_glim(void) {
    FILE *f = persist_hi ? data_file("glim", "w") : NULL;
    if (f) { fprintf(f, "%d\n", glim.hi); fclose(f); }
}
static void load_glim(void) {
    FILE *f = data_file("glim", "r");
    if (f) { if (fscanf(f, "%d", &glim.hi) != 1 || glim.hi < 0) glim.hi = 0; fclose(f); }
}
static double glim_speed(void) { return 74+fmin(34, glim.score*.7); }
static double gate_y(const Gate *g) { return g->y+g->swing*sin(glim.clock*1.3+g->phase); }
// Wide and quiet at first; narrower with every gate, and later they sway.
static void set_gate(Gate *g, double x, double before) {
    g->x = x;
    g->gap = fmax(98, 142-glim.score*1.1);
    g->swing = glim.score < 15 ? 0 : fmin(24, (glim.score-12)*1.2);
    g->phase = glim_chance()*6;
    double room = g->gap/2+g->swing+34, far = 110+fmin(40, glim.score);
    g->y = clampd(before+(glim_chance()*2-1)*far, GLIM_TOP+room, MOSS_Y-room);
    g->passed = false;
    g->dew = glim_chance() < .75;
}
static void start_glim(void) {
    int hi = glim.hi;
    unsigned seed = glim.seed+(unsigned)SDL_GetPerformanceCounter();
    bool was[PAD_COUNT];
    memcpy(was, glim.was, sizeof was);
    memset(&glim, 0, sizeof glim);
    memcpy(glim.was, was, sizeof was);
    glim.hi = hi; glim.seed = seed;
    glim.state = PLAYING; glim.ready = true;
    glim.y = 240;
    for (int i = 0; i < GATES; i++) set_gate(&glim.gate[i], RW+90+i*GATE_STEP, i ? glim.gate[i-1].y : 250);
}
static void glim_title(void) { glim.state = ATTRACT; glim.time = 0; }

static void glim_bump(bool floor) {
    if (glim.safe > 0 && !floor) return;
    if (glim.light || glim.safe > 0) {
        if (glim.light) { glim_say("SAVED BY THE LIGHT"); glim.safe = 1.6; sfx_sling(); }
        glim.light = false;
        glim.vy = floor ? -GLIM_BEAT*1.2 : 0;
        return;
    }
    glim.state = OVER; glim.time = 0; glim.pop = .001;
    glim.record = glim.score > glim.hi;
    if (glim.record) { glim.hi = glim.score; save_glim(); }
    glim.vy = -120;
    sfx_drain();
}
static void glim_step(bool beat, double dt) {
    glim.time += dt; glim.clock += dt;
    glim.msg_t = fmax(0, glim.msg_t-dt);
    glim.beat = fmax(0, glim.beat-dt);
    if (glim.pop > 0) glim.pop += dt;
    if (glim.state == OVER) {                           // it drops into the moss
        glim.vy += GLIM_FALL*dt;
        glim.y = fmin(MOSS_Y-3, glim.y+glim.vy*dt);
        return;
    }
    if (glim.state != PLAYING) return;
    if (beat) { glim.ready = false; glim.vy = -GLIM_BEAT; glim.beat = .22; sfx_flip(); }
    if (glim.ready) { glim.y = 240+6*sin(glim.clock*3); return; }   // waits for the first beat
    glim.safe = fmax(0, glim.safe-dt);
    glim.vy = fmin(260, glim.vy+GLIM_FALL*dt);
    glim.y += glim.vy*dt;
    if (glim.y < GLIM_TOP+8) { glim.y = GLIM_TOP+8; glim.vy = fmax(0, glim.vy); }
    double v = glim_speed()*dt, last = 0;
    glim.way += v;
    int far = 0;
    for (int i = 0; i < GATES; i++) { glim.gate[i].x -= v; if (glim.gate[i].x > last) { last = glim.gate[i].x; far = i; } }
    for (int i = 0; i < GATES; i++) {
        Gate *g = &glim.gate[i];
        if (g->x < -30) { set_gate(g, last+GATE_STEP, glim.gate[far].y); continue; }
        double y = gate_y(g);
        if (g->dew && fabs(g->x-GLIM_X) < 11 && fabs(y-glim.y) < 24) {
            g->dew = false;
            if (!glim.light && ++glim.drops == DEW) { glim.drops = 0; glim.light = true; glim_say("YOU GLOW!"); sfx_bank(); }
            else sfx_tick();
        }
        if (!g->passed && g->x < GLIM_X-GATE_HALF) { g->passed = true; glim.score++; sfx_target(); }
        if (fabs(g->x-GLIM_X) < GATE_HALF+GLIM_SIZE && fabs(glim.y-y) > g->gap/2-GLIM_SIZE) glim_bump(false);
        if (glim.state != PLAYING) return;
    }
    if (glim.y > MOSS_Y-GLIM_SIZE) { glim.y = MOSS_Y-GLIM_SIZE; glim_bump(true); }
}
// Buttons as held right now; paused while the menu is open or counting down.
static void glim_input(const bool *b, bool paused, double dt) {
    bool hit = false, start = b[PAD_START] && !glim.was[PAD_START];
    for (int i = 0; i < PAD_COUNT; i++) hit |= b[i] && !glim.was[i];
    memcpy(glim.was, b, sizeof glim.was);
    if (paused) return;
    if (glim.state != PLAYING) {
        // After a crash the other buttons work too, for a quick next try.
        if (glim.state == ATTRACT ? start : hit && glim.time > .8) { start_glim(); sfx_start(); hit = false; }
    }
    for (double rest = fmin(dt, .25); rest > 1e-9; rest -= 1/120.) { glim_step(hit, fmin(rest, 1/120.)); hit = false; }
}
// Whether to beat now. For the self test and the picture in the menu.
static bool glim_robot(void) {
    if (glim.state != PLAYING) return false;
    if (glim.ready) return true;
    const Gate *next = NULL;
    for (int i = 0; i < GATES; i++) if (glim.gate[i].x > GLIM_X-GATE_HALF-8 && (!next || glim.gate[i].x < next->x)) next = &glim.gate[i];
    return glim.vy > -40 && glim.y+glim.vy*.05 > gate_y(next)+16;
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static const char *const glim_art[] = {
    "..........S..S...",
    "...........SS....",
    ".YYYY.....BBBB...",
    "YYYYYYTTTTBBWWB..",
    "YWYYYYTTTTBBWRB..",
    "YYYYYYTTTTBBBBB..",
    ".YYYY..TT..BBB...",
    "......S..S.......",
};
// A round shine that thins out towards its edge.
static void glow(double x, double y, double r, int c) {
    static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    for (int v = (int)-r; v <= r; v++) for (int u = (int)-r; u <= r; u++) {
        int px = (int)x+u, py = (int)y+v;
        if (hypot(u, v) < r && bayer[py&3][px&3] < 7*(1-hypot(u, v)/r)) rdot(px, py, c);
    }
}
static void put_glim(double x, double y, double tilt, bool dead) {
    if (!dead) glow(x-8*cos(tilt), y-8*sin(tilt), glim.light ? 30 : 19+2*sin(glim.clock*6), glim.light ? CREAM : YELLOW);
    int cols = (int)strlen(glim_art[0]), rows = SDL_arraysize(glim_art), cx = (int)lround(x), cy = (int)lround(y);
    double c = cos(tilt), s = sin(tilt);
    // First a dark rim, then the body, half as large again as it is drawn above.
    for (int pass = 0; pass < 2; pass++) for (int v = -17; v <= 17; v++) for (int u = -17; u <= 17; u++) {
        int i = (int)floor((u*c+v*s)/1.5+cols/2.0), k = (int)floor((-u*s+v*c)/1.5+rows/2.0);
        if (i < 0 || i >= cols || k < 0 || k >= rows || glim_art[k][i] == '.') continue;
        if (!pass) { box(cx+u-1, cy+v, cx+u+2, cy+v+1, BLACK); box(cx+u, cy+v-1, cx+u+1, cy+v+2, BLACK); continue; }
        char ch = glim_art[k][i];
        rdot(cx+u, cy+v, ch == 'Y' ? dead ? GREY : YELLOW : ch == 'T' ? ORANGE : ch == 'B' ? SALMON : ch == 'W' ? WHITE : ch == 'R' ? BLACK : CREAM);
    }
    // Two wings, swept down by a beat.
    double a = dead ? .2 : glim.beat > 0 ? -.5+glim.beat*5 : .95+.2*sin(glim.clock*24);
    for (int k = 1; k >= 0; k--) {
        double w = tilt-M_PI+a+k*.5, wx = cos(w), wy = sin(w);
        for (int v = -17; v <= 17; v++) for (int u = -17; u <= 17; u++) {
            double along = (u*wx+v*wy-8)/8, across = (-u*wy+v*wx)/3.6, d = along*along+across*across;
            if (d < 1) rdot(cx+2+u, cy-4+v, d > .55 ? WHITE : k ? SKY2 : SKY3);
        }
    }
    if (glim.light && !dead) for (int k = 0; k < 40; k++) {
        double b = k*2*M_PI/40+glim.clock;
        if (k%4 < 2) rdot((int)lround(x+cos(b)*21), (int)lround(y+sin(b)*21), YELLOW);
    }
}
// The wood in three depths. The time of night moves on every twelve gates.
static void put_wood(double way, int mood) {
    static uint8_t art[3][RH][RW];
    if (!art[0][RH-1][0]) {
        static const uint8_t tones[3][5] = { { BLACK, NAVY, NAVY, HILL, HILL }, { NAVY, SHADE, MAUVE, MAUVE, SALMON }, { NAVY, PURPLE, MAUVE, SKY1, SKY2 } };
        static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
        for (int m = 0; m < 3; m++) for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) {
            double u = fmin(3.99, y*4.0/RH);
            art[m][y][x] = y == RH-1 ? TAR : tones[m][(int)u+((u-(int)u)*16 > bayer[y&3][x&3])];
        }
        for (int m = 0; m < 3; m++) for (unsigned i = 0; i < 60; i++) art[m][44+noise(i*3+7)%190][noise(i*3+8)%RW] = i%4 ? STONE : WHITE;
        // A full moon behind the trees, with a few spots.
        for (int m = 0; m < 3; m++) for (int y = -24; y <= 24; y++) for (int x = -24; x <= 24; x++) if (x*x+y*y < 570)
            art[m][118+y][172+x] = hypot(x+8, y+6) < 5 || hypot(x-9, y-7) < 7 || hypot(x-6, y+12) < 3 ? SAND : CREAM;
    }
    memcpy(rb, art[mood], sizeof rb);
    static const uint8_t bark[3][2] = { { DARK, TAR }, { SHADE, TAR }, { NAVY, TAR } };
    for (int depth = 0; depth < 2; depth++) {
        double shift = way*(depth ? .45 : .2);
        int step = depth ? 74 : 47, c = bark[mood][depth];
        for (int k = (int)floor(shift/step)-1; k*step-shift < RW+60; k++) {
            unsigned n = noise((unsigned)(k+500)*7+(unsigned)depth);
            int x = (int)(k*step-shift)+(int)(n%23), w = (depth ? 7 : 4)+(int)(n/64%4), top = GLIM_TOP+(depth ? 0 : 90)+(int)(n/8%60);
            for (int y = top; y < MOSS_Y; y++) { int f = y > MOSS_Y-22 ? (y-MOSS_Y+22)/4 : 0; box(x-w/2-f, y, x+w-w/2+f, y+1, c); }
            for (int q = 0; q < 4; q++) {
                int cy = top-6+q*17, r = (depth ? 30 : 21)-abs(q-1)*4;
                for (int y = -r/2; y <= r/2; y++) { int half = (int)(r*sqrt(1-4.0*y*y/(r*r+1))*(.8+noise(n+(unsigned)(y+60))%30/100.0)); box(x-half, cy+y, x+half, cy+y+1, c); }
            }
        }
    }
}
static void put_gate(const Gate *g) {
    int x = (int)lround(g->x), y0 = (int)lround(gate_y(g)-g->gap/2), y1 = (int)lround(gate_y(g)+g->gap/2);
    if (x < -40 || x > RW+40) return;
    // Two vines twined around each other, thorns, and a flower that hangs its head.
    for (int y = GLIM_TOP; y < y0-9; y++) {
        int a = (int)lround(5*sin((y-y0)*.13)), n = (y0-y)%16;
        box(x-a-3, y, x-a+2, y+1, PINEGREEN); box(x+a-2, y, x+a+3, y+1, GREEN); rdot(x+a-1, y, GRASS1);
        if (n == 3) { box(x-10, y, x-5, y+1, CREAM); box(x-8, y+1, x-5, y+2, CREAM); }
        if (n == 11) { box(x+6, y, x+11, y+1, CREAM); box(x+6, y+1, x+9, y+2, CREAM); }
    }
    for (int k = 0; k < 14; k++) {
        int half = k < 4 ? 4+k*2 : 11, y = y0-14+k;
        box(x-half, y, x+half+1, y+1, k < 3 ? GREEN : k%5 == 4 ? PURPLE : PINK);
    }
    for (int k = -2; k <= 2; k++) box(x+k*5-1, y0-2, x+k*5+2, y0, PURPLE);
    // A mushroom with a spotted cap.
    for (int y = y1+13; y < MOSS_Y; y++) { int w = 5+(y > MOSS_Y-10 ? (y-MOSS_Y+10)/3 : 0); box(x-w, y, x+w, y+1, CREAM); box(x+w-3, y, x+w, y+1, SAND); if (y%9 == 0) box(x-w+1, y, x-1, y+1, SAND); }
    for (int k = 0; k < 14; k++) { int half = k < 9 ? (int)(14*sqrt(1-(8.0-k)*(8-k)/81)) : 14-(k-9)*2; box(x-half, y1+k, x+half+1, y1+k+1, k < 9 ? ORANGE : ROOF); }
    box(x-8, y1+4, x-4, y1+7, CREAM); box(x+2, y1+2, x+5, y1+4, CREAM); box(x+7, y1+6, x+10, y1+8, CREAM); box(x-1, y1+6, x+1, y1+8, CREAM);
    if (g->dew) {
        int y = (y0+y1)/2+(int)lround(2*sin(glim.clock*4));
        rdot(x, y-5, SKY3); box(x-1, y-4, x+2, y-2, CYAN); box(x-2, y-2, x+3, y+2, CYAN); box(x-1, y+2, x+2, y+3, SKY1); rdot(x-1, y-1, WHITE);
    }
}
static void paint_glim(void) {
    char s[40];
    bool title = glim.state == ATTRACT;
    double way = title ? glim.time*30 : glim.way;
    clip0 = 0; clip1 = RH;
    put_wood(way, title ? 0 : glim.score/12%3);
    clip0 = GLIM_TOP;
    for (int i = 0; !title && i < GATES; i++) put_gate(&glim.gate[i]);
    // Moss, with blades that pass faster than the trees.
    box(0, MOSS_Y, RW, RH, PINEGREEN); box(0, MOSS_Y, RW, MOSS_Y+3, GREEN);
    for (int k = (int)floor(way/6); k*6-way < RW+4; k++) {
        int x = (int)lround(k*6-way), h = 2+(int)(noise((unsigned)k+70)%6);
        box(x, MOSS_Y-h, x+1, MOSS_Y, GRASS1); if (k%7 == 0) box(x+2, MOSS_Y+8, x+5, MOSS_Y+10, GRASS2); if (k%11 == 0) { box(x-1, MOSS_Y-h-2, x+2, MOSS_Y-h, YELLOW); }
    }
    clip0 = 0;
    if (title) {
        put_glim(RW/2+50*sin(glim.time*.8), 262+12*sin(glim.time*2.1), .2*cos(glim.time*.8), false);
        box(0, 60, RW, 136, BLACK); box(0, 60, RW, 62, LIME); box(0, 134, RW, 136, LIME);
        rtext_c("GLIM", RW/2+3, 77, 6, PINEGREEN); rtext_c("GLIM", RW/2, 74, 6, YELLOW);
        box(30, 318, 210, 432, BLACK);
        snprintf(s, sizeof s, "BEST %d", glim.hi);
        rtext_c(s, RW/2, 328, 1, YELLOW);
        if (fmod(glim.time, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 346, 2, WHITE);
        rtext_c("ANY BUTTON BEATS", RW/2, 376, 1, STONE); rtext_c("THE WINGS", RW/2, 388, 1, STONE);
        rtext_c("5 DROPS OF DEW", RW/2, 406, 1, CYAN); rtext_c("SAVE YOU ONCE", RW/2, 418, 1, CYAN);
        return;
    }
    if (!(glim.safe > 0 && (int)(glim.clock*10)%2)) put_glim(GLIM_X, glim.y, glim.state == OVER ? 2.6 : clampd(glim.vy*.0032, -.5, .9), glim.state == OVER);
    if (glim.pop > 0 && glim.pop < .7) for (int k = 0; k < 16; k++) {
        double a = k*M_PI/8, r = 6+46*sqrt(glim.pop);
        box((int)(GLIM_X+cos(a)*r), (int)(glim.y+sin(a)*r), (int)(GLIM_X+cos(a)*r)+2, (int)(glim.y+sin(a)*r)+2, k%2 ? YELLOW : CREAM);
    }
    box(0, 0, RW, GLIM_TOP-1, BLACK); box(0, GLIM_TOP-1, RW, GLIM_TOP, GREEN);
    rtext("GATES", 6, 3, 1, LIME);
    snprintf(s, sizeof s, "%d", glim.score);
    rtext(s, 6, 14, 3, WHITE);
    rtext("BEST", 78, 3, 1, LIME);
    snprintf(s, sizeof s, "%d", SDL_max(glim.hi, glim.score));
    rtext(s, 78, 15, 2, WHITE);
    rtext(glim.light ? "GLOWING" : "DEW", 144, 3, 1, LIME);
    for (int i = 0; i < DEW; i++) {
        bool full = glim.light || i < glim.drops;
        box(144+i*13, 18, 153+i*13, 27, full ? glim.light ? YELLOW : CYAN : DARK);
        if (!full) box(145+i*13, 19, 152+i*13, 26, BLACK);
    }
    const char *say = glim.state == PLAYING && glim.ready ? "BEAT YOUR WINGS" : glim.state == PLAYING && glim.msg_t > 0 ? glim.msg : NULL;
    // In flight it stands in the moss, where it hides nothing.
    if (say) { int w = rtext_w(say, 2), y = glim.ready ? 150 : MOSS_Y+4; box(RW/2-w/2-6, y, RW/2+w/2+6, y+22, BLACK); rtext_c(say, RW/2, y+3, 2, YELLOW); }
    if (glim.state == OVER && glim.time > .4) {
        box(40, 180, 200, 300, LIME); box(42, 182, 198, 298, BLACK);
        rtext_c("GAME OVER", RW/2, 194, 2, SALMON);
        snprintf(s, sizeof s, "%d", glim.score);
        rtext_c(s, RW/2, 218, 4, WHITE);
        if (glim.record) rtext_c("NEW BEST", RW/2, 256, 1, LIME);
        if (glim.time > .8 && fmod(glim.time, 1.2) < .9) rtext_c("PRESS START", RW/2, 274, 2, YELLOW);
    }
}
