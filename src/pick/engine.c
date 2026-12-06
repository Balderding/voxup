/* pick/engine.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* outside #if SD_BUILT: the rest of voxup and the self-test read them in the ComfyUI-only build too (review 12-02) */
static volatile LONG SD_LOADING;     /* inside sd_ctx_create: it cannot be stopped, so quitting does not wait for it */
static int TEST_LOADSLEEP;           /* self-test --load-sleep MS: a wait in place of loading (no engine, no GPU) */
static int TEST_FAKEDRAW;            /* self-test --fake-draw MS: each picture is a wait, then the model's own input
                                        picture saved as the drawing (no engine, no GPU) */
#if SD_BUILT
/* ---------------------------------------------------------------- the built-in engine (stable-diffusion.cpp) */
/* SDX: the loaded model, kept between rounds; only the worker uses it. SDX_FAILED: a model that would not load this
   round (not tried again until the next round) */
static sd_ctx_t *SDX; static int SDX_MODEL = -1, SDX_FAILED = -1;
static volatile LONG SDX_DRAWING;
static void sd_log(enum sd_log_level_t lv, const char *t, void *data) {
    char b[600]; size_t n; (void)data;
    if (lv < SD_LOG_WARN) return;
    snprintf(b, sizeof b, "%s", t); n = strlen(b); while (n && (b[n - 1] == '\n' || b[n - 1] == '\r')) b[--n] = 0;
    vlog(lv == SD_LOG_ERROR ? VLOG_ERR : VLOG_WARN, "engine", "%s", b);
}
static void sd_progress(int step, int steps, float t, void *data) {
    (void)data; (void)t;
    if (SDX_DRAWING && steps > 0) { InterlockedExchange(&S.sd_step, step); InterlockedExchange(&S.sd_steps, steps); EnterCriticalSection(&S.cs); snprintf(S.sdstep, sizeof S.sdstep, " - step %d of %d", step, steps); LeaveCriticalSection(&S.cs); if (S.wnd) PostMessageA(S.wnd, WM_APP, 0, 0); }
}
/* "files:DIR/NAME" or "files:DIR\NAME" = that file in the models folder (voxup.ini model_files) */
static void sd_value(const char *v, char *o, size_t n) {
    if (!strncmp(v, "files:", 6)) { char *c; snprintf(o, n, "%s\\%s", P_SHARED, v + 6); for (c = o; *c; c++) if (*c == '/') *c = '\\'; }
    else snprintf(o, n, "%s", v);
}
/* one option by its written value: tried as a whole number, a number, true/false, then as text */
static int sd_set(sd_opt_t *o, const char *key, const char *v) {
    char *e; long long i = strtoll(v, &e, 10); double f;
    if (*v && !*e && sd_opt_set_int(o, key, i) == SD_STATUS_OK) return 1;
    f = strtod(v, &e); if (*v && !*e && sd_opt_set_float(o, key, f) == SD_STATUS_OK) return 1;
    if ((!strcmp(v, "true") || !strcmp(v, "false")) && sd_opt_set_bool(o, key, v[0] == 't') == SD_STATUS_OK) return 1;
    return sd_opt_set_string(o, key, v) == SD_STATUS_OK;
}
static void sd_unload(void) { if (SDX) { sd_ctx_free(SDX); SDX = NULL; SDX_MODEL = -1; vlog(VLOG_INFO, "engine", "model unloaded"); } }
/* vulkan-1.dll comes with the graphics driver; voxup.exe loads it only when the built-in engine is used (a delay
   import), so the window opens without it. --novulkan in the self-test acts as if it were missing. */
