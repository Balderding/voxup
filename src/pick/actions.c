/* pick/actions.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- the item filter (the Find box): words, all must fit:
   a number (the item's number starts with it), kept, new (not kept), tilted, queued, or a part of the name */
static int item_tilted(int k) {
    if (S.tilt[k] < 0) {
        char p[MAX_PATH]; int w, h; unsigned char *d; double t, el; int tl = 0;
        snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, k);
        if ((d = load_rgba(p, &w, &h))) { if (w == 16 && h == 16) upright_measure(d, 16, 16, &t, &el, &tl); stbi_image_free(d); }
        S.tilt[k] = (signed char)(tl != 0);
    }
    return S.tilt[k];
}
static int queued(int k) { int i; for (i = 0; i < S.nq; i++) if (S.queue[i] == k) return 1; return 0; }
static int item_fits(int k) {
    char f[48], *w, num[8], num3[8], nm[48]; int i;
    if (!S.find[0]) return 1;
    snprintf(f, sizeof f, "%s", S.find); for (i = 0; f[i]; i++) f[i] = (char)tolower((unsigned char)f[i]);
    snprintf(num, sizeof num, "%d", k); snprintf(num3, sizeof num3, "%03d", k);
    snprintf(nm, sizeof nm, "%s", S.name[k]); for (i = 0; nm[i]; i++) nm[i] = (char)tolower((unsigned char)nm[i]);
    for (w = strtok(f, " ,"); w; w = strtok(NULL, " ,")) {
        if (isdigit((unsigned char)w[0])) { if (strncmp(num, w, strlen(w)) && strncmp(num3, w, strlen(w))) return 0; }
        else if (!strcmp(w, "kept")) { if (!S.kept[k]) return 0; }
        else if (!strcmp(w, "new")) { if (S.kept[k]) return 0; }
        else if (!strcmp(w, "tilted")) { if (!item_tilted(k)) return 0; }
        else if (!strcmp(w, "queued")) { if (!queued(k)) return 0; }
        else if (!strstr(nm, w)) return 0;
    }
    return 1;
}
static int count_fits(void) { int i, n = 0; for (i = 0; i < S.nlist; i++) n += item_fits(S.list[i]); return n; }
static void step_item(int dir) {        /* the next / earlier item the filter lets through */
    int i, p = S.pos;
    for (i = 0; i < S.nlist; i++) { p = (p + dir + S.nlist) % S.nlist; if (item_fits(S.list[p])) { choose(p); return; } }
    status("No item fits \"%s\".", S.find);
}
static void first_fit(void) { int i; for (i = 0; i < S.nlist; i++) if (item_fits(S.list[i])) { if (i != S.pos) choose(i); return; } status("No item fits \"%s\".", S.find); }

/* ---------------------------------------------------------------- the queue: a round drawn for each item in turn
   (overnight), with the model counts and settings as they are; work\queue.txt */
static void queue_save(void) {
    char p[MAX_PATH]; Buf b = { 0 }; int i; char l[16];
    for (i = 0; i < S.nq; i++) { snprintf(l, sizeof l, "%d\r\n", S.queue[i]); buf_str(&b, l); }
    snprintf(p, sizeof p, "%s\\queue.txt", WORK); write_all(p, b.p ? (char *)b.p : "", b.n); free(b.p);
}
static void queue_load(void) {
    char p[MAX_PATH], *t, *l; snprintf(p, sizeof p, "%s\\queue.txt", WORK); S.nq = 0;
    if (!(t = read_all(p, NULL))) return;
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) { int k = atoi(l); if (k >= 0 && k < 512 && S.nq < 512 && !queued(k)) S.queue[S.nq++] = k; }
    free(t);
}
static void queue_toggle(int k) {
    int i;
    for (i = 0; i < S.nq; i++) if (S.queue[i] == k) { memmove(S.queue + i, S.queue + i + 1, sizeof(int) * (size_t)(S.nq - i - 1)); S.nq--; queue_save(); status("%03d taken off the queue (%d left).", k, S.nq); return; }
    if (S.nq < 512) { S.queue[S.nq++] = k; queue_save(); status("%03d is on the queue (%d): Run queue draws a round of each.", k, S.nq); }
}
static void queue_add_fits(void) { int i, n = 0; for (i = 0; i < S.nlist; i++) { int k = S.list[i]; if (item_fits(k) && !queued(k) && S.nq < 512) { S.queue[S.nq++] = k; n++; } } queue_save(); status("%d item(s) put on the queue (%d on it).", n, S.nq); }
/* the main loop, when nothing draws: the next queued item's round. An item leaves the queue only when its round has
   started; when one cannot start, the queue stops and says why, the item still first on it (review A5) */
