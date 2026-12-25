// ABYSS, the fifth game: a small submarine against the shoals of the deep sea. Jellyfish,
// rays and anglerfish swim in, gather in a new pattern each stage and dive at it. Drawn with
// the fat pixels and the palette of racer.h.
//   left, right   move                       both for a second: settings menu
//   LAUNCH        torpedoes, also held       START   sonar: clears the shots and hits whoever dives
// An anglerfish may lure the submarine away with its light. Hit it and the submarine comes
// back to swim alongside. Lengths are fat pixels, y grows downwards, angles are headings:
// 0 is right, pi/2 down.
enum { SHOAL = 40, GSHOTS = 24, SPARKS = 12, SHIP_Y = 468, ABY_TOP = 40, SUBS = 3 };
#define SHIP_SPEED 135.0
#define SHOT_SPEED 400.0
#define BEAM_Y 318.0
#define BEAM_TIME 3.4
#define BEAM_READY .8          // until it can catch anybody
#define RAISE_TIME 1.5
enum { JELLY, RAY, ANGLER };
enum { NO_SHOT, BULLET, SHELL };
#define BACK_TIME 2.0          // after a loss, and then as long blinking and safe
typedef struct { int kind; double x, y, vx, vy, life; } Shot;
enum { AWAY, ENTERING, HOMING, PARKED, DIVING, BEAMING, DEAD };
typedef struct {
    int kind, state, hp, beat, path, side, shots;
    double home_x, home_y, x, y, a, t, u, turn, wait;
    bool beam, carries;
} Creature;
static struct {
    int state, score, hi, stage, left, bombs, hits, extra, next_spark, catcher;
    double time, clock, stage_t, x, vx, gone, safe, reload, dive, raise, clear, blast, msg_t;
    Creature fish[SHOAL];
    Shot shot[GSHOTS];                                  // BULLET is ours, SHELL is theirs
    struct { double x, y, t; int c; } spark[SPARKS];
    struct { bool on; double x, y; } back;              // a freed submarine on its way
    bool was[PAD_COUNT], twin, bonus, record;
    unsigned seed;
    char msg[32];
} aby;

static double aby_chance(void) { return noise(++aby.seed)%1000/1000.0; }
static void aby_say(const char *s, double t) { snprintf(aby.msg, sizeof aby.msg, "%s", s); aby.msg_t = t; }
static void save_abyss(void) {
    FILE *f = persist_hi ? data_file("abyss", "w") : NULL;
    if (f) { fprintf(f, "%d\n", aby.hi); fclose(f); }
}
static void load_abyss(void) {
    FILE *f = data_file("abyss", "r");
    if (f) { if (fscanf(f, "%d", &aby.hi) != 1 || aby.hi < 0) aby.hi = 0; fclose(f); }
}
static void aby_points(int n) {
    aby.score = SDL_min(9999999, aby.score+n);
    if (aby.score < aby.extra) return;
    aby.extra += 40000;
    aby.left = SDL_min(6, aby.left+1);
    aby_say("EXTRA SUBMARINE", 2);
    sfx_start();
}
static void add_spark(double x, double y, int c) {
    int i = aby.next_spark++%SPARKS;
    aby.spark[i].x = x; aby.spark[i].y = y; aby.spark[i].t = .001; aby.spark[i].c = c;
}

// The ways in, for the left side; the right one is the mirror image. The last three are
// for the migrations and lead out again.
enum { WAYS = 5, WAY_POINTS = 9 };
static const struct { int n; int16_t p[WAY_POINTS][2]; } ways[WAYS] = {
    { 7, { {108,20}, {110,95}, {62,185}, {28,255}, {55,320}, {108,300}, {112,225} } },
    { 8, { {-14,410}, {50,385}, {108,325}, {100,250}, {60,238}, {42,288}, {85,322}, {118,262} } },
    { 9, { {118,20}, {116,120}, {60,220}, {30,300}, {90,365}, {165,305}, {150,205}, {60,140}, {-24,120} } },
    { 9, { {-14,385}, {60,362}, {130,305}, {172,225}, {120,160}, {70,220}, {120,292}, {200,262}, {264,195} } },
    { 9, { {60,20}, {70,150}, {160,240}, {182,335}, {112,378}, {58,300}, {98,200}, {130,100}, {132,10} } },
};
// A smooth curve through the points; d is how fast it goes there.
static void way_at(int way, int side, double u, double *x, double *y, double *dx, double *dy) {
    int n = ways[way].n, k = SDL_max(0, SDL_min((int)u, n-2));
    double t = u-k, out[2], d[2];
    for (int i = 0; i < 2; i++) {
        double a = ways[way].p[SDL_max(k-1, 0)][i], b = ways[way].p[k][i], c = ways[way].p[k+1][i], e = ways[way].p[SDL_min(k+2, n-1)][i];
        double m = (c-a)/2, q = (e-b)/2, t2 = t*t, t3 = t2*t;
        out[i] = (2*t3-3*t2+1)*b+(t3-2*t2+t)*m+(3*t2-2*t3)*c+(t3-t2)*q;
        d[i] = (6*t2-6*t)*b+(3*t2-4*t+1)*m+(6*t-6*t2)*c+(3*t2-2*t)*q;
    }
    *x = side < 0 ? RW-out[0] : out[0]; *y = out[1];
    *dx = side < 0 ? -d[0] : d[0]; *dy = d[1];
}
static double turn_to(double a, double want, double most) {
    double d = remainder(want-a, 2*M_PI);
    return a+clampd(d, -most, most);
}
// The place in the pattern, which drifts and breathes like the swell.
static void slot_of(const Creature *e, double *x, double *y) {
    double swell = sin(aby.clock*1.5+e->home_x*.03);
    *x = RW/2+e->home_x*(1+.03*sin(aby.clock*1.1))+7*sin(aby.clock*.8);
    *y = e->home_y+3*swell;
}
static double fish_speed(void) { return 150+5*SDL_min(aby.stage, 10); }

