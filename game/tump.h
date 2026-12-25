// TUMP, the eighth game: a mole wants to touch the moon. It digs for copper and crystal, makes
// better claws at its workshop, fetches three stars from the deep and then heaps up a hill to
// the moon, all before sunrise. Drawn with the fat pixels and the palette of racer.h.
//   left, right         walk, up single steps by itself     both for a second: settings menu
//   LAUNCH              dig down, or to the side while a flipper is held
//   START               up: digs through the ceiling, else heaps earth under the mole;
//                       with a flipper held over a gap it builds a bridge
// The ground is a grid; row 0 is the top of the sky, GRASS the first row of earth.
enum { TUMP_W = 32, TUMP_H = 78, GRASS = 30, STONE_AT = GRASS+12, DEEP_AT = GRASS+27, ROCK_AT = TUMP_H-2, TILE = 15,
       TUMP_TOP = 40, TUMP_LOW = 470, SHOP = 16, NEED = 6, STARS = 3, BUGS = 9, HEARTS = 5, SAFE_FALL = 6 };
enum { AIR, EARTH, STONES, DEEP, HEAP, COPPER, CRYSTAL, STAR, SHROOM, EMBER, ROCK };
#define NIGHT_TIME 480.0
#define WALK_TIME .13          // seconds for a step, and for a rise on fresh earth
#define RISE_TIME .17
typedef struct { bool on; int c, r, dir; double t; } Bug;
static struct {
    int state, score, hi, night, hearts, claws, soil, copper, crystal, stars, c, r, face, fallen, moon_c, moon_r, dig_c, dig_r, dir_c, dir_r;
    double time, clock, left, t, span, dig, safe, burn, msg_t, won, cam_x, cam_y, owl_x, owl_wait, clack;
    int owl_r, owl_dir;
    bool heaping, was[PAD_COUNT], record, owl;
    uint8_t cell[TUMP_H][TUMP_W], seen[TUMP_H][TUMP_W];
    Bug bug[BUGS];
    struct { double x, y, vx, vy, t; int c; } bit[24];
    int next_bit;
    unsigned seed;
    char msg[26];
} tump;

