/* pick/shrinkcli.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- 32 x 32 from a drawing: the standard shrink, kept
   as the reference shrink.c is checked against (--shrinkcheck). Its resampling follows Pillow's (THIRD_PARTY.md), so it
   gives the same pixels as Pillow's LANCZOS on premultiplied "F" pictures. */
static double sincf(double x) { if (x == 0.0) return 1.0; x *= 3.14159265358979323846; return sin(x) / x; }
static double lanczos(double x) { if (-3.0 <= x && x < 3.0) return sincf(x) * sincf(x / 3); return 0.0; }
/* Pillow's precompute_coeffs (Resample.c), the Lanczos filter, a whole-picture box */
static int coeffs(int insz, int outsz, int **bounds, double **kk) {
    double scale = (double)insz / outsz, fs = scale < 1.0 ? 1.0 : scale, support = 3.0 * fs, ss = 1.0 / fs;
    int ks = (int)ceil(support) * 2 + 1, xx, x;
    *kk = xmalloc(sizeof(double) * (size_t)outsz * (size_t)ks); *bounds = xmalloc(sizeof(int) * 2 * (size_t)outsz);
    for (xx = 0; xx < outsz; xx++) {
        double center = (xx + 0.5) * scale, ww = 0.0, *k = *kk + (size_t)xx * ks;
        int xmin = (int)(center - support + 0.5), xmax;
        if (xmin < 0) xmin = 0;
        xmax = (int)(center + support + 0.5);
        if (xmax > insz) xmax = insz;
        xmax -= xmin;
        for (x = 0; x < xmax; x++) { double w = lanczos((x + xmin - center + 0.5) * ss); k[x] = w; ww += w; }
        for (x = 0; x < xmax; x++) if (ww != 0.0) k[x] /= ww;
        for (; x < ks; x++) k[x] = 0;
        (*bounds)[xx * 2] = xmin; (*bounds)[xx * 2 + 1] = xmax;
    }
    return ks;
}
/* Pillow's resize(LANCZOS) of a mode "F" picture: horizontal pass, then vertical, sums in double, stored as float */
static float *resize_f(const float *in, int iw, int ih, int ow, int oh) {
    float *t = NULL, *o; const float *src = in; int *b, ks, x, y, i; double *kk;
    if (ow != iw) {
        ks = coeffs(iw, ow, &b, &kk); t = xmalloc(sizeof(float) * (size_t)ow * ih);
        for (y = 0; y < ih; y++) for (x = 0; x < ow; x++) {
            double ss = 0.0; const double *k = kk + (size_t)x * ks;
            for (i = 0; i < b[x * 2 + 1]; i++) ss += in[(size_t)y * iw + b[x * 2] + i] * k[i];
            t[(size_t)y * ow + x] = (float)ss;
        }
        free(b); free(kk); src = t;
    }
    o = xmalloc(sizeof(float) * (size_t)ow * oh);
    if (oh != ih) {
        ks = coeffs(ih, oh, &b, &kk);
        for (y = 0; y < oh; y++) for (x = 0; x < ow; x++) {
            double ss = 0.0; const double *k = kk + (size_t)y * ks;
            for (i = 0; i < b[y * 2 + 1]; i++) ss += src[(size_t)(b[y * 2] + i) * ow + x] * k[i];
            o[(size_t)y * ow + x] = (float)ss;
        }
        free(b); free(kk);
    } else memcpy(o, src, sizeof(float) * (size_t)ow * oh);
    free(t);
    return o;
}
static int bbox_a(const unsigned char *p, int w, int h, int thr, int *x0, int *y0, int *x1, int *y1) {
    int x, y; *x0 = w; *y0 = h; *x1 = -1; *y1 = -1;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (p[((size_t)y * w + x) * 4 + 3] > thr) {
        if (x < *x0) *x0 = x; if (y < *y0) *y0 = y; if (x > *x1) *x1 = x; if (y > *y1) *y1 = y;
    }
    if (*x1 < 0) return 0;
    (*x1)++; (*y1)++; return 1;      /* end exclusive, as Pillow's getbbox */
}
static int cmp_u8(const void *a, const void *b) { return *(const unsigned char *)a - *(const unsigned char *)b; }
static int cmp_rgb(const void *a, const void *b) { const int *p = a, *q = b; return p[0] != q[0] ? p[0] - q[0] : p[1] != q[1] ? p[1] - q[1] : p[2] - q[2]; }
/* 4-neighbour count of set cells, nothing outside the picture */
static int nb4(const unsigned char *m, int w, int h, int x, int y) {
    return (y > 0 && m[(y - 1) * w + x]) + (y < h - 1 && m[(y + 1) * w + x]) + (x > 0 && m[y * w + x - 1]) + (x < w - 1 && m[y * w + x + 1]);
}

/* drawing: RGB dw x dh; orig: the sprite RGBA ow x oh. out: RGBA (2 ow) x (2 oh). 0 when there is nothing to cut out */
/* clamp 1: the original's own colours only; 0: the model's own
   colours kept, only near-black made pure black (lines, and the rim peel below); every other step the same */
