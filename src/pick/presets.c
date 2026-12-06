/* pick/presets.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- shrink presets: one click (or F1-F8) each.
   A preset is "key=value ..." over the standard settings; the size, fit and colours stay as they are. Built-in ones first,
   then the user's own from work\presets.txt ("NAME|key=value ...", a later line of the same name wins) */
static const char *const PRESET_B[][2] = {
    { "Standard", "" }, { "Clean patches", "regions=1 dist=1" }, { "Sword", "regions=1 dist=1 notch=1 blocks=1" },
    { "Round thing", "regions=1 dist=1 orphans=1 jaggies=1" }, { "No outline", "outline=0 edge=1" }, { "Outline auto", "outline=4" },
};
/* tried, kept as options, not better on our measures (B6, B7): in Compare only, to see them on a drawing */
static const char *const PRESET_X[][2] = { { "Grid snap", "method=13" }, { "Edge specks off", "edgestray=1" } };
/* kept when a preset is taken: the size and fit, and the colours chosen over the pictures (Original's / Model's) */
static int size_key(const char *k) { return !strcmp(k, "size") || !strcmp(k, "cw") || !strcmp(k, "ch") || !strcmp(k, "fit") || !strcmp(k, "margin") || !strcmp(k, "colours") || !strcmp(k, "ncol"); }
static void opt_parse(ShrinkOpt *o, const char *line) {      /* "key=value ..." onto o */
    const char *q = line; char k[40]; int v, n;
    while (*q) { while (*q == ' ' || *q == '\t') q++; if (!*q) break;
        if (sscanf(q, "%39[^= ]=%d%n", k, &v, &n) == 2) { shrink_set(o, k, v); q += n; } else while (*q && *q != ' ') q++; }
}
static void opt_line(const ShrinkOpt *o, int with_size, char *b, int n) {   /* the keys that differ from the standard */
    ShrinkOpt d; int i, a, c, l = 0; shrink_defaults(&d); b[0] = 0;
    for (i = 0; SHRINK_KEYS[i]; i++) {
        if (!with_size && size_key(SHRINK_KEYS[i])) continue;
        shrink_get(o, SHRINK_KEYS[i], &a); shrink_get(&d, SHRINK_KEYS[i], &c);
        if (a != c && l < n - 40) l += snprintf(b + l, (size_t)(n - l), "%s%s=%d", l ? " " : "", SHRINK_KEYS[i], a);
    }
}
static void preset_apply_to(ShrinkOpt *o, int p) {
    ShrinkOpt d; int i, v; shrink_defaults(&d);
    for (i = 0; SHRINK_KEYS[i]; i++) if (size_key(SHRINK_KEYS[i])) { shrink_get(o, SHRINK_KEYS[i], &v); shrink_set(&d, SHRINK_KEYS[i], v); }
    if (p >= 0 && p < S.np) opt_parse(&d, S.pset[p]);
    *o = d;
}
static int preset_now(void) {    /* the preset the settings are now, or -1 */
    int p; for (p = 0; p < S.np; p++) { ShrinkOpt o = S.opt; preset_apply_to(&o, p); if (!memcmp(&o, &S.opt, sizeof o)) return p; }
    return -1;
}
static void load_presets(void) {
    char p[MAX_PATH], *t, *l; int i;
    S.np = 0; memset(S.phid, 0, sizeof S.phid);
    for (i = 0; i < (int)(sizeof PRESET_B / sizeof PRESET_B[0]); i++) { snprintf(S.pname[S.np], 32, "%s", PRESET_B[i][0]); snprintf(S.pset[S.np], 400, "%s", PRESET_B[i][1]); S.np++; }
    S.nbuiltin = S.np;
    snprintf(p, sizeof p, "%s\\presets.txt", win_work());
    if ((t = read_all(p, NULL))) for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {     /* the user's own (the file may be missing) */
        char *bar = strchr(l, '|'); int k;
        if (!bar || bar == l) continue; *bar = 0;
        for (k = 0; k < S.np && strcmp(S.pname[k], l); k++) ;
        if (k == S.np) { if (S.np >= 16) continue; S.np++; }
        snprintf(S.pname[k], 32, "%s", l); snprintf(S.pset[k], 400, "%s", bar + 1);
    }
    free(t);
    for (i = 0; i < (int)(sizeof PRESET_X / sizeof PRESET_X[0]) && S.np < 16; i++) {
        snprintf(S.pname[S.np], 32, "%s", PRESET_X[i][0]); snprintf(S.pset[S.np], 400, "%s", PRESET_X[i][1]); S.phid[S.np] = 1; S.np++; }
}
static void save_preset(const char *name) {
    char p[MAX_PATH], l[500], s[400];
    if (!name[0] || strchr(name, '|')) { status("Give the preset a name first (no | in it)."); return; }
    opt_line(&S.opt, 0, s, sizeof s);
    snprintf(p, sizeof p, "%s\\presets.txt", win_work()); snprintf(l, sizeof l, "%s|%s", name, s); append_line(p, l);
    load_presets(); status("Preset \"%s\" saved: one click in the bar over the pictures.", name);
}
/* the item's own shrink settings: NNN\shrink.txt (all keys that differ from the standard, the size too) */
static void item_opt_path(int item, char *p, int n) { itemdir(item, p, n); strcat(p, "\\shrink.txt"); }
static void item_opt_save(int item) {
    char p[MAX_PATH], s[600]; itemdir(item, p, sizeof p); mkdirs(p); item_opt_path(item, p, sizeof p);
    opt_line(&S.opt, 1, s, sizeof s); write_all(p, s, strlen(s));
}
static void item_opt_leave(void) {          /* before another item is shown */
    if (!S.opt_loaded) return;
    if (S.own_opt) item_opt_save(S.item); else S.gopt = S.opt;
}
static void item_opt_arrive(int item) {
    char p[MAX_PATH], *t;
    if (!S.opt_loaded) { S.gopt = S.opt; S.opt_loaded = 1; }
    item_opt_path(item, p, sizeof p);
    if ((t = read_all(p, NULL))) { shrink_defaults(&S.opt); opt_parse(&S.opt, t); free(t); S.own_opt = 1; }
    else { S.opt = S.gopt; S.own_opt = 0; }
}
static void item_opt_toggle(void) {         /* "These settings for this item only" */
    char p[MAX_PATH], q[MAX_PATH];
    if (!S.own_opt) { S.own_opt = 1; item_opt_save(S.item); status("%03d keeps these settings of its own; the other items keep theirs.", S.item); return; }
    S.own_opt = 0; item_opt_path(S.item, p, sizeof p); snprintf(q, sizeof q, "%s", p); strcpy(q + strlen(q) - 4, "-off.txt");
    MoveFileExA(p, q, MOVEFILE_REPLACE_EXISTING);          /* kept as shrink-off.txt, not deleted */
    S.opt = S.gopt; status("%03d uses the common settings again (its own are kept in shrink-off.txt).", S.item);
}

