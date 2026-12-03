/* pick/replay.c: recipe replay (MCP review 2026-12-02, item 19): "the same again" for a kept sprite.
   Keep writes a recipe under the first line of NNN\kept.txt (an export keep: export\NNN_..._sSEED.recipe.txt beside
   its picture): everything shrink() was given, so the sprite can be made again from its stored drawing after the
   shrink code changed, and compared with the kept file.
     recipe: 1
     item: 004                    model: klein          seed: 123
     drawing: 004\klein-s123.png  (relative to the set's work folder)      drawing_sha: SHA-256 of that file
     size: 32x32                  (the sprite's size)
     opt: size=1 cw=32 ...        every shrink setting as shrink() got it (the model's own keys and Outline auto done)
     fit: 16x16 HEX               the picture the drawing was fitted into (RGBA), the original or the upright one
     palette: HEX                 (only with colours=7) the palette shrink() mapped to
     png: rgba | indexed HEX      how the file was written; indexed: the colour order it followed
     file: PATH                   the kept file (the first game folder's, or the export)      file_sha: its SHA-256
   Older kept.txt files have the first line only: they cannot be replayed exactly (no model id, drawing source, fit
   picture, palette or file path), and the replay says so.
     voxup --replay SETDIR ITEM [--out FILE]    one item: the SHA-256 of the sprite made again, equal to the kept file?
     voxup --replayall SETDIR [--out DIR]       every kept item: "N replayed, M equal, K differ, J missing drawing"
   Nothing is written without --out, and --out is refused inside the set, the work folder or a game folder. */
static void hex_add(Buf *b, const unsigned char *p, size_t n) {
    static const char H[] = "0123456789abcdef"; size_t i; char c[2];
    for (i = 0; i < n; i++) { c[0] = H[p[i] >> 4]; c[1] = H[p[i] & 15]; buf_add(b, c, 2); }
}
static int hex_get(const char *h, unsigned char *o, int max) {      /* bytes read; stops at the first non-hex pair */
    int n = 0;
    while (n < max && isxdigit((unsigned char)h[0]) && isxdigit((unsigned char)h[1])) {
        unsigned v; sscanf(h, "%2x", &v); o[n++] = (unsigned char)v; h += 2; }
    return n;
}
static int sha256_of_file(const char *p, char hex[65]) {
    size_t n; char *t = read_all(p, &n); int ok;
    if (!t) { hex[0] = 0; return 0; }
    ok = sha256_mem(t, n, hex); free(t); return ok;
}
static void recipe_make(Buf *b, const Shot *s, int item, int rw, int rh, const unsigned char *order, int norder) {
    char l[400], dp[MAX_PATH], hx[65]; ShrinkOpt oo; ShrinkCtx cx; int fw, fh, i, v; const unsigned char *fp = shot_shrink_args(s, &S.opt, &oo, &fw, &fh, &cx);
    shotpath(item, s, 0, dp, sizeof dp); sha256_of_file(dp, hx);
    snprintf(l, sizeof l, "recipe: 1\r\nitem: %03d\r\nmodel: %s\r\nseed: %u\r\ndrawing: %03d\\%s-s%u.png\r\ndrawing_sha: %s\r\nsize: %dx%d\r\nopt:",
             item, S.m[s->model].id, s->seed, item, S.m[s->model].id, s->seed, hx[0] ? hx : "-", rw, rh); buf_str(b, l);
    for (i = 0; SHRINK_KEYS[i]; i++) if (shrink_get(&oo, SHRINK_KEYS[i], &v)) { snprintf(l, sizeof l, " %s=%d", SHRINK_KEYS[i], v); buf_str(b, l); }
    snprintf(l, sizeof l, "\r\nfit: %dx%d ", fw, fh); buf_str(b, l); hex_add(b, fp, (size_t)fw * fh * 4);
    if (oo.colours == C_PALETTE) { buf_str(b, "\r\npalette: "); hex_add(b, cx.pal, (size_t)cx.npal * 3); }   /* the job's own palette (ShrinkCtx) */
    buf_str(b, order ? "\r\npng: indexed " : "\r\npng: rgba"); if (order) hex_add(b, order, (size_t)norder * 3);
    buf_str(b, "\r\n");
}
static void recipe_file(Buf *b, const char *path) {
    char l[MAX_PATH + 100], hx[65];
    sha256_of_file(path, hx);
    snprintf(l, sizeof l, "file: %s\r\nfile_sha: %s\r\n", path, hx[0] ? hx : "-"); buf_str(b, l);
}