static void queue_tick(void) {
    int k, i, nr0; char d[64];
    if (!S.qrun || S.busy || S.rs_busy) return;
    if (!S.nq) { S.qrun = 0; status("The queue is done."); return; }
    k = S.queue[0];
    for (i = 0; i < S.nlist && S.list[i] != k; i++) ;
    if (i == S.nlist) { S.qrun = 0; status("Queue stopped: %03d is not one of the items voxup shows (voxup.ini items = and skip =): take it off the queue (Q on it), then R to go on.", k); return; }
    if (S.list[S.pos] != k) choose(i);
    nr0 = S.nr; start_round();
    if (S.nr > nr0) { memmove(S.queue, S.queue + 1, sizeof(int) * (size_t)(S.nq - 1)); S.nq--; queue_save(); return; }
    S.qrun = 0; unwrap(S.descbuf, d, sizeof d);
    if (round_size() < 1) status("Queue stopped at %03d: no model is set to draw (every count is 0, or none is on this computer). Set one, then R to go on.", k);
    else if (round_size() > MAXSHOT) status("Queue stopped at %03d: more than %d pictures a round. Set fewer, then R to go on.", k, MAXSHOT);
    else if (!d[0]) status("Queue stopped at %03d: it has no description. Write one, then R to go on.", k);
    else if (S.nr >= MAXR) status("Queue stopped at %03d: it has %d rounds, the most one item can keep.", k, MAXR);
    else status("Queue stopped at %03d: its round did not start.", k);
    vlog(VLOG_WARN, "queue", "stopped at %03d: no round started", k);
}

/* ---------------------------------------------------------------- one picture thrown out (right-click, Delete) and
   drawn again in its place with a new seed; rejected.txt keeps it out of the round when the item is loaded again
   (its files stay) */
static void redraw_one(int k) {
    Round *R; Shot *s; char p[MAX_PATH], l[80]; unsigned sd; HANDLE th;
    if (!S.nr || S.cur >= S.nr) return;
    R = &S.r[S.cur]; if (k < 0 || k >= R->n) return;
    s = &R->s[k];
    if (s->st == ST_DRAW || s->st == ST_WAIT) return;
    if (s->hid) { status("That picture is thrown out already (Ctrl+Z brings it back)."); return; }
    if (S.busy && S.drawing_round != S.cur) { status("Another round is drawing: throw this one out when it is done."); return; }
    if (!S.m[s->model].ready) { status("%s is not on this computer any more.", S.m[s->model].name); return; }
    stop_reshape();
    if (s->st == ST_DONE) { itemdir(S.item, p, sizeof p); strcat(p, "\\rejected.txt"); snprintf(l, sizeof l, "%s %u", S.m[s->model].id, s->seed); append_line(p, l); }
    EnterCriticalSection(&S.cs);
    if (s->bm) DeleteObject(s->bm); s->bm = NULL; free(s->res); s->res = NULL; if (s->drw) stbi_image_free(s->drw); s->drw = NULL;
    s->gen = 0; s->bmgen = 0; s->err[0] = 0;
    do sd = rnd(); while (seed_used(sd));
    s->seed = sd; s->src = S.from == FROM_UP && S.has_up ? FROM_UP : S.from; s->st = ST_WAIT;
    {   /* the box now says something else than when the round was drawn: this picture's own line (review 2, P3-2) */
        char was[4096], now[4096], rp[MAX_PATH], line[4200], *t2, *q2, *e2; was[0] = 0;
        unwrap(S.descbuf, now, sizeof now); round_info_path(S.item, S.cur, rp, sizeof rp);
        if ((t2 = read_all(rp, NULL)) && (q2 = strstr(t2, "\ndescription: "))) { q2 += 14; if ((e2 = strpbrk(q2, "\r\n"))) *e2 = 0; snprintf(was, sizeof was, "%s", q2); }
        free(t2);
        if (strcmp(was, now)) { snprintf(line, sizeof line, "redraw %s %u description: %s", S.m[s->model].id, sd, now); append_line(rp, line); }
    }
    {   int running = S.busy != 0;       /* tested under S.cs: the worker looks again under it before it ends */
        if (!running) { S.drawing_round = S.cur; S.stop = 0; InterlockedExchange(&S.busy, 1); }
        LeaveCriticalSection(&S.cs);
        if (S.sel == k) S.sel = -1;
        S.pv_for = -1; S.cmp_for = -1;
        kick_reshape();
        status("Picture %d thrown out: a new one is drawn in its place.", k + 1);
        if (running) return;             /* the drawing round's worker comes to it */
    }
    th = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    if (th) CloseHandle(th); else { InterlockedExchange(&S.busy, 0); status("Could not start the drawing thread: %s", vlog_errno()); }
}

