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
/* the queue as a set (INQ), kept with S.queue where it changes (queue_load, _toggle, _add_fits, _tick); FIT_QV counts
   those changes, for the Find answers kept below (w5c: queued() went through the queue, up to 512 x 512 a frame) */
static unsigned char INQ[512]; static unsigned FIT_QV;
static int queued(int k) { int i; if (k >= 0 && k < 512) return INQ[k]; for (i = 0; i < S.nq; i++) if (S.queue[i] == k) return 1; return 0; }
static int item_fits(int k) {
    char f[48], *w, num[8], num3[8], nm[48]; int i;
    if (!S.find[0]) return 1;
    BN_FIT++;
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
static int shown_order(int *ord, int *rank);     /* below: the grid's order (S: best guess first) */
/* the Find box's answers per item, kept while what they depend on is the same: the words, the item list, the names,
   the kept marks and the queue (FIT_QV). A tilt mark only ever goes from "not measured" to what item_tilted measures,
   so it changes no answer. fits_sync() before a pass over the list; fit_cached(k) is item_fits(k) (w5c: every frame
   worked each item's answer out, with snprintf and strtok, twice in GUICy) */
static struct { int valid, nlist, count; unsigned qv; char find[48]; int list[512]; unsigned char kept[512]; char name[512][48]; unsigned char have[512], ok[512]; } FC;
static void fits_sync(void) {
    if (FC.valid && FC.qv == FIT_QV && FC.nlist == S.nlist && !strcmp(FC.find, S.find) && !memcmp(FC.list, S.list, sizeof(int) * (size_t)S.nlist) &&
        !memcmp(FC.kept, S.kept, sizeof FC.kept) && !memcmp(FC.name, S.name, sizeof FC.name)) return;
    FC.valid = 1; FC.qv = FIT_QV; FC.nlist = S.nlist; memcpy(FC.find, S.find, sizeof FC.find); memcpy(FC.list, S.list, sizeof FC.list);
    memcpy(FC.kept, S.kept, sizeof FC.kept); memcpy(FC.name, S.name, sizeof FC.name); memset(FC.have, 0, sizeof FC.have); FC.count = -1;
}
static int fit_cached(int k) {
    if (k < 0 || k >= 512) return item_fits(k);
    if (!FC.have[k]) { FC.ok[k] = (unsigned char)item_fits(k); FC.have[k] = 1; }
    return FC.ok[k];
}
static int count_fits(void) {
    int i, n = 0; fits_sync();
    if (FC.count < 0) { for (i = 0; i < S.nlist; i++) n += fit_cached(S.list[i]); FC.count = n; }
    return FC.count;
}
static void step_item(int dir) {        /* the next / earlier item the filter lets through */
    int i, p = S.pos;
    for (i = 0; i < S.nlist; i++) { p = (p + dir + S.nlist) % S.nlist; if (item_fits(S.list[p])) { choose(p); return; } }
    status("No item fits \"%s\".", S.find);
}
/* H's progress line (Settings > Extras): "kept K of N, Q queued, M marked by the set check"; the set check's count is
   made again only when the kept set changed (sc_count, pick/overview.c) */
static int sc_count(int kept);
static void progress_text(char *o, size_t n) {
    int i, k = 0;
    for (i = 0; i < S.nlist; i++) k += S.kept[S.list[i]] != 0;
    snprintf(o, n, "kept %d of %d, %d queued, %d marked by the set check", k, S.nlist, S.nq, sc_count(k));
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
    char p[MAX_PATH], *t, *l; snprintf(p, sizeof p, "%s\\queue.txt", WORK); S.nq = 0; memset(INQ, 0, sizeof INQ); FIT_QV++;
    if (!(t = read_all(p, NULL))) return;
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) { int k = atoi(l); if (k >= 0 && k < 512 && S.nq < 512 && !queued(k)) { S.queue[S.nq++] = k; INQ[k] = 1; } }
    free(t);
}
static void queue_toggle(int k) {
    int i;
    FIT_QV++;
    for (i = 0; i < S.nq; i++) if (S.queue[i] == k) { memmove(S.queue + i, S.queue + i + 1, sizeof(int) * (size_t)(S.nq - i - 1)); S.nq--; if (k >= 0 && k < 512) INQ[k] = 0; queue_save(); status("%03d taken off the queue (%d left).", k, S.nq); return; }
    if (S.nq < 512) { S.queue[S.nq++] = k; if (k >= 0 && k < 512) INQ[k] = 1; queue_save(); status("%03d is on the queue (%d): Run queue draws a round of each.", k, S.nq); }
}
static void queue_add_fits(void) { int i, n = 0; for (i = 0; i < S.nlist; i++) { int k = S.list[i]; if (item_fits(k) && !queued(k) && S.nq < 512) { S.queue[S.nq++] = k; if (k >= 0 && k < 512) INQ[k] = 1; n++; } } FIT_QV++; queue_save(); status("%d item(s) put on the queue (%d on it).", n, S.nq); }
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
    if (S.nr > nr0) { memmove(S.queue, S.queue + 1, sizeof(int) * (size_t)(S.nq - 1)); S.nq--; if (k >= 0 && k < 512) INQ[k] = 0; FIT_QV++; queue_save(); return; }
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
        {   const Model *M = &S.m[s->model]; char st[40] = "", lo[40] = "";      /* drawn with the values as they are now (w1a item 5) */
            if (M->sdimage == 2) snprintf(st, sizeof st, " strength %d%%", M->strength);
            if (M->has_lora) snprintf(lo, sizeof lo, " LoRA %d%%", M->lora_w);
            if (st[0] || lo[0]) { snprintf(line, sizeof line, "redraw %s %u settings:%s%s", M->id, sd, st, lo); append_line(rp, line); } }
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
    Round *R; Shot *s; char p[MAX_PATH], l[80]; int j, c, ord[MAXSHOT], n, at = 0;
    if (!S.nr || S.cur >= S.nr) return;
    R = &S.r[S.cur]; if (k < 0 || k >= R->n) { status("Choose a picture first (click it or use the arrow keys), then N throws it out."); return; }
    s = &R->s[k];
    if (s->st == ST_DRAW || s->st == ST_WAIT) { status("Picture %d is still being drawn: throw it out when it is done.", k + 1); return; }
    if (s->st != ST_DONE || s->hid) return;
    n = shown_order(ord, NULL); for (j = 0; j < n; j++) if (ord[j] == k) at = j;     /* the next one: as the grid shows them */
    itemdir(S.item, p, sizeof p); strcat(p, "\\rejected.txt"); snprintf(l, sizeof l, "%s %u", S.m[s->model].id, s->seed); append_line(p, l);
    s->hid = 1;
    c = UNDO_PUSH(S.cull, S.ncull); S.cull[c].item = S.item; S.cull[c].round = S.cur; S.cull[c].k = k; S.cull[c].model = s->model; S.cull[c].seed = s->seed; S.cull[c].seq = ++S.useq; S.cull[c].set = INBOX_ON;
    S.pv_for = -1; S.cmp_for = -1; S.sel = -1;
    for (j = 1; j < n; j++) { int q = ord[(at + j) % n]; if (R->s[q].st == ST_DONE && !R->s[q].hid) { S.sel = q; break; } }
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
/* the three numbers: fit %, col (0 when the colours are the original's own), lone per 100 pixels */
/* pal16: the 16 x 16 original whose colours are the palette (S.orig for the shown item; T's sheet gives each row's own) */
static void score_parts_pal(const unsigned char *spr, int W, int H, const unsigned char *ref, int rs, const unsigned char *pal16, int *fit_o, int *col_o, int *lp_o) {
    int x, y, both = 0, any = 0, lone = 0, cnt = 0, i, np = 0; double cerr = 0; unsigned char pal[256][3];
    for (i = 0; i < 256; i++) if (pal16[i * 4 + 3] >= 128 && np < 256) { pal[np][0] = pal16[i * 4]; pal[np][1] = pal16[i * 4 + 1]; pal[np][2] = pal16[i * 4 + 2]; np++; }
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
    *col_o = cnt ? (int)(cerr / cnt + 0.5) : 0; *lp_o = cnt ? (lone * 100 + cnt / 2) / cnt : 0; *fit_o = any ? both * 100 / any : 0;
}
static void score_parts(const unsigned char *spr, int W, int H, const unsigned char *ref, int rs, int *fit_o, int *col_o, int *lp_o) {
    score_parts_pal(spr, W, H, ref, rs, S.orig, fit_o, col_o, lp_o); }
