/* pick/settings_ui.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- the window */
/* every text colour at least 4.5 : 1 against the ground it is drawn on (WCAG 2; --contrast in the self-test lists them).
   BLUE2 is for lines and frames only; BLUET is blue for text. No red, no teal anywhere (blue at the user's word, 2026-12-03). */
static const struct nk_color BLUE = { 46, 92, 170, 255 }, BLUE2 = { 90, 150, 230, 255 }, BLUEH = { 36, 74, 140, 255 }, BLUET = { 130, 180, 240, 255 },
                             GOLD = { 230, 200, 110, 255 }, DIM = { 165, 165, 175, 255 };
static const struct nk_color MODEL_COL[6] = { { 235, 165, 215, 255 }, { 150, 190, 230, 255 }, { 230, 200, 110, 255 }, { 150, 215, 140, 255 }, { 190, 170, 235, 255 }, { 220, 220, 225, 255 } };
static double lum(struct nk_color c) {
    double v[3]; int i; v[0] = c.r / 255.0; v[1] = c.g / 255.0; v[2] = c.b / 255.0;
    for (i = 0; i < 3; i++) v[i] = v[i] <= 0.03928 ? v[i] / 12.92 : pow((v[i] + 0.055) / 1.055, 2.4);
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
}
static double contrast(struct nk_color a, struct nk_color b) { double x = lum(a), y = lum(b); return x > y ? (x + 0.05) / (y + 0.05) : (y + 0.05) / (x + 0.05); }
/* the self-test's --contrast: each text colour against each ground it is used on; the number below 4.5 : 1 */
static int contrast_report(struct nk_context *ctx) {
    struct { const char *what; struct nk_color fg, bg; } P[32]; int n = 0, i, low = 0;
    struct nk_color win = ctx->style.window.fixed_background.data.color, btn = ctx->style.button.normal.data.color, cell = { 40, 42, 50, 255 };
#define PAIR(w, f, b) do { P[n].what = w; P[n].fg = f; P[n].bg = b; n++; } while (0)
    PAIR("text / window", ctx->style.text.color, win); PAIR("button text / button", ctx->style.button.text_normal, btn);
    PAIR("GOLD / window", GOLD, win); PAIR("DIM / window", DIM, win); PAIR("DIM / button", DIM, btn); PAIR("DIM / cell", DIM, cell);
    PAIR("BLUET / window", BLUET, win); PAIR("BLUET / cell", BLUET, cell); PAIR("GOLD / cell", GOLD, cell);
    PAIR("white / main button", nk_rgb(255, 255, 255), BLUE); PAIR("white / main button hovered", nk_rgb(255, 255, 255), BLUEH);
    PAIR("light grey / window", nk_rgb(215, 215, 220), win);
    PAIR("BLUET / guess rank (S)", BLUET, nk_rgb(30, 32, 38)); PAIR("DIM / gone pin (P)", DIM, nk_rgb(36, 38, 44));
    PAIR("light grey / triage row (T)", nk_rgb(215, 215, 220), cell);
    for (i = 0; i < 6; i++) PAIR("a model's colour / window", MODEL_COL[i], win);
#undef PAIR
    for (i = 0; i < n; i++) { double c = contrast(P[i].fg, P[i].bg); low += c < 4.5;
        vlog(c < 4.5 ? VLOG_WARN : VLOG_INFO, "contrast", "%-28s %d,%d,%d on %d,%d,%d: %.1f : 1%s", P[i].what, P[i].fg.r, P[i].fg.g, P[i].fg.b, P[i].bg.r, P[i].bg.g, P[i].bg.b, c, c < 4.5 ? "  BELOW 4.5" : ""); }
    vlog(VLOG_INFO, "contrast", "%d pairs, %d below 4.5 : 1", n, low);
    return low;
}
static int button(struct nk_context *ctx, const char *label, int main, int enabled) {
    int r;
    if (!enabled) nk_widget_disable_begin(ctx);
    if (main && enabled) {
        nk_style_push_style_item(ctx, &ctx->style.button.normal, nk_style_item_color(BLUE));
        nk_style_push_style_item(ctx, &ctx->style.button.hover, nk_style_item_color(BLUEH));
        nk_style_push_color(ctx, &ctx->style.button.text_normal, nk_rgb(255, 255, 255));
    }
    r = nk_button_label(ctx, label);
    if (main && enabled) { nk_style_pop_style_item(ctx); nk_style_pop_style_item(ctx); nk_style_pop_color(ctx); }
    if (!enabled) nk_widget_disable_end(ctx);
    return r && enabled;
}
/* the drawing's box-average at the window's scale (review 4, P3-7), from RGB d of w x h */
static HBITMAP pv_drawing(const unsigned char *d, int w, int h) {
    int o = (int)(192 * (S.ui > 0 ? S.ui : 1.0f) + 0.5f), c, x, y; unsigned char *sm = xmalloc((size_t)o * o * 3); HBITMAP b;
    for (y = 0; y < o; y++) for (x = 0; x < o; x++) for (c = 0; c < 3; c++) {
        int x0 = x * w / o, x1 = (x + 1) * w / o, y0 = y * h / o, y1 = (y + 1) * h / o, u, v; long s = 0, k = 0;
        for (v = y0; v < y1; v++) for (u = x0; u < x1; u++) { s += d[((size_t)v * w + u) * 3 + c]; k++; }
        sm[((size_t)y * o + x) * 3 + c] = (unsigned char)(k ? s / k : 0);
    }
    b = mkbmp(sm, o, o, 0, 1); free(sm);
    return b;
}
/* the chosen shot's two pictures: its sprite (pv_small, made again whenever its sprite is) and its drawing (pv_draw).
   The drawing is made again only for another shot (or after pv_for = -1), another file, another scale, or when it
   was missing; a settings change leaves it as it is (w5c: it was read from disk and averaged on every change) */