static int to32(const unsigned char *drw, int dw, int dh, const unsigned char *orig, int ow, int oh, unsigned char *out, int clamp) {
    const int W = ow * 2, H = oh * 2;
    unsigned char ch[3][256], *cut; double med[3];
    int i, x, y, c, cx0, cy0, cx1, cy1, cw, chh, bx0, by0, bx1, by1, x0, y0, x1, y1, bw, bh, w, h, ox, oy, it;
    size_t n = (size_t)dw * dh;
    /* 1. cut-out: near the corners' colour, or plainly magenta */
    for (c = 0; c < 3; c++) {
        int k = 0;
        for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) {
            ch[c][k++] = drw[((size_t)y * dw + x) * 3 + c]; ch[c][k++] = drw[((size_t)y * dw + dw - 8 + x) * 3 + c];
            ch[c][k++] = drw[((size_t)(dh - 8 + y) * dw + x) * 3 + c]; ch[c][k++] = drw[((size_t)(dh - 8 + y) * dw + dw - 8 + x) * 3 + c];
        }
        qsort(ch[c], 256, 1, cmp_u8); med[c] = (ch[c][127] + ch[c][128]) / 2.0;
    }
    cut = xmalloc(n * 4);
    for (i = 0; i < (int)n; i++) {
        int r = drw[i * 3], g = drw[i * 3 + 1], b = drw[i * 3 + 2];
        double d = sqrt((r - med[0]) * (r - med[0]) + (g - med[1]) * (g - med[1]) + (b - med[2]) * (b - med[2]));
        int bg = d < 90 || (r - g > 90 && b - g > 90);
        cut[i * 4] = (unsigned char)r; cut[i * 4 + 1] = (unsigned char)g; cut[i * 4 + 2] = (unsigned char)b; cut[i * 4 + 3] = bg ? 0 : 255;
    }
    if (!bbox_a(cut, dw, dh, 0, &cx0, &cy0, &cx1, &cy1) || !bbox_a(orig, ow, oh, 0, &bx0, &by0, &bx1, &by1)) { free(cut); return 0; }
    cw = cx1 - cx0; chh = cy1 - cy0;
    /* 2. fit to the original's box x 2, one pixel in; premultiplied Lanczos; kept where a quarter is covered */
    x0 = bx0 * 2 > 1 ? bx0 * 2 : 1; y0 = by0 * 2 > 1 ? by0 * 2 : 1;
    x1 = bx1 * 2 < W - 1 ? bx1 * 2 : W - 1; y1 = by1 * 2 < H - 1 ? by1 * 2 : H - 1;
    bw = x1 - x0; bh = y1 - y0;
    {
        double s = (double)bw / cw < (double)bh / chh ? (double)bw / cw : (double)bh / chh;
        float *pl[4], *rs[4];
        w = (int)nearbyint(cw * s); if (w < 1) w = 1;
        h = (int)nearbyint(chh * s); if (h < 1) h = 1;
        for (c = 0; c < 4; c++) pl[c] = xmalloc(sizeof(float) * (size_t)cw * chh);
        for (y = 0; y < chh; y++) for (x = 0; x < cw; x++) {
            const unsigned char *q = cut + ((size_t)(cy0 + y) * dw + cx0 + x) * 4; double a = q[3];
            for (c = 0; c < 3; c++) pl[c][(size_t)y * cw + x] = (float)(q[c] * (a / 255));
            pl[3][(size_t)y * cw + x] = (float)a;
        }
        for (c = 0; c < 4; c++) { rs[c] = resize_f(pl[c], cw, chh, w, h); free(pl[c]); }
        memset(out, 0, (size_t)W * H * 4);
        ox = x0 + (int)floor((bw - w) / 2.0); oy = y0 + (int)floor((bh - h) / 2.0);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            size_t k = (size_t)y * w + x; float al = rs[3][k], m = al > 1.0f ? al : 1.0f;
            unsigned char px[4];
            for (c = 0; c < 3; c++) { float v = rs[c][k] * 255 / m; v = v < 0 ? 0 : v > 255 ? 255 : v; px[c] = (unsigned char)(int)(double)v; }
            px[3] = al >= 64 ? 255 : 0;
            if (!px[3]) px[0] = px[1] = px[2] = 0;
            if (oy + y >= 0 && oy + y < H && ox + x >= 0 && ox + x < W) memcpy(out + ((size_t)(oy + y) * W + ox + x) * 4, px, 4);
        }
        for (c = 0; c < 4; c++) free(rs[c]);
    }
    free(cut);
    {
        unsigned char *on = xmalloc((size_t)W * H), *m2 = xmalloc((size_t)W * H);
        int (*cols)[3] = xmalloc(sizeof(int[3]) * (size_t)ow * oh), nc = 0, ninner = 0;
        /* 3. pinholes: an empty pixel with three or four filled neighbours takes their mean (twice) */
        for (it = 0; it < 2; it++) {
            for (i = 0; i < W * H; i++) on[i] = out[i * 4 + 3] > 127;
            for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
                int s[3] = { 0, 0, 0 }, k = 0, v, u, d;
                static const int D[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
                if (on[y * W + x] || nb4(on, W, H, x, y) < 3) continue;
                for (d = 0; d < 4; d++) {
                    v = y + D[d][0]; u = x + D[d][1];
                    if (v < 0 || v >= H || u < 0 || u >= W || !on[v * W + u]) continue;
                    for (c = 0; c < 3; c++) s[c] += out[((size_t)v * W + u) * 4 + c];
                    k++;
                }
                for (c = 0; c < 3; c++) out[((size_t)y * W + x) * 4 + c] = (unsigned char)(int)((double)s[c] / k);
                out[((size_t)y * W + x) * 4 + 3] = 255;
            }
        }
        /* 4. the original's own colours only (sorted as numpy's unique); pure black kept for drawn lines */
        for (i = 0; i < ow * oh; i++) if (orig[i * 4 + 3] >= 128) {
            int r = orig[i * 4], g = orig[i * 4 + 1], b = orig[i * 4 + 2], j;
            for (j = 0; j < nc; j++) if (cols[j][0] == r && cols[j][1] == g && cols[j][2] == b) break;
            if (j == nc) { cols[nc][0] = r; cols[nc][1] = g; cols[nc][2] = b; nc++; }
        }
        qsort(cols, (size_t)nc, sizeof cols[0], cmp_rgb);
        for (i = 0; i < nc; i++) ninner += cols[i][0] + cols[i][1] + cols[i][2] > 0;
        if (ninner >= 2) { int j = 0; for (i = 0; i < nc; i++) if (cols[i][0] + cols[i][1] + cols[i][2] > 0) { cols[j][0] = cols[i][0]; cols[j][1] = cols[i][1]; cols[j][2] = cols[i][2]; j++; } nc = j; }
        if (nc) for (i = 0; i < W * H; i++) if (out[i * 4 + 3] >= 128) {
            unsigned char *p = out + (size_t)i * 4; int best = 0, j; long bd = -1;
            for (j = 0; j < nc; j++) {
                long d = (long)(p[0] - cols[j][0]) * (p[0] - cols[j][0]) + (long)(p[1] - cols[j][1]) * (p[1] - cols[j][1]) + (long)(p[2] - cols[j][2]) * (p[2] - cols[j][2]);
                if (bd < 0 || d < bd) { bd = d; best = j; }
            }
            if (p[0] < 48 && p[1] < 48 && p[2] < 48) p[0] = p[1] = p[2] = 0;
            else if (clamp || (p[0] - p[1] > 20 && p[2] - p[1] > 20)) {   /* model's colours: pink from the background still snapped */ p[0] = (unsigned char)cols[best][0]; p[1] = (unsigned char)cols[best][1]; p[2] = (unsigned char)cols[best][2]; }
        }
        /* 5. the model's own dark rim peeled off (black pixels touching the outside or the picture's edge), up to 4 layers */
        for (it = 0; it < 4; it++) {
            int any = 0;
            for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
                int k = y * W + x; on[k] = out[k * 4 + 3] > 127;
                m2[k] = !on[k] || x == 0 || y == 0 || x == W - 1 || y == H - 1;
            }
            for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
                int k = y * W + x; unsigned char *p = out + (size_t)k * 4;
                if (on[k] && nb4(m2, W, H, x, y) > 0 && !p[0] && !p[1] && !p[2]) { p[0] = p[1] = p[2] = p[3] = 0; any = 1; }
            }
            if (!any) break;
        }
        /* 6. exactly one black pixel of outline round it */
        for (i = 0; i < W * H; i++) on[i] = out[i * 4 + 3] > 127;
        for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
            int k = y * W + x;
            if (!on[k] && nb4(on, W, H, x, y) > 0) { out[k * 4] = out[k * 4 + 1] = out[k * 4 + 2] = 0; out[k * 4 + 3] = 255; }
        }
        free(on); free(m2); free(cols);
    }
    return 1;
}

