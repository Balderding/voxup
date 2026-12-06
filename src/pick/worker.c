/* pick/worker.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- the worker: ComfyUI started if needed, the round drawn */
static int comfy_alive(void) { Buf b = { 0 }; int ok = http(L"GET", "/system_stats", NULL, 0, NULL, &b, 2000) == 200; free(b.p); return ok; }
static int comfy_ready(void) {
    char cmd[2048], dir[MAX_PATH], logp[MAX_PATH]; STARTUPINFOA si; PROCESS_INFORMATION pi; SECURITY_ATTRIBUTES sa; HANDLE lg; int i;
    /* ours, ended (it may have died in a job): its handle let go before a new one is started (w1a item 4) */
    if (S.comfy && WaitForSingleObject(S.comfy, 0) != WAIT_TIMEOUT) { CloseHandle(S.comfy); S.comfy = NULL; }
    if (comfy_alive()) return 1;
    if (S.comfy) goto wait;     /* ours, still starting */
    if (!P_COMFY[0]) { status("Set comfy = (your ComfyUI folder) in voxup.ini beside voxup.exe, or start ComfyUI on port %d yourself.", PORT); return 0; }
    snprintf(dir, sizeof dir, "%s\\comfy", WORK);
    { char yaml[MAX_PATH + 40] = ""; if (P_YAML[0]) snprintf(yaml, sizeof yaml, "--extra-model-paths-config \"%s\" ", P_YAML);
    snprintf(cmd, sizeof cmd, "\"%s\\.venv\\Scripts\\python.exe\" -s \"%s\\main.py\" --listen 127.0.0.1 --port %d %s"
             "--input-directory \"%s\\input\" --output-directory \"%s\\output\" --temp-directory \"%s\\temp\" --disable-auto-launch",
             P_COMFY, P_COMFY, PORT, yaml, dir, dir, dir); }
    snprintf(logp, sizeof logp, "%s\\input", dir); mkdirs(logp);
    snprintf(logp, sizeof logp, "%s\\output", dir); mkdirs(logp);
    snprintf(logp, sizeof logp, "%s\\comfy.log", WORK);
    memset(&sa, 0, sizeof sa); sa.nLength = sizeof sa; sa.bInheritHandle = TRUE;
    lg = CreateFileA(logp, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    si.hStdOutput = si.hStdError = lg; si.hStdInput = NULL;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, P_COMFY, &si, &pi)) {
        vlog(VLOG_ERR, "comfy", "could not start ComfyUI (%s): %s", cmd, vlog_errno());
        status("Could not start ComfyUI: %s", vlog_errno());
        if (lg != INVALID_HANDLE_VALUE) CloseHandle(lg);
        return 0;
    }
    if (S.job) AssignProcessToJobObject(S.job, pi.hProcess);
    ResumeThread(pi.hThread); CloseHandle(pi.hThread);
    if (lg != INVALID_HANDLE_VALUE) CloseHandle(lg);
    S.comfy = pi.hProcess;
    vlog(VLOG_INFO, "comfy", "started ComfyUI hidden, pid %lu, log %s", pi.dwProcessId, logp);
wait:
    { DWORD t0 = GetTickCount();
    for (i = 0; i < 600; i++) {
        if (S.stop) return 0;
        if (WaitForSingleObject(S.comfy, 0) != WAIT_TIMEOUT) { status("ComfyUI stopped while starting: see %s\\comfy.log", WORK); return 0; }
        if (comfy_alive()) return 1;
        if (i % 4 == 0) status("Starting ComfyUI in the background (%lu s; about 30 s)...", (GetTickCount() - t0) / 1000);
        Sleep(500);
    } }
    status("ComfyUI did not answer within 5 minutes: see %s\\comfy.log", WORK);
    return 0;
}
/* the item's picture for the models, 1024 x 1024 RGB (the caller frees it): what Draw from says (our tool's 128 x 128
   enlarged sprite, the upright picture, or the original), its box 70% of a magenta square; also written as NNN\in.png.
   keep: given, it gets that PNG's bytes (the caller frees keep->p), so the upload never encodes it again (w5c) */
