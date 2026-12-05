/* pick/report.c: H, the set report (Settings > Extras, 2026-12-04). One HTML page, WORK\report.html, opened in the
   browser: every kept sprite of the shown set beside its original and the model drawing it came from (pixelated, at 4x),
   with the model, seed, round, settings, the set check's reasons and the keep date; the items not kept listed at the end.
   The page stands alone: the pictures are inside it (PNG, base64), CSS only, no scripts.
   Privacy: the page names items by number and files by their own names only. Every text is cleaned of paths, the
   user's name and the computer's name; then the whole page (the pictures left out) is searched again for a drive
   letter, \Users and those names, and is NOT written when one is there. A drawing is cut down to 256 px at most. */
static int SELFTEST_RUN;          /* main(): a self-test never opens the browser */
#define RP_DRAW_MAX 256

static void rp_b64(Buf *b, const unsigned char *p, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char q[4]; size_t i;
    for (i = 0; i + 2 < n; i += 3) {
        unsigned v = (unsigned)p[i] << 16 | (unsigned)p[i + 1] << 8 | p[i + 2];
        q[0] = T[v >> 18]; q[1] = T[(v >> 12) & 63]; q[2] = T[(v >> 6) & 63]; q[3] = T[v & 63]; buf_add(b, q, 4); }
    if (n - i == 1) { unsigned v = (unsigned)p[i] << 16; q[0] = T[v >> 18]; q[1] = T[(v >> 12) & 63]; q[2] = q[3] = '='; buf_add(b, q, 4); }
    else if (n - i == 2) { unsigned v = (unsigned)p[i] << 16 | (unsigned)p[i + 1] << 8; q[0] = T[v >> 18]; q[1] = T[(v >> 12) & 63]; q[2] = T[(v >> 6) & 63]; q[3] = '='; buf_add(b, q, 4); }
}
/* the user's and the computer's names (from the environment), each left out of the page */
static void rp_names(char u[2][128]) {
    if (!GetEnvironmentVariableA("USERNAME", u[0], 128)) u[0][0] = 0;
    if (!GetEnvironmentVariableA("COMPUTERNAME", u[1], 128)) u[1][0] = 0;
}
static const char *ci_find(const char *h, const char *n) {      /* n in h, any case; NULL: not there */
    size_t ln = strlen(n);
    if (!ln) return NULL;
    for (; *h; h++) if (!_strnicmp(h, n, ln)) return h;
    return NULL;
}
static int rp_drive_at(const char *s, const char *start) {      /* a drive letter, a colon and a slash or backslash at s, not inside a word ("https://" is not one) */
    return isalpha((unsigned char)s[0]) && s[1] == ':' && (s[2] == '\\' || s[2] == '/') && (s == start || !isalpha((unsigned char)s[-1]));
}
/* a text for the page: a path (a drive letter or \Users on) becomes "(a file)", the user's or computer's name "(a name)" */
static void rp_clean(const char *in, char *out, size_t n) {
    char u[2][128]; const char *s; size_t o = 0;
    rp_names(u);
    for (s = in; *s && o + 12 < n; ) {
        int j, hit = 0;
        if (rp_drive_at(s, in) || !_strnicmp(s, "\\Users", 6)) {
            while (*s && *s != ' ' && *s != '|' && *s != ')' && *s != ',' && *s != ';' && *s != '"' && *s != '\'') s++;
            o += (size_t)snprintf(out + o, n - o, "(a file)"); continue;
        }
        for (j = 0; j < 2 && !hit; j++) { size_t l = strlen(u[j]); if (l >= 2 && !_strnicmp(s, u[j], l)) { s += l; o += (size_t)snprintf(out + o, n - o, "(a name)"); hit = 1; } }
        if (hit) continue;
        out[o++] = *s++;
    }
    out[o < n ? o : n - 1] = 0;
}
/* the last check over the whole page, the base64 pictures left out: 1 and why when something private is in it */
static int rp_leak(const char *html, char *why, size_t wn) {
    char u[2][128], *t = _strdup(html), *r, *w; int j, bad = 0;
    if (!t) { snprintf(why, wn, "out of memory"); return 1; }
    for (r = w = t; *r; ) {          /* "base64,...." up to the closing quote: left out */
        if (!strncmp(r, "base64,", 7)) { r += 7; while (*r && *r != '"') r++; continue; }
        *w++ = *r++;
    }
    *w = 0; rp_names(u);
    for (r = t; *r && !bad; r++) if (rp_drive_at(r, t)) { bad = 1; snprintf(why, wn, "a drive letter (%.3s)", r); }
    if (!bad && ci_find(t, "\\Users")) { bad = 1; snprintf(why, wn, "\\Users"); }
    for (j = 0; j < 2 && !bad; j++) if (strlen(u[j]) >= 2 && ci_find(t, u[j])) { bad = 1; snprintf(why, wn, "the %s name", j ? "computer's" : "user's"); }
    free(t); return bad;
}
static void rp_text(Buf *b, const char *s) {       /* cleaned, then HTML-escaped */
    char c[3000], e[2]; const char *p; rp_clean(s, c, sizeof c);
    for (p = c; *p; p++) {
        if (*p == '&') buf_str(b, "&amp;"); else if (*p == '<') buf_str(b, "&lt;"); else if (*p == '>') buf_str(b, "&gt;"); else if (*p == '"') buf_str(b, "&quot;");
        else { e[0] = *p; e[1] = 0; buf_str(b, e); }
    }
}
/* a picture inside the page: made a new PNG from its pixels (no text chunks of the file it came from), shown cw x ch */
static void rp_img(Buf *b, const unsigned char *px, int w, int h, int cw, int ch, const char *alt) {
    Buf png = { 0 }; char l[160];
    if (!stbi_write_png_to_func(png_cb, &png, w, h, 4, px, w * 4) || !png.n) { free(png.p); buf_str(b, "<span class=\"dim\">(no picture)</span>"); return; }
    buf_str(b, "<img src=\"data:image/png;base64,"); rp_b64(b, png.p, png.n); free(png.p);
    snprintf(l, sizeof l, "\" width=\"%d\" height=\"%d\" alt=\"", cw, ch); buf_str(b, l); rp_text(b, alt); buf_str(b, "\">");
}
/* cut down to at most m x m (each new pixel the mean of the ones it covers); the caller frees it */
static unsigned char *rp_shrink(const unsigned char *d, int w, int h, int m, int *ow, int *oh) {
    int W = w, H = h, x, y, c; unsigned char *o;
    if (w > m || h > m) { if (w >= h) { W = m; H = h * m / w; } else { H = m; W = w * m / h; } }
    if (W < 1) W = 1; if (H < 1) H = 1;
    o = xmalloc((size_t)W * H * 4);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        int x0 = x * w / W, x1 = (x + 1) * w / W, y0 = y * h / H, y1 = (y + 1) * h / H, u, v; unsigned s[4] = { 0, 0, 0, 0 }, n = 0;
        if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1;
        for (v = y0; v < y1; v++) for (u = x0; u < x1; u++) { for (c = 0; c < 4; c++) s[c] += d[((size_t)v * w + u) * 4 + c]; n++; }
        for (c = 0; c < 4; c++) o[((size_t)y * W + x) * 4 + c] = (unsigned char)((s[c] + n / 2) / n);
    }
    *ow = W; *oh = H; return o;
}
static void rp_fig(Buf *b, const char *cap) { buf_str(b, "<figcaption>"); rp_text(b, cap); buf_str(b, "</figcaption></figure>"); }
/* kept.txt's first line: "MODEL NAME seed N (round R, WxH, SETTINGS, STAMP)" (keep.c); the recipe after it */
typedef struct { char mname[64], mid[24], size[16], how[700], date[32]; unsigned seed; int round, has; } RpKept;
static void rp_kept_read(int k, RpKept *r) {
    char p[MAX_PATH], *t, *l1, *e, *q;
    memset(r, 0, sizeof *r);
    itemdir(k, p, sizeof p); strcat(p, "\\kept.txt");
    if (!(t = read_all(p, NULL))) return;
    l1 = t; e = strpbrk(t, "\r\n");
    {   char save = e ? *e : 0; if (e) *e = 0;
        if ((q = strstr(l1, " seed ")) && sscanf(q + 6, "%u (round %d, %15[0-9x], ", &r->seed, &r->round, r->size) >= 2) {
            char *a = strchr(q, ','), *z = strrchr(l1, ',');
            r->has = 1; snprintf(r->mname, sizeof r->mname, "%.*s", (int)(q - l1), l1);
            if (a && (a = strchr(a + 1, ',')) && z && z > a) snprintf(r->how, sizeof r->how, "%.*s", (int)(z - a - 2), a + 2);
            if (z) { int y, mo, d, hh, mi; if (sscanf(z + 2, "%d-%d-%d_%2d%2d", &y, &mo, &d, &hh, &mi) == 5) snprintf(r->date, sizeof r->date, "%04d-%02d-%02d %02d:%02d", y, mo, d, hh, mi); }
        }
        if (e) *e = save;
    }
    {   char v[64]; size_t n = strlen(t); char *tt = xmalloc(n + 2); tt[0] = '\n'; memcpy(tt + 1, t, n + 1);      /* recipe_field wants "\nkey: " */
        if (recipe_field(tt, "model", v, sizeof v)) snprintf(r->mid, sizeof r->mid, "%s", v);
        if (recipe_field(tt, "seed", v, sizeof v)) r->seed = (unsigned)strtoul(v, NULL, 10);
        free(tt); }
    if (!r->mid[0] && r->mname[0]) { int m; for (m = 0; m < S.nm; m++) if (!strcmp(S.m[m].name, r->mname)) snprintf(r->mid, sizeof r->mid, "%s", S.m[m].id); }
    free(t);
}
/* the inbox set: the picture's credit line, as CREDITS.txt has it */
static void rp_credit(int k, char *o, size_t n) {
    char lic[MAX_PATH], *t, title[300], author[300], url[600], licv[300];
    o[0] = 0;
    if (!INBOX_ON) return;
    snprintf(lic, sizeof lic, "%s\\%03d.LICENSE.txt", N_GAME ? GAMEDIRS[0] : WORK, k);
    if (!exists(lic)) snprintf(lic, sizeof lic, "%s\\licences\\%03d.LICENSE.txt", INBOX_SET, k);
    if (!(t = read_all(lic, NULL))) { snprintf(o, n, "(its licence file could not be read)"); return; }
    sidecar_field(t, "Title", title, sizeof title); sidecar_field(t, "Author", author, sizeof author);
    sidecar_field(t, "Source URL", url, sizeof url);
    sidecar_field(t, "License", licv, sizeof licv); if (!licv[0]) sidecar_field(t, "Licence", licv, sizeof licv);
    free(t); ascii_safe(title); ascii_safe(author); ascii_safe(url); ascii_safe(licv);
    snprintf(o, n, "%s by %s. Licence: %s. Source: %s%s", title[0] ? title : S.name[k], author[0] ? author : "(not given)", licv[0] ? licv : "(not stated)",
             url[0] ? url : "(no address given)", !licv[0] || credit_needed(licv) ? " (credit needed)" : "");
}
static const char RP_CSS[] =
    "body{background:#1e2026;color:#d7d7dc;font:15px/1.45 'Segoe UI',Arial,sans-serif;margin:24px}"
    "h1,h2{color:#e6c86e;font-weight:600}h1{font-size:24px;margin:0 0 6px}h2{font-size:18px;margin:0 0 10px}"
    ".dim{color:#a5a5af}.mark{color:#e6c86e}.top{border-left:4px solid #2e5caa;padding:4px 12px;margin:0 0 20px}"
    ".item{background:#282a32;border:1px solid #2e5caa;border-radius:6px;padding:14px;margin:0 0 16px}"
    ".pics{display:flex;gap:22px;align-items:flex-end;flex-wrap:wrap}"
    "figure{margin:0;text-align:center}figcaption{color:#a5a5af;font-size:13px;margin-top:4px}"
    "img{image-rendering:pixelated;image-rendering:crisp-edges;background:#3a3e46;display:block}"
    "dl{display:grid;grid-template-columns:max-content 1fr;gap:2px 14px;margin:12px 0 0}dt{color:#82b4f0}dd{margin:0}"
    ".rest{color:#a5a5af;column-width:220px}";

