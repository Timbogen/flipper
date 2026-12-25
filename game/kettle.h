// KETTLE, the seventh game: a copper kettle flies through a clockwork factory on its own
// steam. Drawn with the fat pixels and the palette of racer.h.
//   START, left or right   steam while held: it rises     both flippers for a second: menu
//   LAUNCH                 whistle, once enough sugar is collected: blows everything away
// The first bump costs the lid, the second one ends the trip; a new lid comes 300 m later.
// Lengths are fat pixels, y grows downwards, ten of them are a metre.
enum { THINGS = 10, CUBES = 48, PUFFS = 26, KET_X = 62, KET_TOP = 40, KET_FLOOR = 476, SUGAR = 20, LID_EVERY = 300 };
enum { NO_THING, COG, PISTON, SPOON };
#define KET_RISE 520.0
#define KET_FALL 470.0
#define KET_SIZE 9.0
typedef struct { int kind, dir; double x, y, r, swing, phase, warn, drop; } Thing;
static struct {
    int state, score, hi, sugar, whistles, next_puff, zone;
    double time, clock, y, vy, way, next, spoon, safe, blow, puff_t, lid_way, msg_t;
    Thing thing[THINGS];
    struct { double x, y; bool on; } cube[CUBES];
    struct { double x, y, t; } puff[PUFFS];
    bool was[PAD_COUNT], lid, steam, record;
    unsigned seed;
    char msg[24];
} ket;

static double ket_chance(void) { return noise(++ket.seed)%1000/1000.0; }
static void ket_say(const char *s) { snprintf(ket.msg, sizeof ket.msg, "%s", s); ket.msg_t = 1.6; }
static void save_ket(void) {
    FILE *f = persist_hi ? data_file("kettle", "w") : NULL;
    if (f) { fprintf(f, "%d\n", ket.hi); fclose(f); }
}
static void load_ket(void) {
    FILE *f = data_file("kettle", "r");
    if (f) { if (fscanf(f, "%d", &ket.hi) != 1 || ket.hi < 0) ket.hi = 0; fclose(f); }
}
static double ket_speed(void) { return 88+fmin(70, ket.way/10*.045); }
static void start_ket(void) {
    int hi = ket.hi;
    unsigned seed = ket.seed+(unsigned)SDL_GetPerformanceCounter();
    bool was[PAD_COUNT];
    memcpy(was, ket.was, sizeof was);
    memset(&ket, 0, sizeof ket);
    memcpy(ket.was, was, sizeof was);
    ket.hi = hi; ket.seed = seed;
    ket.state = PLAYING; ket.lid = true;
    ket.y = KET_FLOOR-KET_SIZE; ket.next = 170; ket.spoon = 14; ket.lid_way = LID_EVERY;
    ket_say("HOLD START FOR STEAM");
}
static void ket_title(void) { ket.state = ATTRACT; ket.time = 0; }