static int score_sprite(const unsigned char *spr, int W, int H, const unsigned char *ref, int rs, char *o, int n) {
    int fit, col, lp;
    score_parts(spr, W, H, ref, rs, &fit, &col, &lp);
    {   /* col only when the colours are not the original's own (then it is always 0); lone per 100 pixels (review A13) */
        if (col) snprintf(o, (size_t)n, "fit %d%%  col %d  lone %d%%", fit, col, lp);
        else snprintf(o, (size_t)n, "fit %d%%  lone %d%%", fit, lp);
        return lp;        /* lone per 100 pixels: the set check uses it too (review 17) */
    }
}
/* ---------------------------------------------------------------- S: the grid in best-guess order (Settings > Extras).
   The guess is made from Compare's numbers for each sprite as the settings make it now: the shape's fit counts twice,
   the colour distance and the lone pixels count against it. Higher is better; it is only a guess. A shot without a
   finished sprite has none and is shown after the others, in drawn order. Thrown-out ones (N) keep their place. */
static int shot_guess(Shot *s, int *g) {
    static unsigned char buf[128 * 128 * 4]; int w, h, fit, col, lp; unsigned v;
    if (s->st != ST_DONE) return 0;
    EnterCriticalSection(&S.cs);
    if (!s->res || s->rw > 128 || s->rh > 128 || s->rw < 1 || s->rh < 1) { LeaveCriticalSection(&S.cs); return 0; }
    if (s->gver == s->rver) { *g = s->guess; LeaveCriticalSection(&S.cs); return 1; }
    w = s->rw; h = s->rh; v = s->rver; memcpy(buf, s->res, (size_t)w * h * 4);
    LeaveCriticalSection(&S.cs);
    if (s->src == FROM_UP && S.has_up) score_parts(buf, w, h, S.up, 32, &fit, &col, &lp);
    else score_parts(buf, w, h, S.orig, 16, &fit, &col, &lp);
    *g = 2 * fit - col - lp;
    EnterCriticalSection(&S.cs); if (s->rver == v) { s->guess = *g; s->gver = v; } LeaveCriticalSection(&S.cs);
    return 1;
}
/* ord: the shown round's shots as the grid shows them (cell i shows shot ord[i]); rank (by shot): 1 the best guess,
   0 none. Without S (or with it off, or in the GUICy face) the drawn order, so nothing differs from before */
