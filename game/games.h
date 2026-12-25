// The games on the flipper: which one is chosen, and what the menu shows of each.
enum { VOID_GAME, RACE_GAME, COMB_GAME, FLOE_GAME, ABYSS_GAME, GLIM_GAME, KETTLE_GAME, TUMP_GAME, MAGPIE_GAME, PLOP_GAME, UMZUG_GAME, GAMES };
static const struct { const char *file, *name, *about, *how[3]; } games[GAMES] = {
    { "void", "VOID", "Deep space pinball", { "Flippers flip", "START starts", "Hold LAUNCH to shoot the ball" } },
    { "race", "Grand Prix", "Two laps against seven rivals", { "Flippers steer", "START is the throttle", "LAUNCH is the brake" } },
    { "comb", "Comb", "Join four to make honey", { "Flippers move", "START turns", "LAUNCH drops" } },
    { "floe", "Floe", "Save them from the ice", { "Flippers fly", "Hold START to rise", "Hold LAUNCH for the rope" } },
    { "abyss", "Abyss", "Dive into the deep sea", { "Flippers move", "LAUNCH fires torpedoes", "START sends a sonar" } },
    { "glim", "Glim", "A firefly in the forest", { "Any button beats the wings", "Fly between vines and mushrooms", "Collect the dew" } },
    { "kettle", "Kettle", "Full steam ahead", { "Hold START for steam", "Collect sugar for the whistle", "LAUNCH blows it" } },
    { "tump", "Tump", "Three stars for the moon", { "Flippers walk", "LAUNCH digs down or sideways", "START digs and builds up" } },
    { "magpie", "Magpie", "Das Quiz auf Deutsch", { "Four buttons are four answers", "Flippers guess a number", "Alone or against each other" } },
    { "plop", "Plop", "Sumo frogs, for one or two", { "One flipper button each", "Hold to aim, let go to hop", "START opens the menu" } },
    { "umzug", "Umzug", "Pack den Wagen voll", { "Flippers move the furniture", "START turns, LAUNCH drops", "The piano crushes boxes" } },
};
static int app;                  // the chosen one
static bool fat(void) { return app != VOID_GAME; }     // drawn small and enlarged
static int *const states[GAMES] = { &game.state, &race.state, &comb.state, &floe.state, &aby.state, &glim.state, &ket.state, &tump.state, &mag.state, &plop.state, &van.state };
static const double *const times[GAMES] = { &game.time, &race.time, &comb.time, &floe.time, &aby.time, &glim.time, &ket.time, &tump.time, &mag.time, &plop.time, &van.time };
static int *const bests[GAMES] = { &game.hi, NULL, &comb.hi, &floe.hi, &aby.hi, &glim.hi, &ket.hi, &tump.hi, &mag.hi, &plop.hi, &van.hi };     // the race keeps lap times
static int play_state(void) { return *states[app]; }
static double state_time(void) { return *times[app]; }

static void load_choice(void) {
    FILE *f = data_file("game", "r");
    char word[16] = "";
    if (!f) return;
    if (fscanf(f, "%15s", word) == 1) for (int i = 0; i < GAMES; i++) if (!strcmp(word, games[i].file)) app = i;
    fclose(f);
}
// Ends whatever is running and goes to the title of the chosen game.
static void to_title(void) {
    if (game.state != ATTRACT) end_game(ATTRACT);
    race_title();
    comb_title();
    floe_title();
    aby_title();
    glim_title();
    ket_title();
    tump_title();
    mag_title();
    plop_title();
    van_title();
}
static void choose_game(int which) {
    to_title();
    app = which;
    FILE *f = persist_hi ? data_file("game", "w") : NULL;
    if (f) { fprintf(f, "%s\n", games[app].file); fclose(f); }
}

static void paint_fat(void) {
    if (app == COMB_GAME) paint_comb(); else if (app == FLOE_GAME) paint_floe(); else if (app == ABYSS_GAME) paint_abyss();
    else if (app == GLIM_GAME) paint_glim(); else if (app == KETTLE_GAME) paint_ket(); else if (app == TUMP_GAME) paint_tump(); else if (app == MAGPIE_GAME) paint_mag(); else if (app == PLOP_GAME) paint_plop(); else if (app == UMZUG_GAME) paint_van(); else paint_race();
}
// The small picture as it is, for a graphics chip that enlarges it.
static void small_pixels(Uint32 *px) {
    for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) *px++ = palette[rb[y][x]];
}
// The same, enlarged into the panel's own picture.
static void render_fat(void) {
    paint_fat();
    for (int y = 0; y < H; y++) {
        const uint8_t *from = rb[SDL_min(y/3, RH-1)];
        uint8_t *to = &buf[y*W];
        if (y%3) { memcpy(to, to-W, W); continue; }
        for (int x = 0; x < RW; x++) to[3*x] = to[3*x+1] = to[3*x+2] = from[x];
    }
}

