// PLOP, the tenth game: two sumo frogs on a lily pad, and only one stays dry. For two at the
// same time with one button each, or alone against one rival after the other. Drawn with the
// fat pixels of racer.h.
//   left flipper    the left frog       right flipper   the right frog (alone, both are yours)
//   hold            aim stands still, the hop gets longer     let go   hop
//   START           menu; both flippers are held all the time here, so they do not open it
#define PLOP_X 120.0
#define PLOP_Y 226.0
#define PLOP_R 104.0           // the lily pad, before the snail nibbles
#define PLOP_SIZE 13.0
#define PLOP_FULL .8           // seconds for the longest hop
#define PLOP_AIR .42
#define PLOP_TURN 2.7          // radians a second
enum { PLOP_READY, PLOP_FIGHT, PLOP_DONE, PLOP_NEXT };
enum { PLOP_SIT, PLOP_LOAD, PLOP_HOP, PLOP_DIZZY, PLOP_WET };
enum { PLOP_DROPS = 60 };
typedef struct { double x, y, vx, vy, a, spin, load, t, big, wait, aim, flash; int state; } Frog;
typedef struct { double x, y, vx, vy, up, vup, life; int colour; } Drop;
static struct {
    int state, hi, players, phase, wins[2], rival, winner, round;
    double time, clock, t, r, idle, fly_x, fly_y, fly_t, shake;
    bool fly, record, over;
    Frog frog[2];
    Drop drop[PLOP_DROPS];
    int drops;
    unsigned seed;
} plop;
typedef struct { const char *name; double skill; uint8_t skin, dark; } Rival;
static const Rival rivals[] = {
    { "DOZY", .0, PINK, PURPLE }, { "BURP", .18, SALMON, RED }, { "MADAME WART", .36, SKY2, BLUE },
    { "BIG BOB", .54, SAND, BROWN }, { "THE TOAD", .62, STONE, GREY },
};
#define PLOP_RIVALS ((int)SDL_arraysize(rivals))

static double plop_chance(void) { return noise(++plop.seed)%1000/1000.0; }
static void save_plop(void) {
    FILE *f = persist_hi ? data_file("plop", "w") : NULL;
    if (f) { fprintf(f, "%d\n", plop.hi); fclose(f); }
}
static void load_plop(void) {
    FILE *f = data_file("plop", "r");
    if (f) { if (fscanf(f, "%d", &plop.hi) != 1 || plop.hi < 0) plop.hi = 0; fclose(f); }
}
static int plop_goal(void) { return plop.players == 2 ? 5 : 3; }
static double plop_size(const Frog *f) { return f->big > 0 ? PLOP_SIZE*1.35 : PLOP_SIZE; }
static double plop_speed(double load) { return 50+195*load; }
// How far a hop of this speed goes, with the slide after it.
static double plop_reach(double load) { return plop_speed(load)*(PLOP_AIR+.3/5); }
static void plop_round(void) {
    plop.phase = PLOP_READY; plop.t = 0; plop.r = PLOP_R; plop.fly = false; plop.fly_t = 5+4*plop_chance(); plop.over = false;
    double spin = plop.round++%2 ? -1 : 1;
    for (int i = 0; i < 2; i++)
        plop.frog[i] = (Frog){ .x = i ? 52 : -52, .a = i ? PI : 0, .spin = spin, .wait = .5 };
}
static void start_plop(void) {
    plop.state = PLAYING; plop.time = plop.idle = 0;
    if (plop.players != 2) plop.players = 1;
    plop.seed += (unsigned)SDL_GetPerformanceCounter();
    plop.rival = plop.round = 0; plop.record = false;
    memset(plop.wins, 0, sizeof plop.wins); memset(plop.drop, 0, sizeof plop.drop);
    plop_round();
}
static void plop_title(void) { plop.state = ATTRACT; plop.time = plop.idle = 0; if (plop.players < 1) plop.players = 1; }
static void plop_over(void) {
    plop.state = OVER; plop.time = 0;
    plop.record = plop.players == 1 && plop.rival > plop.hi;
    if (plop.record) { plop.hi = plop.rival; save_plop(); }
}
static void plop_splash(double x, double y, int count, int colour) {
    while (count--) {
        double a = plop_chance()*2*PI, v = 15+60*plop_chance();
        plop.drop[plop.drops++%PLOP_DROPS] = (Drop){ .x = x, .y = y, .vx = v*cos(a), .vy = v*sin(a)*.8, .vup = 50+90*plop_chance(), .life = 1.2, .colour = count%3 ? colour : WHITE };
    }
}