static void new_stage(void) {
    aby.stage++;
    aby.bonus = aby.stage%4 == 3;
    aby.stage_t = aby.hits = 0; aby.clear = 0;
    aby.dive = 2;
    memset(aby.shot, 0, sizeof aby.shot);
    // Where they gather: rings, waves, arrows or two shoals. key puts the anglerfish in the
    // best places, then the rays, then the jellyfish.
    struct { double x, y, key; } place[SHOAL], swap;
    for (int i = 0; i < SHOAL; i++) {
        int row = i/10, col = i%10;
        double x, y, u = col-4.5;
        switch ((aby.stage-1)%4) {
        case 0: {
            int ring = i < 8 ? 0 : i < 20 ? 1 : 2, n = ring == 0 ? 8 : ring == 1 ? 12 : 20, k = i-(ring == 0 ? 0 : ring == 1 ? 8 : 20);
            double a = (k+.5)*2*M_PI/n;
            x = cos(a)*(27+33*ring); y = 136+sin(a)*(18+21*ring); row = ring;
            break;
        }
        case 1: x = u*19.5; y = 82+row*27+9*sin(col*.9+row*.7); break;
        case 2: x = u*19; y = 78+row*24+(4.5-fabs(u))*9; break;
        default: row = i/8; col = i%8; x = (col < 4 ? -1 : 1)*(22+col%4*21); y = 80+row*25+(col%4%2)*8; break;
        }
        place[i].x = x; place[i].y = y; place[i].key = row*1000+fabs(x);
    }
    for (int i = 1; i < SHOAL; i++) for (int k = i; k > 0 && place[k].key < place[k-1].key; k--) { swap = place[k]; place[k] = place[k-1]; place[k-1] = swap; }
    // They come in five groups of eight.
    for (int i = 0; i < SHOAL; i++) {
        int group = i/8, k = i%8;
        bool pairs = group == 0 || (aby.bonus && group%2 == 0);
        Creature e = { .kind = i < 4 ? ANGLER : i < 20 ? RAY : JELLY, .home_x = place[i].x, .home_y = place[i].y, .beat = i%5, .state = AWAY, .x = -50, .y = -50 };
        e.hp = e.kind == ANGLER && !aby.bonus ? 2 : 1;
        e.side = pairs ? (k%2 ? -1 : 1) : group%2 ? 1 : -1;
        e.path = aby.bonus ? 2+(group+aby.stage/4)%3 : (group+aby.stage)%3 == 0 ? 0 : 1;
        e.wait = 1.8+group*(aby.bonus ? 3.4 : 2.7)+(pairs ? k/2 : k)*.15;
        aby.fish[i] = e;
    }
    char s[32];
    snprintf(s, sizeof s, aby.bonus ? "MIGRATION" : "DEPTH %d", aby.stage);
    aby_say(s, 1.8);
}
static void start_abyss(void) {
    int hi = aby.hi;
    unsigned seed = aby.seed+(unsigned)SDL_GetPerformanceCounter();
    bool was[PAD_COUNT];
    memcpy(was, aby.was, sizeof was);
    memset(&aby, 0, sizeof aby);
    memcpy(aby.was, was, sizeof was);
    aby.hi = hi; aby.seed = seed;
    aby.state = PLAYING; aby.left = SUBS; aby.bombs = 2; aby.extra = 20000;
    aby.x = RW/2; aby.catcher = -1;
    new_stage();
}
static void aby_title(void) { aby.state = ATTRACT; aby.time = 0; }

