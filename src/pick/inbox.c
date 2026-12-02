/* pick/inbox.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- the inbox (the user's yes, 2026-12-01, Q4)
   Pictures sent from pixelhunter land in out\inbox beside the exe (TITLE.png + TITLE.LICENSE.txt). "Take new pictures"
   copies each 16 x 16 .png into a set of its own, out\inbox-set: sprites\NNN.png (the next free number), names.txt,
   desc.txt (the title), licences\NNN.LICENSE.txt. The sent files stay where they are; anything else is named in the
   Problem line once (path and reason). The set has its own work folder and its own kept folder (kept\NNN.png with its
   licence beside it): the game's folders are never touched while it is shown. */
static char INBOX_IN[MAX_PATH];
static struct { char spr[MAX_PATH], names[MAX_PATH], work[MAX_PATH], desc[4][MAX_PATH], gtag[4][16]; const char *gd[4]; int ndesc, ngame; } GAME_PATHS;
static char INBOX_SPR[MAX_PATH], INBOX_NAMES[MAX_PATH], INBOX_DESC[MAX_PATH], INBOX_KEPT[MAX_PATH], INBOX_WORK[MAX_PATH];
static char INBOX_ROOT[MAX_PATH];      /* "" = EXEDIR\out (the real inbox); a self-test sets a sandbox (pixelhunter's F11) */
static void inbox_paths(void) {
    char base[MAX_PATH];
    if (INBOX_ROOT[0]) snprintf(base, sizeof base, "%s", INBOX_ROOT); else snprintf(base, sizeof base, "%s\\out", EXEDIR);
    snprintf(INBOX_IN, MAX_PATH, "%s\\inbox", base); snprintf(INBOX_SET, MAX_PATH, "%s\\inbox-set", base);
    snprintf(INBOX_SPR, MAX_PATH, "%s\\sprites", INBOX_SET); snprintf(INBOX_NAMES, MAX_PATH, "%s\\names.txt", INBOX_SET);
    snprintf(INBOX_DESC, MAX_PATH, "%s\\desc.txt", INBOX_SET); snprintf(INBOX_KEPT, MAX_PATH, "%s\\kept", INBOX_SET);
    snprintf(INBOX_WORK, MAX_PATH, "%s\\pick", INBOX_SET);
}
/* imported.txt, kept in memory (review 12-02: it was read again for every file every 2 s on the window's thread): read
   again only when its path, size or time changed. The names alone, each "\nNAME\n", for one search. */