// The rivals' thoughts: true while the frog holds its button.
static bool plop_robot(int who, double skill, double h) {
    Frog *f = &plop.frog[who];
    const Frog *o = &plop.frog[1-who];
    if (f->state == PLOP_LOAD) return f->load < f->aim;
    if (f->state != PLOP_SIT || (f->wait -= h) > 0) return false;
    // Back to the middle when the edge is near, else into the other one's belly.
    double far = hypot(f->x, f->y), dx = o->x+o->vx*.3-f->x, dy = o->y+o->vy*.3-f->y, want = hypot(dx, dy);
    bool home = far > plop.r-10-22*skill && far > 12;
    if (o->state == PLOP_WET) return false;
    if (home) { dx = -f->x; dy = -f->y; want = far; } else want += 14+22*skill;
    double off = remainder(atan2(dy, dx)-f->a, 2*PI);
    if (fabs(off) > .1+.3*(1-skill)) return false;
    // Never on purpose beyond the edge, but the weaker ones misjudge it.
    double safe = 0;
    while (safe < 130 && hypot(f->x+cos(f->a)*(safe+4), f->y+sin(f->a)*(safe+4)) < plop.r-4) safe += 4;
    if (home || want > safe+10 || o->state == PLOP_HOP) want = fmin(want, safe);
    want *= 1+(plop_chance()-.5)*.7*(1-skill);
    f->aim = clampd((want/(PLOP_AIR+.3/5)-50)/195, .03, 1);
    f->wait = (1-skill)*(.8+1.2*plop_chance())+.06;
    return true;
}
static void plop_frog(Frog *f, bool held, double h) {
    f->t += h;
    f->flash = fmax(0, f->flash-h);
    if (f->big > 0 && (f->big -= h) <= 0) f->big = 0;
    if (f->state == PLOP_WET) return;
    f->x += f->vx*h; f->y += f->vy*h;
    if (f->state == PLOP_HOP) {
        if (f->t >= PLOP_AIR) { f->state = PLOP_SIT; f->t = 0; f->vx *= .3; f->vy *= .3; f->spin = -f->spin; }
        return;
    }
    double drag = exp(-(f->state == PLOP_DIZZY ? 3.4 : 5)*h);
    f->vx *= drag; f->vy *= drag;
    if (hypot(f->x, f->y) > plop.r+3) {
        f->state = PLOP_WET; f->t = 0; f->load = 0;
        plop_splash(f->x, f->y, 26, SKY2); sfx_drain();
        return;
    }
    if (f->state == PLOP_DIZZY) { if (f->t > .45) { f->state = PLOP_SIT; f->t = 0; } return; }
    if (held && f->state == PLOP_SIT) { f->state = PLOP_LOAD; f->t = f->load = 0; }
    if (f->state == PLOP_LOAD) {
        if (held) { f->load = fmin(1, f->load+h/PLOP_FULL); return; }
        double v = plop_speed(f->load);
        f->vx = v*cos(f->a); f->vy = v*sin(f->a);
        f->state = PLOP_HOP; f->t = f->load = 0;
        sfx_flip();
        return;
    }
    f->a = remainder(f->a+f->spin*PLOP_TURN*h, 2*PI);
}
static void plop_bump(void) {
    Frog *a = &plop.frog[0], *b = &plop.frog[1];
    if (a->state == PLOP_WET || b->state == PLOP_WET) return;
    double dx = b->x-a->x, dy = b->y-a->y, d = hypot(dx, dy), near = plop_size(a)+plop_size(b)-2;
    if (d >= near) return;
    if (d < .01) { dx = 1; dy = 0; d = 1; }
    double nx = dx/d, ny = dy/d, u = (a->vx-b->vx)*nx+(a->vy-b->vy)*ny;
    double ma = a->big > 0 ? 1.9 : 1, mb = b->big > 0 ? 1.9 : 1;
    a->x -= nx*(near-d)/2; a->y -= ny*(near-d)/2; b->x += nx*(near-d)/2; b->y += ny*(near-d)/2;
    if (u <= 0) return;
    double push = 2.05*u*ma*mb/(ma+mb);
    a->vx -= nx*push/ma; a->vy -= ny*push/ma; b->vx += nx*push/mb; b->vy += ny*push/mb;
    if (u < 45) return;
    // Whoever did not bring the speed sees stars; the attacker is ready again at once.
    bool hops[2] = { a->state == PLOP_HOP, b->state == PLOP_HOP };
    for (int i = 0; i < 2; i++) {
        Frog *f = &plop.frog[i];
        bool attacks = hops[i];
        if (!attacks || hops[1-i]) { f->state = PLOP_DIZZY; f->load = 0; f->t = attacks ? .2 : 0; f->flash = .25; }
    }
    plop.shake = fmin(.3, u/700);
    plop_splash((a->x+b->x)/2, (a->y+b->y)/2, 7, YELLOW);
    sfx_bumper();
}
static void plop_step(const bool *held, double h) {
    for (int i = 0; i < 2; i++) plop_frog(&plop.frog[i], held[i], h);
    plop_bump();
    if (plop.phase != PLOP_FIGHT) return;
    if (plop.t > 5) plop.r = fmax(0, plop.r-(plop.t < 35 ? 1.5 : 4)*h);
    // Now and then a fat fly settles: whoever catches it gets heavy for a while.
    if (!plop.fly && (plop.fly_t -= h) <= 0) {
        double a = plop_chance()*2*PI, r = (plop.r-14)*sqrt(plop_chance());
        if (r > 0) { plop.fly = true; plop.fly_x = r*cos(a); plop.fly_y = r*sin(a); }
        plop.fly_t = 7;
    }
    if (plop.fly) for (int i = 0; i < 2 && plop.fly; i++) {
        Frog *f = &plop.frog[i];
        if (f->state != PLOP_WET && hypot(f->x-plop.fly_x, f->y-plop.fly_y) < plop_size(f)+8) { plop.fly = false; f->big = 7; plop.fly_t = 9+5*plop_chance(); sfx_target(); }
    }
    if (plop.fly && hypot(plop.fly_x, plop.fly_y) > plop.r-6) plop.fly = false;
    if (plop.frog[0].state == PLOP_WET || plop.frog[1].state == PLOP_WET) { plop.phase = PLOP_DONE; plop.t = 0; }
}
// Buttons as held right now; paused while the menu is open or counting down.
static void plop_input(const bool *b, bool paused, double dt) {
    static bool was[PAD_COUNT];
    bool hit[PAD_COUNT];
    for (int i = 0; i < PAD_COUNT; i++) { hit[i] = b[i] && !was[i] && !paused; was[i] = b[i]; }
    if (paused) return;
    plop.time += dt; plop.clock += dt; plop.shake = fmax(0, plop.shake-dt);
    plop.idle = b[0] || b[1] || b[2] || b[3] ? 0 : plop.idle+dt;
    for (int i = 0; i < PLOP_DROPS; i++) {
        Drop *d = &plop.drop[i];
        if (d->life <= 0) continue;
        d->life -= dt; d->x += d->vx*dt; d->y += d->vy*dt; d->up += d->vup*dt; d->vup -= 320*dt;
        if (d->up < 0) d->life = 0;
    }
    if (plop.state != PLAYING) {
        if (plop.state == ATTRACT && hit[PAD_LEFT] != hit[PAD_RIGHT]) { plop.players = hit[PAD_LEFT] ? 1 : 2; sfx_tick(); }
        if (hit[PAD_START] && (plop.state == ATTRACT || plop.time > 1.5)) { if (plop.state == OVER) plop_title(); else { start_plop(); sfx_start(); } }
        if (plop.state == OVER && plop.idle > 60) plop_title();
        return;
    }
    if (plop.idle > DESERTED) { plop_title(); return; }
    double before = plop.t;
    plop.t += dt;
    if (plop.phase == PLOP_READY) {
        if (before < .1 && plop.t >= .1) sfx_tick();
        if (plop.t > 1.5) { plop.phase = PLOP_FIGHT; plop.t = 0; sfx_target(); }
        return;
    }
    if (plop.phase == PLOP_NEXT) {
        if (plop.t > 4 || (plop.t > 1.2 && (hit[0] || hit[1]))) { plop.wins[0] = plop.wins[1] = 0; plop_round(); }
        return;
    }
    int steps = SDL_max(1, (int)ceil(dt*120-.01));
    for (int i = 0; i < steps; i++) {
        double h = dt/steps;
        bool held[2] = { false, false };
        if (plop.phase == PLOP_FIGHT) {
            held[0] = b[PAD_LEFT] || (plop.players == 1 && b[PAD_RIGHT]);
            held[1] = plop.players == 2 ? b[PAD_RIGHT] : plop_robot(1, rivals[SDL_min(plop.rival, PLOP_RIVALS-1)].skill, h);
        } else for (int k = 0; k < 2; k++) if (plop.frog[k].state == PLOP_LOAD) plop.frog[k].state = PLOP_SIT;
        plop_step(held, h);
    }
    if (plop.phase != PLOP_DONE) return;
    if (!plop.over && plop.t > .7) {                     // the other one may still slide in
        bool wet[2] = { plop.frog[0].state == PLOP_WET, plop.frog[1].state == PLOP_WET };
        plop.over = true;
        plop.winner = wet[0] && wet[1] ? -1 : wet[0];
        if (plop.winner >= 0) { plop.wins[plop.winner]++; sfx_bank(); }
    }
    if (plop.t < 2.6) return;
    if (plop.winner < 0 || plop.wins[plop.winner] < plop_goal()) plop_round();
    else if (plop.players == 2 || plop.winner == 1) plop_over();
    else {
        plop.rival++;
        if (plop.rival == PLOP_RIVALS) plop_over(); else { plop.phase = PLOP_NEXT; plop.t = 0; sfx_start(); }
    }
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static double plop_oval(double u, double v, double x, double y, double a, double b) { return hypot((u-x)/a, (v-y)/b); }
// The colour of a frog seen from above, looking along u. stretch is 1 in the middle of a hop.
static int plop_skin(double u, double v, double stretch, int skin, int dark, int belt, bool dizzy, bool blink) {
    double s = fabs(v), leg = stretch > 0 ? plop_oval(u, s, -8-9*stretch, 10-3*stretch, 7+3*stretch, 4-stretch) : plop_oval(u, s, -7, 10, 7, 4);
    double foot = plop_oval(u, s, -5-20*stretch, 14-5*stretch, 4, 2.6), arm = plop_oval(u, s, 6+6*stretch, 11-2*stretch, 3.6, 2.8);
    double body = plop_oval(u, s, 0, 0, 12.5, 10.5), eye = plop_oval(u, s, 9, 6, 3.7, 3.7);
    if (eye < 1) {
        if (eye > .8 || blink) return dark;
        if (dizzy) return ((int)floor(u)+(int)floor(v))&1 ? BLACK : WHITE;
        return plop_oval(u, s, 10.5, 6, 1.7, 1.7) < 1 ? BLACK : WHITE;
    }
    if (body < 1) {
        if (plop_oval(u, s, 2, 0, 3.6, 2.2) < 1) return BLACK;       // the topknot
        if (fabs(u+5) < 1.9 || (u < -5 && s < 1.6)) return belt;
        if (body > .87) return dark;
        return plop_oval(u, s, 1, 6, 1.6, 1.3) < 1 ? dark : skin;
    }
    double limb = fmin(leg, fmin(foot, arm));
    return limb < .72 ? skin : limb < 1 ? dark : -1;
}
static void put_frog(double x, double y, double a, double scale, double up, double stretch, double load, int skin, int dark, int belt, bool dizzy, bool blink) {
    double c = cos(a), s = sin(a), flat = 1-.16*load, wide = 1+.14*load;
    scale *= 1+up*.012;
    int reach = (int)(30*scale)+2;
    for (int pass = up > 0 ? 0 : 1; pass < 2; pass++) for (int j = -reach; j <= reach; j++) for (int i = -reach; i <= reach; i++) {
        double u = (i*c+j*s)/scale/flat, v = (-i*s+j*c)/scale/wide;
        int k = plop_skin(u, v, stretch, skin, dark, belt, dizzy, blink);
        if (k < 0) continue;
        if (!pass) { if ((i+j)&1) rdot((int)x+i+(int)(up*.35), (int)y+j+(int)(up*.5), PINEGREEN); }
        else rdot((int)x+i, (int)(y-up)+j, k);
    }
}
static int plop_colour(int who, bool dark) {
    if (!who) return dark ? ROOF : ORANGE;
    const Rival *r = &rivals[SDL_min(plop.rival, PLOP_RIVALS-1)];
    return plop.players == 2 ? dark ? PURPLE : PINK : dark ? r->dark : r->skin;
}
static void plop_water(double t) {
    for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) {
        double w = sin(x*.07+t*.9+sin(y*.05))+sin(y*.11-t*.7+x*.02);
        rb[y][x] = w > 1.72 ? SKY2 : w > 1.25 && (x+y)&1 ? SKY1 : BLUE;
    }
    for (int i = 0; i < 4; i++) {                        // carp under the surface
        double way = fmod(t*(9+i*3)+i*97, RW+60)-30, yy = 70+i*125+14*sin(t*.6+i*2);
        double x = i%2 ? RW-way : way;
        int d = i%2 ? 1 : -1, c = i%3 ? SALMON : CREAM;
        for (int u = -11; u <= 11; u++) { int h = (int)(4*sqrt(fmax(0, 1-u*u/121.0))); for (int v = -h; v <= h; v++) if ((u+v+30)&1 || v%2 == 0) rdot((int)x+u, (int)yy+v, noise((unsigned)((u+20)/5+i*9))%3 ? c : RED); }
        for (int u = 0; u < 7; u++) box((int)x+d*(10+u), (int)(yy-u/2+2*sin(t*6+i)), (int)x+d*(10+u)+1, (int)(yy+u/2+1+2*sin(t*6+i)), c);
    }
    static const short pads[][3] = { {18,74,15}, {224,92,19}, {10,346,20}, {231,352,13}, {62,393,34}, {214,474,20}, {16,482,16} };
    for (size_t i = 0; i < SDL_arraysize(pads); i++) {
        int r = pads[i][2], cx = pads[i][0], cy = pads[i][1]+(int)lround(sin(t+i));
        for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) {
            double d = hypot(u, v);
            if (d < r && !(u > 0 && fabs((double)v) < u*.28)) rdot(cx+u, cy+v, d > r-2 ? PINEGREEN : (u+v)%7 ? GRASS2 : GRASS1);
        }
        if (i%3 == 1) for (int k = 0; k < 6; k++) { int u = (int)(4*cos(k*PI/3)), v = (int)(4*sin(k*PI/3)); box(cx+u-1, cy+v-1, cx+u+2, cy+v+2, k%2 ? WHITE : PINK); }
        if (i%3 == 1) box(cx-1, cy-1, cx+2, cy+2, YELLOW);
    }
}
static void plop_pad(double cx, double cy, double r) {
    for (int v = -(int)r-8; v <= (int)r+8; v++) for (int u = -(int)r-5; u <= (int)r+5; u++) {
        double d = hypot(u, v), a = atan2(v, u);
        int x = (int)cx+u, y = (int)cy+v;
        if (d < r) {
            double vein = fabs(remainder(a, PI/6))*d;
            rdot(x, y, d > r-3 ? LIME : vein < 1 && d > 7 ? GRASS2 : fabs(d-r*.55) < .8 ? GRASS2 : ((int)(d/9)+(x+y))&1 && (int)(d/9)&1 ? GREEN : GRASS1);
        } else if (hypot(u, v-4) < r+1) rdot(x, y, PINEGREEN);
        else if (d < r+4) rdot(x, y, (x+y)&1 ? SKY2 : SKY1);
    }
}
static void put_snail(int x, int y, double t, const char *say) {        // the referee
    int bob = (int)lround(1.5*sin(t*3));
    box(x-22, y+6, x+20, y+12, SAND); box(x+14, y-6+bob, x+21, y+8, SAND);
    box(x+14, y-14+bob, x+15, y-6+bob, SAND); box(x+20, y-14+bob, x+21, y-6+bob, SAND);
    box(x+13, y-16+bob, x+16, y-13+bob, BLACK); box(x+19, y-16+bob, x+22, y-13+bob, BLACK);
    for (int v = -13; v <= 13; v++) for (int u = -13; u <= 13; u++) { double d = hypot(u, v); if (d < 13) rdot(x-4+u, y-3+v, d > 11.5 ? BROWN : sin(d*1.5-atan2(v, u)) > .3 ? ROOF : ORANGE); }
    int fan = y-4+(int)(say ? 5*sin(t*14) : 0);
    box(x+24, fan, x+26, fan+13, BROWN); box(x+20, fan-9, x+31, fan+2, RED); box(x+23, fan-6, x+28, fan-1, YELLOW);
    if (say) {
        int w = rtext_w(say, 2), l = x+40;
        box(l, y-21, l+w+12, y+5, BLACK); box(l+2, y-19, l+w+10, y+3, WHITE); box(l-5, y-9, l+2, y-5, WHITE);
        rtext(say, l+7, y-15, 2, BLACK);
    }
}
static void draw_plop(int who, double cx, double cy) {
    const Frog *f = &plop.frog[who];
    int skin = plop_colour(who, false), dark = plop_colour(who, true), belt = who ? NAVY : WHITE;
    double x = cx+f->x, y = cy+f->y, size = plop_size(f)/PLOP_SIZE;
    if (f->state == PLOP_WET) {                          // only the eyes and a sulk
        x = clampd(x, 16, RW-16); y = clampd(y, 56, 480);
        for (int k = 0; k < 3; k++) { double r = fmod(f->t*22+k*13, 39); for (int i = 0; i < 90; i++) if (i%3) rdot((int)(x+r*cos(i*PI/45)), (int)(y+r*.7*sin(i*PI/45)), r < 26 ? WHITE : SKY2); }
        if (f->t > .35) {
            int bob = (int)lround(1.5*sin(f->t*5));
            for (int side = -1; side <= 1; side += 2) for (int v = -5; v <= 5; v++) for (int u = -5; u <= 5; u++) if (hypot(u, v) < 5.3) rdot((int)x+side*7+u, (int)y+bob+v, v < -1 ? skin : v == -1 ? dark : hypot(u, v-2) < 2 ? BLACK : WHITE);
            box((int)x-12, (int)y+6+bob, (int)x+13, (int)y+8+bob, SKY1);
        }
        return;
    }
    double air = f->state == PLOP_HOP ? clampd(f->t/PLOP_AIR, 0, 1) : 0, lift = sin(air*PI);
    double shiver = f->load >= 1 ? sin(plop.clock*70) : 0;
    put_frog(x+shiver, y, f->a+(f->state == PLOP_DIZZY ? .5*sin(f->t*22) : 0), size, 14*lift, lift, f->load,
             f->flash > 0 ? WHITE : skin, dark, belt, f->state == PLOP_DIZZY, fmod(plop.clock+who*1.3, 3.1) < .12);
    if (f->state == PLOP_DIZZY) for (int i = 0; i < 3; i++) { int u = (int)(x+15*cos(plop.clock*7+i*2.1)), v = (int)(y-14+5*sin(plop.clock*7+i*2.1)); box(u-1, v, u+2, v+1, YELLOW); box(u, v-1, u+1, v+2, YELLOW); }
}
// Where the hop would go: a short row of dots, with a ring at its end while it is charged.
static void plop_arrow(int who, double cx, double cy) {
    const Frog *f = &plop.frog[who];
    if (f->state != PLOP_SIT && f->state != PLOP_LOAD) return;
    bool load = f->state == PLOP_LOAD;
    double far = load ? plop_reach(f->load) : 34, c = cos(f->a), s = sin(f->a), from = plop_size(f)+5;
    double x = cx+f->x, y = cy+f->y;
    for (double d = from; d < far; d += 6) { int u = (int)lround(x+c*d), v = (int)lround(y+s*d); box(u-1, v-1, u+3, v+3, BLACK); box(u-1, v-1, u+2, v+2, WHITE); }
    if (load) for (int i = 0; i < 40; i++) { int u = (int)lround(x+c*far+9*cos(i*PI/20)), v = (int)lround(y+s*far+9*sin(i*PI/20)); box(u, v, u+2, v+2, hypot(f->x+c*far, f->y+s*far) > plop.r ? RED : YELLOW); }
    else for (int i = 0; i < 6; i++) for (int k = -i; k <= i; k++) rdot((int)lround(x+c*(from+20-i)-s*k), (int)lround(y+s*(from+20-i)+c*k), i > 4 || abs(k) == i ? BLACK : WHITE);
}
static void plop_names(char *left, char *right, size_t n) {
    snprintf(left, n, "%s", plop.players == 2 ? "LEFT" : "YOU");
    snprintf(right, n, "%s", plop.players == 2 ? "RIGHT" : rivals[SDL_min(plop.rival, PLOP_RIVALS-1)].name);
}
static void paint_plop(void) {
    char s[60], name[2][20];
    clip0 = 0; clip1 = RH;
    plop_water(plop.clock);
    if (plop.state == ATTRACT) {
        plop_pad(RW/2, 200, 78);
        double t = fmod(plop.clock, 2.4), push = t < .5 ? 0 : t < .8 ? (t-.5)/.3 : t < 1.6 ? 1 : (2.4-t)/.8;
        bool hop = t > .5 && t < .8;
        put_frog(RW/2-36+15*push, 200, 0, 1.5, hop ? 9*sin((t-.5)/.3*PI) : 0, hop ? sin((t-.5)/.3*PI) : 0, t < .5 ? t*2 : 0, ORANGE, ROOF, WHITE, false, false);
        put_frog(RW/2+36+15*push, 200, PI, 1.5, 0, 0, 0, PINK, PURPLE, NAVY, t > .75 && t < 1.7, false);
        rtext_c("PLOP", RW/2+4, 48, 9, NAVY); rtext_c("PLOP", RW/2, 44, 9, YELLOW);
        box(0, 290, RW, 304, BLACK);
        rtext_c("TWO SUMO FROGS, ONE LILY PAD", RW/2, 294, 1, WHITE);
        for (int k = 0; k < 2; k++) {
            bool on = plop.players == k+1;
            int x = k ? 124 : 8;
            box(x, 314, x+108, 374, on ? YELLOW : GREY); box(x+2, 316, x+106, 372, BLACK);
            rtext_c(k ? "2 FROGS" : "1 FROG", x+54, 326, 2, on ? WHITE : STONE);
            rtext_c(k ? "ONE FLIPPER" : "BEAT FIVE", x+54, 348, 1, on ? CREAM : GREY); rtext_c(k ? "BUTTON EACH" : "RIVALS", x+54, 359, 1, on ? CREAM : GREY);
        }
        box(8, 384, 232, 492, BLACK);
        snprintf(s, sizeof s, "BEST  %d OF %d RIVALS", plop.hi, PLOP_RIVALS); rtext_c(s, RW/2, 393, 1, YELLOW);
        if (fmod(plop.time, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 410, 2, WHITE);
        rtext_c("FLIPPERS CHOOSE", RW/2, 436, 1, STONE);
        rtext_c("HOLD TO AIM, LET GO TO HOP", RW/2, 452, 1, STONE); rtext_c("PUSH THE OTHER ONE IN", RW/2, 466, 1, STONE);
        return;
    }
    double cx = PLOP_X+(plop.shake > 0 ? 6*plop.shake*sin(plop.clock*90) : 0), cy = PLOP_Y+(plop.shake > 0 ? 6*plop.shake*cos(plop.clock*77) : 0);
    plop_pad(cx, cy, plop.r);
    for (int i = 0; i < 2; i++) if (plop.frog[i].state == PLOP_WET) draw_plop(i, cx, cy);
    if (plop.fly) {
        int x = (int)(cx+plop.fly_x+3*sin(plop.clock*5)), y = (int)(cy+plop.fly_y+2*cos(plop.clock*7)), w = (int)(plop.clock*24)%2;
        box(x-7, y-4-w, x-1, y-1+w, WHITE); box(x+2, y-4-w, x+8, y-1+w, WHITE); box(x-2, y-4, x+3, y+5, BLACK); box(x-2, y-5, x, y-3, RED); box(x+1, y-5, x+3, y-3, RED);
    }
    int first = plop.frog[0].state == PLOP_HOP;          // whoever hops is drawn last
    if (plop.state == PLAYING && plop.phase == PLOP_FIGHT) for (int i = 0; i < 2; i++) if (plop.players == 2 || !i || plop.frog[i].state == PLOP_LOAD) plop_arrow(i, cx, cy);
    for (int i = 0; i < 2; i++) { int k = i^first; if (plop.frog[k].state != PLOP_WET) draw_plop(k, cx, cy); }
    for (int i = 0; i < PLOP_DROPS; i++) { const Drop *d = &plop.drop[i]; if (d->life > 0) box((int)(cx+d->x), (int)(cy+d->y-d->up), (int)(cx+d->x)+3, (int)(cy+d->y-d->up)+3, d->colour); }

    plop_names(name[0], name[1], sizeof name[0]);
    box(0, 0, RW, 39, BLACK); box(0, 39, RW, 40, WHITE);
    for (int k = 0; k < 2; k++) {
        int c = plop_colour(k, false), goal = plop_goal();
        rtext(name[k], k ? 132 : 8, 6, 1, c);
        for (int i = 0; i < goal; i++) { int x = (k ? 132 : 8)+i*16; box(x, 19, x+13, 32, c); if (i >= plop.wins[k]) box(x+2, 21, x+11, 30, BLACK); }
    }
    const char *say = NULL;
    if (plop.state == PLAYING && plop.phase == PLOP_READY) say = "READY?";
    if (plop.state == PLAYING && plop.phase == PLOP_FIGHT) say = plop.t < 1 ? "HOP!" : plop.fly && fmod(plop.clock, 1) < .7 ? "FLY!" : plop.r < 50 ? "TIGHT!" : NULL;
    if (plop.state == PLAYING && plop.phase == PLOP_DONE) say = !plop.over ? "PLOP!" : plop.winner < 0 ? "BOTH WET" : "POINT!";
    put_snail(66, 382, plop.clock, say);
    if (plop.state == PLAYING && plop.phase == PLOP_FIGHT) for (int k = 0; k < plop.players; k++) {
        // Each button's own bar, so that nobody has to look for the frog.
        int x = plop.players == 1 ? 66 : k ? 128 : 8, c = plop_colour(k, false);
        box(x, 428, x+104, 456, BLACK); box(x+2, 430, x+102, 454, NAVY);
        box(x+4, 432, x+4+(int)(96*plop.frog[k].load), 452, plop.frog[k].load >= 1 && fmod(plop.clock, .2) < .1 ? WHITE : c);
        rtext_c(plop.players == 1 ? "FLIPPER" : name[k], x+52, 439, 1, WHITE);
    }
    if (plop.state == PLAYING && plop.phase != PLOP_NEXT) return;
    box(14, 150, 226, 320, YELLOW); box(16, 152, 224, 318, BLACK);
    if (plop.state == PLAYING) {
        const Rival *r = &rivals[plop.rival];
        rtext_c("NEXT RIVAL", RW/2, 166, 2, WHITE);
        put_frog(RW/2, 226, PI/2, 1.7, 0, 0, 0, r->skin, r->dark, NAVY, false, false);
        rtext_c(r->name, RW/2, 278, 2, r->skin);
        return;
    }
    bool champion = plop.players == 1 && plop.rival == PLOP_RIVALS;
    int best = plop.wins[1] > plop.wins[0];
    if (plop.players == 2) snprintf(s, sizeof s, "%s WINS!", name[best]); else snprintf(s, sizeof s, "%s", champion ? "CHAMPION!" : "ALL WET!");
    rtext_c(s, RW/2, 166, 3, plop.players == 2 ? plop_colour(best, false) : champion ? YELLOW : SKY2);
    int won = plop.players == 2 ? best : 0;
    put_frog(RW/2, 232-(plop.players == 2 || champion ? 8*fabs(sin(plop.time*5)) : 0), PI/2, 1.6, 0, 0, 0, plop_colour(won, false), plop_colour(won, true), won ? NAVY : WHITE, plop.players == 1 && !champion, false);
    if (plop.players == 2) snprintf(s, sizeof s, "%d TO %d", plop.wins[best], plop.wins[1-best]); else snprintf(s, sizeof s, "%d OF %d RIVALS%s", plop.rival, PLOP_RIVALS, plop.record ? "  NEW BEST" : "");
    rtext_c(s, RW/2, 278, 1, WHITE);
    if (plop.time > 1.5 && fmod(plop.time, 1.2) < .9) rtext_c("PRESS START", RW/2, 296, 2, YELLOW);
}
