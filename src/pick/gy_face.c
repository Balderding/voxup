/* pick/gy_face.c: voxup's window drawn by GUICy (third_party\guicy.h), the user's own C GUI library: the window's second
   face, beside Nuklear's. Chosen by "voxup --face guicy" or voxup.ini "face = guicy"; Nuklear stays the standard one.
   GUICy draws into voxup's own window (gy_attach); the window procedure hands every message to gy_event; the window's
   loop runs a frame whenever GUICy or voxup wants one. Everything voxup knows and does (the state S, the worker, keep,
   undo, the settings, the keys in hotkey()) is shared with the Nuklear face: only the drawing and the layout are here
   (this file: the theme, the pictures, the keys, the frame's start and end; gy_settings.c: the Settings and Compare
   tabs; gy_frame.c: the three panels). pick.c includes them in this order: one translation unit as before. */

/* ---------------------------------------------------------------- the theme: GUICy's dark one with voxup's colours.
   The accent is voxup's blue with white text on it (the user's pick, 2026-12-03); headings gold; no red, no teal.
   A copy of the theme set at run time (gy_theme_set): guicy.h itself is never changed. */
#define GYC(c) GY_RGB((c).r, (c).g, (c).b)
static void gyf_theme(void) {
    gy_theme t = *gy_theme_get();
    t.accent = GYC(BLUE); t.accent_hot = GYC(BLUEH); t.accent_text = GY_RGB(255, 255, 255);
    t.heading = GYC(GOLD); t.warn = GYC(GOLD); t.text_dim = GYC(DIM);
    t.divider_hot = GYC(BLUE2);
    t.font_px = 13;      /* about the size of the Nuklear face's text, so the same panels hold the same words */
    gy_theme_set(&t);
}
/* the self-test's --contrast for this face: each text colour against each ground GUICy draws it on */
static int gyf_contrast(void) {
    const gy_theme *T = gy_theme_get(); struct { const char *what; gy_color fg, bg; } P[32]; int n = 0, i, low = 0;
#define PAIR(w, f, b) do { P[n].what = w; P[n].fg = f; P[n].bg = b; n++; } while (0)
    PAIR("text / panel", T->text, T->panel); PAIR("text / window", T->text, T->bg); PAIR("text / card", T->text, T->card);
    PAIR("text / button", T->text, T->button); PAIR("text / button hovered", T->text, T->button_hot); PAIR("text / button pressed", T->text, T->button_down);
    PAIR("text / field", T->text, T->field); PAIR("text / tooltip", T->text, T->tip);
    PAIR("dim / panel", T->text_dim, T->panel); PAIR("dim / card", T->text_dim, T->card); PAIR("dim / cell", T->text_dim, GY_RGB(40, 42, 50));
    PAIR("heading / panel", T->heading, T->panel); PAIR("gold / cell", T->heading, GY_RGB(40, 42, 50));
    PAIR("white / accent (blue)", T->accent_text, T->accent); PAIR("white / accent hovered", T->accent_text, T->accent_hot);
    PAIR("BLUET / panel", GYC(BLUET), T->panel);
    PAIR("BLUET / rank (S)", GYC(BLUET), GY_RGB(30, 32, 38)); PAIR("dim / pin (P)", T->text_dim, GY_RGB(36, 38, 44));
    PAIR("BLUET / cell", GYC(BLUET), GY_RGB(40, 42, 50)); PAIR("name / cell (T)", GY_RGB(215, 215, 220), GY_RGB(40, 42, 50));
    for (i = 0; i < 6; i++) PAIR("a model's colour / panel", GYC(MODEL_COL[i]), T->panel);
#undef PAIR
    for (i = 0; i < n; i++) {
        struct nk_color f = nk_rgb((int)(P[i].fg >> 16 & 255), (int)(P[i].fg >> 8 & 255), (int)(P[i].fg & 255)), b = nk_rgb((int)(P[i].bg >> 16 & 255), (int)(P[i].bg >> 8 & 255), (int)(P[i].bg & 255));
        double c = contrast(f, b); low += c < 4.5;
        vlog(c < 4.5 ? VLOG_WARN : VLOG_INFO, "contrast", "%-28s %d,%d,%d on %d,%d,%d: %.1f : 1%s", P[i].what, f.r, f.g, f.b, b.r, b.g, b.b, c, c < 4.5 ? "  BELOW 4.5" : "");
    }
    vlog(VLOG_INFO, "contrast", "GUICy face: %d pairs, %d below 4.5 : 1", n, low);
    return low;
}