static int shown_order(int *ord, int *rank) {
    Round *R; int n, i, j, m = 0, k, g[MAXSHOT], has[MAXSHOT];
    if (!S.nr || S.cur >= S.nr) return 0;
    R = &S.r[S.cur]; n = R->n;
    for (i = 0; i < n; i++) { ord[i] = i; if (rank) rank[i] = 0; }
    if (!S.sorted || S.x_sort_off || FACE) return n;
    for (i = 0; i < n; i++) { g[i] = 0; has[i] = shot_guess(&R->s[i], &g[i]); }
    for (i = 0; i < n; i++) if (has[i]) ord[m++] = i;
    for (k = m, i = 0; i < n; i++) if (!has[i]) ord[k++] = i;
    for (i = 1; i < m; i++) { int x = ord[i]; j = i - 1; while (j >= 0 && g[ord[j]] < g[x]) { ord[j + 1] = ord[j]; j--; } ord[j + 1] = x; }   /* even guesses: drawn order */
    if (rank) for (i = 0; i < m; i++) rank[ord[i]] = i + 1;
    return n;
}
static int k_sort(int vk) {
    (void)vk;
    if (S.x_sort_off) { status("Best-guess order is off in Settings > Extras."); return 1; }
    if (FACE) { status("Best-guess order (S) works in the Nuklear face for now: start voxup without --face guicy to use it."); return 1; }
    S.sorted = !S.sorted;
    if (S.sorted) {
        int ord[MAXSHOT], rk[MAXSHOT], n = shown_order(ord, rk), i, g; char l[600]; size_t L = 0; l[0] = 0;
        for (i = 0; i < n && L < sizeof l - 24; i++) {
            L += (size_t)snprintf(l + L, sizeof l - L, "%s%d", i ? " " : "", ord[i] + 1);
            if (rk[ord[i]] && shot_guess(&S.r[S.cur].s[ord[i]], &g)) L += (size_t)snprintf(l + L, sizeof l - L, "(%d)", g);
        }
        vlog(VLOG_INFO, "sort", "%03d round %d sorted by guess: %s", S.item, S.cur + 1, n ? l : "(no pictures)");
        status("Sorted by guess: the best guess first (shape, colours, lone pixels). S again: the drawn order.");
    } else status("The drawn order again (S sorts by guess).");
    return 1;
}
/* ---------------------------------------------------------------- P: pins (Settings > Extras). Up to 8 chosen shots of
   the item, from any of its rounds, kept in a strip in the Chosen panel and in NNN\pins.txt ("ROUND MODEL SEED", written
   whole or not at all). A click on one chooses it again (its round shown). A pin whose drawing is thrown out or whose
   file is gone is shown grey, "gone". */
