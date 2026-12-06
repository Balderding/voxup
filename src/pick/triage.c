/* pick/triage.c: T, the triage sheet (Settings > Extras, 2026-12-04). One page over the window, a sibling of the
   kept-set page (overview.c): one row per item the Find box lets through, each with its original, its kept sprite (if
   any) and the best guesses of its newest round: up to 4 shots, by S's guess (score_parts), read from the -32.png
   sprites on disk (nothing shrunk again), with a tag (new / kept / queued) and its number of rounds.
   Up / Down (PgUp / PgDn, Home / End): the item; Left / Right: the picture; Enter keeps it through the normal Keep (the
   same files and records; Ctrl+Z undoes it); Q queues the item; Esc or T closes the page.
   Only the rows on screen hold pictures: a row that scrolls off gives its bitmaps back, so a 512-item set never runs
   out of GDI objects. Both faces: the rows, keys and pictures are here; the Nuklear face draws the page in
   triage_frame below, the GUICy face in gyf_triage (pick/gy_frame.c), which joins a row's pictures into one bitmap (gy). */
#define TR_C 4                     /* the best guesses shown per row */
#define TR_ROWH 92
typedef struct { char mid[24]; unsigned seed; int guess; } TrCand;
typedef struct { int item, got, nround, nshot, ncand; TrCand c[TR_C]; HBITMAP bo, bk, bc[TR_C], gy; int kw, kh, pics; } TrRow;
static struct { int open, n, row, col, top, vis, logged_top, logged_n; float ui; TrRow r[512]; } TR;
static int TR_BMS;                 /* bitmaps the sheet holds now */

static int tr_is_open(void) { return TR.open; }
static void tr_unpics(TrRow *r) {
    int j;
    if (r->bo) { DeleteObject(r->bo); TR_BMS--; } if (r->bk) { DeleteObject(r->bk); TR_BMS--; }
    for (j = 0; j < TR_C; j++) if (r->bc[j]) { DeleteObject(r->bc[j]); TR_BMS--; }
    if (r->gy) { DeleteObject(r->gy); TR_BMS--; }      /* the GUICy face's joined row (its copy in GUICy goes when a new bitmap takes the handle) */
    r->bo = r->bk = r->gy = NULL; memset(r->bc, 0, sizeof r->bc); r->pics = 0;
}
/* the shape a shot is measured against: the original 16, or for a shot drawn from the upright picture that picture
   (32 x 32: the hand-made one, else the one made here), as S does for the shown item */