/* ---------------------------------------------------------------- the pictures: voxup makes each one as a Windows
   bitmap (mkbmp: the shared code); GUICy draws its own images, so each bitmap is copied into one the first time it is
   drawn and found again by its handle. mkbmp calls gyf_forget for every new bitmap, so a handle Windows gives out a
   second time never shows the old picture. GUICy holds 255 images: the least lately drawn one gives way. */
typedef struct { HBITMAP b; int id, w, h; unsigned used; } GyPic;
#define GYF_PICS 220
static GyPic GYP[GYF_PICS]; static unsigned GYP_TICK;
static void gyf_forget(HBITMAP b) {
    int i;
    if (!FACE) return;
    for (i = 0; i < GYF_PICS; i++) if (GYP[i].id && GYP[i].b == b) { gy_image_free(GYP[i].id); GYP[i].id = 0; GYP[i].b = NULL; }
}
static int gyf_pic(HBITMAP b) {
    int i, free_i = -1, old = -1, x, y; DIBSECTION ds; unsigned char *px; const unsigned char *bits;
    if (!b) return 0;
    for (i = 0; i < GYF_PICS; i++) {
        if (GYP[i].id && GYP[i].b == b) { GYP[i].used = ++GYP_TICK; return GYP[i].id; }
        if (!GYP[i].id) { if (free_i < 0) free_i = i; }
        else if (old < 0 || GYP[i].used < GYP[old].used) old = i;
    }
    if (GetObjectA(b, sizeof ds, &ds) != sizeof ds || !ds.dsBm.bmBits || ds.dsBm.bmBitsPixel != 24) return 0;
    if (free_i < 0) { gy_image_free(GYP[old].id); GYP[old].id = 0; free_i = old; }
    px = xmalloc((size_t)ds.dsBm.bmWidth * ds.dsBm.bmHeight * 4); bits = ds.dsBm.bmBits;
    for (y = 0; y < ds.dsBm.bmHeight; y++) for (x = 0; x < ds.dsBm.bmWidth; x++) {
        const unsigned char *s = bits + (size_t)y * ds.dsBm.bmWidthBytes + x * 3; unsigned char *d = px + ((size_t)y * ds.dsBm.bmWidth + x) * 4;
        d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
    }
    GYP[free_i].id = gy_image_make(ds.dsBm.bmWidth, ds.dsBm.bmHeight, px, GY_FMT_BGRA); free(px);
    if (!GYP[free_i].id) { vlog(VLOG_WARN, "guicy", "a picture could not be shown: %s", gy_last_error()); return 0; }
    GYP[free_i].b = b; GYP[free_i].w = ds.dsBm.bmWidth; GYP[free_i].h = ds.dsBm.bmHeight; GYP[free_i].used = ++GYP_TICK;
    return GYP[free_i].id;
}
static void gyf_img(HBITMAP b, float x, float y, float w, float h) { int id = gyf_pic(b); if (id) gy_canvas_image(id, (gy_rect){ x, y, w, h }, 0); }
/* a row of its own that holds one picture w x h; returns its place */
static gy_rect gyf_img_row(HBITMAP b, int w, int h) {
    gy_rect r;
    gy_row_h(h); gy_row(1, (float[]){ (float)w }); gy_spacer(); r = gy_last_rect(); gy_row_h(0); gy_row(0, NULL);
    if (b) gyf_img(b, r.x, r.y, (float)w, (float)h);
    return r;
}

