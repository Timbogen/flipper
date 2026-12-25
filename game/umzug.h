// UMZUG, the eleventh game: furniture comes down into a removal van. A row without gaps is
// strapped up and carried out. Boxes are only cardboard: the piano goes right through them.
// In German; mag_text() of magpie.h has the umlauts. Drawn with the fat pixels of racer.h.
//   left, right   move, repeats while held      both for a second: settings menu
//   START         turn                          LAUNCH   drop
enum { VAN_W = 8, VAN_H = 16, VAN_C = 22, VAN_X = 6, VAN_Y = 50, TRIP = 8 };      // rows per trip
enum { NO_LOAD, BOX, BOXES, LAMP, CHAIR, PIANO, SOFA, BENCH, CARPET, LOADS };
#define VAN_WAIT .18
#define VAN_REPEAT .055
#define VAN_REST .5
#define VAN_CARRY .55          // seconds to carry a row out
typedef struct { const char *name; int w, h, n; int8_t cell[5][2]; int often; } Load;
static const Load loads[LOADS] = {
    [BOX] = { "Karton", 1, 1, 1, { {0,0} }, 1 },
    [BOXES] = { "Kisten", 2, 1, 2, { {0,0}, {1,0} }, 3 },
    [LAMP] = { "Lampe", 1, 3, 3, { {0,0}, {0,1}, {0,2} }, 3 },
    [CHAIR] = { "Sessel", 2, 2, 3, { {0,0}, {0,1}, {1,1} }, 4 },
    [PIANO] = { "Klavier", 3, 2, 5, { {0,0}, {1,0}, {0,1}, {1,1}, {2,1} }, 2 },
    [SOFA] = { "Sofa", 4, 2, 5, { {0,0}, {0,1}, {1,1}, {2,1}, {3,1} }, 1 },
    [BENCH] = { "Eckbank", 3, 3, 5, { {0,0}, {0,1}, {0,2}, {1,2}, {2,2} }, 1 },
    [CARPET] = { "Teppich", 5, 1, 5, { {0,0}, {1,0}, {2,0}, {3,0}, {4,0} }, 2 },
};
typedef struct { int kind, turn, x, y; } Piece;
typedef struct { uint8_t kind, turn, part; int id; } Stowed;               // part: which cell of its load
static struct {
    int state, score, hi, rows, trip, nudges, ids, crushed, carried;
    double time, clock, fall, rest, shift, drop, carry, msg_t, thud, cheer;
    Stowed cell[VAN_H][VAN_W];
    bool full[VAN_H], was[PAD_COUNT], record;
    Piece now, next;
    int bag[24], left;
    struct { double x, y, vx, vy, life; int colour; } bit[40];
    int bits;
    unsigned seed;
    char msg[24];
} van;

