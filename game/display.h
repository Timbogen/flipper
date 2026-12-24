// Native pixel artwork. Cache the stippled sky and planet separately from
// moving objects so the Pi only draws the foreground on each frame.
enum { TITLE_PLANET_Y = 560, TITLE_PLANET_R = 200 };

static unsigned noise(unsigned x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

static void orbit(int x, int y, double a, double b, double slope, bool front) {
    for (double t = 0; t < PI; t += .65 / (a * art_s)) {
        double u = a * cos(t);
        pset(x + u, y + slope*u + (front ? 1 : -1)*b*sin(t), 1);
    }
}

static void planet(int x, int y, int r) {
    for (int pass = 0; pass <= 1; pass++) {
        for (int j = 0; j < 10; j++) {
            if (j >= 6) continue;
            double a = r * (1.52 + .038*j);
            orbit(x, y, a, a*.14, -.25, pass);
        }
        if (pass) break;
        // Shade every panel pixel from its position in art space.
        int px = (int)lround(ax(x)), py = (int)lround(ay(y)), n = (int)ceil(r*art_s);
        for (int j = -n; j <= n; j++) for (int i = -n; i <= n; i++) {
            double u = i/art_s, v = j/art_s;
            double d = r*r - u*u - v*v;
            if (d < 0) continue;
            double z = sqrt(d);
            double light = (-.65*u - .65*v - .39*z) / r;
            double band = v + .25*u - .15*z + 2*sin(.08*u);
            double albedo = .68 + .18*sin(band*.43) + .1*sin(band*1.6);
            double density = light*albedo + .17*exp(-z*.09);
            dot(px+i, py+j, (noise((py+j)*W+px+i) & 65535) < density*65535);
        }
        ring(x, y, r, 1); ring(x, y, r-1, 1);
    }
}

static void logo(int y) {
    capsule(117,y-18,147,y+18,5,1);
    capsule(147,y+18,177,y-18,5,1);
    disc(246,y,28,1); disc(246,y,19,0);
    orbit(246,y,58,8,-.4,false); orbit(246,y,58,8,-.4,true);
    rect(325,y-22,11,45,1);
    rect(384,y-22,54,45,1); disc(438,y,22,1);
    rect(395,y-13,43,27,0); disc(438,y,13,0);
}

// Engraved metal. The bright lip catches light from the upper left,
// with stippled midtones between the highlights and the dark bore.
static void bezel(int x, int y, int r, int width) {
    int px = (int)lround(ax(x)), py = (int)lround(ay(y)), n = (int)ceil(r*art_s);
    for (int v=-n; v<=n; v++) for (int u=-n; u<=n; u++) {
        double i = u/art_s, j = v/art_s;
        double depth = r-hypot(i,j);
        if (depth < 0 || depth > width) continue;
        double light = .42-.4*(i+j)/r;
        if (depth<2 || depth>width-2) light=.94;
        if (depth>width-4 && depth<=width-2) light=.04;
        dot(px+u,py+v,(noise((px+u)+(py+v)*W)&255) < light*255);
    }
}

static void rail_art(int side, double width, int color) {
    for (int i=ramp_start[side]; i<ramp_end[side]; i++) {
        const Seg *g = &segs[i];
        capsule(UNIT*g->x1,UNIT*g->y1,UNIT*g->x2,UNIT*g->y2,width,color);
    }
}

// Cache the raised deck silhouette so the lower ball disappears gradually
// behind the bridge while a second ball can still be drawn on top.
enum { BRIDGE_X = 32, BRIDGE_Y = 840, BRIDGE_W = 175, BRIDGE_H = 164 };
static uint8_t bridge_mask[W * H];

static void ramp_arrow(double x, double y, double dx, double dy, double opacity) {
    for (int sign=-1; sign<=1; sign+=2)
        stroke(x-sign*dy,y+sign*dx,x+dx,y+dy,2,1,opacity);
}

// The flared entrances are asymmetric around the ball's travel path.
static Point lane_center(int side, double d) {
    Point center = lerp(ramp_edge(side,d,-1),ramp_edge(side,d,1),.5);
    if (side == LEFT_ORBIT && d > 0) {
        // The pocket and divider reach the same height at different distances.
        int starts[] = {ramp_start[side], divider_start};
        int ends[] = {divider_start, divider_end};
        double x = 0;
        for (int edge=0; edge<2; edge++) {
            int i = starts[edge];
            while (i < ends[edge] && segs[i].y2 > center.y) i++;
            if (i == ends[edge]) return center;
            const Seg *g = &segs[i];
            x += g->x1+(g->x2-g->x1)*(center.y-g->y1)/(g->y2-g->y1);
        }
        center.x = x*.5;
    }
    return center;
}

#define TITLE_H (H*ART_W/W)       // visible art pixels on the title screen
static void sky(bool title) {
    static uint8_t backdrop[W * H];
    static int cached = -1;
    if (cached != (int)title) {
        memset(buf, 0, sizeof buf);
        if (title) title_space(); else table_space();
        for (int i = 0; title && i < 575; i++) {
            int x = noise(i+1)%ART_W, y = noise(i+500)%TITLE_H;
            pset(x,y,1);
            if (i%37 == 0) { line(x-3,y,x+3,y,1); line(x,y-5,x,y+5,1); }
        }
        if (title) planet(300,TITLE_PLANET_Y,TITLE_PLANET_R);
        else {
            // One continuous sky, with the same etched orbital motif at both ends.
            for (int j=0; j<970; j++) {
                int x=22+noise(500+j)%512, y=427+noise(1700+j)%1130;
                if (y<594 && hypot((x-300)/287.,(y-594)/174.) >= .96) continue;
                if (y>1430 && abs(x-279)>115) continue;
                disc(x,y,j%11==0 ? 1 : 0,1);
                if (j%79==0) {
                    line(x-3,y,x+3,y,1);
                    line(x,y-4,x,y+4,1);
                }
            }
            planet(205,496,40);
            planet(UNIT*CX,1358,47);
            for (int side=0; side<ROUTES; side++) {
                if (side == HAIRPIN) {
                    const Path *bridge = &routes[side];
                    for (int j=1; j<bridge->count; j++) {
                        Point a = bridge->p[j-1], b = bridge->p[j];
                        capsule(a.x*UNIT,a.y*UNIT,b.x*UNIT,b.y*UNIT,29,2);
                    }
                    int x0 = (int)lround(ax(BRIDGE_X)), x1 = (int)lround(ax(BRIDGE_X+BRIDGE_W));
                    int y0 = (int)lround(ay(BRIDGE_Y)), y1 = (int)lround(ay(BRIDGE_Y+BRIDGE_H));
                    for (int y=0; y<H; y++) for (int x=0; x<W; x++) {
                        uint8_t *p = &buf[y*W+x];
                        bridge_mask[y*W+x] = *p == 2 && x >= x0 && x < x1 && y >= y0 && y < y1;
                        if (*p == 2) *p = 0;
                    }
                    rail_art(side,7,0);
                }
                // Draw each deck and its edges before the next level.
                for (double d=0; d<pipe_length(side); d+=.2) {
                    Point a = ramp_edge(side,d,-1), b = ramp_edge(side,d,1);
                    double width = UNIT*hypot(b.x-a.x,b.y-a.y);
                    for (double k=2; k<width-2; k+=.5) {
                        Point p = lerp(a,b,k/width);
                        int x = (int)lround(ax(p.x*UNIT)), y = (int)lround(ay(p.y*UNIT));
                        bool edge = k<7 || k>width-7;
                        unsigned density = edge ? 85 : side == HAIRPIN ? 32 : 12;
                        if (side == HAIRPIN) {
                            double fade = clampd((pipe_length(side)-d)/26,0,1);
                            density *= fade*fade*(3-2*fade);
                        }
                        dot(x,y,(noise(x+y*W)&255)<density);
                    }
                }
                // Follow the bend with chevrons, leaving the mouths open.
                for (int j=0; j<(side == HAIRPIN ? 8 : 3); j++) {
                    double d = 9+(side == HAIRPIN ? 12 : side == LEFT_ORBIT ? 10 : 8)*j;
                    Point p = lane_center(side,d), q = lane_center(side,d+3);
                    double dx = (q.x-p.x)*UNIT, dy = (q.y-p.y)*UNIT;
                    ramp_arrow(p.x*UNIT,p.y*UNIT,dx,dy,1);
                }
                rail_art(side,2.5,1);
                if (side == HAIRPIN) {
                    for (int j=divider_start; j<divider_end; j++) {
                        Seg *g = &segs[j];
                        capsule(UNIT*g->x1,UNIT*g->y1,UNIT*g->x2,UNIT*g->y2,2.5,1);
                    }
                }
            }
        }
        panel_space();
        memcpy(backdrop, buf, sizeof buf);
        cached = title;
    } else memcpy(buf, backdrop, sizeof buf);
}

// The title is laid out 600 art pixels wide and enlarged to the panel width.
static void title_screen(void) {
    title_space();
    for (int i = 0; i < 84; i++) {
        int y = (int)fmod(noise(i)%TITLE_H + game.time*(12+i%21), TITLE_H);
        int x = noise(i+500)%ART_W;
        if (hypot(x-300,y-TITLE_PLANET_Y)>TITLE_PLANET_R+7) rect(x,y,1,3,1);
    }
    logo(150);
    text_c("DEEP SPACE PINBALL", 215, 5, 300);
    int y = 860 + 5*sin(game.time*2);
    for (int i = 0; i < 46; i++) {
        int w = i < 24 ? i/4 : 6 + (i-24)/2;
        rect(300-w,y+i,2*w+1,1,1);
    }
    disc(300,y+23,3,0);
    for (int i = 0; i < 90; i++)
        if (noise(i+(unsigned)(game.time*24))%90 > (unsigned)i) rect(300,y+49+i,1,1,1);
    if (game.state == OVER) {
        char score[24];
        snprintf(score,sizeof score,"FINAL %08d",game.score);
        text_c("GAME OVER", 1010, 7, 300);
        text_c(score, 1062, 6, 300);
    }
    if (fmod(game.time,1.6)<1.25) text_c("PRESS START",1130,8,300);
    char hi[24];
    snprintf(hi,sizeof hi,"HI %08d",game.hi);
    text_c(hi,1205,5,300);
    panel_space();
}

// One objective: a label and a row of pips, filled as it advances.
static void progress(int y, const char *name, int n, int goal) {
    text(name,528,y,3,1);
    int pitch = 84/goal;
    for (int i = 0; i < goal; i++) {
        int x = 617 + pitch*i;
        rect(x,y+2,pitch-3,11,1);
        if (i >= n) rect(x+2,y+4,pitch-7,7,0);
    }
}

// The 120 pixel scoreboard, in panel pixels. Top row: turn status and balls,
// score, objectives. Bottom row: multiplier, message, sector.
static void scoreboard(void) {
    char s[40];
    if (game.extra) strcpy(s,"EXTRA BALL");
    else if (live > 1) strcpy(s,"MULTIBALL");
    else if (game.locks) snprintf(s,sizeof s,"LOCK %d OF %d",game.locks,LOCK_GOAL);
    else strcpy(s,ranks[game.rank]);
    text(s,20,10,3,1);
    for (int i = 1; i <= 3; i++) {
        int x = 29 + (i-1)*26;
        if (i >= game.ball_no) disc(x,44,9,1);
        else ring(x,44,9,1);
    }
    snprintf(s,sizeof s,"%08d",game.score);
    text_c(s,8,10,W/2);
    if (game.armor) {
        text("RAIDER",528,10,4,1);
        for (int i = 0; i < game.armor; i++) rect(528+58*i,38,52,16,1);
    } else {
        progress(8,"BUMPERS",game.hits,PULSES);
        progress(26,"TARGETS",game.scans,SCANS);
        progress(44,"LANES",game.relays,RELAYS);
    }
    snprintf(s,sizeof s,"X%d",game.mult);
    text(s,20,73,7,1);
    // The gear of the settings menu takes the corner where there is a menu.
    int sector_x = has_menu ? 621 : 655, trim = has_menu ? 18 : 0;
    text_c("SECTOR",68,3,sector_x);
    snprintf(s,sizeof s,"%02d",game.sector);
    text_c(s,88,5,sector_x);
    if (game.tilt) strcpy(s,"TILT");
    else if (game.msg_t > 0) snprintf(s,sizeof s,"%s",game.msg);
    else if (game.armor) strcpy(s,"HIT THE RAIDER");
    else if (game.jackpot > 0) snprintf(s,sizeof s,"SHOOT CORE  %02d S",(int)ceil(game.jackpot));
    else if (in_lane()) strcpy(s,"HOLD LAUNCH");
    else if (game.remaining)
        // The running assignment and its countdown share the message line.
        snprintf(s,sizeof s,"%s  %d %s%s  %02d S",
                 game.assignment == PATROL ? "PATROL" : "INTERCEPT", game.remaining,
                 game.assignment == PATROL ? "BUMPER" : "TARGET", game.remaining == 1 ? "" : "S",
                 (int)ceil(game.deadline));
    else if (live > 1) snprintf(s,sizeof s,"SCOOP %dK  %d BALLS",25*SDL_min(game.jackpots+1,5),live);
    else if (game.frenzy > 0) snprintf(s,sizeof s,"FRENZY  %02d S",(int)ceil(game.frenzy));
    else if (game.save_time > 0) snprintf(s,sizeof s,"BALL SAVE  %d S",(int)ceil(game.save_time));
    else if (game.locks == LOCK_GOAL-1) strcpy(s,"SCOOP FOR MULTIBALL");
    else if ((int)(game.time/3)%3 == 0) strcpy(s,"SHOOT LEFT SCOOP");
    else strcpy(s,(int)(game.time/3)%3 == 1 ? "LEFT RAMP  PATROL" : "RIGHT RAMP  INTERCEPT");
    capsule(147+trim,90,573-trim,90,22,1);
    int scale = text_w(s,5)>430-2*trim ? 4 : 5;
    text(s,W/2-text_w(s,scale)/2,90-5*scale/2,scale,0);
    line(0,HEADER-1,W-1,HEADER-1,1);
}

// Solid inserts have a single cutout. Only the ball is a plain white disc.
static void chevron(int x, int y, int dir) {
    capsule(x-11,y+dir*9,x,y,3,1);
    capsule(x+11,y+dir*9,x,y,3,1);
}

static void recharge(int x, int y, double remaining, double duration) {
    rect(x-22,y,45,10,1);
    rect(x-20,y+2,41,6,0);
    rect(x-19,y+3,lround(39*(1-remaining/duration)),4,1);
}

// A fixed screen pattern reads as gray on the one-bit panel. Apply it
// before drawing balls and cooldown meters so both remain bright.
static void dim_insert(int x, int y, int rx, int ry) {
    int px = (int)lround(ax(x)), py = (int)lround(ay(y));
    rx = (int)lround(rx*art_s); ry = (int)lround(ry*art_s);
    for (int j=-ry; j<=ry; j++) for (int i=-rx; i<=rx; i++)
        if ((i+2*j)%3) dot(px+i,py+j,0);
}

static void raider(int x, int y) {
    // Curved glass canopy and a spun-metal rim with recessed running lights.
    disc(x,y-7,22,1);
    disc(x,y-7,18,0);
    capsule(x-12,y-14,x-7,y-19,2,1);
    int px = (int)lround(ax(x)), py = (int)lround(ay(y)), n = (int)ceil(45*art_s);
    for (int i=-n; i<=n; i++) {
        double u = i/art_s;
        if (fabs(u) > 45) continue;
        double arc = sqrt(1-u*u/2025.0), rim = 8*arc;
        for (int j=(int)floor(-13*arc*art_s); j<=(int)ceil(17*arc*art_s); j++) {
            double v = j/art_s;
            if (v < -13*arc-.5 || v > 17*arc+.5) continue;
            bool bright = v < -rim+3 || v >= rim-2;
            if (v > rim) bright = v >= 17*arc-2 ||
                (int)(noise((unsigned)((i+100)*37+j+100))&31) < 11-u/5;
            dot(px+i,py+j,bright);
        }
    }
    for (int i=-2; i<=2; i++)
        disc(x+16*i,y-1,abs(i)==2 ? 2 : 3,!game.boss_flash);
    if (game.boss_flash || game.tilt) dim_insert(x,y-6,45,24);
    if (game.boss_flash) recharge(x,y+24,game.boss_flash,RAIDER_COOLDOWN);
    else for (int i=0; i<game.armor; i++)
        rect(x-5+14*i-7*(game.armor-1),y+24,11,7,1);
}

static void core(void) {
    int x = CX*UNIT, y = CORE_Y*UNIT;
    if (game.armor) {
        raider(lround(boss_x()*UNIT),y);
        return;
    }
    bezel(x,y,36,9);
    int px = (int)lround(ax(x)), n = (int)ceil(78*art_s);
    for (int i = -n; i <= n; i++) {
        double u = i/art_s;
        if (fabs(u) > 78) continue;
        double h = 2+9*(1-fabs(u)/78.0);
        int py = (int)lround(ay(y-u/9));
        for (int j=(int)floor(-h*art_s); j<=(int)ceil(h*art_s); j++) {
            double v = fabs(j/art_s);
            if (v<2 || (v<=h && (int)(noise((unsigned)((i+200)*50+j+50))&15) < h-v))
                dot(px+i,py+j,1);
        }
    }
    if (game.jackpot > 0) {
        for (int side = -1; side <= 1; side+=2)
            capsule(x+side*69,y-22,x+side*69,y+22,5,1);
        chevron(x,y+47+(int)(game.time*5)%2*12,1);
    }
}

static void wormhole(int side) {
    Point center = lane_center(side,0);
    int x = lround(UNIT*center.x), y = UNIT*pipes[side][0].y;
    bool running = false, ready = false;
    for (int i=0; i<live; i++) {
        running |= balls[i].pipe == side+1;
        ready |= !balls[i].pipe_lock;
    }
    double phase = (side ? -1 : 1)*game.time*(running ? 9 : 1.6);
    disc(x,y,19,0);
    for (int arm=0; arm<3; arm++) {
        for (int j=0; j<50; j++) {
            double a=phase+2*PI*arm/3+j*.046;
            double r=3+j*.26;
            disc(x+cos(a)*r,y+sin(a)*r,ready || running ? 2 : 1,1);
        }
    }
    if ((!ready && !running) || game.tilt) dim_insert(x,y,19,19);
}

static void star_inserts(void) {
    for (int i=0; i<3; i++) {
        int x = stars[i].x*UNIT, y = stars[i].y*UNIT;
        bool lit = (game.collected & (1u<<i)) || (game.star_flash>0 && (int)(game.time*8)%2);
        int px = (int)lround(ax(x)), py = (int)lround(ay(y)), n = (int)floor(20*art_s);
        for (int j=-n; j<=n; j++) {
            int w = (int)lround((1+17*pow(1-abs(j)/(20*art_s),2.1))*art_s);
            fill(px-w,py+j,px+w+1,py+j+1,1);
        }
        if (!lit) disc(x,y,5,0);
        else {
            for (int dx=-1; dx<=1; dx+=2) for (int dy=-1; dy<=1; dy+=2)
                disc(x+dx*11,y+dy*11,2,1);
        }
    }
}

static void orbit_lane(int side) {
    int x = UNIT*pipes[side][4].x, y = UNIT*SPIN_Y;
    bool combo = game.combo > 0 && game.last_spin != side;
    if (combo) {
        rect(x-26,y-60,53,22,0);
        text_c("7500",y-57,3,x);
    }
    capsule(x-24,y,x+24,y,3,1);
    int h = lround(17*cos(29*game.spin[side]*game.spin[side]));
    rect(x-21,y-abs(h),43,2*abs(h)+1,1);
    if (abs(h)>6) {
        for (int j = -10; j <= 10; j+=10)
            capsule(x+j-3,y+h/2,x+j+3,y-h/2,2,0);
    }
    if (combo || game.spin[side]>0) chevron(x,y+39,1);
}

static void scoop(void) {
    int x = UNIT*SCOOP_X, y = UNIT*SCOOP_Y;
    int lit = game.scoop_flash>0 || (live>1 && (int)(game.time*4)%2);
    double pull = 0;
    for (int i = 0; i < live; i++) pull = fmax(pull,balls[i].pull_in);
    int radius = lround(UNIT*SCOOP_RADIUS);
    int meter_y = y+radius+4;
    disc(x,y,radius,lit && !pull);
    bezel(x,y,radius,9);
    if (pull > 0) {
        int inner = lround((radius-10)*pull/PULL_TIME);
        if (inner > 1) ring(x,y,inner,1);
    } else text(live>1 ? "JP" : "IN",x-14,y-10,4,!lit);
    if (game.scoop_flash || game.tilt) dim_insert(x,y,radius,radius);
    if (game.scoop_flash) {
        recharge(x,meter_y,game.scoop_flash,SCOOP_COOLDOWN);
        return;
    }
    for (int i = 0; i < LOCK_GOAL; i++) {
        int left = x-5+15*(i-LOCK_GOAL/2);
        rect(left,meter_y,10,10,1);
        if (live<=1 && i>=game.locks) rect(left+3,meter_y+3,4,4,0);
    }
}

static bool guide_lit(int kind) {
    return game.remaining && game.assignment == kind && !game.tilt &&
           !game.armor && !game.jackpot && (int)(game.time*3)%2;
}

static void lower_field(void) {
    for (int i = 0; i < 4; i++) {
        int x = UNIT*letters_x[i], y = UNIT*DROP_Y;
        char letter[2] = { "VOID"[i], 0 };
        bool down = game.down[i] && (!game.drops_flash || (int)(game.time*10)%2);
        if (!down || live > 1 || game.tilt) {
            bezel(x,y,26,7);
            text(letter,x-6,y-10,4,1);
            if (live > 1 || game.tilt) dim_insert(x,y,26,26);
        } else {
            rect(x-12,y-2,24,5,1);
        }
    }
    int hub = UNIT*27, lane = UNIT*448;
    disc(hub,lane,19,0);
    for (int blade=0; blade<4; blade++) {
        double angle = game.rotor_angle + blade*PI/2;
        capsule(hub,lane,hub+16*cos(angle),lane+16*sin(angle),3,1);
    }
    disc(hub,lane,6,1);
    disc(hub,lane,3,0);
    if (game.returns[0]) ring(hub,lane,20,1);
    chevron(UNIT*mir(27),lane,-1);
    if (game.returns[1]) chevron(UNIT*mir(27),lane+18,-1);
    int x = UNIT*CX, y = 1338;
    // The rank lights follow the lower planet clockwise from the top.
    for (int i=0; i<RANK_LIGHTS; i++) {
        double angle = 2*PI*i/RANK_LIGHTS-PI/2;
        int px = x+lround(95*cos(angle)), py = 1358+lround(77*sin(angle));
        disc(px,py,12,0);
        bezel(px,py,11,4);
        if (i < game.rank || (i == game.rank && guide_lit(game.assignment)))
            disc(px,py,6,1);
    }
    bool disabled = live > 1 || game.tilt;
    disc(x,1358,32,0);
    for (int i = 0; i < 40; i++) {
        int half = i < 19 ? 24 : (40-i)*24/21;
        rect(x-half,y+i,2*half,1,1);
        if ((disabled || !game.shield) && half>6 && i>5) rect(x-half+6,y+i,2*half-12,1,0);
    }
    if (disabled) {
        capsule(x-20,y+38,x+20,y+1,6,0);
        capsule(x-20,y+38,x+20,y+1,3,1);
        dim_insert(x,y+20,26,24);
        return;
    }
    if (game.shield)
        capsule(x-69,516*UNIT,x+69,516*UNIT,5,1);
    if (game.shield_flash > 0)
        capsule(x-60,516*UNIT-80*(.45-game.shield_flash),x+60,516*UNIT-80*(.45-game.shield_flash),3,1);
}

static void pop(const Bumper *b) {
    int x = b->x*UNIT, y = b->y*UNIT, r = b->r*UNIT;
    disc(x,y,r,b->flash>0);
    bezel(x,y,r,r < 25 ? 5 : 10);
    if (guide_lit(PATROL)) ring(x,y,r+5,1);
    if (b == &bumpers[3]) {
        disc(x,y,12,1); disc(x+5,y-3,10,b->flash>0);
        return;
    }
    if (r < 25) {
        disc(x,y,6,!b->flash);
        return;
    }
    if (game.frenzy > 0) {
        for (int j = 0; j < 6; j++) {
            double a = PI*j/3+game.time*3;
            disc(x+42*cos(a),y+42*sin(a),4,1);
        }
    }
    capsule(x+6,y-15,x-6,y,3,!b->flash);
    capsule(x-6,y,x+6,y,3,!b->flash);
    capsule(x+6,y,x-6,y+15,3,!b->flash);
}

// Clip the draining ball against the same curved return rail it passes under.
static void chute_ball(double x, double y, double r) {
    int px = (int)lround(ax(x)), py = (int)lround(ay(y));
    double R = r*art_s;
    int n = (int)ceil(R);
    for (int j=-n; j<=n; j++) {
        double row = (py+j-art_y)/art_s/UNIT;
        double left = row < 395 ? 4 : 19;
        for (int i=deck_left; i<deck_right; i++) {
            const Seg *g = &segs[i];
            if (row < g->y1 || row > g->y2) continue;
            left = g->x1+(row-g->y1)*(g->x2-g->x1)/(g->y2-g->y1);
            break;
        }
        for (int i=-n; i<=n; i++) {
            double column = (px+i-art_x)/art_s/UNIT;
            if (column >= left && column <= 34) continue;
            if (i*i+j*j <= R*R+R*.8) dot(px+i,py+j,1);
        }
    }
}

static void ball_disc(double x, double y, double r, bool below) {
    if (!below) { disc(x,y,r,1); return; }
    int px = (int)lround(ax(x)), py = (int)lround(ay(y));
    double R = r*art_s;
    int n = (int)ceil(R);
    for (int dy=-n; dy<=n; dy++) for (int dx=-n; dx<=n; dx++) {
        if (dx*dx+dy*dy > R*R+R*.8) continue;
        int u = px+dx, v = py+dy;
        if (u>=0 && u<W && v>=0 && v<H && bridge_mask[v*W+u]) continue;
        dot(u,v,1);
    }
}

static void render(double pull) {
    sky(game.state != PLAYING);
    if (game.state != PLAYING) { title_screen(); return; }
    scoreboard();
    table_space();
    shake_x = game.shake > 0 ? (((int)(game.time*40))%2 ? 3 : -3) : 0;
    star_inserts();
    core();
    lower_field();
    scoop();
    for (int side = 0; side < 2; side++) orbit_lane(side);
    for (int side = 0; side < ROUTES; side++) wormhole(side);
    for (int i = ramp_end[HAIRPIN]; i < nsegs; i++) {
        Seg *g = &segs[i];
        if (!g->on || g->target >= 0 || i == deck_right) continue;
        // The pocket's one-way gate lights up only where a ball bounces off it.
        double opacity = i == pocket_gate ? g->flash/.3 : i >= gate && i < gate_end ? gate_fade : 1;
        if (opacity <= 0) continue;
        stroke(UNIT*g->x1,UNIT*g->y1,UNIT*g->x2,UNIT*g->y2,g->flash>0 && i != pocket_gate ? 6 : 2.5,1,opacity);
    }
    // A dotted threshold and a hollow arrow mark the tunnel below the return.
    for (int y=404; y<=416; y+=3) disc(34*UNIT,y*UNIT,2,1);
    int tip = 39*UNIT, mid = 409*UNIT;
    for (int dir=-1; dir<=1; dir+=2)
        capsule(tip,mid,tip+15,mid+dir*9,2,1);
    capsule(tip+15,mid-9,tip+15,mid+9,2,1);
    for (int side=0; side<2; side++) {
        int drain = lround(UNIT*(side ? mir(11.5) : 11.5));
        for (int j=0; j<18; j++) {
            int w = 10-j/2;
            rect(drain-w,UNIT*448+j,2*w+1,1,1);
            if (j>=3 && w>4) rect(drain-w+4,UNIT*448+j,2*w-7,1,0);
        }
    }
    for (int side = 0; side < 2; side++) {
        // Slingshots have a rubber striking edge and a recessed lightning insert.
        int x = UNIT*(side ? mir(42) : 42), dir = side ? -1 : 1;
        bool flash = segs[sling[side]].flash > 0;
        capsule(x,1272,x+42*dir,1383,flash ? 8 : 4,1);
        capsule(x+4*dir,1324,x-7*dir,1347,3,1);
        capsule(x-7*dir,1347,x+12*dir,1343,3,1);
        capsule(x+12*dir,1343,x+2*dir,1367,3,1);
        disc(x-9*dir,1289,3,1);
        disc(x+27*dir,1385,3,1);
    }
    for (int i = 0; i < 3; i++) {
        int x = UNIT*(lane_guide[i]+lane_guide[i+1])/2, y = UNIT*LANE_Y;
        capsule(x-9,y,x+9,y,10,1);
        if (!lanes[i] && !(lanes_flash>0 && (int)(lanes_flash*12)%2))
            capsule(x-9,y,x+9,y,5,0);
        if (game.skill && i == 1) {
            chevron(x,y-24,-1);
        }
    }
    for (int t = 0; t < 6; t++) {
        Target *target = &targets[t];
        Seg *g = &segs[target->seg];
        int x = UNIT*g->x1, y = UNIT*g->y1, dir = g->x1<CX ? 1 : -1;
        double flash = banks[target->bank].flash;
        int left = dir>0 ? x-14 : x;
        int h = lround(UNIT*(g->y2-g->y1));
        rect(left,y,15,h,1);
        if (target->lit || (flash>0 && (int)(flash*12)%2)) rect(left+3,y+4,9,h-8,0);
        int lamp_y = y + h/2;
        if (guide_lit(INTERCEPT)) disc(x+dir*10,lamp_y,5,1);
        else if (!game.armor && !game.scanned[t] && game.scans<SCANS)
            capsule(x+dir*10,lamp_y-4,x+dir*10,lamp_y+4,3,1);
    }
    for (size_t i = 0; i < SDL_arraysize(bumpers); i++) pop(&bumpers[i]);
    for (size_t i = 0; i < SDL_arraysize(flippers); i++) {
        Flipper *f = &flippers[i];
        double x = UNIT*f->px, y = UNIT*f->py;
        capsule(x,y,x+UNIT*cos(f->angle)*f->len,y+UNIT*sin(f->angle)*f->len,UNIT*FLIP_R,1);
        disc(x,y,5,0);
    }
    int py = 518*UNIT + (int)lround(pull*36);
    rect(185*UNIT,py,27,6,1); rect(188*UNIT,py+6,9,ART_H-py-6,1);
    if ((in_lane() && pull > 0) || game.launch_fade > 0) {
        double power = game.launch_fade > 0 ? game.launch_power : pull;
        double opacity = game.launch_fade > 0 ? game.launch_fade : 1;
        // Overlap four arrow fades and let the whole trail dissolve on release.
        for (int i=0; i<24; i++) {
            double t = clampd((27*power-i)/4,0,1);
            if (!t) break;
            ramp_arrow(189*UNIT,1506-36*i,0,-9,opacity*t*t*(3-2*t));
        }
    }
    for (int i = 0; i < live; i++) {
        const Ball *ball = &balls[i];
        if (ball->tunnel && !ball->pull_in) continue;
        double x = ball->x, y = ball->y;
        double r = UNIT*BALL_R;
        if (ball->pull_in) {
            double t = 1-ball->pull_in/PULL_TIME;
            double remaining = (1-t)*(1-t)*(1+2*t);
            double angle = t*PI;
            double dx = x-SCOOP_X, dy = y-SCOOP_Y;
            x = SCOOP_X + remaining*(dx*cos(angle)-dy*sin(angle));
            y = SCOOP_Y + remaining*(dx*sin(angle)+dy*cos(angle));
            r *= 1-t*t;
        }
        if (ball->underpass) chute_ball(x*UNIT,y*UNIT,r);
        else if (r >= .5) ball_disc(x*UNIT,y*UNIT,r,
                         ball->pipe != HAIRPIN+1 && under_bridge(ball));
    }
    shake_x = 0;
    panel_space();
}
