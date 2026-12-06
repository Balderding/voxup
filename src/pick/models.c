/* pick/models.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- the models (models\models.txt) */
/* a model's own shrink keys ("KEY=VALUE KEY=VALUE ..."), set on o; returns how many were not shrink keys (left out) */
static int model_shrink_apply(ShrinkOpt *o, const char *line) {
    char w[64]; int n = 0, bad = 0, val;
    while (sscanf(line + n, "%63s", w) == 1) {
        char *eq = strchr(w, '='); int adv = 0;
        sscanf(line + n, " %*s%n", &adv); n += adv;
        if (!eq) { bad++; continue; }
        *eq = 0; val = atoi(eq + 1);
        if (!shrink_set(o, w, val)) bad++;
    }
    return bad;
}
static int find_model(const char *id) { int i; for (i = 0; i < S.nm; i++) if (!strcmp(S.m[i].id, id)) return i; return -1; }
static void file_path(const MFile *f, char *o, int n) { snprintf(o, (size_t)n, "%s\\%s\\%s", P_SHARED, f->dir, f->name); }
static int file_there(const MFile *f) {
    char p[MAX_PATH]; file_path(f, p, sizeof p);
    if (exists(p)) return 1;
    if (!strcmp(f->dir, "text_encoders")) { snprintf(p, sizeof p, "%s\\clip\\%s", P_SHARED, f->name); return exists(p); }   /* the YAML reads both */
    return 0;
}
/* what a model still needs, in bytes (a file two models share counts once: it is one file) */
static long long model_missing(int m) { long long t = 0; int i; for (i = 0; i < S.m[m].nf; i++) if (!file_there(&S.m[m].f[i])) t += S.m[m].f[i].size; return t; }
/* a model this voxup can draw: by the built-in engine (its sd lines), or by ComfyUI when voxup.ini comfy = is set */
static int usable(int m) { return (SD_BUILT && S.m[m].nsd > 0) || (P_COMFY[0] && S.m[m].graph); }
static void check_ready(void) { int i; for (i = 0; i < S.nm; i++) S.m[i].ready = model_missing(i) == 0 && S.m[i].nf > 0 && usable(i); }
/* a file of the model list: the models folder's own (voxup.ini models =, else models\ beside the exe), else the copy
   built into voxup.exe (embed.c); p gets where it came from. NULL when neither has it. */