static unsigned char *make_input_png(int item, Buf *keep) {
    char p[MAX_PATH]; size_t len; char *raw = NULL; int w, h, x0, y0, x1, y1, cw, ch, nw, nh, ox, oy, x, y;
    unsigned char *pic; Buf png = { 0 }; double f;
    if (S.from == FROM_UP && S.has_up && !S.up_hand) {
        /* made here: the same turn drawn large and clean from the 16 x 16 original (not the 32 x 32 in 22 x blocks) */
        unsigned char *b = upright_big(S.orig, 16, 16, S.up_turn, 716, &w, &h);
        if (b) { len = 8 + (size_t)w * h * 4; raw = xmalloc(len); memcpy(raw, &w, 4); memcpy(raw + 4, &h, 4); memcpy(raw + 8, b, (size_t)w * h * 4); free(b); }
        snprintf(p, sizeof p, "the upright picture of %03d", item);
    } else if (S.from == FROM_UP && S.has_up) {
        len = 8 + 32 * 32 * 4; raw = xmalloc(len); w = h = 32; memcpy(raw, &w, 4); memcpy(raw + 4, &h, 4); memcpy(raw + 8, S.up, 32 * 32 * 4);
        snprintf(p, sizeof p, "the upright picture of %03d", item);
    } else if (S.from == FROM_TOOL) {
        snprintf(p, sizeof p, "%s\\raw\\%03d_in.raw", P_ENLARGED, item);
        if (P_ENLARGED[0] && (raw = read_all(p, &len)) && len < 8) { free(raw); raw = NULL; }
        if (!raw) vlog(VLOG_WARN, "draw", "%03d: drawing from our tool's picture, but %s is %s: the models get the 16 x 16 original", item, p, P_ENLARGED[0] ? "missing or empty" : "not set (voxup.ini enlarged =)");
    }
    if (!raw) {
        /* no enlarged picture (raw\NNN_in.raw: width, height as 4-byte ints, then RGBA): the original sprite itself */
        int ow, oh; unsigned char *o; char sp[MAX_PATH];
        snprintf(sp, sizeof sp, "%s\\%03d.png", P_SPRITES, item);
        if (!(o = load_rgba(sp, &ow, &oh))) { status("No picture for %03d (%s)", item, sp); return NULL; }
        len = 8 + (size_t)ow * oh * 4; raw = xmalloc(len); memcpy(raw, &ow, 4); memcpy(raw + 4, &oh, 4); memcpy(raw + 8, o, (size_t)ow * oh * 4);
        stbi_image_free(o); snprintf(p, sizeof p, "%s", sp);
    }
    memcpy(&w, raw, 4); memcpy(&h, raw + 4, 4);
    if (w <= 0 || h <= 0 || len < 8 + (size_t)w * h * 4 || !bbox_a((unsigned char *)raw + 8, w, h, 127, &x0, &y0, &x1, &y1)) { status("%s is not a picture", p); free(raw); return NULL; }
    cw = x1 - x0; ch = y1 - y0; f = 716.0 / (cw > ch ? cw : ch);
    nw = (int)nearbyint(cw * f); nh = (int)nearbyint(ch * f); ox = (1024 - nw) / 2; oy = (1024 - nh) / 2;
    pic = xmalloc(1024 * 1024 * 3);
    for (x = 0; x < 1024 * 1024; x++) { pic[x * 3] = 255; pic[x * 3 + 1] = 0; pic[x * 3 + 2] = 255; }
    for (y = 0; y < nh; y++) for (x = 0; x < nw; x++) {
        const unsigned char *q = (unsigned char *)raw + 8 + ((size_t)(y0 + (int)((y + 0.5) * ch / nh)) * w + x0 + (int)((x + 0.5) * cw / nw)) * 4;
        unsigned char *o = pic + ((size_t)(oy + y) * 1024 + ox + x) * 3; int c;
        for (c = 0; c < 3; c++) o[c] = (unsigned char)((q[c] * q[3] + o[c] * (255 - q[3]) + 127) / 255);
    }
    free(raw);
    stbi_write_png_to_func(png_cb, &png, 1024, 1024, 3, pic, 1024 * 3); InterlockedIncrement(&BN_PNGENC);
    itemdir(item, p, sizeof p); mkdirs(p); strcat(p, "\\in.png"); write_all(p, png.p, png.n);
    if (keep) *keep = png; else free(png.p);
    return pic;
}
static unsigned char *make_input(int item) { return make_input_png(item, NULL); }
/* the picture sent to ComfyUI: sent again whenever it is another picture. Its key is the picture itself (a hash of the
   1024 x 1024 pixels), not the item's number: the inbox set's 005 is not the game's 005, and an upright Remake or
   another Draw from gives another picture too (review 12-03, w1a item 1). choose() and inbox_show() forget it as well */