static unsigned char *load_rgba(const char *p, int *w, int *h) {
    int n; unsigned char *d = stbi_load(p, w, h, &n, 4);
    if (!d) vlog(VLOG_ERR, "png", "could not read %s: %s", p, stbi_failure_reason());
    return d;
}
static int to32_cli(int argc, char **argv) {
    char op[MAX_PATH]; int dw, dh, ow, oh, n; unsigned char *d, *o, out[64 * 64 * 4];
    int clamp = !(argc == 6 && !strcmp(argv[5], "--own"));
    if (argc != 5 && clamp) { fprintf(stderr, "voxup --to32 DRAWING.png ITEM OUT.png [--own]   (--own: the model's own colours)\n"); return 255; }
    snprintf(op, sizeof op, "%s\\%03d.png", P_SPRITES, atoi(argv[3]));
    d = stbi_load(argv[2], &dw, &dh, &n, 3);
    if (!d) { vlog(VLOG_ERR, "to32", "could not read %s: %s", argv[2], stbi_failure_reason()); return 1; }
    if (!(o = load_rgba(op, &ow, &oh))) return 1;
    if (ow > 32 || oh > 32 || !to32(d, dw, dh, o, ow, oh, out, clamp)) { vlog(VLOG_ERR, "to32", "%s: nothing to cut out", argv[2]); return 1; }
    if (!stbi_write_png(argv[4], ow * 2, oh * 2, 4, out, ow * 8)) { vlog(VLOG_ERR, "to32", "could not write %s", argv[4]); return 1; }
    return 0;
}

/* voxup --shrink DRAWING ITEM OUT.png [key=value ...]: one drawing through shrink.c with those settings */
static int shrink_cli(int argc, char **argv) {
    char op[MAX_PATH]; int dw, dh, ow, oh, n, i, W, H; unsigned char *d, *o, out[128 * 128 * 4]; ShrinkOpt so;
    if (argc < 5) { fprintf(stderr, "voxup --shrink DRAWING.png ITEM OUT.png [key=value ...]\nkeys:"); for (i = 0; SHRINK_KEYS[i]; i++) fprintf(stderr, " %s", SHRINK_KEYS[i]); fprintf(stderr, "\n"); return 255; }
    shrink_defaults(&so);
    for (i = 5; i < argc; i++) { char k[40]; int v; if (sscanf(argv[i], "%39[^=]=%d", k, &v) != 2 || !shrink_set(&so, k, v)) { vlog(VLOG_ERR, "shrink", "not a setting: %s", argv[i]); return 255; } }
    snprintf(op, sizeof op, "%s\\%03d.png", P_SPRITES, atoi(argv[3]));
    if (!(d = stbi_load(argv[2], &dw, &dh, &n, 3))) { vlog(VLOG_ERR, "shrink", "could not read %s: %s", argv[2], stbi_failure_reason()); return 1; }
    if (!(o = load_rgba(op, &ow, &oh))) return 1;
    shrink_size(&so, ow, oh, &W, &H);
    if (!shrink(NULL, d, dw, dh, o, ow, oh, &so, out)) { vlog(VLOG_ERR, "shrink", "%s: nothing to cut out", argv[2]); return 1; }
    if (!stbi_write_png(argv[4], W, H, 4, out, W * 4)) { vlog(VLOG_ERR, "shrink", "could not write %s", argv[4]); return 1; }
    return 0;
}
/* "turn=auto|DEG style=classic|centred slim=off|sword|shaft outline=auto|on|off" into o; 0 for a word it does not know */
static int upright_set(UprightOpt *o, const char *kv) {
    char k[16], v[24];
    if (sscanf(kv, "%15[^=]=%23s", k, v) != 2) return 0;
    if (!strcmp(k, "turn")) { if (!strcmp(v, "auto") || !strcmp(v, "force")) o->auto_turn = 1; else { o->auto_turn = 0; o->turn = atof(v); } }
    else if (!strcmp(k, "style")) o->centred = !strcmp(v, "centred");
    else if (!strcmp(k, "slim")) o->slim = !strcmp(v, "sword") ? UP_SLIM_SWORD : !strcmp(v, "shaft") ? UP_SLIM_SHAFT : UP_SLIM_OFF;
    else if (!strcmp(k, "outline")) o->outline = !strcmp(v, "on") ? 1 : !strcmp(v, "off") ? 0 : -1;
    else return 0;
    return 1;
}
/* voxup --upright SPRITE.png OUT.png [turn=..] [style=..] [slim=..] [outline=..] [big=PX]: the sprite stood upright at
   32 x 32 (with big=PX: the large clean picture the models get instead) */