static char *model_file(const char *name, char *p, size_t np, int *built_in) {
    char *t; size_t n; const char *e;
    snprintf(p, np, "%s\\%s", MODELS, name);
    if ((t = read_all(p, NULL))) { if (built_in) *built_in = 0; return t; }
    if (!(e = embed_get(name, &n))) return NULL;
    t = xmalloc(n + 1); memcpy(t, e, n + 1); snprintf(p, np, "%s (built in)", name); if (built_in) *built_in = 1; return t;
}
static void load_models(void) {
    char p[MAX_PATH], *t, *l; Model *m = NULL; int nbuilt = 0, bi = 0;
    if (!(t = model_file("models.txt", p, sizeof p, &bi))) { vlog(VLOG_ERR, "models", "no model list: %s\\models.txt missing and none built in", MODELS); return; }
    nbuilt += bi;
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char k[16] = "", *v; while (*l == ' ') l++;
        if (!*l || *l == '#') continue;
        sscanf(l, "%15s", k); v = l + strlen(k); while (*v == ' ') v++;
        if (!strcmp(k, "model")) {
            if (S.nm >= MAXM) { vlog(VLOG_WARN, "models", "more than %d models in %s: the rest left out", MAXM, p); break; }
            m = &S.m[S.nm++]; memset(m, 0, sizeof *m); snprintf(m->id, sizeof m->id, "%s", v); snprintf(m->name, sizeof m->name, "%s", v);
        } else if (!m) vlog(VLOG_WARN, "models", "%s: \"%s\" before the first model line", p, l);
        else if (!strcmp(k, "name")) snprintf(m->name, sizeof m->name, "%s", v);
        else if (!strcmp(k, "note")) snprintf(m->note, sizeof m->note, "%s", v);
        else if (!strcmp(k, "licence") && m->nlic < 4) { char u[200] = ""; int nn = 0; sscanf(v, "%199s %n", u, &nn);
            snprintf(m->licu[m->nlic], sizeof m->licu[0], "%s", u); snprintf(m->licn[m->nlic], sizeof m->licn[0], "%s", nn ? v + nn : u);
            { int j, dup = 0; for (j = 0; j < m->nlic; j++) dup |= !strcmp(m->licn[j], m->licn[m->nlic]); if (!dup) m->nlic++; } }
        else if (!strcmp(k, "licence_rev")) m->licrev = atoi(v);     /* raised when a licence line gets stricter: asked again */
        else if (!strcmp(k, "gated")) m->gated = 1;
        else if (!strcmp(k, "recommended")) m->recommended = atoi(v) == 2 ? 2 : 1;      /* 2: the light second offer */
        else if (!strcmp(k, "prompt")) m->edit = !strcmp(v, "edit") ? 1 : !strcmp(v, "tags") ? 2 : 0;
        else if (!strcmp(k, "sd")) {       /* the built-in engine: "sd ctx|img KEY VALUE", "sd image ref|init", "sd strength N", "sd lora DIR NAME N" */
            char w[16] = "", key[64] = "", a[112] = ""; int nn = 0;
            sscanf(v, "%15s %63s %n", w, key, &nn);
            if (!strcmp(w, "image")) m->sdimage = !strcmp(key, "init") ? 2 : 1;
            else if (!strcmp(w, "strength")) m->strength = atoi(key);
            else if (!strcmp(w, "lora") && !m->has_lora && sscanf(v, "%*s %63s %111s %d", key, a, &m->lora_w) == 3) { snprintf(m->lora, sizeof m->lora, "%s\\%s", key, a); m->has_lora = 1; }
            else if (!strcmp(w, "lora") && m->has_lora && m->nxlora < 3 && sscanf(v, "%*s %63s %111s %d", key, a, &m->xlora_w[m->nxlora]) == 3) {   /* the second, third...: fixed strength */
                snprintf(m->xlora[m->nxlora], sizeof m->xlora[0], "%s\\%s", key, a); m->nxlora++; }
            else if ((!strcmp(w, "ctx") || !strcmp(w, "img")) && key[0] && nn && m->nsd < MAXSD) {
                SdLine *s = &m->sd[m->nsd++]; s->where = w[0]; snprintf(s->key, sizeof s->key, "%s", key); snprintf(s->val, sizeof s->val, "%s", v + nn);
            } else vlog(VLOG_WARN, "models", "%s: bad sd line for %s: %s", p, m->id, v);
        }
        else if (!strcmp(k, "shrink")) {     /* "shrink KEY=VALUE ...": this model's drawings shrunk with these set (each key checked now) */
            ShrinkOpt t0; int bad; snprintf(m->shrink, sizeof m->shrink, "%s", v); shrink_defaults(&t0);
            if ((bad = model_shrink_apply(&t0, m->shrink))) vlog(VLOG_WARN, "models", "%s: %d unknown key(s) in the shrink line for %s: %s", p, bad, m->id, v);
        }
        else if (!strcmp(k, "file")) {
            MFile f; memset(&f, 0, sizeof f);
            if (m->nf >= MAXF || sscanf(v, "%31s %111s %lld %511s %64s", f.dir, f.name, &f.size, f.url, f.sha) < 4) vlog(VLOG_WARN, "models", "%s: bad file line for %s: %s", p, m->id, v);
            else m->f[m->nf++] = f;
        } else vlog(VLOG_WARN, "models", "%s: unknown line: %s", p, l);
    }
    free(t);
    { int i, j; for (i = j = 0; i < S.nm; i++) {      /* a model with neither a graph nor the built-in engine's lines cannot draw */
        int sd = SD_BUILT && S.m[i].nsd > 0;
        { char nm[40]; snprintf(nm, sizeof nm, "%s.json", S.m[i].id); S.m[i].graph = model_file(nm, p, sizeof p, &bi); if (S.m[i].graph) nbuilt += bi; }
        if (S.m[i].graph && (!strstr(S.m[i].graph, "\"@IMAGE@\"") || !strstr(S.m[i].graph, "\"@PROMPT@\"") || !strstr(S.m[i].graph, "\"@SEED@\""))) {
            vlog(VLOG_ERR, "models", "%s lacks \"@IMAGE@\", \"@PROMPT@\" or \"@SEED@\": not used", p); free(S.m[i].graph); S.m[i].graph = NULL; }
        if (!S.m[i].graph && !sd) { vlog(VLOG_ERR, "models", "model %s left out: no graph %s%s", S.m[i].id, p, SD_BUILT ? " and no sd lines" : " (and this voxup has no built-in engine)"); continue; }
        if (!S.m[i].strength) S.m[i].strength = 60;
        S.m[j++] = S.m[i];
    } S.nm = j; }
    check_ready();
    vlog(VLOG_INFO, "models", "%d models from %s (%d of the files built in)", S.nm, MODELS, nbuilt);
}

