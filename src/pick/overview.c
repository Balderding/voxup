/* pick/overview.c: the kept-set overview (review 16, key V). One page over the whole window: every kept sprite of the
   set shown (the game's or the inbox), each beside its original, at 1x and at 2x, so a sprite whose colours or outline
   stand out is seen at a glance. Read-only: nothing on it changes a file; Esc (or V, or Close) shuts it.
   A kept sprite is the set's first kept folder's NNN.png (GAMEDIRS[0]), else its newest export\NNN_*.png (a keep bigger
   than the game takes). An item marked kept whose picture is gone is counted, not shown. */
#define OV_KMAX 64                  /* a kept sprite is shown up to 64 x 64 (2x up to 128); a bigger one is left out */
typedef struct { int item, kw, kh; HBITMAP o1, o2, k1, k2, gy; int thick10, lone, off; unsigned bad; char why[300]; } OvCell;
static struct { int open, n, gone, big, kmw, kmh, marked, lone_mid; OvCell c[512]; } OV;
static int OV_NOPICS;     /* H's report and progress line: the set check only, no window pictures made, nothing logged */     /* gy: the GUICy face's one picture per cell (gy_frame.c) */

/* ---------------------------------------------------------------- the set check (review 17): a mark only, never a filter.
   A kept sprite is marked (a gold frame, the reason on hover) when it breaks one of the set's rules:
   - its outline is thicker than one pixel: the othin measure (thick = % of the black edge-ring pixels with a black
     pixel behind them, as local\mix\thin_measure.py), above 1 % (the limit of PLAN-2026-12-01);
   - it has many lone pixels: score_sprite's lone %, more than 1.5 x the set's median and at least 5 points over it
     ("above the median" alone would mark half of any set);
   - it has colours that are not in the set's palette: the colours of all the set's originals, plus black (the
     outline's). */
enum { SC_THICK = 1, SC_LONE = 2, SC_PAL = 4 };
#define SC_HASH (1 << 18)
static unsigned SC_PALSET[SC_HASH];            /* rgb + 1, open addressing; 0 empty */
static void sc_pal_add(unsigned rgb) { unsigned h = (rgb * 2654435761u) >> 14; while (SC_PALSET[h & (SC_HASH - 1)] && SC_PALSET[h & (SC_HASH - 1)] != rgb + 1) h++; SC_PALSET[h & (SC_HASH - 1)] = rgb + 1; }
static int sc_pal_has(unsigned rgb) { unsigned h = (rgb * 2654435761u) >> 14; while (SC_PALSET[h & (SC_HASH - 1)]) { if (SC_PALSET[h & (SC_HASH - 1)] == rgb + 1) return 1; h++; } return 0; }
static void sc_palette(void) {                 /* the set's palette: every original's colours, and black */
    int i, j, w, h; char p[MAX_PATH]; unsigned char *d;
    memset(SC_PALSET, 0, sizeof SC_PALSET); sc_pal_add(0);
    for (i = 0; i < S.nlist; i++) {
        snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, S.list[i]);
        if (!(d = load_rgba(p, &w, &h))) continue;
        for (j = 0; j < w * h; j++) if (d[j * 4 + 3] >= 128) sc_pal_add((unsigned)d[j * 4] << 16 | (unsigned)d[j * 4 + 1] << 8 | d[j * 4 + 2]);
        stbi_image_free(d);
    }
}
/* the othin measure, x 10: % of the edge ring's black pixels (the ring: covered, with a clear 4-neighbour or on the
   border) that have a black pixel off the ring beside them */