static int upright_cli(int argc, char **argv) {
    UprightOpt o; int w, h, i, big = 0, ok; unsigned char *d, out[32 * 32 * 4]; double turn = 0, scale = 0;
    if (argc < 4) { fprintf(stderr, "voxup --upright SPRITE.png OUT.png [turn=auto|force|DEG] [style=classic|centred] [slim=off|sword|shaft] [outline=auto|on|off] [big=PX]\n"); return 255; }
    upright_defaults(&o);
    for (i = 4; i < argc; i++) {
        if (!strncmp(argv[i], "big=", 4)) big = atoi(argv[i] + 4);
        else if (!upright_set(&o, argv[i])) { vlog(VLOG_ERR, "upright", "not a setting: %s", argv[i]); return 255; }
    }
    if (!(d = load_rgba(argv[2], &w, &h))) return 1;
    {   int force = 0; for (i = 4; i < argc; i++) force |= !strcmp(argv[i], "turn=force");
        if (o.auto_turn && !force) {     /* auto: as the window does, only an item that lies tilted (A17) */
            double t, el; int tl = 0;
            if (!upright_measure(d, w, h, &t, &el, &tl) || !tl) { printf("not tilted (long axis %.1f degrees off level): not turned; turn=force turns it anyway\n", t); stbi_image_free(d); return 0; }
        }
    }
    if (big > 0) {
        int bw, bh; unsigned char *b;
        if (o.auto_turn) { double t, el; int tl; upright_measure(d, w, h, &t, &el, &tl); o.turn = -t; }
        b = upright_big(d, w, h, o.turn, big, &bw, &bh);
        ok = b && stbi_write_png(argv[3], bw, bh, 4, b, bw * 4); free(b);
    } else {
        if (!upright_make(d, w, h, &o, out, &turn, &scale)) { vlog(VLOG_ERR, "upright", "%s: nothing to stand up", argv[2]); stbi_image_free(d); return 1; }
        ok = stbi_write_png(argv[3], 32, 32, 4, out, 32 * 4);
        printf("turn %.1f scale %.2f\n", turn, scale);
    }
    stbi_image_free(d);
    if (!ok) { vlog(VLOG_ERR, "upright", "could not write %s", argv[3]); return 1; }
    return 0;
}
/* ---------------------------------------------------------------- palettes (B8): Colours "A palette" maps every pixel
   to one of a palette's colours: a file (.hex RRGGBB lines (Lospec), GIMP .gpl, Paint.NET .txt AARRGGBB, or a .png:
   its colours), a built-in retro one, or the set's colours (every colour of the originals the Find box lets through) */
static const char *const PAL_NAMES[PAL_COUNT] = { "A palette file", "EGA 16", "PICO-8", "Game Boy", "C64", "The set's colours (Find)" };
static const char *const PAL_HEX[PAL_COUNT] = { "",
    "000000 0000AA 00AA00 00AAAA AA0000 AA00AA AA5500 AAAAAA 555555 5555FF 55FF55 55FFFF FF5555 FF55FF FFFF55 FFFFFF",
    "000000 1D2B53 7E2553 008751 AB5236 5F574F C2C3C7 FFF1E8 FF004D FFA300 FFEC27 00E436 29ADFF 83769C FF77A8 FFCCAA",
    "0F380F 306230 8BAC0F 9BBC0F",
    "000000 FFFFFF 68372B 70A4B2 6F3D86 588D43 352879 B8C76F 6F4F25 433900 9A6759 444444 6C6C6C 9AD284 6C5EB5 959595", "" };
static int pal_add(unsigned char *rgb, int n, int r, int g, int b) {
    int i; for (i = 0; i < n; i++) if (rgb[i * 3] == r && rgb[i * 3 + 1] == g && rgb[i * 3 + 2] == b) return n;
    if (n >= 256) return n; rgb[n * 3] = (unsigned char)r; rgb[n * 3 + 1] = (unsigned char)g; rgb[n * 3 + 2] = (unsigned char)b; return n + 1;
}
static int pal_hexlist(const char *t, unsigned char *rgb) {     /* RRGGBB words (a # or AA before them allowed) */
    int n = 0; const char *p = t;
    while (*p) { unsigned v; int len = 0;
        while (*p && !isxdigit((unsigned char)*p)) { if (*p == ';') { while (*p && *p != '\n') p++; } else p++; }
        while (isxdigit((unsigned char)p[len])) len++;
        if (len == 6 || len == 8) { sscanf(p, "%x", &v); n = pal_add(rgb, n, (int)((v >> 16) & 255), (int)((v >> 8) & 255), (int)(v & 255)); }
        p += len ? len : 1;
    }
    return n;
}
static int pal_file(const char *path, unsigned char *rgb) {
    const char *e = strrchr(path, '.'); char *t; int n = 0;
    if (e && !_stricmp(e, ".png")) {
        int w, h, i; unsigned char *d = load_rgba(path, &w, &h);
        if (!d) { vlog(VLOG_WARN, "palette", "could not read %s", path); return 0; }
        for (i = 0; i < w * h; i++) if (d[i * 4 + 3] >= 128) n = pal_add(rgb, n, d[i * 4], d[i * 4 + 1], d[i * 4 + 2]);
        stbi_image_free(d);
    } else if (!(t = read_all(path, NULL))) { vlog(VLOG_WARN, "palette", "could not read %s: %s", path, vlog_errno()); return 0; }
    else if (strncmp(t, "GIMP Palette", 12) == 0) {      /* .gpl: "R G B name" lines after the header */
        char *l; for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) { int r, g, b; if (*l != '#' && sscanf(l, "%d %d %d", &r, &g, &b) == 3) n = pal_add(rgb, n, r & 255, g & 255, b & 255); }
        free(t);
    } else { n = pal_hexlist(t, rgb); free(t); }
    if (!n) vlog(VLOG_WARN, "palette", "%s: no colours found in it", path);
    return n;
}
static int item_fits(int k);
/* the palette for o's palid, into a shrink job's ShrinkCtx; returns how many colours */
static int palette_apply(const ShrinkOpt *o, int nlist, const int *list, ShrinkCtx *cx) {
    unsigned char rgb[256 * 3]; int n = 0, i;
    if (o->palid == PAL_FILE) { if (P_PALETTE[0]) n = pal_file(P_PALETTE, rgb); }
    else if (o->palid == PAL_SET) {
        for (i = 0; i < nlist; i++) { char p[MAX_PATH]; int w, h, j; unsigned char *d;
            if (!item_fits(list[i])) continue;
            snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, list[i]);
            if (!(d = load_rgba(p, &w, &h))) continue;
            for (j = 0; j < w * h; j++) if (d[j * 4 + 3] >= 128) n = pal_add(rgb, n, d[j * 4], d[j * 4 + 1], d[j * 4 + 2]);
            stbi_image_free(d); }
    } else n = pal_hexlist(PAL_HEX[o->palid], rgb);
    shrink_ctx_palette(cx, rgb, n);
    return n;
}
/* voxup --shrinkall SEEDSDIR OUTDIR [key=value ...]: every drawing there (SEEDSDIR\NNN\MODEL-sSEED.png) shrunk with
   those settings into OUTDIR\NNN-MODEL-sSEED.png, for measuring settings against each other (B7) */