/* ---------------------------------------------------------------- small widgets, named after the Nuklear face's */
/* a button: main = the one thing to do next (the accent); not enabled = greyed. A click runs the frame once more, so
   what the click changed shows at once */
static int gyf_btn(const char *label, int main, int enabled) {
    int r;
    if (!enabled) gy_disable_begin();
    r = main && enabled ? gy_button_accent(label) : gy_button(label);
    if (!enabled) gy_disable_end();
    if (r && enabled) gy_again();
    return r && enabled;
}
/* one of several choices: the chosen one in the accent AND with a tick (never by colour alone). The label's ID stays
   the same chosen or not */
static int gyf_chip(const char *label, int on, int enabled) {
    char b[240]; const char *e = strstr(label, "##"); int r;
    if (!enabled) gy_disable_begin();
    if (!on) r = gy_button(label);
    else {
        if (e) snprintf(b, sizeof b, "\xE2\x9C\x93 %.*s%s", (int)(e - label), label, e); else snprintf(b, sizeof b, "\xE2\x9C\x93 %s##%s", label, label);
        r = gy_select(b, 1);
    }
    if (!enabled) gy_disable_end();
    if (r && enabled) gy_again();
    return r && enabled;
}
static void gyf_label(struct nk_color c, const char *s) { gy_text_col(GYC(c), "%s", s); }
/* a text that wraps to its cell; 1 when it was clicked */
static int gyf_wrap(struct nk_color c, const char *s) {
    gy_push_col(GY_COL_TEXT, GYC(c)); gy_text_wrap(s); gy_pop_col();
    return gy_clicked(0);
}
/* a list to choose one of (Nuklear's combo): GUICy wants the items as one "a\0b\0" text */
static int gyf_combo(const char *label, const char *const *items, int n, int *v) {
    char b[1024]; size_t k = 0; int i, sel = *v < 0 || *v >= n ? 0 : *v, r;
    for (i = 0; i < n; i++) { size_t l = strlen(items[i]); if (k + l + 2 > sizeof b) break; memcpy(b + k, items[i], l + 1); k += l + 1; }
    b[k] = 0;
    r = gy_combo(label, &sel, b); *v = sel;
    if (r) gy_again();
    return r;
}
/* text cut with "..." to fit w, drawn at x, y (the canvas does not cut) */
static void gyf_text_cut(float x, float y, float w, const char *s, gy_color c) {
    char b[160]; int len; snprintf(b, sizeof b, "%s", s); len = (int)strlen(b);
    while (len > 1 && gy_text_width(b) > w) { len--; b[len] = 0; if (len > 3) { b[len - 1] = b[len - 2] = b[len - 3] = '.'; } }
    gy_canvas_text((int)x, (int)y, b, c);
}

/* ---------------------------------------------------------------- the keys: the same hotkey() as the Nuklear face.
   GUICy gives a key only when it did not use it itself (a text box has the keys, or a button reached with Tab), so
   this runs at the end of the frame; no key while a text box is typed in, as before. */
static void gyf_keys(void) {
    int i, j, vk, any = 0;
    for (i = 0; i < NKEYS; i++) {               /* every key of the one key table (pick/actions.c), each once */
        vk = KEYS[i].vk;
        for (j = 0; j < i && KEYS[j].vk != vk; j++) ;
        if (j < i) continue;
        if (vk == VK_RETURN && gy_key_pressed(GY_KEYCODE(GY_MOD_CTRL, VK_RETURN))) continue;     /* Ctrl+Enter: the window procedure drew already */
        if (gy_key_pressed(vk) || gy_key_pressed(GY_KEYCODE(GY_MOD_CTRL, vk)) || gy_key_pressed(GY_KEYCODE(GY_MOD_SHIFT, vk))
            || gy_key_pressed(GY_KEYCODE(GY_MOD_CTRL | GY_MOD_SHIFT, vk))) any |= hotkey(vk);   /* hotkey() reads Ctrl/Shift itself */
    }
    if (any) gy_again();
}