static int tr_upright(int k, unsigned char *up) {
    char p[MAX_PATH]; int i, w, h, ok = 0; unsigned char *d;
    for (i = 0; i <= N_UPRIGHT && !ok; i++) {
        if (i < N_UPRIGHT) snprintf(p, sizeof p, "%s\\%03d.png", P_UPRIGHT[i], k); else { itemdir(k, p, sizeof p); strcat(p, "\\upright.png"); }
        if (!exists(p) || !(d = load_rgba(p, &w, &h))) continue;
        if (w == 32 && h == 32) { memcpy(up, d, 32 * 32 * 4); ok = 1; }
        stbi_image_free(d);
    }
    return ok;
}
/* the row's rounds and best guesses (read once; no bitmaps): the newest round's shots that are not thrown out */
static void tr_info(TrRow *r) {
    char p[MAX_PATH], *t, *l, *rj = NULL, *rf; unsigned char orig[16 * 16 * 4], up[32 * 32 * 4]; int w, h, maxrd = -1, has_up = -1; unsigned char *d;
    if (r->got) return;
    r->got = 1; r->nround = r->nshot = r->ncand = 0;
    memset(orig, 0, sizeof orig);
    snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, r->item);
    if ((d = load_rgba(p, &w, &h))) { if (w == 16 && h == 16) memcpy(orig, d, sizeof orig); stbi_image_free(d); }
    itemdir(r->item, p, sizeof p); strcat(p, "\\rejected.txt");
    if ((rf = read_all(p, NULL))) { size_t n = strlen(rf); rj = xmalloc(n + 3); rj[0] = '\n'; memcpy(rj + 1, rf, n); rj[n + 1] = '\n'; rj[n + 2] = 0; free(rf);
                                  for (rf = rj; *rf; rf++) if (*rf == '\r') *rf = '\n'; }
    itemdir(r->item, p, sizeof p); strcat(p, "\\rounds.txt");
    if (!(t = read_all(p, NULL))) { free(rj); return; }
    {   char *t2 = _strdup(t);       /* first: the newest round with a sprite on disk (choose() shows the same one) */
        for (l = t2 ? strtok(t2, "\r\n") : NULL; l; l = strtok(NULL, "\r\n")) {
            int rd; char m[24]; unsigned seed; Shot s;
            if (sscanf(l, "%d %23s %u", &rd, m, &seed) < 3 || rd < 0 || rd >= MAXR || rd <= maxrd) continue;
            if ((rj && rejected_now(rj, m, seed)) || find_model(m) < 0) continue;
            memset(&s, 0, sizeof s); s.model = find_model(m); s.seed = seed; shotpath(r->item, &s, 1, p, sizeof p);
            if (exists(p)) maxrd = rd;
        }
        free(t2); }
    r->nround = maxrd + 1;
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        int rd, mi, fit, col, lp, g, j; char m[24], src[16] = ""; unsigned seed; Shot s; const unsigned char *ref = orig; int rs = 16;
        if (sscanf(l, "%d %23s %u %15s", &rd, m, &seed, src) < 3 || rd != maxrd) continue;
        if ((rj && rejected_now(rj, m, seed)) || (mi = find_model(m)) < 0) continue;
        memset(&s, 0, sizeof s); s.model = mi; s.seed = seed; shotpath(r->item, &s, 1, p, sizeof p);
        if (!(d = load_rgba(p, &w, &h))) continue;
        if (w != 32 || h != 32) { stbi_image_free(d); continue; }
        if (!strcmp(src, "upright")) { if (has_up < 0) has_up = tr_upright(r->item, up); if (has_up) { ref = up; rs = 32; } }
        score_parts_pal(d, 32, 32, ref, rs, orig, &fit, &col, &lp); g = 2 * fit - col - lp;     /* S's guess (actions.c shot_guess) */
        stbi_image_free(d); r->nshot++;
        for (j = r->ncand; j > 0 && r->c[j - 1].guess < g; j--) if (j < TR_C) r->c[j] = r->c[j - 1];    /* even guesses: drawn order */
        if (j < TR_C) { snprintf(r->c[j].mid, sizeof r->c[j].mid, "%s", m); r->c[j].seed = seed; r->c[j].guess = g; if (r->ncand < TR_C) r->ncand++; }
    }
    free(t); free(rj);
}
static void tr_pics(TrRow *r) {      /* the row's pictures, made when it comes on screen */
    char p[MAX_PATH]; int w, h, j; unsigned char *d;
    if (r->pics) return;
    tr_info(r); r->pics = 1;
    snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, r->item);
    if ((d = load_rgba(p, &w, &h))) { if (w == 16 && h == 16 && (r->bo = mkbmp(d, 16, 16, 4, 0))) TR_BMS++; stbi_image_free(d); }
    r->kw = r->kh = 0;
    if (S.kept[r->item] && ov_kept_path(r->item, p, sizeof p) && (d = load_rgba(p, &w, &h))) {
        int m = w > h ? w : h, z = m > 0 ? 64 / m : 0;
        if (z >= 1 && (r->bk = mkbmp(d, w, h, z, 0))) { TR_BMS++; r->kw = w * z; r->kh = h * z; }
        stbi_image_free(d);
    }
    for (j = 0; j < r->ncand; j++) {
        Shot s; int mi = find_model(r->c[j].mid); if (mi < 0) continue;
        memset(&s, 0, sizeof s); s.model = mi; s.seed = r->c[j].seed; shotpath(r->item, &s, 1, p, sizeof p);
        if ((d = load_rgba(p, &w, &h))) { if (w == 32 && h == 32 && (r->bc[j] = mkbmp(d, 32, 32, 2, 0))) TR_BMS++; stbi_image_free(d); }
    }
}
static void tr_close(void) {
    int i;
    for (i = 0; i < TR.n; i++) tr_unpics(&TR.r[i]);
    TR.open = 0; TR.n = 0;
}
static void tr_go(int row) {
    if (row < 0) row = 0;
    if (row >= TR.n) row = TR.n - 1;
    TR.row = row; tr_info(&TR.r[row]);
    if (TR.col >= TR.r[row].ncand) TR.col = TR.r[row].ncand > 0 ? TR.r[row].ncand - 1 : 0;
}
static void tr_open(void) {
    int i;
    tr_close(); TR.row = 0;
    for (i = 0; i < S.nlist; i++) if (item_fits(S.list[i])) {
        TrRow *r = &TR.r[TR.n]; memset(r, 0, sizeof *r); r->item = S.list[i];
        if (r->item == S.item) TR.row = TR.n;
        TR.n++;
    }
    if (!TR.n) { status("No item fits \"%s\": the triage sheet has nothing to show.", S.find); return; }
    TR.open = 1; TR.col = 0; TR.top = 0; TR.logged_top = -1; TR.ui = S.ui; S.blink = 0;
    tr_go(TR.row);
    vlog(VLOG_INFO, "triage", "open: %d rows%s%s%s", TR.n, S.find[0] ? " (Find \"" : "", S.find, S.find[0] ? "\")" : "");
    status("Triage sheet: Up / Down an item, Left / Right a picture, Enter keeps it, Q queues the item, Esc closes.");
}
/* Enter: the chosen best guess kept through Keep itself (the item is chosen in the window first, as a click would) */
static void tr_keep(void) {
    TrRow *r = &TR.r[TR.row]; const TrCand *c; int pos, rd, k = -1, m, n0;
    tr_info(r);
    if (TR.col >= r->ncand) { status("%03d has no picture to keep yet: close the sheet (Esc) and draw a round (Space).", r->item); return; }
    if (S.busy) { status("A round is drawing: keep when it is done (or Esc in the window to stop it)."); return; }
    c = &r->c[TR.col];
    for (pos = 0; pos < S.nlist && S.list[pos] != r->item; pos++) ;
    if (pos == S.nlist || (m = find_model(c->mid)) < 0) return;
    if (S.item != r->item) choose(pos);
    for (rd = S.nr - 1; rd >= 0 && k < 0; rd--) { int j; for (j = 0; j < S.r[rd].n; j++) if (S.r[rd].s[j].model == m && S.r[rd].s[j].seed == c->seed && !S.r[rd].s[j].hid) { k = j; break; } if (k >= 0) break; }
    if (k < 0) { status("That picture of %03d is not in its rounds any more.", r->item); return; }
    if (S.cur != rd) { S.cur = rd; kick_reshape(); }
    S.sel = k; S.pv_for = -1; S.cmp_for = -1; n0 = S.nkeeps;
    keep();
    if (S.nkeeps != n0) {
        vlog(VLOG_INFO, "triage", "Enter: %03d %s seed %u kept (round %d, picture %d, best guess %d of %d)", r->item, c->mid, c->seed, rd + 1, k + 1, TR.col + 1, r->ncand);
        tr_unpics(r);      /* its kept sprite is new */
    }
}
static int tr_key(int vk, int mods) {
    TrRow *r;
    if (!TR.n) { tr_close(); return 1; }
    if (vk == 'Z' && mods == KM_CTRL) { if (!S.busy) { undo_any(); tr_unpics(&TR.r[TR.row]); } return 1; }   /* Ctrl+Z: as in the window */
    if (mods) return 1;
    r = &TR.r[TR.row];
    switch (vk) {
    case VK_UP: tr_go(TR.row - 1); break;
    case VK_DOWN: tr_go(TR.row + 1); break;
    case VK_PRIOR: tr_go(TR.row - (TR.vis > 1 ? TR.vis : 1)); break;
    case VK_NEXT: tr_go(TR.row + (TR.vis > 1 ? TR.vis : 1)); break;
    case VK_HOME: tr_go(0); break;
    case VK_END: tr_go(TR.n - 1); break;
    case VK_LEFT: if (TR.col > 0) TR.col--; break;
    case VK_RIGHT: if (TR.col + 1 < r->ncand) TR.col++; break;
    case VK_RETURN: tr_keep(); break;
    case 'Q': queue_toggle(r->item); vlog(VLOG_INFO, "triage", "Q: %03d %s the queue", r->item, queued(r->item) ? "on" : "off"); break;
    case VK_ESCAPE: case 'T': tr_close(); break;
    default: break;
    }
    return 1;
}
/* the rows on screen for vis rows of room (both faces): TR.top follows the chosen row; the rows off screen give their
   bitmaps back; returns the end (one past the last row shown) */