static int shrinkall_cli(int argc, char **argv) {
    WIN32_FIND_DATAA fd, fi; HANDLE h, hi; char pat[MAX_PATH]; int total = 0, i; ShrinkOpt so; ShrinkCtx sc;
    if (argc < 4) { fprintf(stderr, "voxup --shrinkall SEEDSDIR OUTDIR [key=value ...]\n"); return 255; }
    shrink_defaults(&so); shrink_ctx_init(&sc);
    for (i = 4; i < argc; i++) { char k[40]; int v;
        if (!strncmp(argv[i], "palfile=", 8)) { snprintf(P_PALETTE, MAX_PATH, "%s", argv[i] + 8); continue; }
        if (sscanf(argv[i], "%39[^=]=%d", k, &v) != 2 || !shrink_set(&so, k, v)) { vlog(VLOG_ERR, "shrink", "not a setting: %s", argv[i]); return 255; } }
    if (so.colours == C_PALETTE) printf("palette: %d colours\n", palette_apply(&so, 0, NULL, &sc));
    mkdirs(argv[3]);
    snprintf(pat, sizeof pat, "%s\\*", argv[2]);
    if ((h = FindFirstFileA(pat, &fd)) == INVALID_HANDLE_VALUE) { vlog(VLOG_ERR, "check", "nothing in %s", argv[2]); return 1; }
    do {
        char sp[MAX_PATH]; int ow, oh, item; unsigned char *orig;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !isdigit((unsigned char)fd.cFileName[0])) continue;
        item = atoi(fd.cFileName); snprintf(sp, sizeof sp, "%s\\%03d.png", P_SPRITES, item);
        if (!(orig = load_rgba(sp, &ow, &oh))) continue;
        snprintf(pat, sizeof pat, "%s\\%s\\*-s*.png", argv[2], fd.cFileName);
        if ((hi = FindFirstFileA(pat, &fi)) != INVALID_HANDLE_VALUE) {
            do {
                char p[MAX_PATH], op[MAX_PATH]; int dw, dh, n, W, H; unsigned char *d, b[128 * 128 * 4];
                if (strstr(fi.cFileName, "-32")) continue;
                snprintf(p, sizeof p, "%s\\%s\\%s", argv[2], fd.cFileName, fi.cFileName);
                if (!(d = stbi_load(p, &dw, &dh, &n, 3))) continue;
                memset(b, 0, sizeof b);
                if (shrink(&sc, d, dw, dh, orig, ow, oh, &so, b)) {
                    shrink_size(&so, ow, oh, &W, &H);
                    snprintf(op, sizeof op, "%s\\%03d-%s", argv[3], item, fi.cFileName);
                    if (stbi_write_png(op, W, H, 4, b, W * 4)) total++;
                }
                stbi_image_free(d);
            } while (FindNextFileA(hi, &fi));
            FindClose(hi);
        }
        stbi_image_free(orig);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    printf("%d sprites written to %s\n", total, argv[3]);
    return 0;
}
/* voxup --shrinkcheck SEEDSDIR: shrink.c with its defaults against to32 (both colour ways) on every drawing there.
   The drawings are listed first, then checked on 4 threads (each drawing on its own: shrink and to32 keep no state
   between calls); the DIFFER lines are printed in the listed order after all are done, as one after another did */