/* rejected.txt (each line wrapped in \n): "MODEL SEED" throws a picture out, "UNREJECT MODEL SEED" (Ctrl+Z after N)
   brings it back; the last of the two for that picture wins */
static int rejected_now(const char *rj, const char *m, unsigned seed) {
    char a[64], b[80]; const char *p, *la = NULL, *lb = NULL;
    snprintf(a, sizeof a, "\n%s %u\n", m, seed); snprintf(b, sizeof b, "\nUNREJECT %s %u\n", m, seed);
    for (p = rj; (p = strstr(p, a)); p++) la = p;
    for (p = rj; (p = strstr(p, b)); p++) lb = p;
    return la && (!lb || la > lb);
}
/* an item: its pictures, description, and the rounds made before (rounds.txt: "ROUND MODEL SEED [upright]"; the
   pictures thrown out are in rejected.txt, "MODEL SEED", and not shown) */
static void save_typed(void);       /* pick/engine.c */
static void pins_load(int item);    /* pick/actions.c: the item's pins (P) */
static void choose(int pos) {
    char p[MAX_PATH], *t; int item, w, h;
    unsigned char *d;
    if (S.busy) return;
    save_typed();         /* the words typed for the item before (not drawn with yet) are kept */
    if (pos < 0) pos = S.nlist - 1;
    if (pos >= S.nlist) pos = 0;
    stop_reshape();       /* before S.item changes: the reshaper may still be working on this item's rounds */
    item_opt_leave();
    S.pos = pos; item = S.item = S.list[pos];
    S.upitem = -1;        /* ComfyUI's picture is another item's: sent again (also checked by its hash, upload_input) */
    item_opt_arrive(item);
    S.cmp_for = -1;
    free_rounds();
    if (S.bm_orig) DeleteObject(S.bm_orig); if (S.bm_tool) DeleteObject(S.bm_tool); if (S.bm_up) DeleteObject(S.bm_up); if (S.pv_up) DeleteObject(S.pv_up); if (S.pv_orig) DeleteObject(S.pv_orig);
    S.bm_orig = S.bm_tool = S.bm_up = S.pv_up = S.pv_orig = NULL;
    if (S.bm_mini) DeleteObject(S.bm_mini); S.bm_mini = NULL;
    memset(S.orig, 0, sizeof S.orig);
    snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, item);
    if ((d = load_rgba(p, &w, &h))) { if (w == 16 && h == 16) { memcpy(S.orig, d, sizeof S.orig); S.bm_orig = mkbmp(S.orig, 16, 16, 6, 0); S.pv_orig = mkbmp(S.orig, 16, 16, 12, 0); S.bm_mini = mkbmp(S.orig, 16, 16, 2, 0); } stbi_image_free(d); }
    snprintf(p, sizeof p, "%s\\%03d.png", P_ENLARGED, item);
    if (P_ENLARGED[0] && (d = load_rgba(p, &w, &h))) { if (w == 32 && h == 32) { memcpy(S.tool, d, sizeof S.tool); S.bm_tool = mkbmp(S.tool, 32, 32, 3, 0); } else vlog(VLOG_WARN, "pick", "%s is %d x %d, not 32 x 32: not used", p, w, h); stbi_image_free(d); }
    load_upright(item, 0);
    if (S.has_up) { S.bm_up = mkbmp(S.up, 32, 32, 3, 0); S.pv_up = mkbmp(S.up, 32, 32, 6, 0); }
    /* what the models are given: from.txt, else the upright picture when there is one, else our tool's */
    S.from = S.has_up ? FROM_UP : FROM_TOOL;
    itemdir(item, p, sizeof p); strcat(p, "\\from.txt");
    if ((t = read_all(p, NULL))) { int f; for (f = 0; f < 3; f++) if (!strncmp(t, FROM_NAMES[f], strlen(FROM_NAMES[f]))) S.from = f; free(t); }
    if (S.from == FROM_UP && !S.has_up) S.from = FROM_TOOL;
    if (S.from == FROM_TOOL && !S.bm_tool) S.from = S.has_up ? FROM_UP : FROM_ORIG;   /* no tool picture: never point at an empty slot */
    S.desc_made = 0; S.desc_word = NULL;
    load_desc_text(item);
    {   char *rj = NULL, *rf; itemdir(item, p, sizeof p); strcat(p, "\\rejected.txt");
    if ((rf = read_all(p, NULL))) { size_t n = strlen(rf); rj = xmalloc(n + 3); rj[0] = '\n'; memcpy(rj + 1, rf, n); rj[n + 1] = '\n'; rj[n + 2] = 0; free(rf);
                                  for (rf = rj; *rf; rf++) if (*rf == '\r') *rf = '\n'; }
    itemdir(item, p, sizeof p); strcat(p, "\\rounds.txt");
    if ((t = read_all(p, NULL))) {
        char *l, unk[24] = ""; int nunk = 0;     /* pictures of models no longer in models.txt: said once for the item */
        for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
            int rd, mi; char m[24], src[16] = "", key[48]; unsigned seed; Shot s; char sp[MAX_PATH];
            if (sscanf(l, "%d %23s %u %15s", &rd, m, &seed, src) < 3 || rd < 0 || rd >= MAXR) continue;
            if (rj && rejected_now(rj, m, seed)) continue;        /* thrown out (the last line for it wins) */
            (void)key;
            if ((mi = find_model(m)) < 0) { if (!nunk++) snprintf(unk, sizeof unk, "%s", m); continue; }
            memset(&s, 0, sizeof s); s.model = mi; s.seed = seed; s.src = !strcmp(src, "upright") ? FROM_UP : FROM_TOOL;
            shotpath(item, &s, 1, sp, sizeof sp);
            if (!(d = load_rgba(sp, &w, &h))) continue;
            if (w == 32 && h == 32) {
                while (S.nr <= rd) { memset(&S.r[S.nr], 0, sizeof S.r[0]); S.nr++; }
                /* the standard sprite stands in until the settings' one is made (it is that one with the standard settings) */
                if (S.r[rd].n < MAXSHOT) { s.st = ST_DONE; S.r[rd].s[S.r[rd].n] = s; set_res(&S.r[rd].s[S.r[rd].n], d, 32, 32, -1, NULL); S.r[rd].n++; }
            }
            stbi_image_free(d);
        }
        if (nunk) vlog(VLOG_WARN, "pick", "%03d: %d picture%s of model%s not in models.txt (\"%s\"%s): not shown", item, nunk, nunk > 1 ? "s" : "", nunk > 1 ? "s" : "", unk, nunk > 1 ? " ..." : "");
        free(t);
    }
    free(rj); }
    S.cur = S.nr ? S.nr - 1 : 0;
    read_kept(item);
    pins_load(item);
    kick_reshape();
    if (S.desc_made && S.desc_word) status("%03d: its upright description was made from the other and still says \"%s\": fix it before drawing (the models follow the words).", item, S.desc_word);
    else if (S.desc_made) status("%03d: its upright description was made from the other one: check it before drawing.", item);
    else status(S.nr ? "%03d %s: %d earlier round(s) loaded." : "%03d %s: press Space to draw.", item, S.name[item], S.nr);
}