/* ---------------------------------------------------------------- N: one picture thrown out with NO new one drawn
   (a fast cull queues no GPU work), and the next picture chosen. Only a finished picture (one drawing or waiting: refused).
   It is marked hidden in place, never taken out of the round, so the drawing thread, the reshaper and the choice keep
   their places, also while the round is still drawing. rejected.txt keeps it out when the item is loaded again; Ctrl+Z
   writes "UNREJECT MODEL SEED" and shows it again. */
static void cull_one(int k) {
    Round *R; Shot *s; char p[MAX_PATH], l[80]; int j, c;
    if (!S.nr || S.cur >= S.nr) return;
    R = &S.r[S.cur]; if (k < 0 || k >= R->n) { status("Choose a picture first (click it or use the arrow keys), then N throws it out."); return; }
    s = &R->s[k];
    if (s->st == ST_DRAW || s->st == ST_WAIT) { status("Picture %d is still being drawn: throw it out when it is done.", k + 1); return; }
    if (s->st != ST_DONE || s->hid) return;
    itemdir(S.item, p, sizeof p); strcat(p, "\\rejected.txt"); snprintf(l, sizeof l, "%s %u", S.m[s->model].id, s->seed); append_line(p, l);
    s->hid = 1;
    if (S.ncull == 64) { memmove(&S.cull[0], &S.cull[1], sizeof S.cull[0] * 63); S.ncull--; }   /* only culls fall off this stack */
    c = S.ncull++; S.cull[c].item = S.item; S.cull[c].round = S.cur; S.cull[c].k = k; S.cull[c].model = s->model; S.cull[c].seed = s->seed; S.cull[c].seq = ++S.useq; S.cull[c].set = INBOX_ON;
    S.pv_for = -1; S.cmp_for = -1; S.sel = -1;
    for (j = 1; j < R->n; j++) { int q = (k + j) % R->n; if (R->s[q].st == ST_DONE && !R->s[q].hid) { S.sel = q; break; } }
    vlog(VLOG_INFO, "pick", "%03d: %s seed %u thrown out (N)", S.item, S.m[s->model].id, s->seed);
    status("Picture %d thrown out, no new one drawn (Ctrl+Z brings it back).", k + 1);
}
static void uncull(void) {
    char p[MAX_PATH], l[96]; int c = --S.ncull, it = S.cull[c].item, rd = S.cull[c].round, k = S.cull[c].k;
    itemdir(it, p, sizeof p); strcat(p, "\\rejected.txt");
    snprintf(l, sizeof l, "UNREJECT %s %u", S.m[S.cull[c].model].id, S.cull[c].seed); append_line(p, l);
    vlog(VLOG_INFO, "undo", "%03d: %s seed %u brought back", it, S.m[S.cull[c].model].id, S.cull[c].seed);
    if (it == S.item && rd < S.nr && k < S.r[rd].n && S.r[rd].s[k].hid && S.r[rd].s[k].seed == S.cull[c].seed && S.r[rd].s[k].model == S.cull[c].model) {
        S.r[rd].s[k].hid = 0; S.cur = rd; S.sel = k; S.pv_for = -1; S.cmp_for = -1; kick_reshape();
        status("Picture %d is back.", k + 1);
    } else status("%03d's thrown-out picture comes back when %03d is shown again.", it, it);
}

/* ---------------------------------------------------------------- Compare: the chosen drawing through every preset,
   with a score each: shape (how much of the sprite and the original's box at this size cover each other), colour
   (the mean distance of each pixel from the original's nearest colour), lone (pixels of a colour no neighbour has) */