static void pins_free(void) {
    int i;
    for (i = 0; i < S.npin; i++) { if (S.pin[i].bm) DeleteObject(S.pin[i].bm); if (S.pin[i].grey) DeleteObject(S.pin[i].grey); }
    S.npin = 0;
}
static void pin_drawing(int item, const struct Pin *p, int small, char *o, int n) {
    Shot t; int m = find_model(p->mid);
    o[0] = 0; if (m < 0) return;
    memset(&t, 0, sizeof t); t.model = m; t.seed = p->seed; shotpath(item, &t, small, o, n);
}
static void pin_pics(struct Pin *p, int item) {     /* its 32 x 32 sprite (the -32.png beside the drawing), and grey */
    char f[MAX_PATH]; int w, h, n, i; unsigned char *d;
    p->bm = p->grey = NULL; p->chk = GetTickCount();
    pin_drawing(item, p, 0, f, sizeof f); p->file = f[0] && exists(f);
    pin_drawing(item, p, 1, f, sizeof f);
    if (!f[0] || !exists(f) || !(d = stbi_load(f, &w, &h, &n, 4))) return;
    if (w == 32 && h == 32) {
        p->bm = mkbmp(d, 32, 32, 1, 0);
        for (i = 0; i < 32 * 32; i++) { int v = (d[i * 4] * 30 + d[i * 4 + 1] * 59 + d[i * 4 + 2] * 11) / 100; d[i * 4] = d[i * 4 + 1] = d[i * 4 + 2] = (unsigned char)(50 + v / 4); }
        p->grey = mkbmp(d, 32, 32, 1, 0);
    }
    stbi_image_free(d);
}
static void pins_load(int item) {
    char p[MAX_PATH], *t, *l;
    pins_free();
    itemdir(item, p, sizeof p); strcat(p, "\\pins.txt");
    if (!(t = read_all(p, NULL))) return;
    for (l = strtok(t, "\r\n"); l && S.npin < 8; l = strtok(NULL, "\r\n")) {
        struct Pin *q = &S.pin[S.npin]; memset(q, 0, sizeof *q);
        if (sscanf(l, "%d %23s %u", &q->round, q->mid, &q->seed) != 3 || q->round < 0 || q->round >= MAXR) continue;
        pin_pics(q, item); S.npin++;
    }
    free(t);
    if (S.npin) vlog(VLOG_INFO, "pin", "%03d: %d pin(s) loaded", item, S.npin);
}
static void pins_save(void) {
    char p[MAX_PATH], l[80]; Buf b = { 0 }; int i;
    itemdir(S.item, p, sizeof p); mkdirs(p); strcat(p, "\\pins.txt");
    for (i = 0; i < S.npin; i++) { snprintf(l, sizeof l, "%d %s %u\r\n", S.pin[i].round, S.pin[i].mid, S.pin[i].seed); buf_str(&b, l); }
    write_all(p, b.p ? (char *)b.p : "", b.n); free(b.p);
}
static int pin_find(const struct Pin *p) {     /* the pinned shot in its round, finished and not thrown out; -1: none */
    Round *R; int k;
    if (p->round >= S.nr) return -1;
    R = &S.r[p->round];
    for (k = 0; k < R->n; k++) if (R->s[k].seed == p->seed && !strcmp(S.m[R->s[k].model].id, p->mid)) return R->s[k].st == ST_DONE && !R->s[k].hid ? k : -1;
    return -1;
}
static int pin_gone(struct Pin *p) {
    if (GetTickCount() - p->chk > 2000) { char f[MAX_PATH]; pin_drawing(S.item, p, 0, f, sizeof f); p->file = f[0] && exists(f); p->chk = GetTickCount(); }
    return !p->file || pin_find(p) < 0;
}
static int pin_of_sel(void) {      /* the chosen shot's pin; -1: not pinned */
    Shot *s; int i;
    if (!S.nr || S.sel < 0 || S.sel >= S.r[S.cur].n) return -1;
    s = &S.r[S.cur].s[S.sel];
    for (i = 0; i < S.npin; i++) if (S.pin[i].round == S.cur && S.pin[i].seed == s->seed && !strcmp(S.pin[i].mid, S.m[s->model].id)) return i;
    return -1;
}
static void pin_choose(int i) {      /* a click on pin i: its shot chosen, its round shown */
    struct Pin *p; int k;
    if (i < 0 || i >= S.npin) { status("There is no pin %d.", i + 1); return; }
    p = &S.pin[i];
    if (pin_gone(p) || (k = pin_find(p)) < 0) { status("Pin %d is gone: its drawing was thrown out or its file deleted. A right-click on the pin takes it off.", i + 1); return; }
    if (S.cur != p->round) { S.cur = p->round; kick_reshape(); }
    S.sel = k; S.pv_for = -1; S.cmp_for = -1; if (S.tab == 1) S.tab = 0;
    status("Pin %d: round %d, picture %d chosen.", i + 1, p->round + 1, k + 1);
}
static void pin_drop(int i) {
    if (i < 0 || i >= S.npin) return;
    if (S.pin[i].bm) DeleteObject(S.pin[i].bm); if (S.pin[i].grey) DeleteObject(S.pin[i].grey);
    memmove(S.pin + i, S.pin + i + 1, sizeof S.pin[0] * (size_t)(S.npin - i - 1)); S.npin--;
    pins_save();
}
static int k_pin(int vk) {
    Shot *s; int i;
    (void)vk;
    if (S.x_pins_off) { status("Pins are off in Settings > Extras."); return 1; }
    if (FACE) { status("Pins (P) work in the Nuklear face for now: start voxup without --face guicy to use them."); return 1; }
    if (!S.nr || S.sel < 0 || S.sel >= S.r[S.cur].n) { status("Choose a picture first (click it or use the arrow keys), then P pins it."); return 1; }
    s = &S.r[S.cur].s[S.sel];
    if ((i = pin_of_sel()) >= 0) { pin_drop(i); status("Pin taken off: round %d, picture %d (%d pinned).", S.cur + 1, S.sel + 1, S.npin); return 1; }
    if (s->st != ST_DONE || s->hid) { status("Only a finished picture can be pinned."); return 1; }
    if (S.npin >= 8) { status("8 pins at most: take one off first (choose it, then P)."); return 1; }
    {   struct Pin *q = &S.pin[S.npin]; memset(q, 0, sizeof *q);
        q->round = S.cur; snprintf(q->mid, sizeof q->mid, "%s", S.m[s->model].id); q->seed = s->seed;
        pin_pics(q, S.item); S.npin++; pins_save(); }
    status("Pinned: round %d, picture %d (%d of 8). A click on a pin chooses it again; P on it takes it off.", S.cur + 1, S.sel + 1, S.npin);
    return 1;
}
static void pins_line(char *o, size_t n) {     /* the self-test's line: "1: round 1 erniet seed 123 (there)" ... */
    int i; size_t l = 0; o[0] = 0;
    for (i = 0; i < S.npin && l < n; i++) l += (size_t)snprintf(o + l, n - l, "%s%d: round %d %s seed %u (%s)", i ? "; " : "", i + 1, S.pin[i].round + 1, S.pin[i].mid, S.pin[i].seed, pin_gone(&S.pin[i]) ? "gone" : "there");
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
        { int fw, fh; const unsigned char *fp = fit_for(s->src, &o, &fw, &fh); ShrinkCtx cx; job_ctx(&cx); if (!shrink(&cx, d, dw, dh, fp, fw, fh, &o, out)) continue; }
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
    Round *R; int k, ord[MAXSHOT], n, at = 0, i;
    if (!S.nr) return;
    R = &S.r[S.cur]; if (!R->n) return;
    n = shown_order(ord, NULL); for (i = 0; i < n; i++) if (ord[i] == S.sel) at = i;   /* cells as the grid shows them (S) */
    k = S.sel < 0 ? 0 : at + dx + dy * (S.per > 0 ? S.per : 5);     /* up/down: a row of the grid as it is laid out now */
    if (k < 0) k = 0;
    if (k >= n) k = n - 1;
    {   int d = dx + dy < 0 ? -1 : 1, q;      /* a thrown-out cell (N) is stepped over */
        for (q = k; q >= 0 && q < n && R->s[ord[q]].hid; q += d) ;
        if (q < 0 || q >= n) for (q = k; q >= 0 && q < n && R->s[ord[q]].hid; q -= d) ;
        if (q < 0 || q >= n) return;
        k = q; }
    S.sel = ord[k]; if (S.tab == 1) S.tab = 0;
}
static void fold_set(int side, int f);
static void write_credits(void);     /* pick/inbox.c: CREDITS.txt for the kept inbox pictures (C) */
static void set_tab(int t) { S.tab = t; if (S.fold[1]) fold_set(1, 0); }
/* the keys: ONE table. hotkey() takes a key only through it, and the key list shown under the presets is made from it,
   so the two never differ (MCP review 12-02, item 12). A key with Ctrl or Shift is its own entry: a key is taken only
   with exactly the Ctrl / Shift the table says. K_TYPING: taken while a text box is typed in too (the rest go to the
   text box). Entries next to each other with the same words are shown together ("PgUp / PgDn: item"); a run of more
   than four shows its first and last only ("F1..F12"). --unitcheck checks the table (checks.c). */
