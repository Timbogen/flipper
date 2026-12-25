// MAGPIE, the ninth game: a quiz in German. A magpie carries a treasure to its nest for every
// right answer. Alone until three feathers are lost, or two in turns. Four buttons are four
// answers; in between there are flags and numbers to guess. Drawn with the fat pixels of racer.h.
#include "questions.h"
enum { MAG_Q = SDL_arraysize(questions), MAG_G = SDL_arraysize(guesses), MAG_F = SDL_arraysize(flags), FEATHERS = 3, DUEL_TURNS = 12, NEST = 40 };
enum { MAG_CHOICE, MAG_GUESS, MAG_FLAG };
enum { MAG_INTRO, MAG_ASK, MAG_SHOW };
#define MAG_TIME 25.0          // seconds for an answer
#define MAG_GUESS_TIME 35.0
#define MAG_SETTLE .1          // a flipper counts after this long, unless both are held for the menu
static struct {
    int state, hi, players, turn, score[2], hits[2], feathers, streak, kind, id, order[4], picked, value, phase, gained, last;
    double time, clock, t, left, settle, hold, creep;
    bool was[PAD_COUNT], used_q[MAG_Q], used_g[MAG_G], used_f[MAG_F], good, record;
    int nest[NEST], treasures;
    unsigned seed;
} mag;