/* ref: the shape to match (the original 16 x 16, or the upright picture 32 x 32 for a drawing made from it) */
static int score_sprite(const unsigned char *spr, int W, int H, const unsigned char *ref, int rs, char *o, int n) {
    int x, y, both = 0, any = 0, lone = 0, cnt = 0, i, np = 0; double cerr = 0; unsigned char pal[256][3];
    for (i = 0; i < 256; i++) if (S.orig[i * 4 + 3] >= 128 && np < 256) { pal[np][0] = S.orig[i * 4]; pal[np][1] = S.orig[i * 4 + 1]; pal[np][2] = S.orig[i * 4 + 2]; np++; }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        const unsigned char *q = spr + ((size_t)y * W + x) * 4; int a = q[3] >= 128, b = ref[((y * rs / H) * rs + x * rs / W) * 4 + 3] >= 128;
        both += a && b; any += a || b;
        if (!a) continue;
        cnt++;
        if (np) { int best = 1 << 30; for (i = 0; i < np; i++) { int dr = q[0] - pal[i][0], dg = q[1] - pal[i][1], db = q[2] - pal[i][2], d = dr * dr + dg * dg + db * db; if (d < best) best = d; } cerr += sqrt((double)best); }
        { int same = 0, dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 }, j;
          for (j = 0; j < 4; j++) { int u = x + dx[j], v = y + dy[j]; const unsigned char *r; if (u < 0 || v < 0 || u >= W || v >= H) continue; r = spr + ((size_t)v * W + u) * 4; if (r[3] >= 128 && r[0] == q[0] && r[1] == q[1] && r[2] == q[2]) same = 1; }
          lone += !same; }
    }
    {   /* col only when the colours are not the original's own (then it is always 0); lone per 100 pixels (review A13) */
        int col = cnt ? (int)(cerr / cnt + 0.5) : 0, lp = cnt ? (lone * 100 + cnt / 2) / cnt : 0, fit = any ? both * 100 / any : 0;
        if (col) snprintf(o, (size_t)n, "fit %d%%  col %d  lone %d%%", fit, col, lp);
        else snprintf(o, (size_t)n, "fit %d%%  lone %d%%", fit, lp);
        return lp;        /* lone per 100 pixels: the set check uses it too (review 17) */
    }
}
static void compare_make(Shot *s) {
    char p[MAX_PATH]; int dw, dh, nn, i, W, H, z; unsigned char *d; static unsigned char out[128 * 128 * 4];
    /* made again for another item, round, picture or preset list, and after any setting change or upright Remake
       (both bump S.optgen): the colours, fit and upright box are part of every picture (review A9) */
    LONG key = (LONG)(S.item * 100000 + S.cur * 100 + S.sel), gen = S.optgen * 64 + S.np;
    if (S.cmp_for == key && S.cmp_gen == gen) return;
    for (i = 0; i < 17; i++) { if (S.cmp_bm[i]) DeleteObject(S.cmp_bm[i]); if (S.cmp_bm1[i]) DeleteObject(S.cmp_bm1[i]); S.cmp_bm[i] = S.cmp_bm1[i] = NULL; S.cmp_score[i][0] = 0; }
    S.cmp_for = key; S.cmp_gen = gen;
    shotpath(S.item, s, 0, p, sizeof p);
    if (!(d = stbi_load(p, &dw, &dh, &nn, 3))) { vlog(VLOG_WARN, "compare", "no drawing %s", p); return; }
    for (i = 0; i < S.np && i < 16; i++) {
        ShrinkOpt o = S.opt; preset_apply_to(&o, i); shrink_size(&o, 16, 16, &W, &H);
        outline_for(&o, s->src);
        { int fw, fh; const unsigned char *fp = fit_for(s->src, &o, &fw, &fh); if (!shrink(d, dw, dh, fp, fw, fh, &o, out)) continue; }
        z = 96 / (W > H ? W : H); if (z < 1) z = 1;
        S.cmp_bm[i] = mkbmp(out, W, H, z, 0); S.cmp_w[i] = W * z; S.cmp_h[i] = H * z;
        S.cmp_bm1[i] = mkbmp(out, W, H, 1, 0); S.cmp_w1[i] = W; S.cmp_h1[i] = H;     /* as small as in the game */
        if (s->src == FROM_UP && S.has_up) score_sprite(out, W, H, S.up, 32, S.cmp_score[i], sizeof S.cmp_score[i]);
        else score_sprite(out, W, H, S.orig, 16, S.cmp_score[i], sizeof S.cmp_score[i]);
    }
    stbi_image_free(d);
}