enum { KM_CTRL = 1, KM_SHIFT = 2, K_TYPING = 1 };
typedef struct { int vk, mods, flags; const char *name, *say; int (*fn)(int vk); } KeyDef;
static int k_item(int vk) { if (!S.busy) step_item(vk == VK_PRIOR ? -1 : 1); return 1; }
static int k_move(int vk) { move_sel(vk == VK_LEFT ? -1 : vk == VK_RIGHT ? 1 : 0, vk == VK_UP ? -1 : vk == VK_DOWN ? 1 : 0); return 1; }
static int k_fold(int vk) { int side = vk == VK_RIGHT || vk == VK_OEM_6; fold_set(side, !S.fold[side]); return 1; }   /* any layout (review 3, P3-7) */
static int k_draw(int vk) { (void)vk; if (!S.busy) start_round(); return 1; }
static int k_keep(int vk) { (void)vk; keep_next(); return 1; }
static int k_redraw(int vk) { (void)vk; redraw_one(S.sel); return 1; }
static int k_cull(int vk) { (void)vk; cull_one(S.sel); return 1; }
static int k_undo(int vk) { (void)vk; if (!S.busy) undo_any(); else if (S.nundo || S.nsundo || S.ncull) status("Undo after the round is drawn, or Esc to stop it first."); return 1; }
static int ov_is_open(void); static void ov_open(void); static void ov_close(void);   /* pick/overview.c */
static int k_esc(int vk) {
    (void)vk;
    if (ov_is_open()) { ov_close(); return 1; }     /* the kept-set page shut (review 16) */
    if (S.typing) { S.unfocus = 1; return 1; }      /* out of the text box */
    if (S.busy && !S.stop) { InterlockedExchange(&S.stop, 1); status("Stopping after this picture...");
#if SD_BUILT
        if (SDX_DRAWING && SDX) sd_cancel_generation(SDX, SD_CANCEL_ALL);
#endif
    }
    S.qrun = 0; return 1;
}
static int k_round(int vk) {
    if ((vk == VK_HOME || vk == VK_OEM_COMMA) && S.cur > 0) { S.cur--; S.sel = -1; kick_reshape(); }
    else if ((vk == VK_END || vk == VK_OEM_PERIOD) && S.cur < S.nr - 1) { S.cur++; S.sel = -1; kick_reshape(); }
    return 1;
}
static int k_find(int vk) { (void)vk; S.find_focus = 1; return 1; }
static int k_queue(int vk) { (void)vk; queue_toggle(S.item); return 1; }
static int k_run(int vk) { (void)vk; if (!S.busy && S.nq) { S.qrun = 1; status("Running the queue: a round for each of %d item(s).", S.nq); } return 1; }
static int k_tab(int vk) { set_tab(vk - '1'); return 1; }
static int k_colours(int vk) { S.opt.colours = vk == 'O' ? C_ORIGINAL : C_OWN; return 1; }
static int k_credits(int vk) { (void)vk; write_credits(); return 1; }
static void pictures_set(int on);     /* pick/inbox.c: the Pictures switch */
static int k_set(int vk) { pictures_set(vk == 'I'); return 1; }
/* review 16: the kept-set page (V; V again or Esc shuts it), in both faces */
static int k_kept(int vk) {
    (void)vk; GYF_WAKE = 1;
    if (ov_is_open()) { ov_close(); return 1; }
    ov_open(); return 1;
}
/* review 15: B held swaps the chosen sprite and the original (both faces); the window procedure's WM_KEYUP (or a lost
   focus) ends it */