static double mag_chance(void) { return noise(++mag.seed)%1000/1000.0; }
static void save_mag(void) {
    FILE *f = persist_hi ? data_file("magpie", "w") : NULL;
    if (f) { fprintf(f, "%d\n", mag.hi); fclose(f); }
}
static void load_mag(void) {
    FILE *f = data_file("magpie", "r");
    if (f) { if (fscanf(f, "%d", &mag.hi) != 1 || mag.hi < 0) mag.hi = 0; fclose(f); }
}
static int mag_player(void) { return mag.players == 2 ? mag.turn%2 : 0; }
// An unused one, and all of them again once every one was used. For questions of one level.
static int mag_draw(bool *used, int count, int level) {
    for (int round = 0; round < 2; round++) {
        int left = 0;
        for (int i = 0; i < count; i++) left += !used[i] && (!level || questions[i].level == level);
        if (left) {
            int k = (int)(mag_chance()*left);
            for (int i = 0; i < count; i++) if (!used[i] && (!level || questions[i].level == level) && !k--) { used[i] = true; return i; }
        }
        for (int i = 0; i < count; i++) if (!level || questions[i].level == level) used[i] = false;
    }
    return 0;
}
static void mag_next(void) {
    int n = mag.players == 2 ? mag.turn/2 : mag.turn;
    mag.kind = n%5 == 2 ? MAG_FLAG : n%5 == 4 ? MAG_GUESS : MAG_CHOICE;
    int level = n < 4 ? 1 : n < 11 ? 2 : mag_chance() < .3 ? 2 : 3;
    if (mag.kind == MAG_CHOICE) mag.id = mag_draw(mag.used_q, MAG_Q, level);
    else if (mag.kind == MAG_GUESS) { mag.id = mag_draw(mag.used_g, MAG_G, 0); const Guess *g = &guesses[mag.id]; mag.value = g->from+(g->to-g->from)/g->step/2*g->step; }
    else mag.id = mag_draw(mag.used_f, MAG_F, 0);
    // order[k] is the answer behind button k. For flags it is a country, elsewhere a place in the list.
    for (int k = 0; k < 4; k++) mag.order[k] = k;
    if (mag.kind == MAG_FLAG) for (int k = 0; k < 4; k++) {
        bool again = true;
        while (again) {
            mag.order[k] = k ? (int)(mag_chance()*MAG_F) : mag.id;
            again = false;
            for (int i = 0; i < k; i++) again |= mag.order[i] == mag.order[k];
        }
    }
    for (int k = 3; k > 0; k--) { int i = (int)(mag_chance()*(k+1)), q = mag.order[k]; mag.order[k] = mag.order[i]; mag.order[i] = q; }
    mag.phase = MAG_INTRO; mag.t = 0; mag.picked = -1; mag.gained = 0; mag.settle = mag.hold = mag.creep = 0; mag.last = -1;
    mag.left = mag.kind == MAG_GUESS ? MAG_GUESS_TIME : MAG_TIME;
}
static void start_mag(void) {
    bool two = mag.players == 2;
    mag.state = PLAYING; mag.time = 0; mag.players = two ? 2 : 1;
    mag.seed += (unsigned)SDL_GetPerformanceCounter();
    mag.turn = mag.streak = mag.treasures = 0; mag.feathers = FEATHERS; mag.record = false;
    memset(mag.score, 0, sizeof mag.score); memset(mag.hits, 0, sizeof mag.hits);
    mag_next();
}
static void mag_title(void) { mag.state = ATTRACT; mag.time = 0; if (mag.players < 1) mag.players = 1; }
static void mag_over(void) {
    mag.state = OVER; mag.time = 0;
    mag.record = mag.players == 1 && mag.score[0] > mag.hi;
    if (mag.record) { mag.hi = mag.score[0]; save_mag(); }
    sfx_bank();
}
static bool mag_right(int button) { return button >= 0 && mag.order[button] == (mag.kind == MAG_FLAG ? mag.id : 0); }
// Shows the solution. button is -1 when time ran out.
static void mag_answer(int button) {
    int who = mag_player(), pay = 0;
    double part = clampd(mag.left/(mag.kind == MAG_GUESS ? MAG_GUESS_TIME : MAG_TIME), 0, 1);
    mag.picked = button;
    if (mag.kind == MAG_GUESS) {
        const Guess *g = &guesses[mag.id];
        double off = fabs((double)mag.value-g->right)/(g->to-g->from);
        mag.good = off < .2;
        pay = mag.good ? (int)lround(300*(1-off/.2))/10*10+(off < .02 ? 100 : 0) : 0;
    } else {
        mag.good = mag_right(button);
        pay = mag.good ? 100*(mag.kind == MAG_FLAG ? 2 : questions[mag.id].level)+(int)(part*10)*10 : 0;
    }
    if (mag.good) {
        mag.streak++; mag.hits[who]++;
        if (mag.players == 1) {
            pay += SDL_min(mag.streak-1, 10)*10;
            if (mag.streak%5 == 0 && mag.feathers < FEATHERS) mag.feathers++;
        }
        mag.nest[mag.treasures%NEST] = who; mag.treasures++;
        sfx_target();
    } else {
        mag.streak = 0;
        if (mag.players == 1) mag.feathers--;
        sfx_drain();
    }
    mag.gained = pay; mag.score[who] += pay;
    mag.phase = MAG_SHOW; mag.t = 0;
}
// Buttons as held right now; paused while the menu is open or counting down.
static void mag_input(const bool *b, bool paused, double dt) {
    bool hit[PAD_COUNT];
    for (int i = 0; i < PAD_COUNT; i++) { hit[i] = b[i] && !mag.was[i] && !paused; mag.was[i] = b[i]; }
    if (paused) return;
    mag.time += dt; mag.clock += dt;
    if (mag.state != PLAYING) {
        if (mag.state == ATTRACT && hit[PAD_LEFT] != hit[PAD_RIGHT]) { mag.players = hit[PAD_LEFT] ? 1 : 2; sfx_tick(); }
        if (hit[PAD_START] && (mag.state == ATTRACT || mag.time > 1.5)) { if (mag.state == OVER) mag_title(); else { start_mag(); sfx_start(); } }
        return;
    }
    mag.t += dt;
    if (mag.phase == MAG_INTRO) { if (mag.t > (mag.players == 2 ? 1.7 : 1)) { mag.phase = MAG_ASK; mag.t = 0; } return; }
    if (mag.phase == MAG_SHOW) {
        bool any = hit[0] || hit[1] || hit[2] || hit[3];
        if (mag.t < 6 && !(any && mag.t > .9)) return;
        if (mag.players == 1 ? mag.feathers <= 0 : mag.turn+1 >= DUEL_TURNS) { mag_over(); return; }
        mag.turn++; mag_next();
        return;
    }
    int before = (int)ceil(mag.left);
    if ((mag.left -= dt) <= 0) { mag.left = 0; mag_answer(-1); return; }
    if ((int)ceil(mag.left) != before && before <= 6) sfx_tick();
    bool both = b[PAD_LEFT] && b[PAD_RIGHT];
    if (mag.kind == MAG_GUESS) {
        const Guess *g = &guesses[mag.id];
        int dir = both ? 0 : b[PAD_RIGHT]-b[PAD_LEFT];
        if (hit[PAD_START]) { mag_answer(PAD_START); return; }
        if (!dir) { mag.hold = mag.creep = 0; return; }
        // One step for a tap; held, it goes faster and faster.
        mag.hold += dt;
        double steps = hit[PAD_LEFT] || hit[PAD_RIGHT] ? 1 : mag.hold < .35 ? 0 : dt*fmin(6+22*(mag.hold-.35), (double)(g->to-g->from)/g->step/2.2);
        mag.creep += steps;
        int go = (int)mag.creep;
        mag.creep -= go;
        int value = (int)clampd(mag.value+dir*go*(double)g->step, g->from, g->to);
        if (value != mag.value && (int)(mag.clock*14) != mag.last) { mag.last = (int)(mag.clock*14); sfx_tick(); }
        mag.value = value;
        return;
    }
    if (hit[PAD_START] || hit[PAD_LAUNCH]) { mag_answer(hit[PAD_START] ? PAD_START : PAD_LAUNCH); return; }
    if (hit[PAD_LEFT] || hit[PAD_RIGHT]) { mag.settle = 0; mag.last = hit[PAD_LEFT] ? PAD_LEFT : PAD_RIGHT; }
    if (both) { mag.settle = -1; return; }
    // A tap counts too, as soon as the flipper is let go.
    if (mag.settle >= 0 && (mag.last == PAD_LEFT || mag.last == PAD_RIGHT)) {
        mag.settle += dt;
        if (mag.settle >= MAG_SETTLE) { int k = mag.last; mag.last = -1; mag_answer(k); }
    }
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
// Letters with two dots and the sharp s, which the common lettering does not have.
static int mag_letter(const char **s, bool *dots) {
    unsigned char c = (unsigned char)*(*s)++;
    *dots = false;
    if (c != 0xC3) return c;
    unsigned char d = (unsigned char)*(*s)++;
    static const uint8_t from[] = { 0x84, 0x96, 0x9C, 0xA4, 0xB6, 0xBC };
    for (int i = 0; i < 6; i++) if (d == from[i]) { *dots = true; return "AOUaou"[i]; }
    return d == 0x9F ? 1 : '?';
}
static int mag_len(const char *s, const char *end) { int n = 0; for (; *s && s != end; s++) n += ((unsigned char)*s&0xC0) != 0x80; return n; }
static void mag_text(const char *s, const char *end, int x, int y, int sc, int c) {
    static const uint8_t sharp[5] = { 0x7e, 1, 0x49, 0x49, 0x36 };
    while (*s && s != end) {
        bool dots;
        int ch = mag_letter(&s, &dots);
        const uint8_t *shape = ch == 1 ? sharp : font5[(ch >= 32 && ch < 127 ? ch : '?')-32];
        for (int i = 0; i < 5; i++) for (int j = 0; j < 8; j++) if (shape[i]>>j & 1) box(x+i*sc, y+j*sc, x+(i+1)*sc, y+(j+1)*sc, c);
        if (dots) { int up = ch < 'a' ? -2 : 0; for (int i = 1; i < 4; i += 2) box(x+i*sc, y+up*sc, x+(i+1)*sc, y+(up+1)*sc, c); }
        x += 6*sc;
    }
}
static void mag_text_c(const char *s, int cx, int y, int sc, int c) { mag_text(s, NULL, cx-(mag_len(s, NULL)*6*sc-sc)/2, y, sc, c); }
// Breaks a text between words, centred around the middle of a card. Returns its lines; draws
// only with a colour. A word that is too long makes it return 99.
static int mag_wrap(const char *s, int wide, int cx, int cy, int sc, int c) {
    const char *from[12], *to[12];
    int lines = 0, room = (wide+sc)/(6*sc);
    while (*s && lines < 12) {
        const char *end = s, *next = s;
        while (*next) {
            const char *word = next;
            while (*word && *word != ' ') word++;
            if (mag_len(s, word) > room) break;
            end = word; next = *word ? word+1 : word;
        }
        if (end == s) return 99;
        from[lines] = s; to[lines++] = end; s = next;
    }
    if (*s) return 99;
    if (c >= 0) for (int i = 0; i < lines; i++) mag_text(from[i], to[i], cx-(mag_len(from[i], to[i])*6*sc-sc)/2, cy-lines*10*sc/2+i*10*sc+sc, sc, c);
    return lines;
}
static void put_treasure(int x, int y, int k) {
    switch (k%5) {
    case 0: for (int v = -3; v <= 3; v++) { int h = 3-abs(v); box(x-h, y+v, x+h+1, y+v+1, v < 0 ? WHITE : CYAN); } break;
    case 1: for (int v = -3; v <= 3; v++) for (int u = -3; u <= 3; u++) if (u*u+v*v < 12) rdot(x+u, y+v, u+v < -2 ? WHITE : u*u+v*v < 5 ? ORANGE : YELLOW); break;
    case 2: for (int v = -3; v <= 3; v++) for (int u = -3; u <= 3; u++) if (u*u+v*v < 13 && u*u+v*v > 3) rdot(x+u, y+v, YELLOW); box(x-1, y-5, x+2, y-3, RED); break;
    case 3: box(x-3, y-1, x+2, y+1, STONE); box(x+1, y-3, x+4, y+3, WHITE); box(x-4, y-3, x-2, y+3, STONE); break;
    default: for (int v = -2; v <= 3; v++) { int h = v < 0 ? 3 : 3-v; box(x-h, y+v, x+h+1, y+v+1, v < 0 ? PINK : RED); }
    }
}
static void put_magpie(double fx, double fy, int mood, double t) {       // mood: 1 glad, -1 sad
    int x = (int)lround(fx), y = (int)lround(fy)-(mood > 0 ? (int)(7*fabs(sin(t*7))) : 0), head = mood < 0 ? 5 : (int)lround(sin(t*1.7));
    for (int i = 0; i < 34; i++) box(x-14-i, y+2+i*(mood > 0 ? -1 : 1)/4, x-13-i, y+7+i*(mood > 0 ? -1 : 1)/4-i/12, i%9 < 2 ? PINEGREEN : i%3 ? BLACK : NAVY);
    for (int v = -13; v <= 13; v++) for (int u = -19; u <= 19; u++) {
        double d = u*u/361.0+(v-u*.25)*(v-u*.25)/110.0;
        if (d < 1) rdot(x+u, y+v, d > .84 ? BLACK : v > 1 && u > -9 ? WHITE : TAR);
    }
    int lift = mood > 0 ? (int)(6*sin(t*16)) : 0;
    for (int v = -5; v <= 5; v++) for (int u = -13; u <= 9; u++) if (u*u/170.0+v*v/26.0 < 1) rdot(x-3+u, y-2+v-(lift*(9-u))/18, v < -1 ? WHITE : v < 2 ? SKY1 : BLUE);
    int hx = x+17, hy = y-11+head;
    for (int v = -9; v <= 9; v++) for (int u = -9; u <= 9; u++) if (u*u+v*v < 82) rdot(hx+u, hy+v, TAR);
    for (int v = -3; v <= 3; v++) box(hx+8, hy+v+1, hx+18-abs(v)*3, hy+v+2, v ? DARK : GREY);
    box(hx+1, hy-4, hx+6, hy+(mood < 0 ? -1 : 1), WHITE); box(hx+3, hy-3, hx+6, hy, BLACK);
    box(x-1, y+11, x+1, y+19, GREY); box(x+7, y+11, x+9, y+19, GREY);
}
static void put_flag(const Flag *f, int x, int y, int w, int h) {
    box(x-2, y-2, x+w+2, y+h+2, BLACK); box(x-1, y-1, x+w+1, y+h+1, STONE);
    for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) {
        int c = f->c[0];
        if (f->kind == 'h') c = f->c[v*3/h];
        if (f->kind == 'v') c = f->c[u*3/w];
        if (f->kind == '2') c = f->c[v*2/h];
        if (f->kind == 'o' && hypot(u-w*.48, v-h*.5) < h*.3) c = f->c[1];
        if (f->kind == 'c') {
            double far = fmin(fabs(u-w*.37), fabs(v-h*.5));
            if (far < h*.125) c = f->c[1];
            if (far < h*.063) c = f->c[2];
        }
        rdot(x+u, y+v, c);
    }
}
static void put_button(int x, int y, int k) {
    static const uint8_t tint[4] = { SKY1, YELLOW, TAR, RED };
    for (int v = -11; v <= 11; v++) for (int u = -11; u <= 11; u++) { double d = hypot(u, v); if (d < 11.5) rdot(x+u, y+v, d > 9.5 ? WHITE : tint[k]); }
    if (k < 2) for (int i = 0; i < 6; i++) { int u = k ? x+3-i : x-3+i; box(u, y-i, u+1, y+i+1, BLACK); }
    if (k == PAD_START) rtext_c("S", x, y-3, 1, WHITE);
}
static void mag_scene(double t) {
    static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    static const uint8_t tone[5] = { NAVY, SHADE, MAUVE, SALMON, SAND };
    for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) { double q = fmin(3.99, y/75.0)+bayer[y&3][x&3]/16.0; rb[y][x] = tone[SDL_min(4, (int)q)]; }
    for (int x = 0; x < RW; x++) { int h = (int)(26+9*sin(x*.05)+6*sin(x*.13+1)); box(x, 168-h, x+1, RH, SHADE); }
    // The branch, and leaves that sail past.
    for (int x = 0; x < RW; x++) { int y = 141+(int)(4*sin(x*.03)); box(x, y, x+1, y+7, BROWN); box(x, y, x+1, y+2, SAND); }
    for (int i = 0; i < 12; i++) {
        double fall = fmod(t*(11+i%4*4)+i*53, 200);
        int x = (int)(fmod(i*47+t*6, RW)+9*sin(t*1.3+i)), y = 40+(int)fall;
        if (y < 165) { box(x, y, x+4, y+2, i%3 ? ORANGE : ROOF); box(x+1, y-1, x+3, y+3, i%3 ? ORANGE : ROOF); }
    }
}
static void put_nest(int x, int y) {
    for (int i = 0; i < SDL_min(mag.treasures, 21); i++) {
        int row = i < 8 ? 0 : i < 15 ? 1 : 2, at = row == 0 ? i : row == 1 ? i-8 : i-15, wide = 8-row;
        put_treasure(x+(int)((at-(wide-1)/2.0)*8), y-4-row*7, mag.treasures > 21 ? mag.treasures-21+i : i);
    }
    for (int v = 0; v < 15; v++) for (int u = -36; u <= 36; u++) if (abs(u) < 36-v*v/12) rdot(x+u, y+v, noise((unsigned)(v*71+(u+v*3)/5+90))%3 ? BROWN : SAND);
}
static void paint_mag(void) {
    char s[80];
    clip0 = 0; clip1 = RH;
    mag_scene(mag.clock);
    if (mag.state == ATTRACT) {
        put_magpie(88, 122, 0, mag.clock); mag.treasures = 21; put_nest(186, 128); mag.treasures = 0;
        box(0, 186, RW, 262, BLACK); box(0, 186, RW, 188, YELLOW); box(0, 260, RW, 262, YELLOW);
        rtext_c("MAGPIE", RW/2+3, 205, 6, ROOF); rtext_c("MAGPIE", RW/2, 202, 6, WHITE);
        mag_text_c("Das Quiz der schlauen Elster", RW/2, 272, 1, CREAM);
        for (int k = 0; k < 2; k++) {
            bool on = mag.players == k+1;
            int x = k ? 124 : 8;
            box(x, 296, x+108, 358, on ? YELLOW : GREY); box(x+2, 298, x+106, 356, BLACK);
            mag_text_c(k ? "Zu zweit" : "Allein", x+54, 308, 2, on ? WHITE : STONE);
            mag_text_c(k ? "Duell mit" : "Bis drei Federn", x+54, 332, 1, on ? CREAM : GREY); mag_text_c(k ? "12 Fragen" : "verloren sind", x+54, 343, 1, on ? CREAM : GREY);
        }
        box(8, 372, 232, 480, BLACK);
        snprintf(s, sizeof s, "Rekord %d", mag.hi);
        mag_text_c(s, RW/2, 382, 1, YELLOW);
        if (fmod(mag.time, 1.6) < 1.25) mag_text_c("START drücken", RW/2, 402, 2, WHITE);
        mag_text_c("Flipper: allein oder zu zweit", RW/2, 434, 1, STONE);
        mag_text_c("Vier Knöpfe, vier Antworten", RW/2, 450, 1, STONE);
        return;
    }
    int who = mag_player(), mood = mag.state == PLAYING && mag.phase == MAG_SHOW ? mag.good ? 1 : -1 : mag.state == OVER;
    static const uint8_t team[2] = { SKY1, ORANGE };
    static const char *const names[2] = { "Blau", "Orange" };
    put_nest(186, 132);
    put_magpie(76, 123, mood, mag.clock);
    if (mood > 0 && mag.state == PLAYING && mag.t < 1) {     // the treasure on its way
        double u = mag.t;
        put_treasure((int)(104+u*82), (int)(106-60*sin(u*M_PI)+u*18), SDL_max(0, mag.treasures-1));
    }
    box(0, 0, RW, 39, BLACK); box(0, 39, RW, 40, YELLOW);
    if (mag.players == 2) for (int k = 0; k < 2; k++) {
        int x = k ? 124 : 4;
        bool on = mag.state == PLAYING && who == k;
        if (on) { box(x, 3, x+112, 36, team[k]); box(x+2, 5, x+110, 34, BLACK); }
        mag_text(names[k], NULL, x+7, 9, 1, team[k]);
        snprintf(s, sizeof s, "%d", mag.score[k]);
        rtext(s, x+7, 19, 2, WHITE);
    } else {
        mag_text("Punkte", NULL, 6, 4, 1, YELLOW); snprintf(s, sizeof s, "%d", mag.score[0]); rtext(s, 6, 17, 2, WHITE);
        mag_text("Frage", NULL, 100, 4, 1, YELLOW); snprintf(s, sizeof s, "%d", mag.turn+1); rtext(s, 100, 17, 2, WHITE);
        mag_text("Federn", NULL, 146, 4, 1, YELLOW);
        for (int i = 0; i < FEATHERS; i++) for (int v = 0; v < 17; v++) { int h = v < 13 ? 1+(v > 2)+(v > 5) : 0; box(151+i*15-h+(16-v)/4, 16+v, 152+i*15+h+(16-v)/4, 17+v, i < mag.feathers ? v < 5 ? WHITE : SKY1 : DARK); }
    }
    if (mag.state == OVER) {
        box(14, 190, 226, 440, YELLOW); box(16, 192, 224, 438, BLACK);
        if (mag.players == 2) {
            int lead = mag.score[0] == mag.score[1] ? -1 : mag.score[1] > mag.score[0];
            snprintf(s, sizeof s, lead < 0 ? "Unentschieden!" : "%s gewinnt!", names[lead > 0]);
            mag_text_c(s, RW/2, 208, 2, lead < 0 ? WHITE : team[lead]);
            for (int k = 0; k < 2; k++) {
                mag_text_c(names[k], k ? 170 : 70, 250, 2, team[k]);
                snprintf(s, sizeof s, "%d", mag.score[k]); rtext_c(s, k ? 170 : 70, 276, 3, WHITE);
                snprintf(s, sizeof s, "%d von %d", mag.hits[k], DUEL_TURNS/2); mag_text_c(s, k ? 170 : 70, 310, 1, STONE);
            }
        } else {
            mag_text_c("Alle Federn weg!", RW/2, 208, 2, SALMON);
            snprintf(s, sizeof s, "%d", mag.score[0]); rtext_c(s, RW/2, 246, 4, WHITE);
            snprintf(s, sizeof s, "%d richtige Antworten", mag.hits[0]); mag_text_c(s, RW/2, 294, 1, STONE);
            if (mag.record) mag_text_c("Neuer Rekord!", RW/2, 316, 2, LIME);
        }
        if (mag.time > 1.5 && fmod(mag.time, 1.2) < .9) mag_text_c("START drücken", RW/2, 400, 2, YELLOW);
        return;
    }
    const Guess *g = &guesses[mag.kind == MAG_GUESS ? mag.id : 0];
    if (mag.phase == MAG_INTRO) {
        box(20, 200, 220, 300, mag.players == 2 ? team[who] : YELLOW); box(22, 202, 218, 298, BLACK);
        if (mag.players == 2) { snprintf(s, sizeof s, "%s ist dran", names[who]); mag_text_c(s, RW/2, 220, 2, team[who]); }
        else { snprintf(s, sizeof s, "Frage %d", mag.turn+1); mag_text_c(s, RW/2, 220, 2, WHITE); }
        mag_text_c(mag.kind == MAG_FLAG ? "Welche Flagge ist das?" : mag.kind == MAG_GUESS ? "Eine Schätzfrage" : "Vier Antworten, eine stimmt", RW/2, 262, 1, CREAM);
        return;
    }
    double part = mag.left/(mag.kind == MAG_GUESS ? MAG_GUESS_TIME : MAG_TIME);
    box(6, 158, 234, 165, BLACK); box(7, 159, 7+(int)(226*part), 164, part < .25 ? RED : part < .5 ? ORANGE : LIME);
    box(6, 170, 234, 312, BLACK); box(8, 172, 232, 310, CREAM); box(10, 174, 230, 308, WHITE);
    bool show = mag.phase == MAG_SHOW;
    if (show) {
        // The verdict takes the place of the question.
        int c = mag.good ? PINEGREEN : ROOF;
        const char *verdict = mag.picked < 0 ? "Zeit vorbei!" : mag.good ? mag.streak%3 == 1 ? "Richtig!" : mag.streak%3 == 2 ? "Genau!" : "Super!" : "Leider nein!";
        if (mag.kind == MAG_GUESS && mag.picked >= 0) verdict = mag.gained >= 370 ? "Volltreffer!" : mag.gained > 200 ? "Sehr nah dran!" : mag.good ? "Gut geschätzt!" : "Weit daneben!";
        mag_text_c(verdict, RW/2, 186, 2, c);
        snprintf(s, sizeof s, "+%d", mag.gained);
        if (mag.gained) rtext_c(s, RW/2, 210, 3, c);
        const char *fact = mag.kind == MAG_CHOICE ? questions[mag.id].fact : NULL;
        if (mag.kind == MAG_FLAG) put_flag(&flags[mag.id], 90, 240, 60, 40);
        else if (mag.kind == MAG_GUESS) { snprintf(s, sizeof s, "Es sind %d", g->right); if (!strcmp(g->unit, "Jahr")) snprintf(s, sizeof s, "Es war %d", g->right); mag_text_c(s, RW/2, 252, 2, BLACK); if (strcmp(g->unit, "Jahr")) mag_text_c(g->unit, RW/2, 278, 1, BLACK); }
        else if (fact) mag_wrap(fact, 214, RW/2, 271, mag_wrap(fact, 214, 0, 0, 2, -1) <= 3 ? 2 : 1, BLACK);
    } else if (mag.kind == MAG_FLAG) { mag_wrap("Zu welchem Land gehört diese Flagge?", 208, RW/2, 199, 1, BLACK); put_flag(&flags[mag.id], 60, 215, 120, 80); }
    else mag_wrap(mag.kind == MAG_GUESS ? g->ask : questions[mag.id].ask, 214, RW/2, 241, 2, BLACK);
    if (mag.kind == MAG_GUESS) {
        box(6, 318, 234, 492, BLACK); box(8, 320, 232, 490, NAVY);
        snprintf(s, sizeof s, "%d", mag.value); rtext_c(s, RW/2, 336, 5, YELLOW);
        mag_text_c(g->unit, RW/2, 384, 2*(strlen(g->unit) < 18 ? 1 : 0)+(strlen(g->unit) >= 18), WHITE);
        box(20, 420, 220, 424, STONE);
        double at = (double)(mag.value-g->from)/(g->to-g->from), real = (double)(g->right-g->from)/(g->to-g->from);
        if (show) { int x = 20+(int)(200*real); box(x-2, 408, x+3, 436, LIME); }
        int x = 20+(int)(200*at); box(x-5, 412, x+6, 432, BLACK); box(x-4, 413, x+5, 431, YELLOW);
        snprintf(s, sizeof s, "%d", g->from); rtext(s, 20, 440, 1, STONE); snprintf(s, sizeof s, "%d", g->to); rtext(s, 221-rtext_w(s, 1), 440, 1, STONE);
        if (!show) { mag_text_c("Flipper: verschieben", RW/2, 456, 1, CREAM); mag_text_c("START: festlegen", RW/2, 470, 1, CREAM); }
        return;
    }
    for (int k = 0; k < 4; k++) {
        int y = 317+k*46;
        bool right = mag_right(k), mine = k == mag.picked;
        int face = !show ? NAVY : right ? PINEGREEN : mine ? ROOF : TAR, rim = !show ? STONE : right ? LIME : mine ? SALMON : DARK;
        box(6, y, 234, y+42, BLACK); box(7, y+1, 233, y+41, rim); box(9, y+3, 231, y+39, face);
        put_button(24, y+21, k);
        const char *text = mag.kind == MAG_FLAG ? flags[mag.order[k]].land : questions[mag.id].answer[mag.order[k]];
        int size = mag_len(text, NULL) > 16 ? 1 : 2;
        mag_text(text, NULL, 42, y+(size == 2 ? 14 : 17), size, show && !right && !mine ? GREY : WHITE);
    }
}