static double van_chance(void) { return noise(++van.seed)%1000/1000.0; }
static int van_wide(const Piece *p) { return p->turn&1 ? loads[p->kind].h : loads[p->kind].w; }
static void van_cell(const Piece *p, int i, int *x, int *y) {
    const Load *l = &loads[p->kind];
    int u = l->cell[i][0], v = l->cell[i][1];
    switch (p->turn) {
    case 0: *x = u; *y = v; break;
    case 1: *x = l->h-1-v; *y = u; break;
    case 2: *x = l->w-1-u; *y = l->h-1-v; break;
    default: *x = v; *y = l->w-1-u;
    }
    *x += p->x; *y += p->y;
}
static bool van_fits(const Piece *p) {
    for (int i = 0; i < loads[p->kind].n; i++) {
        int x, y;
        van_cell(p, i, &x, &y);
        if (x < 0 || x >= VAN_W || y >= VAN_H || (y >= 0 && van.cell[y][x].kind)) return false;
    }
    return true;
}
static bool van_box(int kind) { return kind == BOX || kind == BOXES; }
static bool van_lands(const Piece *p) { Piece q = *p; q.y++; return !van_fits(&q); }
// Whether nothing but cardboard holds the piano up; then it takes those boxes with it.
static bool van_crushes(const Piece *p) {
    bool any = false;
    if (p->kind != PIANO) return false;
    for (int i = 0; i < loads[PIANO].n; i++) {
        int x, y;
        van_cell(p, i, &x, &y);
        if (++y >= VAN_H) return false;
        if (y < 0 || !van.cell[y][x].kind) continue;
        if (!van_box(van.cell[y][x].kind)) return false;
        any = true;
    }
    return any;
}
static void van_put(Piece p) { van.now = p; if (van.nudges < 15) { van.rest = 0; van.nudges++; } }
static bool van_move(int dir) {
    Piece p = van.now;
    p.x += dir;
    if (!van_fits(&p)) return false;
    van_put(p);
    return true;
}
static bool van_turn(void) {
    static const int8_t kicks[][2] = { {0,0}, {1,0}, {-1,0}, {0,-1}, {2,0}, {-2,0}, {1,-1}, {-1,-1}, {0,-2} };
    Piece p = van.now;
    const Load *l = &loads[p.kind];
    int diff = p.turn&1 ? l->h-l->w : l->w-l->h;           // stays around its middle
    p.turn = (p.turn+1)%4;
    p.x += diff/2; p.y -= diff/2;
    for (size_t k = 0; k < SDL_arraysize(kicks); k++) {
        Piece q = p;
        q.x += kicks[k][0]; q.y += kicks[k][1];
        if (van_fits(&q)) { van_put(q); return true; }
    }
    return false;
}
static Piece van_draw(void) {
    if (!van.left) {
        for (int k = 1; k < LOADS; k++) for (int i = 0; i < loads[k].often; i++) van.bag[van.left++] = k;
        for (int i = van.left-1; i > 0; i--) { int k = (int)(van_chance()*(i+1)), q = van.bag[i]; van.bag[i] = van.bag[k]; van.bag[k] = q; }
    }
    Piece p = { .kind = van.bag[--van.left] };
    p.x = (VAN_W-van_wide(&p))/2;
    return p;
}
static void save_van(void) {
    FILE *f = persist_hi ? data_file("umzug", "w") : NULL;
    if (f) { fprintf(f, "%d\n", van.hi); fclose(f); }
}
static void load_van(void) {
    FILE *f = data_file("umzug", "r");
    if (f) { if (fscanf(f, "%d", &van.hi) != 1 || van.hi < 0) van.hi = 0; fclose(f); }
}
static void van_over(void) {
    van.state = OVER; van.time = 0;
    van.record = van.score > van.hi;
    if (van.record) { van.hi = van.score; save_van(); }
    sfx_drain();
}
static void van_pay(int n) { van.score = SDL_min(9999999, van.score+n); }
static void van_say(const char *s, double t) { snprintf(van.msg, sizeof van.msg, "%s", s); van.msg_t = t; }
static void van_next(void) {
    van.now = van.next; van.next = van_draw();
    van.fall = van.rest = van.drop = 0; van.nudges = van.crushed = 0;
    // A little room above the van helps a tall load in.
    for (int i = 0; i < 2 && !van_fits(&van.now); i++) van.now.y--;
    if (!van_fits(&van.now)) van_over();
}
static void start_van(void) {
    int hi = van.hi;
    bool was[PAD_COUNT];
    memcpy(was, van.was, sizeof was);
    unsigned seed = van.seed+(unsigned)SDL_GetPerformanceCounter();
    memset(&van, 0, sizeof van);
    memcpy(van.was, was, sizeof was);
    van.hi = hi; van.seed = seed;
    van.state = PLAYING; van.trip = 1;
    van.next = van_draw();
    van_next();
}
static void van_title(void) { van.state = ATTRACT; van.time = 0; }
static void van_dust(double x, double y, int count, int colour) {
    while (count--) {
        int i = van.bits++%(int)SDL_arraysize(van.bit);
        van.bit[i].x = x; van.bit[i].y = y; van.bit[i].vx = 120*van_chance()-60; van.bit[i].vy = -20-90*van_chance();
        van.bit[i].life = .7; van.bit[i].colour = count%3 ? colour : CREAM;
    }
}
// The piano flattens the boxes below and goes down by one.
static void van_crush(Piece *p, bool show) {
    for (int i = 0; i < loads[p->kind].n; i++) {
        int x, y;
        van_cell(p, i, &x, &y);
        if (++y < 0 || !van_box(van.cell[y][x].kind)) continue;
        van.cell[y][x] = (Stowed){ 0 };
        if (show) { van_dust(VAN_X+x*VAN_C+11, VAN_Y+y*VAN_C+11, 6, SAND); van.crushed++; }
    }
    p->y++;
}
static bool van_stow(const Piece *p) {
    bool inside = true;
    van.ids++;
    for (int i = 0; i < loads[p->kind].n; i++) {
        int x, y;
        van_cell(p, i, &x, &y);
        if (y < 0) { inside = false; continue; }
        van.cell[y][x] = (Stowed){ (uint8_t)p->kind, (uint8_t)p->turn, (uint8_t)i, van.ids };
    }
    return inside;
}
static int van_full(void) {
    int n = 0;
    for (int y = 0; y < VAN_H; y++) {
        van.full[y] = true;
        for (int x = 0; x < VAN_W; x++) van.full[y] &= van.cell[y][x].kind != NO_LOAD;
        n += van.full[y];
    }
    return n;
}
static void van_clear(void) {
    int to = VAN_H-1;
    for (int y = VAN_H-1; y >= 0; y--) if (!van.full[y]) { if (to != y) memcpy(van.cell[to], van.cell[y], sizeof van.cell[0]); to--; }
    for (; to >= 0; to--) memset(van.cell[to], 0, sizeof van.cell[0]);
    memset(van.full, 0, sizeof van.full);
}
static void van_land(void) {
    if (van_crushes(&van.now)) {
        van_crush(&van.now, true);
        van_pay(25*van.trip); van_say("Knirsch!", 1); van.thud = .25; van.rest = 0;
        sfx_sling();
        return;                                          // and on it goes from here
    }
    van.drop = van.fall = 0;
    van.thud = van.now.kind == PIANO ? .25 : .1;
    if (!van_stow(&van.now)) { van_over(); return; }
    sfx_nudge();
    van.carried = van_full();
    if (!van.carried) { van_next(); return; }
    static const int pay[6] = { 0, 100, 300, 500, 800, 1200 };
    static const char *const say[6] = { "", "", "Zwei auf einmal!", "Drei auf einmal!", "Vier auf einmal!", "Fünf auf einmal!" };
    int n = SDL_min(5, van.carried);
    van_pay(pay[n]*van.trip);
    if (n > 1) van_say(say[n], 1.4);
    van.carry = VAN_CARRY; van.cheer = 1.4;
    if (n > 2) sfx_bank(); else sfx_target();
}
static double van_pace(int trip) { return fmax(.09, .68*pow(.87, trip-1)); }          // seconds per row
static void van_step(double dt) {
    van.time += dt; van.clock += dt;
    van.msg_t = fmax(0, van.msg_t-dt); van.thud = fmax(0, van.thud-dt); van.cheer = fmax(0, van.cheer-dt);
    for (size_t i = 0; i < SDL_arraysize(van.bit); i++) if (van.bit[i].life > 0) { van.bit[i].life -= dt; van.bit[i].x += van.bit[i].vx*dt; van.bit[i].y += van.bit[i].vy*dt; van.bit[i].vy += 300*dt; }
    if (van.state != PLAYING) return;
    if (van.carry > 0) {
        if ((van.carry -= dt) > 0) return;
        van_clear();
        van.rows += van.carried;
        int trip = 1+van.rows/TRIP;
        if (trip > van.trip) { snprintf(van.msg, sizeof van.msg, "Fuhre %d!", trip); van.msg_t = 1.8; sfx_start(); }
        van.trip = trip;
        van_next();
        return;
    }
    if (van.drop > 0) {
        van.drop += 300*dt;
        for (van.fall += van.drop*dt; van.fall >= 1 && !van_lands(&van.now); van.fall--) { van.now.y++; van_pay(1); }
        if (van_lands(&van.now)) van_land();
        return;
    }
    if (van_lands(&van.now)) { van.fall = 0; if ((van.rest += dt) > VAN_REST) van_land(); return; }
    double row = van_pace(van.trip);
    for (van.fall += dt; van.fall >= row && !van_lands(&van.now); van.fall -= row) van.now.y++;
}
// Buttons as held right now; paused while the menu is open or counting down.
static void van_input(const bool *b, bool paused, double dt) {
    bool hit[PAD_COUNT];
    for (int i = 0; i < PAD_COUNT; i++) { hit[i] = b[i] && !van.was[i] && !paused; van.was[i] = b[i]; }
    if (paused) return;
    if (van.state != PLAYING) {
        van_step(dt);
        if (hit[PAD_START] && (van.state == ATTRACT || van.time > 1)) { start_van(); sfx_start(); }
        return;
    }
    if (van.carry <= 0 && van.drop <= 0) {
        int dir = b[PAD_RIGHT]-b[PAD_LEFT];
        if (dir && (hit[PAD_LEFT] || hit[PAD_RIGHT])) { van.shift = -VAN_WAIT; if (van_move(dir)) sfx_tick(); }
        else if (dir) for (van.shift += dt; van.shift > 0; van.shift -= VAN_REPEAT) van_move(dir);
        if (hit[PAD_START] && van_turn()) sfx_flip();
        if (hit[PAD_LAUNCH]) { van.drop = 32; van.fall = 0; }
    }
    van_step(dt);
}
// Finds a good place for the load and puts it above it. For the self test and the menu.
static void van_robot(void) {
    static Stowed keep[VAN_H][VAN_W];
    Piece best = van.now;
    double most = -1e9;
    memcpy(keep, van.cell, sizeof keep);
    for (int turn = 0; turn < 4; turn++) for (int x = 0; x < VAN_W; x++) {
        Piece p = van.now;
        p.turn = turn; p.x = x; p.y = -2;
        if (!van_fits(&p)) continue;
        Piece from = p;
        while (true) { while (!van_lands(&p)) p.y++; if (!van_crushes(&p)) break; van_crush(&p, false); }
        double gain = van_stow(&p) ? 0 : -1e6;
        gain += van_full()*8;
        van_clear();
        int before = 0;
        for (int u = 0; u < VAN_W; u++) {
            int tall = 0;
            for (int y = 0; y < VAN_H; y++) { if (van.cell[y][u].kind) { if (!tall) tall = VAN_H-y; } else if (tall) gain -= 7.5; }
            gain -= tall*.55+(tall > 10 ? tall-10 : 0)*2; if (u) gain -= abs(tall-before)*1.8;
            before = tall;
        }
        memcpy(van.cell, keep, sizeof keep);
        if (gain > most) { most = gain; best = from; }
    }
    memset(van.full, 0, sizeof van.full);
    van.now = best;
}
// Lands the load at once, with everything that follows.
static void van_settle(void) {
    int trip = van.ids;
    while (van.state == PLAYING && van.ids == trip) { while (!van_lands(&van.now)) van.now.y++; van_land(); }
    while (van.state == PLAYING && van.carry > 0) van_step(.02);
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static bool van_in(double u, double v, double x0, double y0, double x1, double y1) { return u >= x0 && u < x1 && v >= y0 && v < y1; }
// The colour of a load at u, v, counted in cells from its corner as it stands upright.
static int van_skin(int kind, double u, double v) {
    switch (kind) {
    case BOX:
        if (fabs(u-.5) < .12) return CREAM;
        if (van_in(u, v, .1, .62, .34, .84)) return BROWN;
        return v < .12 ? CREAM : SAND;
    case BOXES:
        if (fabs(u-1) < .06) return BROWN;
        if (fabs(v-.5) < .11) return CREAM;
        if (van_in(u, v, .16, .66, .62, .86) || van_in(u, v, 1.4, .14, 1.84, .34)) return BROWN;
        return SAND;
    case LAMP:                                           // wrapped in a purple blanket
        if (v < 1) return v > .14 && fabs(u-.5) < .13+.3*v ? (v > .8 ? ORANGE : YELLOW) : MAUVE;
        if (v > 2.62 && v < 2.86) return fabs(u-.5) < .34 ? SAND : MAUVE;
        return fabs(u-.5) < .09 && v < 2.7 ? SAND : ((int)(u*6)+(int)(v*6))%4 ? MAUVE : SHADE;
    case CHAIR:
        if (v > 1.8) return van_in(u, v, .12, 1.8, .34, 2) || van_in(u, v, 1.66, 1.8, 1.88, 2) ? BROWN : ROOF;
        if (u < .36) return RED;
        if (v < 1) return ((int)(u*5)+(int)(v*5))%3 ? RED : SALMON;
        if (v < 1.34) return SALMON;
        return u > 1.7 ? SALMON : RED;
    case PIANO:
        if (v > 1.84) return van_in(u, v, .1, 1.84, .3, 2) || van_in(u, v, 1.6, 1.84, 1.8, 2) || van_in(u, v, 2.6, 1.84, 2.8, 2) ? YELLOW : BLACK;
        if (v >= 1 && v < 1.36 && u > .2 && u < 2.86) return fmod(u*6, 1) < .2 ? BLACK : v < 1.2 && (int)(u*6)%7 != 2 && (int)(u*6)%7 != 6 && fmod(u*6+.5, 1) < .5 ? BLACK : WHITE;
        if (van_in(u, v, .3, .3, 1.7, .76)) return van_in(u, v, .38, .38, 1.62, .68) ? TAR : YELLOW;
        return v < .12 ? STONE : DARK;
    case SOFA:
        if (v > 1.82) return van_in(u, v, .1, 1.82, .3, 2) || van_in(u, v, 3.7, 1.82, 3.9, 2) ? BROWN : BLUE;
        if (u < .4 || v < .2) return SKY1;
        if (v < 1) return ((int)(u*6)+(int)(v*6))%4 ? SKY1 : SKY3;
        if (v < 1.42) return fmod(u-.4, 1.2) < .08 ? BLUE : SKY2;
        return u > 3.66 ? SKY2 : SKY1;
    case BENCH:
        if (u < .3 || v > 2.7) return BROWN;
        if (u < 1 && v < 2) return fmod(v, .5) < .07 ? GRASS2 : ((int)(u*7)+(int)(v*7))%5 ? GRASS1 : LIME;
        if (v < 2.4) return fmod(u, .75) < .07 ? GRASS2 : LIME;
        return GRASS2;
    default: {                                           // a rolled carpet
        double end = hypot((u-.45)*1.1, v-.5);
        if (u < .9 && end < .46) return end < .1 || (end > .2 && end < .3) ? CREAM : PURPLE;
        if (u > 4.8) return (int)(v*8)&1 ? CREAM : PURPLE;
        double way = fmod(u, 1);
        return fabs(way-.5)+fabs(v-.5) < .2 ? YELLOW : fabs(way-.5)+fabs(v-.5) < .34 ? CREAM : v < .14 || v > .86 ? CREAM : PURPLE;
    }
    }
}
// Edges are where the neighbour belongs to something else: bit 0 up, 1 right, 2 down, 3 left.
static void put_load(int px, int py, int size, int kind, int turn, int part, int edge, int tint) {
    const Load *l = &loads[kind];
    int cu = l->cell[part][0], cv = l->cell[part][1], rim = kind == PIANO ? GREY : BLACK;
    for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) {
        double a = (i+.5)/size, b = (j+.5)/size, u, v;
        switch (turn) {
        case 0: u = a; v = b; break;
        case 1: u = b; v = 1-a; break;
        case 2: u = 1-a; v = 1-b; break;
        default: u = 1-b; v = a;
        }
        bool line = (edge&1 && !j) || (edge&2 && i == size-1) || (edge&4 && j == size-1) || (edge&8 && !i);
        if (tint >= 0) { if (line || (i+j)%5 == 0) rdot(px+i, py+j, tint); }
        else rdot(px+i, py+j, line ? rim : van_skin(kind, cu+u, cv+v));
    }
}
static void put_piece(const Piece *p, int x0, int y0, int size, int tint) {
    int n = loads[p->kind].n, x[5], y[5];
    for (int i = 0; i < n; i++) van_cell(p, i, &x[i], &y[i]);
    for (int i = 0; i < n; i++) {
        int edge = 15;
        for (int k = 0; k < n; k++) {
            if (x[k] == x[i] && y[k] == y[i]-1) edge &= ~1;
            if (x[k] == x[i]+1 && y[k] == y[i]) edge &= ~2;
            if (x[k] == x[i] && y[k] == y[i]+1) edge &= ~4;
            if (x[k] == x[i]-1 && y[k] == y[i]) edge &= ~8;
        }
        put_load(x0+x[i]*size, y0+y[i]*size, size, p->kind, p->turn, i, edge, tint);
    }
}
static int van_id(int x, int y) { return x < 0 || y < 0 || x >= VAN_W || y >= VAN_H || !van.cell[y][x].kind ? 0 : van.cell[y][x].id; }
static void put_badger(int x, int y, double t, bool glad) {             // the removal man; x, y is between his feet
    int hop = glad ? (int)(6*fabs(sin(t*9))) : 0, sway = (int)lround(sin(t*2)), arm = glad ? -18 : 3;
    y -= hop;
    box(x-11, y-5, x-2, y, BLACK); box(x+3, y-5, x+12, y, BLACK);
    for (int v = -18; v <= 14; v++) for (int u = -16; u <= 16; u++) { double d = u*u/230.0+v*v/300.0; if (d < 1) rdot(x+u, y-20+v, d > .88 ? DARK : v > -8 && abs(u) < 11 ? (v > 6 ? BLUE : SKY1) : GREY); }
    box(x-9, y-34, x-6, y-26, SKY1); box(x+7, y-34, x+10, y-26, SKY1); box(x-2, y-22, x+3, y-17, YELLOW);
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 9; i++) box(x+s*(14+i/2)-2, y-28+(arm*i)/8, x+s*(14+i/2)+3, y-23+(arm*i)/8, i > 6 ? BLACK : GREY);
    int hx = x+sway, hy = y-45;
    for (int v = -12; v <= 12; v++) for (int u = -14; u <= 14; u++) if (u*u/190.0+v*v/145.0 < 1) rdot(hx+u, hy+v, abs(u) < 3 ? WHITE : abs(u) < 8 ? BLACK : WHITE);
    for (int s = -1; s <= 1; s += 2) { box(hx+s*11-3, hy-13, hx+s*11+3, hy-7, BLACK); if (fmod(t, 3.3) > .12) box(hx+s*5-1, hy-3, hx+s*5+2, hy+1, WHITE); }
    box(hx-3, hy+5, hx+4, hy+9, PINK);
    box(hx-13, hy-14, hx+14, hy-8, RED); box(hx-9, hy-19, hx+10, hy-13, RED); box(hx-13, hy-9, hx+18, hy-7, ROOF);
}
static void van_street(double t) {
    static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    static const uint8_t tone[5] = { SKY1, SKY2, SKY3, CREAM, SAND };
    for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) { double q = fmin(3.99, y/95.0)+bayer[y&3][x&3]/16.0; rb[y][x] = tone[SDL_min(4, (int)q)]; }
    for (int i = 0; i < 4; i++) {                        // clouds
        int x = (int)fmod(i*83+t*(3+i), RW+70)-35, y = 56+i*37;
        for (int k = 0; k < 4; k++) for (int v = -7; v <= 3; v++) for (int u = -9; u <= 9; u++) if (u*u/80.0+v*v/40.0 < 1) rdot(x+k*9+u, y+v-(k%3 ? 4 : 0), WHITE);
    }
    for (int i = 0; i < 5; i++) {                        // houses
        static const uint8_t wall[5] = { SALMON, CREAM, SKY2, SAND, PINK };
        int x = i*52-10, top = 292+(int)(noise((unsigned)i+7)%50);
        for (int k = 0; k < 24; k++) box(x+24-k, top-24+k, x+26+k, top-23+k, ROOF);
        box(x, top, x+50, 452, wall[i]);
        for (int v = top+12; v < 436; v += 32) for (int u = 8; u < 44; u += 22) { box(x+u, v, x+u+13, v+17, WHITE); box(x+u+1, v+1, x+u+12, v+16, noise((unsigned)(v+u+i*31))%4 ? SKY1 : YELLOW); box(x+u+6, v+1, x+u+7, v+16, WHITE); }
    }
    box(0, 448, RW, 462, STONE); box(0, 448, RW, 450, WHITE); box(0, 462, RW, RH, TAR);
    for (int i = -1; i < 6; i++) box(i*48+10, 496, i*48+34, 499, WHITE);
}
static void paint_van(void) {
    static const uint8_t paints[6] = { RED, BLUE, PINEGREEN, ORANGE, PURPLE, BROWN };
    char s[60];
    clip0 = 0; clip1 = RH;
    van_street(van.clock);
    if (van.state == ATTRACT) {
        box(0, 44, RW, 130, RED); box(0, 44, RW, 47, YELLOW); box(0, 127, RW, 130, YELLOW);
        rtext_c("UMZUG", RW/2+3, 60, 7, ROOF); rtext_c("UMZUG", RW/2, 57, 7, WHITE);
        mag_text_c("Pack den Möbelwagen voll!", RW/2, 116, 1, YELLOW);
        // A parade of everything there is to carry.
        for (int k = 1; k < LOADS; k++) {
            double way = fmod(van.clock*26+k*74, LOADS*74)-90;
            Piece p = { .kind = k };
            put_piece(&p, (int)way, 206-loads[k].h*18+(int)(3*sin(van.clock*4+k)), 18, -1);
        }
        box(0, 206, RW, 212, BROWN);
        put_badger(120, 274, van.clock, true);
        box(8, 290, 232, 510, BLACK); box(10, 292, 230, 294, YELLOW);
        snprintf(s, sizeof s, "Rekord %d", van.hi); mag_text_c(s, RW/2, 304, 1, YELLOW);
        if (fmod(van.time, 1.6) < 1.25) mag_text_c("START drücken", RW/2, 324, 2, WHITE);
        static const char *const how[] = { "Flipper: schieben", "START: drehen   LAUNCH: fallen", "Volle Reihen werden ausgeladen", "Das Klavier zerdrückt Kartons!" };
        for (int i = 0; i < 4; i++) mag_text_c(how[i], RW/2, 356+i*17, 1, i == 3 ? SAND : CREAM);
        Piece piano = { .kind = PIANO }, boxes = { .kind = BOXES };
        double t = fmod(van.clock, 2.6);
        int drop = t < 1 ? 0 : t < 1.2 ? (int)((t-1)*5*20) : 20;
        if (t < 1.1) put_piece(&boxes, 100, 460, 20, -1); else if (t < 1.5) for (int i = 0; i < 9; i++) box(92+i*8, 474-(int)((t-1.1)*(20+i%4*20)), 96+i*8, 477-(int)((t-1.1)*(20+i%4*20)), SAND);
        put_piece(&piano, 100, 420+drop, 20, -1);
        box(80, 480, 170, 482, STONE);
        return;
    }
    int colour = paints[(van.trip-1)%6], jolt = van.thud > 0 ? (int)lround(2*sin(van.clock*80)*van.thud*8) : 0;
    int x0 = VAN_X, y0 = VAN_Y+SDL_max(-2, SDL_min(2, jolt)), x1 = x0+VAN_W*VAN_C, y1 = y0+VAN_H*VAN_C;
    // The van from behind: frame, bumper, lights and wheels.
    box(x0+10, y1+22, x0+40, y1+58, BLACK); box(x1-40, y1+22, x1-10, y1+58, BLACK);
    box(x0-6, y0-12, x1+6, y1+30, colour); box(x0-6, y0-12, x1+6, y0-10, WHITE); box(x0-2, y0-2, x1+2, y1+2, BLACK);
    box(x0-6, y1+22, x1+6, y1+31, GREY); box(x0-6, y1+22, x1+6, y1+24, STONE);
    box(x0, y1+8, x0+16, y1+17, RED); box(x1-16, y1+8, x1, y1+17, RED); box(x0+18, y1+8, x0+26, y1+17, ORANGE); box(x1-26, y1+8, x1-18, y1+17, ORANGE);
    box(RW/2-60, y1+6, RW/2+6, y1+20, WHITE); snprintf(s, sizeof s, "KI-%d", 100+van.trip); rtext_c(s, RW/2-26, y1+10, 1, BLACK);
    for (int y = 0; y < VAN_H; y++) for (int x = 0; x < VAN_W; x++) {
        int l = x0+x*VAN_C, u = y0+y*VAN_C;
        box(l, u, l+VAN_C, u+VAN_C, (x+y)&1 ? TAR : SHADE);
    }
    // Rows on their way out slide to the side, first strapped up.
    double out = van.carry > 0 ? clampd(1-van.carry/VAN_CARRY, 0, 1) : 0, slide = out < .35 ? 0 : (out-.35)/.65;
    for (int y = 0; y < VAN_H; y++) {
        bool go = van.carry > 0 && van.full[y];
        int off = go ? (int)(slide*slide*VAN_W*VAN_C)*(y&1 ? -1 : 1) : 0;
        for (int x = 0; x < VAN_W; x++) {
            const Stowed *c = &van.cell[y][x];
            int px = x0+x*VAN_C+off, py = y0+y*VAN_C, id = van_id(x, y);
            if (!c->kind || px < x0-VAN_C || px >= x1) continue;
            int edge = (van_id(x, y-1) != id)|(van_id(x+1, y) != id)<<1|(van_id(x, y+1) != id)<<2|(van_id(x-1, y) != id)<<3;
            put_load(px, py, VAN_C, c->kind, c->turn, c->part, edge, -1);
        }
        if (go) {
            int reach = (int)(VAN_W*VAN_C*fmin(1, out/.25)), l = SDL_max(x0, x0+off), r = SDL_min(x1, x0+off+reach), v = y0+y*VAN_C;
            box(l, v+8, r, v+14, (int)(van.clock*20)&1 && out < .35 ? WHITE : ORANGE);
        }
    }
    box(x0-6, y0, x0-2, y1, colour); box(x0-2, y0, x0, y1, BLACK); box(x1, y0, x1+2, y1, BLACK); box(x1+2, y0, x1+6, y1, colour);
    if (van.state == PLAYING && van.carry <= 0) {
        // Where it will stop, boxes under the piano included; those blink.
        Piece ghost = van.now;
        while (!van_lands(&ghost)) ghost.y++;
        clip0 = y0;
        if (ghost.y != van.now.y) put_piece(&ghost, x0, y0, VAN_C, GREY);
        if (van_crushes(&ghost) && fmod(van.clock, .3) < .15) for (int i = 0; i < loads[PIANO].n; i++) {
            int x, y;
            van_cell(&ghost, i, &x, &y);
            if (++y >= 0 && y < VAN_H && van_box(van.cell[y][x].kind)) { int l = x0+x*VAN_C, u = y0+y*VAN_C; box(l, u, l+VAN_C, u+2, RED); box(l, u+VAN_C-2, l+VAN_C, u+VAN_C, RED); box(l, u, l+2, u+VAN_C, RED); box(l+VAN_C-2, u, l+VAN_C, u+VAN_C, RED); }
        }
        if (van.drop > 0) for (int i = 0; i < loads[van.now.kind].n; i++) { int x, y; van_cell(&van.now, i, &x, &y); box(x0+x*VAN_C+9, y0+(y-3)*VAN_C, x0+x*VAN_C+12, y0+y*VAN_C, STONE); }
        put_piece(&van.now, x0, y0, VAN_C, -1);
        clip0 = 0;
    }
    for (size_t i = 0; i < SDL_arraysize(van.bit); i++) if (van.bit[i].life > 0) box((int)van.bit[i].x, (int)van.bit[i].y, (int)van.bit[i].x+3, (int)van.bit[i].y+3, van.bit[i].colour);

    box(0, 0, RW, 36, BLACK); box(0, 36, RW, 37, YELLOW);
    mag_text("Punkte", NULL, 6, 4, 1, YELLOW); snprintf(s, sizeof s, "%d", van.score); rtext(s, 6, 15, 2, WHITE);
    mag_text("Rekord", NULL, 104, 4, 1, YELLOW); snprintf(s, sizeof s, "%d", SDL_max(van.hi, van.score)); rtext(s, 104, 15, 2, STONE);
    // Beside the van: what comes next, the trip, and the badger.
    box(190, 52, 238, 122, BLACK); box(191, 53, 237, 121, NAVY);
    mag_text_c("Nächstes", 214, 57, 1, YELLOW);
    if (van.state == PLAYING) {
        const Load *l = &loads[van.next.kind];
        int size = l->w > 4 ? 8 : l->w > 3 ? 10 : 12;
        Piece p = { .kind = van.next.kind };
        put_piece(&p, 214-l->w*size/2, 88-l->h*size/2, size, -1);
        mag_text_c(l->name, 214, 111, 1, CREAM);
    }
    box(190, 128, 238, 198, BLACK); box(191, 129, 237, 197, NAVY);
    mag_text_c("Fuhre", 214, 133, 1, YELLOW); snprintf(s, sizeof s, "%d", van.trip); rtext_c(s, 214, 144, 2, WHITE);
    for (int i = 0; i < TRIP; i++) { int x = 195+i%4*10, y = 166+i/4*13; box(x, y, x+8, y+9, i < van.rows%TRIP ? ORANGE : DARK); }
    put_badger(214, 458, van.clock, van.cheer > 0 || (van.state == OVER && van.record));
    if (van.msg_t > 0 && van.state == PLAYING) {
        int w = (mag_len(van.msg, NULL)*6-1)*2 > 170 ? 1 : 2, cx = x0+VAN_W*VAN_C/2, half = mag_len(van.msg, NULL)*3*w+8;
        box(cx-half, 150, cx+half, 180, BLACK); box(cx-half, 150, cx+half, 152, YELLOW); box(cx-half, 178, cx+half, 180, YELLOW);
        mag_text_c(van.msg, cx, w == 2 ? 158 : 161, w, WHITE);
    }
    if (van.state == OVER) {
        box(20, 170, 220, 312, YELLOW); box(22, 172, 218, 310, BLACK);
        mag_text_c("Wagen voll!", RW/2, 186, 2, SALMON);
        snprintf(s, sizeof s, "%d", van.score); rtext_c(s, RW/2, 214, 3, WHITE);
        snprintf(s, sizeof s, "%d Reihen, %d. Fuhre", van.rows, van.trip); mag_text_c(s, RW/2, 246, 1, STONE);
        if (van.record) mag_text_c("Neuer Rekord!", RW/2, 260, 2, LIME);
        if (van.time > 1 && fmod(van.time, 1.2) < .9) mag_text_c("START drücken", RW/2, 286, 2, YELLOW);
    }
}