typedef struct { char p[MAX_PATH]; const unsigned char *orig; int ow, oh, n, bad[2]; } SCJob;
static SCJob *SCJ; static int SCJ_N; static volatile LONG SCJ_NEXT;
static DWORD WINAPI shrinkcheck_worker(LPVOID arg) {
    unsigned char *a = xmalloc(128 * 128 * 4), *b = xmalloc(128 * 128 * 4); (void)arg;
    for (;;) {
        LONG k = InterlockedIncrement(&SCJ_NEXT) - 1; SCJob *q; int dw, dh, n, way; unsigned char *d; ShrinkOpt so;
        if (k >= SCJ_N) break;
        q = &SCJ[k];
        if (!(d = stbi_load(q->p, &dw, &dh, &n, 3))) continue;      /* q->n stays 0: not counted, as before */
        for (way = 0; way < 2; way++) {
            int r1, r2;
            shrink_defaults(&so); if (way) so.colours = C_OWN;
            memset(a, 0, 128 * 128 * 4); memset(b, 0, 128 * 128 * 4);
            r1 = to32(d, dw, dh, q->orig, q->ow, q->oh, a, !way); r2 = shrink(NULL, d, dw, dh, q->orig, q->ow, q->oh, &so, b);
            q->n++; q->bad[way] = r1 != r2 || memcmp(a, b, (size_t)q->ow * q->oh * 16);
        }
        stbi_image_free(d);
    }
    free(a); free(b);
    return 0;
}
static int shrinkcheck_cli(int argc, char **argv) {
    WIN32_FIND_DATAA fd, fi; HANDLE h, hi, th[4]; char pat[MAX_PATH]; int total = 0, bad = 0, cap = 0, k, way, no = 0;
    unsigned char *origs[512]; int nt = 0;
    if (argc < 3) { fprintf(stderr, "voxup --shrinkcheck SEEDSDIR (SEEDSDIR\\NNN\\MODEL-sSEED.png)\n"); return 255; }
    snprintf(pat, sizeof pat, "%s\\*", argv[2]);
    if ((h = FindFirstFileA(pat, &fd)) == INVALID_HANDLE_VALUE) { vlog(VLOG_ERR, "check", "nothing in %s", argv[2]); return 1; }
    do {
        char sp[MAX_PATH]; int ow, oh, item; unsigned char *orig;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !isdigit((unsigned char)fd.cFileName[0])) continue;
        item = atoi(fd.cFileName); snprintf(sp, sizeof sp, "%s\\%03d.png", P_SPRITES, item);
        if (no == (int)(sizeof origs / sizeof *origs)) { vlog(VLOG_ERR, "check", "more than %d item folders in %s", no, argv[2]); break; }
        if (!(orig = load_rgba(sp, &ow, &oh))) continue;
        origs[no++] = orig;
        snprintf(pat, sizeof pat, "%s\\%s\\*-s*.png", argv[2], fd.cFileName);
        if ((hi = FindFirstFileA(pat, &fi)) != INVALID_HANDLE_VALUE) {
            do {
                if (strstr(fi.cFileName, "-32")) continue;
                if (SCJ_N == cap) { cap = cap ? cap * 2 : 256; SCJ = realloc(SCJ, sizeof *SCJ * (size_t)cap); if (!SCJ) { vlog(VLOG_ERR, "mem", "out of memory"); exit(3); } }
                memset(&SCJ[SCJ_N], 0, sizeof *SCJ);
                snprintf(SCJ[SCJ_N].p, MAX_PATH, "%s\\%s\\%s", argv[2], fd.cFileName, fi.cFileName);
                SCJ[SCJ_N].orig = orig; SCJ[SCJ_N].ow = ow; SCJ[SCJ_N].oh = oh; SCJ_N++;
            } while (FindNextFileA(hi, &fi));
            FindClose(hi);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    SCJ_NEXT = 0;
    for (k = 0; k < 4; k++) if ((th[nt] = CreateThread(NULL, 0, shrinkcheck_worker, NULL, 0, NULL))) nt++;
    if (!nt) shrinkcheck_worker(NULL);
    else { WaitForMultipleObjects((DWORD)nt, th, TRUE, INFINITE); for (k = 0; k < nt; k++) CloseHandle(th[k]); }
    for (k = 0; k < SCJ_N; k++) {
        total += SCJ[k].n;
        for (way = 0; way < SCJ[k].n; way++) if (SCJ[k].bad[way]) { bad++; printf("DIFFER %s (%s)\n", SCJ[k].p, way ? "model's colours" : "original's colours"); }
    }
    for (k = 0; k < no; k++) stbi_image_free(origs[k]);
    free(SCJ); SCJ = NULL; SCJ_N = 0;
    printf("%d sprites compared, %d differ\n", total, bad);
    return bad ? 1 : 0;
}
/* ---------------------------------------------------------------- the golden check (MCP review 12-02, item 4): a frozen
   corpus of drawings, each through the settings people use (the start set, every preset, outline 5, a palette ...),
   against the SHA-256 of the sprite's RGBA pixels as made once. A manifest line: DRAWING|ORIGINAL|SETTINGS|SHA256, the
   paths relative to the manifest's folder (or whole), SETTINGS "key=value ..." over the standard ones (palfile= too).
     voxup --goldenmake IN OUT      IN's lines (the SHA left out or "-") written to OUT with the hashes of this exe
     voxup --goldencheck MANIFEST   every line made again and compared: "N compared, 0 differ" (exit 1 on any) */
static int sha256_mem(const void *p, size_t n, char hex[65]) {
    BCRYPT_ALG_HANDLE a = NULL; BCRYPT_HASH_HANDLE h = NULL; unsigned char d[32]; int i, ok = 0;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0 && BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0) == 0 &&
        BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0) == 0 && BCryptFinishHash(h, d, 32, 0) == 0) ok = 1;
    if (h) BCryptDestroyHash(h); if (a) BCryptCloseAlgorithmProvider(a, 0);
    if (ok) for (i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]); else hex[0] = 0;
    return ok;
}
static void golden_path(const char *base, const char *p, char *out, size_t n) {
    if (p[0] && (p[1] == ':' || (p[0] == '\\' && p[1] == '\\'))) snprintf(out, n, "%s", p); else snprintf(out, n, "%s\\%s", base, p);
}
/* one manifest line read: its settings, its palette (in its own ShrinkCtx), the drawing and the original. 0 with why */
typedef struct { ShrinkOpt so; ShrinkCtx sc; unsigned char *d, *o; int dw, dh, ow, oh, W, H; } GJob;
/* the manifest's pictures decoded once each (its lines share a few dozen drawings): read only, freed at the end of the
   check by golden_cache_free. ch: 3 for a drawing (RGB), 4 for an original (RGBA, as load_rgba) */