/* a picture for the window: RGBA w x h, each pixel scale x scale, on the sheets' checker (or as it is when opaque) */
/* 6.4: pixels to mark on a picture (lone pixels, uneven steps on the edge): only to look at, never changed */
static const unsigned char *MK_FLAGS;       /* w x h, set around one mkbmp call: those pixels get a thin gold frame */
static int pixel_flags(const unsigned char *rgba, int w, int h, unsigned char *fl) {
    int x, y, n = 0, pass; memset(fl, 0, (size_t)w * h);
    #define CV(xx, yy) ((xx) >= 0 && (yy) >= 0 && (xx) < w && (yy) < h && rgba[((size_t)(yy) * w + (xx)) * 4 + 3] > 127)
    #define SAMEC(a, b) (!memcmp(rgba + (size_t)(a) * 4, rgba + (size_t)(b) * 4, 3))
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {       /* lone: no 4-neighbour of its colour */
        int k = y * w + x;
        if (!CV(x, y)) continue;
        if ((CV(x - 1, y) && SAMEC(k, k - 1)) || (CV(x + 1, y) && SAMEC(k, k + 1)) || (CV(x, y - 1) && SAMEC(k, k - w)) || (CV(x, y + 1) && SAMEC(k, k + w))) continue;
        fl[k] = 1; n++;
    }
    /* uneven steps: along each side of the shape, the edge's step from line to line; a step that differs from equal
       steps on both sides of it, all one way, the outer ones 2 or more (3, 1, 3 and the like) */
    for (pass = 0; pass < 4; pass++) {
        int L = pass < 2 ? h : w, M = pass < 2 ? w : h, i, e[256], st[256];
        if (L > 256) continue;
        for (i = 0; i < L; i++) {            /* the edge's place on line i (-1: the line is empty) */
            int j, f = -1;
            for (j = 0; j < M && f < 0; j++) { int jj = (pass & 1) ? M - 1 - j : j; if (pass < 2 ? CV(jj, i) : CV(i, jj)) f = jj; }
            e[i] = f;
        }
        for (i = 0; i + 1 < L; i++) st[i] = e[i] >= 0 && e[i + 1] >= 0 ? e[i + 1] - e[i] : 9999;
        for (i = 1; i + 2 < L; i++) {
            int a = st[i - 1], b = st[i], c = st[i + 1];
            if (a == 9999 || b == 9999 || c == 9999 || a != c || b == a || !a || !b) continue;
            if ((a > 0) != (b > 0) || (a < 0 ? -a : a) < 2) continue;
            { int px = pass < 2 ? e[i + 1] : i + 1, py = pass < 2 ? i + 1 : e[i + 1]; if (!fl[py * w + px]) { fl[py * w + px] = 1; n++; } }
        }
    }
    #undef CV
    #undef SAMEC
    return n;
}
static HBITMAP mkbmp(const unsigned char *rgba, int w, int h, int scale, int rgb3) {
    BITMAPINFO bi; unsigned char *bits; HBITMAP b; int W, H, x, y, row, q;
    if (scale <= 0) scale = 1;      /* 0: already made at screen size (a smooth picture, not pixel art) */
    else {   /* the zoom on screen: the largest whole one that fits the picture's box at the window's scale (review 3, P2-2) */
        int zs = (int)(scale * (S.ui > 0 ? S.ui : 1.0f) + 0.001f); scale = zs > 0 ? zs : 1; }
    W = w * scale; H = h * scale;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    b = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!b) return NULL;
    gyf_forget(b);      /* the GUICy face keeps a copy per bitmap handle: this handle is a new picture now */
    row = (W * 3 + 3) & ~3; q = W / 16 > 0 ? W / 16 : 1;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        const unsigned char *p = rgb3 ? rgba + ((size_t)(y / scale) * w + x / scale) * 3 : rgba + ((size_t)(y / scale) * w + x / scale) * 4;
        int a = rgb3 ? 255 : p[3], ck = ((x / q) + (y / q)) & 1, bg[3], c;
        bg[0] = ck ? 58 : 70; bg[1] = ck ? 62 : 74; bg[2] = ck ? 70 : 84;
        for (c = 0; c < 3; c++) bits[(size_t)y * row + x * 3 + (2 - c)] = (unsigned char)((p[c] * a + bg[c] * (255 - a)) / 255);
        if (MK_FLAGS && scale >= 4 && MK_FLAGS[(size_t)(y / scale) * w + x / scale] && (x % scale == 0 || y % scale == 0 || x % scale == scale - 1 || y % scale == scale - 1)) {
            unsigned char *o = bits + (size_t)y * row + x * 3; o[2] = 240; o[1] = 196; o[0] = 56;     /* gold (never red, never teal) */
        }
    }
    return b;
}
static struct nk_image nkimg(HBITMAP b, int w, int h) {
    struct nk_image i = nk_image_ptr(b); i.w = (nk_ushort)w; i.h = (nk_ushort)h; i.region[0] = i.region[1] = 0; i.region[2] = (nk_ushort)w; i.region[3] = (nk_ushort)h; return i;
}

/* item names (strings block 4: "4: a_shortsword" -> "shortsword") and the written descriptions */
static void load_names(void) {
    char *t = P_NAMES[0] ? read_all(P_NAMES, NULL) : NULL, *l;
    if (!t) { if (P_NAMES[0]) vlog(VLOG_WARN, "pick", "no item names: %s missing", P_NAMES); return; }
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char *c = strchr(l, ':'), *s, *e; int k;
        if (!c || l[0] < '0' || l[0] > '9' || strchr(l, ':') != c) continue;     /* "6:4: ..." are other forms */
        k = atoi(l); if (k < 0 || k >= 512) continue;
        s = c + 1; while (*s == ' ') s++;
        if ((e = strchr(s, '_')) && e - s <= 4) s = e + 1;
        if ((e = strchr(s, '&'))) *e = 0;
        snprintf(S.name[k], sizeof S.name[k], "%s", s);
    }
    free(t);
}
static void load_desc(const char *p) {
    char *t = read_all(p, NULL), *l;
    if (!t) { vlog(VLOG_WARN, "pick", "no descriptions: %s missing", p); return; }
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char *bar = strchr(l, '|'); int k;
        if (l[0] == '#' || !bar) continue;
        k = atoi(l); if (k < 0 || k >= 512) continue;
        free(S.desc[k]); S.desc[k] = _strdup(bar + 1);
    }
    free(t);
}
/* the description shown wrapped (Nuklear's edit box does not wrap); joined again with spaces for the prompt */
static void wrap(const char *s, char *o, int n, int width) {
    int i = 0, col = 0;
    while (*s == ' ' || *s == '\r' || *s == '\n') s++;
    for (; *s && i < n - 2; s++) {
        char c = *s == '\r' || *s == '\n' ? ' ' : *s;
        if (c == ' ' && col >= width) { o[i++] = '\n'; col = 0; continue; }
        o[i++] = c; col++;
    }
    o[i] = 0;
}
static void unwrap(const char *s, char *o, int n) {
    int i = 0;
    for (; *s && i < n - 1; s++) { char c = *s == '\r' || *s == '\n' ? ' ' : *s; if (c == ' ' && i && o[i - 1] == ' ') continue; o[i++] = c; }
    while (i && o[i - 1] == ' ') i--;
    o[i] = 0;
}

