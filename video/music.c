// Soundtrack for the video: synth parts made here, clicks taken from the clips.
// Usage: music <folder with IMG_*.wav, 48 kHz mono 16 bit> <out.wav>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { R = 48000, LEN = 28 * R };
static double L[LEN], Rt[LEN], sendL[LEN], duck[LEN];
static const char *dir;
static int shift;   // samples added to every time below
static double noise(void) { return rand() / (RAND_MAX / 2.) - 1; }
static double saw(double p) { p -= floor(p); return 2 * p - 1; }
static double sq(double p, double w) { p -= floor(p); return p < w ? 1 : -1; }
static double hz(double midi) { return 440 * pow(2, (midi - 69) / 12); }
static void put(int i, double s, double pan, double wet) {
    i += shift;
    if (i < 0 || i >= LEN) return;
    L[i] += s * (1 - pan) ; Rt[i] += s * (1 + pan); sendL[i] += s * wet;
}
static void click(const char *clip, double at, double t, double gain, double pan) {
    char path[512]; snprintf(path, sizeof path, "%s/IMG_%s.wav", dir, clip);
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); exit(1); }
    char id[4]; uint32_t n; fseek(f, 12, SEEK_SET);
    while (fread(id, 1, 4, f) == 4 && fread(&n, 4, 1, f) == 1 && memcmp(id, "data", 4)) fseek(f, n, SEEK_CUR);
    long data = ftell(f); int N = R * .13; int16_t *a = calloc(N, 2);
    fseek(f, data + 2 * (long)((at - .012) * R), SEEK_SET); fread(a, 2, N, f); fclose(f);
    double peak = 1, hp = 0, last = 0;
    for (int i = 0; i < N; i++) if (abs(a[i]) > peak) peak = abs(a[i]);
    for (int i = 0; i < N; i++) {
        double x = a[i] / peak; hp = .985 * (hp + x - last); last = x;
        double env = fmin(1, i / 200.) * fmin(1, (N - i) / 2500.);
        put((int)((t - .012) * R) + i, hp * env * gain, pan, .25);
    }
    free(a);
}
static void kick(double t, double g) {
    double p = 0; int s = t * R;
    for (int i = 0; i < R * .32; i++) { double x = (double)i / R; p += (46 + 130 * exp(-x * 38)) / R;
        put(s + i, sin(2 * M_PI * p) * exp(-x * 9) * g + (i < 200 ? noise() * .12 * g : 0), 0, 0); }
    for (int i = 0; i < R * .22; i++) { int k = s + i + shift; if (k < LEN) duck[k] = fmax(duck[k], 1 - i / (R * .22)); }
}
static void boom(double t, double g) {
    double p = 0, lp = 0;
    for (int i = 0; i < R * 2.6; i++) { double x = (double)i / R; p += (34 + 60 * exp(-x * 7)) / R;
        lp += (noise() - lp) * .06 * exp(-x * 2);
        put(t * R + i, (sin(2 * M_PI * p) * .8 * exp(-x * 1.7) + lp * 1.1 * exp(-x * 3)) * g, 0, .35); }
}
static void hat(double t, double g, double len) {
    double last = 0;
    for (int i = 0; i < R * len; i++) { double n = noise(), h = n - last; last = n;
        put(t * R + i, h * g * exp(-i / (R * len) * 5), .25, .05); }
}
static void clap(double t, double g) {
    double bp = 0, lp = 0;
    for (int i = 0; i < R * .2; i++) { double x = (double)i / R, n = noise(); lp += (n - lp) * .35; bp += (lp - bp) * .06;
        double e = x < .024 ? exp(-fmod(x, .008) * 300) : exp(-(x - .024) * 24);
        put(t * R + i, (lp - bp) * e * g, -.1, .3); }
}
static void bass(double t, double d, double m, double g, double open) {
    double a = 0, b = 0, f = hz(m), ph = 0;
    for (int i = 0; i < R * d; i++) { double x = (double)i / R; ph += f / R;
        double in = saw(ph) * .6 + saw(ph * 1.006) * .4 + sin(2 * M_PI * ph) * .7;
        double c = .015 + open * exp(-x * 14); a += (in - a) * c; b += (a - b) * c;
        double e = fmin(1, i / 150.) * fmin(1, (d - x) * 120);
        int k = t * R + i; put(k, b * e * g * (1 - .75 * (k + shift < LEN ? duck[k + shift] : 0)), 0, 0); }
}
static void blip(double t, double d, double m, double g, double pan) {
    double lp = 0, ph = 0;
    for (int i = 0; i < R * d; i++) { ph += hz(m) / R; lp += (sq(ph, .25) - lp) * .4;
        put(t * R + i, lp * g * fmin(1, i / 60.) * exp(-i / (R * d) * 4), pan, .45); }
}
static void pad(double t, double d, const double *n, int c, double g, double bright) {
    for (int v = 0; v < c * 3; v++) { double f = hz(n[v / 3]) * (1 + (v % 3 - 1) * .004), ph = v * .37, lp = 0, l2 = 0;
        for (int i = 0; i < R * d; i++) { double x = (double)i / R; ph += f / R;
            lp += (saw(ph) - lp) * bright; l2 += (lp - l2) * bright;
            double e = fmin(1, x / .25) * fmin(1, (d - x) / .7); int k = t * R + i;
            put(k, l2 * e * g * (1 - .5 * (k + shift < LEN ? duck[k + shift] : 0)), (v % 3 - 1) * .7, .4); } }
}

