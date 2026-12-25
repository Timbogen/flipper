// The menu: the games first, and the settings behind a button of their own. Opened with LAUNCH on the title screen, with START during a
// game (which pauses it) or with the three bars in the corner. It works with the
// four arcade buttons alone; a touchscreen or mouse can tap the same items.
// Everything outside the game goes through a helper program (--settings PATH,
// os/.../usr/bin/flipper-wifi on the Pi), which runs in the background:
//   status            prints "key<TAB>value" lines
//   scan              prints "signal<TAB>secure|open<TAB>ssid" lines
//   connect           reads the SSID and password as two lines, prints a result
//   updates on|off
//   update            starts looking for a new version; status reports how it goes
//   poweroff
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/input.h>
#include <sys/ioctl.h>
#endif

// 5x7 font for ASCII 32 to 126, one byte per column, lowest bit on top.
static const uint8_t font5[95][5] = {
    {0,0,0,0,0},{0,0,0x5f,0,0},{0,7,0,7,0},{0x14,0x7f,0x14,0x7f,0x14},{0x24,0x2a,0x7f,0x2a,0x12},
    {0x23,0x13,8,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0,8,7,3,0},{0,0x1c,0x22,0x41,0},{0,0x41,0x22,0x1c,0},
    {0x2a,0x1c,0x7f,0x1c,0x2a},{8,8,0x3e,8,8},{0,0x80,0x70,0x30,0},{8,8,8,8,8},{0,0,0x60,0x60,0},
    {0x20,0x10,8,4,2},{0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4d,0x33},
    {0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3c,0x4a,0x49,0x49,0x31},{0x41,0x21,0x11,9,7},{0x36,0x49,0x49,0x49,0x36},
    {0x46,0x49,0x49,0x29,0x1e},{0,0,0x14,0,0},{0,0x40,0x34,0,0},{0,8,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},
    {0,0x41,0x22,0x14,8},{2,1,0x59,9,6},{0x3e,0x41,0x5d,0x59,0x4e},{0x7c,0x12,0x11,0x12,0x7c},{0x7f,0x49,0x49,0x49,0x36},
    {0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x41,0x3e},{0x7f,0x49,0x49,0x49,0x41},{0x7f,9,9,9,1},{0x3e,0x41,0x41,0x51,0x73},
    {0x7f,8,8,8,0x7f},{0,0x41,0x7f,0x41,0},{0x20,0x40,0x41,0x3f,1},{0x7f,8,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
    {0x7f,2,0x1c,2,0x7f},{0x7f,4,8,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},{0x7f,9,9,9,6},{0x3e,0x41,0x51,0x21,0x5e},
    {0x7f,9,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},{3,1,0x7f,1,3},{0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},
    {0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,8,0x14,0x63},{3,4,0x78,4,3},{0x61,0x59,0x49,0x4d,0x43},{0,0x7f,0x41,0x41,0},
    {2,4,8,0x10,0x20},{0,0x41,0x41,0x7f,0},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40},{0,3,7,8,0},
    {0x20,0x54,0x54,0x78,0x40},{0x7f,0x28,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x28},{0x38,0x44,0x44,0x28,0x7f},{0x38,0x54,0x54,0x54,0x18},
    {0,8,0x7e,9,2},{0x18,0xa4,0xa4,0x9c,0x78},{0x7f,8,4,4,0x78},{0,0x44,0x7d,0x40,0},{0x20,0x40,0x40,0x3d,0},
    {0x7f,0x10,0x28,0x44,0},{0,0x41,0x7f,0x40,0},{0x7c,4,0x78,4,0x78},{0x7c,8,4,4,0x78},{0x38,0x44,0x44,0x44,0x38},
    {0xfc,0x18,0x24,0x24,0x18},{0x18,0x24,0x24,0x18,0xfc},{0x7c,8,4,4,8},{0x48,0x54,0x54,0x54,0x24},{4,4,0x3f,0x44,0x24},
    {0x3c,0x40,0x40,0x20,0x7c},{0x1c,0x20,0x40,0x20,0x1c},{0x3c,0x40,0x30,0x40,0x3c},{0x44,0x28,0x10,0x28,0x44},{0x4c,0x90,0x90,0x90,0x7c},
    {0x44,0x64,0x54,0x4c,0x44},{0,8,0x36,0x41,0},{0,0,0x77,0,0},{0,0x41,0x36,8,0},{2,1,2,4,2} };

// Characters on screen: UTF-8 sequences count and show as one '?'.
static int type_w(const char *s, int sc) {
    int n = 0;
    for (; *s; s++) n += ((unsigned char)*s & 0xc0) != 0x80;
    return n ? (6*n-1)*sc : 0;
}
static void type(const char *s, int x, int y, int sc, int c) {
    for (; *s; s++) {
        unsigned char ch = (unsigned char)*s;
        if ((ch & 0xc0) == 0x80) continue;
        if (ch < 32 || ch > 126) ch = '?';
        for (int i = 0; i < 5; i++) for (int j = 0; j < 8; j++)
            if (font5[ch-32][i] >> j & 1) fill(x+i*sc, y+j*sc, x+(i+1)*sc, y+(j+1)*sc, c);
        x += 6*sc;
    }
}
static void type_c(const char *s, int cx, int y, int sc, int c) { type(s, cx-type_w(s,sc)/2, y, sc, c); }