/* a shot's sprite made again from its drawing with these settings (the drawing read once and kept); cx: the shrink job
   that made it, for its grid (NULL: not shrunk here, no grid) */
static void set_res(Shot *s, const unsigned char *px, int w, int h, LONG gen, const ShrinkCtx *cx) {
    EnterCriticalSection(&S.cs);
    if (s->rw * s->rh != w * h || !s->res) { free(s->res); s->res = xmalloc((size_t)w * h * 4); }
    memcpy(s->res, px, (size_t)w * h * 4); s->rw = w; s->rh = h; s->gen = gen; s->rver++;
    if (cx) shrink_grid_info(cx, &s->gcx, &s->gcy, &s->gstars); else { s->gcx = s->gcy = 0; s->gstars = -1; }
    LeaveCriticalSection(&S.cs);
}
/* a shrink job's own context: the palette copied whole under the lock (never half old, half new) */
static void job_ctx(ShrinkCtx *cx) {
    shrink_ctx_init(cx);
    EnterCriticalSection(&S.cs); shrink_ctx_palette(cx, S.pal, S.npal); LeaveCriticalSection(&S.cs);
}
/* the picture a drawing is shrunk to: its box sets the sprite's place, its colours the palette */
static const unsigned char *fitpic(int src) { return src == FROM_UP && S.has_up ? S.upfit : S.orig; }
/* the picture shrink() fits a drawing into, and its size: an upright drawing into the upright picture's own box at
   32 x 32 (A17: the 16 x 16 box snapped it to even pixels), the size setting kept: 32 x 32 is that box's own size,
   16 x 16 a custom 16 x 16 */
static const unsigned char *fit_for(int src, ShrinkOpt *oo, int *w, int *h) {
    if (src == FROM_UP && S.has_up) {
        if (oo->size == SZ_32) oo->size = SZ_16;
        else if (oo->size == SZ_16) { oo->size = SZ_CUSTOM; oo->cw = 16; oo->ch = 16; }
        *w = *h = 32; return S.upfit32;
    }
    *w = *h = 16; return S.orig;
}
/* Outline auto decided here: the box fitpic gives for an upright drawing has no black in it, so the upright picture
   itself is asked (the same rule, shrink.c orig_outlined) */
static void outline_for(ShrinkOpt *o, int src) {
    if (o->outline != O_AUTO) return;
    o->outline = (src == FROM_UP && S.has_up ? orig_outlined(S.up, 32, 32) : orig_outlined(S.orig, 16, 16)) ? O_BLACK4 : O_NONE;
}
/* what shrink() is given for a shot: the settings with the model's own keys, the outline decided, and the picture it
   is fitted into, and the job's own context (the palette, job_ctx). reshape_one and Keep's recipe (pick/replay.c) both
   come here, so a recipe is what the sprite was made with, its palette included */
static const unsigned char *shot_shrink_args(const Shot *s, const ShrinkOpt *o, ShrinkOpt *oo, int *fw, int *fh, ShrinkCtx *cx) {
    job_ctx(cx);
    *oo = *o;
    if (s->model >= 0 && s->model < S.nm && S.m[s->model].shrink[0]) model_shrink_apply(oo, S.m[s->model].shrink);   /* Iris's own keys */
    outline_for(oo, s->src);
    return fit_for(s->src, oo, fw, fh);
}
/* the drawings' cut-outs (shrink.h ShrinkCut, w5c 2026-12-05): a settings change cuts each drawing out once, not on
   every change. Keyed on the drawing's load number (Shot.dseq, never used again for another drawing, so a drawing
   freed and another read to the same address never finds the old one). At most CUT_N kept and CUT_MAX bytes; the one
   used longest ago goes first. A job takes its entry out while it shrinks and puts it back after (CUT_LOCK) */