// Where things are at some time; everything but a spoon stands still in the factory.
static double cog_y(const Thing *t, double clock) { return t->y+t->swing*sin(clock*1.4+t->phase); }
static double piston_length(const Thing *t, double clock) { return t->r*(.58+.42*sin(clock*1.7+t->phase)); }
static double thing_speed(const Thing *t) { return ket_speed()+(t->kind == SPOON ? 105 : 0); }
static bool thing_hits(const Thing *t, double x, double y, double clock) {
    double dx = fabs(x-KET_X);
    if (t->drop > 0) return false;
    switch (t->kind) {
    case COG: return hypot(dx, y-cog_y(t, clock)) < t->r+KET_SIZE-3;
    case PISTON: {
        double tip = t->dir > 0 ? KET_TOP+piston_length(t, clock) : KET_FLOOR-piston_length(t, clock);
        return dx < 14+KET_SIZE-3 && (t->dir > 0 ? y-KET_SIZE+2 < tip : y+KET_SIZE-2 > tip);
    }
    case SPOON: return t->warn <= 0 && dx < 15+KET_SIZE-4 && fabs(y-t->y) < 4+KET_SIZE-2;
    }
    return false;
}
static Thing *new_thing(int kind) {
    for (int i = 0; i < THINGS; i++) if (!ket.thing[i].kind) {
        ket.thing[i] = (Thing){ .kind = kind, .x = RW+45, .phase = ket_chance()*6 };
        return &ket.thing[i];
    }
    return NULL;
}
static void add_cube(double x, double y) {
    for (int i = 0; i < CUBES; i++) if (!ket.cube[i].on) { ket.cube[i].x = x; ket.cube[i].y = y; ket.cube[i].on = true; return; }
}
static void ket_build(void) {
    double metres = ket.way/10, hard = clampd(metres/1500, 0, 1);
    Thing *t = new_thing(ket_chance() < .58 ? COG : PISTON);
    if (t && t->kind == COG) {
        t->r = 17+ket_chance()*(12+10*hard);
        t->swing = metres < 150 || ket_chance() < .4 ? 0 : 20+50*hard;
        double room = t->r+t->swing+4;
        t->y = KET_TOP+room+ket_chance()*(KET_FLOOR-KET_TOP-2*room);
        // Later a second one, with a good gap in between.
        if (metres > 300 && ket_chance() < .3+.4*hard) {
            double y = t->y+(t->y > 258 ? -1 : 1)*(150+t->r+t->swing);
            Thing *u = y > KET_TOP+22 && y < KET_FLOOR-22 ? new_thing(COG) : NULL;
            if (u) { u->r = 18; u->y = y; }
        }
    } else if (t) {
        t->dir = ket_chance() < .5 ? 1 : -1;
        t->r = 130+ket_chance()*(60+80*hard);
    }
    ket.next = 228-60*hard+ket_chance()*50;
    // Sugar for the way to the next one.
    double x = RW+45+ket.next/2, y = KET_TOP+70+ket_chance()*(KET_FLOOR-KET_TOP-140);
    int shape = (int)(ket_chance()*4);
    for (int i = 0; i < 9; i++) {
        double u = i-4;
        if (shape == 0) add_cube(x+(i%3-1)*13, y+(i/3-1)*13);                     // a block
        else if (shape == 1) add_cube(x+u*11, y+24*sin(i*.8));                    // a wave
        else if (shape == 2 && i < 8) add_cube(x+cos(i*M_PI/4)*20, y+sin(i*M_PI/4)*20);  // a ring
        else if (shape == 3 && i < 7) add_cube(x+(i-3)*11, y-(3-abs(i-3))*11);    // a roof
    }
}
static void ket_bump(void) {
    if (ket.safe > 0) return;
    if (ket.lid) {
        ket.lid = false; ket.safe = 2; ket.lid_way = ket.way/10+LID_EVERY;
        ket_say("LID LOST!");
        sfx_sling();
        return;
    }
    ket.state = OVER; ket.time = 0;
    ket.record = ket.score > ket.hi;
    if (ket.record) { ket.hi = ket.score; save_ket(); }
    ket.vy = -150;
    sfx_drain();
}
static void ket_whistle(void) {
    ket.whistles--;
    ket.blow = .001; ket.safe = fmax(ket.safe, 1);
    for (int i = 0; i < THINGS; i++) if (ket.thing[i].kind && ket.thing[i].drop <= 0) ket.thing[i].drop = .001;
    sfx_bank();
}
static void ket_step(bool steam, bool whistle, double dt) {
    ket.time += dt; ket.clock += dt;
    ket.msg_t = fmax(0, ket.msg_t-dt);
    for (int i = 0; i < PUFFS; i++) if (ket.puff[i].t > 0) {
        ket.puff[i].t += dt; ket.puff[i].y += 45*dt; ket.puff[i].x -= (ket.state == PLAYING ? ket_speed()*.8 : 0)*dt;
        if (ket.puff[i].t > .7) ket.puff[i].t = 0;
    }
    if (ket.blow > 0 && (ket.blow += dt) > .6) ket.blow = 0;
    if (ket.state == OVER) {
        ket.vy += 520*dt; ket.y = fmin(KET_FLOOR-7, ket.y+ket.vy*dt);
        return;
    }
    if (ket.state != PLAYING) return;
    ket.safe = fmax(0, ket.safe-dt);
    ket.steam = steam;
    ket.vy = clampd(ket.vy+(steam ? -KET_RISE : KET_FALL)*dt, -205, 235);
    ket.y += ket.vy*dt;
    if (ket.y < KET_TOP+KET_SIZE+4) { ket.y = KET_TOP+KET_SIZE+4; ket.vy = fmax(0, ket.vy); }
    if (ket.y > KET_FLOOR-KET_SIZE) { ket.y = KET_FLOOR-KET_SIZE; ket.vy = fmin(0, ket.vy); }
    if (steam && (ket.puff_t -= dt) <= 0) {
        int i = ket.next_puff++%PUFFS;
        ket.puff[i].x = KET_X-3+ket_chance()*6; ket.puff[i].y = ket.y+10; ket.puff[i].t = .001;
        ket.puff_t = .035;
    }
    if (whistle && ket.whistles > 0) ket_whistle();
    double v = ket_speed()*dt;
    ket.way += v;
    ket.score = (int)(ket.way/10);
    if (ket.score/500 != ket.zone) { ket.zone = ket.score/500; char s[24]; snprintf(s, sizeof s, "%d METRES!", ket.zone*500); ket_say(s); sfx_start(); }
    if (!ket.lid && ket.way/10 > ket.lid_way) { ket.lid = true; ket_say("A NEW LID"); sfx_start(); }
    if ((ket.next -= v) <= 0) ket_build();
    if (ket.score > 200 && (ket.spoon -= dt) <= 0) {
        Thing *t = new_thing(SPOON);
        if (t) { t->warn = 1.3; t->x = RW+20; t->y = ket.y; }
        ket.spoon = fmax(4, 11-ket.score*.004)+ket_chance()*4;
    }
    for (int i = 0; i < THINGS; i++) {
        Thing *t = &ket.thing[i];
        if (!t->kind) continue;
        if (t->warn > 0) {
            // It takes aim for a while, then comes straight on.
            if (t->warn > .55) t->y += clampd(ket.y-t->y, -90*dt, 90*dt);
            if ((t->warn -= dt) <= 0) sfx_launch(.5);
            continue;
        }
        t->x -= thing_speed(t)*dt;
        if (t->drop > 0) { t->drop += dt; t->x += 150*dt; }
        if (t->x < -45 || t->drop > 1.2) { t->kind = NO_THING; continue; }
        if (thing_hits(t, t->x, ket.y, ket.clock)) { ket_bump(); if (ket.state != PLAYING) return; }
    }
    for (int i = 0; i < CUBES; i++) if (ket.cube[i].on) {
        ket.cube[i].x -= v;
        if (ket.cube[i].x < -10) ket.cube[i].on = false;
        if (hypot(ket.cube[i].x-KET_X, ket.cube[i].y-ket.y) > 17) continue;
        ket.cube[i].on = false;
        sfx_tick();
        if (ket.whistles < 3 && ++ket.sugar >= SUGAR) { ket.sugar = 0; ket.whistles++; ket_say("RED TO WHISTLE"); sfx_target(); }
    }
}
// Buttons as held right now; paused while the menu is open or counting down.
static void ket_input(const bool *b, bool paused, double dt) {
    bool start = b[PAD_START] && !ket.was[PAD_START], whistle = b[PAD_LAUNCH] && !ket.was[PAD_LAUNCH];
    memcpy(ket.was, b, sizeof ket.was);
    if (paused) return;
    if (ket.state != PLAYING && start && (ket.state == ATTRACT || ket.time > .8)) { start_ket(); sfx_start(); }
    bool steam = b[PAD_START] || b[PAD_LEFT] || b[PAD_RIGHT];
    for (double rest = fmin(dt, .25); rest > 1e-9; rest -= 1/60.) { ket_step(steam, whistle, fmin(rest, 1/60.)); whistle = false; }
}
// Tries several heights in its mind and heads for the best. For the self test and the
// picture in the menu.
static void ket_robot(bool *b) {
    memset(b, 0, sizeof(bool)*PAD_COUNT);
    if (ket.state != PLAYING) return;
    double least = 1e18, stay = 0;
    for (int k = 0; k <= 10; k++) {
        double goal = KET_TOP+22+k*(KET_FLOOR-KET_TOP-36)/10.0, y = ket.y, vy = ket.vy, cost = fabs(goal-ket.y)*.02;
        for (int n = 1; n <= 34; n++) {
            double dt = .05, t = n*dt;
            vy = clampd(vy+(y+vy*.22 > goal ? -KET_RISE : KET_FALL)*dt, -205, 235);
            y = clampd(y+vy*dt, KET_TOP+KET_SIZE+4, KET_FLOOR-KET_SIZE);
            for (int i = 0; i < THINGS; i++) {
                const Thing *q = &ket.thing[i];
                if (!q->kind) continue;
                if (q->warn > 0) { if (fabs(y-q->y) < 26 && t > q->warn) cost += 3; continue; }
                for (int e = -7; e <= 7; e += 7) if (thing_hits(q, q->x-thing_speed(q)*t, y+e, ket.clock+t)) cost += 60/(t+.3);
            }
            for (int i = 0; i < CUBES; i++) if (ket.cube[i].on && fabs(ket.cube[i].x-ket_speed()*t-KET_X) < 9 && fabs(ket.cube[i].y-y) < 15) cost -= .8;
        }
        if (cost < least) { least = cost; stay = goal; }
    }
    b[PAD_START] = ket.y+ket.vy*.22 > stay;
    b[PAD_LAUNCH] = least > 150 && ket.whistles > 0 && ket.safe <= 0;
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static const char *const kettle_art[] = {
    "........SSSSSSS.........",
    "......SS.......SS.......",
    ".....S....RR.....S......",
    ".....S..LLLLLL...S...OO.",
    ".....SLLLLLLLLLL.S..OOO.",
    "....OOOOOOOOOOOOOO.OOO..",
    "...OYYOOOOOOOOOOOOOOOO..",
    "..OYYOOOOOOOOOOOOOOOO...",
    "..OYOOOWWOOOWWOOOOOO....",
    "..OOOOOWBOOOWBOOOOO.....",
    "..OOOOOOOOOOOOOOOOO.....",
    "..NOOOOOOBBBOOOOONN.....",
    "...NOOOOOOOOOOOONN......",
    "....NNNNNNNNNNNNN.......",
    ".....DDDD...DDDD........",
};
static void put_kettle(double x, double y, double tilt, bool lid, bool dead) {
    int rows = SDL_arraysize(kettle_art), cols = (int)strlen(kettle_art[0]), cx = (int)lround(x), cy = (int)lround(y);
    double c = cos(tilt), s = sin(tilt);
    for (int pass = 0; pass < 2; pass++) for (int v = -17; v <= 17; v++) for (int u = -17; u <= 17; u++) {
        int i = (int)floor(u*c+v*s+cols/2.0), k = (int)floor(-u*s+v*c+rows/2.0+1), col = -1;
        if (i < 0 || i >= cols || k < 0 || k >= rows) continue;
        switch (kettle_art[k][i]) {
        case 'S': col = STONE; break;   case 'O': col = ORANGE; break;  case 'Y': col = CREAM; break;
        case 'N': col = ROOF; break;    case 'D': col = GREY; break;    case 'B': col = BLACK; break;
        case 'W': col = dead ? BLACK : WHITE; break;
        case 'R': col = lid ? RED : -1; break;                         case 'L': col = lid ? SAND : -1; break;
        }
        if (col < 0) continue;
        if (pass) rdot(cx+u, cy+v, col);
        else { box(cx+u-1, cy+v, cx+u+2, cy+v+1, BLACK); box(cx+u, cy+v-1, cx+u+1, cy+v+2, BLACK); }
    }
}
// Only the ones in the way shine; those behind the wall have one plain colour.
static void put_cog(double x, double y, double r, double a, int face, int edge, int hole) {
    int n = (int)ceil(r+3), teeth = SDL_max(8, (int)(r*.5)), cx = (int)lround(x), cy = (int)lround(y);
    if (cx < -n || cx > RW+n) return;
    for (int v = -n; v <= n; v++) for (int u = -n; u <= n; u++) {
        double d = hypot(u, v), w = atan2(v, u)-a, rim = cos(w*teeth) > 0 ? r+2 : r-3;
        if (d > rim) continue;
        bool spoke = fabs(sin(w*2)) < 3.0/fmax(d, 3);
        if (d > r*.36 && d < r*.66 && !spoke) { if (hole >= 0) rdot(cx+u, cy+v, hole); continue; }
        rdot(cx+u, cy+v, d > rim-2 || d < 3 ? edge : face != edge && u+v < -d*.9 ? CREAM : face);
    }
}
// A wall of bricks with windows, and wheels turning behind it.
static void put_factory(double way, double t, int zone) {
    static const uint8_t looks[4][5] = {       // brick, joint, window, frame, wheels
        { SHADE, TAR, SAND, BROWN, DARK }, { NAVY, BLACK, SKY1, GREY, HILL }, { PINEGREEN, TAR, LIME, BROWN, HILL }, { TAR, BLACK, SALMON, SHADE, SHADE } };
    const uint8_t *k = looks[zone%4];
    double shift = way*.4;
    int s0 = (int)floor(shift);
    for (int y = KET_TOP; y < KET_FLOOR; y++) {
        int row = y/10;
        for (int x = 0; x < RW; x++) {
            int u = (x+s0+(row%2)*13)%26;
            rb[y][x] = y%10 == 9 || u == 25 ? k[1] : k[0];
        }
    }
    for (int i = (int)floor(shift/170)-1; i*170-shift < RW+80; i++) {
        int x = (int)lround(i*170-shift), y = 105+(int)(noise((unsigned)i+900)%50);
        box(x-26, y-4, x+26, y+78, k[3]);
        box(x-22, y, x+22, y+74, k[2]);
        for (int q = 0; q < 34; q++) rdot(x-22+(int)(noise((unsigned)q+(unsigned)i*50)%44), y+(int)(noise((unsigned)q*3+(unsigned)i*50)%74), CREAM);
        box(x-1, y, x+1, y+74, k[3]); box(x-22, y+36, x+22, y+38, k[3]);
        put_cog(x+85, 330+(int)(noise((unsigned)i+950)%60), 44, t*(i%2 ? .3 : -.3), k[4], k[4], -1);
    }
    // Pipes along the ceiling, and a moving belt for a floor.
    box(0, KET_TOP, RW, KET_TOP+7, ROOF); box(0, KET_TOP+1, RW, KET_TOP+3, SALMON);
    for (int i = (int)floor(way/60); i*60-way < RW+8; i++) { int x = (int)lround(i*60-way); box(x-3, KET_TOP-1, x+4, KET_TOP+9, BROWN); box(x-3, KET_TOP, x-2, KET_TOP+8, SAND); }
    box(0, KET_FLOOR, RW, RH, TAR); box(0, KET_FLOOR, RW, KET_FLOOR+4, GREY); box(0, KET_FLOOR, RW, KET_FLOOR+1, STONE);
    for (int i = (int)floor(way/16); i*16-way < RW+4; i++) box((int)lround(i*16-way), KET_FLOOR+1, (int)lround(i*16-way)+3, KET_FLOOR+4, DARK);
    for (int i = (int)floor(way/40); i*40-way < RW+12; i++) put_cog(i*40-way, KET_FLOOR+17, 9, -way*.1, DARK, GREY, BLACK);
}
static void put_thing(const Thing *t) {
    double fall = t->drop > 0 ? 420*t->drop*t->drop : 0;
    int x = (int)lround(t->x);
    if (t->kind == COG) put_cog(t->x, cog_y(t, ket.clock)+fall, t->r, ket.clock*(t->phase > 3 ? 1.9 : -1.9), SAND, BROWN, -1);
    else if (t->kind == PISTON) {
        int long_ = (int)lround(piston_length(t, ket.clock)*(t->drop > 0 ? fmax(0, 1-t->drop*3) : 1));
        int y0 = t->dir > 0 ? KET_TOP : KET_FLOOR-long_, y1 = t->dir > 0 ? KET_TOP+long_ : KET_FLOOR;
        box(x-7, y0, x+7, y1, STONE); box(x-5, y0, x-2, y1, WHITE); box(x+4, y0, x+7, y1, GREY);
        int h0 = t->dir > 0 ? y1-18 : y0;
        for (int k = 0; k < 18; k++) for (int u = -14; u < 14; u++) if (h0+k >= y0 && h0+k < y1) rdot(x+u, h0+k, (u+k+28)/5%2 ? YELLOW : TAR);
        box(x-14, t->dir > 0 ? y1-2 : y0, x+14, t->dir > 0 ? y1 : y0+2, WHITE);
        int base = t->dir > 0 ? KET_TOP : KET_FLOOR-10;
        box(x-17, base, x+17, base+10, DARK); box(x-17, base, x+17, base+1, GREY);
    } else if (t->kind == SPOON) {
        int y = (int)lround(t->y+fall);
        if (t->warn > 0) {
            // A red ! at the edge where it will come from.
            if ((int)(t->warn*10)%2) return;
            box(RW-22, y-11, RW-4, y+11, RED); box(RW-21, y-10, RW-5, y+10, BLACK);
            box(RW-15, y-7, RW-11, y+3, YELLOW); box(RW-15, y+5, RW-11, y+8, YELLOW);
            return;
        }
        for (int v = -6; v <= 6; v++) for (int u = -10; u <= 10; u++) if (u*u/90.0+v*v/30.0 <= 1) rdot(x-10+u, y+v, u*u/50.0+v*v/14.0 <= 1 ? GREY : u+v < 0 ? WHITE : STONE);
        box(x-1, y-1, x+20, y+2, STONE); box(x-1, y-1, x+20, y, WHITE); box(x+18, y-2, x+24, y+3, STONE);
        for (int k = 0; k < 3; k++) box(x+28+k*7, y-3+k*3, x+33+k*7, y-2+k*3, SKY3);
    }
}
static void paint_ket(void) {
    char s[40];
    bool title = ket.state == ATTRACT;
    clip0 = 0; clip1 = RH;
    put_factory(title ? ket.time*40 : ket.way, ket.clock+(title ? ket.time : 0), title ? 0 : ket.zone);
    if (title) {
        box(0, 0, RW, KET_TOP, BLACK);
        double y = 252+16*sin(ket.time*1.8);
        for (int i = 0; i < 9; i++) { double u = fmod(ket.time*1.6+i/9.0, 1); int r = 2+(int)(u*5); for (int v = -r; v <= r; v++) for (int w = -r; w <= r; w++) if (v*v+w*w <= r*r && (v+w+20)%2 == 0) rdot(RW/2-(int)(u*26)+w, (int)(y+12+u*34)+v, WHITE); }
        put_kettle(RW/2, y, -.1, true, false);
        box(0, 62, RW, 140, BLACK); box(0, 62, RW, 64, ORANGE); box(0, 138, RW, 140, ORANGE);
        rtext_c("KETTLE", RW/2+3, 83, 6, ROOF); rtext_c("KETTLE", RW/2, 80, 6, YELLOW);
        box(24, 318, 216, 434, BLACK);
        snprintf(s, sizeof s, "BEST %d M", ket.hi);
        rtext_c(s, RW/2, 328, 1, YELLOW);
        if (fmod(ket.time, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 346, 2, WHITE);
        rtext_c("HOLD START FOR STEAM", RW/2, 378, 1, STONE);
        rtext_c("COLLECT SUGAR", RW/2, 396, 1, CYAN);
        rtext_c("RED BLOWS THE WHISTLE", RW/2, 412, 1, CYAN);
        return;
    }
    clip0 = KET_TOP;
    for (int i = 0; i < CUBES; i++) if (ket.cube[i].on) {
        int x = (int)lround(ket.cube[i].x), y = (int)lround(ket.cube[i].y+1.5*sin(ket.clock*5+i));
        box(x-5, y-5, x+5, y+5, BLACK); box(x-4, y-4, x+4, y+4, WHITE); box(x+1, y-4, x+4, y+4, SKY3); box(x-4, y+2, x+4, y+4, STONE);
    }
    for (int i = 0; i < THINGS; i++) if (ket.thing[i].kind) put_thing(&ket.thing[i]);
    for (int i = 0; i < PUFFS; i++) if (ket.puff[i].t > 0) {
        double u = ket.puff[i].t/.7;
        int r = 2+(int)(u*5);
        for (int v = -r; v <= r; v++) for (int w = -r; w <= r; w++)
            if (v*v+w*w <= r*r && (u < .35 || (v+w+(int)ket.puff[i].x+1000)%2 == 0)) rdot((int)ket.puff[i].x+w, (int)ket.puff[i].y+v, u < .35 ? WHITE : SKY3);
    }
    if (!(ket.safe > 0 && ket.blow <= 0 && (int)(ket.clock*10)%2)) put_kettle(KET_X, ket.y, ket.state == OVER ? 2.4 : clampd(ket.vy*.0011, -.22, .22), ket.lid, ket.state == OVER);
    if (ket.blow > 0) for (int ring = 0; ring < 4; ring++) {
        double r = ket.blow/.6*330-ring*16;
        for (int k = 0; r > 0 && k < 260; k++) { double a = k*2*M_PI/260; rdot((int)(KET_X+cos(a)*r), (int)(ket.y+sin(a)*r), ring%2 ? CYAN : WHITE); rdot((int)(KET_X+cos(a)*(r-1)), (int)(ket.y+sin(a)*(r-1)), WHITE); }
    }
    clip0 = 0;
    box(0, 0, RW, KET_TOP-1, BLACK); box(0, KET_TOP-1, RW, KET_TOP, ORANGE);
    rtext("METRES", 6, 3, 1, ORANGE);
    snprintf(s, sizeof s, "%d", ket.score);
    rtext(s, 6, 14, 3, WHITE);
    rtext("BEST", 88, 3, 1, ORANGE);
    snprintf(s, sizeof s, "%d", SDL_max(ket.hi, ket.score));
    rtext(s, 88, 15, 2, WHITE);
    rtext("WHISTLE", 146, 3, 1, ORANGE);
    box(146, 15, 212, 22, GREY); box(147, 16, 211, 21, BLACK);
    box(147, 16, 147+(ket.whistles == 3 ? 64 : ket.sugar*64/SUGAR), 21, WHITE);
    for (int i = 0; i < 3; i++) { box(146+i*16, 26, 158+i*16, 34, i < ket.whistles ? CYAN : DARK); if (i >= ket.whistles) box(147+i*16, 27, 157+i*16, 33, BLACK); }
    if (ket.state == PLAYING && ket.msg_t > 0) {
        int size = strlen(ket.msg) > 17 ? 1 : 2, w = rtext_w(ket.msg, size);
        box(RW/2-w/2-6, KET_FLOOR+8, RW/2+w/2+6, KET_FLOOR+30, BLACK); rtext_c(ket.msg, RW/2, KET_FLOOR+(size == 1 ? 15 : 12), size, YELLOW);
    }
    if (ket.state == OVER && ket.time > .4) {
        box(40, 180, 200, 300, ORANGE); box(42, 182, 198, 298, BLACK);
        rtext_c("GAME OVER", RW/2, 194, 2, SALMON);
        snprintf(s, sizeof s, "%d M", ket.score);
        rtext_c(s, RW/2, 220, 3, WHITE);
        if (ket.record) rtext_c("NEW BEST", RW/2, 254, 1, LIME);
        if (ket.time > .8 && fmod(ket.time, 1.2) < .9) rtext_c("PRESS START", RW/2, 274, 2, YELLOW);
    }
}