static int sc_thick10(const unsigned char *a, int w, int h) {
    int x, y, eb = 0, both = 0;
    #define OP(xx, yy) ((xx) >= 0 && (yy) >= 0 && (xx) < w && (yy) < h && a[((yy) * w + (xx)) * 4 + 3] >= 128)
    #define BK(xx, yy) (OP(xx, yy) && !a[((yy) * w + (xx)) * 4] && !a[((yy) * w + (xx)) * 4 + 1] && !a[((yy) * w + (xx)) * 4 + 2])
    #define EDGE(xx, yy) (OP(xx, yy) && (!OP((xx) - 1, yy) || !OP((xx) + 1, yy) || !OP(xx, (yy) - 1) || !OP(xx, (yy) + 1)))
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        int d, behind = 0; static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        if (!EDGE(x, y) || !BK(x, y)) continue;
        eb++;
        for (d = 0; d < 4; d++) { int u = x + D[d][0], v = y + D[d][1]; if (BK(u, v) && !EDGE(u, v)) behind = 1; }
        both += behind;
    }
    #undef OP
    #undef BK
    #undef EDGE
    return eb ? (both * 1000 + eb / 2) / eb : 0;
}
static int sc_cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static void sc_judge(void) {                   /* after every cell is measured: the median, then the marks */
    int i, v[512]; OV.marked = 0;
    for (i = 0; i < OV.n; i++) v[i] = OV.c[i].lone;
    if (OV.n) { qsort(v, (size_t)OV.n, sizeof v[0], sc_cmp); OV.lone_mid = v[OV.n / 2]; } else OV.lone_mid = 0;
    for (i = 0; i < OV.n; i++) {
        OvCell *c = &OV.c[i]; size_t l; c->bad = 0; c->why[0] = 0;
        if (c->thick10 > 10) { c->bad |= SC_THICK; l = strlen(c->why); snprintf(c->why + l, sizeof c->why - l, "%sthe outline is 2 pixels thick in places (%d.%d %% of its black edge)", l ? "; " : "", c->thick10 / 10, c->thick10 % 10); }
        if (2 * c->lone > 3 * OV.lone_mid && c->lone >= OV.lone_mid + 5) { c->bad |= SC_LONE; l = strlen(c->why); snprintf(c->why + l, sizeof c->why - l, "%smany lone pixels: %d %% (the set's middle is %d %%)", l ? "; " : "", c->lone, OV.lone_mid); }
        if (c->off) { c->bad |= SC_PAL; l = strlen(c->why); snprintf(c->why + l, sizeof c->why - l, "%s%d pixel%s in colours none of the set's originals use", l ? "; " : "", c->off, c->off > 1 ? "s" : ""); }
        if (c->bad && OV_NOPICS) OV.marked++;
        else if (c->bad) { OV.marked++; vlog(VLOG_INFO, "setcheck", "%03d marked:%s%s%s (%s)", c->item, c->bad & SC_THICK ? " thick" : "", c->bad & SC_LONE ? " lone" : "", c->bad & SC_PAL ? " colours" : "", c->why); }
    }
    if (!OV_NOPICS) vlog(VLOG_INFO, "setcheck", "%d kept, %d marked (lone median %d %%)", OV.n, OV.marked, OV.lone_mid);
}

static void ov_free(void) {
    int i;
    for (i = 0; i < OV.n; i++) { OvCell *c = &OV.c[i]; if (c->o1) DeleteObject(c->o1); if (c->o2) DeleteObject(c->o2); if (c->k1) DeleteObject(c->k1); if (c->k2) DeleteObject(c->k2); if (c->gy) DeleteObject(c->gy); }
    memset(&OV.c, 0, sizeof OV.c); OV.n = OV.gone = OV.big = 0;
}
/* the kept picture of item k: GAMEDIRS[0]\NNN.png, else the newest WORK\export\NNN_*.png */
static int ov_kept_path(int k, char *p, int n) {
    WIN32_FIND_DATAA fd; HANDLE h; char pat[MAX_PATH]; FILETIME best = { 0, 0 }; int got = 0;
    if (N_GAME > 0) { snprintf(p, (size_t)n, "%s\\%03d.png", GAMEDIRS[0], k); if (exists(p)) return 1; }
    snprintf(pat, sizeof pat, "%s\\export\\%03d_*.png", WORK, k);
    if ((h = FindFirstFileA(pat, &fd)) == INVALID_HANDLE_VALUE) return 0;
    do if (CompareFileTime(&fd.ftLastWriteTime, &best) > 0) { best = fd.ftLastWriteTime; snprintf(p, (size_t)n, "%s\\export\\%s", WORK, fd.cFileName); got = 1; }
    while (FindNextFileA(h, &fd));
    FindClose(h); return got;
}
static void ov_build(void);
/* the progress line's count: the set check made again (quietly) only when the kept set may have changed: another set,
   a keep, an undo or another number kept */