/* ---------------------------------------------------------------- the replay */
static int recipe_field(const char *t, const char *key, char *o, size_t n) {
    char k[40]; const char *q, *e; size_t len;
    snprintf(k, sizeof k, "\n%s: ", key);
    if (!(q = strstr(t, k))) { if (n) o[0] = 0; return 0; }
    q += strlen(k); e = q + strcspn(q, "\r\n"); len = (size_t)(e - q); if (len >= n) len = n - 1;
    memcpy(o, q, len); o[len] = 0; return 1;
}
enum { RP_EQUAL, RP_DIFFER, RP_NODRAW, RP_OLD, RP_BAD };
/* one recipe made again: the PNG bytes as Keep would write them (*png, the caller frees), its SHA-256, the result and why */
static int replay_one(const char *setdir, const char *t, Buf *png, char hex[65], char *why, size_t wn) {
    char f[40000], dp[MAX_PATH], kf[MAX_PATH], ksha[65], dsha[65], hx2[65], *tok, *sv = NULL; unsigned char *fit, pal[256 * 3], ord[256 * 3], *out, *d;
    int fw = 0, fh = 0, W = 0, H = 0, dw, dh, n, np, no = 0, indexed, r = RP_EQUAL, bad = 0; ShrinkOpt so; ShrinkCtx rc; size_t kn = 0; char *kb; const char *note = "";
    hex[0] = 0; why[0] = 0;
    if (!strstr(t, "\nrecipe: ") && strncmp(t, "recipe: ", 8)) {
        snprintf(why, wn, "kept before recipes were recorded (2026-12-03): no model id, drawing source, fit picture, palette or file path, so it cannot be made again exactly");
        return RP_OLD; }
    {   char tt[32]; recipe_field(t, "size", tt, sizeof tt); if (sscanf(tt, "%dx%d", &W, &H) != 2 || W < 1 || H < 1 || W > 128 || H > 128) { snprintf(why, wn, "the recipe has no size"); return RP_BAD; } }
    recipe_field(t, "drawing", f, sizeof f); snprintf(dp, sizeof dp, "%s\\%s", setdir, f);
    if (!(d = stbi_load(dp, &dw, &dh, &n, 3))) { snprintf(why, wn, "the drawing %s is gone", dp); return RP_NODRAW; }
    recipe_field(t, "drawing_sha", dsha, sizeof dsha);
    if (sha256_of_file(dp, hx2) && dsha[0] && dsha[0] != '-' && strcmp(hx2, dsha)) note = " (the drawing file changed after Keep)";
    shrink_defaults(&so); recipe_field(t, "opt", f, sizeof f);
    for (tok = strtok_s(f, " ", &sv); tok; tok = strtok_s(NULL, " ", &sv)) { char k[40]; int v;
        if (sscanf(tok, "%39[^=]=%d", k, &v) != 2 || !shrink_set(&so, k, v)) { if (!bad++) snprintf(why, wn, "the setting %s is not known to this voxup", tok); } }
    recipe_field(t, "fit", f, sizeof f);
    fit = xmalloc(64 * 64 * 4);
    if (sscanf(f, "%dx%d", &fw, &fh) != 2 || fw < 1 || fh < 1 || fw > 64 || fh > 64 || !strchr(f, ' ') || hex_get(strchr(f, ' ') + 1, fit, fw * fh * 4) != fw * fh * 4) {
        free(fit); stbi_image_free(d); snprintf(why, wn, "the recipe's fit picture is not whole"); return RP_BAD; }
    shrink_ctx_init(&rc);          /* this replay's own context: the recipe's palette */
    if (recipe_field(t, "palette", f, sizeof f)) { np = hex_get(f, pal, 256 * 3) / 3; shrink_ctx_palette(&rc, pal, np); }
    recipe_field(t, "png", f, sizeof f); indexed = !strncmp(f, "indexed", 7);
    if (indexed) no = hex_get(f + 7 + (f[7] == ' '), ord, 256 * 3) / 3;
    out = xmalloc(128 * 128 * 4); memset(out, 0, 128 * 128 * 4);
    if (!shrink(&rc, d, dw, dh, fit, fw, fh, &so, out)) { free(out); free(fit); stbi_image_free(d); snprintf(why, wn, "nothing to cut out of the drawing now%s", note); return RP_DIFFER; }
    stbi_image_free(d); free(fit);
    {   int nc; if (!indexed || !png_indexed_by(out, W, H, ord, no, png, &nc)) {
            if (indexed) { free(png->p); memset(png, 0, sizeof *png); if (!bad++) snprintf(why, wn, "kept as an indexed PNG, but the new sprite has more than 256 colours or half-clear pixels"); }
            stbi_write_png_to_func(png_cb, png, W, H, 4, out, W * 4); } }
    sha256_mem(png->p, png->n, hex);
    recipe_field(t, "file", kf, sizeof kf); recipe_field(t, "file_sha", ksha, sizeof ksha);
    kb = kf[0] ? read_all(kf, &kn) : NULL;
    if (kb) { char khex[65]; sha256_mem(kb, kn, khex);
        if (strcmp(khex, hex)) {
            int kw, kh, kc; unsigned char *kp = stbi_load_from_memory((const unsigned char *)kb, (int)kn, &kw, &kh, &kc, 4); r = RP_DIFFER;
            if (!strcmp(ksha, hex)) snprintf(why, wn, "the kept file was changed after Keep; the replay equals what Keep wrote (SHA recorded)");
            else if (!kp) snprintf(why, wn, "the kept file %s is not a picture", kf);
            else if (kw != W || kh != H) snprintf(why, wn, "the sprite is %d x %d now, the kept file %d x %d", W, H, kw, kh);
            else { int i, nd = 0; for (i = 0; i < W * H; i++) nd += memcmp(kp + i * 4, out + i * 4, 4) != 0;
                if (nd) snprintf(why, wn, "%d of %d pixels differ%s", nd, W * H, note);
                else snprintf(why, wn, "the same pixels, but the PNG bytes differ (how the file is written)"); }
            if (kp) stbi_image_free(kp); }
        free(kb); }
    else if (ksha[0] && ksha[0] != '-') {
        if (strcmp(ksha, hex)) { r = RP_DIFFER; snprintf(why, wn, "the kept file %s is gone, and the replay differs from the SHA recorded at Keep%s", kf, note); }
        else snprintf(why, wn, "the kept file %s is gone; compared with the SHA recorded at Keep", kf); }
    else { r = RP_BAD; snprintf(why, wn, "the recipe names no kept file to compare with"); }
    if (r == RP_EQUAL && bad) r = RP_DIFFER;
    free(out);
    return r;
}
/* the full path, for comparing folders */
static void full_path(const char *p, char *o) {
    size_t n; if (!GetFullPathNameA(p, MAX_PATH, o, NULL)) snprintf(o, MAX_PATH, "%s", p);
    n = strlen(o); while (n > 3 && (o[n - 1] == '\\' || o[n - 1] == '/')) o[--n] = 0;
}
static int path_inside(const char *p, const char *dir) {      /* p is dir or inside it (both full) */
    size_t n = strlen(dir);
    return n && !_strnicmp(p, dir, n) && (p[n] == 0 || p[n] == '\\' || dir[n - 1] == '\\');
}
/* --out never goes into the set, the work folder, a game folder (voxup.ini) or the kept file's own folder */
static int out_refused(const char *out, const char *setdir, const char *kept) {
    char o[MAX_PATH], d[MAX_PATH]; int i;
    full_path(out, o);
    full_path(setdir, d); if (path_inside(o, d)) return 1;
    full_path(WORK, d); if (path_inside(o, d)) return 1;
    for (i = 0; i < N_GAME; i++) { full_path(GAMEDIRS[i], d); if (path_inside(o, d)) return 1; }
    if (kept && kept[0]) { char *e; full_path(kept, d); if ((e = strrchr(d, '\\'))) *e = 0; if (path_inside(o, d)) return 1; }
    return 0;
}
static const char *const RP_WORD[] = { "equal", "DIFFER", "MISSING DRAWING", "OLD RECORD", "BAD RECIPE" };
static int replay_cli(int argc, char **argv) {
    const char *setdir, *out = NULL; int i, all = !strcmp(argv[1], "--replayall"), item = -1;
    for (i = all ? 3 : 4; i < argc; i++) if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
    if (argc < (all ? 3 : 4) || (!all && !isdigit((unsigned char)argv[3][0]))) {
        fprintf(stderr, "voxup --replay SETDIR ITEM [--out FILE]\nvoxup --replayall SETDIR [--out DIR]\n"); return 255; }
    setdir = argv[2]; if (!all) item = atoi(argv[3]);
    if (out && out_refused(out, setdir, NULL)) { fprintf(stderr, "--out %s is inside the set, the work folder or a game folder: refused (a replay never writes there)\n", out); return 255; }
    if (out && all) mkdirs(out);
    {   int nrep = 0, neq = 0, ndiff = 0, nmiss = 0, nold = 0, nbad = 0; char p[MAX_PATH], pat[MAX_PATH], *names[2048]; int nn = 0, k;
        WIN32_FIND_DATAA fd; HANDLE h;
        /* the recipes: NNN\kept.txt, then export\*.recipe.txt */
        snprintf(pat, sizeof pat, "%s\\*", setdir);
        if ((h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
            do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && isdigit((unsigned char)fd.cFileName[0]) && strlen(fd.cFileName) == 3 && (item < 0 || atoi(fd.cFileName) == item)) {
                    snprintf(p, sizeof p, "%s\\%s\\kept.txt", setdir, fd.cFileName); if (exists(p) && nn < 2048) names[nn++] = _strdup(p); }
            } while (FindNextFileA(h, &fd));
            FindClose(h); }
        if (all || !nn) {      /* one item without kept.txt: its export keeps */
            if (item >= 0) snprintf(pat, sizeof pat, "%s\\export\\%03d_*.recipe.txt", setdir, item); else snprintf(pat, sizeof pat, "%s\\export\\*.recipe.txt", setdir);
            if ((h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
                do { snprintf(p, sizeof p, "%s\\export\\%s", setdir, fd.cFileName); if (nn < 2048) names[nn++] = _strdup(p); } while (FindNextFileA(h, &fd));
                FindClose(h); } }
        if (!nn) { printf("%s: no keep recorded%s%s\n", setdir, item >= 0 ? " for " : "", item >= 0 ? argv[3] : ""); if (all) printf("0 replayed, 0 equal, 0 differ, 0 missing drawing\n"); return all ? 0 : 2; }
        for (k = 0; k < nn; k++) {
            char *t = read_all(names[k], NULL), hex[65], why[700], label[MAX_PATH], kf[MAX_PATH]; Buf png = { 0 }; int r; const char *b = strrchr(names[k], '\\');
            const char *lab0 = strstr(names[k], "\\export\\") ? b + 1 : NULL;
            if (lab0) snprintf(label, sizeof label, "export %s", lab0); else snprintf(label, sizeof label, "%.3s", b - 3);
            if (!t) { printf("%s: BAD RECIPE: could not read %s\n", label, names[k]); nbad++; continue; }
            {   char *t2 = xmalloc(strlen(t) + 2); t2[0] = '\n'; strcpy(t2 + 1, t); free(t); t = t2; }    /* every field after a newline */
            r = replay_one(setdir, t, &png, hex, why, sizeof why);
            recipe_field(t, "file", kf, sizeof kf);
            if (r == RP_EQUAL || r == RP_DIFFER) {
                nrep++; if (r == RP_EQUAL) neq++; else ndiff++;
                printf("%s: %s  sha256 %s%s%s\n", label, RP_WORD[r], hex, why[0] ? "  " : "", why);
                if (out) {
                    char op[MAX_PATH];
                    if (all) { if (lab0) snprintf(op, sizeof op, "%s\\%.*s.png", out, (int)(strlen(lab0) - 11), lab0); else snprintf(op, sizeof op, "%s\\%s.png", out, label); }
                    else snprintf(op, sizeof op, "%s", out);
                    if (out_refused(op, setdir, kf)) printf("%s: not written: %s is beside the kept file\n", label, op);
                    else if (!write_all(op, png.p, png.n)) printf("%s: could not write %s\n", label, op);
                    else if (!all) printf("written to %s\n", op);
                }
            } else { printf("%s: %s: %s\n", label, RP_WORD[r], why); if (r == RP_NODRAW) nmiss++; else if (r == RP_OLD) nold++; else nbad++; }
            free(png.p); free(t); free(names[k]);
        }
        if (all || nn > 1) {
            printf("%d replayed, %d equal, %d differ, %d missing drawing", nrep, neq, ndiff, nmiss);
            if (nold) printf(", %d old record%s (no recipe)", nold, nold > 1 ? "s" : "");
            if (nbad) printf(", %d bad recipe%s", nbad, nbad > 1 ? "s" : "");
            printf("\n"); }
        return ndiff || nmiss || nbad ? 1 : nold && !nrep && !all ? 2 : 0;
    }
}
