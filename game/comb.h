// COMB, the third game: a bee brings pollen into a honeycomb, three cells at a time. Cells
// tumble down their columns by themselves. Four or more of a colour that touch ripen into
// honey, which makes room for the next ones. Drawn with the fat pixels of racer.h.
//   left, right   move, repeats while held      both for a second: settings menu
//   START         turn by a sixth               LAUNCH   drop
// Odd columns sit half a cell lower than even ones. Row 0 is at the top.
enum { COMB_W = 9, COMB_H = 13, HEX_X = 24, HEX_Y = 28, COMB_X = 24, COMB_Y = 104, POLLEN = 6, ROYAL = 7, TOUCH = 4, JAR = 40 };
#define COMB_WAIT .18          // seconds until a held flipper repeats, and between repeats
#define COMB_REPEAT .055
#define COMB_REST .5           // a landed trio can still be moved this long
#define RIPE_TIME .42
typedef struct { int shape, turn, c, r; uint8_t col[3]; } Trio;       // the first cell is the pivot
static struct {
    int state, score, hi, honey, level, chain, nudges, count;
    double time, fall, rest, shift, ripe_t, slide, drop, msg_t, pour;
    uint8_t cell[COMB_H][COMB_W];                       // 0 is empty, else the pollen
    bool ripe[COMB_H][COMB_W], was[PAD_COUNT], record;
    double off[COMB_H][COMB_W];                         // rows a tumbling cell is still above its place
    Trio now, next;
    unsigned seed;
    char msg[24];
} comb;

static double comb_chance(void) { return noise(++comb.seed)%1000/1000.0; }
static void comb_beside(int c, int r, int dir, int *u, int *v) {       // 0 is up, then clockwise
    static const int8_t dc[6] = { 0, 1, 1, 0, -1, -1 }, even[6] = { -1, -1, 0, 1, 0, -1 }, odd[6] = { -1, 0, 1, 1, 1, 0 };
    *u = c+dc[dir]; *v = r+(c&1 ? odd : even)[dir];
}
static void trio_cell(const Trio *t, int i, int *c, int *r) {
    if (!i) { *c = t->c; *r = t->r; return; }
    comb_beside(t->c, t->r, (t->turn+(i == 2 ? t->shape+1 : 0))%6, c, r);
}
static bool trio_fits(const Trio *t) {
    for (int i = 0; i < 3; i++) {
        int c, r;
        trio_cell(t, i, &c, &r);
        if (c < 0 || c >= COMB_W || r >= COMB_H || (r >= 0 && comb.cell[r][c])) return false;
    }
    return true;
}
static void trio_place(Trio t) { comb.now = t; if (comb.nudges < 15) { comb.rest = 0; comb.nudges++; } }
static bool move_trio(int dir) {
    Trio t = comb.now;
    t.c += dir;
    // The next column is half a cell off: slip in below or above.
    if (!trio_fits(&t)) { t.r += t.c&1 ? -1 : 1; if (comb.nudges >= 15 || !trio_fits(&t)) return false; }
    trio_place(t);
    return true;
}
static bool turn_trio(void) {
    static const int8_t kicks[][2] = { {0,0}, {1,0}, {-1,0}, {0,-1}, {1,-1}, {-1,-1} };
    for (size_t k = 0; k < SDL_arraysize(kicks); k++) {
        Trio t = comb.now;
        t.turn = (t.turn+1)%6; t.c += kicks[k][0]; t.r += kicks[k][1];
        if (trio_fits(&t)) { trio_place(t); return true; }
    }
    return false;
}
static int comb_colours(void) { return comb.level < 4 ? 4 : comb.level < 8 ? 5 : POLLEN; }
static Trio draw_trio(void) {
    double q = comb_chance();
    Trio t = { .shape = q < .5 ? 0 : q < .8 ? 1 : 2, .c = COMB_W/2, .r = 1 };
    for (int i = 0; i < 3; i++) t.col[i] = (uint8_t)(1+(int)(comb_chance()*comb_colours()));
    if (++comb.count%12 == 0) t.col[0] = ROYAL;
    return t;
}
static void save_comb(void) {
    FILE *f = persist_hi ? data_file("comb", "w") : NULL;
    if (f) { fprintf(f, "%d\n", comb.hi); fclose(f); }
}
static void load_comb(void) {
    FILE *f = data_file("comb", "r");
    if (f) { if (fscanf(f, "%d", &comb.hi) != 1 || comb.hi < 0) comb.hi = 0; fclose(f); }
}
static void comb_over(void) {
    comb.state = OVER; comb.time = 0;
    comb.record = comb.score > comb.hi;
    if (comb.record) { comb.hi = comb.score; save_comb(); }
    sfx_drain();
}
static void next_trio(void) {
    comb.now = comb.next; comb.next = draw_trio();
    comb.fall = comb.rest = comb.drop = 0; comb.nudges = comb.chain = 0;
    if (!trio_fits(&comb.now)) comb_over();
}
static void start_comb(void) {
    int hi = comb.hi;
    bool was[PAD_COUNT];
    memcpy(was, comb.was, sizeof was);
    unsigned seed = comb.seed+(unsigned)SDL_GetPerformanceCounter();
    memset(&comb, 0, sizeof comb);
    memcpy(comb.was, was, sizeof was);
    comb.hi = hi; comb.seed = seed;
    comb.state = PLAYING; comb.level = 1;
    comb.next = draw_trio();
    next_trio();
}
static void comb_title(void) { comb.state = ATTRACT; comb.time = 0; }