static int sc_count(int kept) {
    static long long key = -1; static int n;
    long long k = (((long long)S.nkeeps * 1000 + S.nundo) * 1000 + kept) * 1024 + S.nlist * 2 + (INBOX_ON != 0);
    if (OV.open) return OV.marked;
    if (k != key) { OV_NOPICS = 1; ov_build(); n = OV.marked; ov_free(); OV_NOPICS = 0; key = k; }
    return n;
}
static void ov_build(void) {
    int i; char p[MAX_PATH];
    ov_free(); OV.kmw = OV.kmh = 16; sc_palette();
    for (i = 0; i < S.nlist; i++) {
        int k = S.list[i], w, h, ow, oh; unsigned char *d, *o; OvCell *c;
        if (!S.kept[k]) continue;
        if (!ov_kept_path(k, p, sizeof p) || !(d = load_rgba(p, &w, &h))) { OV.gone++; if (!OV_NOPICS) vlog(VLOG_INFO, "overview", "%03d is marked kept, but its picture is not there", k); continue; }
        if (w > OV_KMAX || h > OV_KMAX) { OV.big++; stbi_image_free(d); continue; }
        snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, k);
        if (!(o = load_rgba(p, &ow, &oh)) || ow != 16 || oh != 16) { if (o) stbi_image_free(o); stbi_image_free(d); OV.gone++; continue; }
        c = &OV.c[OV.n++]; c->item = k; c->kw = w; c->kh = h;
        {   char sc[64]; int j; c->thick10 = sc_thick10(d, w, h); c->lone = score_sprite(d, w, h, o, 16, sc, sizeof sc); c->off = 0;
            for (j = 0; j < w * h; j++) if (d[j * 4 + 3] >= 128 && !sc_pal_has((unsigned)d[j * 4] << 16 | (unsigned)d[j * 4 + 1] << 8 | d[j * 4 + 2])) c->off++; }
        if (!OV_NOPICS) { c->o1 = mkbmp(o, 16, 16, 1, 0); c->o2 = mkbmp(o, 16, 16, 2, 0); c->k1 = mkbmp(d, w, h, 1, 0); c->k2 = mkbmp(d, w, h, 2, 0); }
        if (w > OV.kmw) OV.kmw = w; if (h > OV.kmh) OV.kmh = h;
        stbi_image_free(o); stbi_image_free(d);
    }
    sc_judge();
    if (!OV_NOPICS) vlog(VLOG_INFO, "overview", "%s: %d kept shown, %d without a picture, %d bigger than %d", INBOX_ON ? "the inbox set" : "the game's set", OV.n, OV.gone, OV.big, OV_KMAX);
}
static int ov_is_open(void) { return OV.open; }
static void ov_open(void) { ov_build(); OV.open = 1; S.blink = 0; }
static void ov_close(void) { ov_free(); OV.open = 0; }