// ---------------------------------------------------------------------------
// Helper program, one job at a time
// ---------------------------------------------------------------------------
enum { JOB_NONE, JOB_STATUS, JOB_SCAN, JOB_CONNECT, JOB_UPDATES, JOB_UPDATE, JOB_POWEROFF };
static const char *helper;
static struct { int kind, fd, len; pid_t pid; char out[8192]; } job;

static bool job_start(int kind, const char *cmd, const char *arg, const char *input) {
    int in[2], out[2];
    if (job.kind || pipe(in)) return false;
    if (pipe(out)) { close(in[0]); close(in[1]); return false; }
    pid_t pid = fork();
    if (pid == 0) {
        dup2(in[0], 0); dup2(out[1], 1);
        for (int fd = 3; fd < 256; fd++) close(fd);
        execl(helper, helper, cmd, arg, (char *)NULL);
        _exit(127);
    }
    close(in[0]); close(out[1]);
    if (pid > 0 && input) {
        // Far below the pipe's capacity, so this cannot block.
        if (write(in[1], input, strlen(input)) < 0) perror("settings helper");
    }
    close(in[1]);
    if (pid < 0) { close(out[0]); return false; }
    fcntl(out[0], F_SETFL, O_NONBLOCK);
    fcntl(out[0], F_SETFD, FD_CLOEXEC);
    job.kind = kind; job.fd = out[0]; job.pid = pid; job.len = 0;
    return true;
}
// Returns the kind of a job that has just finished, with its text in job.out.
static int job_poll(void) {
    if (!job.kind) return JOB_NONE;
    for (;;) {
        char spill[256];
        int room = (int)sizeof job.out - 1 - job.len;
        ssize_t n = room ? read(job.fd, job.out+job.len, room) : read(job.fd, spill, sizeof spill);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) return JOB_NONE;
        if (n <= 0) break;
        if (room) job.len += (int)n;
    }
    close(job.fd);
    waitpid(job.pid, NULL, 0);
    job.out[job.len] = 0;
    int kind = job.kind;
    job.kind = JOB_NONE;
    return kind;
}

// ---------------------------------------------------------------------------
// Menu state
// ---------------------------------------------------------------------------
enum { MENU_CLOSED, MENU_MAIN, MENU_NETWORKS, MENU_KEYS, MENU_CONNECTING, MENU_RESULT, MENU_CONFIRM, MENU_OFF, MENU_GAMES };
enum { DO_NONE, DO_CLOSE, DO_WIFI, DO_UPDATES, DO_SCAN, DO_MAIN, DO_NETWORK, DO_KEY, DO_SHIFT, DO_SYMBOLS,
       DO_DELETE, DO_NETWORKS, DO_CONNECT, DO_KEYS, DO_UPDATE, DO_ASK, DO_GAMES, DO_PICK, DO_GAME, DO_LEAVE, DO_RESET, DO_OFF };
#define MAX_NETS 9
#define GAMES_Y 250
#define RESUME_TIME 1.8        // countdown before a paused ball moves again
#define MENU_TIMEOUT 180       // back to the title after this many idle seconds
typedef struct { int x, y, w, h, act, arg, bars; bool busy; char label[40], value[40]; } Item;
typedef struct { char ssid[33]; int signal; bool secure; } Net;
static struct {
    int screen, focus, count, nets, page;   // page: 0 lower case, 1 upper case, 2 symbols
    Item items[64];
    Net net[MAX_NETS], chosen;
    bool scanning, updates, toggle, stale, look, off;
    int ask;                                // the action MENU_CONFIRM is about
    char update[16];
    char pass[64], ssid[33], ip[40], version[32], result[48], detail[48];
    int pick;                               // the game chosen on MENU_GAMES
    double idle, refresh, hold, clock, resume, both;
    bool was[PAD_COUNT];
} menu;

static bool settings_open(void) { return menu.screen != MENU_CLOSED; }

// wpa_supplicant prints unusual bytes as \xNN, \" and so on.
static void unescape(char *to, size_t size, const char *from) {
    size_t n = 0;
    while (*from && n+1 < size) {
        char c = *from++;
        if (c == '\\' && *from) {
            c = *from++;
            unsigned byte;
            if (c == 'x' && sscanf(from, "%2x", &byte) == 1 && from[0] && from[1]) { c = (char)byte; from += 2; }
            else if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r';
            else if (c == 't') c = '\t';
            else if (c == 'e') c = 27;
        }
        to[n++] = c;
    }
    to[n] = 0;
}

static Item *add_item(int x, int y, int w, int h, int act, int arg, const char *label) {
    static Item spare;
    Item *it = menu.count < (int)SDL_arraysize(menu.items) ? &menu.items[menu.count++] : &spare;
    *it = (Item){ .x = x, .y = y, .w = w, .h = h, .act = act, .arg = arg, .bars = -1 };
    snprintf(it->label, sizeof it->label, "%s", label);
    return it;
}
static Item *add_row(int i, int act, int arg, const char *label) {
    return add_item(40, 300+i*100, W-80, 84, act, arg, label);
}

