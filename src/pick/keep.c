/* pick/keep.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- A2 (plan 2026-12-01): Keep as an indexed PNG, off by
   default (the row "Keep writes an indexed PNG", pick.ini keep_indexed=1). Colour type 3, depth 8 only (uwr's png.c reads
   depth 8 and nothing else). The index order:
   - index 0 is the clear colour (0,0,0, alpha 0 in tRNS) when the sprite has clear pixels; every clear pixel takes it;
   - then the palette's own order when the colours come from a palette (a file, or a built-in one);
   - else the order the colours first appear in the original 16 x 16 (the originals are RGBA, with no stored palette);
   - then the sprite's other colours, as they first appear.
   It returns 0, and the RGBA PNG is written as before, on more than 256 colours or a half-clear pixel. */
unsigned char *stbi_zlib_compress(unsigned char *data, int data_len, int *out_len, int quality);   /* stb_image_write (public domain) */
static unsigned png_crc(const unsigned char *p, size_t n, unsigned c) {
    static unsigned T[256]; static int made; size_t i;
    if (!made) { unsigned k, v; int j; for (k = 0; k < 256; k++) { v = k; for (j = 0; j < 8; j++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; T[k] = v; } made = 1; }
    for (i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8);
    return c;
}
static void png_chunk(Buf *b, const char *type, const unsigned char *d, unsigned n) {
    unsigned char h[8] = { (unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8), (unsigned char)n, 0, 0, 0, 0 }, t[4]; unsigned c;
    memcpy(h + 4, type, 4); buf_add(b, h, 8); if (n) buf_add(b, d, n);
    c = png_crc((const unsigned char *)type, 4, 0xFFFFFFFFu); if (n) c = png_crc(d, n, c); c ^= 0xFFFFFFFFu;
    t[0] = (unsigned char)(c >> 24); t[1] = (unsigned char)(c >> 16); t[2] = (unsigned char)(c >> 8); t[3] = (unsigned char)c; buf_add(b, t, 4);
}
/* the colour order an indexed PNG follows (the list above); Keep's recipe records it, so a replay needs no palette file */
static int index_order(unsigned char order[256 * 3]) {
    int no = 0, i;
    if (S.opt.colours == C_PALETTE && S.opt.palid == PAL_FILE && P_PALETTE[0]) no = pal_file(P_PALETTE, order);
    else if (S.opt.colours == C_PALETTE && S.opt.palid > PAL_FILE && S.opt.palid < PAL_SET) no = pal_hexlist(PAL_HEX[S.opt.palid], order);
    else for (i = 0; i < 256; i++) if (S.orig[i * 4 + 3] >= 128) no = pal_add(order, no, S.orig[i * 4], S.orig[i * 4 + 1], S.orig[i * 4 + 2]);
    return no;
}
static int png_indexed_by(const unsigned char *px, int w, int h, const unsigned char *order, int no, Buf *out, int *ncol) {
    unsigned char pal[256 * 3], *raw; int np = 0, i, j, clear = 0, zl = 0; unsigned char *z;
    for (i = 0; i < w * h; i++) { if (px[i * 4 + 3] != 0 && px[i * 4 + 3] != 255) return 0; clear |= px[i * 4 + 3] == 0; }
    if (clear) { pal[0] = pal[1] = pal[2] = 0; np = 1; }
    for (i = 0; i < no; i++) {          /* the order's colours the sprite uses, in that order */
        int used = 0; for (j = 0; j < w * h && !used; j++) used = px[j * 4 + 3] && !memcmp(px + j * 4, order + i * 3, 3);
        if (used) { if (np >= 256) return 0; memcpy(pal + np * 3, order + i * 3, 3); np++; }
    }
    for (j = 0; j < w * h; j++) if (px[j * 4 + 3]) {     /* then its other colours */
        int k, have = 0; for (k = clear; k < np && !have; k++) have = !memcmp(pal + k * 3, px + j * 4, 3);
        if (!have) { if (np >= 256) return 0; memcpy(pal + np * 3, px + j * 4, 3); np++; }
    }
    raw = xmalloc((size_t)(w + 1) * h);
    for (j = 0; j < h; j++) { raw[(size_t)j * (w + 1)] = 0;     /* filter 0 on every row */
        for (i = 0; i < w; i++) { const unsigned char *p = px + ((size_t)j * w + i) * 4; int k = 0;
            if (p[3]) for (k = clear; k < np && memcmp(pal + k * 3, p, 3); k++) ;
            raw[(size_t)j * (w + 1) + 1 + i] = (unsigned char)k; } }
    z = stbi_zlib_compress(raw, (w + 1) * h, &zl, 8); free(raw);
    if (!z) return 0;
    {   static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
        unsigned char ih[13] = { (unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w,
                                 (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, 3, 0, 0, 0 }, tr = 0;
        buf_add(out, sig, 8); png_chunk(out, "IHDR", ih, 13); png_chunk(out, "PLTE", pal, (unsigned)np * 3);
        if (clear) png_chunk(out, "tRNS", &tr, 1);      /* index 0 clear; the others opaque */
        png_chunk(out, "IDAT", z, (unsigned)zl); png_chunk(out, "IEND", NULL, 0);
    }
    free(z); *ncol = np; return 1;
}
static int png_indexed(const unsigned char *px, int w, int h, Buf *out, int *ncol) {    /* in the order the settings give */
    unsigned char order[256 * 3]; int no = index_order(order); return png_indexed_by(px, w, h, order, no, out, ncol); }
/* the kept picture written as the settings say: indexed when wanted and possible, else RGBA (as before A2) */
static int keep_write(const char *dst, const unsigned char *px, int rw, int rh, const Buf *ix) {
    Buf b = { 0 }; int ok;
    if (ix && ix->n) return write_all(dst, ix->p, ix->n);
    if (!stbi_write_png_to_func(png_cb, &b, rw, rh, 4, px, rw * 4) || !b.n) { free(b.p); vlog(VLOG_ERR, "keep", "could not make the PNG for %s", dst); return 0; }
    ok = write_all(dst, b.p, b.n); free(b.p); return ok;     /* the same bytes stbi_write_png wrote, now via NAME.tmp (item 8) */
}
static void recipe_make(Buf *b, const Shot *s, int item, int rw, int rh, const unsigned char *order, int norder);   /* pick/replay.c */
static void recipe_file(Buf *b, const char *path);
static void keep(void) {
    Buf ix = { 0 }, rc = { 0 }; int ixn = 0, nord = 0, indexed = 0; const char *ixnote = ""; unsigned char ord[256 * 3];
    Shot *s; char dst[MAX_PATH], bk[MAX_PATH], line[6000], d[4096], stamp[32], how[600]; int i, ok = 1, rw, rh; unsigned char *px; time_t t = time(NULL); struct tm *tm = localtime(&t);
    if (S.sel < 0 || S.cur >= S.nr || S.sel >= S.r[S.cur].n) return;
    s = &S.r[S.cur].s[S.sel];
    if (s->st != ST_DONE) return;
    if (s->hid) { status("That picture is thrown out (Ctrl+Z brings it back)."); return; }
    opt_check();
    if (s->gen != S.optgen) {      /* not yet remade with the settings as they are: remade now, so Keep writes what the
                                      settings say (review A10); the reshaper is stopped first, then goes on */
        stop_reshape(); reshape_one(S.item, s, &S.opt, S.optgen); kick_reshape();
        if (!s->drw) { char sp[MAX_PATH]; shotpath(S.item, s, 0, sp, sizeof sp); status("The drawing %s is gone: not kept (its sprite would be the old one).", sp); return; }
    }
    strftime(stamp, sizeof stamp, "%Y-%m-%d_%H%M%S", tm);
    {   /* two keeps in the same second get their own backup folders (else the second's backup overwrites the first's
           and undoing both cannot put the picture from before back; B5). The folder on disk decides, so a keep of an
           earlier start in the same second (or its -undone folder) is never written over either */
        static char prev[32]; static int dup; char base[32]; snprintf(base, sizeof base, "%s", stamp);
        if (!strcmp(base, prev)) snprintf(stamp + strlen(stamp), sizeof stamp - strlen(stamp), "-%d", ++dup); else dup = 0;
        snprintf(prev, sizeof prev, "%s", base);
        for (;;) {
            snprintf(bk, sizeof bk, "%s\\backup\\%s", WORK, stamp); if (exists(bk)) { snprintf(stamp, sizeof stamp, "%s-%d", base, ++dup); continue; }
            snprintf(bk, sizeof bk, "%s\\backup\\%s-undone", WORK, stamp); if (exists(bk)) { snprintf(stamp, sizeof stamp, "%s-%d", base, ++dup); continue; }
            break;
        }
    }
    if (!s->res) return;
    EnterCriticalSection(&S.cs); rw = s->rw; rh = s->rh; px = xmalloc((size_t)rw * rh * 4); memcpy(px, s->res, (size_t)rw * rh * 4); LeaveCriticalSection(&S.cs);
    shrink_describe(&S.opt, how, sizeof how);
    if (S.keep_indexed) {      /* A2: decided once, before any folder is written, so every folder gets the same file */
        nord = index_order(ord);
        if ((indexed = png_indexed_by(px, rw, rh, ord, nord, &ix, &ixn))) snprintf(how + strlen(how), sizeof how - strlen(how), " | indexed PNG, %d colours", ixn);
        else { free(ix.p); memset(&ix, 0, sizeof ix); ixnote = " (RGBA: it has more than 256 colours or half-clear pixels, too many for an indexed PNG)";
               vlog(VLOG_WARN, "keep", "%03d: written as RGBA, not indexed: more than 256 colours or half-clear pixels", S.item); }
    }
    recipe_make(&rc, s, S.item, rw, rh, indexed ? ord : NULL, nord);     /* what a replay needs to make it again (item 19) */
    if (rw > GAME_MAX || rh > GAME_MAX || !N_GAME) {    /* bigger than the game takes (voxup.ini game_max), or no game folder: WORK\export */
        snprintf(dst, sizeof dst, "%s\\export", WORK); mkdirs(dst);
        snprintf(dst + strlen(dst), sizeof dst - strlen(dst), "\\%03d_%dx%d_%s_s%u.png", S.item, rw, rh, S.m[s->model].id, s->seed);
        if (!keep_write(dst, px, rw, rh, &ix)) { vlog(VLOG_ERR, "keep", "could not write %s", dst); ok = 0; }
        else if (N_GAME) status("%d x %d is bigger than the game takes (%d x %d): saved as %s%s", rw, rh, GAME_MAX, GAME_MAX, dst, ixnote);
        else status("Saved as %s (voxup.ini has no game = folder)%s", dst, ixnote);
        free(px); free(ix.p);
        round_desc(S.item, S.cur, S.m[s->model].id, s->seed, d, sizeof d);
        snprintf(line, sizeof line, "%s  %03d %s  %s seed %u  round %d  %dx%d  shrink: %s  EXPORT %s  | %s", stamp, S.item, S.name[S.item], S.m[s->model].name, s->seed, S.cur + 1, rw, rh, how, dst, d);
        snprintf(bk, sizeof bk, "%s\\keep.txt", WORK); append_line(bk, line);
        recipe_file(&rc, dst); snprintf(bk, sizeof bk, "%.*s.recipe.txt", (int)strlen(dst) - 4, dst);    /* NNN_..._sSEED.recipe.txt beside it */
        if (!write_all(bk, rc.p, rc.n)) vlog(VLOG_WARN, "keep", "could not write %s", bk);
        free(rc.p); S.nkeeps++; return;
    }
    for (i = 0; i < N_GAME; i++) {
        snprintf(dst, sizeof dst, "%s\\%03d.png", GAMEDIRS[i], S.item);
        S.undo_had[i] = exists(dst) != 0;
        if (exists(dst)) {
            snprintf(bk, sizeof bk, "%s\\backup\\%s\\%s", WORK, stamp, GAMETAG[i]); mkdirs(bk);
            snprintf(bk + strlen(bk), sizeof bk - strlen(bk), "\\%03d.png", S.item);
            if (!CopyFileA(dst, bk, FALSE)) { vlog(VLOG_ERR, "keep", "could not back up %s to %s: %s", dst, bk, vlog_errno()); ok = 0; continue; }
        } else mkdirs(GAMEDIRS[i]);
        if (!keep_write(dst, px, rw, rh, &ix)) { vlog(VLOG_ERR, "keep", "could not write %s", dst); ok = 0; }
    }
    free(px); free(ix.p);
    if (INBOX_ON && N_GAME) {     /* the inbox set: the picture's licence beside the kept picture (Q4) */
        char ls[MAX_PATH], ld[MAX_PATH];
        snprintf(ls, sizeof ls, "%s\\licences\\%03d.LICENSE.txt", INBOX_SET, S.item); snprintf(ld, sizeof ld, "%s\\%03d.LICENSE.txt", GAMEDIRS[0], S.item);
        if (exists(ls) && !CopyFileA(ls, ld, FALSE)) vlog(VLOG_WARN, "keep", "could not copy the licence %s to %s: %s", ls, ld, vlog_errno());
    }
    round_desc(S.item, S.cur, S.m[s->model].id, s->seed, d, sizeof d);
    snprintf(line, sizeof line, "%s  %03d %s  %s seed %u  round %d  %dx%d  shrink: %s  | %s", stamp, S.item, S.name[S.item], S.m[s->model].name, s->seed, S.cur + 1, rw, rh, how, d);
    snprintf(dst, sizeof dst, "%s\\keep.txt", WORK); append_line(dst, line);
    itemdir(S.item, dst, sizeof dst); strcat(dst, "\\kept.txt");
    /* the kept.txt from before (an earlier keep's line and recipe) goes to backup\STAMP\NNN-kept.txt: undo puts it back,
       so after Ctrl+Z kept.txt names the picture that is back in the game folders. The folder is always made, so the
       next keep's stamp sees it is taken */
    snprintf(bk, sizeof bk, "%s\\backup\\%s", WORK, stamp); mkdirs(bk);
    snprintf(bk + strlen(bk), sizeof bk - strlen(bk), "\\%03d-kept.txt", S.item);
    if (exists(dst) && !CopyFileA(dst, bk, FALSE)) vlog(VLOG_WARN, "keep", "could not back up %s to %s: %s (undo cannot put it back)", dst, bk, vlog_errno());
    snprintf(line, sizeof line, "%s seed %u (round %d, %dx%d, %s, %s)\r\n", S.m[s->model].name, s->seed, S.cur + 1, rw, rh, how, stamp);
    {   Buf kb = { 0 }; char gp[MAX_PATH]; snprintf(gp, sizeof gp, "%s\\%03d.png", GAMEDIRS[0], S.item); recipe_file(&rc, gp);
        buf_str(&kb, line); buf_add(&kb, rc.p, rc.n);      /* line 1 as before (the window shows it), then the recipe */
        write_all(dst, kb.p, kb.n); free(kb.p); free(rc.p); }
    S.kept[S.item] = 1; read_kept(S.item);
    S.undo_item = S.item; snprintf(S.undo_stamp, sizeof S.undo_stamp, "%s", stamp);
    {   int u = UNDO_PUSH(S.undo, S.nundo); S.undo[u].kind = 1; S.undo[u].item = S.item; memcpy(S.undo[u].had, S.undo_had, sizeof S.undo_had); snprintf(S.undo[u].stamp, sizeof S.undo[u].stamp, "%s", stamp); S.undo[u].seq = ++S.useq; S.undo[u].set = INBOX_ON; }
    S.nkeeps++;
    if (ok) status("Kept %s seed %u as %03d's new picture (%s%s)%s.", S.m[s->model].name, s->seed, S.item, GAMEDIRS[0], N_GAME > 1 ? " and the other game folders" : "", ixnote);
    else status("Keep failed for part of it: %s", vlog_last());
}
/* this round's picture is the item's kept one: kept.txt (S.keptinfo) names its model, seed and round */
static int shot_kept(int round, const Shot *s) {
    char w[160]; int n;
    if (!S.keptinfo[0]) return 0;
    n = snprintf(w, sizeof w, "Kept: %s seed %u (round %d,", S.m[s->model].name, s->seed, round + 1);
    return n > 0 && n < (int)sizeof w && !strncmp(S.keptinfo, w, (size_t)n);
}
static char ROUND_HEAD[200];      /* the round line over the pictures as last drawn (the self-test logs it) */
/* the last keep taken back: each game folder gets its picture from before (backup\STAMP); where there was none, the
   kept picture is moved to backup\STAMP-undone (nothing is deleted). kept.txt becomes kept-undone.txt */
static void undo_keep(void) {
    char dst[MAX_PATH], bk[MAX_PATH], un[MAX_PATH], line[300]; int i, ok = 1, item = S.undo_item;
    if (item < 0) return;
    for (i = 0; i < N_GAME; i++) {
        snprintf(dst, sizeof dst, "%s\\%03d.png", GAMEDIRS[i], item);
        snprintf(un, sizeof un, "%s\\backup\\%s-undone\\%s", WORK, S.undo_stamp, GAMETAG[i]); mkdirs(un);
        snprintf(un + strlen(un), sizeof un - strlen(un), "\\%03d.png", item);
        if (exists(dst) && !CopyFileA(dst, un, FALSE)) { vlog(VLOG_ERR, "undo", "could not save %s to %s: %s", dst, un, vlog_errno()); ok = 0; continue; }
        if (S.undo_had[i]) {
            snprintf(bk, sizeof bk, "%s\\backup\\%s\\%s\\%03d.png", WORK, S.undo_stamp, GAMETAG[i], item);
            if (!CopyFileA(bk, dst, FALSE)) { vlog(VLOG_ERR, "undo", "could not put %s back: %s", bk, vlog_errno()); ok = 0; }
        } else if (exists(dst) && !MoveFileExA(dst, un, MOVEFILE_REPLACE_EXISTING)) { vlog(VLOG_ERR, "undo", "could not move %s to %s: %s", dst, un, vlog_errno()); ok = 0; }
    }
    /* kept.txt as it was before this keep (keep() saved it to backup\STAMP\NNN-kept.txt): after two keeps of one item,
       undoing the second names the first again, as its picture is back. No kept.txt before: none now */
    itemdir(item, dst, sizeof dst); strcat(dst, "\\kept.txt");
    itemdir(item, un, sizeof un); strcat(un, "\\kept-undone.txt");
    if (exists(dst)) MoveFileExA(dst, un, MOVEFILE_REPLACE_EXISTING);
    snprintf(bk, sizeof bk, "%s\\backup\\%s\\%03d-kept.txt", WORK, S.undo_stamp, item);
    if (exists(bk) && !CopyFileA(bk, dst, FALSE)) { vlog(VLOG_ERR, "undo", "could not put %s back: %s", bk, vlog_errno()); ok = 0; }
    snprintf(line, sizeof line, "%s  %03d UNDONE (the pictures from before put back; the kept one in backup\\%s-undone)", S.undo_stamp, item, S.undo_stamp);
    S.kept[item] = (unsigned char)(exists(dst) != 0);
    snprintf(dst, sizeof dst, "%s\\keep.txt", WORK); append_line(dst, line);
    if (item == S.item) read_kept(item);
    S.undo_item = -1;
    if (ok) status("%03d: the keep is undone; the picture from before is back in the game folders.", item);
    else status("Undo failed for part of it: %s", vlog_last());
}

/* Ctrl+Z: the last thing done this session, a keep or a setting change (B5) */
static void uncull(void);
/* three undo stacks (review 12-02): keeps (S.undo), setting changes (S.sundo) and N's culls (S.cull), 64 each, so a
   setting change or a cull never pushes a keep off; the newest entry of any of them (seq) is undone first.
   undo_newest: 0 nothing, 1 a keep, 2 a setting change, 3 a cull */
static int undo_newest(void) {
    unsigned k = S.nundo ? S.undo[S.nundo - 1].seq : 0, st = S.nsundo ? S.sundo[S.nsundo - 1].seq : 0, c = S.ncull ? S.cull[S.ncull - 1].seq : 0;
    if (S.ncull && (!S.nundo || c > k) && (!S.nsundo || c > st)) return 3;
    if (S.nsundo && (!S.nundo || st > k)) return 2;
    return S.nundo ? 1 : 0;
}
static int undo_set(void) {   /* the set the next undo belongs to */
    int w = undo_newest(); return w == 3 ? S.cull[S.ncull - 1].set : w == 2 ? S.sundo[S.nsundo - 1].set : S.undo[S.nundo - 1].set; }
static const char *SET_NAME(int on) { return on ? "the inbox set" : "the game's set"; }
static void undo_any(void) {
    int u, w = undo_newest();
    if (!w || S.busy) return;
    if (undo_set() != INBOX_ON) {      /* review 12-02: its folders are the other set's; it stays on the stack */
        status("The last thing to undo was done in %s: show it (Pictures) to undo it.", SET_NAME(undo_set()));
        vlog(VLOG_INFO, "undo", "refused: the entry is from %s, %s is shown", SET_NAME(undo_set()), SET_NAME(INBOX_ON)); return; }
    if (w == 3) { uncull(); return; }
    if (w == 1) {
        u = --S.nundo;
        S.undo_item = S.undo[u].item; memcpy(S.undo_had, S.undo[u].had, sizeof S.undo_had); snprintf(S.undo_stamp, sizeof S.undo_stamp, "%s", S.undo[u].stamp);
        undo_keep(); return;
    }
    u = S.nsundo - 1;
    if (S.sundo[u].item == S.item || (!S.sundo[u].own && !S.own_opt)) {     /* the common settings: from any item (review 3, P3-7) */
        char d[600]; S.nsundo--; S.opt = S.sundo[u].opt; UNDOING = 1;
        shrink_describe(&S.opt, d, sizeof d); vlog(VLOG_INFO, "undo", "settings back to before: %s", d);
        status("Settings back to how they were (Ctrl+Z again goes further back).");
    } else status("That setting change was on item %03d: go there to undo it.", S.sundo[u].item);
}
static const char *undo_what(char *b, size_t n) {
    int w = undo_newest();
    if (!w) { b[0] = 0; return b; }
    if (undo_set() != INBOX_ON) snprintf(b, n, "Undo: show %s first", SET_NAME(undo_set()));
    else if (w == 3) snprintf(b, n, "Bring back the thrown-out picture (Ctrl+Z)");
    else if (w == 1) snprintf(b, n, "Undo the keep of %03d (Ctrl+Z)", S.undo[S.nundo - 1].item);
    else if (!(S.sundo[S.nsundo - 1].item == S.item || (!S.sundo[S.nsundo - 1].own && !S.own_opt)))     /* undo_any's own test (review 4, P3-7) */
        snprintf(b, n, "Undo the setting change on %03d (go to it)", S.sundo[S.nsundo - 1].item);
    else snprintf(b, n, "Undo the setting change (Ctrl+Z)");
    return b;
}
