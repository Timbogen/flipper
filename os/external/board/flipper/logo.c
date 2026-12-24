// Draws the start screen logo exactly where the title screen shows it, turned
// like the panel. Run again after changing the logo (see external.mk):
//   cc $(sdl2-config --cflags) logo.c -o /tmp/logo $(sdl2-config --libs) -lm && /tmp/logo logo.bmp
#define main flipper_main
#include "../../../../game/flipper.c"
#undef main
enum { X0 = 120, X1 = 570, Y0 = 132, Y1 = 222 };    // the logo on the 720x1540 picture

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    title_space(); logo(150);
    int w = Y1-Y0, h = X1-X0, pitch = (w+3)&~3;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        if (buf[y*W+x] && (x < X0 || x >= X1 || y < Y0 || y >= Y1)) { fprintf(stderr, "logo cut off at %d,%d\n", x, y); return 1; }
    uint32_t head[] = { 54+1024+pitch*h, 0, 54+1024, 40, w, h, 1 | 8<<16, 0, pitch*h, 2835, 2835, 256, 0 };
    FILE *f = fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    fwrite("BM", 1, 2, f); fwrite(head, 4, SDL_arraysize(head), f);
    for (int i = 0; i < 256; i++) fwrite((uint8_t[]){ i, i, i, 0 }, 1, 4, f);
    for (int y = h-1; y >= 0; y--) for (int x = 0; x < pitch; x++)     // bottom row first
        fputc(x < w && buf[(Y1-1-x)*W + X0+y] ? 255 : 0, f);
    return fclose(f) != 0;
}