#define CUT_N 48
#define CUT_MAX ((size_t)128 << 20)
static struct { LONG dseq; unsigned used; ShrinkCut c; } CUTS[CUT_N];
static SRWLOCK CUT_LOCK = SRWLOCK_INIT; static volatile LONG CUT_SEQ; static unsigned CUT_TICK;
static void cut_take(LONG dseq, ShrinkCut *c) {
    int i; memset(c, 0, sizeof *c);
    if (!dseq) return;
    AcquireSRWLockExclusive(&CUT_LOCK);
    for (i = 0; i < CUT_N; i++) if (CUTS[i].dseq == dseq) { *c = CUTS[i].c; memset(&CUTS[i], 0, sizeof CUTS[i]); break; }
    ReleaseSRWLockExclusive(&CUT_LOCK);
}
static void cut_put(LONG dseq, ShrinkCut *c) {
    int i, at = -1; size_t total = c->ok ? (size_t)c->cw * c->chh * 4 : 0;
    if (!dseq || total > CUT_MAX) { free(c->crop); return; }
    AcquireSRWLockExclusive(&CUT_LOCK);
    for (i = 0; i < CUT_N; i++) if (CUTS[i].dseq == dseq) { free(CUTS[i].c.crop); memset(&CUTS[i], 0, sizeof CUTS[i]); }     /* never two */
    for (;;) {      /* room: a free entry and the bytes, else the one used longest ago dropped */
        int old = -1; size_t have = 0;
        for (i = 0; i < CUT_N; i++) if (CUTS[i].dseq) { have += CUTS[i].c.ok ? (size_t)CUTS[i].c.cw * CUTS[i].c.chh * 4 : 0; if (old < 0 || CUTS[i].used < CUTS[old].used) old = i; } else if (at < 0) at = i;
        if (at >= 0 && have + total <= CUT_MAX) break;
        free(CUTS[old].c.crop); memset(&CUTS[old], 0, sizeof CUTS[old]); at = -1;
    }
    CUTS[at].dseq = dseq; CUTS[at].used = ++CUT_TICK; CUTS[at].c = *c;
    ReleaseSRWLockExclusive(&CUT_LOCK);
}
static void reshape_one(int item, Shot *s, const ShrinkOpt *o, LONG gen) {
    unsigned char *out; int W, H;      /* its own buffer: the reshaper and the drawing thread both come here (review A1) */
    if (!s->drw) {
        char p[MAX_PATH]; int n; shotpath(item, s, 0, p, sizeof p);
        InterlockedIncrement(&BN_DRWLOAD);
        if (!(s->drw = stbi_load(p, &s->dw, &s->dh, &n, 3))) { vlog(VLOG_WARN, "shrink", "no drawing %s", p); s->gen = gen; return; }
        s->dseq = InterlockedIncrement(&CUT_SEQ);
    }
    { ShrinkOpt oo; int fw, fh; ShrinkCtx cx; ShrinkCut kc; LONG dseq = s->dseq; const unsigned char *fp = shot_shrink_args(s, o, &oo, &fw, &fh, &cx);
      shrink_size(&oo, fw, fh, &W, &H);      /* as shrink() works it out: after the model's own keys (a shrink line may set size / cw / ch) and fit_for (w5a) */
      out = xmalloc(128 * 128 * 4);
      cut_take(dseq, &kc); cx.cut = dseq ? &kc : NULL;
      if (shrink(&cx, s->drw, s->dw, s->dh, fp, fw, fh, &oo, out)) set_res(s, out, W, H, gen, &cx); else s->gen = gen;
      cut_put(dseq, &kc);
      free(out); }
}
/* the reshaper's thread: its item is fixed when it starts (never S.item, which choose() changes), and stop_reshape
   waits for it to end before the rounds it works on are freed (review A2) */
static HANDLE RS_TH; static int RS_ITEM;
/* the drawings kept in memory: the shown round's, and the round shown before it up to RS_PREV_MAX bytes, so going
   back to it reads none again (w5c); the rest freed. RS_LAST / RS_PREV: the rounds the reshaper saw shown last */
#define RS_PREV_MAX ((size_t)128 << 20)
static int RS_LAST = -1, RS_PREV = -1, RS_FOR = -1;
static void cut_keep_only(void) {     /* the kept cut-outs of drawings no longer in memory dropped */
    int i, r, j;
    AcquireSRWLockExclusive(&CUT_LOCK);
    for (i = 0; i < CUT_N; i++) if (CUTS[i].dseq) {
        int held = 0;
        for (r = 0; r < S.nr && !held; r++) for (j = 0; j < S.r[r].n && !held; j++) held = S.r[r].s[j].drw && S.r[r].s[j].dseq == CUTS[i].dseq;
        if (!held) { free(CUTS[i].c.crop); memset(&CUTS[i], 0, sizeof CUTS[i]); }
    }
    ReleaseSRWLockExclusive(&CUT_LOCK);
}
static DWORD WINAPI rs_worker(LPVOID arg) {
    (void)arg;
    for (;;) {
        ShrinkOpt o; LONG gen; int cur, i, r, did = 0, item = RS_ITEM; size_t prev = 0;
        EnterCriticalSection(&S.cs); o = S.opt; gen = S.optgen; cur = S.cur; LeaveCriticalSection(&S.cs);
        if (S.rs_abort) break;
        if (RS_FOR != item) { RS_FOR = item; RS_LAST = RS_PREV = -1; }
        if (cur != RS_LAST) { RS_PREV = RS_LAST; RS_LAST = cur; }
        for (r = 0; r < S.nr; r++) if (r != cur) for (i = 0; i < S.r[r].n; i++) {     /* the shown round's drawings kept, and the one before's */
            Shot *s = &S.r[r].s[i];
            if (s->drw && s->st != ST_DRAW && !(S.busy && r == S.drawing_round)) {
                if (r == RS_PREV && prev + (size_t)s->dw * s->dh * 3 <= RS_PREV_MAX) { prev += (size_t)s->dw * s->dh * 3; continue; }
                EnterCriticalSection(&S.cs); stbi_image_free(s->drw); s->drw = NULL; LeaveCriticalSection(&S.cs); }
        }
        cut_keep_only();
        if (cur < S.nr) for (i = 0; i < S.r[cur].n; i++) {
            Shot *s = &S.r[cur].s[i];
            if (S.rs_abort || S.optgen != gen || S.cur != cur) break;
            if (s->st != ST_DONE || s->gen == gen) continue;
            reshape_one(item, s, &o, gen); did = 1;
            if (S.wnd) PostMessageA(S.wnd, WM_APP, 0, 0);
        }
        if (!did && S.optgen == gen && S.cur == cur) break;
    }
    InterlockedExchange(&S.rs_busy, 0);
    if (S.wnd) PostMessageA(S.wnd, WM_APP, 0, 0);
    return 0;
}
static void kick_reshape(void) {
    HANDLE th;
    if (InterlockedCompareExchange(&S.rs_busy, 1, 0) != 0) return;      /* running: it sees the change itself */
    S.rs_abort = 0; RS_ITEM = S.item;
    if (RS_TH) { CloseHandle(RS_TH); RS_TH = NULL; }      /* the last one has ended (rs_busy was 0) */
    th = CreateThread(NULL, 0, rs_worker, NULL, 0, NULL);
    if (th) RS_TH = th; else InterlockedExchange(&S.rs_busy, 0);
}
static void stop_reshape(void) {
    S.rs_abort = 1;
    if (RS_TH) { WaitForSingleObject(RS_TH, INFINITE); CloseHandle(RS_TH); RS_TH = NULL; }
    InterlockedExchange(&S.rs_busy, 0);
}
/* the pictures' Windows bitmaps: only the shown round keeps them. Each cell's bitmap was kept until the item changed,
   rounds browsed past too: 200 rounds of 40 come near Windows' 10,000 GDI objects a process, and cells go blank (w5a).
   Called on the UI thread each frame; when the shown round changes, the other rounds' bitmaps go (and GUICy's copies).
   The frame makes a cell's bitmap again from its picture (s->res) when it is shown. */