static void aby_shoot(int kind, double x, double y, double vx, double vy) {
    for (int i = 0; i < GSHOTS; i++) if (!aby.shot[i].kind) { aby.shot[i] = (Shot){ kind, x, y, vx, vy, 5 }; return; }
}
static void aby_lost(void) {
    aby.gone = BACK_TIME;
    aby.left--;
    aby.vx = 0;
}
// Hit at x. A twin only loses the half that was hit.
static void aby_hit(double x) {
    if (aby.gone > 0 || aby.safe > 0 || aby.raise > 0) return;
    if (aby.twin) {
        double half = x < aby.x ? -8 : 8;
        add_spark(aby.x+half, SHIP_Y, WHITE);
        aby.twin = false; aby.x -= half; aby.safe = 1;
        sfx_sling();
        return;
    }
    add_spark(aby.x, SHIP_Y, WHITE); add_spark(aby.x+3, SHIP_Y-3, ORANGE);
    aby_lost();
    sfx_drain();
}
static void hit_fish(Creature *e) {
    if (--e->hp > 0) { sfx_bumper(); return; }
    static const int parked[] = { 60, 90, 200 }, flying[] = { 120, 180, 500 };
    static const int colours[] = { PINK, CYAN, LIME };
    bool flies = e->state != PARKED;
    aby_points((flies ? flying : parked)[e->kind]);
    aby.hits++;
    add_spark(e->x, e->y, colours[e->kind]);
    if (e->carries) {
        aby.back.on = true; aby.back.x = e->x; aby.back.y = e->y;
        aby_say("IT IS FREE", 1.6);
        sfx_bank();
    } else sfx_target();
    if (aby.catcher == e-aby.fish) {
        // Shot while it was pulling: let go.
        aby.catcher = -1;
        aby.raise = 0;
    }
    e->state = DEAD;
}
static void fish_step(Creature *e, double dt) {
    double v = fish_speed(), sx, sy;
    e->t += dt;
    switch (e->state) {
    case AWAY:
        if (aby.stage_t > e->wait) { e->state = ENTERING; e->u = 0; }
        return;
    case ENTERING: {
        double dx, dy;
        way_at(e->path, e->side, e->u, &e->x, &e->y, &dx, &dy);
        e->a = atan2(dy, dx);
        e->u += v*1.15*dt/fmax(20, hypot(dx, dy));
        if (e->u >= ways[e->path].n-1) e->state = aby.bonus ? DEAD : HOMING;
        return;
    }
    case HOMING: {
        slot_of(e, &sx, &sy);
        double dx = sx-e->x, dy = sy-e->y, d = hypot(dx, dy);
        if (d <= v*dt+.5) { e->state = PARKED; return; }
        e->x += dx/d*v*dt; e->y += dy/d*v*dt;
        e->a = turn_to(e->a, atan2(dy, dx), 9*dt);
        return;
    }
    case PARKED:
        slot_of(e, &e->x, &e->y);
        e->a = turn_to(e->a, -M_PI/2, 9*dt);
        return;
    case DIVING: {
        double pace = 118+7*SDL_min(aby.stage, 10);
        if (e->t < .8) { e->a += e->turn*M_PI/.8*dt; pace = 85; }          // a loop outwards first
        else {
            double aim = clampd(aby.x-e->x, -90, 90);
            double want = atan2(150, aim)+(e->kind == RAY ? .75 : .45)*sin(e->t*3.6+e->beat);
            if (e->x < 14) want = .9; else if (e->x > RW-14) want = M_PI-.9;
            if (e->y < SHIP_Y-50) e->a = turn_to(e->a, want, 2.6*dt);
        }
        e->x += cos(e->a)*pace*dt; e->y += sin(e->a)*pace*dt;
        if (e->beam && e->t > .8 && e->y > BEAM_Y) { e->state = BEAMING; e->t = 0; sfx_launch(.2); return; }
        int most = aby.stage < 4 ? 1 : aby.stage < 9 ? 2 : 3;
        if (!e->beam && e->shots < most && e->t > 1.1+e->shots*.45 && e->y < SHIP_Y-130 && aby.gone <= 0) {
            double dy = SHIP_Y-e->y, speed = 128+7*SDL_min(aby.stage, 10);
            double slope = clampd((aby.x-e->x)/dy+(aby_chance()-.5)*.3, -.5, .5);
            aby_shoot(SHELL, e->x, e->y+6, slope*speed, speed);
            e->shots++;
        }
        if (e->y > RH+14) { e->y = ABY_TOP-14; e->x = clampd(e->x, 40, RW-40); e->state = HOMING; e->a = M_PI/2; e->beam = false; }
        return;
    }
    case BEAMING:
        e->a = turn_to(e->a, M_PI/2, 6*dt);
        if (aby.catcher == e-aby.fish) return;         // busy, see aby_raise()
        if (e->t > BEAM_READY && e->t < BEAM_TIME-.3 && aby.gone <= 0 && aby.safe <= 0 && !aby.twin && aby.raise <= 0 && fabs(aby.x-e->x) < 16) {
            aby.catcher = (int)(e-aby.fish);
            aby.raise = .001;
            aby_say("LURED AWAY!", 1.4);
            sfx_tilt();
        } else if (e->t > BEAM_TIME) { e->state = DIVING; e->t = 1; e->beam = false; e->shots = 9; }
        return;
    }
}
static void aby_raise(double dt) {
    if (aby.raise <= 0) return;
    Creature *e = &aby.fish[aby.catcher];
    aby.x += (e->x-aby.x)*fmin(1, 6*dt);
    if ((aby.raise += dt) < RAISE_TIME) return;
    aby.raise = 0; aby.catcher = -1;
    e->carries = true; e->beam = false; e->state = HOMING;
    aby_lost();
    aby_say("HIT THE ANGLERFISH TO FREE IT", 2.6);
}
static void aby_dives(double dt) {
    int out = 0, coming = 0, parked = 0;
    bool taken = aby.twin || aby.back.on || aby.raise > 0;
    for (int i = 0; i < SHOAL; i++) {
        const Creature *e = &aby.fish[i];
        out += e->state == DIVING || e->state == BEAMING;
        coming += e->state == AWAY || e->state == ENTERING;
        parked += e->state == PARKED;
        taken |= e->carries || (e->beam && e->state != DEAD);
    }
    if (coming || !parked || aby.gone > 0 || aby.raise > 0 || aby.bonus) return;
    if ((aby.dive -= dt) > 0 || out >= SDL_min(6, 2+aby.stage/2)) return;
    aby.dive = fmax(.7, 2.3-.14*aby.stage)*(.7+.6*aby_chance());
    int pick = (int)(aby_chance()*parked);
    Creature *e = NULL;
    for (int i = 0; i < SHOAL; i++) if (aby.fish[i].state == PARKED && pick-- == 0) e = &aby.fish[i];
    if (!e) return;
    double turn = e->x < RW/2 ? -1 : 1;
    #define LET_GO(who) do { (who)->state = DIVING; (who)->t = 0; (who)->shots = 0; (who)->a = -M_PI/2; (who)->turn = turn; } while (0)
    LET_GO(e);
    sfx_sling();
    if (e->kind != ANGLER) return;
    // An anglerfish brings two rays, or comes alone to lure the submarine.
    if (!taken && aby.left > 1 && aby_chance() < .6) { e->beam = true; return; }
    int more = 2;
    for (int i = 0; i < SHOAL && more; i++) {
        Creature *f = &aby.fish[i];
        if (f->state == PARKED && f->kind == RAY && fabs(f->x-e->x) < 45) { LET_GO(f); more--; }
    }
    #undef LET_GO
}
static void aby_shots(double dt) {
    for (int i = 0; i < GSHOTS; i++) {
        Shot *s = &aby.shot[i];
        if (!s->kind) continue;
        s->x += s->vx*dt; s->y += s->vy*dt;
        if (s->y < ABY_TOP || s->y > RH) { s->kind = NO_SHOT; continue; }
        if (s->kind == BULLET) {
            for (int k = 0; k < SHOAL; k++) {
                Creature *e = &aby.fish[k];
                if (e->state == AWAY || e->state == DEAD || fabs(e->x-s->x) > (e->kind == ANGLER ? 9 : 8) || fabs(e->y-s->y) > 9) continue;
                hit_fish(e);
                s->kind = NO_SHOT;
                break;
            }
        } else if (aby.gone <= 0 && fabs(s->y-SHIP_Y) < 6 && fabs(s->x-aby.x) < (aby.twin ? 13 : 5)) {
            double x = s->x;
            s->kind = NO_SHOT;
            aby_hit(x);
        }
    }
}
static void aby_bomb(void) {
    aby.bombs--;
    aby.blast = .001;
    for (int i = 0; i < GSHOTS; i++) if (aby.shot[i].kind == SHELL) aby.shot[i].kind = NO_SHOT;
    for (int i = 0; i < SHOAL; i++) {
        Creature *e = &aby.fish[i];
        if (e->state == ENTERING || e->state == HOMING || e->state == DIVING || e->state == BEAMING) hit_fish(e);
    }
    sfx_bank();
}
static void aby_step(const bool *b, double dt) {
    aby.time += dt; aby.clock += dt;
    aby.msg_t = fmax(0, aby.msg_t-dt);
    for (int i = 0; i < SPARKS; i++) if (aby.spark[i].t > 0 && (aby.spark[i].t += dt) > .6) aby.spark[i].t = 0;
    if (aby.blast > 0 && (aby.blast += dt) > .5) aby.blast = 0;
    if (aby.state != PLAYING) return;
    aby.stage_t += dt;
    aby.safe = fmax(0, aby.safe-dt);
    aby.reload -= dt;
    if (aby.gone > 0) {
        if ((aby.gone -= dt) <= 0) {
            aby.gone = 0;
            if (aby.left <= 0) {
                aby.state = OVER; aby.time = 0;
                aby.record = aby.score > aby.hi;
                if (aby.record) { aby.hi = aby.score; save_abyss(); }
                return;
            }
            aby.x = RW/2; aby.safe = BACK_TIME;
        }
    } else if (aby.raise <= 0) {
        int dir = b[PAD_RIGHT]-b[PAD_LEFT];
        double edge = aby.twin ? 18 : 10;
        aby.vx += (dir*SHIP_SPEED-aby.vx)*fmin(1, 18*dt);
        aby.x = clampd(aby.x+aby.vx*dt, edge, RW-edge);
        bool press = b[PAD_LAUNCH] && !aby.was[PAD_LAUNCH];
        int flying = 0;
        for (int i = 0; i < GSHOTS; i++) flying += aby.shot[i].kind == BULLET;
        if (b[PAD_LAUNCH] && (press ? aby.reload < .12 : aby.reload <= 0) && flying < (aby.twin ? 8 : 4)) {
            if (aby.twin) { aby_shoot(BULLET, aby.x-8, SHIP_Y-9, 0, -SHOT_SPEED); aby_shoot(BULLET, aby.x+8, SHIP_Y-9, 0, -SHOT_SPEED); }
            else aby_shoot(BULLET, aby.x, SHIP_Y-9, 0, -SHOT_SPEED);
            aby.reload = .24;
            sfx_flip();
        }
        if (b[PAD_START] && !aby.was[PAD_START] && aby.bombs > 0 && aby.stage_t > .5) aby_bomb();
    }
    for (int i = 0; i < SHOAL; i++) {
        Creature *e = &aby.fish[i];
        fish_step(e, dt);
        if (e->state == AWAY || e->state == DEAD || aby.gone > 0 || aby.safe > 0) continue;
        if (fabs(e->y-SHIP_Y) < 11 && fabs(e->x-aby.x) < (aby.twin ? 19 : 11)) { double x = e->x; e->hp = 1; hit_fish(e); aby_hit(x); }
    }
    aby_raise(dt);
    aby_dives(dt);
    aby_shots(dt);
    if (aby.back.on && aby.gone <= 0 && aby.raise <= 0) {
        double dx = aby.x+(aby.twin ? 0 : 16)-aby.back.x, dy = SHIP_Y-aby.back.y, d = hypot(dx, dy);
        if (d < 4) {
            aby.back.on = false; aby.twin = true;
            aby.x = clampd(aby.x+8, 18, RW-18);
            aby_say("TWO SUBMARINES", 1.6);
            sfx_start();
        } else { aby.back.x += dx/d*170*dt; aby.back.y += dy/d*170*dt; }
    }
    int alive = 0;
    for (int i = 0; i < SHOAL; i++) alive += aby.fish[i].state != DEAD;
    if (alive) return;
    if (aby.clear <= 0) {
        aby.clear = 1.4;
        if (aby.bonus) {
            char s[32];
            aby.clear = 3;
            aby.bombs = SDL_min(4, aby.bombs+1);
            int extra = aby.hits == SHOAL ? 10000 : aby.hits*100;
            snprintf(s, sizeof s, aby.hits == SHOAL ? "PERFECT!  +%d" : "%d HITS  +%d", aby.hits == SHOAL ? extra : aby.hits, extra);
            aby_points(extra);
            aby_say(s, 2.8);
            sfx_bank();
        }
    } else if ((aby.clear -= dt) <= 0 && aby.gone <= 0) new_stage();
    else aby.clear = fmax(aby.clear, .001);
}
// Buttons as held right now; paused while the menu is open or counting down.
static void aby_input(const bool *b, bool paused, double dt) {
    if (!paused) {
        if (aby.state != PLAYING && b[PAD_START] && !aby.was[PAD_START] && (aby.state == ATTRACT || aby.time > 1)) {
            start_abyss();
            sfx_start();
        }
        for (double rest = fmin(dt, .25); rest > 1e-9; rest -= 1/60.) {
            aby_step(b, fmin(rest, 1/60.));
            memcpy(aby.was, b, sizeof aby.was);        // a press counts in the first step only
        }
    }
    memcpy(aby.was, b, sizeof aby.was);
}