static void preview(int r, int i) {
    static char dpath[MAX_PATH]; static float dui;
    char p[MAX_PATH]; int w, h, n, same; unsigned char *d;
    if (S.pv_for == r * 100 + i && S.pv_gen == S.r[r].s[i].gen) return;
    shotpath(S.item, &S.r[r].s[i], 0, p, sizeof p);
    same = S.pv_for == r * 100 + i && S.pv_draw && dui == S.ui && !strcmp(dpath, p);
    if (S.pv_draw && !same) DeleteObject(S.pv_draw); if (S.pv_small) DeleteObject(S.pv_small);
    if (!same) S.pv_draw = NULL; S.pv_small = NULL; S.pv_for = r * 100 + i; S.pv_gen = S.r[r].s[i].gen;
    { Shot *s = &S.r[r].s[i]; EnterCriticalSection(&S.cs);
      if (s->res) { int z = 192 / (s->rw > s->rh ? s->rw : s->rh); static unsigned char fl[128 * 128];
        S.pv_nflags = 0;
        if (S.show_flags && s->rw <= 128 && s->rh <= 128) { S.pv_nflags = pixel_flags(s->res, s->rw, s->rh, fl); MK_FLAGS = fl; }
        S.pv_small = mkbmp(s->res, s->rw, s->rh, z < 1 ? 1 : z, 0); MK_FLAGS = NULL; S.pv_w = s->rw * (z < 1 ? 1 : z); S.pv_h = s->rh * (z < 1 ? 1 : z); }
      LeaveCriticalSection(&S.cs); }
    if (same) return;
    snprintf(dpath, sizeof dpath, "%s", p); dui = S.ui;
    {   Shot *s = &S.r[r].s[i];       /* the drawing in memory (the same bytes as its file), under cs: the reshaper frees drawings */
        EnterCriticalSection(&S.cs);
        if (s->drw) S.pv_draw = pv_drawing(s->drw, s->dw, s->dh);
        LeaveCriticalSection(&S.cs);
        if (S.pv_draw) return; }
    InterlockedIncrement(&BN_DRWLOAD);
    if ((d = stbi_load(p, &w, &h, &n, 3))) { S.pv_draw = pv_drawing(d, w, h); stbi_image_free(d); }
}
/* ---------------------------------------------------------------- the shrink settings (shrink.h), in pipeline order */
static void s_head(struct nk_context *ctx, const char *t) { nk_layout_row_dynamic(ctx, 22, 1); nk_label_colored(ctx, t, NK_TEXT_LEFT, GOLD); }
/* a Settings section: its title folds it open or shut (kept in pick.ini folds=); the basic ones start open (B3) */
#define FOLDS_DEFAULT (~((1u << 0) | (1u << 4) | (1u << 7)))     /* Size, Colours, Outline open */
static int s_section(struct nk_context *ctx, const char *t, int i) {
    char l[80]; int open = !(S.folds & (1u << i)); struct nk_rect b;
    snprintf(l, sizeof l, "%s %s", open ? "-" : "+", t);
    nk_layout_row_dynamic(ctx, 22, 1); b = nk_widget_bounds(ctx);
    nk_label_colored(ctx, l, NK_TEXT_LEFT, GOLD);
    if (nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, b, nk_true)) S.folds ^= 1u << i;
    if (nk_input_is_mouse_hovering_rect(&ctx->input, b)) nk_ext_tooltip(ctx, open ? "Click: fold this away" : "Click: show these settings");
    return open;
}
static void s_combo(struct nk_context *ctx, const char *label, const char *const *items, int n, int *v) {
    static const int TW[] = { 108, 0 }; nk_ext_row(ctx, 24, 2, TW); nk_label(ctx, label, NK_TEXT_LEFT);
    *v = nk_combo(ctx, items, n, *v < 0 || *v >= n ? 0 : *v, 22, nk_vec2(220, 22.0f * n + 16));
}
static void s_int(struct nk_context *ctx, const char *label, int *v, int lo, int hi, int step) {
    char nm[64]; snprintf(nm, sizeof nm, "#%s:", label);      /* the name shown once, inside the box */
    nk_layout_row_dynamic(ctx, 24, 1); nk_property_int(ctx, nm, lo, v, hi, step, (float)step);
}
static void s_check(struct nk_context *ctx, const char *label, int *v) {     /* Off / On, plainly */
    static const char *const OO[] = { "Off", "On" }; int b = *v != 0;
    static const int TW[] = { 0, 66 }; struct nk_rect lb; nk_ext_row(ctx, 24, 2, TW); lb = nk_widget_bounds(ctx); nk_label(ctx, label, NK_TEXT_LEFT);
    if (nk_input_is_mouse_hovering_rect(&ctx->input, lb)) nk_ext_tooltip(ctx, label);      /* cut short in a narrow panel: in full here */
    b = nk_combo(ctx, OO, 2, b, 22, nk_vec2(80, 64)); *v = b;
}
static void s_note(struct nk_context *ctx, const char *t) { nk_ext_wrap_label(ctx, t, DIM, S.inr); }
static void settings(int save);
/* Settings > Extras: each new helper on or off (on at first; pick.ini says only the ones turned off). Off, its key only
   says so on the status line */