static const char *update_text(void) {
    static const char *const texts[][2] = {
        { "checking", "Checking" }, { "downloading", "Downloading" }, { "installing", "Installing" },
        { "restart", "Restarts when idle" }, { "current", "Up to date" }, { "offline", "No connection" },
        { "failed", "Did not work" }, { "dev", "Test version" },
    };
    if (menu.look) return texts[0][1];
    for (size_t i = 0; i < SDL_arraysize(texts); i++) if (!strcmp(menu.update, texts[i][0])) return texts[i][1];
    return "";
}

static const char *reset_text(void) { return app == RACE_GAME ? "Reset lap times" : "Reset high score"; }

// The items of the current screen, in the order the flippers step through.
static void layout(void) {
    menu.count = 0;
    if (menu.screen == MENU_MAIN) {
        bool playing = play_state() == PLAYING;
        int row = 0;
        if (playing) add_row(row++, DO_ASK, DO_LEAVE, "Leave the game");
        Item *it = add_row(row++, DO_WIFI, 0, "Wi-Fi");
        snprintf(it->value, sizeof it->value, "%s", menu.stale ? "" : menu.ssid[0] ? menu.ssid : "Not connected");
        it->busy = menu.stale;
        it = add_row(row++, DO_UPDATES, 0, "Automatic updates");
        snprintf(it->value, sizeof it->value, "%s", menu.stale ? "" : menu.updates ? "On" : "Off");
        it->busy = menu.stale;
        it = add_row(row++, DO_UPDATE, 0, "Update now");
        snprintf(it->value, sizeof it->value, "%s", update_text());
        it->busy = menu.look || !strcmp(menu.update, "checking") || !strcmp(menu.update, "downloading") || !strcmp(menu.update, "installing");
        it = add_row(row++, DO_ASK, DO_RESET, reset_text());
        if (app != RACE_GAME) snprintf(it->value, sizeof it->value, "%d", *bests[app]);
        add_row(row++, DO_ASK, DO_OFF, "Switch off");
        add_row(row, DO_GAMES, 0, "Back to the games");
    } else if (menu.screen == MENU_CONFIRM) {
        add_row(4, menu.ask == DO_GAME ? DO_GAMES : DO_MAIN, 0, "Cancel");
        add_row(5, menu.ask, menu.pick, menu.ask == DO_GAME ? "Change the game" : menu.ask == DO_LEAVE ? "Leave the game" :
                menu.ask == DO_RESET ? reset_text() : "Switch off");
    } else if (menu.screen == MENU_GAMES) {
        int cols = 4, gap = 24, step = SHOT_W+gap;
        for (int i = 0; i < GAMES; i++)                // a shorter last row stays in the middle
            add_item((W-SDL_min(cols, GAMES-i/cols*cols)*step+gap)/2+i%cols*step, GAMES_Y+i/cols*(SHOT_H+70), SHOT_W, SHOT_H+44, DO_PICK, i, games[i].name);
        add_item(40, 1290, 312, 84, DO_MAIN, 0, "Settings");
        add_item(368, 1290, 312, 84, DO_CLOSE, 0, play_state() == PLAYING ? "Continue" : "Back");
    } else if (menu.screen == MENU_NETWORKS) {
        for (int i = 0; i < menu.nets; i++) {
            Item *it = add_row(i, DO_NETWORK, i, menu.net[i].ssid);
            it->bars = menu.net[i].signal > -55 ? 4 : menu.net[i].signal > -67 ? 3 : menu.net[i].signal > -78 ? 2 : 1;
            if (!menu.net[i].secure) snprintf(it->value, sizeof it->value, "Open");
        }
        if (!menu.scanning) add_row(menu.nets, DO_SCAN, 0, "Search again");
        add_row(menu.nets + !menu.scanning, DO_MAIN, 0, "Back");
    } else if (menu.screen == MENU_KEYS) {
        static const char *const pages[3][4] = {
            { "1234567890", "qwertzuiop", "asdfghjkl-", "yxcvbnm._@" },
            { "1234567890", "QWERTZUIOP", "ASDFGHJKL-", "YXCVBNM._@" },
            { "!\"#$%&'()*", "+,-./:;<=>", "?@[\\]^_`{|", "}~" },
        };
        for (int r = 0; r < 4; r++) for (int k = 0; pages[menu.page][r][k]; k++)
            add_item(22+k*68, 620+r*100, 62, 90, DO_KEY, pages[menu.page][r][k], (char[]){ pages[menu.page][r][k], 0 });
        add_item(22, 1020, 220, 90, DO_SHIFT, 0, menu.page == 1 ? "abc" : "ABC");
        add_item(250, 1020, 220, 90, DO_SYMBOLS, 0, menu.page == 2 ? "abc" : "#+=");
        add_item(478, 1020, 218, 90, DO_KEY, ' ', "Space");
        add_item(22, 1120, 220, 90, DO_DELETE, 0, "Delete");
        add_item(250, 1120, 220, 90, DO_NETWORKS, 0, "Cancel");
        add_item(478, 1120, 218, 90, DO_CONNECT, 0, "Connect");
    } else if (menu.screen == MENU_RESULT) {
        bool ok = !strcmp(menu.result, "Connected");
        int row = 4;
        if (!ok) add_row(row++, menu.chosen.secure ? DO_KEYS : DO_CONNECT, 0, "Try again");
        add_row(row, ok ? DO_MAIN : DO_NETWORKS, 0, ok ? "Done" : "Choose another network");
    }
    if (menu.focus >= menu.count) menu.focus = SDL_max(0, menu.count-1);
}
static void show(int screen, int focus) {
    menu.screen = screen;
    menu.focus = focus;
    layout();
}
static void refresh_status(void) {
    if (job_start(JOB_STATUS, "status", NULL, NULL)) menu.refresh = 0;
}
static void scan(void) {
    menu.nets = 0;
    menu.scanning = true;             // starts as soon as the helper is free
    show(MENU_NETWORKS, 0);
}
static void open_settings(void) {
    if (!helper) return;
    menu.stale = true;
    menu.idle = menu.resume = 0;
    memset(menu.pass, 0, sizeof menu.pass);
    refresh_status();
    show(MENU_GAMES, app);
}
static void act(const Item *it) {
    size_t n = strlen(menu.pass);
    int focus = menu.focus;
    sfx_tick();
    switch (it->act) {
    case DO_CLOSE:
        menu.screen = MENU_CLOSED;
        menu.resume = play_state() == PLAYING && (fat() || !in_lane()) ? RESUME_TIME : 0;
        memset(menu.pass, 0, sizeof menu.pass); break;
    case DO_MAIN: menu.refresh = 9; show(MENU_MAIN, 0); break;
    case DO_WIFI: case DO_SCAN: scan(); break;
    case DO_NETWORKS: show(MENU_NETWORKS, 0); break;
    case DO_UPDATES:
        if (!menu.stale) menu.toggle = menu.stale = true;   // starts as soon as the helper is free
        layout();
        break;
    case DO_UPDATE: menu.look = true; layout(); break;      // starts as soon as the helper is free
    case DO_ASK: menu.ask = it->arg; show(MENU_CONFIRM, 0); break;
    case DO_GAMES: show(MENU_GAMES, app); break;
    case DO_PICK:
        // Changing ends a running game, so that asks first.
        menu.pick = it->arg;
        if (menu.pick == app) act(&(Item){ .act = DO_CLOSE });
        else if (play_state() == PLAYING) { menu.ask = DO_GAME; show(MENU_CONFIRM, 0); }
        else act(&(Item){ .act = DO_GAME, .arg = menu.pick });
        break;
    case DO_GAME: choose_game(it->arg); menu.screen = MENU_CLOSED; break;
    case DO_LEAVE:
        to_title();
        menu.screen = MENU_CLOSED; break;
    case DO_RESET:
        if (app == COMB_GAME) { comb.hi = 0; save_comb(); }
        else if (app == FLOE_GAME) { floe.hi = 0; save_floe(); }
        else if (app == ABYSS_GAME) { aby.hi = 0; save_abyss(); }
        else if (app == GLIM_GAME) { glim.hi = 0; save_glim(); }
        else if (app == KETTLE_GAME) { ket.hi = 0; save_ket(); }
        else if (app == TUMP_GAME) { tump.hi = 0; save_tump(); }
        else if (app == MAGPIE_GAME) { mag.hi = 0; save_mag(); }
        else if (app == PLOP_GAME) { plop.hi = 0; save_plop(); }
        else if (app == UMZUG_GAME) { van.hi = 0; save_van(); }
        else if (app == RACE_GAME) {
            memset(race.best_lap, 0, sizeof race.best_lap); memset(race.best_race, 0, sizeof race.best_race);
            save_times();
        } else { game.hi = 0; save_hi(); }
        show(MENU_MAIN, 0); break;
    case DO_OFF: menu.off = true; show(MENU_OFF, 0); break;
    case DO_NETWORK:
        menu.chosen = menu.net[it->arg];
        memset(menu.pass, 0, sizeof menu.pass);
        menu.page = 0;
        if (menu.chosen.secure) show(MENU_KEYS, 10); else show(MENU_CONNECTING, 0);
        break;
    case DO_KEYS: show(MENU_KEYS, 10); break;
    case DO_KEY: if (n+1 < sizeof menu.pass) { menu.pass[n] = (char)it->arg; menu.pass[n+1] = 0; } break;
    case DO_DELETE: if (n) menu.pass[n-1] = 0; break;
    case DO_SHIFT: case DO_SYMBOLS: {
        int which = it->act;
        menu.page = which == DO_SHIFT ? menu.page != 1 : menu.page == 2 ? 0 : 2;
        layout();
        for (int i = 0; i < menu.count; i++) if (menu.items[i].act == which) focus = i;
        menu.focus = focus;
        break;
    }
    case DO_CONNECT: if (n >= 8 || !menu.chosen.secure) show(MENU_CONNECTING, 0); break;
    }
}