static void report_write(void) {
    Buf b = { 0 }; char path[MAX_PATH], l[1200], why[120], prog[200]; int i, nk = 0, nrest = 0; time_t now = time(NULL); struct tm *tm = localtime(&now);
    if (OV.open) ov_close();
    OV_NOPICS = 1; ov_build(); OV_NOPICS = 0;      /* the set check's reasons (no window pictures made) */
    progress_text(prog, sizeof prog);
    buf_str(&b, "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>voxup set report</title><style>");
    buf_str(&b, RP_CSS); buf_str(&b, "</style></head><body>\n");
    snprintf(l, sizeof l, "<h1>Set report: %s</h1>\n<div class=\"top\"><div>", INBOX_ON ? "the inbox set" : "the game's set"); buf_str(&b, l);
    rp_text(&b, prog);
    strftime(why, sizeof why, "%Y-%m-%d %H:%M", tm);
    snprintf(l, sizeof l, "</div><div class=\"dim\">Made by voxup (H) on %s. Each kept sprite: the original, the kept one and the model's drawing it came from. Gold: what the set check marks.</div></div>\n", why); buf_str(&b, l);
    for (i = 0; i < S.nlist; i++) {
        int k = S.list[i], w, h, ow, oh, c; unsigned char *d; char p[MAX_PATH]; RpKept r; const OvCell *cell = NULL;
        if (!S.kept[k]) continue;
        nk++; rp_kept_read(k, &r);
        for (c = 0; c < OV.n; c++) if (OV.c[c].item == k) cell = &OV.c[c];
        snprintf(l, sizeof l, "<section class=\"item\"><h2>%03d ", k); buf_str(&b, l); rp_text(&b, S.name[k]); buf_str(&b, "</h2><div class=\"pics\">");
        snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, k);
        buf_str(&b, "<figure>");
        if ((d = load_rgba(p, &ow, &oh))) {
            int z = 64 / (ow > oh ? ow : oh); if (z < 1) z = 1;
            rp_img(&b, d, ow, oh, ow * z, oh * z, "the original"); stbi_image_free(d);
            snprintf(l, sizeof l, "the original (%dx%d)", ow, oh); rp_fig(&b, l);
        } else { buf_str(&b, "<span class=\"dim\">(not there)</span>"); rp_fig(&b, "the original"); }
        buf_str(&b, "<figure>");
        if (ov_kept_path(k, p, sizeof p) && (d = load_rgba(p, &w, &h))) {
            int z = 4, m = w > h ? w : h; char nm[MAX_PATH], *f = strrchr(p, '\\');
            if (m * z > RP_DRAW_MAX) z = RP_DRAW_MAX / m; if (z < 1) z = 1;
            if (w > RP_DRAW_MAX || h > RP_DRAW_MAX) { int sw, sh; unsigned char *s = rp_shrink(d, w, h, RP_DRAW_MAX, &sw, &sh); rp_img(&b, s, sw, sh, sw, sh, "the kept sprite"); free(s); }
            else rp_img(&b, d, w, h, w * z, h * z, "the kept sprite");
            stbi_image_free(d);
            snprintf(nm, sizeof nm, "kept: %s (%dx%d)", f ? f + 1 : "", w, h); rp_fig(&b, nm);
        } else { buf_str(&b, "<span class=\"dim\">(its picture is gone)</span>"); rp_fig(&b, "kept"); }
        buf_str(&b, "<figure>");
        if (r.mid[0] && r.seed) {
            snprintf(p, sizeof p, "%s\\%03d\\%s-s%u.png", WORK, k, r.mid, r.seed);
            if (exists(p) && (d = load_rgba(p, &w, &h))) {
                int sw, sh; unsigned char *s = rp_shrink(d, w, h, RP_DRAW_MAX, &sw, &sh);
                int z = sw * 4 <= RP_DRAW_MAX && sh * 4 <= RP_DRAW_MAX ? 4 : sw * 2 <= RP_DRAW_MAX && sh * 2 <= RP_DRAW_MAX ? 2 : 1;
                rp_img(&b, s, sw, sh, sw * z, sh * z, "the model's drawing"); free(s); stbi_image_free(d);
                snprintf(l, sizeof l, "the drawing %s-s%u.png (%dx%d%s)", r.mid, r.seed, w, h, sw != w ? ", made smaller" : ""); rp_fig(&b, l);
            } else { buf_str(&b, "<span class=\"dim\">(the drawing is gone)</span>"); rp_fig(&b, "the drawing"); }
        } else { buf_str(&b, "<span class=\"dim\">(no record of it)</span>"); rp_fig(&b, "the drawing"); }
        buf_str(&b, "</div><dl>");
        if (r.has) {
            buf_str(&b, "<dt>Model</dt><dd>"); rp_text(&b, r.mname); if (r.mid[0]) { buf_str(&b, " ("); rp_text(&b, r.mid); buf_str(&b, ")"); }
            snprintf(l, sizeof l, "</dd><dt>Seed</dt><dd>%u</dd><dt>Round</dt><dd>%d</dd><dt>Size</dt><dd>", r.seed, r.round); buf_str(&b, l); rp_text(&b, r.size);
            buf_str(&b, "</dd><dt>Settings</dt><dd>"); rp_text(&b, r.how[0] ? r.how : "(not recorded)"); buf_str(&b, "</dd>");
            buf_str(&b, "<dt>Kept on</dt><dd>"); rp_text(&b, r.date[0] ? r.date : "(not recorded)"); buf_str(&b, "</dd>");
        } else buf_str(&b, "<dt>Record</dt><dd class=\"dim\">kept.txt names no model or seed (an old or hand-made keep)</dd>");
        buf_str(&b, "<dt>Set check</dt>");
        if (!cell) buf_str(&b, "<dd class=\"dim\">not checked (no picture, or bigger than 64 x 64)</dd>");
        else if (cell->bad) { buf_str(&b, "<dd class=\"mark\">"); rp_text(&b, cell->why); buf_str(&b, "</dd>"); }
        else buf_str(&b, "<dd class=\"dim\">keeps the set's rules</dd>");
        if (INBOX_ON) { char cr[1600]; rp_credit(k, cr, sizeof cr); buf_str(&b, "<dt>Credit</dt><dd>"); rp_text(&b, cr); buf_str(&b, "</dd>"); }
        buf_str(&b, "</dl></section>\n");
    }
    if (!nk) buf_str(&b, "<p class=\"dim\">Nothing kept in this set yet.</p>\n");
    for (i = 0; i < S.nlist; i++) nrest += !S.kept[S.list[i]];
    snprintf(l, sizeof l, "<h2>Not kept yet: %d</h2><div class=\"rest\">", nrest); buf_str(&b, l);
    for (i = 0; i < S.nlist; i++) { int k = S.list[i]; if (S.kept[k]) continue; snprintf(l, sizeof l, "<div>%03d ", k); buf_str(&b, l); rp_text(&b, S.name[k]); buf_str(&b, "</div>"); }
    buf_str(&b, "</div>\n</body></html>\n");
    ov_free();
    buf_add(&b, "", 1); b.n--;      /* ends in 0 for the check */
    if (rp_leak((char *)b.p, why, sizeof why)) {
        vlog(VLOG_ERR, "report", "report.html NOT written: it would hold %s", why);
        status("The set report was not written: it would hold %s (private). Nothing was saved.", why); free(b.p); return; }
    snprintf(path, sizeof path, "%s\\report.html", WORK);
    if (!write_all(path, b.p, b.n)) { status("report.html not written: %s", vlog_last()); free(b.p); return; }
    vlog(VLOG_INFO, "report", "wrote report.html: %d kept of %d, %d not kept, %u bytes, privacy check clean; %s", nk, S.nlist, nrest, (unsigned)b.n, prog);
    free(b.p);
    if (SELFTEST_RUN) { vlog(VLOG_INFO, "report", "self-test: report.html not opened"); status("Set report written (report.html in the work folder): %d kept.", nk); return; }
    if ((INT_PTR)ShellExecuteA(S.wnd, "open", path, NULL, NULL, SW_SHOWNORMAL) <= 32) status("Set report written (report.html in the work folder), but it could not be opened: open it yourself.");
    else status("Set report written and opened: %d kept, %d not kept yet.", nk, nrest);
}