static double tump_chance(void) { return noise(++tump.seed)%1000/1000.0; }
static int tump_pick(int from, int to) { return from+(int)(tump_chance()*(to-from+1)); }
static void tump_say(const char *s) { snprintf(tump.msg, sizeof tump.msg, "%s", s); tump.msg_t = 2.2; }
static void save_tump(void) {
    FILE *f = persist_hi ? data_file("tump", "w") : NULL;
    if (f) { fprintf(f, "%d\n", tump.hi); fclose(f); }
}
static void load_tump(void) {
    FILE *f = data_file("tump", "r");
    if (f) { if (fscanf(f, "%d", &tump.hi) != 1 || tump.hi < 0) tump.hi = 0; fclose(f); }
}
static int tump_at(int c, int r) { return c < 0 || c >= TUMP_W || r >= TUMP_H ? ROCK : r < 0 ? AIR : tump.cell[r][c]; }
static bool tump_solid(int c, int r) { int k = tump_at(c, r); return k != AIR && k != SHROOM && k != STAR; }
// Seconds to dig something, or a negative number for what these claws cannot dig.
static double dig_time(int kind, int claws) {
    switch (kind) {
    case EARTH: case HEAP: return .17-.03*claws;
    case COPPER: return .3-.05*claws;
    case STONES: case CRYSTAL: return claws < 1 ? -1 : .36-.07*claws;
    case DEEP: return claws < 2 ? -2 : .26;
    }
    return -3;
}
static void tump_scatter(int kind, int many, int from, int to, int inside) {
    for (int tries = 0; many > 0 && tries < 4000; tries++) {
        int c = tump_pick(1, TUMP_W-2), r = tump_pick(from, to);
        // Little veins of two or three.
        for (int k = tump_pick(2, 3); k > 0 && many > 0; k--) {
            if (c > 0 && c < TUMP_W-1 && r >= from && r <= to && tump.cell[r][c] == inside) { tump.cell[r][c] = (uint8_t)kind; many--; }
            if (tump_chance() < .5) c += tump_chance() < .5 ? -1 : 1; else r++;
        }
    }
}
static void new_ground(void) {
    memset(tump.cell, AIR, sizeof tump.cell); memset(tump.seen, 0, sizeof tump.seen);
    memset(tump.bug, 0, sizeof tump.bug); memset(tump.bit, 0, sizeof tump.bit);
    for (int r = GRASS; r < TUMP_H; r++) for (int c = 0; c < TUMP_W; c++) {
        int wave = (int)lround(1.5*sin(c*.7+tump.night)+tump_chance());
        tump.cell[r][c] = r >= ROCK_AT ? ROCK : r+wave >= DEEP_AT ? DEEP : r+wave >= STONE_AT ? STONES : EARTH;
    }
    // Caves, with beetles and mushrooms on their floors.
    int bugs = 0, most = SDL_min(BUGS, 4+tump.night);
    for (int i = 0; i < 9; i++) {
        int c = tump_pick(4, TUMP_W-5), r = STONE_AT+1+i*3+tump_pick(0, 1), wide = tump_pick(2, 4);
        for (int v = -1; v <= 1; v++) for (int u = -wide; u <= wide; u++) if (c+u > 0 && c+u < TUMP_W-1 && (!v || abs(u) < wide) && r+v < ROCK_AT-1) tump.cell[r+v][c+u] = AIR;
        if (bugs < most && r+1 < ROCK_AT-1) tump.bug[bugs++] = (Bug){ .on = true, .c = c, .r = r+1, .dir = i%2 ? 1 : -1 };
        if (i%2 == 0 && tump_solid(c+wide-1, r+2)) tump.cell[r+1][c+wide-1] = SHROOM;
    }
    tump_scatter(COPPER, 18, GRASS+3, STONE_AT-2, EARTH);
    tump_scatter(CRYSTAL, 18, STONE_AT+2, DEEP_AT-3, STONES);
    tump_scatter(EMBER, 5+3*SDL_min(tump.night, 5), STONE_AT+4, ROCK_AT-2, DEEP);
    for (int i = 0; i < STARS; i++) {
        int c = 3+i*10+tump_pick(0, 5), r = DEEP_AT+4+tump_pick(0, ROCK_AT-DEEP_AT-7);
        for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) if (tump.cell[r+v][c+u] == EMBER || tump.cell[r+v][c+u] == AIR) tump.cell[r+v][c+u] = DEEP;
        tump.cell[r][c] = STAR;
    }
    tump.c = SHOP-3; tump.r = GRASS-1; tump.t = tump.dig = 0; tump.fallen = 0; tump.face = 1; tump.heaping = false;
    tump.moon_c = 22+tump_pick(0, 5); tump.moon_r = SDL_max(4, 12-2*tump.night);
    tump.claws = tump.copper = tump.crystal = tump.stars = 0;
    tump.soil = 10; tump.safe = tump.won = 0; tump.owl = false; tump.owl_wait = 6;
    tump.left = NIGHT_TIME-30*SDL_min(tump.night-1, 5);
    tump.cam_x = (tump.c+.5)*TILE-RW/2; tump.cam_y = tump.r*TILE-(TUMP_LOW-TUMP_TOP)/2;
}
static void start_tump(void) {
    int hi = tump.hi;
    unsigned seed = tump.seed+(unsigned)SDL_GetPerformanceCounter();
    bool was[PAD_COUNT];
    memcpy(was, tump.was, sizeof was);
    memset(&tump, 0, sizeof tump);
    memcpy(tump.was, was, sizeof was);
    tump.hi = hi; tump.seed = seed;
    tump.state = PLAYING; tump.hearts = HEARTS; tump.night = 1;
    new_ground();
    tump_say("HOLD RED TO DIG");
}
static void tump_title(void) { tump.state = ATTRACT; tump.time = 0; }
static void tump_over(void) {
    tump.state = OVER; tump.time = 0;
    tump.record = tump.score > tump.hi;
    if (tump.record) { tump.hi = tump.score; save_tump(); }
    sfx_drain();
}
static void tump_hurt(const char *why) {
    if (tump.safe > 0 || tump.won > 0) return;
    tump.hearts--; tump.safe = 1.8;
    if (tump.hearts <= 0) { tump_over(); return; }
    tump_say(why);
    sfx_sling();
}
static void tump_bits(int c, int r, int colour) {
    for (int i = 0; i < 5; i++) {
        int k = tump.next_bit++%24;
        tump.bit[k].x = c*TILE+3+tump_chance()*9; tump.bit[k].y = r*TILE+3+tump_chance()*9;
        tump.bit[k].vx = (tump_chance()-.5)*90; tump.bit[k].vy = -30-tump_chance()*70; tump.bit[k].t = .45; tump.bit[k].c = colour;
    }
}
static void tump_points(int n) { tump.score = SDL_min(9999999, tump.score+n); }
// What the mole finds where it is now.
static void tump_arrive(void) {
    if (tump.r < 0) return;
    uint8_t *k = &tump.cell[tump.r][tump.c];
    if (*k == STAR) {
        *k = AIR; tump.stars++; tump_points(500);
        tump_say(tump.stars < STARS ? "A STAR!" : "NOW UP TO THE MOON!");
        sfx_bank();
    } else if (*k == SHROOM && tump.hearts < HEARTS) { *k = AIR; tump.hearts++; tump_say("YUM! A HEART"); sfx_target(); }
    // Close by is enough, so that nobody can wall up the workshop.
    if (abs(tump.r-GRASS+1) <= 3 && abs(tump.c-SHOP) <= 2) {
        if (tump.claws == 0 && tump.copper >= NEED) { tump.claws = 1; tump.copper -= NEED; tump_points(200); tump_say("COPPER CLAWS!"); sfx_start(); }
        if (tump.claws == 1 && tump.crystal >= NEED) { tump.claws = 2; tump.crystal -= NEED; tump_points(300); tump_say("CRYSTAL CLAWS!"); sfx_start(); }
    }
    if (hypot(tump.c-tump.moon_c, tump.r-tump.moon_r) < 3.2) {
        if (tump.stars < STARS) { if (tump.msg_t <= 0) tump_say("BRING THREE STARS"); return; }
        tump.won = 5; tump_points(1000*tump.night+(int)tump.left*5); tump.msg_t = 0;
        sfx_bank();
    }
}
static void tump_go(int dc, int dr, double span) { tump.dir_c = dc; tump.dir_r = dr; tump.t = tump.span = span; tump.dig = 0; if (dc) tump.face = dc; }
// Works on one cell; true while there is something to do.
static bool tump_dig(int c, int r, double dt) {
    int kind = tump_at(c, r);
    double need = dig_time(kind, tump.claws);
    for (int i = 0; i < BUGS; i++) if (tump.bug[i].on && tump.bug[i].c == c && tump.bug[i].r == r) { tump.bug[i].on = false; tump_points(50); tump_bits(c, r, LIME); sfx_bumper(); }
    if (!tump_solid(c, r)) return false;
    if (need < 0) {
        if (tump.clack <= 0) { sfx_nudge(); tump.clack = .35; if (need > -3 && tump.msg_t <= 0) tump_say(need < -1 ? "NEEDS CRYSTAL CLAWS" : "NEEDS COPPER CLAWS"); }
        return true;
    }
    if (tump.dig_c != c || tump.dig_r != r) { tump.dig = 0; tump.dig_c = c; tump.dig_r = r; }
    if ((tump.dig += dt) < need) return true;
    tump.dig = 0; tump.cell[r][c] = AIR;
    tump.soil = SDL_min(99, tump.soil+(kind == HEAP ? 1 : 2));       // enough for a hill to the moon
    tump_bits(c, r, kind == COPPER ? ORANGE : kind == CRYSTAL ? CYAN : kind == DEEP ? PURPLE : kind == STONES ? STONE : SAND);
    if (kind == COPPER) { tump.copper++; tump_points(20); sfx_target(); if (tump.copper == NEED && !tump.claws) tump_say("BACK TO THE WORKSHOP"); }
    else if (kind == CRYSTAL) { tump.crystal++; tump_points(40); sfx_target(); if (tump.crystal == NEED && tump.claws < 2) tump_say("BACK TO THE WORKSHOP"); }
    else sfx_tick();
    return true;
}
static void tump_mole(const bool *b, double dt) {
    if (tump.t > 0) {
        if ((tump.t -= dt) > 0) return;
        int c = tump.c, r = tump.r;
        tump.c += tump.dir_c; tump.r += tump.dir_r; tump.t = 0;
        if (tump.heaping) { tump.heaping = false; if (!tump_solid(c, r)) { tump.cell[r][c] = HEAP; tump.soil--; } }
        tump_arrive();
        if (tump.state != PLAYING || tump.won > 0) return;
    }
    int c = tump.c, r = tump.r;
    if (!tump_solid(c, r+1)) {
        tump.fallen++;
        tump_go(0, 1, fmax(.035, .1-.012*tump.fallen));
        return;
    }
    if (tump.fallen) {
        int far = tump.fallen;
        tump.fallen = 0;
        if (far > SAFE_FALL) { tump_hurt("OUCH! TOO HIGH"); if (tump.state != PLAYING) return; }
    }
    if (tump_at(c, r+1) == EMBER) { if ((tump.burn += dt) > .35) { tump.burn = 0; tump_hurt("HOT!"); if (tump.state != PLAYING) return; } } else tump.burn = 0;
    int dir = b[PAD_RIGHT]-b[PAD_LEFT];
    if (dir) tump.face = dir;
    if (b[PAD_LAUNCH]) {
        if (tump_dig(c+dir, dir ? r : r+1, dt)) return;
    } else if (b[PAD_START]) {
        if (dir && !tump_solid(c+dir, r) && !tump_solid(c+dir, r+1) && tump.soil > 0 && tump_at(c+dir, r+1) == AIR && r+1 < TUMP_H) {
            tump.cell[r+1][c+dir] = HEAP; tump.soil--; sfx_nudge();
        } else if (!dir || tump_solid(c+dir, r)) {
            if (r <= 0) return;
            if (tump_solid(c, r-1)) { tump_dig(c, r-1, dt); return; }
            if (tump.soil <= 0) { if (tump.msg_t <= 0) tump_say("DIG FOR MORE EARTH"); return; }
            tump.heaping = true; tump_go(0, -1, RISE_TIME); sfx_tick();
            return;
        }
    } else tump.dig = 0;
    if (!dir || c+dir < 0 || c+dir >= TUMP_W) return;
    if (!tump_solid(c+dir, r)) tump_go(dir, 0, WALK_TIME);
    else if (!tump_solid(c+dir, r-1) && !tump_solid(c, r-1) && r > 0) tump_go(dir, -1, WALK_TIME*1.4);
}
static void tump_others(double dt) {
    for (int i = 0; i < BUGS; i++) if (tump.bug[i].on) {
        Bug *q = &tump.bug[i];
        if (!tump_solid(q->c, q->r+1)) { if ((q->t += dt*9) >= 1) { q->t = 0; q->r++; } continue; }
        if (tump_solid(q->c, q->r)) { q->on = false; continue; }                     // buried
        if (tump_solid(q->c+q->dir, q->r) || !tump_solid(q->c+q->dir, q->r+1)) { if ((q->t += dt*1.6) >= .5) { q->t = 0; q->dir = -q->dir; } }
        else if ((q->t += dt*(1.7+.2*tump.night)) >= 1) { q->t = 0; q->c += q->dir; }
        if (q->c != tump.c || q->r != tump.r) continue;
        // Landing on one squashes it, everything else pinches.
        if (tump.fallen > 1) { q->on = false; tump_points(50); tump_bits(q->c, q->r, LIME); sfx_bumper(); }
        else { tump_hurt("A BEETLE!"); if (tump.state != PLAYING) return; }
    }
    // From the second night on an owl patrols the sky above the first few steps.
    if (tump.owl) {
        tump.owl_x += tump.owl_dir*4.6*dt;
        if (fabs(tump.owl_x-tump.c) < .9 && abs(tump.owl_r-tump.r) < 1) tump_hurt("AN OWL!");
        if (tump.owl_x < -4 || tump.owl_x > TUMP_W+4) { tump.owl = false; tump.owl_wait = 5+tump_chance()*4; }
    } else if (tump.night > 1 && tump.r < GRASS-5 && (tump.owl_wait -= dt) <= 0) {
        tump.owl = true; tump.owl_dir = tump_chance() < .5 ? -1 : 1;
        tump.owl_x = tump.owl_dir > 0 ? -3 : TUMP_W+3; tump.owl_r = SDL_max(1, tump.r-1);
    }
}
static double mole_x(void) { return tump.c+(tump.t > 0 ? tump.dir_c*(1-tump.t/tump.span) : 0); }
static double mole_y(void) { return tump.r+(tump.t > 0 ? tump.dir_r*(1-tump.t/tump.span) : 0); }
static void tump_step(const bool *b, double dt) {
    tump.time += dt; tump.clock += dt;
    tump.msg_t = fmax(0, tump.msg_t-dt); tump.clack = fmax(0, tump.clack-dt);
    for (int i = 0; i < 24; i++) if (tump.bit[i].t > 0) { tump.bit[i].t -= dt; tump.bit[i].vy += 300*dt; tump.bit[i].x += tump.bit[i].vx*dt; tump.bit[i].y += tump.bit[i].vy*dt; }
    if (tump.state != PLAYING) return;
    if (tump.won > 0) {
        if ((tump.won -= dt) > 0) return;
        tump.night++; tump.hearts = SDL_min(HEARTS, tump.hearts+2); new_ground();
        char s[24];
        snprintf(s, sizeof s, "NIGHT %d", tump.night);
        tump_say(s);
        return;
    }
    tump.safe = fmax(0, tump.safe-dt);
    double before = tump.left;
    if ((tump.left -= dt) <= 0) { tump.left = 0; tump_over(); return; }
    if (before > 60 && tump.left <= 60) { tump_say("ONE MINUTE TO SUNRISE"); sfx_target(); }
    tump_mole(b, dt);
    if (tump.state != PLAYING) return;
    tump_others(dt);
    for (int v = -4; v <= 4; v++) for (int u = -4; u <= 4; u++) if (u*u+v*v < 18 && tump_at(tump.c+u, tump.r+v) != ROCK && tump.r+v >= 0) tump.seen[tump.r+v][tump.c+u] = 1;
    double high = TUMP_LOW-TUMP_TOP;
    tump.cam_x += (clampd((mole_x()+.5)*TILE-RW/2, 0, TUMP_W*TILE-RW)-tump.cam_x)*(1-exp(-7*dt));
    tump.cam_y += (clampd((mole_y()+.5)*TILE-high*.48, -20, TUMP_H*TILE-high)-tump.cam_y)*(1-exp(-7*dt));
}
// Buttons as held right now; paused while the menu is open or counting down.
static void tump_input(const bool *b, bool paused, double dt) {
    bool start = b[PAD_START] && !tump.was[PAD_START];
    memcpy(tump.was, b, sizeof tump.was);
    if (paused) return;
    if (tump.state != PLAYING && start && (tump.state == ATTRACT || tump.time > 1)) { start_tump(); sfx_start(); }
    for (double rest = fmin(dt, .25); rest > 1e-9; rest -= 1/60.) tump_step(b, fmin(rest, 1/60.));
}
// Looks for the cheapest way to what is needed next and presses the buttons for its first
// step. For the self test and the picture in the menu.
static void tump_robot(bool *b) {
    static float cost[TUMP_H][TUMP_W];
    static int queue[TUMP_H*TUMP_W];
    static bool in[TUMP_H][TUMP_W];
    memset(b, 0, sizeof(bool)*PAD_COUNT);
    if (tump.state != PLAYING || tump.won > 0) return;
    int size = TUMP_H*TUMP_W, head = 0, tail = 0, count = 0;
    bool home = (tump.claws == 0 && tump.copper >= NEED) || (tump.claws == 1 && tump.crystal >= NEED);
    int want = home ? -1 : tump.claws == 0 ? COPPER : tump.claws == 1 ? CRYSTAL : tump.stars < STARS ? STAR : -2;
    // From every goal outwards to the mole.
    for (int r = 0; r < TUMP_H; r++) for (int c = 0; c < TUMP_W; c++) {
        bool goal = want == -1 ? r == GRASS-1 && c == SHOP : want == -2 ? hypot(c-tump.moon_c, r-tump.moon_r) < 2.9 : tump.cell[r][c] == want;
        cost[r][c] = goal ? 0 : 1e9f; in[r][c] = goal;
        if (goal) { queue[tail++] = r*TUMP_W+c; count++; }
    }
    for (; count > 0; count--) {
        int at = queue[head], c = at%TUMP_W, r = at/TUMP_W;
        head = (head+1)%size; in[r][c] = false;
        int kind = tump.cell[r][c];
        double enter = !tump_solid(c, r) ? 0 : dig_time(kind, tump.claws);
        if (enter < 0) continue;
        for (int i = 0; i < BUGS; i++) if (tump.bug[i].on && abs(tump.bug[i].c-c) < 3 && tump.bug[i].r == r) enter += 2;
        if (tump_at(c, r+1) == EMBER) enter += 9;
        static const int8_t from[4][2] = { {1,0}, {-1,0}, {0,-1}, {0,1} };           // where the mole comes from
        for (int d = 0; d < 4; d++) {
            int u = c+from[d][0], v = r+from[d][1];
            if (u < 0 || u >= TUMP_W || v < 0 || v >= TUMP_H) continue;
            float next = cost[r][c]+(float)(enter+(d == 3 ? RISE_TIME+.05 : d == 2 ? .08 : WALK_TIME+(tump_solid(c, r+1) ? 0 : .12)));
            if (next >= cost[v][u]-1e-4f) continue;
            cost[v][u] = next;
            if (!in[v][u]) { in[v][u] = true; queue[tail%size] = v*TUMP_W+u; tail = (tail+1)%size; count++; }
        }
    }
    // On the way it already thinks of the next step.
    int c = tump.c+(tump.t > 0 ? tump.dir_c : 0), r = tump.r+(tump.t > 0 ? tump.dir_r : 0), best = -1;
    static const int8_t to[4][2] = { {-1,0}, {1,0}, {0,1}, {0,-1} };
    double least = 1e8;
    for (int d = 0; d < 4; d++) {
        int u = c+to[d][0], v = r+to[d][1], kind = tump_at(u, v);
        if (u < 0 || u >= TUMP_W || v < 0 || v >= TUMP_H) continue;
        double dig = tump_solid(u, v) ? dig_time(kind, tump.claws) : 0;
        if (dig < 0) continue;
        double all = cost[v][u]+dig+(d == 3 ? RISE_TIME : d == 2 ? .08 : WALK_TIME)+(tump_at(u, v+1) == EMBER ? 9 : 0);
        if (all < least) { least = all; best = d; }
    }
    if (best < 0) return;
    if (best == 3) { b[tump.soil || tump_solid(c, r-1) ? PAD_START : PAD_LAUNCH] = true; return; }
    if (best == 2) { b[PAD_LAUNCH] = true; return; }
    int dir = best ? 1 : -1;
    b[dir < 0 ? PAD_LEFT : PAD_RIGHT] = true;
    for (int i = 0; i < BUGS; i++) if (tump.bug[i].on && tump.bug[i].r == r && tump.bug[i].c == c+dir) b[PAD_LAUNCH] = true;
    if (tump_solid(c+dir, r)) b[PAD_LAUNCH] = true;
    else if (!tump_solid(c+dir, r+1) && tump.soil > 0 && cost[r+1][c+dir] > cost[r][c+dir]) b[PAD_START] = true;
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static const char *const mole_art[] = {
    "....GGGGG.....",
    "...GGYYYGG....",
    "..GGGYWYGGG...",
    ".GGGGGGGGGGG..",
    ".GGGGGWBGGGGP.",
    ".GGGGGBBGGGPPP",
    ".GGGGGGGGGGGP.",
    ".CCCCCCCCCGG..",
    "CCGGCCGGGGG...",
    "C.GGGGGGGPPP..",
    "..PPGGGGGPPPP.",
    "..PPPGGGGGPP..",
    "...PP...PP....",
};
static void put_mole(double x, double y, int face, int claws, bool work, double t) {
    int hand = claws == 2 ? CYAN : claws == 1 ? ORANGE : PINK, shake = work && (int)(t*20)%2;
    for (int pass = 0; pass < 2; pass++) for (int v = 0; v < 13; v++) for (int u = 0; u < 14; u++) {
        char ch = mole_art[v][u];
        if (ch == '.') continue;
        int px = (int)lround(x)+(face > 0 ? u : 14-u), py = (int)lround(y)+2+v;
        if (ch == 'P' && v > 7 && u > 7) px += shake*2*face;
        if (!pass) { box(px-1, py, px+2, py+1, BLACK); box(px, py-1, px+1, py+2, BLACK); continue; }
        rdot(px, py, ch == 'G' ? GREY : ch == 'Y' ? YELLOW : ch == 'W' ? WHITE : ch == 'B' ? BLACK : ch == 'C' ? RED : v > 7 ? hand : PINK);
    }
}
static void put_star(int x, int y, double r, double turn, int c) {
    for (int v = -(int)r-1; v <= (int)r+1; v++) for (int u = -(int)r-1; u <= (int)r+1; u++) {
        double a = (atan2(v, u)-turn)/(2*M_PI/5), d = hypot(u, v), part = fabs(a-floor(a)-.5)*2;
        if (d <= r*(.45+.55*part)) rdot(x+u, y+v, d < r*.3 && c != DARK ? WHITE : c);
    }
}
// Ground is drawn as one lump: only corners that stand free are round.
static void put_ground(int c, int r, int x, int y, int kind) {
    static const uint8_t look[ROCK+1][3] = {            // face, speck, rim
        { 0, 0, 0 }, { BROWN, SAND, SHADE }, { GREY, STONE, DARK }, { NAVY, PURPLE, BLACK }, { ROOF, SAND, SHADE }, { BROWN, SAND, SHADE },
        { GREY, STONE, DARK }, { 0, 0, 0 }, { 0, 0, 0 }, { SHADE, ORANGE, BLACK }, { TAR, DARK, BLACK } };
    bool up = tump_solid(c, r-1), down = tump_solid(c, r+1), left = tump_solid(c-1, r), right = tump_solid(c+1, r);
    const uint8_t *k = look[kind];
    unsigned n = noise((unsigned)(r*97+c*13+7));
    for (int v = 0; v < TILE; v++) for (int u = 0; u < TILE; u++) {
        int du = u < 5 && !left ? 5-u : u > 9 && !right ? u-9 : 0, dv = v < 5 && !up ? 5-v : v > 9 && !down ? v-9 : 0;
        double d = hypot(du, dv);
        if (du && dv && d > 5.4) continue;
        rdot(x+u, y+v, d >= 4.4 ? k[2] : k[0]);
    }
    for (int i = 0; i < 3; i++) { int u = 3+(int)(n>>(i*5))%9, v = 3+(int)(n>>(i*5+3))%9; box(x+u, y+v, x+u+(i ? 1 : 3), y+v+1, k[1]); }
    if (kind == COPPER) for (int i = 0; i < 3; i++) { int u = x+4+i*3, v = y+4+(int)(n>>i*4)%6; box(u-1, v-1, u+3, v+3, SHADE); box(u-1, v-1, u+2, v+2, ORANGE); rdot(u-1, v-1, CREAM); }
    if (kind == CRYSTAL) for (int i = 0; i < 3; i++) { int u = x+3+i*4, v = y+11-(i == 1)*2; for (int q = 0; q < 7; q++) box(u-(q < 5), v-q, u+1+(q < 5), v-q+1, q > 4 ? WHITE : i == 1 ? CYAN : SKY2); }
    if (kind == EMBER) for (int i = 0; i < 5; i++) { int u = x+2+(int)(n>>i*3)%10, v = y+2+i*2+(int)(n>>i)%2; box(u, v, u+3, v+2, (int)(tump.clock*3+i+c)%2 ? ORANGE : YELLOW); }
    // Heather grows on the old surface.
    if (r == GRASS && !up && kind != HEAP) for (int i = 0; i < 7; i++) { int u = x+i*2+(int)(n>>i)%2, tall = 2+(int)(n>>(i+3))%4; box(u, y-tall, u+1, y+2, PINEGREEN); box(u, y-tall-1, u+1, y-tall+1, i%3 ? PURPLE : PINK); }
}
static void put_sky(int cy, double left, double t) {
    static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    int horizon = TUMP_TOP+GRASS*TILE-cy;
    double dawn = clampd(1-left/120, 0, 1);              // the last two minutes grow light
    for (int y = TUMP_TOP; y < SDL_min(TUMP_LOW, horizon+TILE); y++) for (int x = 0; x < RW; x++) {
        double v = clampd(1-(horizon-y)/330.0, 0, 1)*2+bayer[y&3][x&3]/16.0+dawn*1.6;
        rb[y][x] = (uint8_t)(v < 1.1 ? BLACK : v < 2.3 ? NAVY : v < 3 ? dawn > .2 ? SHADE : HILL : v < 3.6 ? ROOF : ORANGE);
    }
    for (int i = 0; i < 90; i++) {
        int x = (int)(noise((unsigned)i+70)%RW), y = TUMP_TOP+(int)(noise((unsigned)i+300)%440)-cy/2-60;
        if (y < horizon-30 && y < TUMP_LOW && (i+(int)(t*2))%17) rdot(x, y, i%5 ? STONE : WHITE);
    }
    for (int x = 0; x < RW; x++) { double q = x+tump.cam_x*.4; int h = (int)(26+15*sin(q*.021)+8*sin(q*.053+1)); box(x, horizon-h, x+1, SDL_min(TUMP_LOW, horizon+TILE), TAR); }
}
static void put_moon(int x, int y, bool glad, double t) {
    for (int v = -34; v <= 34; v++) for (int u = -34; u <= 34; u++) {
        double d = hypot(u, v);
        if (d < 30) rdot(x+u, y+v, hypot(u-10, v+9) < 6 || hypot(u+13, v+13) < 4 || hypot(u-14, v-13) < 4 ? SAND : d > 27 && u+v > 0 ? SAND : CREAM);
        else if (d < 34 && (u+v+80)%2 == 0) rdot(x+u, y+v, SAND);
    }
    // It sleeps until someone comes with the stars.
    for (int k = -1; k <= 1; k += 2) { if (glad) { box(x+k*9-2, y-4, x+k*9+3, y+3, BROWN); box(x+k*9-1, y-3, x+k*9+1, y-1, WHITE); } else box(x+k*9-4, y, x+k*9+5, y+2, BROWN); }
    for (int u = -6; u <= 6; u++) box(x+u, y+12-(glad ? u*u/8 : u*u/18), x+u+1, y+14-(glad ? u*u/8 : u*u/18), BROWN);
    if (glad) for (int i = 0; i < STARS; i++) { double a = t*1.2+i*2*M_PI/3; put_star(x+(int)(cos(a)*46), y+(int)(sin(a)*46), 8, t, YELLOW); }
}
static void tump_goal(char *s, size_t n) {
    if (tump.claws == 0) { if (tump.copper < NEED) snprintf(s, n, "FIND COPPER %d/%d", tump.copper, NEED); else snprintf(s, n, "GO TO THE WORKSHOP"); }
    else if (tump.claws == 1) { if (tump.crystal < NEED) snprintf(s, n, "FIND CRYSTAL %d/%d", tump.crystal, NEED); else snprintf(s, n, "GO TO THE WORKSHOP"); }
    else if (tump.stars < STARS) snprintf(s, n, "FIND THE STARS %d/%d", tump.stars, STARS);
    else snprintf(s, n, "BUILD UP TO THE MOON");
}
// The direction of whatever is needed next, for the arrow in the panel.
static bool tump_way(double *angle) {
    double near = 1e9, x = 0, y = 0;
    bool home = (tump.claws == 0 && tump.copper >= NEED) || (tump.claws == 1 && tump.crystal >= NEED);
    int want = tump.claws == 0 ? COPPER : tump.claws == 1 ? CRYSTAL : STAR;
    if (home) { x = SHOP-tump.c; y = GRASS-1-tump.r; }
    else if (tump.stars >= STARS) { x = tump.moon_c-tump.c; y = tump.moon_r-tump.r; }
    else for (int r = GRASS; r < TUMP_H; r++) for (int c = 0; c < TUMP_W; c++) if (tump.cell[r][c] == want) {
        double d = hypot(c-tump.c, r-tump.r);
        if (d < near) { near = d; x = c-tump.c; y = r-tump.r; }
    }
    *angle = atan2(y, x);
    return x != 0 || y != 0;
}
static void paint_tump(void) {
    char s[40];
    bool title = tump.state == ATTRACT;
    static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    clip0 = title ? 0 : TUMP_TOP; clip1 = title ? RH : TUMP_LOW;
    if (title) {
        double t = tump.time;
        for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) rb[y][x] = (uint8_t)(y/300.0+bayer[y&3][x&3]/16.0 < 1 ? BLACK : NAVY);
        for (int i = 0; i < 90; i++) rdot((int)(noise((unsigned)i)%RW), (int)(noise((unsigned)i+200)%290), i%5 ? STONE : WHITE);
        put_moon(186, 196, true, t*.4);
        for (int y = 216; y < RH; y++) { double u = (y-216)/80.0; int half = (int)(16+u*62+4*sin(y*.4)); box(76-half, y, 76+half, y+1, y > 290 ? BROWN : ROOF); if (y > 290) box(0, y, RW, y+1, BROWN); }
        for (int i = 0; i < 60; i++) box((int)(noise((unsigned)i+9)%RW), 296+(int)(noise((unsigned)i+44)%210), (int)(noise((unsigned)i+9)%RW)+3, 297+(int)(noise((unsigned)i+44)%210), SAND);
        put_mole(69, 200-fabs(sin(t*4))*5, 1, 2, false, t);
        box(0, 62, RW, 140, BLACK); box(0, 62, RW, 64, YELLOW); box(0, 138, RW, 140, YELLOW);
        rtext_c("TUMP", RW/2+3, 83, 6, ROOF); rtext_c("TUMP", RW/2, 80, 6, CREAM);
        box(16, 312, 224, 462, BLACK);
        snprintf(s, sizeof s, "BEST %d", tump.hi);
        rtext_c(s, RW/2, 320, 1, YELLOW);
        if (fmod(t, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 337, 2, WHITE);
        rtext_c("BRING 3 STARS TO THE MOON", RW/2, 366, 1, CYAN);
        rtext_c("RED DIGS DOWN", RW/2, 388, 1, STONE);
        rtext_c("RED AND A FLIPPER: SIDEWAYS", RW/2, 404, 1, STONE);
        rtext_c("START DIGS AND BUILDS UP", RW/2, 420, 1, STONE);
        rtext_c("START AND A FLIPPER: BRIDGE", RW/2, 436, 1, STONE);
        clip0 = 0; clip1 = RH;
        return;
    }
    int cx = (int)lround(tump.cam_x), cy = (int)lround(tump.cam_y), horizon = TUMP_TOP+GRASS*TILE-cy;
    box(0, TUMP_TOP, RW, TUMP_LOW, TAR);
    if (horizon > TUMP_TOP) {
        put_sky(cy, tump.left, tump.clock);
        put_moon(tump.moon_c*TILE+7-cx, TUMP_TOP+tump.moon_r*TILE+7-cy, tump.won > 0, tump.clock);
    }
    for (int y = SDL_max(TUMP_TOP, horizon); y < TUMP_LOW; y++) for (int x = 0; x < RW; x++) if (((x+cx)*7+(y+cy)*13)%53 == 0) rb[y][x] = DARK;
    // The workshop: a stump with a door, an anvil and a lantern.
    int wx = SHOP*TILE+7-cx, wy = horizon;
    for (int v = 0; v < 25; v++) { int half = 14+(v > 18 ? v-18 : 0); box(wx-half, wy-25+v, wx+half, wy-24+v, v < 4 ? SAND : BROWN); }
    box(wx-6, wy-16, wx+6, wy, SHADE); box(wx-4, wy-14, wx+4, wy, YELLOW); box(wx+18, wy-7, wx+30, wy-4, STONE); box(wx+22, wy-4, wx+26, wy, GREY);
    box(wx-1, wy-34, wx+1, wy-25, STONE); box(wx-4, wy-40, wx+4, wy-32, ORANGE); box(wx-2, wy-38, wx+2, wy-34, CREAM);
    double mx = (mole_x()+.5)*TILE-cx, my = TUMP_TOP+(mole_y()+.5)*TILE-cy;
    for (int r = SDL_max(0, cy/TILE-1); r < TUMP_H && TUMP_TOP+r*TILE-cy < TUMP_LOW; r++) for (int c = SDL_max(0, cx/TILE); c < TUMP_W && c*TILE-cx < RW; c++) {
        int kind = tump.cell[r][c], x = c*TILE-cx, y = TUMP_TOP+r*TILE-cy;
        if (tump_solid(c, r)) put_ground(c, r, x, y, kind);
        else if (kind == SHROOM) { box(x+6, y+8, x+9, y+15, CREAM); for (int v = 0; v < 6; v++) { int half = 2+(v > 1)+(v > 2)*2+(v > 3); box(x+7-half, y+3+v, x+8+half, y+4+v, v == 5 ? SHADE : SALMON); } box(x+4, y+6, x+6, y+7, WHITE); box(x+9, y+5, x+11, y+6, WHITE); }
    }
    // Cracks where it digs.
    if (tump.dig > 0) {
        int x = tump.dig_c*TILE-cx+7, y = TUMP_TOP+tump.dig_r*TILE-cy+7, n = 1+(int)(tump.dig*26);
        for (int i = 0; i < SDL_min(n, 7); i++) rline(x, y, x+cos(i*2.4)*7, y+sin(i*2.4)*7, 1, BLACK);
    }
    for (int i = 0; i < BUGS; i++) if (tump.bug[i].on) {
        const Bug *q = &tump.bug[i];
        bool walks = tump_solid(q->c, q->r+1) && !tump_solid(q->c+q->dir, q->r) && tump_solid(q->c+q->dir, q->r+1);
        int x = (int)((q->c+(walks ? q->t*q->dir : 0))*TILE)-cx+7, y = TUMP_TOP+q->r*TILE-cy+10, step = (int)(tump.clock*8)%2;
        for (int k = -1; k <= 1; k++) box(x+k*4-step, y+3, x+k*4-step+1, y+5, BLACK);
        for (int v = -5; v <= 3; v++) { int half = (int)(7*sqrt(1-(v+1)*(v+1)/24.0)); box(x-half, y+v, x+half+1, y+v+1, v < -3 ? CREAM : GRASS1); }
        box(x, y-5, x+1, y+3, PINEGREEN); box(x+q->dir*7-2, y-2, x+q->dir*7+2, y+2, BLACK); rdot(x+q->dir*8, y-1, RED);
    }
    if (!(tump.safe > 0 && (int)(tump.clock*10)%2)) put_mole(mx-7, my-7, tump.face, tump.claws, tump.dig > 0, tump.clock);
    for (int i = 0; i < 24; i++) if (tump.bit[i].t > 0) { int x = (int)tump.bit[i].x-cx, y = TUMP_TOP+(int)tump.bit[i].y-cy; box(x, y, x+2, y+2, tump.bit[i].c); }
    if (tump.owl) {
        int x = (int)(tump.owl_x*TILE)-cx+7, y = TUMP_TOP+tump.owl_r*TILE-cy+7, up = (int)lround(7*sin(tump.clock*9));
        for (int k = -1; k <= 1; k += 2) for (int q = 0; q < 16; q++) box(x+k*(5+q), y-2-up*q/16, x+k*(5+q)+1, y+5-up*q/16-q/4, q%5 == 4 ? SHADE : BROWN);
        for (int v = -8; v <= 8; v++) { int half = (int)(7*sqrt(1-v*v/70.0)); box(x-half, y+v, x+half+1, y+v+1, v > 2 ? SAND : BROWN); }
        for (int k = -1; k <= 1; k += 2) { box(x+k*3-2, y-5, x+k*3+3, y, YELLOW); box(x+k*3, y-4, x+k*3+1, y-1, BLACK); }
        // Its eyes show at the edge before it is there.
        int e = x < 0 ? 4 : x > RW ? RW-14 : -1;
        if (e >= 0 && (int)(tump.clock*8)%2) { box(e, y-3, e+4, y+1, YELLOW); box(e+6, y-3, e+10, y+1, YELLOW); }
    }
    // Darkness below the ground, except around the lamp and, dimly, where the mole has been.
    if (tump.won <= 0) for (int y = SDL_max(TUMP_TOP, horizon+TILE); y < TUMP_LOW; y++) for (int x = 0; x < RW; x++) {
        int c = (x+cx)/TILE, r = (y-TUMP_TOP+cy)/TILE;
        double d = hypot(x-mx, y-my), depth = clampd((y-horizon-TILE)/60.0, 0, 1);
        double light = fmax(clampd((86-d)/26, 0, 1), c < TUMP_W && r < TUMP_H && tump.seen[r][c] ? .42 : .0);
        light = fmax(light, 1-depth);
        if (bayer[y&3][x&3] >= 16*light) rb[y][x] = BLACK;
    }
    // Finds glitter through the dark, stars shine from afar.
    for (int r = SDL_max(0, cy/TILE); r < TUMP_H && TUMP_TOP+r*TILE-cy < TUMP_LOW; r++) for (int c = cx/TILE; c < TUMP_W && c*TILE-cx < RW; c++) {
        int kind = tump.cell[r][c], x = c*TILE-cx+7, y = TUMP_TOP+r*TILE-cy+7;
        if (kind == STAR) put_star(x, y, 7+sin(tump.clock*4), tump.clock*.7, YELLOW);
        if ((kind == COPPER || kind == CRYSTAL) && ((int)(tump.clock*3)+c*3+r)%4 == 0) { int k = kind == COPPER ? ORANGE : CYAN; box(x-2, y, x+3, y+1, k); box(x, y-2, x+1, y+3, k); rdot(x, y, WHITE); }
        if (kind == EMBER && ((int)(tump.clock*2)+c+r)%3 == 0) box(x-1, y-1, x+1, y+1, RED);
    }
    clip0 = 0; clip1 = RH;
    box(0, 0, RW, TUMP_TOP-1, BLACK); box(0, TUMP_TOP-1, RW, TUMP_TOP, YELLOW);
    rtext("SCORE", 6, 4, 1, YELLOW);
    snprintf(s, sizeof s, "%d", tump.score);
    rtext(s, 6, 17, 2, WHITE);
    rtext("SUNRISE", 84, 4, 1, YELLOW);
    snprintf(s, sizeof s, "%d:%02d", (int)tump.left/60, (int)tump.left%60);
    rtext(s, 84, 17, 2, tump.left < 60 && (int)(tump.clock*3)%2 ? SALMON : WHITE);
    for (int i = 0; i < HEARTS; i++) { int x = 144+i*14, y = 7, k = i < tump.hearts ? RED : DARK; box(x+1, y, x+4, y+1, k); box(x+6, y, x+9, y+1, k); box(x, y+1, x+10, y+4, k); for (int v = 0; v < 5; v++) box(x+v, y+4+v, x+10-v, y+5+v, k); }
    for (int i = 0; i < STARS; i++) put_star(150+i*20, 29, 7, -M_PI/2, i < tump.stars ? YELLOW : DARK);
    box(0, TUMP_LOW, RW, RH, BLACK); box(0, TUMP_LOW, RW, TUMP_LOW+1, YELLOW);
    tump_goal(s, sizeof s);
    rtext(s, 8, TUMP_LOW+8, 1, CREAM);
    snprintf(s, sizeof s, "EARTH %d", tump.soil);
    rtext(s, 8, TUMP_LOW+26, 1, tump.soil ? SAND : SALMON);
    static const char *const kind[3] = { "BARE CLAWS", "COPPER CLAWS", "CRYSTAL CLAWS" };
    static const uint8_t tint[3] = { PINK, ORANGE, CYAN };
    rtext(kind[tump.claws], 84, TUMP_LOW+26, 1, tint[tump.claws]);
    double a;
    if (tump_way(&a)) {
        int x = 215, y = TUMP_LOW+21;
        for (int i = 0; i < 200; i++) { double k = i*M_PI/100; rdot(x+(int)lround(cos(k)*16), y+(int)lround(sin(k)*16), GREY); }
        rline(x-cos(a)*9, y-sin(a)*9, x+cos(a)*9, y+sin(a)*9, 3, YELLOW);
        for (int k = -1; k <= 1; k += 2) rline(x+cos(a)*11, y+sin(a)*11, x+cos(a+k*2.5)*8+cos(a)*8, y+sin(a+k*2.5)*8+sin(a)*8, 3, YELLOW);
    }
    if (tump.state == PLAYING && tump.msg_t > 0) { int size = strlen(tump.msg) > 17 ? 1 : 2, w = rtext_w(tump.msg, size); box(RW/2-w/2-6, 48, RW/2+w/2+6, 70, BLACK); rtext_c(tump.msg, RW/2, size == 1 ? 55 : 52, size, YELLOW); }
    if (tump.won > 0) { box(20, 300, 220, 372, YELLOW); box(22, 302, 218, 370, BLACK); rtext_c("HELLO, MOON!", RW/2, 312, 2, CREAM); snprintf(s, sizeof s, "%d", tump.score); rtext_c(s, RW/2, 338, 3, WHITE); }
    if (tump.state == OVER && tump.time > .4) {
        box(36, 180, 204, 310, YELLOW); box(38, 182, 202, 308, BLACK);
        rtext_c(tump.left <= 0 ? "SUNRISE!" : "GAME OVER", RW/2, 194, 2, SALMON);
        snprintf(s, sizeof s, "%d", tump.score);
        rtext_c(s, RW/2, 220, 3, WHITE);
        if (tump.record) rtext_c("NEW BEST", RW/2, 256, 1, LIME);
        if (tump.time > 1 && fmod(tump.time, 1.2) < .9) rtext_c("PRESS START", RW/2, 280, 2, YELLOW);
    }
}