typedef struct { char path[MAX_PATH]; int ch, w, h; unsigned char *p; } GPic;
static GPic *GPICS; static int GPICS_N, GPICS_CAP;
static unsigned char *golden_pic(const char *path, int ch, int *w, int *h) {
    int i, n; unsigned char *p;
    for (i = 0; i < GPICS_N; i++) if (GPICS[i].ch == ch && !_stricmp(GPICS[i].path, path)) { *w = GPICS[i].w; *h = GPICS[i].h; return GPICS[i].p; }
    if (!(p = ch == 4 ? load_rgba(path, w, h) : stbi_load(path, w, h, &n, 3))) return NULL;
    if (GPICS_N == GPICS_CAP) { GPICS_CAP = GPICS_CAP ? GPICS_CAP * 2 : 64; GPICS = realloc(GPICS, sizeof *GPICS * (size_t)GPICS_CAP); if (!GPICS) { vlog(VLOG_ERR, "mem", "out of memory"); exit(3); } }
    snprintf(GPICS[GPICS_N].path, MAX_PATH, "%s", path); GPICS[GPICS_N].ch = ch; GPICS[GPICS_N].w = *w; GPICS[GPICS_N].h = *h; GPICS[GPICS_N++].p = p;
    return p;
}
static void golden_cache_free(void) { int i; for (i = 0; i < GPICS_N; i++) stbi_image_free(GPICS[i].p); free(GPICS); GPICS = NULL; GPICS_N = GPICS_CAP = 0; }
static int golden_load(const char *base, char *draw, char *orig, char *set, GJob *j, char *why, size_t wn) {
    char dp[MAX_PATH], op[MAX_PATH], *tok, *sv = NULL;
    golden_path(base, draw, dp, sizeof dp); golden_path(base, orig, op, sizeof op);
    memset(j, 0, sizeof *j); shrink_defaults(&j->so); shrink_ctx_init(&j->sc); P_PALETTE[0] = 0;
    for (tok = strtok_s(set, " ", &sv); tok; tok = strtok_s(NULL, " ", &sv)) { char k[40]; int v;     /* not strtok: the caller's line loop uses it */
        if (!strncmp(tok, "palfile=", 8)) { golden_path(base, tok + 8, P_PALETTE, MAX_PATH); continue; }
        if (sscanf(tok, "%39[^=]=%d", k, &v) != 2 || !shrink_set(&j->so, k, v)) { snprintf(why, wn, "not a setting: %s", tok); return 0; } }
    if (j->so.colours == C_PALETTE) palette_apply(&j->so, 0, NULL, &j->sc);
    if (!(j->d = golden_pic(dp, 3, &j->dw, &j->dh))) { snprintf(why, wn, "could not read %s", dp); return 0; }
    if (!(j->o = golden_pic(op, 4, &j->ow, &j->oh))) { j->d = NULL; snprintf(why, wn, "could not read %s", op); return 0; }
    shrink_size(&j->so, j->ow, j->oh, &j->W, &j->H);
    return 1;
}
static void golden_free(GJob *j) { j->d = j->o = NULL; }     /* the pictures are the cache's (golden_cache_free) */
/* the manifest's lines read first (on this thread: the palettes and pictures), then made on 4 threads, each line on
   its own (--shrinkrace proves shrink gives the same bytes that way); the lines are printed in order afterwards */
typedef struct { GJob j; int lineno, nf, ok; char *line, *f[4], hex[65], why[300]; } GLine;
static GLine *GL; static int GL_N; static volatile LONG GL_NEXT;
static DWORD WINAPI golden_worker(LPVOID arg) {
    unsigned char *out = xmalloc(128 * 128 * 4); (void)arg;
    for (;;) {
        LONG k = InterlockedIncrement(&GL_NEXT) - 1; GLine *g;
        if (k >= GL_N) break;
        g = &GL[k];
        if (!g->ok) continue;                 /* a bad line or one that could not be read: its why is set */
        memset(out, 0, 128 * 128 * 4); g->ok = 0;
        if (!shrink(&g->j.sc, g->j.d, g->j.dw, g->j.dh, g->j.o, g->j.ow, g->j.oh, &g->j.so, out)) snprintf(g->why, sizeof g->why, "nothing to cut out");
        else if (!(g->ok = sha256_mem(out, (size_t)g->j.W * g->j.H * 4, g->hex))) snprintf(g->why, sizeof g->why, "no SHA-256");
    }
    free(out);
    return 0;
}
static int golden_cli(int argc, char **argv, int make) {
    char base[MAX_PATH], *t, *l, *e; Buf ob = { 0 }; int total = 0, bad = 0, lineno = 0, cap = 0, k, nt = 0; HANDLE th[4];
    if (argc < (make ? 4 : 3)) { fprintf(stderr, make ? "voxup --goldenmake IN OUT\n" : "voxup --goldencheck MANIFEST\n"); return 255; }
    if (!(t = read_all(argv[2], NULL))) { vlog(VLOG_ERR, "golden", "could not read %s", argv[2]); return 1; }
    snprintf(base, sizeof base, "%s", argv[2]); if ((e = strrchr(base, '\\')) || (e = strrchr(base, '/'))) *e = 0; else snprintf(base, sizeof base, ".");
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {      /* 1. every line read (comments kept for --goldenmake) */
        GLine *g; char *q;
        if (GL_N == cap) { cap = cap ? cap * 2 : 256; GL = realloc(GL, sizeof *GL * (size_t)cap); if (!GL) { vlog(VLOG_ERR, "mem", "out of memory"); exit(3); } }
        g = &GL[GL_N++]; memset(g, 0, sizeof *g); g->lineno = ++lineno; g->line = l;
        if (!l[0] || l[0] == '#') { g->nf = -1; continue; }
        g->f[0] = q = xmalloc(strlen(l) + 1); strcpy(q, l);
        for (g->f[g->nf++] = q; *q && g->nf < 4; q++) if (*q == '|') { *q = 0; g->f[g->nf++] = q + 1; }
        if (g->nf < 3) continue;
        {   char draw[MAX_PATH], orig[MAX_PATH], set[600]; snprintf(draw, sizeof draw, "%s", g->f[0]); snprintf(orig, sizeof orig, "%s", g->f[1]); snprintf(set, sizeof set, "%s", g->f[2]);
            g->ok = golden_load(base, draw, orig, set, &g->j, g->why, sizeof g->why); }
    }
    GL_NEXT = 0;                                                       /* 2. made on 4 threads */
    for (k = 0; k < 4; k++) if ((th[nt] = CreateThread(NULL, 0, golden_worker, NULL, 0, NULL))) nt++;
    if (!nt) golden_worker(NULL);
    else { WaitForMultipleObjects((DWORD)nt, th, TRUE, INFINITE); for (k = 0; k < nt; k++) CloseHandle(th[k]); }
    for (k = 0; k < GL_N; k++) {                                       /* 3. said in the manifest's order */
        GLine *g = &GL[k];
        if (g->nf < 0) { if (make) { buf_str(&ob, g->line); buf_str(&ob, "\r\n"); } continue; }
        if (g->nf < 3) { printf("BAD LINE %d: %s\n", g->lineno, g->line); bad++; continue; }
        if (!g->ok) { printf("FAILED line %d: %s (%s)\n", g->lineno, g->why, g->line); bad++; continue; }
        total++;
        if (make) { char o2[2200]; snprintf(o2, sizeof o2, "%s|%s|%s|%s\r\n", g->f[0], g->f[1], g->f[2], g->hex); buf_str(&ob, o2); }
        else if (g->nf < 4 || strcmp(g->f[3], g->hex)) { bad++; printf("DIFFER line %d: %s|%s|%s\n", g->lineno, g->f[0], g->f[1], g->f[2]); }
    }
    for (k = 0; k < GL_N; k++) { golden_free(&GL[k].j); free(GL[k].f[0]); }
    free(GL); GL = NULL; GL_N = 0;
    free(t); golden_cache_free();
    if (make) { int ok = write_all(argv[3], ob.p, ob.n); free(ob.p); printf("%d made, %d failed, written to %s\n", total, bad, argv[3]); return ok && !bad ? 0 : 1; }
    printf("%d compared, %d differ\n", total, bad);
    return bad || !total ? 1 : 0;
}
/* ---------------------------------------------------------------- voxup --shrinkrace MANIFEST (MCP review 12-02, item 10):
   shrink jobs running at once on three threads give the same bytes as one after another. The jobs: every line of a
   golden manifest (its hashes not used), and each palette line again with the other built-in palettes, so jobs with
   different palettes and grid snaps run side by side. Each job's sprite, its "nothing to cut out" and its grid result
   (ShrinkCtx) must equal the one-after-another run's, in two rounds. "N jobs on 3 threads, 2 rounds: 0 differ", exit 1
   on any. */
