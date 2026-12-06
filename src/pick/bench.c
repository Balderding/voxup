/* pick/bench.c: the self-test's --bench (2026-12-05): how long the window's slow spots take and how much work they do,
   written to the log as "[bench] ..." lines. Hidden: only with --selftest ... --bench; it runs after the shot is
   written, so the shot is the same with or without it. The work is counted too (BN_*, pick.c), so a busy machine's
   noisy times can be checked against plain counts. */
static int BENCH;
static LARGE_INTEGER BN_F, BN_T0; static double BN_FRAME_SUM, BN_FRAME_MAX; static int BN_FRAMES; static LONG BN_FIT0, BN_FITF;
static LARGE_INTEGER bn_now(void) { LARGE_INTEGER t; if (!BN_F.QuadPart) QueryPerformanceFrequency(&BN_F); QueryPerformanceCounter(&t); return t; }
static double bn_ms(LARGE_INTEGER a, LARGE_INTEGER b) { return (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)BN_F.QuadPart; }
/* around each frame's building (both faces): its time and the Find answers worked out in it */
static void bench_frame_begin(void) { if (BENCH) { BN_T0 = bn_now(); BN_FIT0 = BN_FIT; } }
static void bench_frame_end(void) {
    if (!BENCH) return;
    { double m = bn_ms(BN_T0, bn_now()); BN_FRAME_SUM += m; if (m > BN_FRAME_MAX) BN_FRAME_MAX = m; BN_FRAMES++; BN_FITF += BN_FIT - BN_FIT0; }
}
/* the workers left to finish (a round drawing, the reshaper), the window's messages taken meanwhile; at most 60 s */
static void bn_wait(void) {
    MSG m; int i;
    for (i = 0; i < 6000 && (S.busy || S.rs_busy); i++) { while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(10); }
}
/* each shown, finished sprite against a shrink made afresh from its drawing with the same settings (no kept state) */
static void bn_check(int *same, int *differ) {
    Round *R = &S.r[S.cur]; int i; static unsigned char out[128 * 128 * 4];
    for (i = 0; i < R->n; i++) {
        Shot *s = &R->s[i]; ShrinkOpt oo; int fw, fh, W, H; ShrinkCtx cx; const unsigned char *fp;
        if (s->st != ST_DONE || !s->drw || !s->res) continue;
        fp = shot_shrink_args(s, &S.opt, &oo, &fw, &fh, &cx); shrink_size(&S.opt, 16, 16, &W, &H);
        if (shrink(&cx, s->drw, s->dw, s->dh, fp, fw, fh, &oo, out) && s->rw == W && s->rh == H && !memcmp(out, s->res, (size_t)W * H * 4)) (*same)++; else (*differ)++;
    }
}
static void bench_run(void) {
    LARGE_INTEGER a; int i; LONG d0;
    vlog(VLOG_INFO, "bench", "frames: %d built, %.3f ms each on average, %.3f ms the longest; %.1f Find answers worked out a frame (Find \"%s\")",
         BN_FRAMES, BN_FRAMES ? BN_FRAME_SUM / BN_FRAMES : 0.0, BN_FRAME_MAX, BN_FRAMES ? (double)BN_FITF / BN_FRAMES : 0.0, S.find);
    if (S.nr && S.sel >= 0 && S.r[S.cur].s[S.sel].st == ST_DONE) {      /* the chosen picture's sprite made again (a setting changed) */
        d0 = BN_DRWLOAD; a = bn_now();
        for (i = 0; i < 20; i++) { S.pv_gen ^= 0x40000000; preview(S.cur, S.sel); }
        vlog(VLOG_INFO, "bench", "chosen picture's preview after its sprite changed: %.3f ms each (20 times), %ld drawings read from disk", bn_ms(a, bn_now()) / 20, BN_DRWLOAD - d0);
    }
    if (S.nr) {      /* a settings change: every finished picture of the round made again; some changes touch the cut-out */
        Round *R = &S.r[S.cur]; int k, ns = 0, same = 0, differ = 0; double t[6]; ShrinkOpt keep = S.opt;
        stop_reshape();
        for (k = 0; k < 6; k++) {
            LONG gen = InterlockedIncrement(&S.optgen);
            S.opt = keep;
            if (k == 1) S.opt.dither_amt = (S.opt.dither_amt + 7) % 100;      /* not the cut-out */
            if (k == 2) S.opt.bg_dist = S.opt.bg_dist + 15 <= 250 ? S.opt.bg_dist + 15 : S.opt.bg_dist - 15;
            if (k == 3) S.opt.flood = !S.opt.flood;
            if (k == 4) S.opt.magenta = !S.opt.magenta;
            a = bn_now();
            for (i = 0; i < R->n; i++) if (R->s[i].st == ST_DONE) { reshape_one(S.item, &R->s[i], &S.opt, gen); ns += !k; }
            t[k] = bn_ms(a, bn_now());
            bn_check(&same, &differ);
        }
        S.opt = keep; InterlockedIncrement(&S.optgen);
        vlog(VLOG_INFO, "bench", "settings change, %d pictures made again: %.1f ms (first), %.1f (a colour setting), %.1f (bg_dist), %.1f (flood), %.1f (magenta), %.1f (back)",
             ns, t[0], t[1], t[2], t[3], t[4], t[5]);
        vlog(VLOG_INFO, "bench", "sprites against a fresh shrink: %d same, %d differ", same, differ);
    }
    if (S.nr == 1 && round_size() > 0 && !S.busy) { start_round(); bn_wait(); }
    if (S.nr >= 2) {      /* back to the round before: its drawings read again from disk, or kept */
        int now = S.nr - 1, before = S.nr - 2; LONG d1, d2; double ms;
        S.sel = -1; S.pv_for = -1;
        S.cur = now; InterlockedIncrement(&S.optgen); kick_reshape(); bn_wait();
        S.cur = before; InterlockedIncrement(&S.optgen); d1 = BN_DRWLOAD; kick_reshape(); bn_wait(); d1 = BN_DRWLOAD - d1;
        S.cur = now; InterlockedIncrement(&S.optgen); d2 = BN_DRWLOAD; a = bn_now(); kick_reshape(); bn_wait(); ms = bn_ms(a, bn_now()); d2 = BN_DRWLOAD - d2;
        vlog(VLOG_INFO, "bench", "rounds: %d and %d of %d pictures; to the round before %ld drawings read, back again %ld drawings read (%.1f ms)", before + 1, now + 1, S.r[now].n, d1, d2, ms);
    }
    {   /* the first Find "tilted": every original measured */
        char f0[48]; signed char t0[512]; int n1, n2; double m1, m2;
        memcpy(f0, S.find, sizeof f0); memcpy(t0, S.tilt, sizeof t0); memset(S.tilt, -1, sizeof S.tilt); snprintf(S.find, sizeof S.find, "tilted"); FC.valid = 0;
        a = bn_now(); n1 = count_fits(); m1 = bn_ms(a, bn_now());
        a = bn_now(); n2 = count_fits(); m2 = bn_ms(a, bn_now());
        vlog(VLOG_INFO, "bench", "Find \"tilted\": %d fit; the first time %.2f ms, the second %.3f ms", n1, m1, m2); (void)n2;
        memcpy(S.find, f0, sizeof f0); memcpy(S.tilt, t0, sizeof t0); FC.valid = 0;
    }
    {   /* the models' picture for ComfyUI: made, written as in.png and encoded for the upload */
        Buf png = { 0 }; unsigned char *pic; LONG e0 = BN_PNGENC;
        a = bn_now();
        if ((pic = make_input(S.item))) { stbi_write_png_to_func(png_cb, &png, 1024, 1024, 3, pic, 1024 * 3); InterlockedIncrement(&BN_PNGENC); free(pic); }
        vlog(VLOG_INFO, "bench", "the models' picture for an upload: %.1f ms, %ld PNGs of 1024 x 1024 encoded (%zu bytes)", bn_ms(a, bn_now()), BN_PNGENC - e0, png.n);
        free(png.p);
    }
}
