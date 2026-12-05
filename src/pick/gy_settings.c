/* pick/gy_settings.c: the GUICy face's Settings and Compare tabs (the right panel). The same settings, in the same
   order, with the same words as the Nuklear face's settings_panel and compare_panel (pick/settings_ui.c); everything
   they change is the shared state (S.opt, the presets), so undo, pick.ini and the pictures work the same. */
static void gyf_head(const char *t) { gyf_label(GOLD, t); }
/* a Settings section: its title folds it open or shut (pick.ini folds=, shared with the Nuklear face) */
static int gyf_section(const char *t, int i) {
    int open = !(S.folds & (1u << i));
    gy_text_col(GYC(GOLD), "%s %s", open ? "-" : "+", t);
    if (gy_clicked(0)) { S.folds ^= 1u << i; gy_again(); }
    gy_tip(open ? "Click: fold this away" : "Click: show these settings");
    return open;
}
static void gyf_scombo(const char *label, const char *const *items, int n, int *v) {
    char id[80]; snprintf(id, sizeof id, "##%s", label);
    gy_row(2, (float[]){ 112, 0 }); gy_text("%s", label); gyf_combo(id, items, n, v); gy_row(0, NULL);
}
static void gyf_sint(const char *label, int *v, int lo, int hi, int step) {      /* a number: typed, or stepped with its arrows */
    char id[80]; snprintf(id, sizeof id, "##%s", label);
    gy_row(2, (float[]){ 0, 96 }); gy_text("%s", label); gy_tip(label);
    if (gy_spin_i(id, v, step, lo, hi)) gy_again();
    gy_row(0, NULL);
}
static void gyf_scheck(const char *label, int *v) {      /* off / on: a tick box */
    int b = *v != 0;
    if (gy_check(label, &b)) { *v = b; gy_again(); }
    gy_tip(label);          /* cut short in a narrow panel: in full here */
}
static void gyf_note(const char *t) { gyf_wrap(DIM, t); }
static void gyf_settings(void) {
    static const char *const SIZE[] = { "16 x 16", "32 x 32", "Any size (type it)" }, *const FIT[] = { "The original's box", "The whole sprite", "Stretched to fill" };
    static const char *const SMOOTH[] = { "None", "Median 3 x 3", "Bilateral (keeps edges)" };
    static const char *const DIST[] = { "RGB", "Lab (as seen)", "Weighted RGB" }, *const DITH[] = { "None", "Floyd-Steinberg", "Atkinson", "Ordered (Bayer 4x4)" };
    static const char *const LINE[] = { "Take it off", "Leave it" }, *const OUTL[] = { "None", "Black", "Black, corners too", "Selective (darker shade)", "Auto (as the original)", "Selective, the original's colours" };
    static const char *const EDGE[] = { "Rough (as shrunk)", "Smooth (whole pixels)" };
    ShrinkOpt *o = &S.opt; int line = o->peel > 0 ? 0 : 1;
    char d[600];
    {   /* this item's own settings; the settings saved as a preset (a button over the pictures) */
        int own = S.own_opt, ef;
        gyf_scheck("These settings for this item only", &own);
        if (own != S.own_opt) item_opt_toggle();
        gy_row(2, (float[]){ 0, 120 });
        ef = gy_field("##newpreset", S.newpreset, sizeof S.newpreset, 0, "a name for these settings");
        if (gyf_btn("Save as preset", 0, S.newpreset[0] != 0) || ((ef & GY_EDIT_ENTER) && S.newpreset[0])) { save_preset(S.newpreset); S.newpreset[0] = 0; gy_unfocus(); }
        gy_row(0, NULL);
    }
    if (gyf_section("Size", 0)) {
    gyf_scombo("Sprite size", SIZE, 3, &o->size);
    if (o->size == SZ_CUSTOM) { gyf_sint("Width", &o->cw, 1, 128, 1); gyf_sint("Height", &o->ch, 1, 128, 1);
        if (o->cw > 32 || o->ch > 32) gyf_note("Over 32 x 32 the game cannot take it: Keep saves it in out\\pick\\export."); }
    gyf_scombo("Fit", FIT, 3, &o->fit);
    gyf_sint("Margin", &o->margin, 0, 8, 1);
    }
    if (gyf_section("Cutting out the background", 1)) {
    gyf_sint("Colour distance", &o->bg_dist, 10, 250, 5);
    gyf_scheck("Plain magenta is background", &o->magenta);
    gyf_sint("Cover kept (of 255)", &o->alpha_cut, 1, 254, 4);
    gyf_scheck("Flood from the border", &o->flood);
    if (o->flood) gyf_note("Pink fringe and the model's shadow go too; holes inside stay.");
    }
    if (gyf_section("Before shrinking", 2)) {
    gyf_sint("Contrast", &o->contrast, -100, 100, 5);
    gyf_sint("Brightness", &o->brightness, -100, 100, 5);
    gyf_sint("Saturation", &o->saturation, -100, 100, 5);
    gyf_scombo("Smoothing", SMOOTH, 3, &o->smooth);
    gyf_sint("Sharpen %", &o->sharpen, 0, 300, 10);
    }
    if (gyf_section("Shrinking", 3)) {
    if (o->method == M_GRID) gyf_head("Method: Grid snap (under More methods)");
    else gyf_scombo("Method", METHOD_NAMES, M_COUNT - 1, &o->method);      /* Grid snap: under More methods */
    if (o->method == M_DPID) { gyf_sint("Detail (x100)", &o->dpid_lambda, 0, 300, 10); gyf_note("DPID, Weber et al. 2016: pixels that stand out count more."); }
    if (o->method == M_SAID) { gyf_sint("Sharpen (x100)", &o->said_gamma, 0, 400, 10); gyf_sint("Edge texture", &o->said_alpha, 0, 200, 5); gyf_sint("Texture", &o->said_beta, 0, 200, 5);
        gyf_note("SAID, Arjun et al. 2025: sharper along edges, texture kept."); }
    if (o->method == M_SUPERPIXEL) { gyf_sint("Compactness", &o->sp_m, 1, 100, 1); gyf_sint("Passes", &o->sp_iter, 1, 30, 1); gyf_note("Superpixels, Gerstner et al. 2012 (pixelated image abstraction)."); }
    if (o->method == M_MAJORITY) gyf_note("Each pixel the commonest colour of its area.");
    if (o->method == M_TWOSTEP) gyf_note("Lanczos to 4 times the size, then the commonest colour twice: 4x to 2x to 1x.");
    if (o->method == M_GRID) {      /* the chosen picture's grid, and how clearly (its own shrink's, not the last thread's) */
        double gx = 0, gy = 0; int st = -1; char t[260];
        EnterCriticalSection(&S.cs);
        if (S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n && S.r[S.cur].s[S.sel].gen == S.optgen) { const Shot *gs = &S.r[S.cur].s[S.sel]; gx = gs->gcx; gy = gs->gcy; st = gs->gstars; }
        LeaveCriticalSection(&S.cs);
        if (st > 0) snprintf(t, sizeof t, "Finds the model's own pixel grid (this picture: cells %.1f x %.1f px, fit %s), each cell its commonest colour, then into the sprite.", gx, gy, st == 3 ? "clear" : st == 2 ? "good" : "weak");
        else if (st == 0) snprintf(t, sizeof t, "Finds the model's own pixel grid, each cell its commonest colour, then into the sprite. This picture: no clear grid, so Majority was used.");
        else snprintf(t, sizeof t, "Finds the model's own pixel grid, each cell its commonest colour, then into the sprite. Click a picture to see its grid.");
        gyf_note(t);
    }
    gyf_scheck("In linear light", &o->linear);
    gyf_scheck("Shape decided on its own", &o->silhouette);
    if (o->silhouette) gyf_note("Half-covered pixels kept, and thin lines (covered more than both neighbours).");
    gyf_sint("Fill pinholes", &o->pinholes, 0, 3, 1);
    }
    if (gyf_section("Colours", 4)) {
    if (o->colours >= C_KMEANS && o->colours != C_PALETTE) gyf_note("Colours: found from the drawing (under More methods).");
    else {      /* the colour finders: under More methods; A palette: here (B8) */
        static const char *const CB[] = { "The original's", "Original's + shades", "The model's own", "Model's own, as drawn", "A palette (a file or a retro one)" };
        int ci = o->colours == C_PALETTE ? 4 : o->colours, c0 = ci;
        gyf_scombo("Colours", CB, 5, &ci);
        if (ci != c0) o->colours = ci == 4 ? C_PALETTE : ci;
    }
    if (o->colours == C_PALETTE) {
        gyf_scombo("Palette", PAL_NAMES, PAL_COUNT, &o->palid);
        if (o->palid == PAL_FILE) {
            char lab[MAX_PATH + 20]; const char *b = strrchr(P_PALETTE, '\\');
            gy_row(2, (float[]){ 0, 96 });
            snprintf(lab, sizeof lab, "%s", P_PALETTE[0] ? (b ? b + 1 : P_PALETTE) : "(no file yet)"); gyf_label(P_PALETTE[0] ? BLUET : DIM, lab);
            if (gyf_btn("Choose...", !P_PALETTE[0], 1)) choose_palette();
            gy_row(0, NULL);
            gyf_note(".hex (Lospec), .gpl (GIMP), .txt (Paint.NET) or a .png of the colours.");
        } else if (o->palid == PAL_SET) gyf_note("Every colour of the originals the Find box lets through: one palette for a set of items.");
    }
    if (o->colours != C_OWN && o->colours != C_ASDRAWN) {
        gyf_scombo("Nearest by", DIST, 3, &o->dist);
        gyf_scombo("Dithering", DITH, 4, &o->dither);
        if (o->dither) gyf_sint("Dither %", &o->dither_amt, 0, 100, 5);
        else gyf_scheck("One colour per patch (vote)", &o->regions);
    }
    if (o->colours == C_OWN) gyf_sint("Pink snapped at", &o->pink, 0, 100, 5);
    gyf_sint("Black below", &o->black, 0, 128, 4);
    }
    if (gyf_section("The model's black line", 5)) {
    gyf_scombo("Its line", LINE, 2, &line);
    if (line == 1) o->peel = 0; else { if (!o->peel) o->peel = 4; gyf_sint("Layers taken off", &o->peel, 1, 4, 1); }
    }
    if (gyf_section("Clean-up", 6)) {
    gyf_scheck("Lone pixels take their neighbours' colour", &o->orphans);
    gyf_scheck("Doubled corners in lines off", &o->jaggies);
    gyf_scheck("The original's small colours kept", &o->accents);
    }
    if (gyf_section("Outline", 7)) {
    gyf_scombo("Outline", OUTL, 6, &o->outline);
    gyf_scheck("Black bites into it filled", &o->notch);
    gyf_scheck("2 x 2 black blocks broken", &o->blocks);
    if (o->outline != O_NONE) { gyf_sint("Thickness", &o->othick, 1, 4, 1);
        if (o->othick <= 1) gyf_scheck("Always one pixel", &o->othin); }
    else gyf_scombo("Edge", EDGE, 2, &o->edge);
    }
    if (gyf_section("More methods (tried; not better by default)", 8)) {
        static const char *const FIND[] = { "No: the Colours above", "k-means", "Median cut", "Wu (1991)" };
        static int before_grid = -1; int g = o->method == M_GRID, f = o->colours == C_KMEANS ? 1 : o->colours == C_MEDIANCUT ? 2 : o->colours == C_WU ? 3 : 0, f0 = f;
        gyf_scheck("Grid snap: the model's own pixel grid", &g);
        if (g != (o->method == M_GRID)) { if (g) { before_grid = o->method; o->method = M_GRID; } else o->method = before_grid >= 0 && before_grid != M_GRID ? before_grid : M_SUPERPIXEL; }
        gyf_note("Helps models that draw fine fake pixels (pixel-art add-ons); on today's drawings it leaves a few more lone pixels.");
        gyf_scombo("Colours found", FIND, 4, &f);
        if (f != f0) o->colours = f == 1 ? C_KMEANS : f == 2 ? C_MEDIANCUT : f == 3 ? C_WU : C_ORIGINAL;
        if (f) { gyf_sint("How many", &o->ncol, 2, 32, 1); if (f == 1) gyf_scheck("k-means++ seeds", &o->kmpp); }
        gyf_note("Colours found from the drawing instead of the original's: helps when the original has too few colours for it. Wu and k-means++ keep the drawing's colours a little closer.");
        gyf_scheck("Specks on the edge go (6 of 8 around empty)", &o->edgestray);
        gyf_note("Helps drawings with loose specks at their edge; it can trim thin tips too.");
    }
    if (gyf_section("Extras", 9)) {      /* the same switches as the Nuklear face's (extras_set, pick/settings_ui.c) */
        int so = !S.x_sort_off, po = !S.x_pins_off, ro = !S.x_report_off, to = !S.x_triage_off;
        gyf_scheck("Best-guess order (S)", &so);
        gyf_scheck("Pins (P)", &po);
        gyf_scheck("Set report (H)", &ro);
        gyf_scheck("Triage sheet (T)", &to);
        extras_set(so, po, ro, to);
        gyf_note("S sorts the pictures by a guess (shape, colours, lone pixels). P pins the chosen one in a strip in the Chosen panel (up to 8, kept per item). Both work in the Nuklear face for now. H writes report.html and opens it. T, the triage sheet, works in the Nuklear face for now.");
    }
    gy_row(2, (float[]){ 0, 0 });
    if (gyf_btn("Back to Lanczos", 0, 1)) shrink_defaults(o);
    if (gyf_btn("The start settings", 0, 1)) start_set(o);
    gy_row(0, NULL);
    shrink_describe(o, d, sizeof d);
    gyf_note(d);
}
/* the Compare tab: the original 16 and the upright 32 beside the chosen drawing through each preset; a click on one
   takes that preset for the whole round */