typedef struct { GJob j; int r; unsigned char *px; double gx, gy; int gs; } RJob;
static RJob *RJ; static int RJ_N; static volatile LONG RJ_NEXT, RJ_BAD;
static DWORD WINAPI race_worker(LPVOID arg) {
    unsigned char *out = xmalloc(128 * 128 * 4); (void)arg;
    for (;;) {
        LONG k = InterlockedIncrement(&RJ_NEXT) - 1; RJob *q; ShrinkCtx c; int r;
        if (k >= RJ_N) break;
        q = &RJ[k]; c = q->j.sc;                     /* the job's own context, as each GUI job has */
        memset(out, 0, 128 * 128 * 4);
        r = shrink(&c, q->j.d, q->j.dw, q->j.dh, q->j.o, q->j.ow, q->j.oh, &q->j.so, out);
        if (r != q->r || (r && memcmp(out, q->px, (size_t)q->j.W * q->j.H * 4)) || c.grid_cx != q->gx || c.grid_cy != q->gy || c.grid_stars != q->gs) {
            InterlockedIncrement(&RJ_BAD); printf("DIFFER job %ld (%s)\n", k, r != q->r ? "cut out" : c.grid_stars != q->gs || c.grid_cx != q->gx || c.grid_cy != q->gy ? "grid" : "pixels"); }
    }
    free(out);
    return 0;
}
static int race_cli(int argc, char **argv) {
    char base[MAX_PATH], *t, *l, *e; int cap = 0, k, round;
    if (argc < 3) { fprintf(stderr, "voxup --shrinkrace MANIFEST\n"); return 255; }
    if (!(t = read_all(argv[2], NULL))) { vlog(VLOG_ERR, "race", "could not read %s", argv[2]); return 1; }
    snprintf(base, sizeof base, "%s", argv[2]); if ((e = strrchr(base, '\\')) || (e = strrchr(base, '/'))) *e = 0; else snprintf(base, sizeof base, ".");
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char ln[2048], *f[4] = { 0 }, *q, why[300]; int nf = 0, v, pv;
        if (!l[0] || l[0] == '#') continue;
        snprintf(ln, sizeof ln, "%s", l);
        for (q = ln, f[nf++] = q; *q && nf < 4; q++) if (*q == '|') { *q = 0; f[nf++] = q + 1; }
        if (nf < 3) continue;
        for (v = 0; v < 4; v++) {      /* v 0: the line; 1..3: a palette line with PICO-8, Game Boy, C64 instead */
            char draw[MAX_PATH], orig[MAX_PATH], set[700];
            snprintf(draw, sizeof draw, "%s", f[0]); snprintf(orig, sizeof orig, "%s", f[1]);
            if (v && !strstr(f[2], "colours=7")) break;
            pv = v ? PAL_PICO8 + v - 1 : 0;
            if (v) snprintf(set, sizeof set, "%s palid=%d", f[2], pv); else snprintf(set, sizeof set, "%s", f[2]);
            if (RJ_N == cap) { cap = cap ? cap * 2 : 256; RJ = realloc(RJ, sizeof *RJ * (size_t)cap); if (!RJ) { vlog(VLOG_ERR, "mem", "out of memory"); exit(3); } }
            if (!golden_load(base, draw, orig, set, &RJ[RJ_N].j, why, sizeof why)) { printf("FAILED: %s (%s)\n", why, l); free(t); return 1; }
            RJ_N++;
        }
    }
    free(t);
    for (k = 0; k < RJ_N; k++) {           /* one after another: the reference */
        RJob *q = &RJ[k]; ShrinkCtx c = q->j.sc;
        q->px = xmalloc(128 * 128 * 4); memset(q->px, 0, 128 * 128 * 4);
        q->r = shrink(&c, q->j.d, q->j.dw, q->j.dh, q->j.o, q->j.ow, q->j.oh, &q->j.so, q->px);
        q->gx = c.grid_cx; q->gy = c.grid_cy; q->gs = c.grid_stars;
    }
    for (round = 0; round < 2; round++) {   /* three at once, each taking the next job: neighbours differ in settings */
        HANDLE th[3]; int i;
        RJ_NEXT = 0;
        for (i = 0; i < 3; i++) th[i] = CreateThread(NULL, 0, race_worker, NULL, 0, NULL);
        WaitForMultipleObjects(3, th, TRUE, INFINITE);
        for (i = 0; i < 3; i++) CloseHandle(th[i]);
    }
    for (k = 0; k < RJ_N; k++) { golden_free(&RJ[k].j); free(RJ[k].px); } golden_cache_free();
    free(RJ);
    printf("%d jobs on 3 threads, 2 rounds: %ld differ\n", RJ_N, RJ_BAD);
    return RJ_BAD || !RJ_N ? 1 : 0;
}

