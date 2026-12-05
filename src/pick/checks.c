/* pick/checks.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- voxup --unitcheck [LICENCE-TABLE]: the pure parts
   checked on their own, no window (MCP review 12-02, item 4). Each check prints PASS or FAIL; exit 1 on any FAIL.
   - the inbox licence lock against a table ("take|LICENCE" / "refuse|LICENCE", shared with other tools);
   - the indexed PNG: a round trip through stb's reader, the clear index, the 256-colour and half-clear fallbacks;
   - the Hugging Face token's host check;
   - every shrink setting: set and get agree, out-of-range values are clamped and stay;
   - pick.ini: the settings written and read back in a temporary folder are the same. */
static int UC_FAIL, UC_N;
static void uc(int ok, const char *fmt, ...) {
    va_list ap; char b[600]; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    UC_N++; if (!ok) UC_FAIL++; printf("%s %s\n", ok ? "PASS" : "FAIL", b);
}
static int unitcheck_cli(int argc, char **argv) {
    char tmp[MAX_PATH], p[MAX_PATH]; int i;
    GetTempPathA(sizeof tmp, tmp); snprintf(tmp + strlen(tmp), sizeof tmp - strlen(tmp), "voxup-unitcheck-%lu", GetCurrentProcessId()); mkdirs(tmp);
    /* the licence lock */
    if (argc > 2) {
        char *t = read_all(argv[2], NULL), *l, *sv = NULL; int n = 0, bad = 0;
        if (!t) uc(0, "licence table %s could not be read", argv[2]);
        else for (l = strtok_s(t, "\r\n", &sv); l; l = strtok_s(NULL, "\r\n", &sv)) {
            char v[16], lic[200], why[300], *bar = strchr(l, '|'), *bar2; int want, got; FILE *f;
            if (l[0] == '#' || !bar) continue;
            snprintf(v, sizeof v, "%.*s", (int)(bar - l), l); snprintf(lic, sizeof lic, "%s", bar + 1); if ((bar2 = strchr(lic, '|'))) *bar2 = 0;
            want = !strcmp(v, "take");
            snprintf(p, sizeof p, "%s\\x.LICENSE.txt", tmp);
            if (!(f = fopen(p, "wb"))) continue;
            fprintf(f, "Title       : x\r\n"); if (strcmp(lic, "(none)")) fprintf(f, "License     : %s\r\n", lic); fclose(f);
            got = inbox_licence(p, why, sizeof why) == 1; n++;
            if (got != want) { bad++; uc(0, "licence \"%s\": %s, the table says %s (%s)", lic, got ? "taken" : "refused", v, why); }
        }
        free(t);
        if (t) uc(n > 0 && !bad, "licence lock: %d of %d licences as the table says", n - bad, n);
    }
    /* the indexed PNG */
    {   static unsigned char px[32 * 32 * 4]; Buf ix = { 0 }; int nc = 0, w, h, ok = 1, c; unsigned char *d;
        memset(&S.orig, 0, sizeof S.orig); shrink_defaults(&S.opt);
        for (i = 0; i < 256; i++) if (i % 5) { S.orig[i * 4] = (unsigned char)(i % 3 * 90); S.orig[i * 4 + 1] = 40; S.orig[i * 4 + 2] = (unsigned char)(i % 2 * 200); S.orig[i * 4 + 3] = 255; }
        for (i = 0; i < 32 * 32; i++) { int o = (i / 32 / 2) * 16 + (i % 32) / 2; memcpy(px + i * 4, S.orig + o * 4, 4); if (!px[i * 4 + 3]) px[i * 4] = 77; }   /* a colour under a clear pixel */
        if (!png_indexed(px, 32, 32, &ix, &nc)) uc(0, "indexed PNG: not written for a 4-colour sprite");
        else {
            d = stbi_load_from_memory(ix.p, (int)ix.n, &w, &h, &c, 4);
            ok = d && w == 32 && h == 32;
            for (i = 0; ok && i < 32 * 32; i++) ok = px[i * 4 + 3] ? !memcmp(px + i * 4, d + i * 4, 4) : d[i * 4 + 3] == 0;
            uc(ok && nc == 7 && ix.p[25] == 3 && ix.p[24] == 8, "indexed PNG: round trip, %d colours (clear first), type %d depth %d", nc, ix.p[25], ix.p[24]);
            if (d) stbi_image_free(d);
        }
        free(ix.p); memset(&ix, 0, sizeof ix);
        for (i = 0; i < 32 * 32; i++) { px[i * 4] = (unsigned char)i; px[i * 4 + 1] = (unsigned char)(i >> 8); px[i * 4 + 2] = 9; px[i * 4 + 3] = 255; }
        uc(!png_indexed(px, 32, 32, &ix, &nc) && !ix.n, "indexed PNG: 1024 colours -> not indexed (the RGBA keep)"); free(ix.p); memset(&ix, 0, sizeof ix);
        for (i = 0; i < 32 * 32; i++) { px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 50; px[i * 4 + 3] = 255; } px[3] = 128;
        uc(!png_indexed(px, 32, 32, &ix, &nc) && !ix.n, "indexed PNG: a half-clear pixel -> not indexed"); free(ix.p);
    }
    /* the Hugging Face token's hosts */
    {   static const struct { const wchar_t *h; int want; } H[] = { { L"huggingface.co", 1 }, { L"HuggingFace.CO", 1 }, { L"cdn-lfs.huggingface.co", 1 },
            { L"huggingface.co.example.net", 0 }, { L"xhuggingface.co", 0 }, { L"example.com", 0 }, { L"127.0.0.1", 0 }, { L"huggingface.com", 0 } };
        int bad = 0; for (i = 0; i < (int)(sizeof H / sizeof H[0]); i++) if (hf_host(H[i].h) != H[i].want) { bad++; uc(0, "token host %ls: %s", H[i].h, H[i].want ? "refused" : "would get the token"); }
        uc(!bad, "token hosts: %d of %d right", (int)(sizeof H / sizeof H[0]) - bad, (int)(sizeof H / sizeof H[0])); }
    /* a model's own shrink line (models.txt "shrink"): Iris's line over the start set must give exactly the setup its
       fair test used (local\iris\fair: the defaults + peel=1 flood=1 bg_dist=140 edgestray=1 outline=4 othin=1) */
    {   ShrinkOpt a, b; int bad;
        start_set(&a); bad = model_shrink_apply(&a, "method=0 orphans=0 jaggies=0 accents=0 peel=1 flood=1 bg_dist=140 edgestray=1 outline=4 othin=1");
        shrink_defaults(&b); shrink_set(&b, "peel", 1); shrink_set(&b, "flood", 1); shrink_set(&b, "bg_dist", 140); shrink_set(&b, "edgestray", 1); shrink_set(&b, "outline", 4); shrink_set(&b, "othin", 1);
        uc(!bad && !memcmp(&a, &b, sizeof a), "model shrink line: Iris's keys over the start set = its tested setup (%d bad)", bad);
        shrink_defaults(&a); bad = model_shrink_apply(&a, "nosuchkey=3 peel"); shrink_defaults(&b);
        uc(bad == 2 && !memcmp(&a, &b, sizeof a), "model shrink line: 2 bad words counted, nothing changed (%d)", bad); }
    /* every shrink setting */
    {   int bad = 0, nk = 0;
        for (i = 0; SHRINK_KEYS[i]; i++) { ShrinkOpt o; int v0, v, hi, lo; shrink_defaults(&o); nk++;
            if (!shrink_get(&o, SHRINK_KEYS[i], &v0) || !shrink_set(&o, SHRINK_KEYS[i], v0) || !shrink_get(&o, SHRINK_KEYS[i], &v) || v != v0) { bad++; uc(0, "setting %s: its standard value does not come back", SHRINK_KEYS[i]); continue; }
            shrink_set(&o, SHRINK_KEYS[i], 1000000); shrink_get(&o, SHRINK_KEYS[i], &hi); shrink_set(&o, SHRINK_KEYS[i], hi); shrink_get(&o, SHRINK_KEYS[i], &v);
            if (v != hi || hi >= 1000000) { bad++; uc(0, "setting %s: the top is not clamped (%d)", SHRINK_KEYS[i], hi); }
            shrink_set(&o, SHRINK_KEYS[i], -1000000); shrink_get(&o, SHRINK_KEYS[i], &lo); shrink_set(&o, SHRINK_KEYS[i], lo); shrink_get(&o, SHRINK_KEYS[i], &v);
            if (v != lo || lo <= -1000000 || lo > hi) { bad++; uc(0, "setting %s: the bottom is not clamped (%d)", SHRINK_KEYS[i], lo); } }
        uc(!bad, "shrink settings: %d keys set, got and clamped", nk); }
    /* pick.ini round trip, in a temporary folder */
    {   char was[MAX_PATH]; ShrinkOpt want; int bad = 0, v1, v2, aw = 1, sf = 1, ki = 1, tb = 2;
        snprintf(was, sizeof was, "%s", WORK); snprintf(WORK, MAX_PATH, "%s", tmp);
        S.nm = 0; S.own_opt = 0; S.have_wp = 0; S.want[0] = 401; S.want[1] = 377;
        shrink_defaults(&S.opt);
        for (i = 0; SHRINK_KEYS[i]; i++) { int lo, hi; ShrinkOpt o = S.opt;
            shrink_set(&o, SHRINK_KEYS[i], -1000000); shrink_get(&o, SHRINK_KEYS[i], &lo); shrink_set(&o, SHRINK_KEYS[i], 1000000); shrink_get(&o, SHRINK_KEYS[i], &hi);
            shrink_set(&S.opt, SHRINK_KEYS[i], lo + (i * 7 + 3) % (hi - lo + 1)); }      /* a value of its own for each key */
        want = S.opt; S.auto_next = aw; S.show_flags = sf; S.keep_indexed = ki; S.tab = tb;
        settings(1);
        shrink_defaults(&S.opt); S.auto_next = S.show_flags = S.keep_indexed = 0; S.tab = 0; S.want[0] = S.want[1] = 0;
        settings(0);
        for (i = 0; SHRINK_KEYS[i]; i++) { shrink_get(&want, SHRINK_KEYS[i], &v1); shrink_get(&S.opt, SHRINK_KEYS[i], &v2); if (v1 != v2) { bad++; uc(0, "pick.ini: %s written %d, read %d", SHRINK_KEYS[i], v1, v2); } }
        if (S.auto_next != aw || S.show_flags != sf || S.keep_indexed != ki || S.tab != tb || S.want[0] != 401 || S.want[1] != 377) { bad++; uc(0, "pick.ini: the window's own settings did not come back"); }
        uc(!bad, "pick.ini: every shrink setting and the window's settings come back");
        snprintf(p, sizeof p, "%s\\pick.ini", tmp); DeleteFileA(p); snprintf(p, sizeof p, "%s\\x.LICENSE.txt", tmp); DeleteFileA(p); RemoveDirectoryA(tmp);   /* its own temp files */
        snprintf(WORK, MAX_PATH, "%s", was); }
    /* write_all writes whole or not at all (item 8): a second write that fails (the file held open by another program
       without delete sharing, or read-only) leaves the first content as it was */
    {   char f[MAX_PATH], t[MAX_PATH + 8], *r; HANDLE h; int got, ok;
        mkdirs(tmp); snprintf(f, sizeof f, "%s\\atomic.txt", tmp); snprintf(t, sizeof t, "%s.tmp", f);
        got = write_all(f, "old content", 11); r = read_all(f, NULL);
        uc(got && r && !strcmp(r, "old content") && !exists(t), "write_all: written whole, no .tmp left"); free(r);
        h = CreateFileA(f, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        got = write_all(f, "NEW", 3); if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        r = read_all(f, NULL); ok = h != INVALID_HANDLE_VALUE && !got && r && !strcmp(r, "old content");
        uc(ok, "write_all: the file held open, the write fails and the old content stays (%s)", r ? r : "(unreadable)"); free(r);
        SetFileAttributesA(f, FILE_ATTRIBUTE_READONLY);
        got = write_all(f, "NEW", 3); SetFileAttributesA(f, FILE_ATTRIBUTE_NORMAL);
        r = read_all(f, NULL); uc(!got && r && !strcmp(r, "old content"), "write_all: read-only file, the write fails and the old content stays (%s)", r ? r : "(unreadable)"); free(r);
        got = write_all(f, "new content", 11); r = read_all(f, NULL);
        uc(got && r && !strcmp(r, "new content") && !exists(t), "write_all: the next write replaces it, no .tmp left"); free(r);
        DeleteFileA(f); DeleteFileA(t); RemoveDirectoryA(tmp); }   /* its own temp files */
    /* the key table (item 12): every entry has a handler and a name, no key twice, and the shown list (read back
       from its text, not from the table) names every entry once and nothing else; only Ctrl+Enter and Esc are taken
       while a text box is typed in */
    {   static char kl[2000], seen[NKEYS]; char *p = kl, *e; int bad = 0, typing = 0, unknown = 0, taken = 0, vk, md, j;
        for (i = 0; i < NKEYS; i++) {
            if (!KEYS[i].fn || !KEYS[i].name || !KEYS[i].name[0] || !KEYS[i].say || !KEYS[i].say[0]) { bad++; uc(0, "keys: entry %d (%s) has no handler or no words", i, KEYS[i].name ? KEYS[i].name : "?"); }
            for (j = 0; j < i; j++) if (KEYS[j].vk == KEYS[i].vk && KEYS[j].mods == KEYS[i].mods) { bad++; uc(0, "keys: %s and %s are the same key", KEYS[j].name, KEYS[i].name); }
            typing += (KEYS[i].flags & K_TYPING) != 0;
        }
        for (vk = 1; vk < 256; vk++) for (md = 0; md < 4; md++) for (j = 0; j < 2; j++) {   /* every key the window can get, typing or not */
            const KeyDef *d = key_find(vk, md, j);
            if (!d) continue;
            taken++;
            if (d < KEYS || d >= KEYS + NKEYS || d->vk != vk || d->mods != md || !d->fn) { bad++; uc(0, "keys: key %d (mods %d) is taken outside the table", vk, md); }
        }
        key_list(kl, sizeof kl); memset(seen, 0, sizeof seen);
        for (;;) {        /* "names: words" parts, three spaces apart; names "A / B" or a run "A..B" */
            char part[200], *colon, *nm, *nv = NULL; int a = -1, b = -1;
            e = strstr(p, "   "); snprintf(part, sizeof part, "%.*s", e ? (int)(e - p) : (int)strlen(p), p);
            colon = strstr(part, ": "); if (!colon) { unknown++; uc(0, "keys: list part \"%s\" has no \": \"", part); break; }
            *colon = 0;
            if ((nm = strstr(part, "..")) && nm != part) {
                *nm = 0; for (i = 0; i < NKEYS; i++) { if (!strcmp(KEYS[i].name, part) && !strcmp(KEYS[i].say, colon + 2)) a = i; if (!strcmp(KEYS[i].name, nm + 2) && !strcmp(KEYS[i].say, colon + 2)) b = i; }
                if (a < 0 || b < a) { unknown++; uc(0, "keys: the list's run %s..%s is not in the table", part, nm + 2); }
                else for (i = a; i <= b; i++) seen[i] += !strcmp(KEYS[i].say, colon + 2);
            } else for (nm = part; nm; nm = nv) {        /* names " / " apart (the / key is a name of its own) */
                char w[40]; int f = 0;
                nv = strstr(nm, " / "); snprintf(w, sizeof w, "%.*s", nv ? (int)(nv - nm) : (int)strlen(nm), nm); if (nv) nv += 3;
                for (i = 0; i < NKEYS; i++) if (!strcmp(KEYS[i].name, w) && !strcmp(KEYS[i].say, colon + 2)) { seen[i]++; f = 1; }
                if (!f) { unknown++; uc(0, "keys: the list names \"%s: %s\", not in the table", w, colon + 2); }
            }
            if (!e) break;
            p = e + 3;
        }
        for (i = 0; i < NKEYS; i++) if (seen[i] != 1) { bad++; uc(0, "keys: %s (%s) is %s in the shown list", KEYS[i].name, KEYS[i].say, seen[i] ? "more than once" : "missing"); }
        uc(!bad && !unknown && typing == 2, "keys: %d entries, each with a handler, each once in the shown list; %d key+Ctrl/Shift combinations taken, all from the table; %d taken while typing", NKEYS, taken, typing); }
    printf("%d checks, %d failed\n", UC_N, UC_FAIL);
    return UC_FAIL ? 1 : 0;
}

/* every item with an original picture (16 x 16 NNN.png in sprites =), minus voxup.ini's skip list */

/* voxup --guesseval WORKDIR [SPRITES]: how S's guess ranks the shots the user kept (read only: nothing is written).
   For each NNN\kept.txt in WORKDIR: the kept seed's round (rounds.txt), every shot of that round not thrown out
   (rejected.txt), each shot's standard sprite (MODEL-sSEED-32.png) scored against the original (or NNN\upright.png for
   an upright shot), and the kept shot's rank under each formula. Ties count against it (its rank is 1 + the shots
   scored above it + half the ones even with it). Random: rank 1 1/n, top 3 min(3,n)/n, mean rank (n+1)/2.
   One line per item, then a summary: all items, the even ones and the odd ones (a held-out half). */
#define GE_NF 6
static const char *GE_NAME[GE_NF] = { "2fit-col-lone (S)", "fit", "-col-lone", "-lone", "fit-lone", "fit-col" };
static int ge_score(int f, int fit, int col, int lp) {
    switch (f) { case 0: return 2 * fit - col - lp; case 1: return fit; case 2: return -col - lp; case 3: return -lp; case 4: return fit - lp; default: return fit - col; }
}
static int guesseval_cli(int argc, char **argv) {
    const char *dir; char p[MAX_PATH], *kt, *rt, *rj, *l; int item, f, half;
    double top1[3][GE_NF] = { { 0 } }, top3[3][GE_NF] = { { 0 } }, rsum[3][GE_NF] = { { 0 } }, e1[3] = { 0 }, e3[3] = { 0 }, er[3] = { 0 }; int nit[3] = { 0 };
    static double ranks[GE_NF][512]; int nr = 0;
    if (argc < 3) { fprintf(stderr, "voxup --guesseval WORKDIR [SPRITES]   (read only)\n"); return 255; }
    dir = argv[2]; if (argc > 3) snprintf(P_SPRITES, MAX_PATH, "%s", argv[3]);
    load_models();
    for (item = 0; item < 512; item++) {
        unsigned kseed = 0, seeds[MAXSHOT]; char mids[MAXSHOT][24]; int n = 0, krd = -1, k = -1, i, w, h, sc[GE_NF][MAXSHOT], has[MAXSHOT], src[MAXSHOT];
        unsigned char *d, up[32 * 32 * 4]; int hasup = 0;
        snprintf(p, sizeof p, "%s\\%03d\\kept.txt", dir, item);
        if (!(kt = read_all(p, NULL))) continue;
        if ((l = strstr(kt, " seed "))) kseed = (unsigned)strtoul(l + 6, NULL, 10);
        free(kt);
        snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, item);
        memset(S.orig, 0, sizeof S.orig);
        if (!(d = stbi_load(p, &w, &h, &i, 4))) { printf("%03d: no original %s\n", item, p); continue; }
        if (w == 16 && h == 16) memcpy(S.orig, d, sizeof S.orig);
        stbi_image_free(d);
        snprintf(p, sizeof p, "%s\\%03d\\upright.png", dir, item);
        if ((d = stbi_load(p, &w, &h, &i, 4))) { if (w == 32 && h == 32) { memcpy(up, d, sizeof up); hasup = 1; } stbi_image_free(d); }
        snprintf(p, sizeof p, "%s\\%03d\\rejected.txt", dir, item); rj = NULL;
        {   char *rf = read_all(p, NULL); if (rf) { size_t m = strlen(rf); rj = xmalloc(m + 3); rj[0] = '\n'; memcpy(rj + 1, rf, m); rj[m + 1] = '\n'; rj[m + 2] = 0; free(rf);
                                                   for (rf = rj; *rf; rf++) if (*rf == '\r') *rf = '\n'; } }
        snprintf(p, sizeof p, "%s\\%03d\\rounds.txt", dir, item);
        if (!(rt = read_all(p, NULL))) { printf("%03d: kept, no rounds.txt\n", item); free(rj); continue; }
        {   char *t2 = _strdup(rt);       /* the kept seed's round first */
            for (l = strtok(t2, "\r\n"); l; l = strtok(NULL, "\r\n")) { int rd; char m[24]; unsigned sd; if (sscanf(l, "%d %23s %u", &rd, m, &sd) == 3 && sd == kseed) krd = rd; }
            free(t2); }
        for (l = strtok(rt, "\r\n"); l && krd >= 0; l = strtok(NULL, "\r\n")) {
            int rd; char m[24], sv[16] = ""; unsigned sd;
            if (sscanf(l, "%d %23s %u %15s", &rd, m, &sd, sv) < 3 || rd != krd || n >= MAXSHOT) continue;
            if (sd != kseed && rj && rejected_now(rj, m, sd)) continue;
            for (i = 0; i < n && seeds[i] != sd; i++) ;
            if (i < n) continue;
            seeds[n] = sd; snprintf(mids[n], 24, "%s", m); src[n] = !strcmp(sv, "upright"); n++;
        }
        free(rt); free(rj);
        if (krd < 0) { printf("%03d: kept seed %u not in rounds.txt\n", item, kseed); continue; }
        for (i = 0; i < n; i++) {
            int fit, col, lp;
            snprintf(p, sizeof p, "%s\\%03d\\%s-s%u-32.png", dir, item, mids[i], seeds[i]);
            has[i] = 0;
            if (!exists(p) || !(d = stbi_load(p, &w, &h, &f, 4))) continue;
            if (w <= 128 && h <= 128) {
                if (src[i] && hasup) score_parts(d, w, h, up, 32, &fit, &col, &lp); else score_parts(d, w, h, S.orig, 16, &fit, &col, &lp);
                for (f = 0; f < GE_NF; f++) sc[f][i] = ge_score(f, fit, col, lp);
                has[i] = 1;
            }
            stbi_image_free(d);
            if (seeds[i] == kseed) k = i;
        }
        {   int m = 0; for (i = 0; i < n; i++) m += has[i];
            if (k < 0 || !has[k] || m < 2) { printf("%03d: round %d, kept seed %u: %s\n", item, krd + 1, kseed, k < 0 ? "its sprite file is gone" : "fewer than 2 shots"); continue; }
            printf("%03d round %d: kept seed %u of %d:", item, krd + 1, kseed, m);
            for (f = 0; f < GE_NF; f++) {
                double above = 0, even = 0, rk;
                for (i = 0; i < n; i++) if (has[i] && i != k) { above += sc[f][i] > sc[f][k]; even += sc[f][i] == sc[f][k]; }
                rk = 1 + above + even / 2; ranks[f][nr] = rk;
                printf("  %s %.1f", GE_NAME[f], rk);
                for (half = 0; half < 3; half++) if (half == 0 || half == 1 + (nr & 1)) {
                    top1[half][f] += rk <= 1.0; top3[half][f] += rk <= 3.0; rsum[half][f] += rk; }
            }
            printf("\n");
            for (half = 0; half < 3; half++) if (half == 0 || half == 1 + (nr & 1)) { nit[half]++; e1[half] += 1.0 / m; e3[half] += (m < 3 ? m : 3) / (double)m; er[half] += (m + 1) / 2.0; }
            nr++;
        }
    }
    for (half = 0; half < 3; half++) {
        static const char *HN[3] = { "all items", "first half (even)", "held-out half (odd)" };
        printf("%s: %d items. random: top1 %.0f%%, top3 %.0f%%, mean rank %.2f\n", HN[half], nit[half], nit[half] ? 100 * e1[half] / nit[half] : 0, nit[half] ? 100 * e3[half] / nit[half] : 0, nit[half] ? er[half] / nit[half] : 0);
        for (f = 0; f < GE_NF && nit[half]; f++) printf("    %-20s top1 %3.0f%%  top3 %3.0f%%  mean rank %.2f\n", GE_NAME[f], 100 * top1[half][f] / nit[half], 100 * top3[half][f] / nit[half], rsum[half][f] / nit[half]);
    }
    {   int i, j; double med; for (f = 0; f < GE_NF && nr; f++) {      /* the median rank */
            double v[512]; memcpy(v, ranks[f], sizeof(double) * (size_t)nr);
            for (i = 1; i < nr; i++) { double x = v[i]; j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
            med = nr & 1 ? v[nr / 2] : (v[nr / 2 - 1] + v[nr / 2]) / 2; printf("median rank %-20s %.1f\n", GE_NAME[f], med); } }
    return 0;
}
