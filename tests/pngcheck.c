/* pngcheck.c: the indexed-PNG keep's proof (tests/run_all.py --pngcheck): a game's own PNG reader decodes a kept
   picture. Built against that game's png.c / base.c (its API: arena_init, png_read, Image); e.g. with clang:
     clang -O1 -w -I GAME\src -o pngcheck.exe tests\pngcheck.c GAME\src\png.c GAME\src\base.c
   Prints "W H" and writes the RGBA pixels to OUT.raw; exit 1 when the reader refuses the file. */
#include "base.h"
#include <stdio.h>
int main(int argc, char **argv) {
    Image img; FILE *f;
    if (argc < 3) { fprintf(stderr, "pngcheck IN.png OUT.raw\n"); return 2; }
    arena_init((size_t)64 << 20);     /* png_read works in the game's arena, as in the game */
    if (!png_read(argv[1], &img)) { printf("REFUSED %s\n", argv[1]); return 1; }
    printf("%d %d\n", img.w, img.h);
    if (!(f = fopen(argv[2], "wb"))) return 3;
    fwrite(img.rgba, 4, (size_t)img.w * img.h, f); fclose(f);
    return 0;
}