static void rounds_trim(void) {
    static int was_cur = -1, was_nr = -1, was_item = -1; int i, j;
    if (S.cur == was_cur && S.nr == was_nr && S.item == was_item) return;
    EnterCriticalSection(&S.cs);
    for (i = 0; i < S.nr; i++) if (i != S.cur) for (j = 0; j < S.r[i].n; j++) {
        Shot *s = &S.r[i].s[j];
        if (s->bm) { gyf_forget(s->bm); DeleteObject(s->bm); s->bm = NULL; s->bmgen = 0; }
    }
    LeaveCriticalSection(&S.cs);
    was_cur = S.cur; was_nr = S.nr; was_item = S.item;
}
static void free_rounds(void) {
    int i, j;
    stop_reshape();
    for (i = 0; i < S.nr; i++) for (j = 0; j < S.r[i].n; j++) { Shot *s = &S.r[i].s[j]; if (s->bm) DeleteObject(s->bm); free(s->res); if (s->drw) stbi_image_free(s->drw); memset(s, 0, sizeof *s); }
    S.nr = 0; S.cur = 0; S.sel = -1; S.pv_for = -1;
    if (S.pv_draw) DeleteObject(S.pv_draw); if (S.pv_small) DeleteObject(S.pv_small);
    S.pv_draw = S.pv_small = NULL;
}
static int seed_used(unsigned seed) {
    int i, j;
    for (i = 0; i < S.nr; i++) for (j = 0; j < S.r[i].n; j++) if (S.r[i].s[j].seed == seed) return 1;
    return 0;
}
static void read_kept(int item) {
    char p[MAX_PATH], *t; itemdir(item, p, sizeof p); strcat(p, "\\kept.txt");
    S.keptinfo[0] = 0;
    if ((t = read_all(p, NULL))) { char *e = strpbrk(t, "\r\n"); if (e) *e = 0; snprintf(S.keptinfo, sizeof S.keptinfo, "Kept: %s", t); free(t); }
}
/* the description for what the models are given: desc-upright.txt for the upright picture, desc.txt for the others */
static void desc_path(int item, int from, char *p, int n) { itemdir(item, p, n); strcat(p, from == FROM_UP ? "\\desc-upright.txt" : "\\desc.txt"); }
/* a description made to fit the upright picture: the lying words swapped for standing ones (the models follow the
   words over the picture, so "lying diagonally" draws the sword diagonal again), else a sentence saying it stands */
static void swap_all(char *s, size_t n, const char *from, const char *to) {
    char *q = s; size_t lf = strlen(from), lt = strlen(to);
    while ((q = strstr(q, from))) {
        if (strlen(s) - lf + lt + 1 > n) return;
        memmove(q + lt, q + lf, strlen(q + lf) + 1); memcpy(q, to, lt); q += lt;
    }
}
static void upright_words(const char *in, char *out, size_t n) {
    static const char *SW[][2] = {
        { "lying diagonally", "standing straight upright" }, { "lies diagonally", "stands straight upright" },
        { "from the upper left to the lower right", "from the top to the bottom" },
        { "from the upper right to the lower left", "from the top to the bottom" },
        { "from the lower right to the upper left", "from the bottom to the top" },
        { "from the lower left to the upper right", "from the bottom to the top" },
        { "at the upper left", "at the top" }, { "at the lower right", "at the bottom" },
        { "at the upper right", "at the top" }, { "at the lower left", "at the bottom" },
        { "to the lower right", "to the bottom" }, { "to the lower left", "to the bottom" },
        { "to the upper left", "to the top" }, { "to the upper right", "to the top" },
        { "the upper left", "the top" }, { "the upper right", "the top" },
        { "the lower right", "the bottom" }, { "the lower left", "the bottom" },
        { "upper left", "top" }, { "upper right", "top" }, { "lower right", "bottom" }, { "lower left", "bottom" },
        { "diagonally", "upright" }, { "diagonal", "upright" },
        { "picture's length", "picture's height" } };
    size_t i;
    snprintf(out, n, "%s", in);
    if (!strstr(out, "diagonal")) {
        size_t l = strlen(out); while (l && (out[l - 1] == ' ' || out[l - 1] == '\n' || out[l - 1] == '\r')) out[--l] = 0;
        snprintf(out + l, n - l, "%sIt stands straight upright.", !l ? "" : strchr(".!?", out[l - 1]) ? " " : ". ");
        return;
    }
    for (i = 0; i < sizeof SW / sizeof SW[0]; i++) swap_all(out, n, SW[i][0], SW[i][1]);
}
/* a word left in an upright description that still says it lies tilted (review A8) */
static const char *tilt_word(const char *t) {
    static const char *W[] = { "upper left", "upper right", "lower left", "lower right", "diagonal", "lying", "slant", "tilted" };
    size_t i; for (i = 0; i < sizeof W / sizeof W[0]; i++) if (strstr(t, W[i])) return W[i];
    return NULL;
}
/* the description box as it was loaded, and the file it belongs to: save_typed writes the box there when it was changed
   (the set or the item may have changed since, so never "the current item's file") */