static void tr_close(void);      /* pick/triage.c */
static void extras_set(int sort_on, int pins_on, int report_on, int triage_on) {
    if (sort_on == !S.x_sort_off && pins_on == !S.x_pins_off && report_on == !S.x_report_off && triage_on == !S.x_triage_off) return;
    S.x_sort_off = !sort_on; S.x_pins_off = !pins_on; S.x_report_off = !report_on; S.x_triage_off = !triage_on;
    if (S.x_sort_off) S.sorted = 0;
    if (S.x_triage_off) tr_close();
    settings(1);
}
static void extras_rows(struct nk_context *ctx) {
    int so = !S.x_sort_off, po = !S.x_pins_off, ro = !S.x_report_off, to = !S.x_triage_off;
    s_check(ctx, "Best-guess order (S)", &so);
    s_check(ctx, "Pins (P)", &po);
    s_check(ctx, "Set report (H)", &ro);
    s_check(ctx, "Triage sheet (T)", &to);
    extras_set(so, po, ro, to);
    s_note(ctx, "S sorts the pictures by a guess (shape, colours, lone pixels). P pins the chosen one in a strip in the Chosen panel (up to 8, kept per item).");
    s_note(ctx, "H writes report.html (each kept sprite with its original and drawing) and opens it. T: one row per item with its best guesses; Enter keeps one.");
}
static void settings_panel(struct nk_context *ctx) {
    static const char *const SIZE[] = { "16 x 16", "32 x 32", "Any size (type it)" }, *const FIT[] = { "The original's box", "The whole sprite", "Stretched to fill" };
    static const char *const SMOOTH[] = { "None", "Median 3 x 3", "Bilateral (keeps edges)" };
    static const char *const DIST[] = { "RGB", "Lab (as seen)", "Weighted RGB" }, *const DITH[] = { "None", "Floyd-Steinberg", "Atkinson", "Ordered (Bayer 4x4)" };
    static const char *const LINE[] = { "Take it off", "Leave it" }, *const OUTL[] = { "None", "Black", "Black, corners too", "Selective (darker shade)", "Auto (as the original)", "Selective, the original's colours" };
    static const char *const EDGE[] = { "Rough (as shrunk)", "Smooth (whole pixels)" };
    ShrinkOpt *o = &S.opt; int line = o->peel > 0 ? 0 : 1;
    char d[600];
    {   /* this item's own settings; the settings saved as a preset (a button over the pictures) */
        int own = S.own_opt; nk_flags ef;
        s_check(ctx, "These settings for this item only", &own);
        if (own != S.own_opt) item_opt_toggle();
        { static const int TW[] = { 0, 116 }; nk_ext_row(ctx, 24, 2, TW); }
        ef = nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD | NK_EDIT_SIG_ENTER, S.newpreset, sizeof S.newpreset, nk_filter_default);
        if (ef & NK_EDIT_ACTIVE) S.find_typing = 1;
        if (button(ctx, "Save as preset", 0, S.newpreset[0] != 0) || ((ef & NK_EDIT_COMMITED) && S.newpreset[0])) { save_preset(S.newpreset); S.newpreset[0] = 0; nk_edit_unfocus(ctx); }
    }
    if (s_section(ctx, "Size", 0)) {
    s_combo(ctx, "Sprite size", SIZE, 3, &o->size);
    if (o->size == SZ_CUSTOM) { s_int(ctx, "Width", &o->cw, 1, 128, 1); s_int(ctx, "Height", &o->ch, 1, 128, 1);
        if (o->cw > 32 || o->ch > 32) s_note(ctx, "Over 32 x 32 the game cannot take it: Keep saves it in out\\pick\\export."); }
    s_combo(ctx, "Fit", FIT, 3, &o->fit);
    s_int(ctx, "Margin", &o->margin, 0, 8, 1);
    }
    if (s_section(ctx, "Cutting out the background", 1)) {
    s_int(ctx, "Colour distance", &o->bg_dist, 10, 250, 5);
    s_check(ctx, "Plain magenta is background", &o->magenta);
    s_int(ctx, "Cover kept (of 255)", &o->alpha_cut, 1, 254, 4);
    s_check(ctx, "Flood from the border", &o->flood);
    if (o->flood) s_note(ctx, "Pink fringe and the model's shadow go too; holes inside stay.");
    }
    if (s_section(ctx, "Before shrinking", 2)) {
    s_int(ctx, "Contrast", &o->contrast, -100, 100, 5);
    s_int(ctx, "Brightness", &o->brightness, -100, 100, 5);
    s_int(ctx, "Saturation", &o->saturation, -100, 100, 5);
    s_combo(ctx, "Smoothing", SMOOTH, 3, &o->smooth);
    s_int(ctx, "Sharpen %", &o->sharpen, 0, 300, 10);
    }
    if (s_section(ctx, "Shrinking", 3)) {
    if (o->method == M_GRID) { s_head(ctx, "Method: Grid snap (under More methods)"); }
    else s_combo(ctx, "Method", METHOD_NAMES, M_COUNT - 1, &o->method);      /* Grid snap: under More methods */
    if (o->method == M_DPID) { s_int(ctx, "Detail (x100)", &o->dpid_lambda, 0, 300, 10); s_note(ctx, "DPID, Weber et al. 2016: pixels that stand out count more."); }
    if (o->method == M_SAID) { s_int(ctx, "Sharpen (x100)", &o->said_gamma, 0, 400, 10); s_int(ctx, "Edge texture", &o->said_alpha, 0, 200, 5); s_int(ctx, "Texture", &o->said_beta, 0, 200, 5);
        s_note(ctx, "SAID, Arjun et al. 2025: sharper along edges, texture kept."); }
    if (o->method == M_SUPERPIXEL) { s_int(ctx, "Compactness", &o->sp_m, 1, 100, 1); s_int(ctx, "Passes", &o->sp_iter, 1, 30, 1); s_note(ctx, "Superpixels, Gerstner et al. 2012 (pixelated image abstraction)."); }
    if (o->method == M_MAJORITY) s_note(ctx, "Each pixel the commonest colour of its area.");
    if (o->method == M_TWOSTEP) s_note(ctx, "Lanczos to 4 times the size, then the commonest colour twice: 4x to 2x to 1x.");
    if (o->method == M_GRID) {      /* the chosen picture's grid, and how clearly (its own shrink's, not the last thread's) */
        double gx = 0, gy = 0; int st = -1; char t[260];
        EnterCriticalSection(&S.cs);
        if (S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n && S.r[S.cur].s[S.sel].gen == S.optgen) { const Shot *gs = &S.r[S.cur].s[S.sel]; gx = gs->gcx; gy = gs->gcy; st = gs->gstars; }
        LeaveCriticalSection(&S.cs);
        if (st > 0) snprintf(t, sizeof t, "Finds the model's own pixel grid (this picture: cells %.1f x %.1f px, fit %s), each cell its commonest colour, then into the sprite.", gx, gy, st == 3 ? "clear" : st == 2 ? "good" : "weak");
        else if (st == 0) snprintf(t, sizeof t, "Finds the model's own pixel grid, each cell its commonest colour, then into the sprite. This picture: no clear grid, so Majority was used.");
        else snprintf(t, sizeof t, "Finds the model's own pixel grid, each cell its commonest colour, then into the sprite. Click a picture to see its grid.");
        s_note(ctx, t);
    }
    s_check(ctx, "In linear light", &o->linear);
    s_check(ctx, "Shape decided on its own", &o->silhouette);
    if (o->silhouette) s_note(ctx, "Half-covered pixels kept, and thin lines (covered more than both neighbours).");
    s_int(ctx, "Fill pinholes", &o->pinholes, 0, 3, 1);
    }
    if (s_section(ctx, "Colours", 4)) {
    if (o->colours >= C_KMEANS && o->colours != C_PALETTE) s_note(ctx, "Colours: found from the drawing (under More methods).");
    else {      /* the colour finders: under More methods; A palette: here (B8) */
        static const char *const CB[] = { "The original's", "Original's + shades", "The model's own", "Model's own, as drawn", "A palette (a file or a retro one)" };
        int ci = o->colours == C_PALETTE ? 4 : o->colours, c0 = ci;
        s_combo(ctx, "Colours", CB, 5, &ci);
        if (ci != c0) o->colours = ci == 4 ? C_PALETTE : ci;
    }
    if (o->colours == C_PALETTE) {
        s_combo(ctx, "Palette", PAL_NAMES, PAL_COUNT, &o->palid);
        if (o->palid == PAL_FILE) {
            static const int TW[] = { 0, 90 }; char lab[MAX_PATH + 20]; const char *b = strrchr(P_PALETTE, '\\');
            nk_ext_row(ctx, 24, 2, TW);
            snprintf(lab, sizeof lab, "%s", P_PALETTE[0] ? (b ? b + 1 : P_PALETTE) : "(no file yet)"); nk_label_colored(ctx, lab, NK_TEXT_LEFT, P_PALETTE[0] ? BLUET : DIM);
            if (button(ctx, "Choose...", !P_PALETTE[0], 1)) choose_palette();
            s_note(ctx, ".hex (Lospec), .gpl (GIMP), .txt (Paint.NET) or a .png of the colours.");
        } else if (o->palid == PAL_SET) s_note(ctx, "Every colour of the originals the Find box lets through: one palette for a set of items.");
    }
    if (o->colours != C_OWN && o->colours != C_ASDRAWN) {
        s_combo(ctx, "Nearest by", DIST, 3, &o->dist);
        s_combo(ctx, "Dithering", DITH, 4, &o->dither);
        if (o->dither) s_int(ctx, "Dither %", &o->dither_amt, 0, 100, 5);
        else s_check(ctx, "One colour per patch (vote)", &o->regions);
    }
    if (o->colours == C_OWN) s_int(ctx, "Pink snapped at", &o->pink, 0, 100, 5);
    s_int(ctx, "Black below", &o->black, 0, 128, 4);
    }
    if (s_section(ctx, "The model's black line", 5)) {
    s_combo(ctx, "Its line", LINE, 2, &line);
    if (line == 1) o->peel = 0; else { if (!o->peel) o->peel = 4; s_int(ctx, "Layers taken off", &o->peel, 1, 4, 1); }
    }
    if (s_section(ctx, "Clean-up", 6)) {
    s_check(ctx, "Lone pixels take their neighbours' colour", &o->orphans);
    s_check(ctx, "Doubled corners in lines off", &o->jaggies);
    s_check(ctx, "The original's small colours kept", &o->accents);
    }
    if (s_section(ctx, "Outline", 7)) {
    s_combo(ctx, "Outline", OUTL, 6, &o->outline);
    s_check(ctx, "Black bites into it filled", &o->notch);
    s_check(ctx, "2 x 2 black blocks broken", &o->blocks);
    if (o->outline != O_NONE) { s_int(ctx, "Thickness", &o->othick, 1, 4, 1);
        if (o->othick <= 1) s_check(ctx, "Always one pixel", &o->othin); }
    else s_combo(ctx, "Edge", EDGE, 2, &o->edge);
    }
    if (s_section(ctx, "More methods (tried; not better by default)", 8)) {
        static const char *const FIND[] = { "No: the Colours above", "k-means", "Median cut", "Wu (1991)" };
        static int before_grid = -1; int g = o->method == M_GRID, f = o->colours == C_KMEANS ? 1 : o->colours == C_MEDIANCUT ? 2 : o->colours == C_WU ? 3 : 0, f0 = f;
        s_check(ctx, "Grid snap: the model's own pixel grid", &g);
        if (g != (o->method == M_GRID)) { if (g) { before_grid = o->method; o->method = M_GRID; } else o->method = before_grid >= 0 && before_grid != M_GRID ? before_grid : M_SUPERPIXEL; }
        s_note(ctx, "Helps models that draw fine fake pixels (pixel-art add-ons); on today's drawings it leaves a few more lone pixels.");
        s_combo(ctx, "Colours found", FIND, 4, &f);
        if (f != f0) o->colours = f == 1 ? C_KMEANS : f == 2 ? C_MEDIANCUT : f == 3 ? C_WU : C_ORIGINAL;
        if (f) { s_int(ctx, "How many", &o->ncol, 2, 32, 1); if (f == 1) s_check(ctx, "k-means++ seeds", &o->kmpp); }
        s_note(ctx, "Colours found from the drawing instead of the original's: helps when the original has too few colours for it. Wu and k-means++ keep the drawing's colours a little closer.");
        s_check(ctx, "Specks on the edge go (6 of 8 around empty)", &o->edgestray);
        s_note(ctx, "Helps drawings with loose specks at their edge; it can trim thin tips too.");
    }
    if (s_section(ctx, "Extras", 9)) extras_rows(ctx);
    nk_layout_row_dynamic(ctx, 8, 1); nk_spacing(ctx, 1);
    nk_layout_row_dynamic(ctx, 28, 2);
    if (button(ctx, "Back to Lanczos", 0, 1)) shrink_defaults(o);
    if (button(ctx, "The start settings", 0, 1)) start_set(o);
    shrink_describe(o, d, sizeof d);
    nk_ext_wrap_label(ctx, d, DIM, S.inr);
}
/* what the models are given (a click on a before picture): the description so far saved for the one before, the new
   one's loaded */