static void finish_job(int kind) {
    char *save = NULL;
    if (kind == JOB_STATUS) {
        menu.ssid[0] = menu.ip[0] = menu.update[0] = 0;
        for (char *l = strtok_r(job.out, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
            char *v = strchr(l, '\t');
            if (!v) continue;
            *v++ = 0;
            if (!strcmp(l, "ssid")) unescape(menu.ssid, sizeof menu.ssid, v);
            else if (!strcmp(l, "ip")) snprintf(menu.ip, sizeof menu.ip, "%s", v);
            else if (!strcmp(l, "version")) snprintf(menu.version, sizeof menu.version, "%s", v);
            else if (!strcmp(l, "update")) snprintf(menu.update, sizeof menu.update, "%s", v);
            else if (!strcmp(l, "updates")) menu.updates = !strcmp(v, "on");
        }
        menu.stale = menu.toggle;
    } else if (kind == JOB_UPDATES || kind == JOB_UPDATE) {
        refresh_status();
    } else if (kind == JOB_SCAN) {
        menu.scanning = false;
        menu.nets = 0;
        for (char *l = strtok_r(job.out, "\n", &save); l && menu.nets < MAX_NETS; l = strtok_r(NULL, "\n", &save)) {
            char *sec = strchr(l, '\t'), *name = sec ? strchr(sec+1, '\t') : NULL;
            if (!name) continue;
            Net net = { .signal = atoi(l), .secure = !strncmp(sec+1, "secure", 6) };
            unescape(net.ssid, sizeof net.ssid, name+1);
            bool known = !net.ssid[0] || strpbrk(net.ssid, "\r\n");
            for (int i = 0; i < menu.nets; i++) known |= !strcmp(menu.net[i].ssid, net.ssid);
            if (!known) menu.net[menu.nets++] = net;    // strongest first
        }
        if (menu.screen == MENU_NETWORKS) show(MENU_NETWORKS, 0);
    } else if (kind == JOB_CONNECT) {
        job.out[strcspn(job.out, "\n")] = 0;
        const char *title = "Could not connect", *detail = "Please try again";
        if (!strcmp(job.out, "ok")) { title = "Connected"; detail = "Saved for next time"; }
        else if (!strcmp(job.out, "noaddress")) { title = "No address"; detail = "The router did not answer"; }
        else if (!strcmp(job.out, "password")) { title = "Wrong password"; detail = "Check upper and lower case"; }
        else if (!strcmp(job.out, "refused")) { title = "Router refused"; detail = "It did not let the flipper in"; }
        else if (!strcmp(job.out, "notfound")) { title = "Network not found"; detail = "It may be too far away"; }
        snprintf(menu.result, sizeof menu.result, "%s", title);
        snprintf(menu.detail, sizeof menu.detail, "%s", detail);
        menu.stale = true;
        menu.refresh = 9;
        show(MENU_RESULT, 0);
    }
}

static void move_focus(int dir) {
    if (menu.count) menu.focus = (menu.focus+dir+menu.count) % menu.count;
}
// LAUNCH on the keyboard: the nearest key in the next row, back to the top at the end.
static void next_row(void) {
    const Item *from = &menu.items[menu.focus];
    int row = 1<<30, best = 0, gap = 1<<30, mid = from->x+from->w/2;
    for (int i = 0; i < menu.count; i++) if (menu.items[i].y > from->y) row = SDL_min(row, menu.items[i].y);
    if (row == 1<<30) row = menu.items[0].y;
    for (int i = 0; i < menu.count; i++) {
        const Item *it = &menu.items[i];
        int d = abs(it->x+it->w/2-mid);
        if (it->y == row && d < gap) { gap = d; best = i; }
    }
    menu.focus = best;
}

// Buttons as held right now. Left and right repeat while held.
static void settings_input(const bool *b, double dt) {
    bool hit[PAD_COUNT];
    for (int i = 0; i < PAD_COUNT; i++) {
        hit[i] = b[i] && !menu.was[i];
        menu.was[i] = b[i];
        if (b[i]) menu.idle = 0;
    }
    if (!settings_open()) {
        // LAUNCH shoots the ball during a game. Right after one it may still be meant for it.
        bool playing = play_state() == PLAYING;
        // The other games need START and LAUNCH themselves, so there it takes both flippers.
        // Two players hold those all the time in Plop, which has START to spare.
        bool flips = fat() && app != PLOP_GAME;
        menu.both = flips && playing && b[PAD_LEFT] && b[PAD_RIGHT] ? menu.both+dt : 0;
        if (flips && playing ? menu.both > 1 : playing ? hit[PAD_START] :
            hit[PAD_LAUNCH] && (play_state() == ATTRACT || state_time() > (fat() ? 3 : 1))) open_settings();
        return;
    }
    int dir = b[PAD_RIGHT] - b[PAD_LEFT];
    if (hit[PAD_LEFT] || hit[PAD_RIGHT]) { menu.hold = -.4; move_focus(dir); }
    else if (dir) for (menu.hold += dt; menu.hold > 0; menu.hold -= .09) move_focus(dir);
    if (hit[PAD_START] && menu.count) act(&menu.items[menu.focus]);
    else if (hit[PAD_LAUNCH]) {
        if (menu.screen == MENU_KEYS) next_row();
        else if (menu.screen == MENU_GAMES) act(&(Item){ .act = DO_CLOSE });
        else if (menu.screen == MENU_MAIN || (menu.screen == MENU_CONFIRM && menu.ask == DO_GAME)) act(&(Item){ .act = DO_GAMES });
        else if (menu.screen == MENU_NETWORKS || menu.screen == MENU_CONFIRM) act(&(Item){ .act = DO_MAIN });
        else if (menu.screen == MENU_RESULT) act(&menu.items[menu.count-1]);
    }
}
#define HINT_Y 1500
static void settings_tap(double x, double y) {
    menu.idle = 0;
    if (!settings_open()) {
        if ((x > W-120 && y < HEADER) || (y > HINT_Y-40 && play_state() == ATTRACT)) open_settings();
        return;
    }
    for (int i = 0; i < menu.count; i++) {
        Item it = menu.items[i];
        if (x < it.x || y < it.y || x >= it.x+it.w || y >= it.y+it.h) continue;
        menu.focus = i;
        act(&it);
        return;
    }
}

// True while the game must stand still: menu open, or counting down after it.
static bool settings_pause(double dt) {
    if (play_state() != PLAYING) return false;
    if (settings_open()) return true;
    if (menu.resume <= 0) return false;
    menu.resume -= dt;
    return true;
}

static void settings_step(double dt) {
    menu.clock += dt;
    int done = job_poll();
    if (done) finish_job(done);
    if (!settings_open()) return;
    menu.idle += dt;
    menu.refresh += dt;
    if (menu.screen == MENU_OFF) {
        menu.idle = 0;
        if (menu.off && !job.kind) menu.off = !job_start(JOB_POWEROFF, "poweroff", NULL, NULL);
    } else if (menu.screen == MENU_CONNECTING) {
        menu.idle = 0;
        if (!job.kind) {
            char input[128];
            snprintf(input, sizeof input, "%s\n%s\n", menu.chosen.ssid, menu.chosen.secure ? menu.pass : "");
            job_start(JOB_CONNECT, "connect", NULL, input);
            memset(input, 0, sizeof input);
        }
    } else if (menu.toggle && !job.kind) {
        menu.toggle = !job_start(JOB_UPDATES, "updates", menu.updates ? "off" : "on", NULL);
    } else if (menu.look && !job.kind) {
        menu.look = !job_start(JOB_UPDATE, "update", NULL, NULL);
        if (!menu.look) strcpy(menu.update, "checking");
    } else if (menu.scanning && !job.kind) job_start(JOB_SCAN, "scan", NULL, NULL);
    else if (menu.screen == MENU_MAIN && menu.refresh > 3) refresh_status();
    layout();
    if (menu.idle > MENU_TIMEOUT && play_state() != PLAYING) act(&(Item){ .act = DO_CLOSE });
}

// Eight squares in a ring, a bright tail of three running clockwise. x and y are
// the middle, sc is a third of the width.
static void draw_spinner(int x, int y, int sc, int c) {
    static const int8_t ring_x[8] = { -1, 0, 1, 1, 1, 0, -1, -1 }, ring_y[8] = { -1, -1, -1, 0, 1, 1, 1, 0 };
    int head = (int)(menu.clock*10)%8;
    for (int i = 0; i < 8; i++) {
        int behind = (head-i+8)%8, cx = x+ring_x[i]*sc, cy = y+ring_y[i]*sc;
        int size = behind < 3 ? sc-2 : SDL_max(2, sc/4);
        fill(cx-size/2, cy-size/2, cx-size/2+size, cy-size/2+size, c);
    }
}

// Square pixels like the lettering; x and y are the top right corner.
static const char *const gear_art[11] = {
    "....###....", ".##.###.##.", ".#########.", "..#######..", "####...####", "####...####",
    "####...####", "..#######..", ".#########.", ".##.###.##.", "....###....",
}, *const menu_art[11] = {
    "###########", "###########", "...........", "...........", "###########", "###########",
    "...........", "...........", "###########", "###########", "...........",
};
static void draw_icon(const char *const *art, int x, int y, int sc, int c) {
    x -= 11*sc;
    fill(x-sc, y-sc, x+12*sc, y+12*sc, !c);
    for (int j = 0; j < 11; j++) for (int i = 0; i < 11; i++)
        if (art[j][i] == '#') fill(x+i*sc, y+j*sc, x+(i+1)*sc, y+(j+1)*sc, c);
}
static void draw_item(const Item *it, bool focus) {
    if (it->act == DO_PICK) {
        // A frame for the picture, which preview_pixels() adds in its own colours.
        int edge = focus ? 10 : 2;
        fill(it->x-edge, it->y-edge, it->x+it->w+edge, it->y+it->h+edge, 1);
        if (!focus) fill(it->x, it->y, it->x+it->w, it->y+it->h, 0);
        type_c(it->label, it->x+it->w/2, it->y+SHOT_H+14, 2, !focus);
        return;
    }
    int c = focus ? 0 : 1, ty = it->y+(it->h-7*4)/2;
    fill(it->x, it->y, it->x+it->w, it->y+it->h, 1);
    if (!focus) fill(it->x+3, it->y+3, it->x+it->w-3, it->y+it->h-3, 0);
    bool key = menu.screen == MENU_KEYS;
    if (key) { type_c(it->label, it->x+it->w/2, ty, 4, c); return; }
    int right = it->x+it->w-24;
    if (menu.screen == MENU_GAMES && it->act == DO_MAIN) { draw_icon(gear_art, right, it->y+20, 4, c); right -= 50; }
    if (it->bars >= 0) {
        for (int i = 0; i < 4; i++) {
            int x = right-58+i*15, h = 10+i*10, y = it->y+it->h/2+20;
            fill(x, y-h, x+11, y, c);
            if (i >= it->bars) fill(x+2, y-h+2, x+9, y-2, !c);
        }
        right -= 80;
    }
    if (it->busy) {
        draw_spinner(right-15, it->y+it->h/2, 11, c);
        right -= 48;
    }
    int vw = type_w(it->value, 3);
    // Long names lose their end instead of running into the value.
    char fit[40];
    snprintf(fit, sizeof fit, "%s", it->label);
    int room = right-vw-(vw ? 24 : 0)-(it->x+24);
    for (size_t n = strlen(fit); n && type_w(fit, 4) > room; ) fit[--n] = 0;
    type(fit, it->x+24, ty, 4, c);
    type(it->value, right-vw, it->y+(it->h-7*3)/2, 3, c);
}
static void draw_settings(void) {
    memset(buf, 0, sizeof buf);
    panel_space();
    bool keys = menu.screen == MENU_KEYS;
    bool pick = menu.screen == MENU_GAMES;
    bool wifi = !pick && menu.screen != MENU_MAIN && menu.screen != MENU_CONFIRM && menu.screen != MENU_OFF;
    type_c(pick ? "Games" : wifi ? "Wi-Fi" : "Settings", W/2, 110, 9, 1);
    fill(40, 210, W-40, 213, 1);
    if (pick) {
        int which = menu.focus < GAMES ? menu.items[menu.focus].arg : app;
        static const char *const more[3] = { "Wi-Fi and updates", "Reset a high score", "Switch the flipper off" };
        bool set = menu.count && menu.items[menu.focus].act == DO_MAIN;
        type_c(set ? "Settings" : games[which].about, W/2, 1082, 4, 1);
        for (int i = 0; i < 3; i++) type_c(set ? more[i] : games[which].how[i], W/2, 1146+i*42, 3, 1);
    } else if (menu.screen == MENU_NETWORKS) {
        const char *s = menu.scanning ? "Searching for networks" : menu.nets ? "Choose your network" : "No networks found";
        type_c(s, W/2, 245, 3, 1);
        if (menu.scanning) draw_spinner(W/2, 560, 32, 1);
    } else if (keys) {
        type_c("Password for", W/2, 260, 3, 1);
        type_c(menu.chosen.ssid, W/2, 300, type_w(menu.chosen.ssid,4) > W-60 ? 3 : 4, 1);
        fill(22, 380, W-22, 500, 1); fill(25, 383, W-25, 497, 0);
        char s[33];
        size_t n = strlen(menu.pass);
        for (int row = 0; row < 2; row++) {
            snprintf(s, sizeof s, "%s", n > (size_t)row*32 ? menu.pass+row*32 : "");
            type(s, 72, 400+row*46, 3, 1);
        }
        if (fmod(menu.clock, 1) < .6) { int x = 72+(int)(n%32)*18, y = 398+(int)(n/32)*46; fill(x, y, x+3, y+25, 1); }
        type_c(n < 8 ? "At least 8 characters" : "Select Connect when done", W/2, 545, 3, 1);
    } else if (menu.screen == MENU_CONNECTING) {
        type_c("Connecting to", W/2, 420, 4, 1);
        type_c(menu.chosen.ssid, W/2, 490, type_w(menu.chosen.ssid,4) > W-60 ? 3 : 4, 1);
        draw_spinner(W/2, 650, 32, 1);
        type_c("This can take half a minute", W/2, 760, 3, 1);
    } else if (menu.screen == MENU_CONFIRM) {
        type_c("Are you sure?", W/2, 420, 6, 1);
        type_c(menu.ask == DO_LEAVE || menu.ask == DO_GAME ? "This ends the running game" :
               menu.ask == DO_RESET ? (app == RACE_GAME ? "This deletes the times of all circuits" : "The high score goes back to 0") :
               play_state() == PLAYING ? "This also ends the running game" : "Unplug and replug it to start again", W/2, 510, 3, 1);
    } else if (menu.screen == MENU_OFF) {
        type_c("Switching off", W/2, 420, 6, 1);
        type_c("Once the screen is dark, wait", W/2, 520, 3, 1);
        type_c("10 seconds before you unplug it", W/2, 560, 3, 1);
        draw_spinner(W/2, 720, 32, 1);
    } else if (menu.screen == MENU_RESULT) {
        type_c(menu.result, W/2, 420, 6, 1);
        type_c(menu.detail, W/2, 510, 3, 1);
    } else if (menu.screen == MENU_MAIN && !menu.stale) {
        char s[80];
        if (menu.ip[0]) { snprintf(s, sizeof s, "Address %s", menu.ip); type_c(s, W/2, 1240, 3, 1); }
        snprintf(s, sizeof s, "Version %s", menu.version);
        type_c(s, W/2, 1280, 3, 1);
    }
    for (int i = 0; i < menu.count; i++) draw_item(&menu.items[i], i == menu.focus);
    if (menu.count) {
        type_c("Flippers move   START selects", W/2, 1400, 3, 1);
        type_c(keys ? "LAUNCH jumps to the next row" : "LAUNCH goes back", W/2, 1440, 3, 1);
    }
}
// Lays the pictures of the games over the finished menu.
static void preview_pixels(Uint32 *px) {
    if (menu.screen != MENU_GAMES) return;
    for (int i = 0; i < menu.count; i++) {
        const Item *it = &menu.items[i];
        for (int y = 0; it->act == DO_PICK && y < SHOT_H; y++) memcpy(&px[(it->y+y)*W+it->x], shots[it->arg][y], sizeof shots[0][0]);
    }
}
// Darkens the table to a quarter by keeping one pixel of four. The balls stay
// bright, so that the player sees where the game goes on.
static void dim_table(void) {
    table_space();
    double r = UNIT*BALL_R*art_s;
    for (int y = HEADER+1; y < H; y++) for (int x = 0; x < W; x++) {
        if (!buf[y*W+x] || (!(x&1) && !(y&1))) continue;
        bool keep = false;
        for (int i = 0; i < live && !keep; i++)
            keep = !balls[i].tunnel && hypot(x-ax(UNIT*balls[i].x),y-ay(UNIT*balls[i].y)) <= r+1;
        if (!keep) buf[y*W+x] = 0;
    }
    panel_space();
}
// A game in fat pixels without a countdown needs only these two, in its own fat pixels.
static void small_overlay(void) {
    if (!helper) return;
    static const char *const hint = "LAUNCH FOR MENU";
    bool title = play_state() == ATTRACT;
    int x = title ? RW-26 : RW-18, y = title ? 3 : 24;
    box(x-1, y-1, x+12, y+12, BLACK);
    for (int j = 0; j < 11; j++) for (int i = 0; i < 11; i++) if (menu_art[j][i] == '#') box(x+i, y+j, x+i+1, y+j+1, WHITE);
    if (title) rtext_c(hint, RW/2, 499, 1, WHITE);
}
// Drawn over the game and the title screen.
static void draw_overlay(void) {
    if (!helper) return;
    if (play_state() == PLAYING || (fat() && play_state() == OVER)) draw_icon(menu_art, W-22, 73, 3, 1); else draw_icon(menu_art, W-44, 44, 4, 1);
    if (play_state() == PLAYING && menu.resume > 0) {
        char s[2] = { (char)('0'+(int)ceil(clampd(menu.resume/RESUME_TIME, .01, 1)*3)), 0 };
        dim_table();
        int y = 760;                           // or lower, if it would cover a ball
        table_space();
        for (int i = 0; i < live; i++)
            if (hypot(ax(UNIT*balls[i].x)-W/2, ay(UNIT*balls[i].y)-760) < 125) y = 1060;
        panel_space();
        disc(W/2, y, 90, 1); disc(W/2, y, 84, 0);
        text_c(s, y-35, 14, W/2.0);
    }
    if (play_state() == ATTRACT) text_c("LAUNCH FOR MENU", HINT_Y, 4, W/2.0);
}

// ---------------------------------------------------------------------------
// Touchscreen. SDL only finds one with udev, which the Pi's image lacks, so
// read the kernel's events directly. The panel is mounted sideways: x and y
// come back as fractions of the picture as the panel shows it.
// ---------------------------------------------------------------------------
#ifdef __linux__
static int touch_fd = -1;
static struct input_absinfo touch_x, touch_y;
static bool touch_portrait;

static void touch_find(void) {
    static Uint32 next;
    if (touch_fd >= 0 || (Sint32)(SDL_GetTicks()-next) < 0) return;
    next = SDL_GetTicks()+2000;
    for (int i = 0; i < 16; i++) {
        char path[32], name[80] = "";
        unsigned long props = 0;
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (ioctl(fd, EVIOCGPROP(sizeof props), &props) >= 0 && (props >> INPUT_PROP_DIRECT & 1) &&
            !ioctl(fd, EVIOCGABS(ABS_X), &touch_x) && !ioctl(fd, EVIOCGABS(ABS_Y), &touch_y) &&
            touch_x.maximum > touch_x.minimum && touch_y.maximum > touch_y.minimum) {
            touch_fd = fd;
            touch_portrait = touch_y.maximum-touch_y.minimum > touch_x.maximum-touch_x.minimum;
            ioctl(fd, EVIOCGNAME(sizeof name), name);
            fprintf(stderr, "touchscreen: %s, x %d..%d, y %d..%d\n", name, touch_x.minimum, touch_x.maximum, touch_y.minimum, touch_y.maximum);
            return;
        }
        close(fd);
    }
}
// True once per tap, when the finger goes down.
static bool touch_read(double *u, double *v) {
    static int x, y;
    static bool down;
    struct input_event e;
    ssize_t n;
    touch_find();
    if (touch_fd < 0) return false;
    while ((n = read(touch_fd, &e, sizeof e)) == (ssize_t)sizeof e) {
        if (e.type == EV_ABS && e.code == ABS_X) x = e.value;
        else if (e.type == EV_ABS && e.code == ABS_Y) y = e.value;
        else if (e.type == EV_KEY && e.code == BTN_TOUCH) down = e.value;
        else if (e.type == EV_SYN && down) {
            down = false;
            *u = (double)(x-touch_x.minimum)/(touch_x.maximum-touch_x.minimum);
            *v = (double)(y-touch_y.minimum)/(touch_y.maximum-touch_y.minimum);
            return true;
        }
    }
    if (n < 0 && errno == ENODEV) { close(touch_fd); touch_fd = -1; }   // unplugged
    return false;
}
#endif