static char DESC_WAS[4096], DESC_FILE[MAX_PATH];
static void load_desc_text(int item) {
    char p[MAX_PATH], *t;
    desc_path(item, S.from, p, sizeof p);
    if (!(t = read_all(p, NULL)) && S.from == FROM_UP) {
        /* no upright description yet: the other one made upright (saved as desc-upright.txt when a round starts) */
        char *o = NULL; desc_path(item, FROM_TOOL, p, sizeof p);
        if ((o = read_all(p, NULL)) || S.desc[item]) {
            const char *src = o ? o : S.desc[item]; size_t n = strlen(src) + 200; t = xmalloc(n); upright_words(src, t, n); free(o);
            S.desc_made = 1; S.desc_word = tilt_word(t);
        }
    }
    if (t) { wrap(t, S.descbuf, sizeof S.descbuf, 34); free(t); }
    else if (S.desc[item]) wrap(S.desc[item], S.descbuf, sizeof S.descbuf, 34);
    else S.descbuf[0] = 0;
    snprintf(DESC_WAS, sizeof DESC_WAS, "%s", S.descbuf); desc_path(item, S.from, DESC_FILE, sizeof DESC_FILE);
}
static const char *FROM_NAMES[] = { "tool", "upright", "original" };
/* the start settings a new folder begins with (the user's pick, 2026-12-01; plan A2: Grid snap + clean-up keeps half
   the stray pixels away, and the original's small colours kept 9 to 18 points more often). Lanczos stays the standard
   (shrink_defaults, what --shrinkcheck proves), one click away. */
static void start_set(ShrinkOpt *o) {
    shrink_defaults(o);
    shrink_set(o, "method", M_GRID); shrink_set(o, "orphans", 1); shrink_set(o, "jaggies", 1); shrink_set(o, "accents", 1);
    shrink_set(o, "othin", 1);    /* the user, 2026-12-01: the outline one pixel thick (thick edge pixels 7-13 % -> 0) */
}
static void save_from(int item) {
    char p[MAX_PATH]; itemdir(item, p, sizeof p); mkdirs(p); strcat(p, "\\from.txt");
    write_all(p, FROM_NAMES[S.from], strlen(FROM_NAMES[S.from]));
}
/* the upright picture made here: Auto (only when the original lies tilted; the tilt measured), turned 45 right or
   left, or Off; Classic (blade centre between two pixel columns) or Centred; the grip as it is or one pixel slimmer */
enum { UPM_AUTO, UPM_RIGHT, UPM_LEFT, UPM_OFF };
static const char *UPM_WORDS[] = { "auto", "right", "left", "off" };
static void up_settings(int item, int save) {
    char p[MAX_PATH], *t; static const char *SL[] = { "off", "sword", "shaft" };
    itemdir(item, p, sizeof p);
    if (save) mkdirs(p);
    strcat(p, "\\upright.txt");
    if (save) {
        char s[96];
        snprintf(s, sizeof s, "mode=%s style=%s slim=%s\n", UPM_WORDS[S.up_mode], S.up_style ? "centred" : "classic", SL[S.up_slim]);
        write_all(p, s, strlen(s)); return;
    }
    S.up_mode = UPM_AUTO; S.up_style = 0; S.up_slim = UP_SLIM_OFF;
    if ((t = read_all(p, NULL))) {
        char *w; int i;
        for (w = strtok(t, " \r\n"); w; w = strtok(NULL, " \r\n")) {
            if (!strncmp(w, "mode=", 5)) for (i = 0; i < 4; i++) if (!strcmp(w + 5, UPM_WORDS[i])) S.up_mode = i;
            if (!strncmp(w, "style=", 6)) S.up_style = !strcmp(w + 6, "centred");
            if (!strncmp(w, "slim=", 5)) for (i = 0; i < 3; i++) if (!strcmp(w + 5, SL[i])) S.up_slim = i;
        }
        free(t);
    }
}
/* made from the original with the item's settings into S.up (and NNN\upright.png); 0 = none (with the reason) */
static int up_make(int item) {
    UprightOpt o; char p[MAX_PATH]; double t, el; int tl, b0, b1, b2, b3;
    if (S.up_mode == UPM_OFF) { snprintf(S.up_note, sizeof S.up_note, "(turned off)"); return 0; }
    if (!bbox_a(S.orig, 16, 16, 1, &b0, &b1, &b2, &b3)) { snprintf(S.up_note, sizeof S.up_note, "(no original)"); return 0; }
    upright_defaults(&o); o.centred = S.up_style; o.slim = S.up_slim;
    if (S.up_mode == UPM_AUTO) {
        if (!upright_measure(S.orig, 16, 16, &t, &el, &tl) || !tl) { snprintf(S.up_note, sizeof S.up_note, "(not tilted)"); return 0; }
    } else { o.auto_turn = 0; o.turn = S.up_mode == UPM_RIGHT ? 45 : -45; }
    if (!upright_make(S.orig, 16, 16, &o, S.up, &S.up_turn, NULL)) { snprintf(S.up_note, sizeof S.up_note, "(could not make it)"); return 0; }
    itemdir(item, p, sizeof p); mkdirs(p); strcat(p, "\\upright.png");
    if (!stbi_write_png(p, 32, 32, 4, S.up, 32 * 4)) vlog(VLOG_WARN, "upright", "could not write %s", p);
    vlog(VLOG_INFO, "upright", "%03d stood upright: turned %.1f degrees, %s%s", item, S.up_turn, S.up_style ? "centred" : "classic", S.up_slim ? ", grip slimmed" : "");
    return 1;
}
/* the upright picture: the first upright = folder with NNN.png at 32 x 32 (hand-made, always wins), else NNN\upright.png
   made here before (kept, so a hand touch-up there stays until Remake), else made now. Then its box at 16 x 16 filled
   with the original's colours: the shrink takes only a box and a colour set from the picture it fits to */