int main(int c, char **v) {
    dir = v[1]; srand(3);
    // Space: hum, the wordmark, then a heartbeat once the cabinet appears.
    double ph = 0, lp = 0;
    for (int i = 0; i < R * 5.5; i++) { double x = (double)i / R; ph += 55. / R; lp += ((saw(ph) + saw(ph * 1.5)*.5) - lp) * (.004 + .002 * x);
        put(i, lp * .55 * fmin(1, x / 1.5) * fmin(1, (5.5 - x) * 40), 0, .3); }
    const double lo[] = { 57, 64, 69 }; boom(1.0, .6); pad(1.0, 4.4, lo, 3, .05, .06);
    blip(1.0, .5, 81, .10, -.3); blip(1.25, .5, 88, .08, .3); blip(1.5, .5, 83, .09, -.3); blip(1.75, .6, 90, .07, .3);
    boom(2.5, .35);
    for (double t = 2.5; t < 5.2; t += .5) kick(t, .42);
    for (double t = 2.75; t < 5.2; t += .5) hat(t, .05, .05);
    click("7589", 2.27, 5.0, .95, -.3); click("7589", 2.42, 5.15, .6, -.3);
    blip(5.0, .16, 67, .13, 0); blip(5.1, .16, 72, .13, 0); blip(5.2, .4, 79, .13, 0);   // the game's start jingle
    shift = -R / 2;   // from here on, times are half a second later than in the video
    // Hold LAUNCH: everything stops, only the charge rises.
    click("7597", 1.10, 6.49, 1, .3);
    ph = 0; double nlp = 0;
    for (int i = 0; i < R * 1.44; i++) { double x = (double)i / R / 1.44; ph += hz(45 + 24 * x * x) / R; nlp += (noise() - nlp) * (.02 + .5 * x * x);
        double trem = .6 + .4 * sq(x * x * 16 + x * 6, .5);
        put(6.52 * R + i, (sq(ph, .5) * .10 * trem + nlp * .22 * x) * (.25 + .75 * x), 0, .3); }
    click("7597", 2.63, 7.99, 1, .3);
    boom(8.0, .95);
    // The beat runs from the release to the drain.
    static const double root[] = { 33, 33, 29, 31 };
    static const int tri[4][3] = { { 0, 3, 7 }, { 0, 3, 7 }, { 0, 4, 7 }, { 0, 4, 7 } };
    for (int b = 0; b < 26; b++) {
        double t = 8 + b * .5; int bar = ((int)((t - 8) / 2)) % 4;
        kick(t, .8);
        if (b % 2) clap(t, .42);
        for (int s = 0; s < 4; s++) if (s) bass(t + s * .125, .115, root[bar] + (s == 3 && b % 2 ? 12 : 0), .62, .12 + .012 * b);
        hat(t + .25, .13, .09);
        if (b >= 8) for (int s = 0; s < 4; s++) hat(t + s * .125, .045, .03);
        if (b >= 4) for (int s = 0; s < 4; s++) { int k = (b * 4 + s) % 8; static const int o[] = { 0, 1, 2, 3, 2, 1, 4, 2 };
            double n = root[bar] + 36 + tri[bar][o[k] % 3] + 12 * (o[k] / 3) + (b >= 16 ? 12 : 0);
            blip(t + s * .125, .13, n, b >= 16 ? .085 : .07, (k % 2) ? .5 : -.5); }
    }
    for (int bar = 0; bar < 7; bar++) { double n[3]; for (int k = 0; k < 3; k++) n[k] = root[bar % 4] + 24 + tri[bar % 4][k]; pad(8 + bar * 2, bar == 6 ? 1 : 2.1, n, 3, .05, .10); }
    // Clicks, in time with the picture.
    for (int i = 0; i < 4; i++) { static const double a[] = { 1.22, 1.50, 1.73, 1.98 }; click("7591", a[i], 11 + a[i] - 1.22, .62, -.5); }
    click("7592", 5.28, 12, .62, .5); click("7592", 5.62, 12.34, .62, .5); click("7592", 6.07, 12.79, .62, .5);
    click("7588", 1.99, 15, 1, .2); boom(15, .4);
    click("7591", 3.77, 16.5, .6, -.5); click("7591", 4.04, 16.77, .6, -.5);
    click("7592", 7.21, 18, .6, .5);
    click("7591", 4.32, 19.5, .6, -.5); click("7591", 4.60, 19.78, .6, -.5);
    ph = 0;
    for (int i = 0; i < R * .9; i++) { double x = (double)i / R; ph += 700 * pow(.09, x / .9) / R; put(20.08 * R + i, sq(ph, .5) * .12 * (1 - x), 0, .4); }
    // Half a second of nothing, then the calm ending.
    for (int i = 21 * R + shift; i < LEN; i++) { double e = exp(-(i - shift - 21. * R) / (R * .006)); L[i] *= e; Rt[i] *= e; sendL[i] *= e; }
    memset(duck + 21 * R + shift, 0, sizeof(double) * (LEN - 21 * R - shift));
    boom(21.5, .75);
    const double e1[] = { 45, 57, 64, 71 }, e2[] = { 41, 57, 65, 72 }, e3[] = { 45, 57, 64, 69, 76 };
    pad(21.5, 1.9, e1, 4, .07, .08); pad(23, 2.4, e2, 4, .07, .08);
    static const int arp[] = { 69, 76, 81, 83, 81, 76 };
    for (int i = 0; i < 14; i++) blip(21.5 + i * .25, .3, arp[i % 6], .055, i % 2 ? .5 : -.5);
    for (double t = 23; t < 25; t += .5) kick(t, .4);
    pad(25, 3.5, e3, 5, .07, .10); boom(25, .6);
    blip(25.25, .6, 81, .09, -.2); blip(25.5, .6, 88, .08, .2); blip(25.75, .9, 93, .08, 0);
    // Room: four damped delays, then soft limiting.
    static const int dl[] = { 1687, 2131, 2909, 3533 };
    static double wl[LEN], wr[LEN], line[4][4096], damp[4];
    for (int i = 0; i < LEN; i++) for (int k = 0; k < 4; k++) { double *q = &line[k][i % dl[k]], y = *q;
        damp[k] += (y - damp[k]) * .35; *q = sendL[i] * .5 + damp[k] * .80; (k & 1 ? wr : wl)[i] += y * .32; }
    int n = LEN; uint32_t db = n * 4, riff = 36 + db, u; uint16_t h;
    FILE *f = fopen(v[2], "wb"); fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    u = 16; fwrite(&u, 4, 1, f); h = 1; fwrite(&h, 2, 1, f); h = 2; fwrite(&h, 2, 1, f); u = R; fwrite(&u, 4, 1, f); u = R * 4; fwrite(&u, 4, 1, f);
    h = 4; fwrite(&h, 2, 1, f); h = 16; fwrite(&h, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&db, 4, 1, f);
    double peak = 0;
    for (int i = 0; i < n; i++) { double fade = fmin(1, (n - i) / (R * .8));
        double a = tanh((L[i] + wl[i]) * .95) * .9 * fade, b = tanh((Rt[i] + wr[i]) * .95) * .9 * fade;
        peak = fmax(peak, fmax(fabs(a), fabs(b)));
        int16_t s[2] = { a * 32767, b * 32767 }; fwrite(s, 2, 2, f); }
    fclose(f); printf("peak %.2f\n", peak);
    for (int s = 0; s < 28; s++) { double e = 0; for (int i = s * R; i < (s + 1) * R; i++) { double a = tanh((L[i] + wl[i]) * .95) * .9; e += a * a; } printf("%d:%.0fdB ", s, 10 * log10(e / R + 1e-9)); } puts("");
}