static void set_from(int nf) {
    char d[4096];
    if (nf == FROM_UP && !S.has_up) return;
    unwrap(S.descbuf, d, sizeof d);
    if (d[0]) { char p[MAX_PATH]; itemdir(S.item, p, sizeof p); mkdirs(p); desc_path(S.item, S.from, p, sizeof p); write_all(p, d, strlen(d)); }
    S.from = nf; save_from(S.item); load_desc_text(S.item);
    if (nf == FROM_UP) status("%03d: the models get the upright picture; describe it standing upright.", S.item);
    else status("%03d: the models get %s picture.", S.item, nf == FROM_TOOL ? "our tool's" : "the original");
}
/* the Compare tab: the original 16 and the upright 32 beside the chosen drawing through each preset; a click on one
   takes that preset for the whole round */
static void compare_panel(struct nk_context *ctx, Shot *s) {
    int i, now = preset_now();
    nk_layout_row_static(ctx, 18, 96, 2); nk_label_colored(ctx, "Original 16", NK_TEXT_LEFT, DIM); nk_label_colored(ctx, "Upright 32", NK_TEXT_LEFT, DIM);
    nk_layout_row_static(ctx, 96, 96, 2);
    if (S.bm_orig) nk_image(ctx, nkimg(S.bm_orig, 96, 96)); else nk_spacing(ctx, 1);
    if (S.bm_up) nk_image(ctx, nkimg(S.bm_up, 96, 96)); else nk_label_colored(ctx, "(none)", NK_TEXT_LEFT, DIM);
    if (!s || s->st != ST_DONE) { nk_ext_wrap_label(ctx, "Click a picture (or an arrow key): its drawing is shown here through every preset.", DIM, S.inr); return; }
    compare_make(s);
    { char t[96]; snprintf(t, sizeof t, "%s seed %u, by preset (click one to use it):", S.m[s->model].name, s->seed); nk_ext_wrap_label(ctx, t, GOLD, S.inr); }
    {   int cper = (S.inr + 4) / 156; if (cper < 1) cper = 1;     /* as many as fit beside each other */
    for (i = 0; i < S.np; i += cper) {
        int j; struct nk_command_buffer *cv; const struct nk_user_font *f = ctx->style.font;
        nk_layout_row_static(ctx, 96 + 34, 152, cper);
        for (j = i; j < i + cper; j++) {
            struct nk_rect b; enum nk_widget_layout_states ws;
            if (j >= S.np) break;          /* not nk_spacing: filling the row with it starts an empty one */
            ws = nk_widget(&b, ctx); if (ws == NK_WIDGET_INVALID) continue;
            cv = nk_window_get_canvas(ctx);
            nk_fill_rect(cv, nk_rect(b.x + 38, b.y, 96, 96), 0, nk_rgb(64, 68, 77));
            if (S.cmp_bm[j]) { struct nk_image im = nkimg(S.cmp_bm[j], S.cmp_w[j], S.cmp_h[j]);
                nk_draw_image(cv, nk_rect(b.x + 38 + (96 - S.cmp_w[j]) / 2, b.y + (96 - S.cmp_h[j]) / 2, (float)S.cmp_w[j], (float)S.cmp_h[j]), &im, nk_rgb(255, 255, 255)); }
            if (S.cmp_bm1[j]) { struct nk_image im = nkimg(S.cmp_bm1[j], S.cmp_w1[j], S.cmp_h1[j]);     /* 1x, top left */
                nk_fill_rect(cv, nk_rect(b.x + 1, b.y, (float)S.cmp_w1[j] + 2, (float)S.cmp_h1[j] + 2), 0, nk_rgb(64, 68, 77));
                nk_draw_image(cv, nk_rect(b.x + 2, b.y + 1, (float)S.cmp_w1[j], (float)S.cmp_h1[j]), &im, nk_rgb(255, 255, 255)); }
            nk_draw_text(cv, nk_rect(b.x, b.y + 97, 156, 16), S.pname[j], (int)strlen(S.pname[j]), f, nk_rgb(45, 45, 45), j == now ? BLUET : GOLD);
            nk_draw_text(cv, nk_rect(b.x, b.y + 113, 156, 16), S.cmp_score[j], (int)strlen(S.cmp_score[j]), f, nk_rgb(45, 45, 45), DIM);
            if (j == now) nk_stroke_rect(cv, nk_rect(b.x + 36, b.y - 2, 100, 100), 0, 2, BLUE2);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, b)) nk_ext_tooltip(ctx, S.cmp_score[j]);
            if (ws == NK_WIDGET_VALID && nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, b, nk_true)) { preset_apply_to(&S.opt, j); status("Preset: %s", S.pname[j]); }
        }
    }
    }
    nk_ext_wrap_label(ctx, "fit: how much the sprite and the original's (or the upright picture's) shape cover each other. col (only when the colours are not the original's): how far they are from the original's. lone: the share of single pixels of a colour.", DIM, S.inr);
}
/* the lines between the panels (2026-11-22): drag one to make the panels beside it wider or narrower, double-click it
   for its standard place; the widths are kept in pick.ini (split=) and the grid takes what is left */
static void settings(int save);
static void scan_items(void);