static void load_upright(int item, int remake) {
    char p[MAX_PATH]; int i, w, h, x0, y0, x1, y1, x, y, nc = 0, k = 0; unsigned char *d, cols[256][3];
    S.has_up = S.up_hand = 0; S.up_turn = 0; S.up_note[0] = 0; memset(S.upfit, 0, sizeof S.upfit); memset(S.upfit32, 0, sizeof S.upfit32);
    for (i = 0; i < N_UPRIGHT && !S.has_up; i++) {
        snprintf(p, sizeof p, "%s\\%03d.png", P_UPRIGHT[i], item);
        if (!exists(p) || !(d = load_rgba(p, &w, &h))) continue;
        if (w == 32 && h == 32) { memcpy(S.up, d, sizeof S.up); S.has_up = S.up_hand = 1; }
        else vlog(VLOG_WARN, "pick", "%s is %d x %d, not 32 x 32: not used", p, w, h);
        stbi_image_free(d);
    }
    if (!S.has_up) {
        up_settings(item, 0);
        itemdir(item, p, sizeof p); strcat(p, "\\upright.png");
        if (!remake && S.up_mode != UPM_OFF && exists(p) && (d = load_rgba(p, &w, &h))) {
            if (w == 32 && h == 32) {
                double t, el; int tl;
                memcpy(S.up, d, sizeof S.up); S.has_up = 1;
                if (S.up_mode == UPM_AUTO) { upright_measure(S.orig, 16, 16, &t, &el, &tl); S.up_turn = -t; } else S.up_turn = S.up_mode == UPM_RIGHT ? 45 : -45;
            }
            stbi_image_free(d);
        }
        if (!S.has_up) S.has_up = up_make(item);
    }
    if (!S.has_up || !bbox_a(S.up, 32, 32, 127, &x0, &y0, &x1, &y1)) { S.has_up = 0; return; }
    for (i = 0; i < 256 && nc < 256; i++) if (S.orig[i * 4 + 3] >= 128) { cols[nc][0] = S.orig[i * 4]; cols[nc][1] = S.orig[i * 4 + 1]; cols[nc][2] = S.orig[i * 4 + 2]; nc++; }
    if (!nc) for (i = 0; i < 1024 && nc < 256; i++) if (S.up[i * 4 + 3] >= 128) { cols[nc][0] = S.up[i * 4]; cols[nc][1] = S.up[i * 4 + 1]; cols[nc][2] = S.up[i * 4 + 2]; nc++; }
    for (y = y0 / 2; y < (y1 + 1) / 2 && y < 16; y++) for (x = x0 / 2; x < (x1 + 1) / 2 && x < 16; x++) {
        unsigned char *o = S.upfit + (y * 16 + x) * 4;
        o[0] = cols[k % nc][0]; o[1] = cols[k % nc][1]; o[2] = cols[k % nc][2]; o[3] = 255; k++;
    }
    for (k = 0, y = y0; y <= y1 && y < 32; y++) for (x = x0; x <= x1 && x < 32; x++) {     /* the exact box, x1 and y1 included (A17) */
        unsigned char *o = S.upfit32 + (y * 32 + x) * 4;
        o[0] = cols[k % nc][0]; o[1] = cols[k % nc][1]; o[2] = cols[k % nc][2]; o[3] = 255; k++;
    }
    vlog(VLOG_INFO, "upright", "%03d: the upright picture's box x %d-%d y %d-%d (of 32); on the 16 grid it was x %d-%d y %d-%d",
         item, x0, x1, y0, y1, x0 / 2 * 2, (x1 + 1) / 2 * 2 - 1, y0 / 2 * 2, (y1 + 1) / 2 * 2 - 1);
}
