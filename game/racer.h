// GRAND PRIX, the second game: two laps against seven rivals in the manner
// of the racing games of the late eighties. The picture is 240x513 fat pixels,
// drawn with a fixed palette and enlarged three times to fill the panel.
//   left, right   steer        START   throttle        LAUNCH   brake
// Holding both flippers for a second opens the settings menu during a race.
//
// The road is a chain of 6 m pieces with a curvature and a height. It is
// projected piece by piece as seen along the car's own heading. Nothing brakes for the
// player. The car helps a little in bends, but not once it is too fast for them.
static const uint8_t font5[95][5];       // the lettering, defined in settings.h

typedef struct { short x, y; } Spot;     // metres
#include "circuits.h"

enum { RW = 240, RH = 513, SKY_Y = 40, DASH_Y = 425, HORIZON = 178 };
enum { SEG_M = 6, MAX_PIECES = 1300, VIEW = 100, RIVALS = 7, LAPS = 2 };
#define FOCAL 190.0
#define CAM_H 11.0             // camera height in metres
#define CAR_Z 9.4              // distance from the camera to the player's car
#define V_MAX 91.0             // m/s
#define TRAVEL 1.12            // the road passes faster than the speedometer says, which shortens the laps
// Steering, tuned with a simulated driver who sees the picture and reacts 0.2 to 0.4 s late.
#define CARRY .7               // share of a bend the car takes by itself at a sane speed
#define SETTLE 3.0             // how fast it swings back in line with the road, per second
#define WHEEL_PACE 4.2         // full lock takes 1/4.2 seconds
#define LOCK .4                // full lock, as a share of what the tyres could do
#define WARN .7                // seconds the brake warning looks ahead
#define VIEW_TURN .8           // how much of the car's angle to the road the camera follows
#define CRASH_TIME 2.0         // seconds until a wrecked car is back on the road
#define GHOST_TIME 2.0         // seconds it then blinks there, without throttle or contact
#define EDGE 14.0              // metres from the road to the tyre barrier
#define CAR_L 5.0
#define CAR_W 2.1
#define RACE_DT (1.0 / 120)
#define DESERTED 90            // seconds without a button before a race is given up
#define START_LIGHTS 4.0