// Pictures for the menu, taken of the real games once at the start: a part of the screen in
// its full width, from the line given here downwards.
enum { SHOT_W = 150, SHOT_H = 196, SHOT_PART = SHOT_H*W/SHOT_W };
static const short shot_top[GAMES] = { [VOID_GAME] = 110, [RACE_GAME] = 330, [COMB_GAME] = 560, [FLOE_GAME] = 500, [ABYSS_GAME] = 110, [GLIM_GAME] = 130,
                                       [KETTLE_GAME] = 380, [TUMP_GAME] = 110, [MAGPIE_GAME] = 110, [PLOP_GAME] = 300, [UMZUG_GAME] = 480 };
static Uint32 shots[GAMES][SHOT_H][SHOT_W];
static void take_shot(int which) {
    for (int y = 0; y < SHOT_H; y++) for (int x = 0; x < SHOT_W; x++) {
        // The average of every panel pixel that falls into this one.
        unsigned sum[3] = { 0 }, n = 0;
        for (int v = shot_top[which]+y*SHOT_PART/SHOT_H; v < shot_top[which]+(y+1)*SHOT_PART/SHOT_H; v++) for (int u = x*W/SHOT_W; u < (x+1)*W/SHOT_W; u++, n++) {
            Uint32 c = palette[buf[v*W+u]];
            sum[0] += c>>16 & 255; sum[1] += c>>8 & 255; sum[2] += c & 255;
        }
        shots[which][y][x] = 0xFF000000u | sum[0]/n<<16 | sum[1]/n<<8 | sum[2]/n;
    }
}
static void demo_race(void) {
    start_race();
    for (int i = 0; i < 120*24; i++) {
        int dir;
        bool gas, brake;
        robot(1, &dir, &gas, &brake);
        race_step((bool[PAD_COUNT]){ [PAD_LEFT] = dir < 0, [PAD_RIGHT] = dir > 0, [PAD_START] = gas, [PAD_LAUNCH] = brake }, RACE_DT);
    }
}
static void demo_comb(void) {
    start_comb();
    comb.seed = 5; comb.count = 0; comb.next = draw_trio(); next_trio();
    memset(comb.cell, 0, sizeof comb.cell);
    int filled = 0;
    for (int i = 0; i < 300 && comb.state == PLAYING && filled < 44; i++) {
        // Careless at first, so that the comb fills up.
        if (i%3 == 0) comb_robot(); else { comb.now.c = 1+(i*4)%7; comb.now.turn = i%6; }
        comb_settle();
        filled = 0;
        for (int k = 0; k < COMB_W*COMB_H; k++) filled += comb.cell[k/COMB_W][k%COMB_W] != 0;
    }
    comb.now.r = 2; comb.msg_t = 0;
}
static void demo_floe(void) {
    start_floe();
    floe.seed = 7;
    bool b[PAD_COUNT];
    for (int i = 0; i < 60*90 && (animals(IN_BASKET) < 3 || fabs(floe.x-HOME_X) < 200) && floe.state == PLAYING; i++) { floe_robot(b); floe_input(b, false, 1/60.); }
    floe.msg_t = floe.safe = 0;
}
static void demo_abyss(void) {
    start_abyss();
    aby.seed = 11;
    bool b[PAD_COUNT];
    // Until a few creatures dive; nothing can happen to the submarine.
    for (int i = 0; i < 60*60; i++) {
        int out = 0;
        for (int k = 0; k < SHOAL; k++) out += aby.fish[k].state == DIVING && aby.fish[k].t > 1 && aby.fish[k].y < 400;
        if (out >= 2) break;
        aby.safe = 1;
        aby_robot(b);
        b[PAD_START] = false;
        b[PAD_LAUNCH] &= i%50 < 20;                    // leave some of them
        aby_input(b, false, 1/60.);
    }
    aby.safe = aby.msg_t = 0;
}
static void demo_glim(void) {
    start_glim();
    glim.seed = 21;
    for (int i = 0; i < 120*60 && glim.state == PLAYING && (glim.score < 6 || glim.gate[0].x < 140 || glim.gate[0].x > 170); i++) {
        bool b[PAD_COUNT] = { [PAD_START] = !glim.was[PAD_START] && glim_robot() };
        glim_input(b, false, 1/120.);
    }
    glim.msg_t = 0;
}
static void demo_ket(void) {
    start_ket();
    ket.seed = 3;
    bool b[PAD_COUNT];
    for (int i = 0; i < 60*60 && ket.state == PLAYING; i++) {
        int near = 0;
        for (int k = 0; k < THINGS; k++) near += ket.thing[k].kind && ket.thing[k].x > 100 && ket.thing[k].x < 200;
        if (ket.score > 110 && near && ket.y < 330 && ket.steam) break;
        ket_robot(b);
        ket_input(b, false, 1/60.);
    }
    ket.msg_t = 0;
}
static void demo_tump(void) {
    start_tump();
    tump.seed = 9; new_ground();
    bool b[PAD_COUNT];
    // Until it has found copper just below the grass.
    for (int i = 0; i < 60*60 && tump.state == PLAYING && (tump.copper < 4 || tump.r > GRASS+9); i++) { tump_robot(b); tump_input(b, false, 1/60.); }
    tump.msg_t = 0;
}
static void demo_mag(void) {
    const bool none[PAD_COUNT] = { false };
    int players = mag.players;
    mag.players = 1;
    start_mag();
    mag.kind = MAG_CHOICE; mag.id = 0; mag.turn = 5; mag.score[0] = 1240; mag.treasures = 5;
    for (int k = 0; k < 4; k++) mag.order[k] = (k+2)%4;
    for (int i = 0; i < 60*4; i++) mag_input(none, false, 1/60.);
    memset(mag.used_q, 0, sizeof mag.used_q); memset(mag.used_g, 0, sizeof mag.used_g); memset(mag.used_f, 0, sizeof mag.used_f);
    mag.players = players;
}
static void demo_plop(void) {
    plop.players = 2;
    start_plop();
    plop.seed = 4; plop.wins[0] = 2; plop.wins[1] = 1;
    for (int i = 0; i < 60*20; i++) {
        bool b[PAD_COUNT] = { false };
        const Frog *f = plop.frog;
        if (plop.phase == PLOP_FIGHT && plop.t > 2 && f[0].load > .5 && f[1].state == PLOP_SIT) break;
        if (plop.phase == PLOP_FIGHT) { b[PAD_LEFT] = plop_robot(0, .6, 1/60.); b[PAD_RIGHT] = plop_robot(1, .6, 1/60.); }
        plop_input(b, false, 1/60.);
    }
}
static void demo_van(void) {
    start_van();
    van.seed = 12; van.left = 0; van.next = van_draw(); van_next();
    for (int i = 0; i < 60 && van.state == PLAYING; i++) {
        van_robot();
        if (i%4 == 3) van.now.x = SDL_max(0, van.now.x-1);              // careless, so that something piles up
        if (!van_fits(&van.now)) van_robot();
        van_settle();
        int tall = 0;
        for (int y = 0; y < VAN_H; y++) for (int x = 0; x < VAN_W; x++) tall += van.cell[y][x].kind != NO_LOAD;
        if (tall > 44 && i > 14) break;
    }
    van_robot(); van.now.y = 3; van.msg_t = van.cheer = van.thud = 0;
    for (size_t i = 0; i < SDL_arraysize(van.bit); i++) van.bit[i].life = 0;
}
// Call it before anyone plays: it uses the games' own state and then cleans up.
static void take_shots(void) {
    bool keep = persist_hi;
    int hi = game.hi, best = comb.hi, most = floe.hi, top = aby.hi, bright = glim.hi, hot = ket.hi, high = tump.hi, wise = mag.hi, dry = plop.hi, packed = van.hi, choice = race.choice, chosen = app;
    persist_hi = false;
    start_game(); launch(.55);
    for (int i = 0; i < 1420; i++) step(SUB_DT);
    render(0); take_shot(VOID_GAME);
    app = RACE_GAME; race.choice = MONACO;
    demo_race(); render_fat(); take_shot(RACE_GAME);
    app = COMB_GAME;
    demo_comb(); render_fat(); take_shot(COMB_GAME);
    app = FLOE_GAME;
    demo_floe(); render_fat(); take_shot(FLOE_GAME);
    app = ABYSS_GAME;
    demo_abyss(); render_fat(); take_shot(ABYSS_GAME);
    app = GLIM_GAME;
    demo_glim(); render_fat(); take_shot(GLIM_GAME);
    app = KETTLE_GAME;
    demo_ket(); render_fat(); take_shot(KETTLE_GAME);
    app = TUMP_GAME;
    demo_tump(); render_fat(); take_shot(TUMP_GAME);
    app = MAGPIE_GAME;
    demo_mag(); render_fat(); take_shot(MAGPIE_GAME);
    app = PLOP_GAME;
    demo_plop(); render_fat(); take_shot(PLOP_GAME);
    plop.players = 1;
    app = UMZUG_GAME;
    demo_van(); render_fat(); take_shot(UMZUG_GAME);
    to_title();
    game.hi = hi; comb.hi = best; floe.hi = most; aby.hi = top; glim.hi = bright; ket.hi = hot; tump.hi = high; mag.hi = wise; plop.hi = dry; van.hi = packed; race.choice = choice; app = chosen;
    memset(voices, 0, sizeof voices);                  // nobody should hear it
    persist_hi = keep;
}