static int tr_view(int vis) {
    int i, end;
    if (TR.ui != S.ui) { for (i = 0; i < TR.n; i++) tr_unpics(&TR.r[i]); TR.ui = S.ui; }     /* another monitor scale: made again */
    TR.vis = vis < 1 ? 1 : vis;
    if (TR.row < TR.top) TR.top = TR.row;
    if (TR.row >= TR.top + TR.vis) TR.top = TR.row - TR.vis + 1;
    if (TR.top > TR.n - TR.vis) TR.top = TR.n - TR.vis > 0 ? TR.n - TR.vis : 0;
    end = TR.top + TR.vis < TR.n ? TR.top + TR.vis : TR.n;
    for (i = 0; i < TR.n; i++) if (TR.r[i].pics && (i < TR.top || i >= end)) tr_unpics(&TR.r[i]);     /* off screen: bitmaps given back */
    return end;
}
static void tr_wheel(int d) {      /* the mouse wheel: d -1 up a row, 1 down; the chosen row stays on screen */
    TR.top += d; if (TR.top < 0) TR.top = 0;
    if (TR.row < TR.top) tr_go(TR.top); if (TR.row >= TR.top + TR.vis) tr_go(TR.top + TR.vis - 1);
}
static void tr_log_rows(int end) {      /* the rows on screen and the pictures held, logged when they change */
    if (TR.logged_top != TR.top || TR.logged_n != end - TR.top) {
        TR.logged_top = TR.top; TR.logged_n = end - TR.top;
        vlog(VLOG_INFO, "triage", "rows %d-%d of %d on screen: %d pictures held (at most %d), %lu GDI objects in voxup", TR.top + 1, end, TR.n, TR_BMS, (end - TR.top) * (2 + TR_C),
             (unsigned long)GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    }
}
static int triage_frame(struct nk_context *ctx, int W, int H) {
    char lab[700]; int i, j, end; const struct nk_user_font *f = ctx->style.font;
    S.typing = 0;
    nk_ext_frame(GetTickCount());
    if (!nk_begin(ctx, "voxup", nk_rect(0, 0, (float)W, (float)H), NK_WINDOW_NO_SCROLLBAR)) { nk_end(ctx); return 0; }
    {   static const int TW[] = { 0, 130 }; nk_ext_row(ctx, 30, 2, TW);
        snprintf(lab, sizeof lab, "Triage (%s): %d item%s%s%s%s", INBOX_ON ? "the inbox" : "the game's set", TR.n, TR.n == 1 ? "" : "s", S.find[0] ? " that fit \"" : "", S.find, S.find[0] ? "\"" : "");
        nk_label_colored(ctx, lab, NK_TEXT_LEFT, GOLD);
        if (button(ctx, "Close (Esc)", 1, 1)) { tr_close(); nk_end(ctx); return 0; } }
    nk_ext_wrap_label(ctx, "Up / Down: item   Left / Right: picture   Enter: keep it (Ctrl+Z undoes)   Q: queue the item   Esc or T: close. Best guesses: the newest round's best 4 by S's guess.", DIM, W - 40);
    end = tr_view((H - 130) / (TR_ROWH + 4));
    for (i = TR.top; i < end; i++) {
        TrRow *r = &TR.r[i]; struct nk_rect b; struct nk_command_buffer *cv; struct nk_image im; float x0, py; char nm[64], tag[96]; int len, sel = i == TR.row;
        struct nk_color cell = nk_rgb(40, 42, 50), tc;
        nk_layout_row_dynamic(ctx, TR_ROWH, 1);
        if (nk_widget(&b, ctx) == NK_WIDGET_INVALID) continue;
        tr_pics(r);
        cv = nk_window_get_canvas(ctx);
        nk_fill_rect(cv, b, 0, cell);
        if (sel) nk_stroke_rect(cv, nk_rect(b.x + 1, b.y + 1, b.w - 2, b.h - 2), 0, 1, BLUE2);
        snprintf(nm, sizeof nm, "%03d %s", r->item, S.name[r->item]); len = (int)strlen(nm);
        while (len > 1 && f->width(f->userdata, f->height, nm, len) > 180) nm[--len] = 0;
        nk_draw_text(cv, nk_rect(b.x + 8, b.y + 8, 184, 18), nm, len, f, cell, nk_rgb(215, 215, 220));
        snprintf(tag, sizeof tag, "%s%s", S.kept[r->item] ? "kept" : "new", queued(r->item) ? ", queued" : "");
        tc = queued(r->item) ? BLUET : S.kept[r->item] ? GOLD : DIM;
        nk_draw_text(cv, nk_rect(b.x + 8, b.y + 30, 184, 18), tag, (int)strlen(tag), f, cell, tc);
        if (r->nround) snprintf(tag, sizeof tag, "%d round%s", r->nround, r->nround == 1 ? "" : "s"); else snprintf(tag, sizeof tag, "no rounds yet");
        nk_draw_text(cv, nk_rect(b.x + 8, b.y + 52, 184, 18), tag, (int)strlen(tag), f, cell, DIM);
        x0 = b.x + 200; py = b.y + 22;
        nk_draw_text(cv, nk_rect(x0, b.y + 3, 70, 18), "original", 8, f, cell, DIM);
        if (r->bo) { im = nkimg(r->bo, 64, 64); nk_draw_image(cv, nk_rect(x0, py, 64, 64), &im, nk_rgb(255, 255, 255)); }
        nk_draw_text(cv, nk_rect(x0 + 80, b.y + 3, 70, 18), "kept", 4, f, cell, DIM);
        if (r->bk) { im = nkimg(r->bk, r->kw, r->kh); nk_draw_image(cv, nk_rect(x0 + 80 + (64 - r->kw) / 2, py + 64 - r->kh, (float)r->kw, (float)r->kh), &im, nk_rgb(255, 255, 255)); }
        else nk_draw_text(cv, nk_rect(x0 + 80, py + 24, 70, 18), "(none)", 6, f, cell, DIM);
        if (r->ncand) snprintf(tag, sizeof tag, "best guesses (%d of %d)", r->ncand, r->nshot); else snprintf(tag, sizeof tag, "best guesses: none drawn yet");
        nk_draw_text(cv, nk_rect(x0 + 170, b.y + 3, 300, 18), tag, (int)strlen(tag), f, cell, DIM);
        for (j = 0; j < r->ncand; j++) {
            struct nk_rect cr = nk_rect(x0 + 170 + j * 76.0f, py, 64, 64);
            if (r->bc[j]) { im = nkimg(r->bc[j], 64, 64); nk_draw_image(cv, cr, &im, nk_rgb(255, 255, 255)); }
            if (sel && j == TR.col) nk_stroke_rect(cv, nk_rect(cr.x - 3, cr.y - 3, cr.w + 6, cr.h + 6), 0, 2, BLUE2);
            if (nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, cr, nk_true)) { TR.row = i; TR.col = j; }
            if (nk_input_is_mouse_hovering_rect(&ctx->input, cr)) { snprintf(lab, sizeof lab, "%03d: %s seed %u, guess %d (Enter keeps it)", r->item, r->c[j].mid, r->c[j].seed, r->c[j].guess); nk_ext_tooltip(ctx, lab); }
        }
        if (nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, b, nk_true) && TR.row != i) tr_go(i);
    }
    if (ctx->input.mouse.scroll_delta.y != 0) tr_wheel(ctx->input.mouse.scroll_delta.y > 0 ? -1 : 1);
    nk_layout_row_dynamic(ctx, 22, 1);
    {   char st[600]; EnterCriticalSection(&S.cs); snprintf(st, sizeof st, "%s", S.status); LeaveCriticalSection(&S.cs);
        snprintf(lab, sizeof lab, "Rows %d-%d of %d.  %s", TR.top + 1, end, TR.n, st); nk_label_colored(ctx, lab, NK_TEXT_LEFT, DIM); }
    tr_log_rows(end);
    nk_end(ctx);
    return 0;
}