static int TEST_FAKEUP;      /* self-test --upload-check: the upload is logged, not sent (no ComfyUI) */
static unsigned long long pic_hash(const unsigned char *p, size_t n) {
    unsigned long long h = 1469598103934665603ull; size_t i;
    for (i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}
static int upload_input(int item) {
    char hdr[200], bnd[40], nm[64]; unsigned char *pic; Buf png = { 0 }, body = { 0 }, res = { 0 }; int code; unsigned long long h;
    if (!(pic = make_input_png(item, &png))) return 0;
    h = pic_hash(pic, 1024 * 1024 * 3);
    if (S.upitem == item && S.uphash == h && S.upname[0]) {
        free(pic); free(png.p);
        vlog(VLOG_INFO, "upload", "%03d (%s, from %s): the same picture as last time, not sent again", item, INBOX_ON ? "inbox set" : "game set", FROM_NAMES[S.from]);
        return 1;
    }
    if (TEST_FAKEUP) {
        free(pic); free(png.p); snprintf(S.upname, sizeof S.upname, "voxup_%03d.png", item); S.upitem = item; S.uphash = h;
        vlog(VLOG_INFO, "upload", "%03d (%s, from %s): sent, picture %016llx", item, INBOX_ON ? "inbox set" : "game set", FROM_NAMES[S.from], h);
        return 1;
    }
    free(pic);     /* png: in.png's bytes, made once (make_input_png) */
    snprintf(bnd, sizeof bnd, "voxupBoundary%08x", (unsigned)GetTickCount());
    snprintf(nm, sizeof nm, "voxup_%03d.png", item);
    buf_str(&body, "--"); buf_str(&body, bnd); buf_str(&body, "\r\nContent-Disposition: form-data; name=\"image\"; filename=\""); buf_str(&body, nm);
    buf_str(&body, "\"\r\nContent-Type: image/png\r\n\r\n"); buf_add(&body, png.p, png.n);
    buf_str(&body, "\r\n--"); buf_str(&body, bnd); buf_str(&body, "\r\nContent-Disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n--"); buf_str(&body, bnd); buf_str(&body, "--\r\n");
    snprintf(hdr, sizeof hdr, "Content-Type: multipart/form-data; boundary=%s", bnd);
    { wchar_t wh[200]; MultiByteToWideChar(CP_UTF8, 0, hdr, -1, wh, 200); code = http(L"POST", "/upload/image", body.p, (DWORD)body.n, wh, &res, 60000); }
    free(png.p); free(body.p);
    if (code != 200 || !jstr((char *)res.p, "name", S.upname, sizeof S.upname)) { status("ComfyUI did not take the picture (HTTP %d)", code); free(res.p); return 0; }
    free(res.p); S.upitem = item; S.uphash = h;
    vlog(VLOG_INFO, "upload", "%03d (%s, from %s): sent, picture %016llx", item, INBOX_ON ? "inbox set" : "game set", FROM_NAMES[S.from], h);
    return 1;
}
/* the model's graph (models\ID.json) with its blanks filled: "@IMAGE@" the uploaded picture, "@PROMPT@" the prompt,
   "@SEED@" the seed (a number, so the quotes go too), "@PREFIX@" the output name */
static void graph(Buf *g, int model, const char *image, const char *prompt, unsigned seed) {
    const char *p = S.m[model].graph, *q; char t[64];
    buf_str(g, "{\"client_id\":\"voxup\",\"prompt\":");
    while ((q = strstr(p, "\"@"))) {
        buf_add(g, p, (size_t)(q - p));
        if (!strncmp(q, "\"@IMAGE@\"", 9)) { json_esc(g, image); p = q + 9; }
        else if (!strncmp(q, "\"@PROMPT@\"", 10)) { json_esc(g, prompt); p = q + 10; }
        else if (!strncmp(q, "\"@SEED@\"", 8)) { snprintf(t, sizeof t, "%u", seed); buf_str(g, t); p = q + 8; }
        else if (!strncmp(q, "\"@PREFIX@\"", 10)) { snprintf(t, sizeof t, "\"voxup_%s\"", S.m[model].id); buf_str(g, t); p = q + 10; }
        /* the window's per-model settings, as numbers: how much may change (0..1), the LoRA's strength (0..2) */
        else if (!strncmp(q, "\"@STRENGTH@\"", 12)) { snprintf(t, sizeof t, "%.2f", S.m[model].strength / 100.0); buf_str(g, t); p = q + 12; }
        else if (!strncmp(q, "\"@LORA@\"", 8)) { snprintf(t, sizeof t, "%.2f", S.m[model].lora_w / 100.0); buf_str(g, t); p = q + 8; }
        else { buf_add(g, q, 2); p = q + 2; }
    }
    buf_str(g, p);
    while (g->n && (g->p[g->n - 1] == '\n' || g->p[g->n - 1] == '\r' || g->p[g->n - 1] == ' ')) g->p[--g->n] = 0;
    buf_str(g, "}");
}
#if 0   /* the first two graphs, kept for reference: now models\klein.json and kontext.json (the same nodes) */
static void graph_old(Buf *g, int model, const char *image, const char *prompt, unsigned seed) {
    char t[1024];
    buf_str(g, "{\"client_id\":\"voxup\",\"prompt\":");
    if (model == 0) {
        snprintf(t, sizeof t, "{\"1\":{\"class_type\":\"LoadImage\",\"inputs\":{\"image\":\"%s\"}},"
            "\"2\":{\"class_type\":\"UNETLoader\",\"inputs\":{\"unet_name\":\"flux-2-klein-base-4b-fp8.safetensors\",\"weight_dtype\":\"default\"}},"
            "\"3\":{\"class_type\":\"CLIPLoader\",\"inputs\":{\"clip_name\":\"qwen_3_4b.safetensors\",\"type\":\"flux2\",\"device\":\"default\"}},"
            "\"4\":{\"class_type\":\"VAELoader\",\"inputs\":{\"vae_name\":\"flux2-vae.safetensors\"}},"
            "\"5\":{\"class_type\":\"VAEEncode\",\"inputs\":{\"pixels\":[\"1\",0],\"vae\":[\"4\",0]}},"
            "\"6\":{\"class_type\":\"CLIPTextEncode\",\"inputs\":{\"clip\":[\"3\",0],\"text\":", image);
        buf_str(g, t); json_esc(g, prompt);
        snprintf(t, sizeof t, "}},\"7\":{\"class_type\":\"CLIPTextEncode\",\"inputs\":{\"text\":\"\",\"clip\":[\"3\",0]}},"
            "\"8\":{\"class_type\":\"ReferenceLatent\",\"inputs\":{\"conditioning\":[\"6\",0],\"latent\":[\"5\",0]}},"
            "\"9\":{\"class_type\":\"ReferenceLatent\",\"inputs\":{\"conditioning\":[\"7\",0],\"latent\":[\"5\",0]}},"
            "\"10\":{\"class_type\":\"CFGGuider\",\"inputs\":{\"model\":[\"2\",0],\"positive\":[\"8\",0],\"negative\":[\"9\",0],\"cfg\":5.0}},"
            "\"11\":{\"class_type\":\"Flux2Scheduler\",\"inputs\":{\"steps\":20,\"width\":1024,\"height\":1024}},"
            "\"12\":{\"class_type\":\"EmptyFlux2LatentImage\",\"inputs\":{\"width\":1024,\"height\":1024,\"batch_size\":1}},"
            "\"13\":{\"class_type\":\"KSamplerSelect\",\"inputs\":{\"sampler_name\":\"euler\"}},"
            "\"14\":{\"class_type\":\"RandomNoise\",\"inputs\":{\"noise_seed\":%u}},", seed);
        buf_str(g, t);
        buf_str(g, "\"15\":{\"class_type\":\"SamplerCustomAdvanced\",\"inputs\":{\"noise\":[\"14\",0],\"guider\":[\"10\",0],\"sampler\":[\"13\",0],\"sigmas\":[\"11\",0],\"latent_image\":[\"12\",0]}},"
            "\"16\":{\"class_type\":\"VAEDecode\",\"inputs\":{\"samples\":[\"15\",0],\"vae\":[\"4\",0]}},"
            "\"17\":{\"class_type\":\"SaveImage\",\"inputs\":{\"images\":[\"16\",0],\"filename_prefix\":\"voxup_klein\"}}}}");
    } else {
        snprintf(t, sizeof t, "{\"1\":{\"class_type\":\"LoadImage\",\"inputs\":{\"image\":\"%s\"}},"
            "\"2\":{\"class_type\":\"UNETLoader\",\"inputs\":{\"unet_name\":\"flux1-dev-kontext_fp8_scaled.safetensors\",\"weight_dtype\":\"default\"}},"
            "\"3\":{\"class_type\":\"DualCLIPLoader\",\"inputs\":{\"clip_name1\":\"clip_l.safetensors\",\"clip_name2\":\"t5xxl_fp8_e4m3fn_scaled.safetensors\",\"type\":\"flux\"}},"
            "\"4\":{\"class_type\":\"VAELoader\",\"inputs\":{\"vae_name\":\"ae.safetensors\"}},"
            "\"5\":{\"class_type\":\"FluxKontextImageScale\",\"inputs\":{\"image\":[\"1\",0]}},"
            "\"6\":{\"class_type\":\"VAEEncode\",\"inputs\":{\"pixels\":[\"5\",0],\"vae\":[\"4\",0]}},"
            "\"7\":{\"class_type\":\"CLIPTextEncode\",\"inputs\":{\"clip\":[\"3\",0],\"text\":", image);
        buf_str(g, t); json_esc(g, prompt);
        snprintf(t, sizeof t, "}},\"8\":{\"class_type\":\"ReferenceLatent\",\"inputs\":{\"conditioning\":[\"7\",0],\"latent\":[\"6\",0]}},"
            "\"9\":{\"class_type\":\"FluxGuidance\",\"inputs\":{\"conditioning\":[\"8\",0],\"guidance\":2.5}},"
            "\"10\":{\"class_type\":\"ConditioningZeroOut\",\"inputs\":{\"conditioning\":[\"7\",0]}},"
            "\"12\":{\"class_type\":\"KSampler\",\"inputs\":{\"model\":[\"2\",0],\"positive\":[\"9\",0],\"negative\":[\"10\",0],\"latent_image\":[\"6\",0],"
            "\"seed\":%u,\"steps\":24,\"cfg\":1.0,\"sampler_name\":\"euler\",\"scheduler\":\"simple\",\"denoise\":1.0}},", seed);
        buf_str(g, t);
        buf_str(g, "\"13\":{\"class_type\":\"VAEDecode\",\"inputs\":{\"samples\":[\"12\",0],\"vae\":[\"4\",0]}},"
            "\"14\":{\"class_type\":\"SaveImage\",\"inputs\":{\"images\":[\"13\",0],\"filename_prefix\":\"voxup_kontext\"}}}}");
    }
}
#endif
static void make_prompt(const char *tmpl, const char *desc, char *o, int n) {
    const char *p = tmpl, *q; int i = 0;
    while ((q = strstr(p, "{d}")) && i < n - 1) {
        int k = (int)(q - p); if (k > n - 1 - i) k = n - 1 - i;
        memcpy(o + i, p, (size_t)k); i += k;
        k = (int)strlen(desc); if (k > n - 1 - i) k = n - 1 - i;
        memcpy(o + i, desc, (size_t)k); i += k; p = q + 3;
    }
    { int k = (int)strlen(p); if (k > n - 1 - i) k = n - 1 - i; memcpy(o + i, p, (size_t)k); i += k; }
    o[i] = 0;
}
static void finish_shot(int item, int round, Shot *s, const void *pngb, size_t pngn);
/* ComfyUI ended or stopped answering in the middle of a job: the round's other pictures are not sent to it (w1a item 4) */
static volatile LONG COMFY_GONE;
enum { COMFY_NO_ANSWER = 10 };      /* asks in a row with no answer at all: ComfyUI is taken as gone */
/* one shot: the job sent, waited for, the picture fetched, made 32 x 32, saved */
static void draw_one(int item, int round, Shot *s, const char *desc, const char *tmpl) {
    char prompt[12000], pid[80], fn[260], sub[260], ty[32], q[1200], a[600], b[600];
    Buf g = { 0 }, res = { 0 }; int code, t, fails = 0;
    make_prompt(tmpl, desc, prompt, sizeof prompt);
    graph(&g, s->model, S.upname, prompt, s->seed);
    code = http(L"POST", "/prompt", g.p, (DWORD)g.n, L"Content-Type: application/json", &res, 30000);
    free(g.p);
    if (code != 200 || !jstr((char *)res.p, "prompt_id", pid, sizeof pid)) {
        snprintf(s->err, sizeof s->err, "ComfyUI refused the job (HTTP %d): %.120s", code, res.p ? (char *)res.p : "");
        vlog(VLOG_ERR, "comfy", "%s", s->err); free(res.p); s->st = ST_FAIL; return;
    }
    for (t = 0;; t++) {
        if (S.stop) { http(L"POST", "/interrupt", "", 0, NULL, NULL, 5000); s->st = ST_STOP; free(res.p); return; }
        if (t > 3000) { snprintf(s->err, sizeof s->err, "no picture after 20 minutes"); s->st = ST_FAIL; free(res.p); return; }
        if (S.comfy && WaitForSingleObject(S.comfy, 0) != WAIT_TIMEOUT) {      /* the ComfyUI voxup started has ended */
            snprintf(s->err, sizeof s->err, "ComfyUI stopped while drawing (see comfy.log in the work folder)");
            vlog(VLOG_ERR, "comfy", "ComfyUI stopped while drawing %s seed %u: see %s\\comfy.log", S.m[s->model].id, s->seed, WORK);
            InterlockedExchange(&COMFY_GONE, 1); s->st = ST_FAIL; free(res.p); return;
        }
        snprintf(q, sizeof q, "/history/%s", pid);
        code = http(L"GET", q, NULL, 0, NULL, &res, 10000);
        if (code == 200 && strstr((char *)res.p, pid)) break;
        fails = code ? 0 : fails + 1;       /* 0: no answer at all (not reached, or the line cut) */
        if (fails >= COMFY_NO_ANSWER) {      /* one already running (not voxup's): it stopped answering */
            snprintf(s->err, sizeof s->err, "ComfyUI stopped answering: is it still running?");
            vlog(VLOG_ERR, "comfy", "ComfyUI stopped answering while drawing %s seed %u (%d asks in a row on port %d)", S.m[s->model].id, s->seed, fails, PORT);
            InterlockedExchange(&COMFY_GONE, 1); s->st = ST_FAIL; free(res.p); return;
        }
        Sleep(400);
    }
    if (strstr((char *)res.p, "\"status_str\": \"error\"") || strstr((char *)res.p, "\"status_str\":\"error\"")) {
        char m[300] = ""; jstr((char *)res.p, "exception_message", m, sizeof m);
        snprintf(s->err, sizeof s->err, "ComfyUI: %s", m[0] ? m : "the job failed");
        vlog(VLOG_ERR, "comfy", "%s %u: %s", S.m[s->model].id, s->seed, s->err); free(res.p); s->st = ST_FAIL; return;
    }
    {
        const char *im = strstr((char *)res.p, "\"images\"");
        if (!im || !jstr(im, "filename", fn, sizeof fn)) { snprintf(s->err, sizeof s->err, "ComfyUI gave no picture"); free(res.p); s->st = ST_FAIL; return; }
        if (!jstr(im, "subfolder", sub, sizeof sub)) sub[0] = 0;
        if (!jstr(im, "type", ty, sizeof ty)) strcpy(ty, "output");
    }
    free(res.p); res.p = NULL; res.n = res.cap = 0;
    url_esc(a, sizeof a, fn); url_esc(b, sizeof b, sub);
    snprintf(q, sizeof q, "/view?filename=%s&subfolder=%s&type=%s", a, b, ty);
    if (http(L"GET", q, NULL, 0, NULL, &res, 60000) != 200 || res.n < 8) { snprintf(s->err, sizeof s->err, "could not fetch %s", fn); free(res.p); s->st = ST_FAIL; return; }
    finish_shot(item, round, s, res.p, res.n); free(res.p);
}