/* ---------------------------------------------------------------- the frame */
static int GYF_ON;            /* gy_attach took the window */
static int GYF_FIND[4];       /* the Find box's place in the window's own pixels (0: not shown), for Ctrl+F and / */
static void gyf_open(int shot) {
    GYF_ON = gy_attach(S.wnd);
    if (!GYF_ON) { vlog(VLOG_ERR, "guicy", "GUICy could not take the window: %s", gy_last_error()); return; }
    if (shot) gy_scale_set(S.ui > 0 ? S.ui : 1.0f);      /* the self-test: the scale it asks for (--dpi) */
    else gy_scale_mode(GY_SCALE_DPI_ONLY);               /* as the Nuklear face: the monitor's DPI, nothing else */
    gyf_theme();
    if (!shot) SetTimer(S.wnd, 8, 100, NULL);            /* GUICy's own waits (a tooltip's delay) and a drawing's progress */
    vlog(VLOG_INFO, "guicy", "GUICy face: GUICy %s draws the window (%s), scale %.2f", GUICY_VERSION, gy_renderer_name(), gy_scale());
}
static void gyf_main(void);       /* gy_frame.c */
static void gyf_empty(void);
static void gyf_overview(void);
static void gyf_triage(void);
static void gyf_ui(void) {
    {   /* the pictures are made for the monitor's scale: another monitor, every picture made again (as WM_DPICHANGED does for Nuklear) */
        float ui = gy_scale() / (gy_zoom() > 0 ? gy_zoom() : 1.0f);
        if (ui > S.ui + 0.01f || ui < S.ui - 0.01f) { S.ui = ui; DPI_REDO = 1; vlog(VLOG_INFO, "dpi", "the window's scale: %.2f", S.ui); }
    }
    if (S.empty) gyf_empty();               /* the keys go through hotkey() here too, as in the Nuklear face */
    else if (tr_is_open()) gyf_triage();    /* the triage sheet (T): over the whole window */
    else if (ov_is_open()) gyf_overview();  /* the kept-set page (V): over the whole window */
    else gyf_main();
    gyf_keys();
}
/* Ctrl+F or /: the Find box takes the keys. GUICy gives the keys to a box on a click, so one is made on it (the real
   mouse does not move, and GUICy hears where it really is right after) */
static void gyf_find_focus(void) {
    POINT p; int cx = GYF_FIND[0] + GYF_FIND[2] / 2, cy = GYF_FIND[1] + GYF_FIND[3] / 2;
    S.find_focus = 0;
    if (!GYF_FIND[2]) return;
    gy_input_mouse(cx, cy); gy_input_button(0, 1); gy_begin(); gyf_ui(); gy_end();
    gy_input_button(0, 0); gy_begin(); gyf_ui(); gy_end();
    if (GetCursorPos(&p) && ScreenToClient(S.wnd, &p)) gy_input_mouse(p.x, p.y);
}
/* from the window's loop. The self-test draws every time round; the real window only when GUICy has input or a wait
   that ended, or voxup has news (GYF_WAKE: a status line, a picture done) */
static void gyf_frame(int shot) {
    int n = 0;
    if (!GYF_ON) return;
    if (shot) { gy_begin(); gyf_ui(); gy_end(); }
    else while ((gy_wants_frame() || GYF_WAKE) && n++ < 4) { GYF_WAKE = 0; gy_begin(); gyf_ui(); gy_end(); }
    if (S.find_focus) gyf_find_focus();
}
static void gyf_shot(const char *path) {
    if (!GYF_ON || !gy_shot(path)) vlog(VLOG_ERR, "selftest", "could not write %s: %s", path, GYF_ON ? gy_last_error() : "GUICy did not take the window");
}