/* ---------------------------------------------------------------- keys (none while a text box is typed in) */
static void after_keep(void) {          /* "After Keep: the next new item" */
    int i, p = S.pos;
    if (!S.auto_next || S.busy) return;
    for (i = 0; i < S.nlist; i++) { p = (p + 1) % S.nlist; if (!S.kept[S.list[p]] && item_fits(S.list[p])) { choose(p); return; } }
}
static void keep_next(void) { int n = S.nkeeps; keep(); if (S.nkeeps != n) after_keep(); }
static void move_sel(int dx, int dy) {
    Round *R; int k;
    if (!S.nr) return;
    R = &S.r[S.cur]; if (!R->n) return;
    k = S.sel < 0 ? 0 : S.sel + dx + dy * (S.per > 0 ? S.per : 5);     /* up/down: a row of the grid as it is laid out now */
    if (k < 0) k = 0;
    if (k >= R->n) k = R->n - 1;
    {   int d = dx + dy < 0 ? -1 : 1, q;      /* a thrown-out cell (N) is stepped over */
        for (q = k; q >= 0 && q < R->n && R->s[q].hid; q += d) ;
        if (q < 0 || q >= R->n) for (q = k; q >= 0 && q < R->n && R->s[q].hid; q -= d) ;
        if (q < 0 || q >= R->n) return;
        k = q; }
    S.sel = k; if (S.tab == 1) S.tab = 0;
}
static void fold_set(int side, int f);
static void write_credits(void);     /* pick/inbox.c: CREDITS.txt for the kept inbox pictures (C) */
static void set_tab(int t) { S.tab = t; if (S.fold[1]) fold_set(1, 0); }
static int ov_is_open(void); static void ov_open(void); static void ov_close(void);   /* pick/overview.c */
static int hotkey(int vk) {
    int ctrl = GetKeyState(VK_CONTROL) < 0, busy = S.busy != 0;
    if (ov_is_open()) { if (vk == VK_ESCAPE || vk == 'V') ov_close(); return 1; }      /* the kept-set page: read-only, Esc or V shuts it */
    switch (vk) {
    case VK_PRIOR: if (!busy) step_item(-1); return 1;
    case VK_NEXT: if (!busy) step_item(1); return 1;
    case VK_LEFT: if (ctrl) fold_set(0, !S.fold[0]); else move_sel(-1, 0); return 1;      /* Ctrl+Left / Right: fold a side, any layout (review 3, P3-7) */
    case VK_RIGHT: if (ctrl) fold_set(1, !S.fold[1]); else move_sel(1, 0); return 1;
    case VK_UP: move_sel(0, -1); return 1;
    case VK_DOWN: move_sel(0, 1); return 1;
    case VK_SPACE: if (!busy) start_round(); return 1;
    case VK_RETURN: case 'K': if (!ctrl) keep_next(); return 1;
    case VK_DELETE: case 'X': redraw_one(S.sel); return 1;
    case 'N': if (!ctrl) cull_one(S.sel); return !ctrl;
    case 'Z': if (ctrl && !busy) undo_any(); else if (ctrl && (S.nundo || S.nsundo || S.ncull)) status("Undo after the round is drawn, or Esc to stop it first."); return ctrl;
    case VK_ESCAPE: if (busy && !S.stop) { InterlockedExchange(&S.stop, 1); status("Stopping after this picture...");
#if SD_BUILT
                        if (SDX_DRAWING && SDX) sd_cancel_generation(SDX, SD_CANCEL_ALL);
#endif
                    } S.qrun = 0; return 1;
    case VK_HOME: case VK_OEM_COMMA: if (S.cur > 0) { S.cur--; S.sel = -1; kick_reshape(); } return 1;
    case VK_END: case VK_OEM_PERIOD: if (S.cur < S.nr - 1) { S.cur++; S.sel = -1; kick_reshape(); } return 1;
    case 'F': if (ctrl) { S.find_focus = 1; return 1; } return 0;
    case VK_OEM_4: if (ctrl) { fold_set(0, !S.fold[0]); return 1; } return 0;      /* Ctrl+[ : the left panel folded / open */
    case VK_OEM_6: if (ctrl) { fold_set(1, !S.fold[1]); return 1; } return 0;      /* Ctrl+] : the right panel */
    case VK_OEM_2: S.find_focus = 1; return 1;                     /* the / key */
    case 'Q': queue_toggle(S.item); return 1;
    case 'R': if (!busy && S.nq) { S.qrun = 1; status("Running the queue: a round for each of %d item(s).", S.nq); } return 1;
    case '1': set_tab(0); return 1;
    case '2': set_tab(1); return 1;
    case '3': set_tab(2); return 1;
    case 'O': S.opt.colours = C_ORIGINAL; return 1;
    case 'M': S.opt.colours = C_OWN; return 1;
    case 'C': if (!ctrl) write_credits(); return !ctrl;      /* the inbox set's CREDITS.txt (Ctrl+C left alone) */
    case 'V': if (!ctrl) ov_open(); return !ctrl;            /* the kept-set page (review 16) */
    case 'B': if (!ctrl) S.blink = 1; return !ctrl;          /* held: the chosen sprite and the original swap (WM_KEYUP ends it) */
    }
    if (vk >= VK_F1 && vk <= VK_F12 && vk - VK_F1 < S.np && !S.phid[vk - VK_F1]) { preset_apply_to(&S.opt, vk - VK_F1); status("Preset: %s", S.pname[vk - VK_F1]); return 1; }
    return 0;
}