// Plays through the buttons: goes where it is safest and there is something to hit.
static void aby_robot(bool *b) {
    memset(b, 0, sizeof(bool)*PAD_COUNT);
    if (aby.state != PLAYING || aby.gone > 0 || aby.raise > 0) return;
    double goal = RW/2, near = 1e9, least = 1e9;
    for (int i = 0; i < SHOAL; i++) {
        const Creature *e = &aby.fish[i];
        if (e->state == AWAY || e->state == DEAD) continue;
        double lead = e->x+(e->state == PARKED ? 0 : cos(e->a)*120*(SHIP_Y-e->y)/SHOT_SPEED);
        double far = fabs(lead-aby.x)+(e->state == PARKED ? 60 : 0);
        if (lead > 8 && lead < RW-8 && far < near) { near = far; goal = lead; }
    }
    int best = 0;
    double wide = aby.twin ? 8 : 0;
    for (int dir = -1; dir <= 1; dir++) {
        double cost = 0;
        for (double t = .05; t < .75; t += .05) {
            double x = clampd(aby.x+dir*SHIP_SPEED*fmin(t, .4), 10, RW-10);
            for (int i = 0; i < GSHOTS; i++) {
                const Shot *s = &aby.shot[i];
                if (s->kind == SHELL && fabs(s->x+s->vx*t-x) < 10+wide && fabs(s->y+s->vy*t-SHIP_Y) < 12) cost += 40/(t+.2);
            }
            for (int i = 0; i < SHOAL; i++) {
                const Creature *e = &aby.fish[i];
                if (e->state == DIVING && fabs(e->x+cos(e->a)*150*t-x) < 19+wide && fabs(e->y+sin(e->a)*150*t-SHIP_Y) < 17) cost += 40/(t+.2);
                if ((e->state == BEAMING || (e->beam && e->state == DIVING && e->y > BEAM_Y-60)) && fabs(e->x-x) < 26) cost += 5;
            }
        }
        cost += fabs(aby.x+dir*8-goal)*.12;
        if (cost < least-1e-9) { least = cost; best = dir; }
    }
    b[PAD_LEFT] = best < 0; b[PAD_RIGHT] = best > 0;
    b[PAD_LAUNCH] = true;
    b[PAD_START] = least > 150 && fmod(aby.clock, .4) < .2;
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static const char *const sub_art[] = {
    ".......C.......",
    "......YYY......",
    ".....YYYYY.....",
    ".....YCCCY.....",
    "....YYCWCYY....",
    "....YYCCCYY....",
    "..O.YYYYYYY.O..",
    ".OOOYYYYYYYOOO.",
    ".OO.YYYYYYY.OO.",
    "....YYYYYYY....",
    ".....YYYYY.....",
    "...SS.YYY.SS...",
    "...S...S...S...",
    "......SSS......",
};
static const char *const jelly_art[] = {
    "....KKKKK....",
    "..KKKPKPKKK..",
    ".KKPKKKKKPKK.",
    ".KKKKKKKKKKK.",
    "KKWKKKKKKKWKK",
    "KPKPKPKPKPKPK",
    ".P.K.P.P.K.P.",
    ".P.K.P.P.K.P.",
    "..P.K...K.P..",
    "..P.K...K.P..",
    "...P.....P...",
};
static const char *const ray_art[] = {
    "......S.S......",
    ".....SBBBS.....",
    "....BBWBWBB....",
    "..BBBBBBBBBBB..",
    ".BBCBBBBBBBCBB.",
    "BBCCBBBBBBBCCBB",
    "BB...BBCBB...BB",
    "B.....BBB.....B",
    ".......B.......",
    ".......B.......",
    ".......S.......",
};
static const char *const angler_art[] = {
    ".......Y.......",
    "......YWY......",
    ".......S.......",
    "....TTTSTTT....",
    "..TTTTTTTTTTT..",
    ".TTWYTTTTTYWTT.",
    ".TTTTTTTTTTTTT.",
    "TTWRWRWRWRWRWTT",
    "TTRWRWRWRWRWRTT",
    ".TTTTTTTTTTTTT.",
    "..TTTTTTTTTTT..",
    ".T..TTTTTTT..T.",
    "TT....TTT....TT",
};
// A drawing turned about its middle; flap squeezes it sideways. mood 1 is an anglerfish
// that has been hit once, 2 a caught submarine.
static void put_turned(const char *const *art, int rows, double x, double y, double a, double flap, int mood) {
    int cols = (int)strlen(art[0]), r = SDL_max(rows, cols)*3/4+1;
    a = floor(a/(M_PI/12)+.5)*(M_PI/12);                // in few steps
    double c = cos(a), s = sin(a);
    for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) {
        int i = (int)floor((u*c+v*s)/flap+cols/2.0), j = (int)floor(-u*s+v*c+rows/2.0), k;
        if (i < 0 || i >= cols || j < 0 || j >= rows) continue;
        switch (art[j][i]) {
        case 'W': k = WHITE; break;     case 'R': k = SHADE; break;   case 'S': k = STONE; break;
        case 'Y': k = mood == 2 ? PINK : YELLOW; break;               case 'O': k = mood == 2 ? PURPLE : ORANGE; break;
        case 'B': k = SKY1; break;      case 'C': k = CYAN; break;    case 'K': k = PINK; break;
        case 'P': k = PURPLE; break;    case 'T': k = mood == 1 ? ROOF : GRASS2; break;
        default: continue;
        }
        rdot((int)lround(x)+u, (int)lround(y)+v, k);
    }
}
static void put_sub(double x, double y, double a, int mood) {
    put_turned(sub_art, SDL_arraysize(sub_art), x, y, a, 1, mood);
}
static void put_fish(const Creature *e) {
    double flap = (int)(aby.clock*(e->state == PARKED ? 2 : 6)+e->beat*.5)%2 ? .78 : 1, a = e->a+M_PI/2;
    if (e->kind == JELLY) put_turned(jelly_art, SDL_arraysize(jelly_art), e->x, e->y, a, flap, 0);
    else if (e->kind == RAY) put_turned(ray_art, SDL_arraysize(ray_art), e->x, e->y, a, flap, 0);
    else put_turned(angler_art, SDL_arraysize(angler_art), e->x, e->y, a, flap < 1 ? .9 : 1, e->hp == 1 && !aby.bonus);
    if (e->carries) put_sub(e->x, e->y-15, a, 2);
}
static void put_beam(const Creature *e) {
    double grow = clampd(fmin(e->t/BEAM_READY, (BEAM_TIME-e->t)/.3), 0, 1);
    if (aby.catcher == e-aby.fish) grow = 1;
    int y0 = (int)e->y+8, y1 = y0+(int)((SHIP_Y+8-y0)*grow);
    static const uint8_t colours[] = { SAND, YELLOW, CREAM };
    for (int y = y0; y < y1; y++) {
        double wide = 4+(y-y0)*18.0/(SHIP_Y+8-y0);
        int band = (y+(int)(aby.clock*50))&15;
        for (int x = (int)-wide; x <= (int)wide; x++) if (band < 6 ? (x+y)%2 == 0 : (x+2*y)%5 == 0 || abs(x) > (int)wide-1)
            rdot((int)e->x+x, y, colours[(band/3+(abs(x) < wide/2))%3]);
    }
}
// Light from above fades into the dark. Bubbles rise, weed sways on the sea bed.
static void put_sea(double t) {
    static uint8_t art[RH][RW];
    if (!art[RH-1][0]) {
        static const uint8_t tones[] = { BLUE, NAVY, NAVY, TAR, TAR };
        static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
        for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) {
            double u = clampd((y-ABY_TOP)*4.0/(RH-ABY_TOP)+.12*sin((x+y*.35)*.06), 0, 3.99);
            art[y][x] = tones[(int)u+((u-(int)u)*16 > bayer[y&3][x&3])];
            double bed = 498-5*sin(x*.05)-4*sin(x*.13+1);
            if (y > bed) art[y][x] = y > bed+2 ? SHADE : ROOF;
        }
        for (int x = 0; x < RW; x++) art[RH-1][x] = SHADE;
    }
    memcpy(rb, art, sizeof art);
    for (unsigned i = 0; i < 34; i++) {
        int size = 1+(int)(noise(i*5+1)%3), y = RH-(int)fmod(noise(i*5+2)%RH+t*(16+size*11), RH-ABY_TOP);
        int x = (int)(noise(i*5+4)%RW+4*sin(t*2+i));
        if (size == 1) rdot(x, y, SKY1);
        else { box(x, y-1, x+size, y, SKY1); box(x, y+size, x+size, y+size+1, SKY1); box(x-1, y, x, y+size, SKY1); box(x+size, y, x+size+1, y+size, SKY1); }
    }
    for (int i = 0; i < 9; i++) for (int k = 0; k < 16+i*5%13; k++) {
        int x = 8+i*28+(int)lround(sin(t*1.3+i+k*.16)*k*.16);
        box(x, 500-k, x+2, 501-k, k%5 == 2 ? GRASS2 : PINEGREEN); if (k%5 == 2) rdot(x+(k%2 ? 2 : -1), 500-k, GRASS2);
    }
}
static void paint_abyss(void) {
    char s[48];
    put_sea(aby.clock+(aby.state == ATTRACT ? aby.time : 0));
    if (aby.state == ATTRACT) {
        box(0, 66, RW, 142, BLACK); box(0, 66, RW, 68, CYAN); box(0, 140, RW, 142, CYAN);
        rtext_c("ABYSS", RW/2+3, 85, 6, BLUE); rtext_c("ABYSS", RW/2, 82, 6, YELLOW);
        // Who lives down there, and what they are worth at rest and in a dive.
        static const char *const worth[] = { "60  120", "90  180", "200  500" };
        for (int i = 0; i < 3; i++) {
            Creature e = { .kind = 2-i, .state = PARKED, .hp = 2, .x = 82, .y = 172+i*28, .a = -M_PI/2+.35*sin(aby.time*2+i) };
            put_fish(&e);
            rtext(worth[2-i], i ? 118 : 112, 168+i*28, 1, WHITE);
        }
        box(36, 262, 204, 398, BLACK);
        snprintf(s, sizeof s, "BEST %d", aby.hi);
        rtext_c(s, RW/2, 276, 1, YELLOW);
        if (fmod(aby.time, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 298, 3, WHITE);
        rtext_c("FLIPPERS MOVE", RW/2, 346, 1, STONE);
        rtext_c("RED FIRES TORPEDOES", RW/2, 362, 1, STONE);
        rtext_c("START SENDS A SONAR", RW/2, 378, 1, STONE);
        put_sub(RW/2+60*sin(aby.time*.9), 450, 0, 0);
        return;
    }
    clip0 = ABY_TOP;
    for (int i = 0; i < SHOAL; i++) if (aby.fish[i].state == BEAMING) put_beam(&aby.fish[i]);
    for (int i = 0; i < SHOAL; i++) if (aby.fish[i].state != AWAY && aby.fish[i].state != DEAD) put_fish(&aby.fish[i]);
    for (int i = 0; i < GSHOTS; i++) {
        int x = (int)lround(aby.shot[i].x), y = (int)lround(aby.shot[i].y);
        if (aby.shot[i].kind == BULLET) { box(x-1, y-4, x+1, y+2, WHITE); box(x-1, y+2, x+1, y+3, ORANGE); rdot(x-(y&1), y+6, SKY1); }
        else if (aby.shot[i].kind == SHELL) { box(x-2, y-1, x+3, y+2, LIME); box(x-1, y-2, x+2, y+3, LIME); box(x, y, x+1, y+1, WHITE); }
    }
    if (aby.back.on) put_sub(aby.back.x, aby.back.y, aby.clock*5, 2);
    if (aby.raise > 0) {
        double t = aby.raise/RAISE_TIME;
        put_sub(aby.x, SHIP_Y+(aby.fish[aby.catcher].y+17-SHIP_Y)*t, aby.raise*9, t > .6 ? 2 : 0);
    } else if (aby.gone <= 0 && aby.state == PLAYING && !(aby.safe > 0 && (int)(aby.clock*8)%2)) {
        if (aby.twin) { put_sub(aby.x-8, SHIP_Y, 0, 0); put_sub(aby.x+8, SHIP_Y, 0, 0); }
        else put_sub(aby.x, SHIP_Y, 0, 0);
    }
    for (int i = 0; i < SPARKS; i++) if (aby.spark[i].t > 0) {
        double t = aby.spark[i].t/.6, r = 4+17*sqrt(t);
        for (int k = 0; k < 14; k++) {
            double a = k*2*M_PI/14+i, q = r*(k%2 ? 1 : .6);
            int x = (int)lround(aby.spark[i].x+cos(a)*q), y = (int)lround(aby.spark[i].y+sin(a)*q), big = t < .5 ? 2 : 1;
            box(x, y, x+big, y+big, t < .25 ? WHITE : t < .7 ? aby.spark[i].c : GREY);
        }
    }
    if (aby.blast > 0) for (int k = 0; k < 220; k++) {
        double a = k*2*M_PI/220, r = aby.blast/.5*420;
        for (int w = 0; w < 3; w++) rdot((int)(aby.x+cos(a)*(r-w*4)), (int)(SHIP_Y+sin(a)*(r-w*4)), w ? SKY1 : WHITE);
    }
    clip0 = 0;

    box(0, 0, RW, ABY_TOP-1, BLACK); box(0, ABY_TOP-1, RW, ABY_TOP, NAVY);
    rtext("SCORE", 6, 3, 1, CYAN);
    snprintf(s, sizeof s, "%06d", aby.score);
    rtext(s, 6, 15, 2, WHITE);
    rtext("BEST", 96, 3, 1, CYAN);
    snprintf(s, sizeof s, "%06d", SDL_max(aby.hi, aby.score));
    rtext(s, 96, 15, 2, WHITE);
    rtext("DEPTH", 182, 3, 1, CYAN);
    snprintf(s, sizeof s, "%d", aby.stage);
    rtext(s, 182, 15, 2, WHITE);
    // Submarines in reserve, and sonars.
    for (int i = 0; i < aby.left-1; i++) put_sub(12+i*18, 500, 0, 0);
    for (int i = 0; i < aby.bombs; i++) {
        int x = RW-12-i*14;
        box(x-3, 497, x+4, 504, SKY1); box(x-2, 496, x+3, 505, SKY1); box(x-1, 498, x+1, 500, WHITE); box(x, 493, x+1, 496, STONE);
    }
    if (aby.state == OVER) {
        box(40, 210, 200, 328, CYAN); box(42, 212, 198, 326, BLACK);
        rtext_c("GAME OVER", RW/2, 226, 2, RED);
        snprintf(s, sizeof s, "%d", aby.score);
        rtext_c(s, RW/2, 252, 3, WHITE);
        if (aby.record) rtext_c("NEW BEST", RW/2, 282, 1, LIME);
        if (aby.time > 1 && fmod(aby.time, 1.2) < .8) rtext_c("PRESS START", RW/2, 302, 2, YELLOW);
    } else if (aby.msg_t > 0) {
        int size = strlen(aby.msg) > 18 ? 1 : 2, w = rtext_w(aby.msg, size);
        box(RW/2-w/2-6, 262, RW/2+w/2+6, 286, BLACK);
        rtext_c(aby.msg, RW/2, size == 1 ? 270 : 266, size, aby.bonus ? YELLOW : CYAN);
    }
}