static int VK_STATE = -1, TEST_NOVK;
static int vk_there(void) {
    if (VK_STATE < 0) {
        HMODULE h = TEST_NOVK ? NULL : LoadLibraryExA("vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);   /* System32 only (review 3, P3-7) */
        VK_STATE = h != NULL;
        if (!h) vlog(VLOG_WARN, "engine", "no Vulkan graphics driver (vulkan-1.dll%s): the built-in engine cannot draw; update the graphics driver (ComfyUI can still draw)", TEST_NOVK ? ", self-test --novulkan" : " not found");
    }
    return VK_STATE;
}
static int sd_load(int model) {
    Model *M = &S.m[model]; sd_ctx_opt_t *o; int i; char v[MAX_PATH + 600]; sd_status_t st;
    if (SDX && SDX_MODEL == model) return 1;
    if (SDX_FAILED == model) return 0;
    if (TEST_LOADSLEEP) {
        status("Loading %s (self-test: a %d ms wait in place of the engine)...", M->name, TEST_LOADSLEEP);
        InterlockedExchange(&SD_LOADING, 1); Sleep((DWORD)TEST_LOADSLEEP); InterlockedExchange(&SD_LOADING, 0);
        SDX_FAILED = model; return 0;
    }
    if (!vk_there()) { status("No Vulkan graphics driver found: update the graphics driver to draw with the built-in engine (ComfyUI can still draw)."); SDX_FAILED = model; return 0; }
    sd_unload();
    if (!(o = sd_ctx_opt_create())) return 0;
    for (i = 0; i < M->nsd; i++) if (M->sd[i].where == 'c') {
        sd_value(M->sd[i].val, v, sizeof v);
        if (!sd_set(o, M->sd[i].key, v)) { vlog(VLOG_ERR, "engine", "%s: %s = %s refused: %s", M->id, M->sd[i].key, v, sd_get_last_error()); sd_opt_free(o); return 0; }
    }
    status("Loading %s into the built-in engine...", M->name);
    InterlockedExchange(&SD_LOADING, 1); st = sd_ctx_create(o, &SDX); InterlockedExchange(&SD_LOADING, 0); sd_opt_free(o);
    if (st != SD_STATUS_OK || !SDX) { status("The built-in engine could not load %s: %s", M->name, sd_get_last_error()); vlog(VLOG_ERR, "engine", "%s: load failed (%d): %s", M->id, (int)st, sd_get_last_error()); SDX = NULL; SDX_FAILED = model; return 0; }
    SDX_MODEL = model; vlog(VLOG_INFO, "engine", "loaded %s (%s)", M->id, sd_get_model_version_name(SDX));
    return 1;
}
/* one shot drawn inside voxup: pic is the item's 1024 x 1024 picture (make_input) */
static void draw_one_sd(int item, int round, Shot *s, const char *desc, const char *tmpl, const unsigned char *pic) {
    Model *M = &S.m[s->model]; char prompt[12000], v[MAX_PATH + 600]; sd_img_gen_opt_t *o = NULL; sd_result_t *r = NULL;
    sd_tensor_t *in = NULL; const sd_tensor_t *im; int64_t shape[3] = { 3, 1024, 1024 }; sd_status_t st; int i, ok = 0;
    if (TEST_FAKEDRAW) {     /* the PNG made once per input picture (a round's pictures share it), the same bytes as before */
        static Buf png; static unsigned char *was; Sleep((DWORD)TEST_FAKEDRAW);
        if (S.stop) { s->st = ST_STOP; return; }
        if (!was || memcmp(was, pic, 1024 * 1024 * 3)) {      /* one worker at a time: no lock needed */
            free(png.p); memset(&png, 0, sizeof png); stbi_write_png_to_func(png_cb, &png, 1024, 1024, 3, pic, 1024 * 3);
            if (!was) was = xmalloc(1024 * 1024 * 3);
            memcpy(was, pic, 1024 * 1024 * 3); }
        finish_shot(item, round, s, png.p, png.n); (void)desc; (void)tmpl; return;
    }
    if (!sd_load(s->model)) { snprintf(s->err, sizeof s->err, "the built-in engine could not load %s", M->name); s->st = ST_FAIL; return; }
    make_prompt(tmpl, desc, prompt, sizeof prompt);
    if (!(o = sd_img_gen_opt_create()) || !(in = sd_tensor_create(SD_TENSOR_U8, 3, shape, pic, 1024 * 1024 * 3))) goto fail;
    if (sd_opt_set_string(o, "prompt", prompt) || sd_opt_set_int(o, "seed", (int64_t)s->seed) ||
        sd_opt_set_int(o, "width", 1024) || sd_opt_set_int(o, "height", 1024)) goto fail;
    if (M->sdimage == 2) { if (sd_opt_set_tensor(o, "init_image", in) || sd_opt_set_float(o, "strength", M->strength / 100.0)) goto fail; }
    else { const sd_tensor_t *refs[1]; refs[0] = in; if (sd_opt_set_tensors(o, "ref_images", refs, 1)) goto fail; }
    if (M->has_lora) {      /* the first LoRA at the window's strength, the others at their own (models.txt) */
        sd_lora_t l[4]; char lp[4][MAX_PATH]; int nl = 0, k;
        memset(l, 0, sizeof l);
        if (M->lora_w > 0) { snprintf(lp[nl], MAX_PATH, "%s\\%s", P_SHARED, M->lora); l[nl].path = lp[nl]; l[nl].multiplier = M->lora_w / 100.0f; nl++; }
        for (k = 0; k < M->nxlora; k++) if (M->xlora_w[k] > 0) { snprintf(lp[nl], MAX_PATH, "%s\\%s", P_SHARED, M->xlora[k]); l[nl].path = lp[nl]; l[nl].multiplier = M->xlora_w[k] / 100.0f; nl++; }
        if (nl && sd_opt_set_loras(o, "loras", l, nl)) goto fail;
    }
    for (i = 0; i < M->nsd; i++) if (M->sd[i].where == 'i') {
        sd_value(M->sd[i].val, v, sizeof v);
        if (!sd_set(o, M->sd[i].key, v)) { vlog(VLOG_ERR, "engine", "%s: %s = %s refused: %s", M->id, M->sd[i].key, v, sd_get_last_error()); goto fail; }
    }
    InterlockedExchange(&SDX_DRAWING, 1);
    st = sd_generate_image(SDX, o, &r);
    InterlockedExchange(&SDX_DRAWING, 0);
    EnterCriticalSection(&S.cs); S.sdstep[0] = 0; LeaveCriticalSection(&S.cs);
    if (S.stop) { sd_cancel_generation(SDX, SD_CANCEL_RESET); s->st = ST_STOP; goto done; }
    if (st != SD_STATUS_OK || !r || sd_result_get_image_count(r) < 1 || !(im = sd_result_get_image(r, 0))) goto fail;
    {   /* the picture: U8 [C, W, H] */
        int c = (int)sd_tensor_dim(im, 0), w = (int)sd_tensor_dim(im, 1), h = (int)sd_tensor_dim(im, 2); Buf png = { 0 };
        if (sd_tensor_type(im) != SD_TENSOR_U8 || (c != 3 && c != 4) || w < 16 || h < 16) { snprintf(s->err, sizeof s->err, "the engine gave a %d x %d x %d picture", c, w, h); s->st = ST_FAIL; goto done; }
        stbi_write_png_to_func(png_cb, &png, w, h, c, sd_tensor_data(im), w * c);
        finish_shot(item, round, s, png.p, png.n); free(png.p); ok = 1;
    }
    goto done;
fail:
    snprintf(s->err, sizeof s->err, "built-in engine: %s", sd_get_last_error()[0] ? sd_get_last_error() : "the picture failed");
    vlog(VLOG_ERR, "engine", "%s %u: %s", M->id, s->seed, s->err); s->st = ST_FAIL;
done:
    (void)ok;
    if (r) sd_result_free(r); if (in) sd_tensor_free(in); if (o) sd_opt_free(o);
}
#endif
/* a fetched or drawn picture (PNG bytes): saved, made 32 x 32 and to the settings, added to rounds.txt */
static void finish_shot(int item, int round, Shot *s, const void *pngb, size_t pngn) {
    char path[MAX_PATH], line[100]; int dw, dh, n; unsigned char *d;
    shotpath(item, s, 0, path, sizeof path); write_all(path, pngb, pngn);
    d = stbi_load_from_memory(pngb, (int)pngn, &dw, &dh, &n, 3);
    { static unsigned char std32[32 * 32 * 4];
    if (!d || dw < 16 || dh < 16 || !to32(d, dw, dh, fitpic(s->src), 16, 16, std32, 1)) { snprintf(s->err, sizeof s->err, "nothing to cut out of the picture"); if (d) stbi_image_free(d); s->st = ST_FAIL; return; }
    s->drw = d; s->dw = dw; s->dh = dh; s->dseq = InterlockedIncrement(&CUT_SEQ);
    { ShrinkOpt o; LONG gen; EnterCriticalSection(&S.cs); o = S.opt; gen = S.optgen; LeaveCriticalSection(&S.cs); set_res(s, std32, 32, 32, -1, NULL); reshape_one(item, s, &o, gen); }
    shotpath(item, s, 1, path, sizeof path);       /* the standard sprite, as before (rounds.txt's shots load from it) */
    if (!stbi_write_png(path, 32, 32, 4, std32, 32 * 4)) vlog(VLOG_ERR, "png", "could not write %s", path); }
    itemdir(item, path, sizeof path); strcat(path, "\\rounds.txt");
    snprintf(line, sizeof line, "%d %s %u%s", round, S.m[s->model].id, s->seed, s->src == FROM_UP ? " upright" : ""); append_line(path, line);
    s->st = ST_DONE;
}
static void round_desc(int item, int round, const char *mid, unsigned seed, char *d, int n);
static DWORD WINAPI worker(LPVOID arg) {
    int item = S.item, rd = S.drawing_round, i, done = 0; Round *R = &S.r[rd];
    char desc[4096], (*tm)[4096] = xmalloc(sizeof(*tm) * MAXM); DWORD t0 = GetTickCount();
    (void)arg;
    InterlockedExchange(&COMFY_GONE, 0);
    unwrap(S.descbuf, desc, sizeof desc);
    for (i = 0; i < S.nm; i++) unwrap(S.m[i].prompt, tm[i], sizeof tm[i]);     /* the prompts as they were at Draw */
again:
    {   /* ComfyUI made ready when a shot first needs it; the item's picture made once for the built-in engine. The
           round is gone through until no shot waits: one thrown out (right-click) while drawing is drawn again too */
        int comfy_ok = -1, last_model = -1; unsigned char *pic = NULL, pic_fail = 0, freed = 0;
#if SD_BUILT
        SDX_FAILED = -1;      /* a model that failed last round may load now (its files may have been got since) */
#else
        (void)freed;          /* only the built-in engine's picture is freed */
#endif
        for (;;) {
            Shot *s = NULL; int sd; DWORD t1;
            EnterCriticalSection(&S.cs);        /* redraw_one sets ST_WAIT and writes its round-R.txt line under S.cs */
            for (i = 0; i < R->n; i++) if (R->s[i].st == ST_WAIT) { s = &R->s[i]; break; }
            LeaveCriticalSection(&S.cs);
            if (!s) break;
            /* the description this picture is written down with in round-R.txt: the round's, or its own "redraw" line
               when it was thrown out after the box changed; so round-R.txt and the recipes say what it was drawn with (w1a item 5) */
            round_desc(item, rd, S.m[s->model].id, s->seed, desc, sizeof desc);
            if (S.stop) { for (i = 0; i < R->n; i++) if (R->s[i].st == ST_WAIT) R->s[i].st = ST_STOP; break; }
            sd = use_sd(s->model);
            if (!sd && comfy_ok < 0) comfy_ok = comfy_ready() && upload_input(item);
            if (!sd && !comfy_ok) { s->st = S.stop ? ST_STOP : ST_FAIL; snprintf(s->err, sizeof s->err, "%s", COMFY_GONE ? "ComfyUI stopped (see the log): Space starts it again" : "ComfyUI did not start (see the log)"); continue; }
            if (sd && !pic && !pic_fail && !(pic = make_input(item))) pic_fail = 1;
            if (sd && pic_fail) { s->st = ST_FAIL; snprintf(s->err, sizeof s->err, "no picture to give the model"); continue; }
#if SD_BUILT
            /* the graphics card's memory for whichever draws: ComfyUI (ours, still running) asked to let go of its
               models, or the built-in engine's model unloaded */
            if (sd && !freed && S.comfy && WaitForSingleObject(S.comfy, 0) == WAIT_TIMEOUT && comfy_alive())
                http(L"POST", "/free", "{\"unload_models\":true,\"free_memory\":true}", 41, L"Content-Type: application/json", NULL, 30000);
            if (sd) freed = 1;
#endif
            InterlockedExchange(&S.sd_step, 0); InterlockedExchange(&S.sd_steps, 0); S.draw_t0 = t1 = GetTickCount();
            vlog(VLOG_INFO, "draw", "%s seed %u: \"%.200s\"", S.m[s->model].id, s->seed, desc);
            s->st = ST_DRAW;
            status("Drawing %d of %d: %s seed %u%s%s", (int)(s - R->s) + 1, R->n, S.m[s->model].name, s->seed, sd ? " (built-in)" : "",
                   s->model != last_model ? " (loading the model first)" : "");
#if SD_BUILT
            if (sd) draw_one_sd(item, rd, s, desc, tm[s->model], pic);
            else { sd_unload(); draw_one(item, rd, s, desc, tm[s->model]); }
#else
            draw_one(item, rd, s, desc, tm[s->model]);
#endif
            if (!sd && COMFY_GONE) comfy_ok = 0;      /* ComfyUI ended in that job: the others are not sent to it */
            if (s->st == ST_DONE) {       /* how long a picture takes: each picture's progress bar while it draws */
                DWORD dt = GetTickCount() - t1; done++;
                if (s->model == last_model) S.avg_ms[s->model] = S.avg_ms[s->model] ? (S.avg_ms[s->model] * 3 + dt) / 4 : dt;
            }
            last_model = s->model;
            PostMessageA(S.wnd, WM_APP, 0, 0);
        }
        free(pic);
    }
    {   int have = 0; for (i = 0; i < R->n; i++) have += R->s[i].st == ST_DONE;      /* the whole round, earlier ones too */
        if (!S.stop && COMFY_GONE) status("ComfyUI stopped in the middle of round %d: %d of %d there. Space starts it again and draws.", rd + 1, have, R->n);
        else if (!S.stop) status("Round %d done: %d of %d there (%d drawn now, %lu s). Double-click one to keep it, or Space for new seeds.",
               rd + 1, have, R->n, done, (GetTickCount() - t0) / 1000);
        else status("Stopped: %d drawn. Double-click one you like, or Space for new seeds.", done); }
    {   /* a picture thrown out after the last look (redraw_one sets ST_WAIT under S.cs and only starts a worker when
           busy is 0): look once more under S.cs before busy is cleared, so none is left waiting (review A3) */
        int more = 0;
        EnterCriticalSection(&S.cs);
        for (i = 0; i < R->n; i++) if (R->s[i].st == ST_WAIT) { if (S.stop) R->s[i].st = ST_STOP; else more = 1; }   /* (review 2, P3-1) */
        if (!more) InterlockedExchange(&S.busy, 0);
        LeaveCriticalSection(&S.cs);
        if (more) goto again;
    }
    free(tm);
    PostMessageA(S.wnd, WM_APP, 0, 0);
    return 0;
}
static unsigned rnd(void) { unsigned v = 0; rand_s(&v); return (v & 0x7fffffff) | 1; }
static unsigned test_seeds[64]; static int ntest_seeds, test_seed_i;      /* self-test --seeds: these first, in order */
/* each model's prompt file: written once it differs from the standard one, and only when it differs from the file */
static void save_prompts(void) {
    char p[MAX_PATH], d[4096]; int m;
    for (m = 0; m < S.nm; m++) {
        char std[4096], w[4096], *f; const char *st = std_prompt(S.m[m].edit);
        snprintf(p, sizeof p, "%s\\%s-prompt.txt", win_work(), S.m[m].id);      /* the game set's folder, as read at the start (inbox.c win_work) */
        wrap(st, w, sizeof w, 34); unwrap(w, std, sizeof std); unwrap(S.m[m].prompt, d, sizeof d);
        f = read_all(p, NULL);
        if (f ? strcmp(f, d) != 0 : strcmp(d, std) != 0) write_all(p, d, strlen(d));
        free(f);
    }
}
static void save_text(int item) {
    char p[MAX_PATH], d[4096];
    itemdir(item, p, sizeof p); mkdirs(p); desc_path(item, S.from, p, sizeof p);
    unwrap(S.descbuf, d, sizeof d); write_all(p, d, strlen(d));
    snprintf(DESC_WAS, sizeof DESC_WAS, "%s", S.descbuf); snprintf(DESC_FILE, sizeof DESC_FILE, "%s", p);
    save_prompts();
}
/* what was typed and not drawn with yet: saved when another item is chosen (PgUp/PgDn, the list, a set switch) and when
   the window shuts. Before, only a round's start saved it, so the typed words were lost. The description goes to the
   file it was loaded from, and only when it was changed and is not empty (as set_from does) */
static void save_typed(void) {
    char d[4096], dir[MAX_PATH], *e;
    if (S.empty || !S.nlist) return;
    if (DESC_FILE[0] && strcmp(S.descbuf, DESC_WAS)) {
        unwrap(S.descbuf, d, sizeof d);
        if (d[0]) {
            snprintf(dir, sizeof dir, "%s", DESC_FILE); if ((e = strrchr(dir, '\\'))) { *e = 0; mkdirs(dir); }
            if (write_all(DESC_FILE, d, strlen(d))) vlog(VLOG_INFO, "pick", "the typed description saved to %s", DESC_FILE);
            snprintf(DESC_WAS, sizeof DESC_WAS, "%s", S.descbuf);
        }
    }
    save_prompts();
}
static int round_size(void) { int m, t = 0; for (m = 0; m < S.nm; m++) if (S.m[m].ready) t += S.m[m].n; return t; }
/* NNN\round-R.txt: what a round was drawn with (review A4): the description, the picture it drew from, each model's
   engine, strength, LoRA and filled-in prompt. keep.txt takes the description from here, not from the box as it is now */
static void round_info_path(int item, int round, char *p, int n) { itemdir(item, p, n); snprintf(p + strlen(p), n - strlen(p), "\\round-%d.txt", round + 1); }
static void write_round_info(int item, int round, const Round *R) {
    Buf b = { 0 }; char p[MAX_PATH], d[4096], t[4096], pr[12000], l[400]; int m, i, n;
    unwrap(S.descbuf, d, sizeof d);
    snprintf(l, sizeof l, "round %d of %03d, drawn from: %s\r\ndescription: ", round + 1, item, FROM_NAMES[R->n ? R->s[0].src : S.from]); buf_str(&b, l);
    buf_str(&b, d); buf_str(&b, "\r\n");
    for (m = 0; m < S.nm; m++) {
        for (i = n = 0; i < R->n; i++) n += R->s[i].model == m;
        if (!n) continue;
        snprintf(l, sizeof l, "model %s: %d picture(s), engine %s", S.m[m].id, n, use_sd(m) ? "built-in" : "ComfyUI"); buf_str(&b, l);
        if (S.m[m].sdimage == 2) { snprintf(l, sizeof l, ", strength %d%%", S.m[m].strength); buf_str(&b, l); }
        if (S.m[m].has_lora) { snprintf(l, sizeof l, ", LoRA %d%%", S.m[m].lora_w); buf_str(&b, l); }
        unwrap(S.m[m].prompt, t, sizeof t); make_prompt(t, d, pr, sizeof pr);
        buf_str(&b, "\r\nprompt: "); buf_str(&b, pr); buf_str(&b, "\r\n");
    }
    round_info_path(item, round, p, sizeof p);
    if (!write_all(p, b.p ? (const void *)b.p : "", b.n)) vlog(VLOG_WARN, "round", "could not write %s", p);
    free(b.p);
}
/* the description a picture was drawn with: its own "redraw" line in round-R.txt (drawn again later, review 2 P3-2),
   else the round's, else the box as it is */
static void round_desc(int item, int round, const char *mid, unsigned seed, char *d, int n) {
    char p[MAX_PATH], *t, *q, *e, k[80];
    round_info_path(item, round, p, sizeof p);
    snprintf(k, sizeof k, "\nredraw %s %u description: ", mid, seed);
    if ((t = read_all(p, NULL)) && ((q = strstr(t, k)) != NULL)) { q += strlen(k); if ((e = strpbrk(q, "\r\n"))) *e = 0; snprintf(d, n, "%s", q); free(t); return; }
    if (t && (q = strstr(t, "\ndescription: "))) {
        q += 14; if ((e = strpbrk(q, "\r\n"))) *e = 0; snprintf(d, n, "%s", q); free(t); return;
    }
    free(t); unwrap(S.descbuf, d, n);
}
static void start_round(void) {
    Round *R; int i, m; HANDLE th; char d[64];
    if (S.busy || round_size() < 1) return;
    if (S.nr >= MAXR) { status("%03d has %d rounds, the most one item can keep: no new round (A17).", S.item, MAXR); return; }
    if (round_size() > MAXSHOT) { status("At most %d pictures a round: set fewer.", MAXSHOT); return; }
    unwrap(S.descbuf, d, sizeof d);
    if (!d[0]) { status("Write what the item is first (the box under the pictures)."); return; }
    S.desc_made = 0;     /* drawn with it: the "made from the other, check it" label has done its work (P3-4) */
    save_text(S.item);
    R = &S.r[S.nr]; memset(R, 0, sizeof *R);
    for (m = 0; m < S.nm; m++) for (i = 0; S.m[m].ready && i < S.m[m].n; i++) {
        unsigned s; if (test_seed_i < ntest_seeds) s = test_seeds[test_seed_i++]; else do s = rnd(); while (seed_used(s));
        R->s[R->n].model = m; R->s[R->n].seed = s; R->s[R->n].st = ST_WAIT; R->s[R->n].src = S.from == FROM_UP && S.has_up ? FROM_UP : S.from;
        R->n++;
    }
    write_round_info(S.item, S.nr, R);
    S.drawing_round = S.nr; S.cur = S.nr; S.nr++; S.sel = -1;
    S.stop = 0; InterlockedExchange(&S.busy, 1);
    th = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    if (th) CloseHandle(th); else { InterlockedExchange(&S.busy, 0); status("Could not start the drawing thread: %s", vlog_errno()); }
}
static int UNDOING;
/* a shrink setting changed: a new generation, the shown round made again (the main loop each frame; keep() too, so a
   key that changes a setting and Enter in the same batch keep the new one, review 2 P3-5) */
static int palette_apply(const ShrinkOpt *o, int nlist, const int *list, ShrinkCtx *cx);
static int TEST_NOMERGE;     /* self-test --churn: each setting change its own undo entry (no 700 ms merging) */
static int undo_newest(void);   /* pick/keep.c: which undo stack holds the newest entry */
static void opt_check(void) {
    static ShrinkOpt last; static int have, last_item = -1; static DWORD last_t; static unsigned pal_key;
    if (S.opt.colours == C_PALETTE) {    /* a new palette (another one chosen, its file, the Find box for the set's): the round remade */
        unsigned k = 5381u + (unsigned)S.opt.palid * 7919u; const char *c;
        for (c = P_PALETTE; *c; c++) k = k * 33 + (unsigned char)*c;
        if (S.opt.palid == PAL_SET) for (c = S.find; *c; c++) k = k * 31 + (unsigned char)*c;
        if (k != pal_key) { int n; ShrinkCtx pc; pal_key = k; stop_reshape(); shrink_ctx_init(&pc); n = palette_apply(&S.opt, S.nlist, S.list, &pc);
            EnterCriticalSection(&S.cs); memcpy(S.pal, pc.pal, sizeof S.pal); S.npal = pc.npal; LeaveCriticalSection(&S.cs);   /* each job copies it (job_ctx) */
            if (!n) status("The palette has no colours yet: %s", S.opt.palid == PAL_FILE ? "choose a palette file (Settings, Colours)." : "no item fits the Find box.");
            InterlockedIncrement(&S.optgen); kick_reshape(); }
    } else pal_key = 0;
    if (!have || memcmp(&last, &S.opt, sizeof last)) {
        if (have) {
            InterlockedIncrement(&S.optgen); kick_reshape(); if (S.own_opt) item_opt_save(S.item);
            if (!UNDOING && last_item == S.item && (TEST_NOMERGE || GetTickCount() - last_t > 700 || undo_newest() != 2)) {
                int u = UNDO_PUSH(S.sundo, S.nsundo);   /* only setting changes fall off this stack */
                S.sundo[u].kind = 2; S.sundo[u].item = S.item; S.sundo[u].opt = last; S.sundo[u].own = S.own_opt; S.sundo[u].seq = ++S.useq; S.sundo[u].set = INBOX_ON;     /* the settings from before */
            }
            last_t = GetTickCount();
        }
        last = S.opt; have = 1;
    }
    last_item = S.item; UNDOING = 0;
}