static void gyf_compare(Shot *s) {
    int i, now = preset_now(); gy_rect r;
    gy_row(2, (float[]){ 100, 100 }); gyf_label(DIM, "Original 16"); gyf_label(DIM, "Upright 32");
    gy_row_h(96); gy_row(2, (float[]){ 100, 100 });
    gy_spacer(); r = gy_last_rect(); if (S.bm_orig) gyf_img(S.bm_orig, r.x, r.y, 96, 96);
    gy_spacer(); r = gy_last_rect(); if (S.bm_up) gyf_img(S.bm_up, r.x, r.y, 96, 96); else gy_canvas_text((int)r.x, (int)r.y + 38, "(none)", GYC(DIM));
    gy_row_h(0); gy_row(0, NULL);
    if (!s || s->st != ST_DONE) { gyf_wrap(DIM, "Click a picture (or an arrow key): its drawing is shown here through every preset."); return; }
    compare_make(s);
    { char t[96]; snprintf(t, sizeof t, "%s seed %u, by preset (click one to use it):", S.m[s->model].name, s->seed); gyf_wrap(GOLD, t); }
    {   int cper = (S.inr + 4) / 160, lh = (int)gy_line_height(); float w[8]; if (cper < 1) cper = 1; if (cper > 8) cper = 8;     /* as many as fit beside each other */
    for (i = 0; i < cper; i++) w[i] = 156;
    for (i = 0; i < S.np; i += cper) {
        int j;
        gy_row_h(98 + 2 * lh + 4); gy_row(cper, w);
        for (j = i; j < i + cper; j++) {
            gy_rect b;
            if (j >= S.np) { gy_spacer(); continue; }
            gy_id_push(j); gy_spacer(); b = gy_last_rect();
            gy_canvas_rect((gy_rect){ b.x + 38, b.y, 96, 96 }, GY_RGB(64, 68, 77), 0);
            if (S.cmp_bm[j]) gyf_img(S.cmp_bm[j], b.x + 38 + (96 - S.cmp_w[j]) / 2, b.y + (96 - S.cmp_h[j]) / 2, (float)S.cmp_w[j], (float)S.cmp_h[j]);
            if (S.cmp_bm1[j]) {     /* 1x, top left */
                gy_canvas_rect((gy_rect){ b.x + 1, b.y, (float)S.cmp_w1[j] + 2, (float)S.cmp_h1[j] + 2 }, GY_RGB(64, 68, 77), 0);
                gyf_img(S.cmp_bm1[j], b.x + 2, b.y + 1, (float)S.cmp_w1[j], (float)S.cmp_h1[j]); }
            gyf_text_cut(b.x, b.y + 98, 156, S.pname[j], j == now ? GYC(BLUET) : GYC(GOLD));
            gyf_text_cut(b.x, b.y + 98 + lh, 156, S.cmp_score[j], GYC(DIM));
            if (j == now) gy_canvas_box((gy_rect){ b.x + 36, b.y - 2, 100, 100 }, 0, GYC(BLUE2), 0, 2);
            gy_tip(S.cmp_score[j]);
            if (gy_clicked(0)) { preset_apply_to(&S.opt, j); status("Preset: %s", S.pname[j]); gy_again(); }
            gy_id_pop();
        }
        gy_row_h(0); gy_row(0, NULL);
    }
    }
    gyf_wrap(DIM, "fit: how much the sprite and the original's (or the upright picture's) shape cover each other. col (only when the colours are not the original's): how far they are from the original's. lone: the share of single pixels of a colour.");
}