static struct { char path[MAX_PATH]; ULONGLONG size, time; char *names; } IMP;
static int IMP_NOCACHE;     /* self-test --poll-time only: read it again every time, as before the cache, to compare */
static void imp_refresh(void) {           /* imported.txt read again when it changed (or always, IMP_NOCACHE) */
    char p[MAX_PATH]; WIN32_FILE_ATTRIBUTE_DATA fa; ULONGLONG sz = 0, tm = 0; size_t i;
    snprintf(p, sizeof p, "%s\\imported.txt", INBOX_SET);
    if (IMP_NOCACHE) { free(IMP.names); IMP.names = NULL; }
    if (GetFileAttributesExA(p, GetFileExInfoStandard, &fa)) {
        sz = ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow; tm = ((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime; }
    if (!IMP.names || strcmp(IMP.path, p) || IMP.size != sz || IMP.time != tm) {
        char *t = sz ? read_all(p, NULL) : NULL, *l; Buf b = { 0 };
        buf_str(&b, "\n");
        if (t) for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) { char *tab = strchr(l, '\t'); if (tab) *tab = 0; buf_str(&b, l); buf_str(&b, "\n"); }
        buf_add(&b, "", 1); free(t);
        for (i = 0; i < b.n; i++) b.p[i] = (unsigned char)tolower(b.p[i]);
        free(IMP.names); IMP.names = (char *)b.p; snprintf(IMP.path, sizeof IMP.path, "%s", p); IMP.size = sz; IMP.time = tm;
    }
}
static int imp_has(const char *name) {   /* in imported.txt as last read (imp_refresh) */
    char key[MAX_PATH + 4]; size_t i;
    snprintf(key, sizeof key, "\n%s\n", name); for (i = 0; key[i]; i++) key[i] = (char)tolower((unsigned char)key[i]);
    return IMP.names && strstr(IMP.names, key) != NULL;
}
static int inbox_seen(const char *name) { imp_refresh(); return imp_has(name); }   /* taken or refused before: never again */
/* how long ago a file was last written, in seconds (-1: not there). A sent file younger than INBOX_SETTLE may still
   be being copied (pixelhunter copies the licence, then the picture, not atomically): it waits. A broken one is
   refused for good only when older than INBOX_GIVEUP; until then it waits too (review 12-02). */
enum { INBOX_SETTLE = 5, INBOX_GIVEUP = 60 };
static double file_age(const char *p) {
    WIN32_FILE_ATTRIBUTE_DATA fa; FILETIME now; ULONGLONG a, b;
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &fa)) return -1;
    GetSystemTimeAsFileTime(&now);
    a = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime; b = ((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    return a > b ? (double)(a - b) / 1e7 : 0;
}
/* sent pictures not taken yet: the window asks every 2 s. The count depends only on the inbox folder's names and on
   imported.txt: when neither changed since the last time (the folder's time, imported.txt's size and time), the last
   count stands and nothing else is read (review 12-02) */
static int inbox_waiting(void) {
    static char lastdir[MAX_PATH]; static ULONGLONG lastdt, lastsz, lasttm; static int lastn = -1;
    char pat[MAX_PATH]; WIN32_FIND_DATAA fd; WIN32_FILE_ATTRIBUTE_DATA da; HANDLE h; int n = 0; ULONGLONG dt = 0;
    if (GetFileAttributesExA(INBOX_IN, GetFileExInfoStandard, &da)) dt = ((ULONGLONG)da.ftLastWriteTime.dwHighDateTime << 32) | da.ftLastWriteTime.dwLowDateTime;
    imp_refresh();
    if (!IMP_NOCACHE && lastn >= 0 && dt == lastdt && IMP.size == lastsz && IMP.time == lasttm && !strcmp(lastdir, INBOX_IN)) return lastn;
    snprintf(pat, sizeof pat, "%s\\*.*", INBOX_IN);
    if ((h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do { size_t L = strlen(fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (L > 12 && !_stricmp(fd.cFileName + L - 12, ".LICENSE.txt")) continue;
            n += IMP_NOCACHE ? !inbox_seen(fd.cFileName) : !imp_has(fd.cFileName); } while (FindNextFileA(h, &fd));
        FindClose(h); }
    snprintf(lastdir, sizeof lastdir, "%s", INBOX_IN); lastdt = dt; lastsz = IMP.size; lasttm = IMP.time; lastn = n;
    return n;
}
/* the inbox's own licence lock (MCP 2026-12-01; pixelhunter's check is the first lock, this is the second). TITLE.png is
   taken only when TITLE.LICENSE.txt beside it has a "License : ..." line (pixelhunter's sidecar) that names CC0 or CC-BY
   ("CC BY", "CC Attribution"), OGA-BY (the credit travels with the picture into licences\) or Public Domain / Public
   Domain Mark (recorded as PD; MCP 12-01), and nothing that limits use: refused are NC / NonCommercial, ND / NoDerivs,
   SA / ShareAlike, GPL, "see page", and any licence not named above (unknown, "OGA" alone). Returns 1 allowed, 0 refused (why says what), -1 no licence file yet (the picture waits:
   it is not marked as seen, so it is taken once its licence arrives), -2 unreadable or no License line (it may still be
   being copied: the caller lets it wait while it is young). */
static int ci_has(const char *a, const char *b) {     /* b in a, any case */
    size_t i, j, la = strlen(a), lb = strlen(b);
    for (i = 0; i + lb <= la; i++) { j = 0; while (j < lb && tolower((unsigned char)a[i + j]) == tolower((unsigned char)b[j])) j++; if (j == lb) return 1; }
    return 0;
}
static int inbox_licence(const char *licpath, char *why, size_t n) {
    char *t, *l, val[200] = "", tok[200]; int has0 = 0, hasby = 0, hascc = 0, hasoga = 0, haspub = 0, hasdom = 0, bad = 0, vague = 0, i = 0;
    if (!exists(licpath)) { snprintf(why, n, "no licence file beside it yet"); return -1; }
    if (!(t = read_all(licpath, NULL))) { snprintf(why, n, "its licence file could not be read"); return -2; }
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        while (*l == ' ' || *l == '\t') l++;
        if (!_strnicmp(l, "License", 7) || !_strnicmp(l, "Licence", 7)) { char *c = strchr(l, ':'); if (c) { c++; while (*c == ' ') c++; snprintf(val, sizeof val, "%s", c); break; } }
    }
    free(t);
    if (!val[0]) { snprintf(why, n, "its licence file names no licence (no \"License :\" line)"); return -2; }
    for (const char *p = val;; p++) {          /* tokens: letters and digits */
        if (isalnum((unsigned char)*p)) { if (i < (int)sizeof tok - 1) tok[i++] = *p; continue; }
        tok[i] = 0;
        if (i) {
            if (!_stricmp(tok, "NC") || !_stricmp(tok, "ND") || !_stricmp(tok, "SA") || ci_has(tok, "NonCommercial") || ci_has(tok, "NoDeriv") ||
                ci_has(tok, "ShareAlike") || ci_has(tok, "GPL")) bad = 1;
            if (!_stricmp(tok, "see") || !_stricmp(tok, "unknown")) vague = 1;
            if (!_stricmp(tok, "CC0")) has0 = 1;
            if (!_stricmp(tok, "CC")) hascc = 1;
            if (!_stricmp(tok, "OGA")) hasoga = 1;
            if (!_stricmp(tok, "Public")) haspub = 1;
            if (!_stricmp(tok, "Domain")) hasdom = 1;
            if (!_stricmp(tok, "BY") || !_stricmp(tok, "Attribution")) hasby = 1;
        }
        i = 0; if (!*p) break;
    }
    if (bad) { snprintf(why, n, "its licence \"%s\" limits use (NC, ND, SA or GPL)", val); return 0; }
    if (vague) { snprintf(why, n, "its licence \"%s\" is not stated (see page / unknown)", val); return 0; }
    if (ci_has(val, "(check)") || ci_has(val, "unverified") || strchr(val, '?')) {     /* pixelhunter's "not sure" marks (its G13) */
        snprintf(why, n, "its licence \"%s\" is marked not sure ((check) / unverified / ?)", val); return 0; }
    if (has0 || (hascc && hasby) || (hasoga && hasby)) { snprintf(why, n, "%s", val); return 1; }
    if (haspub && hasdom) { snprintf(why, n, "PD (%s)", val); return 1; }      /* MCP 12-01: free to use; recorded as PD, not CC0 */
    snprintf(why, n, "its licence \"%s\" is not CC0, CC-BY, OGA-BY or Public Domain", val); return 0;
}
static int inbox_take(void) {
    char pat[MAX_PATH], src[MAX_PATH], dst[MAX_PATH], seenp[MAX_PATH], line[MAX_PATH + 64]; WIN32_FIND_DATAA fd; HANDLE h; int taken = 0;
    mkdirs(INBOX_IN); mkdirs(INBOX_SPR); snprintf(dst, sizeof dst, "%s\\licences", INBOX_SET); mkdirs(dst);
    snprintf(seenp, sizeof seenp, "%s\\imported.txt", INBOX_SET);
    snprintf(pat, sizeof pat, "%s\\*.*", INBOX_IN);
    if ((h = FindFirstFileA(pat, &fd)) == INVALID_HANDLE_VALUE) return 0;
    do {
        size_t L = strlen(fd.cFileName); int w, hh, k; unsigned char *d; char title[200], *dot, licwhy[300] = "";
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (L > 12 && !_stricmp(fd.cFileName + L - 12, ".LICENSE.txt")) continue;
        if (inbox_seen(fd.cFileName)) continue;
        snprintf(src, sizeof src, "%s\\%s", INBOX_IN, fd.cFileName);
        {   char lp2[MAX_PATH]; double ap = file_age(src), al = -1;      /* still being copied: it waits (not marked as seen) */
            if (L >= 4) { snprintf(lp2, sizeof lp2, "%s\\%.*s.LICENSE.txt", INBOX_IN, (int)(L - 4), fd.cFileName); al = file_age(lp2); }
            if ((ap >= 0 && ap < INBOX_SETTLE) || (al >= 0 && al < INBOX_SETTLE)) {
                vlog(VLOG_INFO, "inbox", "%s: waits: written moments ago (it may still be being copied)", src); continue; } }
        if (L < 4 || _stricmp(fd.cFileName + L - 4, ".png")) {
            vlog(VLOG_WARN, "inbox", "%s: not taken: voxup takes .png pictures only", src);
            snprintf(line, sizeof line, "%s\trefused: not a .png", fd.cFileName); append_line(seenp, line); continue; }
        if (!(d = load_rgba(src, &w, &hh))) {
            if (file_age(src) < INBOX_GIVEUP) { vlog(VLOG_WARN, "inbox", "%s: not taken yet: it cannot be read (it may still be being copied)", src); continue; }
            vlog(VLOG_WARN, "inbox", "%s: not taken: not a picture voxup can read", src);
            snprintf(line, sizeof line, "%s\trefused: unreadable", fd.cFileName); append_line(seenp, line); continue; }
        stbi_image_free(d);
        if (w != 16 || hh != 16) {
            vlog(VLOG_WARN, "inbox", "%s: not taken: it is %d x %d; the window works with 16 x 16 originals", src, w, hh);
            snprintf(line, sizeof line, "%s\trefused: %d x %d", fd.cFileName, w, hh); append_line(seenp, line); continue; }
        {   char lp[MAX_PATH], why[300]; int lk;      /* the licence lock: before anything is copied */
            snprintf(lp, sizeof lp, "%s\\%.*s.LICENSE.txt", INBOX_IN, (int)(L - 4), fd.cFileName);
            lk = inbox_licence(lp, why, sizeof why);
            if (lk == -1) { vlog(VLOG_WARN, "inbox", "%s: not taken yet: %s (it is taken when the licence arrives)", src, why); continue; }
            if (lk == -2 && file_age(lp) < INBOX_GIVEUP) { vlog(VLOG_WARN, "inbox", "%s: not taken yet: %s (it may still be being copied)", src, why); continue; }
            if (lk <= 0) { vlog(VLOG_WARN, "inbox", "%s: not taken: %s", src, why);
                       snprintf(line, sizeof line, "%s\trefused: licence: %s", fd.cFileName, why); append_line(seenp, line); continue; }
            vlog(VLOG_INFO, "inbox", "%s: licence %s", fd.cFileName, why); snprintf(licwhy, sizeof licwhy, "%s", why);
        }
        for (k = 0; k < 512; k++) { snprintf(dst, sizeof dst, "%s\\%03d.png", INBOX_SPR, k); if (!exists(dst)) break; }
        if (k == 512) { vlog(VLOG_WARN, "inbox", "%s: not taken: the inbox set is full (512 pictures)", src); break; }
        if (!CopyFileA(src, dst, TRUE)) { vlog(VLOG_ERR, "inbox", "could not copy %s to %s: %s", src, dst, vlog_errno()); continue; }
        snprintf(title, sizeof title, "%.*s", (int)(L - 4), fd.cFileName);
        if ((dot = strrchr(title, '(')) && dot > title && dot[-1] == ' ') dot[-1] = 0;      /* "Title (2)" -> "Title" */
        snprintf(line, sizeof line, "%d: %s", k, title); append_line(INBOX_NAMES, line);
        snprintf(line, sizeof line, "%d|%s", k, title); append_line(INBOX_DESC, line);
        snprintf(src, sizeof src, "%s\\%.*s.LICENSE.txt", INBOX_IN, (int)(L - 4), fd.cFileName);
        snprintf(dst, sizeof dst, "%s\\licences\\%03d.LICENSE.txt", INBOX_SET, k);
        if (exists(src) && !CopyFileA(src, dst, FALSE)) vlog(VLOG_WARN, "inbox", "could not copy the licence %s: %s", src, vlog_errno());
        snprintf(line, sizeof line, "%s\ttaken as %03d, licence %s", fd.cFileName, k, licwhy); append_line(seenp, line);
        vlog(VLOG_INFO, "inbox", "took %s as %03d \"%s\"", fd.cFileName, k, title); taken++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return taken;
}
/* show the inbox set (on) or the game's sprites (off): the folders swapped, the names and items read again */
static void inbox_show(int on) {
    int i, k;
    if (on == INBOX_ON || S.busy) return;
    settings(1); stop_reshape();
    queue_save(); S.qrun = 0;          /* the queue is the set's own (WORK\queue.txt): saved here, the other set's read below */
    if (on) {
        snprintf(GAME_PATHS.spr, MAX_PATH, "%s", P_SPRITES); snprintf(GAME_PATHS.names, MAX_PATH, "%s", P_NAMES); snprintf(GAME_PATHS.work, MAX_PATH, "%s", WORK);
        GAME_PATHS.ndesc = N_DESC; for (i = 0; i < 4; i++) { snprintf(GAME_PATHS.desc[i], MAX_PATH, "%s", P_DESC[i]); GAME_PATHS.gd[i] = GAMEDIRS[i]; snprintf(GAME_PATHS.gtag[i], 16, "%s", GAMETAG[i]); }
        GAME_PATHS.ngame = N_GAME;
        snprintf(P_SPRITES, MAX_PATH, "%s", INBOX_SPR); snprintf(P_NAMES, MAX_PATH, "%s", INBOX_NAMES); snprintf(WORK, MAX_PATH, "%s", INBOX_WORK);
        N_DESC = 1; snprintf(P_DESC[0], MAX_PATH, "%s", INBOX_DESC);
        GAMEDIRS[0] = INBOX_KEPT; N_GAME = 1; snprintf(GAMETAG[0], 16, "kept");
    } else {
        snprintf(P_SPRITES, MAX_PATH, "%s", GAME_PATHS.spr); snprintf(P_NAMES, MAX_PATH, "%s", GAME_PATHS.names); snprintf(WORK, MAX_PATH, "%s", GAME_PATHS.work);
        N_DESC = GAME_PATHS.ndesc; for (i = 0; i < 4; i++) { snprintf(P_DESC[i], MAX_PATH, "%s", GAME_PATHS.desc[i]); GAMEDIRS[i] = GAME_PATHS.gd[i]; snprintf(GAMETAG[i], 16, "%s", GAME_PATHS.gtag[i]); }
        N_GAME = GAME_PATHS.ngame;
    }
    INBOX_ON = on; mkdirs(WORK); queue_load();
    for (k = 0; k < 512; k++) { S.name[k][0] = 0; free(S.desc[k]); S.desc[k] = NULL; }
    load_names(); for (k = 0; k < N_DESC; k++) load_desc(P_DESC[k]);
    scan_items(); S.pos = 0;
    if (S.nlist) choose(0);
    vlog(VLOG_INFO, "inbox", "%s: %d items", on ? "the inbox set shown" : "the game's sprites shown", S.nlist);
}