// ---------------------------------------------------------------------------
// Circuits
// ---------------------------------------------------------------------------
typedef struct { short x, y; const char *name; } Corner;
typedef struct { short x, y, h; } Height;
typedef struct {
    const char *name, *place;
    const Spot *line; int count;
    Spot start;                          // the finish line
    double half;                         // half the road width
    Corner corners[14];                  // at or just before the bend, in any order
    Height heights[16];                  // metres at places along the lap, in driving order from the start
    Spot tunnel[2], sea[2];              // from, to
} Circuit;
enum { SPA, HOCKENHEIM, MONACO, MONZA, SUZUKA, SILVERSTONE, INTERLAGOS, SPIELBERG, POLARIS, VULCANO, CIRCUITS };
static const Circuit circuits[CIRCUITS] = {
    { "SPA", "FRANCORCHAMPS", spa_line, SDL_arraysize(spa_line), {0,0}, 6.5,
      { {-115,206,"LA SOURCE"}, {376,-182,"EAU ROUGE"}, {485,-288,"RAIDILLON"}, {889,-1413,"LES COMBES"}, {852,-1604,"MALMEDY"},
        {554,-1833,"RIVAGE"}, {546,-1162,"POUHON"}, {145,-1503,"FAGNES"}, {-194,-1703,"STAVELOT"},
        {-379,-1588,"PAUL FRERE"}, {126,-1051,"BLANCHIMONT"}, {100,-315,"BUS STOP"} },
      { {0,0,0}, {-110,214,5}, {202,23,-12}, {409,-206,-20}, {504,-380,16}, {690,-715,36}, {888,-1399,60}, {848,-1635,52},
        {516,-1805,26}, {658,-1652,18}, {486,-1115,-6}, {157,-1482,-22}, {-220,-1713,-36}, {-305,-1379,-28}, {166,-973,-10}, {102,-306,0} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "HOCKENHEIM", "GERMANY", hockenheim_line, SDL_arraysize(hockenheim_line), {0,0}, 6.5,
      { {-117,228,"NORDKURVE"}, {239,670,"EINFAHRT"}, {555,407,"PARABOLIKA"}, {1331,532,"SPITZKEHRE"},
        {698,306,"MERCEDES ARENA"}, {735,148,"ARENA EXIT"}, {382,-102,"MOTODROM"}, {131,108,"SACHSKURVE"}, {252,-133,"SUEDKURVE"} },
      { {0,0,0}, {-50,376,1}, {273,608,2}, {821,374,-1}, {1331,532,0}, {705,313,3}, {563,2,1}, {131,108,5}, {200,-66,2} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "MONACO", "MONTE CARLO", monaco_line, SDL_arraysize(monaco_line), {-466,-557}, 5.6,
      { {-462,-299,"SAINTE DEVOTE"}, {27,-145,"MASSENET"}, {39,-41,"CASINO"}, {122,187,"MIRABEAU"}, {183,101,"HAIRPIN"},
        {169,148,"MIRABEAU BAS"}, {245,186,"PORTIER"}, {-137,-242,"HARBOUR CHICANE"}, {-389,-289,"TABAC"}, {-433,-424,"SWIMMING POOL"},
        {-381,-579,"PISCINE"}, {-297,-757,"RASCASSE"}, {-364,-779,"ANTONY NOGHES"} },
      { {-466,-557,2}, {-462,-299,4}, {-279,-235,18}, {27,-145,42}, {27,-32,43}, {116,178,28}, {194,88,18}, {184,170,10},
        {252,183,5}, {220,-36,4}, {-83,-233,3}, {-397,-290,2}, {-380,-584,2}, {-364,-779,3} },
      {{252,120},{-27,-220}}, {{-83,-233},{-305,-740}} },
    { "MONZA", "ITALY", monza_line, SDL_arraysize(monza_line), {0,0}, 6.2,
      { {82,616,"RETTIFILO"}, {145,1087,"CURVA GRANDE"}, {798,1246,"ROGGIA"}, {1170,1351,"LESMO 1"}, {1214,1050,"LESMO 2"},
        {362,398,"ASCARI"}, {164,-769,"PARABOLICA"} },
      { {0,0,0}, {69,810,1}, {424,1212,5}, {915,1306,8}, {1202,1218,7}, {813,805,-2}, {476,511,-3}, {356,302,2}, {196,-696,0} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "SUZUKA", "JAPAN", suzuka_line, SDL_arraysize(suzuka_line), {0,0}, 6.0,
      { {229,-486,"FIRST CURVE"}, {-54,-279,"S CURVES"}, {-283,-80,"S CURVES"}, {-280,129,"DUNLOP"}, {-861,-17,"DEGNER"},
        {-889,425,"HAIRPIN"}, {-1668,522,"SPOON"}, {-840,58,"130 R"}, {-486,284,"CHICANE"} },
      { {0,0,0}, {229,-486,-12}, {-112,-144,8}, {-280,129,28}, {-703,-10,30}, {-889,425,12}, {-1668,522,16}, {-840,58,22}, {-486,284,10} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "SILVERSTONE", "ENGLAND", silverstone_line, SDL_arraysize(silverstone_line), {0,0}, 6.8,
      { {256,-1,"COPSE"}, {360,-511,"MAGGOTTS"}, {413,-891,"BECKETTS"}, {-220,-1677,"STOWE"}, {-460,-1362,"VALE"}, {-611,-1258,"CLUB"},
        {-291,-837,"ABBEY"}, {149,-700,"VILLAGE"}, {208,-820,"THE LOOP"}, {-312,-204,"BROOKLANDS"}, {-340,-319,"LUFFIELD"} },
      { {0,0,0}, {413,-891,4}, {-220,-1677,-4}, {-611,-1258,-2}, {149,-700,3}, {-312,-204,1} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "INTERLAGOS", "SAO PAULO", interlagos_line, SDL_arraysize(interlagos_line), {0,0}, 6.3,
      { {103,-296,"SENNA S"}, {347,-274,"CURVA DO SOL"}, {593,454,"DESCIDA"}, {157,162,"FERRADURA"}, {8,357,"LARANJA"}, {88,329,"PINHEIRINHO"},
        {49,591,"BICO DE PATO"}, {158,498,"MERGULHO"}, {385,700,"JUNCAO"} },
      { {0,0,0}, {185,-245,-16}, {593,454,-32}, {157,162,-12}, {88,329,-20}, {49,591,-24}, {385,700,-38}, {19,642,-18} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "SPIELBERG", "AUSTRIA", spielberg_line, SDL_arraysize(spielberg_line), {0,0}, 6.3,
      { {-318,-79,"FIRST CORNER"}, {-835,686,"REMUS"}, {-41,623,"SCHLOSSGOLD"}, {-474,480,"DOUBLE LEFT"}, {-382,236,"DOUBLE LEFT"},
        {343,344,"RINDT"}, {417,151,"LAST CORNER"} },
      { {0,0,0}, {-318,-79,9}, {-835,686,58}, {-41,623,30}, {-474,480,12}, {-382,236,8}, {343,344,-3}, {417,151,-5} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "POLARIS", "FAR NORTH", polaris_line, SDL_arraysize(polaris_line), {0,0}, 6.4,
      { {300,760,"ICE BEND"}, {740,480,"FROZEN LAKE"}, {1400,480,"REINDEER"}, {1240,80,"SNOWDRIFT"}, {780,-40,"THE CREVASSE"},
        {700,-520,"NORTH POINT"}, {385,-190,"THE IGLOO"}, {200,-520,"HUSKY"} },
      { {0,0,0}, {300,760,14}, {740,480,4}, {1180,540,20}, {1240,80,34}, {780,-40,18}, {700,-520,4}, {385,-190,10}, {200,-520,6} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
    { "VULCANO", "BLACK ISLAND", vulcano_line, SDL_arraysize(vulcano_line), {0,0}, 6.2,
      { {860,110,"ASH BEND"}, {700,500,"THE CRATER"}, {490,390,"SULPHUR"}, {300,480,"LAVA S"}, {785,995,"FIRE HAIRPIN"},
        {-140,860,"THE CONE"}, {90,505,"EMBER"}, {-390,120,"SMOKE"} },
      { {0,0,0}, {860,110,10}, {700,500,30}, {300,480,44}, {785,995,66}, {180,1080,48}, {-140,860,34}, {90,505,20}, {-390,120,4} },
      {{0,0},{0,0}}, {{0,0},{0,0}} },
};

static struct {
    int circuit, pieces;
    double len;
    double x[MAX_PIECES], y[MAX_PIECES];           // on the map
    double bend[MAX_PIECES], turn[MAX_PIECES];     // curvature (left is positive) and heading
    double height[MAX_PIECES], pace[MAX_PIECES];   // pace: the speed that still makes every bend ahead
    const char *name[MAX_PIECES];                  // of the corner that is coming up
    int apex[MAX_PIECES];
    uint8_t object[MAX_PIECES][2], tunnel[MAX_PIECES], sea[MAX_PIECES];
    double minx, miny, maxx, maxy;
} road = { .circuit = -1 };

enum { NOTHING, PINE, OAK, PALM, HOUSE, STAND, BOARD, SIGN_LEFT, SIGN_RIGHT, YACHT };

static int piece(double at) {
    int i = (int)floor(at / SEG_M) % road.pieces;
    return i < 0 ? i + road.pieces : i;
}
static double grip(double v) { return 20 + .0068*v*v; }
static double thrust(double v) { return 15.5*(1 - v*v/(V_MAX*V_MAX)); }
static double corner_speed(double bend) {
    double k = fabs(bend) - .0068;       // downforce holds every wider bend flat out
    return k <= 0 ? V_MAX : fmin(V_MAX, sqrt(20/k));
}
static int nearest(int x, int y) {
    int best = 0;
    for (int i = 1; i < road.pieces; i++)
        if (hypot(road.x[i]-x, road.y[i]-y) < hypot(road.x[best]-x, road.y[best]-y)) best = i;
    return best;
}
static void smooth(double *v, int n, int passes) {
    while (passes--) {
        double first = v[0], prev = v[n-1];
        for (int i = 0; i < n; i++) {
            double here = v[i], next = i+1 < n ? v[i+1] : first;
            v[i] = (prev + 2*here + next)/4;
            prev = here;
        }
    }
}

static void sprite_size(int kind, unsigned seed, double *w, double *h) {
    static const double sizes[][2] = { [PINE] = {8,15}, [OAK] = {11,12}, [PALM] = {8,12}, [HOUSE] = {15,20}, [STAND] = {24,10},
                                       [BOARD] = {9,5}, [SIGN_LEFT] = {3.4,3.4}, [SIGN_RIGHT] = {3.4,3.4}, [YACHT] = {15,8} };
    double grow = kind == HOUSE ? 1+(seed>>8)%5*.22 : kind <= PALM ? .8+(seed>>8)%5*.1 : 1;
    *w = sizes[kind][0]*(kind == HOUSE ? 1 : grow); *h = sizes[kind][1]*grow;
}
// Metres from the middle of the road to the middle of an object.
static double object_place(int id, int side, unsigned *seed, double *w, double *h) {
    int kind = road.object[id][side];
    double half = circuits[road.circuit].half;
    *seed = noise((unsigned)(id*2+side+77));
    sprite_size(kind, *seed, w, h);
    double off = kind == SIGN_LEFT || kind == SIGN_RIGHT ? half+(road.circuit == MONACO ? 2.8 : 3.4) :
                 half+3.5+*w/2+(kind <= PALM ? *seed%5*1.6 : 0);
    return side ? off : -off;
}

static void load_circuit(int which) {
    if (road.circuit == which) return;
    const Circuit *c = &circuits[which];
    memset(&road, 0, sizeof road);
    road.circuit = which;
    // Even steps along the surveyed line, beginning at the finish line.
    int first = 0;
    double total = 0;
    for (int i = 0; i < c->count; i++) {
        Spot a = c->line[i], b = c->line[(i+1)%c->count];
        total += hypot(b.x-a.x, b.y-a.y);
        if (a.x == c->start.x && a.y == c->start.y) first = i;
    }
    int n = road.pieces = SDL_min(MAX_PIECES, (int)lround(total/SEG_M));
    road.len = n*(double)SEG_M;
    double gone = 0;
    for (int i = 0, k = first; i < n; ) {
        Spot a = c->line[k%c->count], b = c->line[(k+1)%c->count];
        double d = hypot(b.x-a.x, b.y-a.y), want = i*total/n;
        if (want > gone+d && k-first < c->count-1) { gone += d; k++; continue; }
        double t = d > 0 ? (want-gone)/d : 0;
        road.x[i] = a.x+(b.x-a.x)*t; road.y[i] = a.y+(b.y-a.y)*t;
        i++;
    }
    smooth(road.x, n, 3); smooth(road.y, n, 3);
    for (int i = 0; i < n; i++) {
        int j = (i+1)%n;
        road.turn[i] = atan2(road.y[j]-road.y[i], road.x[j]-road.x[i]);
    }
    for (int i = 0; i < n; i++)
        road.bend[i] = remainder(road.turn[(i+1)%n]-road.turn[i], 2*PI)/SEG_M;
    smooth(road.bend, n, 3);

    int at[16], count = 0;
    while (count < 16 && (count == 0 || c->heights[count].x || c->heights[count].y)) {
        at[count] = count ? nearest(c->heights[count].x, c->heights[count].y) : 0;
        count++;
    }
    for (int k = 0; k < count; k++) {
        int from = at[k], span = ((k+1 < count ? at[k+1] : n)-from+n)%n;
        if (k+1 == count) span = n-from;
        double h0 = c->heights[k].h, h1 = c->heights[(k+1)%count].h;
        for (int i = 0; i < span; i++) {
            double t = (double)i/span;
            road.height[(from+i)%n] = h0+(h1-h0)*t*t*(3-2*t);
        }
    }
    smooth(road.height, n, 6);

    // Three rounds, so that braking for the first corner reaches back over the line.
    for (int i = 0; i < n; i++) road.pace[i] = corner_speed(road.bend[i]);
    for (int i = 3*n-1; i >= 0; i--) {
        double next = road.pace[(i+1)%n];
        road.pace[i%n] = fmin(road.pace[i%n], sqrt(next*next+2*30*SEG_M/TRAVEL));
    }

    for (int k = 0; k < 14 && c->corners[k].name; k++) {
        // Announce a corner for the 300 m before its tightest point.
        int spot = nearest(c->corners[k].x, c->corners[k].y), apex = spot;
        for (int i = -6; i <= 8; i++)
            if (fabs(road.bend[(spot+i+n)%n]) > fabs(road.bend[apex])) apex = (spot+i+n)%n;
        for (int i = 50; i >= -3; i--) {
            int p = (apex-i+n)%n;
            int left = road.name[p] ? (road.apex[p]-p+n)%n : n;
            if (i < left || left > n/2) { road.name[p] = c->corners[k].name; road.apex[p] = apex; }
        }
    }

    if (c->tunnel[0].x != c->tunnel[1].x)
        for (int i = nearest(c->tunnel[0].x, c->tunnel[0].y), end = nearest(c->tunnel[1].x, c->tunnel[1].y); i != end; i = (i+1)%n) road.tunnel[i] = 1;
    if (c->sea[0].x != c->sea[1].x)
        for (int i = nearest(c->sea[0].x, c->sea[0].y), end = nearest(c->sea[1].x, c->sea[1].y); i != end; i = (i+1)%n) road.sea[i] = 1;

    for (int i = 0; i < n; i++) for (int side = 0; side < 2; side++) {
        unsigned r = noise((unsigned)(i*2+side+1+which*5000));
        double bend = road.bend[i];
        bool outside = side ? bend > 0 : bend < 0;
        int o = NOTHING;
        if (outside && fabs(bend) > .009 && i%3 == 0) o = side ? SIGN_LEFT : SIGN_RIGHT;
        else if (road.tunnel[i]) o = NOTHING;
        else if (which == MONACO) {
            if (!side && road.sea[i]) o = i%7 == 0 ? YACHT : NOTHING;
            else if (i%3 == side) o = r%5 ? HOUSE : PALM;
        } else if (i < 45 || i > n-25) o = i%5 == 0 ? (side || i%2 ? STAND : BOARD) : NOTHING;
        else if (which == HOCKENHEIM && road.x[i] < 420 && road.y[i] < 130) o = i%5 == side ? (r%4 ? STAND : BOARD) : NOTHING;
        else if (i%31 == 9*side) o = BOARD;
        else if (r%100 < (which == SILVERSTONE ? 26 : which == VULCANO ? 20 : 62))
            o = which == SPA || which == POLARIS || which == SPIELBERG ? PINE : which == VULCANO ? PALM : which == INTERLAGOS && r>>9 & 1 ? PALM : (r>>8)%4 ? OAK : PINE;
        road.object[i][side] = (uint8_t)o;
    }
    road.minx = road.miny = 1e9; road.maxx = road.maxy = -1e9;
    for (int i = 0; i < n; i++) {
        road.minx = fmin(road.minx, road.x[i]); road.maxx = fmax(road.maxx, road.x[i]);
        road.miny = fmin(road.miny, road.y[i]); road.maxy = fmax(road.maxy, road.y[i]);
    }
}

// ---------------------------------------------------------------------------
// Race
// ---------------------------------------------------------------------------
// at: metres since the first start line; x: right of the middle; angle: to the road, right
// is positive; out: seconds a wreck still lies there; wait: seconds a rival then blinks.
typedef struct { double at, x, v, lane, skill, done, angle, out, wait; } Car;
// A piece flying about: a whole sign or a scrap of colour.
typedef struct { double at, x, up, vat, vx, vup, turn, spin, life; int kind, colour; unsigned seed; } Bit;
enum { BITS = 40 };
static const char *const drivers[RIVALS] = { "KELLER", "ROSSI", "DUBOIS", "TANAKA", "SILVA", "BERG", "MILLS" };
static const uint8_t liveries[RIVALS] = { BLUE, YELLOW, WHITE, GREEN, ORANGE, SKY1, PINK };
static struct {
    int state, choice;                             // ATTRACT is the choice of circuit
    double time, clock;                            // since the state began; since the lights went out
    Car me, rival[RIVALS];
    double steer, lap_start, lap[LAPS], idle, msg_t, slip, rough, bump, ghost;
    Bit bit[BITS]; int next_bit, passed;
    bool braking, throttle, dirty, clean[LAPS], record_lap, record_race, was_left, was_right;
    int laps, place, order[RIVALS];                // rivals as they ran when the player finished
    char msg[24];
    int best_lap[CIRCUITS], best_race[CIRCUITS];   // milliseconds, 0 for none
} race;

static void load_times(void) {
    FILE *f = data_file("laptimes3", "r");
    if (f) {
        for (int i = 0; i < CIRCUITS; i++)
            if (fscanf(f, "%d %d", &race.best_lap[i], &race.best_race[i]) != 2 || race.best_lap[i] < 0 || race.best_race[i] < 0) {
                race.best_lap[i] = race.best_race[i] = 0;
                break;
            }
        fclose(f);
    }
}
// The number tells them from the times of earlier versions, with other rules and a faster car.
static void save_times(void) {
    if (!persist_hi) return;
    FILE *f = data_file("laptimes3", "w");
    if (!f) return;
    for (int i = 0; i < CIRCUITS; i++) fprintf(f, "%d %d\n", race.best_lap[i], race.best_race[i]);
    fclose(f);
}
static void race_title(void) {
    race.state = ATTRACT; race.time = 0;
    race.steer = race.idle = race.msg_t = 0;
    engine_hz = 0;
}
static void announce(const char *s, double t) { snprintf(race.msg, sizeof race.msg, "%s", s); race.msg_t = t; }

static void start_race(void) {
    static const double skills[RIVALS] = { .93, .90, .87, .83, .79, .75, .71 };
    road.circuit = -1;                             // put knocked down signs up again
    load_circuit(race.choice);
    race.state = PLAYING;
    race.time = race.clock = race.steer = race.lap_start = race.idle = race.msg_t = 0;
    race.slip = race.rough = race.bump = race.ghost = 0;
    memset(race.bit, 0, sizeof race.bit);
    race.next_bit = 0; race.passed = -1;
    race.dirty = race.record_lap = race.record_race = false;
    race.laps = 0; race.place = RIVALS+1;
    memset(race.lap, 0, sizeof race.lap);
    memset(race.clean, 0, sizeof race.clean);
    for (int i = 0; i < RIVALS; i++) {
        double lane = i%2 ? 2.4 : -2.4;
        race.rival[i] = (Car){ .at = -8.0-9*i, .x = lane, .lane = lane, .skill = skills[i] };
    }
    race.me = (Car){ .at = -8.0-9*RIVALS, .x = 2.4 };
}
static int count_place(void) {
    int place = 1;
    for (int i = 0; i < RIVALS; i++) place += race.rival[i].at > race.me.at;
    return place;
}
static void finish_lap(void) {
    double t = race.clock-race.lap_start;
    int ms = (int)lround(t*1000);
    int *best = &race.best_lap[road.circuit];
    race.lap[race.laps] = t;
    race.clean[race.laps] = !race.dirty;
    race.laps++;
    race.lap_start = race.clock;
    bool record = !*best || ms < *best;
    if (record) { *best = ms; race.record_lap = true; }
    if (race.laps == LAPS) {
        int whole = (int)lround(race.clock*1000), *fastest = &race.best_race[road.circuit];
        if (!*fastest || whole < *fastest) { *fastest = whole; race.record_race = true; }
        race.me.done = race.clock;
        race.place = count_place();
        for (int i = 0; i < RIVALS; i++) {
            int ahead = 0;
            for (int k = 0; k < RIVALS; k++) ahead += race.rival[k].at > race.rival[i].at || (race.rival[k].at == race.rival[i].at && k < i);
            race.order[ahead] = i;
        }
        race.state = OVER; race.time = 0;
        save_times();
        sfx_bank();
        return;
    }
    announce(record ? "BEST LAP" : "LAST LAP", 2);
    race.dirty = false;
    sfx_target();
}

static void throw_bit(Bit b) { race.bit[race.next_bit++%BITS] = b; }
static double chance(void) { static unsigned n; return noise(++n)%1000/1000.0; }
static void scraps(const Car *c, int colour, int count) {
    while (count--) throw_bit((Bit){ .at = c->at, .x = c->x, .up = .5, .vat = c->v*TRAVEL*(.2+.7*chance()), .vx = 16*chance()-8,
                                     .vup = 4+9*chance(), .life = 1.8, .colour = count%3 ? colour : count%2 ? TAR : ORANGE });
}
static void bits_step(double dt) {
    for (int i = 0; i < BITS; i++) {
        Bit *b = &race.bit[i];
        if (b->life <= 0) continue;
        b->life -= dt; b->vup -= 16*dt;
        b->at += b->vat*dt; b->x += b->vx*dt; b->up += b->vup*dt; b->turn += b->spin*dt;
        if (b->up < 0) { b->up = 0; b->vup *= -.4; b->vat *= .5; b->vx *= .5; b->spin *= .5; }
    }
}
static void crash(void) {
    Car *c = &race.me;
    if (c->out > 0 || race.ghost > 0) return;
    scraps(c, RED, 14);
    c->out = CRASH_TIME; c->v *= .45;
    race.dirty = true;
    if (race.state == PLAYING) announce("CRASH!", CRASH_TIME);
    sfx_drain();
}
static void wreck(Car *o, int colour) {
    if (o->out > 0 || o->wait > 0) return;
    scraps(o, colour, 9);
    o->out = CRASH_TIME; o->v *= .5;
}

static void rival_step(Car *c, double dt) {
    if (c->out > 0) {
        c->v = fmax(0, c->v-35*dt);
        c->at += c->v*TRAVEL*dt;
        c->out -= dt;
        if (c->out <= 0) { c->out = c->v = 0; c->wait = GHOST_TIME; }
        return;
    }
    if (c->wait > 0) { c->wait -= dt; return; }            // the same penalty as for the player
    int here = piece(c->at);
    double limit = road.pace[here]*c->skill, want = c->lane;
    // Look for a way past anyone ahead, and stay behind where there is none.
    for (int i = -1; i < RIVALS; i++) {
        const Car *o = i < 0 ? &race.me : &race.rival[i];
        double gap = o->at-c->at;
        if (o == c || gap <= 0 || gap > fmax(22, (c->v-o->v)*TRAVEL*1.6) || fabs(o->x-c->x) > CAR_W+.4 || o->v > c->v+1) continue;
        double side = o->x > 0 ? -1 : 1;
        want = clampd(o->x+side*(CAR_W+.8), -circuits[road.circuit].half+1.3, circuits[road.circuit].half-1.3);
        if (gap < CAR_L+1.5) limit = fmin(limit, fmax(4, o->v-1));
    }
    c->x += clampd(want-c->x, -2.6*dt, 2.6*dt)*fmin(1, c->v/10);
    if (c->v < limit) c->v = fmin(limit, c->v+thrust(c->v)*c->skill*dt);
    else c->v = fmax(limit, c->v-38*dt);
    c->at += c->v*TRAVEL*dt;
}

// Whatever stands beside the road in the piece the player has just reached.
static void hit_scenery(int id) {
    Car *c = &race.me;
    for (int side = 0; side < 2; side++) {
        int kind = road.object[id][side];
        if (!kind || kind == YACHT || road.circuit == MONACO) continue;      // Monaco has its barrier in front
        unsigned seed;
        double w, h, x = object_place(id, side, &seed, &w, &h);
        double reach = (kind <= PALM ? 1.2 : w)/2+CAR_W*.4;
        if (fabs(c->x-x) > reach) continue;
        if (kind == SIGN_LEFT || kind == SIGN_RIGHT || kind == BOARD) {
            throw_bit((Bit){ .at = c->at+2, .x = x, .up = .5, .vat = c->v*TRAVEL*1.15, .vx = (x-c->x)*4+(side ? 5 : -5), .vup = 6+c->v*.09,
                             .spin = side ? 11 : -11, .life = 2.5, .kind = kind, .seed = seed });
            road.object[id][side] = NOTHING;
            c->v *= kind == BOARD ? .7 : .85;
            race.bump = .5;
            sfx_bumper();
        } else if (c->v > 8) { crash(); return; }
    }
}

// Full lock turns the car less the faster it goes.
static double turn_rate(double v, bool loose) {
    return v < .1 ? 0 : TRAVEL*fmin(v/9, LOCK*grip(v)/v*(loose ? .8 : 1));
}

// How fast the road turns away below the car. The help fades above the speed a bend
// allows, so whoever does not brake still flies off.
static double road_pull(int id, double v) {
    double bend = road.bend[id], load = fabs(bend)*v*v/grip(v);
    return bend*v*TRAVEL*(1-CARRY*clampd(1-(load-1.15)/.5, 0, 1));
}

static void drive(int dir, bool gas, bool brake, double dt) {
    Car *c = &race.me;
    double half = circuits[road.circuit].half;
    bool walls = road.circuit == MONACO;
    race.bump = fmax(0, race.bump-dt);
    if (race.ghost > 0) {                                  // blinking on the spot, the throttle is dead
        race.ghost = fmax(0, race.ghost-dt);
        if (race.ghost > 0) gas = false;
        else if (race.state == PLAYING) announce("GO!", .8);
    }
    if (c->out > 0) {
        // The wreck slides to a halt and is put back on the road.
        race.braking = race.throttle = false;
        race.steer = race.slip = race.rough = 0;
        c->v = fmax(0, c->v-30*dt);
        c->at += c->v*TRAVEL*dt;
        c->out -= dt;
        if (c->out <= 0) {
            c->out = c->v = c->angle = 0;
            c->x = clampd(c->x, -half+2, half-2);
            race.ghost = GHOST_TIME;
        }
        return;
    }
    int here = piece(c->at);
    race.braking = brake; race.throttle = gas;
    double hand = (dir && dir*race.steer >= 0 ? WHEEL_PACE : 8)*dt;  // letting go centres it faster
    race.steer += clampd(dir-race.steer, -hand, hand);
    race.rough = !walls && fabs(c->x) > half+.4;
    if (brake) c->v -= (race.rough ? 20 : 36)*dt;
    else if (gas) c->v += thrust(c->v)*(race.rough ? .6 : 1)*dt;
    else c->v -= (.6+.0006*c->v*c->v)*dt;                  // rolls on: only the red button brakes
    double load = fabs(road.bend[here])*c->v*c->v/grip(c->v);
    race.slip = fabs(race.steer) > .8 ? fmax(0, load-.9) : 0;
    double road_v = c->v*TRAVEL;
    c->angle += (race.steer*turn_rate(c->v, race.rough)+road_pull(here, c->v)*cos(c->angle))*dt;
    if (!race.rough) c->angle -= c->angle*SETTLE*dt;
    c->angle = clampd(c->angle, -1.2, 1.2);
    c->x += road_v*sin(c->angle)*dt;
    c->at += road_v*cos(c->angle)*dt;

    if (walls && fabs(c->x) > half-.7) {
        int side = c->x > 0 ? 1 : -1;
        double blow = road_v*sin(c->angle)*side;
        c->x = side*(half-.7);
        race.dirty = true;
        if (blow > 11) {
            for (int i = -2; i <= 2; i++) {                // signs behind the barrier fly off with it
                int id = (piece(c->at)+i+road.pieces)%road.pieces, s = side > 0, kind = road.object[id][s];
                if (kind != SIGN_LEFT && kind != SIGN_RIGHT) continue;
                unsigned seed;
                double w, h, x = object_place(id, s, &seed, &w, &h);
                throw_bit((Bit){ .at = c->at+i*SEG_M, .x = x, .up = .5, .vat = road_v*.6, .vx = side*6, .vup = 9, .spin = side*11, .life = 2.5, .kind = kind, .seed = seed });
                road.object[id][s] = NOTHING;
            }
            crash();
        } else if (blow > 0) {                             // a scrape
            c->angle = -.25*c->angle;
            if (race.bump <= 0 && c->v > 12) { c->v *= .88; race.bump = .4; scraps(c, YELLOW, 4); sfx_nudge(); }
        }
    }
    if (race.rough) {
        bool sand = fabs(road.bend[here]) > .006 && (c->x > 0) == (road.bend[here] > 0);
        if (c->v > (sand ? 14 : 22)) c->v -= (sand ? 30 : 14)*dt;
        if (fabs(c->x) > half+1) race.dirty = true;
        if (fabs(c->x) > half+EDGE) {
            c->x = clampd(c->x, -half-EDGE, half+EDGE);
            if (c->v > 14) crash();
            else if (c->x*c->angle > 0) c->angle = 0;
        }
    }
    here = piece(c->at);
    if (here != race.passed) { race.passed = here; hit_scenery(here); }

    for (int i = 0; i < RIVALS && race.ghost <= 0 && c->out <= 0; i++) {
        Car *o = &race.rival[i];
        double gap = o->at-c->at, side = o->x-c->x;
        if (o->wait > 0 || fabs(gap) > CAR_L || fabs(side) > CAR_W) continue;
        double across = road_v*sin(c->angle)*(side > 0 ? 1 : -1);
        if (fabs(gap) < CAR_L*.6 && fabs(side) > .8) {     // wheel to wheel
            if (across > 12) { wreck(o, liveries[i]); crash(); break; }
            double push = (CAR_W-fabs(side))*(side > 0 ? 1 : -1)*.5;
            c->x -= push; o->x = clampd(o->x+push, -half+1, half-1);
            c->angle -= side > 0 ? .02 : -.02;
        } else if (gap > 0) {
            if (c->v-o->v > 13) { wreck(o, liveries[i]); crash(); break; }
            if (c->v > o->v) { double v = c->v; c->v = o->v*.92; o->v = fmin(V_MAX, fmax(o->v, v)); c->at = o->at-CAR_L; }
        } else if (o->v > c->v) { c->v = fmin(V_MAX, c->v+.3*(o->v-c->v)); o->v = c->v*.85; o->at = c->at-CAR_L; }
        if (race.bump <= 0) { sfx_sling(); race.bump = .5; scraps(c, YELLOW, 3); }
    }
    c->v = clampd(c->v, 0, V_MAX);
}

// The driver of the cool-down lap and of the self test.
static void robot(double skill, int *dir, bool *gas, bool *brake) {
    const Car *c = &race.me;
    double limit = road.pace[piece(c->at+c->v*TRAVEL*.05)]*skill, lane = 0;
    for (int i = 0; i < RIVALS; i++) {
        const Car *o = &race.rival[i];
        double gap = o->at-c->at;
        if (gap <= 0 || gap > 12+fmax(0, c->v-o->v)*TRAVEL*1.6 || fabs(o->x-c->x) > 3.4) continue;
        lane = o->x > 0 ? o->x-3.4 : o->x+3.4;
        if (gap < 14 && fabs(o->x-c->x) < 2.3) limit = fmin(limit, o->v);
    }
    double u = fmax(1, c->v*TRAVEL), aim = clampd((lane-c->x)*1.4/u, -.35, .35);
    double turn = (aim-c->angle)*5+SETTLE*c->angle-road_pull(piece(c->at+u*.1), c->v), most = turn_rate(c->v, race.rough);
    double want = most > 0 ? clampd(turn/most, -1, 1) : 0;
    *dir = want > race.steer+.08 ? 1 : want < race.steer-.08 ? -1 : 0;
    if (fabs(want) > .1 && fabs(want-race.steer) < .08) *dir = want > 0 ? 1 : -1;
    *gas = c->v < limit; *brake = c->v > limit*1.02;
}

static void race_step(const bool *b, double dt) {
    race.time += dt;
    race.msg_t = fmax(0, race.msg_t-dt);
    if (race.state == ATTRACT) return;
    int dir = b[PAD_RIGHT]-b[PAD_LEFT];
    bool gas = b[PAD_START], brake = b[PAD_LAUNCH];
    if (race.state == PLAYING && race.time < START_LIGHTS) {
        race.throttle = gas;
        if ((int)race.time != (int)(race.time-dt) && race.time > .5) tone(440, 440, .12, .1, SQUARE, 0);
        if (race.time+dt >= START_LIGHTS) { race.time = START_LIGHTS; tone(880, 880, .4, .12, SQUARE, 0); announce("GO!", 1.2); }
        return;
    }
    race.clock += dt;
    if (race.state == OVER) robot(.6, &dir, &gas, &brake);
    drive(dir, gas, brake, dt);
    bits_step(dt);
    for (int i = 0; i < RIVALS; i++) rival_step(&race.rival[i], dt);
    if (race.state != PLAYING) return;
    race.place = count_place();
    if (race.me.at >= (race.laps+1)*road.len) finish_lap();
}

static int gear_of(double v, double *revs) {
    static const double top[] = { 20, 32, 44, 56, 68, 80, V_MAX+1 };
    int g = 0;
    while (g < 6 && v > top[g]) g++;
    double low = g ? top[g-1]*.72 : 0;
    *revs = clampd((v-low)/(top[g]-low), 0, 1);
    return g+1;
}

// Buttons as held right now; paused while the menu is open or counting down.
static void race_input(const bool *b, bool paused, double dt) {
    bool start = b[PAD_START] && !race.throttle;
    if (paused) { engine_hz = 0; race.was_left = b[PAD_LEFT]; race.was_right = b[PAD_RIGHT]; return; }
    bool any = b[PAD_LEFT] || b[PAD_RIGHT] || b[PAD_START] || b[PAD_LAUNCH];
    race.idle = any ? 0 : race.idle+dt;
    if (race.state == ATTRACT) {
        int move = (b[PAD_RIGHT] && !race.was_right)-(b[PAD_LEFT] && !race.was_left);
        if (move) { race.choice = (race.choice+move+CIRCUITS)%CIRCUITS; sfx_tick(); }
        load_circuit(race.choice);
        if (start) { start_race(); sfx_start(); }
    } else if (race.state == OVER) {
        if ((start && race.time > 1.5) || race.idle > 60) race_title();
    } else if (race.idle > DESERTED) race_title();
    race.throttle = b[PAD_START];
    race.was_left = b[PAD_LEFT]; race.was_right = b[PAD_RIGHT];
    // The finish hands the car over to the robot, so keep the real button for the next press.
    bool held = race.throttle;
    // Whole steps that add up to exactly this picture's time, so that motion stays even.
    int steps = SDL_max(1, (int)ceil(dt/RACE_DT-.01));
    for (int i = 0; i < steps; i++) race_step(b, dt/steps);
    race.throttle = held;
    double revs;
    gear_of(race.me.v, &revs);
    if (race.state == PLAYING && race.time < START_LIGHTS) revs = held ? .8 : .1;
    engine_hz = race.state == PLAYING ? 55+150*revs : 0;
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
static uint8_t rb[RH][RW], sky_art[RH][RW];
static int sky_of = -1;                  // the circuit whose sky is kept
static int clip0 = 0, clip1 = RH;        // rows that may be drawn
#define CLEAR 255

static void rdot(int x, int y, int c) { if (x >= 0 && x < RW && y >= clip0 && y < clip1) rb[y][x] = (uint8_t)c; }
static void span(int x0, int x1, int y, int c) {
    if (y < clip0 || y >= clip1) return;
    if (x0 < 0) x0 = 0;
    if (x1 > RW) x1 = RW;
    if (x1 > x0) memset(&rb[y][x0], c, x1-x0);
}
static void box(int x0, int y0, int x1, int y1, int c) {
    for (int y = SDL_max(y0, clip0); y < SDL_min(y1, clip1); y++) span(x0, x1, y, c);
}
static int rtext_w(const char *s, int sc) { return (int)strlen(s)*6*sc-sc; }
static void rtext(const char *s, int x, int y, int sc, int c) {
    for (; *s; s++, x += 6*sc) {
        int ch = *s >= 32 && *s < 127 ? *s : '?';
        for (int i = 0; i < 5; i++) for (int j = 0; j < 8; j++)
            if (font5[ch-32][i]>>j & 1) box(x+i*sc, y+j*sc, x+(i+1)*sc, y+(j+1)*sc, c);
    }
}
static void rtext_c(const char *s, int cx, int y, int sc, int c) { rtext(s, cx-rtext_w(s, sc)/2, y, sc, c); }
static void rtext_shadow(const char *s, int cx, int y, int sc, int c) {
    rtext_c(s, cx+sc, y+sc, sc, BLACK);
    rtext_c(s, cx, y, sc, c);
}
static void rline(double x0, double y0, double x1, double y1, int size, int c) {
    int n = (int)ceil(fmax(fabs(x1-x0), fabs(y1-y0)));
    for (int i = 0; i <= n; i++) {
        double t = n ? (double)i/n : 0;
        int x = (int)lround(x0+(x1-x0)*t)-size/2, y = (int)lround(y0+(y1-y0)*t)-size/2;
        box(x, y, x+size, y+size, c);
    }
}
static void time_text(char *s, size_t n, double t) {
    int tenths = (int)floor(t*100);
    snprintf(s, n, "%d:%02d.%02d", tenths/6000, tenths/100%60, tenths%100);
}

// Right halves, from the middle outwards. Letters are looked up in ink().
static const char *const car_art[] = {
    "HHH.....................", "HHHH....................", "BBBB....................", "BBBB....................",
    "WWWWWWWWWWWWWWWWB.......", "BBBBBBBBBBBBBBBBB.......", "BBBBBBBBBBBBBBBBB.......", "BBBBBBBBBBBBBBBBB.......",
    "BBBBBBBBBBBBBBBBB.......", "BBBBBBBBBBBBBBBBB.......", "DDDDDDDDDDDDDDDDB.......",
    "BBBB...........DB.KKKK..", "BBBB...........DKKKKKKK.", "BBBBB..........KKKKKKKKK", "BBBBBB.....AAAAKKTTTTTKK",
    "BBBBBBB...AA...KKKKKKKKK", "BBBBBBBB.AA....KKTTTTTKK", "BBBBBBBBBA.....KKKKKKKKK", "DBBBBBBBBAAAAAAKKTTTTTKK",
    "DDBBBBBBBA.....KKKKKKKKK", "RRDDBBBBBA.....KKTTTTTKK", "RRDDDDDDDDDDD..KKKKKKKKK", "KKKDKDKDKDKDK..KKTTTTTKK",
    "KKKDKDKDKDKDK...KKKKKKK.", "SSSSSSSSSSSSSSSSSSSSSSS.",
};
static const char *const pine_art[] = {
    "G.........", "Gg........", "Ggg.......", "GG........", "GGg.......", "GGGgg.....", "GGgggg....", "GG........", "GGGgg.....", "GGGGggg...",
    "GGGggggg..", "GGg.......", "GGGGgg....", "GGGGGggg..", "GGGGgggggg", "GGGggggggg", "N.........", "N.........", "N.........",
};
static const char *const oak_art[] = {
    "LLG.......", "LLLGGg....", "LLGLGGGg..", "LGLLGGGgg.", "LLLGGLGGgg", "GLGGLGGGgg", "LGGGGGGggg", "GGLGGGgGgg", "GGGGGgGggg", "GgGGggGgg.",
    "gGgggGgg..", "Ngggg.....", "N.........", "N.........", "N.........", "N.........",
};
static const char *const palm_art[] = {
    "GG.GGG....", "GLGGLLGG..", "GGLLGGGGG.", "NGGLLGGgGG", "NG.GGLG.gG", "N...GGLg.g", "N....GG.g.", "N.....G...", "N.........", "N.........",
    "N.........", "N.........", "N.........", "N.........", "N.........", "N.........",
};
static int ink(char ch, int body) {
    switch (ch) {
    case 'A': return GREY;    case 'H': return YELLOW;  case 'B': return body;       case 'W': return WHITE;   case 'D': return SHADE;
    case 'K': return TAR;     case 'T': return DARK;       case 'G': return GREEN;   case 'g': return PINEGREEN;
    case 'L': return LIME;    case 'N': return BROWN;      case 'R': return RED;     case 'S': return BLACK;
    default: return CLEAR;
    }
}
static int art(const char *const *rows, int count, double u, double v, int body) {
    int half = (int)strlen(rows[0]), j = (int)(v*count), i = (int)floor(u*2*half)-half;
    if (i < 0) i = -1-i;
    if (j < 0 || j >= count || i >= half) return CLEAR;
    return ink(rows[j][i], body);
}

// Scenery: the colour at u, v from the top left, both from 0 to 1.
static int scenery(int kind, unsigned seed, double u, double v) {
    static const uint8_t walls[] = { CREAM, PINK, SAND, WHITE, SALMON };
    static const uint8_t ads[][2] = { { RED, WHITE }, { YELLOW, BLACK }, { BLUE, WHITE }, { WHITE, RED } };
    static const char *const words[] = { "VOID", "TURBO", "FLIP", "NITRO" };
    switch (kind) {
    case PINE: return art(pine_art, SDL_arraysize(pine_art), u, v, 0);
    case OAK: return art(oak_art, SDL_arraysize(oak_art), u, v, 0);
    case PALM: return art(palm_art, SDL_arraysize(palm_art), u, v, 0);
    case HOUSE: {
        double a = u*5, b = v*(6+seed%4);
        if (v < .04) return ROOF;
        if (fmod(b, 1) > .86) return STONE;
        if (fmod(a, 1) > .3 && fmod(a, 1) < .72 && fmod(b, 1) > .25) return (seed>>((int)a+(int)b*3)%20 & 1) ? SKY2 : NAVY;
        return walls[seed%SDL_arraysize(walls)];
    }
    case STAND: {
        if (v < .1) return WHITE;
        if (v < .16 || u < .02 || u > .98) return GREY;
        if (v < .85) {
            if (fmod(v*14, 1) < .25) return DARK;
            static const uint8_t crowd[] = { RED, YELLOW, WHITE, BLUE, SALMON, NAVY, CREAM, DARK };
            return crowd[noise((unsigned)(u*46)*131+(unsigned)(v*14)*17+seed)%8];
        }
        return GREY;
    }
    case BOARD: {
        int k = seed%4;
        if (v > .6) return fabs(u-.2) < .03 || fabs(u-.8) < .03 ? DARK : CLEAR;
        if (u < .03 || u > .97 || v < .05 || v > .55) return DARK;
        int n = (int)strlen(words[k])*6-1, i = (int)floor((u-.1)/.8*n), j = (int)floor((v-.14)/.33*7);
        if (i >= 0 && i < n && i%6 < 5 && j >= 0 && j < 7 && font5[words[k][i/6]-32][i%6]>>j & 1) return ads[k][1];
        return ads[k][0];
    }
    case SIGN_LEFT: case SIGN_RIGHT: {
        if (v > .62) return fabs(u-.5) < .06 ? DARK : CLEAR;
        double w = kind == SIGN_LEFT ? u : 1-u;
        return fmod(w*2+fabs(v/.62-.5)*-1.2+2, 1) < .5 ? RED : WHITE;
    }
    case YACHT:
        if (v < .5) return fabs(u-.45) < .012 ? DARK : v > .3 && u > .3 && u < .7 ? (fmod(u*12, 1) < .5 && v > .38 ? NAVY : WHITE) : CLEAR;
        return u > (v-.5)*.35 && u < 1-(v-.5)*.6 ? (v > .86 ? BLUE : WHITE) : CLEAR;
    }
    return CLEAR;
}
// Scenery is painted once at a fixed size and then only copied, larger or smaller.
enum { TEX = 128, LOOKS = 8 };
static uint8_t paint[YACHT+1][LOOKS][TEX][TEX];
static void paint_scenery(void) {
    static bool done;
    if (done) return;
    done = true;
    for (int kind = PINE; kind <= YACHT; kind++) for (unsigned look = 0; look < LOOKS; look++)
        for (int j = 0; j < TEX; j++) for (int i = 0; i < TEX; i++)
            paint[kind][look][j][i] = (uint8_t)scenery(kind, look+(noise(look+5)&~7u), (i+.5)/TEX, (j+.5)/TEX);
}
// x is the middle, y the ground, sc pixels per metre.
static void draw_object(int kind, unsigned seed, double w, double h, double x, double y, double sc) {
    w *= sc; h *= sc;
    if (h < 1.5) return;
    int x0 = (int)lround(x-w/2), x1 = (int)lround(x+w/2), y0 = (int)lround(y-h), y1 = (int)lround(y);
    int from = SDL_max(x0, 0), to = SDL_min(x1, RW);
    if (from >= to || y1 <= y0) return;
    unsigned du = (TEX<<16)/(unsigned)(x1-x0);
    for (int j = SDL_max(y0, clip0); j < SDL_min(y1, clip1); j++) {
        const uint8_t *row = paint[kind][seed%LOOKS][(int)((j+.5-y0)*TEX/(y1-y0))];
        unsigned u = du/2+(unsigned)(from-x0)*du;
        for (int i = from; i < to; i++, u += du) if (row[u>>16] != CLEAR) rb[j][i] = row[u>>16];
    }
}
// A sign or a car turned about its middle. Kind 0 is a car.
static void draw_turned(int kind, unsigned seed, int body, double x, double y, double w, double h, double turn) {
    double c = cos(turn), t = sin(turn), reach = hypot(w, h)/2;
    for (int j = (int)(y-reach); j <= (int)(y+reach); j++) for (int i = (int)(x-reach); i <= (int)(x+reach); i++) {
        double dx = i+.5-x, dy = j+.5-y, u = (dx*c+dy*t)/w+.5, v = (dy*c-dx*t)/h+.5;
        if (u < 0 || v < 0 || u >= 1 || v >= 1) continue;
        int ink = kind ? paint[kind][seed%LOOKS][(int)(v*TEX)][(int)(u*TEX)] : art(car_art, SDL_arraysize(car_art), u, v, body);
        if (ink != CLEAR) rdot(i, j, ink);
    }
}
// lean moves the front of the car, drawn at the top, into the bend.
static void draw_car(double x, double y, double w, int body, double lean, int phase) {
    int rows = SDL_arraysize(car_art);
    double h = w*rows/48*1.15;
    int x0 = (int)lround(x-w/2), x1 = (int)lround(x+w/2), y0 = (int)lround(y-h), y1 = (int)lround(y);
    for (int j = y0; j < y1; j++) {
        double v = (j+.5-y0)/(y1-y0);
        int shift = (int)lround(lean*w*.07*(1-v));
        for (int i = x0; i < x1; i++) {
            double u = (i+.5-x0)/(x1-x0);
            int c = art(car_art, rows, u, v, body);
            if (c == DARK && ((int)(v*rows)/2+phase)%2) c = TAR;    // the tread runs
            if (c != CLEAR) rdot(i+shift, j, c);
        }
    }
    if (body != RED || w < 46) return;
    // The player's sponsor across the rear wing, in whole pixels to stay readable.
    static const char *const sponsor = "KETTLE";
    int size = (int)((w+2)/48), wide = (int)strlen(sponsor)*4*size-size, mid = (int)lround(y0+h*7/rows);
    int left = (int)lround(x+lean*w*.07*(1-7.0/rows))-wide/2, top = mid-5*size/2;
    box(left-size, top-size, left+wide+size, top+6*size, WHITE);
    for (int k = 0; sponsor[k]; k++) for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++)
        if (glyph(sponsor[k])[j*3+i] == '1')
            box(left+(4*k+i)*size, top+j*size, left+(4*k+i+1)*size, top+(j+1)*size, BLACK);
}

// Fill between two upright edges, each with a top and a bottom.
static void upright(double xa, double ta, double ba, double xb, double tb, double bb, int c) {
    if (xa > xb) { double t = xa; xa = xb; xb = t; t = ta; ta = tb; tb = t; t = ba; ba = bb; bb = t; }
    int x0 = (int)floor(xa), x1 = (int)ceil(xb);
    if (x1 <= x0) x1 = x0+1;
    for (int x = SDL_max(0, x0); x < SDL_min(RW, x1); x++) {
        double t = xb > xa ? clampd((x-xa)/(xb-xa), 0, 1) : 0;
        int y0 = (int)lround(ta+(tb-ta)*t), y1 = (int)lround(ba+(bb-ba)*t);
        for (int y = SDL_max(y0, clip0); y < SDL_min(y1, clip1); y++) rb[y][x] = (uint8_t)c;
    }
}

static void paint_sky(void) {
    static const uint8_t skies[CIRCUITS][5] = {
        { SKY1, SKY1, SKY2, SKY2, SKY3 }, { BLUE, SKY1, SKY1, SKY2, SKY3 }, { BLUE, SKY1, SKY2, SKY3, CREAM }, { SKY1, SKY2, SKY3, CREAM, CREAM },
        { SKY1, SKY2, SKY3, CREAM, SALMON }, { SKY2, SKY2, SKY3, SKY3, STONE }, { BLUE, SKY1, SKY2, CREAM, SAND }, { BLUE, BLUE, SKY1, SKY2, SKY3 },
        { BLACK, NAVY, NAVY, NAVY, BLUE }, { TAR, SHADE, SHADE, ROOF, ORANGE } };
    static const uint8_t bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    if (sky_of == road.circuit) return;
    sky_of = road.circuit;
    const uint8_t *tone = skies[road.circuit];
    for (int y = SKY_Y; y < HORIZON; y++) {
        double t = (double)(y-SKY_Y)/(HORIZON-SKY_Y)*3.99;
        int k = (int)t;
        for (int x = 0; x < RW; x++) sky_art[y][x] = tone[k+((t-k)*16 > bayer[y&3][x&3])];
    }
    // Stars and northern lights over the polar night.
    if (road.circuit == POLARIS) for (int x = 0; x < RW; x++) {
        if (x%3 == 0) sky_art[SKY_Y+(int)(noise((unsigned)x)%90)][x] = STONE;
        for (int k = 0; k < 2; k++) {
            int y0 = 66+k*24+(int)(11*sin(x*.03+k*2)+5*sin(x*.081)), tall = 26+(int)(9*sin(x*.07+k));
            for (int v = 0; v < tall; v++) if (bayer[(y0+v)&3][x&3] < 15*(1-(double)v/tall)) sky_art[y0+v][x] = v < 4 ? k ? CYAN : LIME : k ? SKY1 : GRASS1;
        }
    }
}
static void backdrop(double heading) {
    paint_sky();
    memcpy(rb[SKY_Y], sky_art[SKY_Y], (HORIZON-SKY_Y)*RW);
    for (int x = 0; x < RW; x++) {
        double a = (x-RW/2)/FOCAL-heading;
        double cloud = sin(3*a)+sin(7*a+1)+.6*sin(17*a+2);
        if (cloud > .7 && road.circuit != POLARIS) {
            int h = (int)((cloud-.7)*8), base = 100+(int)(10*sin(2*a));
            for (int y = base-h; y < base+h/3; y++) rb[y][x] = road.circuit == VULCANO ? y > base-1 ? TAR : DARK : y > base-1 ? SKY3 : WHITE;
        }
        double far, near;
        int c1, c2, block = (int)floor((a+20)*24);
        if (road.circuit == MONACO) {
            far = 30+16*sin(2*a+1)+9*sin(5*a)+4*sin(13*a); near = 0; c1 = MAUVE; c2 = BLUE;
            near = 6+noise((unsigned)block)%22;
        } else if (road.circuit == SPA) {
            far = 22+9*sin(3*a)+5*sin(7*a+2); near = 9+4*sin(5*a+1)+2*fabs(sin(60*a)); c1 = HILL; c2 = PINEGREEN;
        } else if (road.circuit == SPIELBERG || road.circuit == POLARIS) {
            far = 34+14*sin(3*a+1)+9*fabs(sin(8*a))+4*sin(19*a); near = 10+4*sin(5*a)+3*fabs(sin(45*a));
            c1 = road.circuit == POLARIS ? SKY2 : HILL; c2 = road.circuit == POLARIS ? STONE : PINEGREEN;
        } else if (road.circuit == VULCANO) {
            // The mountain itself, with a glowing top, in one direction only.
            double off = remainder(a-1, 2*PI);
            far = fmax(12+5*sin(6*a), 78-fabs(off)*120); if (fabs(off) < .1) far = 66-3*sin(60*a);
            near = 7+4*fabs(sin(31*a)); c1 = SHADE; c2 = TAR;
        } else {
            far = 9+3*sin(4*a); near = 6+2*fabs(sin(40*a))+2*fabs(sin(23*a)); c1 = HILL; c2 = PINEGREEN;
        }
        for (int y = HORIZON-(int)far; y < HORIZON; y++) rb[y][x] = (uint8_t)c1;
        if (road.circuit == SPIELBERG || road.circuit == POLARIS) for (int y = HORIZON-(int)far; y < HORIZON-(int)far*2/3; y++) rb[y][x] = WHITE;
        if (road.circuit == VULCANO && far > 50) for (int y = HORIZON-(int)far; y < HORIZON-(int)far+4+(int)(noise((unsigned)(x/3))%18); y++) rb[y][x] = (y+x)%3 ? ORANGE : YELLOW;
        for (int y = HORIZON-(int)near; y < HORIZON; y++)
            rb[y][x] = (uint8_t)(road.circuit != MONACO ? c2 : (y%4 == 1 && x%3 == 1) ? NAVY : noise((unsigned)block+9)%3 ? CREAM : SALMON);
    }
}

typedef struct { double x, y, sc, z; int clip; } Edge;

static void ground_row(const Edge *n, const Edge *f, int y, int id, double half) {
    double t = (y+.5-n->y)/(f->y-n->y), x = n->x+(f->x-n->x)*t, sc = n->sc+(f->sc-n->sc)*t;
    double bend = road.bend[id];
    bool odd = id/3%2, sharp = fabs(bend) > .006;
    int left, right;
    if (road.circuit == MONACO) {
        left = right = odd ? STONE : GREY;
        if (road.sea[id]) left = noise((unsigned)(y*7+id))%5 ? BLUE : SKY1;
        if (road.tunnel[id]) left = right = DARK;
    } else {
        static const uint8_t snow[2] = { SKY3, WHITE }, ash[2] = { DARK, TAR };
        left = right = road.circuit == POLARIS ? snow[odd] : road.circuit == VULCANO ? ash[odd] : odd ? GRASS1 : GRASS2;
        if (road.circuit == VULCANO && id/4%5 == 0) { int hot = noise((unsigned)(y*5+id))%4 ? ORANGE : YELLOW; if (id/20%2) left = hot; else right = hot; }      // streams of lava
        int trap = road.circuit == POLARIS ? odd ? SKY2 : SKY1 : road.circuit == VULCANO ? odd ? BROWN : ROOF : odd ? SAND : CREAM;
        if (sharp && bend > 0) right = trap;
        if (sharp && bend < 0) left = trap;
    }
    int l = (int)lround(x-half*sc), r = (int)lround(x+half*sc);
    span(0, l, y, left); span(r, RW, y, right);
    double kerb = .9*sc;
    if (fabs(bend) > .0035 && !road.tunnel[id]) {
        int c = id%2 ? RED : WHITE;
        span((int)lround(l-kerb), l, y, c); span(r, (int)lround(r+kerb), y, c);
    }
    span(l, r, y, odd ? ASPHALT1 : ASPHALT2);
    int w = (int)lround(.22*sc);
    if (w > 0) { span(l, l+w, y, WHITE); span(r-w, r, y, WHITE); }
    if (id == 0) for (int i = 0; i < 12; i++)            // the finish line
        span((int)lround(x+(i-6)*half/6*sc), (int)lround(x+(i-5)*half/6*sc), y, (i+(int)(t*4))%2 ? WHITE : BLACK);
    else if (id > road.pieces-14 && t < .25) {           // grid slots
        double m = id%2 ? 2.4 : -2.4;
        span((int)lround(x+(m-1.3)*sc), (int)lround(x+(m+1.3)*sc), y, WHITE);
    }
}

static void draw_road(void) {
    static Edge e[VIEW+1];
    const Car *me = &race.me;
    double half = circuits[road.circuit].half;
    double eye = me->at-CAR_Z, within = eye/SEG_M-floor(eye/SEG_M);
    int base = piece(eye), n = road.pieces;
    int here = piece(me->at);
    double part = me->at/SEG_M-floor(me->at/SEG_M);
    double ground = road.height[here]+(road.height[(here+1)%n]-road.height[here])*part;
    double shake = race.rough && me->v > 5 ? (int)(race.time*30)%2*.25 : 0;
    double cam_x = me->x*.8, cam_y = ground+CAM_H+shake;
    // Follow the bends from the player's car onwards. The piece the car is in counts by
    // the part still ahead, or the road would jump at every joint.
    double look = -tan(clampd(me->angle*VIEW_TURN, -1, 1)), x = 0, dx = look, last = 0;
    for (int i = 0; i <= VIEW; i++) {
        int id = (base+i)%n;
        double ahead = (i-within)*SEG_M-CAR_Z, z = fmax(2, ahead+CAR_Z);
        if (ahead <= 0) x = look*(z-CAR_Z);
        else {
            if (!last) x = 0;
            double ds = ahead-last, bend = clampd(road.bend[(id+n-1)%n], -.03, .03);
            x += dx*ds-bend*ds*ds/2;
            dx -= bend*ds;
            last = ahead;
        }
        e[i].z = z; e[i].sc = FOCAL/z;
        e[i].x = RW/2+(x-cam_x)*e[i].sc;
        e[i].y = HORIZON+(cam_y-road.height[id])*e[i].sc;
    }
    clip0 = SKY_Y; clip1 = DASH_Y;
    box(0, HORIZON, RW, DASH_Y, road.circuit == MONACO ? GREY : road.circuit == POLARIS ? SKY3 : road.circuit == VULCANO ? TAR : GRASS2);
    int top = DASH_Y;
    for (int i = 0; i < VIEW; i++) {
        e[i].clip = top;
        int y1 = SDL_min(top, (int)ceil(e[i].y-.5)), y2 = (int)ceil(e[i+1].y-.5);
        for (int y = SDL_max(y2, SKY_Y); y < y1; y++) ground_row(&e[i], &e[i+1], y, (base+i)%n, half);
        top = SDL_max(SKY_Y, SDL_min(top, y2));
    }
    for (int i = VIEW-1; i >= 0; i--) {
        const Edge *a = &e[i], *b = &e[i+1];
        int id = (base+i)%n;
        clip1 = SDL_max(a->clip, SKY_Y);
        if (road.circuit == MONACO) {
            bool roof = road.tunnel[id];
            double high = roof ? 13 : 1.2, off = half+.9;
            for (int side = -1; side <= 1; side += 2) {
                double xa = a->x+side*off*a->sc, xb = b->x+side*off*b->sc;
                int c = roof ? (id%4 < 2 ? MAUVE : SHADE) : id%4 < 2 ? RED : WHITE;
                upright(xa, a->y-high*a->sc, a->y, xb, b->y-high*b->sc, b->y, c);
                if (roof) {
                    upright(xa, a->y-high*a->sc, a->y-10*a->sc, xb, b->y-high*b->sc, b->y-10*b->sc, id%2 ? YELLOW : SHADE);
                    upright(xa, a->y-1.2*a->sc, a->y, xb, b->y-1.2*b->sc, b->y, id%4 < 2 ? RED : WHITE);
                } else upright(xa, a->y-.45*a->sc, a->y, xb, b->y-.45*b->sc, b->y, GREY);
            }
            if (roof) {
                int y0 = (int)lround(a->y-high*a->sc), y1 = (int)lround(b->y-high*b->sc);
                for (int y = SDL_max(y0, clip0); y < SDL_min(y1, clip1); y++) {
                    double t = (double)(y-y0)/(y1-y0), m = a->x+(b->x-a->x)*t, w = off*(a->sc+(b->sc-a->sc)*t);
                    span((int)floor(m-w), (int)ceil(m+w), y, id%4 < 2 ? DARK : TAR);
                }
                if (!road.tunnel[(id+n-1)%n]) {          // the front of the hotel above the entrance
                    int l = (int)lround(a->x-off*a->sc), r = (int)lround(a->x+off*a->sc), up = (int)lround(a->y-high*a->sc);
                    int over = (int)lround(a->y-24*a->sc), low = (int)lround(a->y);
                    box(0, over, RW, up, CREAM); box(0, up, l, low, CREAM); box(r, up, RW, low, CREAM);
                    box(0, up-(int)ceil(a->sc), RW, up, STONE);
                }
            }
        }
        for (int side = 0; side < 2; side++) {
            int kind = road.object[id][side];
            if (!kind || a->z < CAR_Z-1) continue;      // passed already, it would only hide the car
            unsigned seed;
            double w, h, off = object_place(id, side, &seed, &w, &h);
            draw_object(kind, seed, w, h, a->x+off*a->sc, a->y+1, a->sc);
        }
        if (id == 1) {                                   // the gantry with the start lights
            int l = (int)lround(a->x-(half+1.5)*a->sc), r = (int)lround(a->x+(half+1.5)*a->sc), post = SDL_max(1, (int)lround(.4*a->sc));
            int y0 = (int)lround(a->y-9*a->sc), y1 = (int)lround(a->y-6.8*a->sc);
            box(l, y0, l+post, (int)a->y, GREY); box(r-post, y0, r, (int)a->y, GREY);
            for (int y = SDL_max(y0, clip0); y < SDL_min(y1, clip1); y++) for (int q = SDL_max(l, 0); q < SDL_min(r, RW); q++)
                rb[y][q] = (uint8_t)(((int)((q-l)*16.0/(r-l))+(int)((y-y0)*2.99/(y1-y0)))%2 ? WHITE : BLACK);
        }
        for (int k = -1; k < RIVALS; k++) {
            const Car *c = k < 0 ? me : &race.rival[k];
            double z = c->at-eye;
            if (z < i*SEG_M-within*SEG_M || z >= (i+1)*SEG_M-within*SEG_M || z < 4) continue;
            double t = (z-(i-within)*SEG_M)/SEG_M, sc = FOCAL/z;
            // Undo the perspective before mixing the ends of the piece.
            double mid = (a->x-RW/2)/a->sc*(1-t)+(b->x-RW/2)/b->sc*t, up = (a->y-HORIZON)/a->sc*(1-t)+(b->y-HORIZON)/b->sc*t;
            double lean = k < 0 ? clampd(race.steer*.6+me->angle*2.5, -1.6, 1.6) : -clampd(road.bend[id]*60, -1, 1);
            if (k < 0) {
                if (race.rough && c->v > 8) for (int q = 0; q < 14; q++) {
                    unsigned r = noise((unsigned)(q*31+(int)(race.time*20)*7));
                    int px = RW/2+(int)((c->x-cam_x)*sc)+(q%2 ? 15 : -15)+(int)(r%15)-7, py = HORIZON+(int)(up*sc)-(int)(r>>8)%14;
                    box(px, py, px+2, py+2, fabs(road.bend[here]) > .006 ? SAND : GRASS1);
                }
                if (race.slip > .1 || (race.braking && c->v > 45)) for (int q = 0; q < 10; q++) {
                    unsigned r = noise((unsigned)(q*57+(int)(race.time*20)*11));
                    int px = RW/2+(int)((c->x-cam_x)*sc)+(q%2 ? 17 : -17)+(int)(r%11)-5, py = HORIZON+(int)(up*sc)-(int)(r>>8)%10;
                    box(px, py, px+3, py+2, q%3 ? STONE : WHITE);
                }
            }
            if (c->out > 0) {                            // tumbling, then lying on its side
                double t = 1-c->out/CRASH_TIME, roll = fmin(1, t*1.6), hop = 2.6*fabs(sin(roll*2*PI))*(1-roll);
                double cx = RW/2+(mid+c->x)*sc, cy = HORIZON+up*sc-(hop+.8)*sc, w = 2.35*sc;
                for (int q = 0; q < 16; q++) {
                    unsigned r = noise((unsigned)(q*91+(int)(race.time*15)*13));
                    int size = SDL_max(1, (int)(sc*(.15+r%4*.09)));
                    int px = (int)(cx+((int)(r>>4)%100-50)*.03*sc), py = (int)(cy-(r>>12)%100*.035*sc);
                    box(px, py, px+size, py+size, t < .35 ? (q%3 ? ORANGE : YELLOW) : q%2 ? GREY : DARK);
                }
                draw_turned(0, 0, k < 0 ? RED : liveries[k], cx, cy, w, w*.6, roll*(k%2 ? 2.4 : -2.4)*PI);
                continue;
            }
            if ((int)((k < 0 ? race.ghost : fmax(0, c->wait))*10)%2) continue;
            draw_car(RW/2+(mid+c->x)*sc, HORIZON+up*sc, 2.35*sc, k < 0 ? RED : liveries[k], lean, (int)(c->at*2));
            if (k < 0 && race.braking) {
                int px = (int)lround(RW/2+(mid+c->x)*sc), py = (int)lround(HORIZON+up*sc);
                box(px-3, py-9, px+3, py-5, SALMON);
            }
        }
        for (int k = 0; k < BITS; k++) {
            const Bit *f = &race.bit[k];
            double z = f->at-eye;
            if (f->life <= 0 || z < i*SEG_M-within*SEG_M || z >= (i+1)*SEG_M-within*SEG_M || z < 4) continue;
            double t = (z-(i-within)*SEG_M)/SEG_M, sc = FOCAL/z;
            double mid = (a->x-RW/2)/a->sc*(1-t)+(b->x-RW/2)/b->sc*t, up = (a->y-HORIZON)/a->sc*(1-t)+(b->y-HORIZON)/b->sc*t;
            double px = RW/2+(mid+f->x)*sc, py = HORIZON+(up-f->up)*sc;
            if (f->kind) {
                double w, h;
                sprite_size(f->kind, f->seed, &w, &h);
                draw_turned(f->kind, f->seed, 0, px, py-h*sc/2, w*sc, h*sc, f->turn);
            } else {
                int size = SDL_max(1, (int)lround(.28*sc));
                box((int)px, (int)py-size, (int)px+size, (int)py, f->colour);
            }
        }
    }
    clip0 = 0; clip1 = RH;
}

// The lap as a map inside a box, with a dot per car.
static void draw_map(int x, int y, int w, int h, bool cars, int size) {
    double sc = fmin(w/(road.maxx-road.minx), h/(road.maxy-road.miny));
    double ox = x+(w-sc*(road.maxx-road.minx))/2, oy = y+(h-sc*(road.maxy-road.miny))/2;
#define MAP_X(i) (ox+sc*(road.x[i]-road.minx))
#define MAP_Y(i) (oy+sc*(road.maxy-road.y[i]))
    static uint8_t kept[2][200][RW];     // the drawn line, for the race and for the title
    static int of[2] = { -1, -1 };
    if (of[cars] != road.circuit) {
        for (int j = 0; j < h+8; j++) memset(&rb[y-4+j][x-4], cars ? TAR : BLACK, w+8);
        for (int i = 0; i < road.pieces; i++) {
            int j = (i+1)%road.pieces;
            rline(MAP_X(i), MAP_Y(i), MAP_X(j), MAP_Y(j), size, cars ? STONE : WHITE);
        }
        for (int j = 0; j < h+8; j++) memcpy(kept[cars][j], &rb[y-4+j][x-4], w+8);
        of[cars] = road.circuit;
    }
    for (int j = 0; j < h+8; j++) memcpy(&rb[y-4+j][x-4], kept[cars][j], w+8);
    int s = (int)lround(MAP_X(0)), t = (int)lround(MAP_Y(0)), m = size+1;
    box(s-m, t-m, s+m, t+m, cars ? WHITE : RED);
    for (int k = RIVALS-1; cars && k >= -1; k--) {
        int i = piece(k < 0 ? race.me.at : race.rival[k].at);
        int px = (int)lround(MAP_X(i)), py = (int)lround(MAP_Y(i));
        if (k < 0) { box(px-3, py-3, px+4, py+4, BLACK); box(px-2, py-2, px+3, py+3, RED); }
        else box(px-1, py-1, px+2, py+2, liveries[k]);
    }
#undef MAP_X
#undef MAP_Y
}

static void draw_hud(void) {
    char s[40];
    box(0, 0, RW, SKY_Y, BLACK);
    box(0, SKY_Y-1, RW, SKY_Y, GREY);
    rtext("LAP", 6, 3, 1, YELLOW);
    snprintf(s, sizeof s, "%d/%d", SDL_min(race.laps+1, LAPS), LAPS);
    rtext(s, 6, 13, 2, WHITE);
    rtext_c("TIME", 110, 3, 1, YELLOW);
    time_text(s, sizeof s, race.state == OVER ? race.me.done : race.clock);
    rtext_c(s, 110, 13, 2, WHITE);
    rtext("POS", 180, 3, 1, YELLOW);
    snprintf(s, sizeof s, "%d/%d", race.place, RIVALS+1);
    rtext(s, 180, 13, 2, WHITE);
    if (race.laps) {
        char t[16];
        time_text(t, sizeof t, race.lap[race.laps-1]);
        snprintf(s, sizeof s, "LAST LAP %s", t);
        rtext(s, 6, 30, 1, STONE);
    }
    if (race.best_lap[road.circuit]) {
        char t[16];
        time_text(t, sizeof t, race.best_lap[road.circuit]/1000.0);
        snprintf(s, sizeof s, "BEST %s", t);
        rtext(s, 218-rtext_w(s, 1), 30, 1, STONE);
    }

    box(0, DASH_Y, RW, RH, TAR);
    box(0, DASH_Y, RW, DASH_Y+2, GREY);
    double revs;
    int gear = gear_of(race.me.v, &revs);
    if (race.state == PLAYING && race.time < START_LIGHTS) { revs = race.throttle ? .75+.1*sin(race.time*30) : .12; gear = 0; }
    for (int i = 0; i < 22; i++)
        box(8+i*6, DASH_Y+9, 12+i*6, DASH_Y+19, i < revs*22 ? (i > 18 ? RED : i > 13 ? YELLOW : LIME) : DARK);
    snprintf(s, sizeof s, "%3d", (int)lround(race.me.v*3.6));
    rtext(s, 8, DASH_Y+29, 4, WHITE);
    rtext("KM/H", 8, DASH_Y+64, 1, STONE);
    box(94, DASH_Y+27, 126, DASH_Y+60, BLACK);
    snprintf(s, sizeof s, "%c", gear ? '0'+gear : 'N');
    rtext_c(s, 111, DASH_Y+30, 4, YELLOW);
    rtext_c("GEAR", 111, DASH_Y+64, 1, STONE);
    rtext(race.dirty ? "OFF LIMITS" : "CLEAN LAP", 8, DASH_Y+76, 1, race.dirty ? SALMON : LIME);
    draw_map(148, DASH_Y+10, 82, 70, true, 1);
}

// Above the road: start lights, messages and the corner that is coming up.
static void draw_calls(void) {
    if (race.time < START_LIGHTS && race.clock == 0) {
        box(66, 62, 174, 90, BLACK); box(68, 64, 172, 88, DARK);
        for (int i = 0; i < 4; i++) {
            int x = 82+i*25;
            for (int y = -8; y <= 8; y++) for (int q = -8; q <= 8; q++)
                if (q*q+y*y <= 68) rdot(x+q, 76+y, race.time > i*.8+.3 ? RED : BLACK);
        }
        rtext_shadow(circuits[road.circuit].name, RW/2, 100, 2, WHITE);
        return;
    }
    int here = piece(race.me.at);
    double v = race.me.v, allowed = road.pace[piece(race.me.at+v*TRAVEL*WARN)];
    if (race.msg_t > 0) rtext_shadow(race.msg, RW/2, 50, 3, YELLOW);
    else if (road.name[here]) {
        const char *name = road.name[here];
        rtext_shadow(name, RW/2, 52, rtext_w(name, 2) > 190 ? 1 : 2, WHITE);
        int dir = road.bend[road.apex[here]] > 0 ? -1 : 1, x = RW/2, c = v > allowed*1.04 ? RED : YELLOW;
        for (int k = -1; k <= 1; k++) for (int j = -7; j <= 7; j++)
            box(x+k*12+dir*(4-abs(j))-2, 80+j, x+k*12+dir*(4-abs(j))+4, 81+j, c);
        if (c == RED && (int)(race.time*8)%2) rtext_shadow("BRAKE", RW/2, 94, 2, RED);
    }
}

static void draw_result(void) {
    static const char *const endings[] = { "WINNER!", "2ND PLACE", "3RD PLACE" };
    char s[40], t[16];
    clip0 = 0; clip1 = RH;
    box(14, 54, 226, 400, BLACK);
    box(16, 56, 224, 398, YELLOW);
    box(18, 58, 222, 396, NAVY);
    if (race.place <= 3) snprintf(s, sizeof s, "%s", endings[race.place-1]);
    else snprintf(s, sizeof s, "%dTH PLACE", race.place);
    rtext_shadow(s, RW/2, 70, 3, race.place == 1 ? YELLOW : WHITE);
    rtext_c(circuits[road.circuit].name, RW/2, 100, 2, SKY2);
    for (int i = 0; i < LAPS; i++) {
        time_text(t, sizeof t, race.lap[i]);
        snprintf(s, sizeof s, "LAP %d  %s", i+1, t);
        rtext(s, 34, 128+i*14, 1, WHITE);
        rtext(race.clean[i] ? "CLEAN" : "OFF LIMITS", 140, 128+i*14, 1, race.clean[i] ? LIME : SALMON);
    }
    time_text(t, sizeof t, race.me.done);
    snprintf(s, sizeof s, "TOTAL  %s", t);
    rtext(s, 34, 164, 1, YELLOW);
    if ((race.record_race || race.record_lap) && fmod(race.time, .8) < .55)
        rtext_c(race.record_race ? "NEW RACE RECORD" : "NEW LAP RECORD", RW/2, 194, 2, LIME);
    // The order at the moment the player finished.
    for (int place = 1, k = 0; place <= RIVALS+1; place++) {
        int y = 222+(place-1)*17;
        bool me = place == race.place;
        int who = me ? 0 : race.order[k++];
        const char *name = me ? "YOU" : drivers[who];
        int c = me ? RED : liveries[who];
        if (me) box(30, y-3, 210, y+12, BLUE);
        snprintf(s, sizeof s, "%d", place);
        rtext(s, 38, y+1, 1, WHITE);
        box(56, y+1, 70, y+8, c);
        rtext(name, 80, y+1, 1, me ? YELLOW : WHITE);
    }
    if (race.time > 1.5 && fmod(race.time, 1.2) < .8) rtext_c("PRESS START", RW/2, 372, 2, WHITE);
}

static void draw_race_title(void) {
    const Circuit *c = &circuits[race.choice];
    char s[48], t[16];
    load_circuit(race.choice);
    for (int y = 0; y < RH; y++) for (int x = 0; x < RW; x++) rb[y][x] = y < 124 ? NAVY : BLACK;
    for (int y = 0; y < 16; y++) for (int x = 0; x < RW; x++) rb[y][x] = (x/8+y/8)%2 ? WHITE : BLACK;
    for (int y = 0; y < 5; y++) box(0, 92+y*5, RW, 93+y*6, y%2 ? RED : ORANGE);
    rtext_shadow("GRAND PRIX", RW/2-6, 32, 3, YELLOW);
    draw_car(RW/2+(int)(3*sin(race.time*1.3)), 118, 112, RED, sin(race.time*1.3), (int)(race.time*12));
    box(0, 124, RW, 126, WHITE);
    rtext_c("CHOOSE A CIRCUIT", RW/2, 138, 1, STONE);
    rtext_shadow(c->name, RW/2, 156, 3, WHITE);
    rtext_c(c->place, RW/2, 184, 1, SKY2);
    draw_map(38, 206, 164, 158, false, 3);
    int blink = fmod(race.time, .8) < .5 ? YELLOW : ORANGE;
    for (int j = -10; j <= 10; j++) {
        int w = 10-abs(j);
        box(18-w, 285+j, 20, 286+j, blink);
        box(RW-20, 285+j, RW-18+w, 286+j, blink);
    }
    if (race.best_lap[race.choice]) {
        time_text(t, sizeof t, race.best_lap[race.choice]/1000.0);
        snprintf(s, sizeof s, "BEST LAP   %s", t);
        rtext_c(s, RW/2, 384, 1, LIME);
        time_text(t, sizeof t, race.best_race[race.choice]/1000.0);
        snprintf(s, sizeof s, "BEST RACE  %s", t);
        if (race.best_race[race.choice]) rtext_c(s, RW/2, 397, 1, LIME);
    } else rtext_c("NO TIME SET YET", RW/2, 390, 1, STONE);
    rtext_c("2 LAPS", RW/2, 414, 1, WHITE);
    if (fmod(race.time, 1.6) < 1.25) rtext_c("PRESS START", RW/2, 434, 2, WHITE);
    rtext_c("START GAS    RED BUTTON BRAKE", RW/2, 464, 1, STONE);
    rtext_c("FLIPPERS STEER", RW/2, 477, 1, STONE);
}

static void paint_race(void) {
    paint_scenery();
    if (race.state == ATTRACT) draw_race_title();
    else {
        int i = piece(race.me.at);
        double part = race.me.at/SEG_M-floor(race.me.at/SEG_M);
        double turn = road.turn[i]+remainder(road.turn[(i+1)%road.pieces]-road.turn[i], 2*PI)*part;
        backdrop(turn-race.me.angle*VIEW_TURN);
        draw_road();
        draw_hud();
        if (race.state == OVER) draw_result(); else draw_calls();
    }
}