static void overview_frame(struct nk_context *ctx, int W, int H) {
    char lab[300]; int i, gap = 6, cw, chh, per, inner;
    S.typing = 0;
    if (!nk_begin(ctx, "voxup", nk_rect(0, 0, (float)W, (float)H), NK_WINDOW_NO_SCROLLBAR)) { nk_end(ctx); return; }
    {   static const int TW[] = { 0, 130 }; nk_ext_row(ctx, 30, 2, TW);
        snprintf(lab, sizeof lab, "Kept set (%s): %d kept", INBOX_ON ? "the inbox" : "the game's", OV.n);
        nk_label_colored(ctx, lab, NK_TEXT_LEFT, GOLD);
        if (button(ctx, "Close (Esc)", 1, 1)) { ov_close(); nk_end(ctx); return; } }
    nk_ext_wrap_label(ctx, "Each: the original, then the kept one, at 1x and at 2x. Only to look at: nothing here changes a file.", DIM, W - 40);
    if (OV.gone || OV.big) {
        snprintf(lab, sizeof lab, "%d marked kept but without a picture; %d bigger than %d x %d left out.", OV.gone, OV.big, OV_KMAX, OV_KMAX);
        nk_ext_wrap_label(ctx, lab, DIM, W - 40); }
    if (OV.marked) {
        snprintf(lab, sizeof lab, "%d framed in gold by the set check: hover one for why. A mark only: nothing is hidden or changed.", OV.marked);
        nk_ext_wrap_label(ctx, lab, GOLD, W - 40); }
    else if (OV.n) nk_ext_wrap_label(ctx, "The set check marks nothing: every kept sprite keeps the set's rules.", DIM, W - 40);
    /* a cell: the name, then [original 1x][kept 1x] | [original 2x][kept 2x], the pictures on one base line */
    cw = 8 + 16 + gap + OV.kmw + 16 + 32 + gap + 2 * OV.kmw + 8; if (cw < 150) cw = 150;
    chh = 22 + (2 * OV.kmh > 32 ? 2 * OV.kmh : 32) + 22;
    nk_layout_row_dynamic(ctx, (float)(H - 110), 1);
    if (nk_group_begin(ctx, "ovgrid", NK_WINDOW_BORDER)) {
        inner = W - 40 - (int)ctx->style.window.scrollbar_size.x; per = (inner + 4) / (cw + 4); if (per < 1) per = 1;
        if (!OV.n) { nk_layout_row_dynamic(ctx, 22, 1); nk_label_colored(ctx, "Nothing kept in this set yet.", NK_TEXT_LEFT, DIM); }
        for (i = 0; i < OV.n; i++) {
            OvCell *c = &OV.c[i]; struct nk_rect b; struct nk_command_buffer *cv; const struct nk_user_font *f = ctx->style.font;
            float base, x; struct nk_image im; char nm[64]; int len;
            if (i % per == 0) nk_layout_row_static(ctx, (float)chh, cw, per);
            if (nk_widget(&b, ctx) == NK_WIDGET_INVALID) continue;
            cv = nk_window_get_canvas(ctx);
            nk_fill_rect(cv, b, 0, nk_rgb(40, 42, 50));
            snprintf(nm, sizeof nm, "%03d %s", c->item, S.name[c->item]); len = (int)strlen(nm);
            while (len > 1 && f->width(f->userdata, f->height, nm, len) > cw - 10) nm[--len] = 0;
            nk_draw_text(cv, nk_rect(b.x + 5, b.y + 3, (float)(cw - 10), 18), nm, len, f, nk_rgb(40, 42, 50), DIM);
            base = b.y + 22 + (float)(2 * OV.kmh > 32 ? 2 * OV.kmh : 32);       /* the pictures stand on this line */
            x = b.x + 8;
            im = nkimg(c->o1, 16, 16); nk_draw_image(cv, nk_rect(x, base - 16, 16, 16), &im, nk_rgb(255, 255, 255)); x += 16 + gap;
            im = nkimg(c->k1, c->kw, c->kh); nk_draw_image(cv, nk_rect(x, base - c->kh, (float)c->kw, (float)c->kh), &im, nk_rgb(255, 255, 255)); x += OV.kmw + 16;
            im = nkimg(c->o2, 32, 32); nk_draw_image(cv, nk_rect(x, base - 32, 32, 32), &im, nk_rgb(255, 255, 255)); x += 32 + gap;
            im = nkimg(c->k2, 2 * c->kw, 2 * c->kh); nk_draw_image(cv, nk_rect(x, base - 2 * c->kh, (float)(2 * c->kw), (float)(2 * c->kh)), &im, nk_rgb(255, 255, 255));
            nk_draw_text(cv, nk_rect(b.x + 8, base + 3, 60, 18), "1x", 2, f, nk_rgb(40, 42, 50), DIM);
            nk_draw_text(cv, nk_rect(b.x + 8 + 16 + gap + OV.kmw + 16, base + 3, 60, 18), "2x", 2, f, nk_rgb(40, 42, 50), DIM);
            if (c->bad) nk_stroke_rect(cv, nk_rect(b.x + 1, b.y + 1, b.w - 2, b.h - 2), 0, 2, GOLD);     /* the set check's mark */
            if (nk_input_is_mouse_hovering_rect(&ctx->input, b)) {
                if (c->bad) snprintf(lab, sizeof lab, "%03d: %s", c->item, c->why);
                else snprintf(lab, sizeof lab, "%03d %s: the original, then the kept one (%d x %d); 1x, then 2x", c->item, S.name[c->item], c->kw, c->kh);
                nk_ext_tooltip(ctx, lab); }
        }
        nk_group_end(ctx);
    }
    nk_end(ctx);
}