static int k_blink(int vk) { (void)vk; S.blink = 1; GYF_WAKE = 1; return 1; }
/* H: the set report, WORK\report.html (pick/report.c), opened in the browser; T: the triage sheet (pick/triage.c) */
static void report_write(void);
static int tr_is_open(void); static void tr_open(void); static void tr_close(void); static int tr_key(int vk, int mods);
static int k_report(int vk) {
    (void)vk;
    if (S.x_report_off) { status("The set report is off in Settings > Extras."); return 1; }
    report_write(); return 1;
}
static int k_triage(int vk) {
    (void)vk;
    if (S.x_triage_off) { status("The triage sheet is off in Settings > Extras."); return 1; }
    if (FACE) { status("The triage sheet (T) works in the Nuklear face for now: start voxup without --face guicy to use it."); return 1; }
    if (tr_is_open()) tr_close(); else tr_open();
    return 1;
}
static int k_preset(int vk) {
    int p = vk - VK_F1;
    if (p < 0 || p >= S.np || S.phid[p]) return 0;   /* no such preset: the key is not taken */
    preset_apply_to(&S.opt, p); status("Preset: %s", S.pname[p]); return 1;
}
static const KeyDef KEYS[] = {
    { VK_SPACE, 0, 0, "Space", "draw", k_draw },
    { VK_RETURN, KM_CTRL, K_TYPING, "Ctrl+Enter", "draw", k_draw },
    { VK_RETURN, 0, 0, "Enter", "keep", k_keep },
    { 'K', 0, 0, "K", "keep", k_keep },
    { VK_DELETE, 0, 0, "Del", "draw that one again", k_redraw },
    { 'X', 0, 0, "X", "draw that one again", k_redraw },
    { 'N', 0, 0, "N", "throw out, no new one (next)", k_cull },
    { VK_ESCAPE, 0, K_TYPING, "Esc", "stop (in a text box: leave it)", k_esc },
    { VK_LEFT, 0, 0, "Left", "choose", k_move },
    { VK_RIGHT, 0, 0, "Right", "choose", k_move },
    { VK_UP, 0, 0, "Up", "choose", k_move },
    { VK_DOWN, 0, 0, "Down", "choose", k_move },
    { VK_PRIOR, 0, 0, "PgUp", "item", k_item },
    { VK_NEXT, 0, 0, "PgDn", "item", k_item },
    { VK_HOME, 0, 0, "Home", "round", k_round },
    { VK_END, 0, 0, "End", "round", k_round },
    { VK_OEM_COMMA, 0, 0, ",", "round", k_round },
    { VK_OEM_PERIOD, 0, 0, ".", "round", k_round },
    { 'Z', KM_CTRL, 0, "Ctrl+Z", "undo", k_undo },
    { 'F', KM_CTRL, 0, "Ctrl+F", "find", k_find },
    { VK_OEM_2, 0, 0, "/", "find", k_find },
    { 'Q', 0, 0, "Q", "queue on / off", k_queue },
    { 'R', 0, 0, "R", "run the queue", k_run },
    { '1', 0, 0, "1", "panels", k_tab },
    { '2', 0, 0, "2", "panels", k_tab },
    { '3', 0, 0, "3", "panels", k_tab },
    { VK_LEFT, KM_CTRL, 0, "Ctrl+Left", "fold the left side", k_fold },
    { VK_OEM_4, KM_CTRL, 0, "Ctrl+[", "fold the left side", k_fold },
    { VK_RIGHT, KM_CTRL, 0, "Ctrl+Right", "fold the right side", k_fold },
    { VK_OEM_6, KM_CTRL, 0, "Ctrl+]", "fold the right side", k_fold },
    { 'O', 0, 0, "O", "the original's colours", k_colours },
    { 'M', 0, 0, "M", "the model's colours", k_colours },
    { 'I', 0, 0, "I", "the inbox set", k_set },
    { 'G', 0, 0, "G", "the game's set", k_set },
    { 'C', 0, 0, "C", "write the inbox set's CREDITS.txt", k_credits },
    { 'V', 0, 0, "V", "the kept set (Esc closes it)", k_kept },
    { 'B', 0, 0, "hold B", "the chosen one and the original swap", k_blink },
    { 'S', 0, 0, "S", "sort by best guess / drawn order", k_sort },
    { 'P', 0, 0, "P", "pin / unpin the chosen one", k_pin },
    { 'H', 0, 0, "H", "the set report (report.html)", k_report },
    { 'T', 0, 0, "T", "the triage sheet (Esc closes it)", k_triage },
    { VK_F1, 0, 0, "F1", "presets", k_preset }, { VK_F2, 0, 0, "F2", "presets", k_preset }, { VK_F3, 0, 0, "F3", "presets", k_preset },
    { VK_F4, 0, 0, "F4", "presets", k_preset }, { VK_F5, 0, 0, "F5", "presets", k_preset }, { VK_F6, 0, 0, "F6", "presets", k_preset },
    { VK_F7, 0, 0, "F7", "presets", k_preset }, { VK_F8, 0, 0, "F8", "presets", k_preset }, { VK_F9, 0, 0, "F9", "presets", k_preset },
    { VK_F10, 0, 0, "F10", "presets", k_preset }, { VK_F11, 0, 0, "F11", "presets", k_preset }, { VK_F12, 0, 0, "F12", "presets", k_preset },
};
#define NKEYS ((int)(sizeof KEYS / sizeof KEYS[0]))
static const KeyDef *key_find(int vk, int mods, int typing) {
    int i;
    for (i = 0; i < NKEYS; i++) if (KEYS[i].vk == vk && KEYS[i].mods == mods && (!typing || (KEYS[i].flags & K_TYPING))) return &KEYS[i];
    return NULL;
}
static int key_mods(void) { return (GetKeyState(VK_CONTROL) < 0 ? KM_CTRL : 0) | (GetKeyState(VK_SHIFT) < 0 ? KM_SHIFT : 0); }
/* every key the window takes comes here (pick.c's window procedure): a table entry, or the key is not taken */
static int hotkey(int vk) {
    const KeyDef *d = key_find(vk, key_mods(), S.typing);
    if (tr_is_open()) return tr_key(vk, key_mods());     /* the triage sheet takes every key while it is open (T) */
    if (ov_is_open() && d && d->fn != k_esc && d->fn != k_kept) return 1;    /* the kept-set page is read-only: only Esc and V act */
    return d && d->fn(vk);
}
/* the run of entries from i on that share the words (i: its first entry); returns its length */
static int key_run(int i) { int j = i + 1; while (j < NKEYS && !strcmp(KEYS[j].say, KEYS[i].say)) j++; return j - i; }
/* the key list as shown: "Space / Ctrl+Enter: draw   Enter / K: keep   ..." */
static void key_list(char *o, size_t n) {
    int i, j, r; size_t l = 0; o[0] = 0;
    for (i = 0; i < NKEYS && l < n; i += r) {
        r = key_run(i);
        if (i) l += (size_t)snprintf(o + l, n - l, "   ");
        if (l >= n) break;
        if (r > 4) l += (size_t)snprintf(o + l, n - l, "%s..%s", KEYS[i].name, KEYS[i + r - 1].name);
        else for (j = 0; j < r && l < n; j++) l += (size_t)snprintf(o + l, n - l, "%s%s", j ? " / " : "", KEYS[i + j].name);
        if (l < n) l += (size_t)snprintf(o + l, n - l, ": %s", KEYS[i].say);
    }
}