// How many of one colour hang together at a place; marks them in seen.
static int comb_group(int c, int r, int colour, bool seen[COMB_H][COMB_W]) {
    if (c < 0 || c >= COMB_W || r < 0 || r >= COMB_H || seen[r][c] || comb.cell[r][c] != colour) return 0;
    int n = 1;
    seen[r][c] = true;
    for (int d = 0; d < 6; d++) { int u, v; comb_beside(c, r, d, &u, &v); n += comb_group(u, v, colour, seen); }
    return n;
}
// Puts the three cells into their columns, the lowest first. False if one finds no room.
static bool pour_trio(const Trio *t) {
    int order[3] = { 0, 1, 2 }, c[3], r[3];
    for (int i = 0; i < 3; i++) trio_cell(t, i, &c[i], &r[i]);
    for (int i = 0; i < 2; i++) for (int k = 0; k < 2-i; k++) if (r[order[k]] < r[order[k+1]]) { int q = order[k]; order[k] = order[k+1]; order[k+1] = q; }
    for (int i = 0; i < 3; i++) {
        int k = order[i], y = COMB_H-1;
        while (y >= 0 && comb.cell[y][c[k]]) y--;
        if (y < 0) return false;
        comb.cell[y][c[k]] = t->col[k];
        comb.off[y][c[k]] = SDL_max(0, y-r[k]);
    }
    return true;
}
// Jelly takes on whatever colour helps most where it lies.
static void melt_jelly(void) {
    for (int r = 0; r < COMB_H; r++) for (int c = 0; c < COMB_W; c++) if (comb.cell[r][c] == ROYAL) {
        int most = 0, best = 1;
        for (int k = 1; k <= comb_colours(); k++) {
            bool seen[COMB_H][COMB_W] = { { false } };
            comb.cell[r][c] = (uint8_t)k;
            int n = comb_group(c, r, k, seen);
            if (n > most) { most = n; best = k; }
        }
        comb.cell[r][c] = (uint8_t)best;
    }
}
static int find_ripe(void) {
    int all = 0;
    memset(comb.ripe, 0, sizeof comb.ripe);
    melt_jelly();
    for (int r = 0; r < COMB_H; r++) for (int c = 0; c < COMB_W; c++) if (comb.cell[r][c] && !comb.ripe[r][c]) {
        bool seen[COMB_H][COMB_W] = { { false } };
        int n = comb_group(c, r, comb.cell[r][c], seen);
        if (n < TOUCH) continue;
        all += n;
        for (int v = 0; v < COMB_H; v++) for (int u = 0; u < COMB_W; u++) comb.ripe[v][u] |= seen[v][u];
    }
    return all;
}
static void take_honey(void) {
    int n = 0;
    for (int c = 0; c < COMB_W; c++) {
        int to = COMB_H-1;
        for (int r = COMB_H-1; r >= 0; r--) {
            uint8_t k = comb.cell[r][c];
            comb.cell[r][c] = 0;
            if (comb.ripe[r][c]) { n++; continue; }
            if (!k) continue;
            comb.cell[to][c] = k; comb.off[to][c] = to-r; to--;
        }
    }
    memset(comb.ripe, 0, sizeof comb.ripe);
    comb.score = SDL_min(9999999, comb.score+(n*10+(n-TOUCH)*15)*comb.chain*comb.level);
    comb.honey += n; comb.pour = .5;
    int level = SDL_min(20, 1+comb.honey/JAR);
    if (level > comb.level) { snprintf(comb.msg, sizeof comb.msg, "JAR %d IS FULL", level-1); comb.msg_t = 1.8; sfx_start(); }
    else if (comb.chain > 1) { snprintf(comb.msg, sizeof comb.msg, "CHAIN x%d", comb.chain); comb.msg_t = 1.2; }
    comb.level = level;
}
static void check_comb(void) {
    comb.slide = 0;
    if (find_ripe()) { comb.chain++; comb.ripe_t = RIPE_TIME; if (comb.chain > 1) sfx_bank(); else sfx_target(); }
    else next_trio();
}
static void land_trio(void) {
    comb.drop = comb.fall = 0; comb.slide = 6;
    if (!pour_trio(&comb.now)) { comb_over(); return; }
    sfx_nudge();
}
static double comb_pace(int level) { return fmax(.075, .62*pow(.87, level-1)); }       // seconds per row
static bool trio_lands(void) { Trio t = comb.now; t.r++; return !trio_fits(&t); }
static void comb_step(double dt) {
    comb.time += dt;
    comb.msg_t = fmax(0, comb.msg_t-dt); comb.pour = fmax(0, comb.pour-dt);
    if (comb.state != PLAYING) return;
    if (comb.ripe_t > 0) { if ((comb.ripe_t -= dt) <= 0) { take_honey(); comb.slide = 6; } return; }
    if (comb.slide > 0) {
        bool moving = false;
        comb.slide += 70*dt;
        for (int r = 0; r < COMB_H; r++) for (int c = 0; c < COMB_W; c++) if (comb.off[r][c] > 0) {
            comb.off[r][c] = fmax(0, comb.off[r][c]-comb.slide*dt);
            moving |= comb.off[r][c] > 0;
        }
        if (!moving) check_comb();
        return;
    }
    if (comb.drop > 0) {
        comb.drop += 300*dt;
        for (comb.fall += comb.drop*dt; comb.fall >= 1 && !trio_lands(); comb.fall--) { comb.now.r++; comb.score = SDL_min(9999999, comb.score+1); }
        if (trio_lands()) land_trio();
        return;
    }
    if (trio_lands()) { comb.fall = 0; if ((comb.rest += dt) > COMB_REST) land_trio(); return; }
    double row = comb_pace(comb.level);
    for (comb.fall += dt; comb.fall >= row && !trio_lands(); comb.fall -= row) comb.now.r++;
}
// Buttons as held right now; paused while the menu is open or counting down.
static void comb_input(const bool *b, bool paused, double dt) {
    bool hit[PAD_COUNT];
    for (int i = 0; i < PAD_COUNT; i++) { hit[i] = b[i] && !comb.was[i] && !paused; comb.was[i] = b[i]; }
    if (paused) return;
    if (comb.state != PLAYING) {
        comb.time += dt;
        if (hit[PAD_START] && (comb.state == ATTRACT || comb.time > 1)) { start_comb(); sfx_start(); }
        return;
    }
    if (comb.ripe_t <= 0 && comb.slide <= 0 && comb.drop <= 0) {
        int dir = b[PAD_RIGHT]-b[PAD_LEFT];
        if (dir && (hit[PAD_LEFT] || hit[PAD_RIGHT])) { comb.shift = -COMB_WAIT; if (move_trio(dir)) sfx_tick(); }
        else if (dir) for (comb.shift += dt; comb.shift > 0; comb.shift -= COMB_REPEAT) move_trio(dir);
        if (hit[PAD_START] && turn_trio()) sfx_flip();
        if (hit[PAD_LAUNCH]) { comb.drop = 32; comb.fall = 0; }
    }
    comb_step(dt);
}
// Finds a good place for the trio and puts it above it. For the self test and the menu.
static void comb_robot(void) {
    Trio best = comb.now;
    double most = -1e9;
    uint8_t keep[COMB_H][COMB_W];
    memcpy(keep, comb.cell, sizeof keep);
    for (int turn = 0; turn < 6; turn++) for (int c = 0; c < COMB_W; c++) {
        Trio t = comb.now;
        t.turn = turn; t.c = c; t.r = 1;
        if (!trio_fits(&t)) continue;
        double gain = 0;
        if (!pour_trio(&t)) gain = -1e6;
        melt_jelly();
        bool seen[COMB_H][COMB_W] = { { false } };
        for (int r = 0; r < COMB_H; r++) for (int u = 0; u < COMB_W; u++) if (comb.cell[r][u] && !seen[r][u]) {
            int n = comb_group(u, r, comb.cell[r][u], seen);
            gain += n >= TOUCH ? 14*n : n*n;
        }
        for (int u = 0; u < COMB_W; u++) { int tall = 0; for (int r = 0; r < COMB_H; r++) tall += comb.cell[r][u] != 0; gain -= tall*tall*.35; }
        memcpy(comb.cell, keep, sizeof keep);
        if (gain > most) { most = gain; best = t; }
    }
    memset(comb.off, 0, sizeof comb.off);
    comb.now = best;
}
// Lands the trio and lets everything ripen at once.
static void comb_settle(void) {
    land_trio();
    while (comb.state == PLAYING && (comb.slide > 0 || comb.ripe_t > 0)) comb_step(.02);
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static const uint8_t pollen[ROYAL+1][3] = {              // face, light, dark
    { SHADE, SHADE, SHADE }, { YELLOW, WHITE, ORANGE }, { PINK, WHITE, PURPLE }, { SKY1, SKY3, BLUE }, { LIME, CREAM, GRASS1 },
    { PURPLE, PINK, NAVY }, { RED, SALMON, SHADE }, { WHITE, WHITE, STONE } };
static void hexagon(int x, int y, int r, int c) {
    int h = (int)lround(r*.866);
    for (int v = -h; v <= h; v++) { int half = (int)lround(r-abs(v)*r*.5/h); box(x-half, y+v, x+half+1, y+v+1, c); }
}
static void put_pollen(int x, int y, int r, int kind) {
    hexagon(x, y, r, pollen[kind][2]);
    hexagon(x, y-1, r-1, pollen[kind][1]);
    hexagon(x, y, r-2, pollen[kind][0]);
    if (r < 10) return;
    // Each kind has its own blossom, so that nobody has to tell them by colour alone.
    int c = pollen[kind][2], n = kind == ROYAL ? 0 : kind+1;
    for (int i = 0; i < n; i++) { double a = i*2*M_PI/n-M_PI/2; int u = x+(int)lround(cos(a)*5), v = y+(int)lround(sin(a)*5); box(u-1, v-1, u+2, v+2, c); }
    if (kind == ROYAL) for (int i = 0; i < 6; i++) { int k = 1+((int)(comb.time*8)+i)%6; double a = i*M_PI/3; int u = x+(int)lround(cos(a)*6), v = y+(int)lround(sin(a)*6); box(u-2, v-2, u+2, v+2, pollen[k][0]); }
    box(x-1, y-1, x+2, y+2, pollen[kind][1]);
}
static int hex_x(int c) { return COMB_X+c*HEX_X; }
static double hex_y(int c, double r) { return COMB_Y+r*HEX_Y+(c&1 ? HEX_Y/2 : 0); }
static void put_bee(int x, int y, double t) {
    int beat = (int)(t*24)%2;
    for (int k = -1; k <= 1; k += 2) for (int v = -4; v <= 4; v++) for (int u = -6; u <= 6; u++)
        if (u*u/36.0+v*v/16.0 <= 1) rdot(x+k*7+u, y-7-beat*3+v+(k*u < 0 ? 1 : 0), u*u/36.0+v*v/16.0 > .6 ? WHITE : SKY3);
    for (int v = -6; v <= 6; v++) for (int u = -10; u <= 10; u++) {
        double d = u*u/100.0+v*v/36.0;
        if (d <= 1) rdot(x+u, y+v, d > .78 ? BLACK : (u+12)/4%2 ? TAR : YELLOW);
    }
    box(x+4, y-3, x+7, y, WHITE); box(x+5, y-2, x+7, y, BLACK);
    rdot(x+8, y-6, BLACK); rdot(x+9, y-8, BLACK); rdot(x+10, y-9, BLACK);
}
static void put_meadow(double t) {
    for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) rb[y][x] = (uint8_t)(y > 486 ? GRASS1 : (x*3+y*5)%37 == 0 ? SKY2 : SKY3);
    box(0, 486, RW, 488, PINEGREEN);
    for (int i = 0; i < 17; i++) {
        int x = 7+i*14, y = 498+(int)(noise((unsigned)i+40)%7)+(int)lround(sin(t*2+i)), k = 1+i%6;
        box(x, y, x+1, RH, PINEGREEN);
        for (int d = 0; d < 4; d++) box(x-1+(d == 0)*3-(d == 1)*3, y-1+(d == 2)*3-(d == 3)*3, x+2+(d == 0)*3-(d == 1)*3, y+2+(d == 2)*3-(d == 3)*3, pollen[k][0]);
        box(x-1, y-1, x+2, y+2, k == 1 ? BROWN : YELLOW);
    }
}
static void put_jar(int x, int y, double full) {
    box(x, y, x+22, y+4, BROWN); box(x+1, y+4, x+21, y+6, STONE);
    box(x-2, y+6, x+24, y+36, STONE); box(x-1, y+7, x+23, y+35, SKY3);
    int top = y+35-(int)lround(27*full);
    box(x-1, top, x+23, y+35, ORANGE); box(x-1, top, x+23, SDL_min(top+2, y+35), YELLOW);
    box(x+2, y+10, x+4, y+30, WHITE);
}
static void paint_comb(void) {
    char s[32];
    clip0 = 0; clip1 = RH;
    put_meadow(comb.time);
    if (comb.state == ATTRACT) {
        for (int i = 0; i < 6; i++) {
            double t = fmod(comb.time*(16+i*3)+i*97, RH+60)-30;
            put_pollen(22+i*39, (int)t, 14, 1+i);
        }
        box(0, 108, RW, 218, SHADE); box(0, 108, RW, 111, ORANGE); box(0, 215, RW, 218, ORANGE);
        static const char *const name = "COMB";
        for (int k = 0; name[k]; k++) for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++)
            if (glyph(name[k])[j*3+i] == '1') { int col = k*4+i; put_pollen(15+col*15, 129+j*17, 9, k == 0 ? 1 : k == 1 ? 2 : k == 2 ? 3 : 4); }
        put_bee(RW/2+(int)(70*sin(comb.time*.9)), 262+(int)(12*sin(comb.time*2.3)), comb.time);
        box(24, 306, 216, 442, SHADE); box(26, 308, 214, 440, BLACK);
        snprintf(s, sizeof s, "BEST %d", comb.hi);
        rtext_c(s, RW/2, 318, 1, YELLOW);
        if (fmod(comb.time, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 336, 2, WHITE);
        rtext_c("JOIN 4 OF A COLOUR", RW/2, 366, 1, YELLOW);
        rtext_c("FLIPPERS MOVE", RW/2, 386, 1, STONE);
        rtext_c("START TURNS", RW/2, 402, 1, STONE);
        rtext_c("RED DROPS", RW/2, 418, 1, STONE);
        return;
    }
    // The comb: a frame of wax with empty cells.
    box(3, 84, RW-3, 484, BROWN); box(5, 86, RW-5, 482, ORANGE);
    for (int r = 0; r < COMB_H; r++) for (int c = 0; c < COMB_W; c++) { hexagon(hex_x(c), (int)hex_y(c, r), 15, BROWN); hexagon(hex_x(c), (int)hex_y(c, r), 13, SHADE); }
    clip0 = 86; clip1 = 482;
    bool over = comb.state == OVER, flying = !over && comb.slide <= 0 && comb.ripe_t <= 0;
    for (int r = 0; r < COMB_H; r++) for (int c = 0; c < COMB_W; c++) if (comb.cell[r][c]) {
        int x = hex_x(c), y = (int)lround(hex_y(c, r-comb.off[r][c]));
        if (!comb.ripe[r][c]) { put_pollen(x, y, 15, comb.cell[r][c]); continue; }
        // Honey fills the cell from below and shines.
        double u = 1-comb.ripe_t/RIPE_TIME;
        put_pollen(x, y, 15, comb.cell[r][c]);
        for (int v = -12; v <= 12; v++) if (v > 12-u*36) { int half = (int)(13-abs(v)*.5); box(x-half, y+v, x+half+1, y+v+1, v < 14-u*36 ? WHITE : v < -4 ? YELLOW : ORANGE); }
    }
    if (flying) {
        // Rings show where the three cells will come to rest.
        uint8_t keep[COMB_H][COMB_W];
        memcpy(keep, comb.cell, sizeof keep);
        if (pour_trio(&comb.now)) for (int r = 0; r < COMB_H; r++) for (int c = 0; c < COMB_W; c++) if (comb.cell[r][c] != keep[r][c]) {
            hexagon(hex_x(c), (int)hex_y(c, r), 13, pollen[comb.cell[r][c]][0]); hexagon(hex_x(c), (int)hex_y(c, r), 11, SHADE);
            comb.off[r][c] = 0;
        }
        memcpy(comb.cell, keep, sizeof keep);
        double part = comb.drop > 0 ? comb.fall : 0;
        int high = RH;
        for (int i = 0; i < 3; i++) { int c, r; trio_cell(&comb.now, i, &c, &r); int y = (int)lround(hex_y(c, r+part)); high = SDL_min(high, y); put_pollen(hex_x(c), y, 15, comb.now.col[i]); }
        if (comb.drop <= 0) put_bee(hex_x(comb.now.c), high-19, comb.time);
    }
    clip0 = 0; clip1 = RH;
    box(0, 0, RW, 80, BLACK); box(0, 79, RW, 80, ORANGE);
    rtext("SCORE", 8, 7, 1, YELLOW);
    snprintf(s, sizeof s, "%d", comb.score);
    rtext(s, 8, 20, 3, WHITE);
    snprintf(s, sizeof s, "BEST %d", SDL_max(comb.hi, comb.score));
    rtext(s, 8, 62, 1, STONE);
    rtext_c("NEXT", 152, 7, 1, YELLOW);
    for (int i = 0; i < 3; i++) {
        int c, r;
        Trio t = comb.next; t.c = 4; t.r = 4;
        trio_cell(&t, i, &c, &r);
        put_pollen(152+(c-4)*14, 44+(r-4)*16+(c&1 ? 8 : 0), 9, t.col[i]);
    }
    snprintf(s, sizeof s, "JAR %d", comb.level);
    rtext_c(s, 208, 7, 1, YELLOW);
    put_jar(192, 24, comb.level == 20 ? 1 : comb.honey%JAR/(double)JAR);
    if (comb.state == PLAYING && comb.msg_t > 0) { int w = rtext_w(comb.msg, 2); box(RW/2-w/2-6, 487, RW/2+w/2+6, 509, BLACK); rtext_c(comb.msg, RW/2, 491, 2, YELLOW); }
    if (over) {
        box(40, 210, 200, 330, YELLOW); box(42, 212, 198, 328, BLACK);
        rtext_c("GAME OVER", RW/2, 226, 2, SALMON);
        snprintf(s, sizeof s, "%d", comb.score);
        rtext_c(s, RW/2, 252, 3, WHITE);
        if (comb.record) rtext_c("NEW BEST", RW/2, 286, 1, LIME);
        if (comb.time > 1 && fmod(comb.time, 1.2) < .8) rtext_c("PRESS START", RW/2, 304, 2, YELLOW);
    }
}
