/* pick/gy_frame.c: the GUICy face's main window: three panels with dividers (the item, the round's pictures, the chosen
   one), as the Nuklear face's gui_frame (pick/frame.c) lays them out, with the same words, keys and actions. */

/* ---------------------------------------------------------------- left: the item */
static const char *gyf_item_text(void *u, int row) {     /* the item list's rows: only the items the Find box lets through */
    static char l[96]; const int *fit = u; int k = S.list[fit[row]];
    snprintf(l, sizeof l, "%03d %s%s%s", k, S.name[k], S.kept[k] ? "  (kept)" : "", queued(k) ? "  (queued)" : "");
    return l;
}
static void gyf_strip(int side) {      /* a folded side panel: a strip with its name down it; a click opens the panel */
    const char *t = side ? "CHOSEN" : "ITEM"; gy_rect a = gy_avail(), r; int i; float lh = gy_line_height();
    gy_row_h((int)a.h); gy_spacer(); r = gy_last_rect(); gy_row_h(0);
    gy_canvas_box(r, gy_hovered() ? gy_theme_get()->button : gy_theme_get()->card, gy_theme_get()->border, 4, 1);
    gy_canvas_text((int)(r.x + (r.w - gy_text_width(side ? "<" : ">")) / 2), (int)r.y + 6, side ? "<" : ">", GYC(BLUET));
    for (i = 0; t[i]; i++) { char c[2] = { t[i], 0 }; gy_canvas_text((int)(r.x + (r.w - gy_text_width(c)) / 2), (int)(r.y + 30 + i * lh), c, GYC(GOLD)); }
    gy_tip(side ? "Click: open the right panel again (Ctrl+])" : "Click: open the left panel again (Ctrl+[)");
    if (gy_clicked(0)) { fold_set(side, 0); gy_again(); }
}
static void gyf_upright_changed(int m, int st, int sl) {      /* the upright picture made again: the Nuklear face's steps */
    S.up_mode = m; S.up_style = st; S.up_slim = sl; up_settings(S.item, 1);
    stop_reshape();         /* it may be shrinking into the box load_upright rewrites */
    load_upright(S.item, 1);
    if (S.bm_up) DeleteObject(S.bm_up); if (S.pv_up) DeleteObject(S.pv_up); S.bm_up = S.pv_up = NULL;
    if (S.has_up) { S.bm_up = mkbmp(S.up, 32, 32, 3, 0); S.pv_up = mkbmp(S.up, 32, 32, 6, 0); }
    if (S.from == FROM_UP && !S.has_up) { S.from = FROM_TOOL; save_from(S.item); load_desc_text(S.item); }
    S.upitem = -1;                                  /* the models' picture made again */
    InterlockedIncrement(&S.optgen); kick_reshape(); /* upright shots shrink into the new box */
    if (S.has_up) status("%03d: upright picture made (turned %.0f degrees).", S.item, S.up_turn);
    else status("%03d: no upright picture %s.", S.item, S.up_note);
}
/* a text box of several lines over one of voxup's own buffers. voxup writes the buffer itself too (another item
   loaded, the standard prompt put back): GUICy is told whenever the text is not what the box last left there */
static void gyf_textbox(const char *id, gy_textdoc *d, unsigned *sum, char *buf, int cap, float h) {
    unsigned hsh = 5381; const char *c;
    for (c = buf; *c; c++) hsh = hsh * 33 + (unsigned char)*c;
    if (d->buf != buf || hsh != *sum) { d->buf = buf; d->cap = cap; d->len = -1; d->rev++; d->caret = d->anchor = 0; d->scroll_x = d->scroll_y = 0; }
    gy_textbox(id, d, h, GY_TEXT_WRAP);
    for (hsh = 5381, c = buf; *c; c++) hsh = hsh * 33 + (unsigned char)*c;
    *sum = hsh;
}
static void gyf_left(void) {
    char lab[700]; int i, busy = S.busy != 0;
    {   /* which pictures: the game's, or the inbox (pictures sent from pixelhunter); one click each */
        static DWORD last; static int waiting;
        if (GetTickCount() - last > 2000) { last = GetTickCount(); waiting = inbox_waiting(); }
        gy_row(3, (float[]){ 62, 0, 0 }); gyf_label(DIM, "Pictures");
        if (gyf_chip("The game's##set", !INBOX_ON, !busy)) pictures_set(0);      /* one click or one key each (G, I): pictures_set */
        gy_tip("The game's own pictures (G)");
        snprintf(lab, sizeof lab, waiting ? "Inbox (%d new)##set" : "Inbox##set", waiting);
        if (gyf_chip(lab, INBOX_ON, !busy)) { pictures_set(1); waiting = inbox_waiting(); }
        gy_tip("The pictures sent from pixelhunter; new ones are taken in first (I)");
        if (INBOX_ON) {      /* the kept inbox pictures' credits, one click (C); only here: the game's folders never get it */
            gy_row(2, (float[]){ 62, 0 }); gy_spacer();
            if (gyf_btn("Write credits (C)", 0, 1)) write_credits();
            gy_tip("CREDITS.txt in the kept folder: author, source and licence of every kept inbox picture whose licence asks for credit (CC-BY, OGA-BY); CC0 / Public Domain listed apart. Rebuilt each time.");
        }
    }
    {   /* Find: the list, < > and PgUp/PgDn keep to the items that fit; Enter goes to the first */
        int ef; gy_rect fr; float sc = gy_scale();
        gy_row(4, (float[]){ 26, 40, 0, 64 });
        if (gyf_btn("<##fold-l", 0, 1)) fold_set(0, 1);
        gy_tip("Fold this panel to a strip (Ctrl+[)");
        gyf_label(GOLD, "Item");
        ef = gy_field("##find", S.find, sizeof S.find, GY_FIELD_SEARCH, "find");
        fr = gy_last_rect(); GYF_FIND[0] = (int)(fr.x * sc); GYF_FIND[1] = (int)(fr.y * sc); GYF_FIND[2] = (int)(fr.w * sc); GYF_FIND[3] = (int)(fr.h * sc);
        gy_tip("Find (Ctrl+F or /): a number, part of the name, kept, new, tilted or queued; Enter goes to the first.");
        if ((ef & GY_EDIT_ENTER) && !busy) { first_fit(); gy_unfocus(); gy_again(); }
        if (S.find[0]) { snprintf(lab, sizeof lab, "%d fit", count_fits()); gyf_label(DIM, lab); }
        else gyf_label(DIM, "(find)");
    }
    {   /* the item: the one before, the list (typing in the open list finds too), the next one */
        static int fit[512]; int n = 0, sel = -1, was;
        fits_sync(); for (i = 0; i < S.nlist; i++) if (fit_cached(S.list[i]) || i == S.pos) { if (i == S.pos) sel = n; fit[n++] = i; }
        was = sel;
        gy_row(3, (float[]){ 30, 0, 30 });
        if (gyf_btn("<##item", 0, !busy)) step_item(-1);
        if (busy) gy_disable_begin();
        if (gy_combo_find_n("##item", &sel, n, gyf_item_text, fit) && sel != was && sel >= 0 && sel < n && !busy) { choose(fit[sel]); gy_again(); }
        if (busy) gy_disable_end();
        if (gyf_btn(">##item", 0, !busy)) step_item(1);
    }
    {   /* the queue: this item on or off (Q), every item found, Run */
        gy_row(3, (float[]){ 0, 0, 0 });
        if (gyf_btn(queued(S.item) ? "Off queue##q" : "Queue it (Q)##q", 0, 1)) queue_toggle(S.item);
        if (gyf_btn("Queue found", 0, S.find[0] != 0)) queue_add_fits();
        if (S.qrun) { snprintf(lab, sizeof lab, "Stop queue (%d)##run", S.nq); if (gyf_btn(lab, 0, 1)) S.qrun = 0; }
        else { snprintf(lab, sizeof lab, "Run queue (%d)##run", S.nq); if (gyf_btn(lab, S.nq > 0, S.nq > 0 && !busy)) { S.qrun = 1; status("Running the queue: a round for each of %d item(s).", S.nq); } }
    }
    /* the three before pictures (the original, our tool's enlarged one, the upright one): a click on one = the
       models draw from it (framed) */
    gy_row(0, NULL); gyf_label(GOLD, "Draw from: click a picture (framed)");
    {   static const int FR[3] = { FROM_ORIG, FROM_TOOL, FROM_UP }; static const char *const FL[3] = { "Original 16", "Enlarged 32", "Upright 32" };
        HBITMAP bm[3]; int c, c0, pick = -1, bper = (S.inl + 4) / 106; float w3[3] = { 100, 100, 100 };
        if (bper < 1) bper = 1; if (bper > 3) bper = 3;
        bm[0] = S.bm_orig; bm[1] = S.bm_tool; bm[2] = S.bm_up;
        for (c0 = 0; c0 < 3; c0 += bper) {     /* as many to a row as fit the panel */
            gy_row(bper, w3); for (c = c0; c < c0 + bper; c++) { if (c < 3) gyf_label(DIM, FL[c]); else gy_spacer(); }
            gy_row_h(100); gy_row(bper, w3);
            for (c = c0; c < c0 + bper; c++) {
                gy_rect b;
                if (c >= 3) { gy_spacer(); continue; }
                gy_id_push(c); gy_spacer(); b = gy_last_rect();
                if (bm[c]) gyf_img(bm[c], b.x + 2, b.y + 2, 96, 96);
                else { const char *t = c == 2 && S.up_note[0] ? S.up_note : "(none)"; gy_canvas_rect((gy_rect){ b.x + 2, b.y + 2, 96, 96 }, GY_RGB(40, 42, 50), 0); gyf_text_cut(b.x + 6, b.y + 40, 90, t, GYC(DIM)); }
                if (S.from == FR[c]) gy_canvas_box((gy_rect){ b.x, b.y, 100, 100 }, 0, GYC(BLUE2), 0, 2);
                if (bm[c] && gy_clicked(0)) pick = FR[c];
                gy_tip(S.from == FR[c] ? "The models draw from this one." : "Click: the models draw from this one.");
                gy_id_pop();
            }
            gy_row_h(0);
        }
        gy_row(0, NULL);
        if (pick >= 0 && pick != S.from) { if (busy) status("Drawing: choose what it draws from when the round is done."); else set_from(pick); gy_again(); }
    }
    if (S.up_hand) gyf_label(DIM, "Upright: hand-made (your upright folder)");
    else {   /* the upright picture made here: how, and Remake (a touch-up in NNN\upright.png stays until then) */
        static const char *ml[] = { "Auto (if tilted)", "Turn right 45", "Turn left 45", "Off" }, *stl[] = { "Classic", "Centred" },
                          *sll[] = { "Grip as it is", "Slim sword grip", "Slim shaft" };
        int m = S.up_mode, st = S.up_style, sl = S.up_slim, remake = 0;
        if (busy) gy_disable_begin();
        gy_row(3, (float[]){ 60, 0, 0 });
        gy_text("Upright"); gy_tip("Stands a tilted item upright at 32 x 32 from the original (cleanEdge turn, no new colours). Auto: only when it lies tilted.");
        gyf_combo("##upmode", ml, 4, &m);
        gyf_combo("##upstyle", stl, 2, &st);
        gy_spacer();
        gyf_combo("##upslim", sll, 3, &sl);
        remake = gy_button("Remake");
        gy_tip("Makes the upright picture again from the original (a touch-up made by hand in its upright.png goes).");
        gy_row(0, NULL);
        if (busy) gy_disable_end();
        if (!busy && (m != S.up_mode || st != S.up_style || sl != S.up_slim || remake)) { gyf_upright_changed(m, st, sl); gy_again(); }
    }
    gy_row(2, (float[]){ 0, 104 });
    if (S.keptinfo[0]) gyf_label(BLUET, S.keptinfo); else gyf_label(DIM, "Not kept yet");
    if (gyf_btn("Kept set (V)", 0, 1)) ov_open();
    gy_tip("Every kept sprite of this set beside its original, at 1x and 2x (V; Esc closes).");
    gy_row(0, NULL);
    if (S.desc_made) S.desc_word = tilt_word(S.descbuf);      /* as the words are now */
    if (S.desc_made) gyf_wrap(GOLD, S.desc_word ? "What it is: made from the other, still says it lies tilted" : "What it is: made from the other, check it");
    else gyf_label(GOLD, "What it is (goes into the prompt)");
    { static gy_textdoc doc; static unsigned sum; gyf_textbox("##desc", &doc, &sum, S.descbuf, (int)sizeof S.descbuf, 110); }
    /* the models (models.txt): how many pictures each draws; Only = this one alone; Get = download it */
    gyf_label(GOLD, "Models: how many pictures each");
#if SD_BUILT
    {   /* which engine draws the models that both can draw */
        static const char *el[] = { "Built-in", "ComfyUI" };
        gy_row(2, (float[]){ 90, 0 }); gy_text("Engine");
        gy_tip("Built-in: drawn inside voxup, no ComfyUI. ComfyUI: started hidden. A model only one can draw uses that one.");
        if (busy) gy_disable_begin();
        gyf_combo("##engine", el, 2, &S.engine);
        if (busy) gy_disable_end();
        gy_row(0, NULL);
    }
#endif
    {   int nget = 0; for (i = 0; i < S.nm; i++) nget += !S.m[i].ready && usable(i);
        S.nget = nget; }
    if (S.lic_ask > 0 && S.lic_ask <= S.nm) {    /* Get pressed: the model's licences, one click to accept */
        Model *M = &S.m[S.lic_ask - 1]; int j;
        snprintf(lab, sizeof lab, "Before getting %s (%.1f GB): its licence%s", M->name, gb(model_missing(S.lic_ask - 1)), M->nlic > 1 ? "s" : "");
        gyf_wrap(GOLD, lab);
        for (j = 0; j < M->nlic; j++) {
            gy_id_push(j); gy_row(2, (float[]){ 0, 56 });
            gyf_label(strstr(M->licn[j], "Non-Commercial") ? GOLD : BLUET, M->licn[j]); gy_tip(M->licu[j]);
            if (gyf_btn("Read", 0, 1)) ShellExecuteA(S.wnd, "open", M->licu[j], NULL, NULL, SW_SHOWNORMAL);
            gy_id_pop();
        }
        gy_row(2, (float[]){ 0, 0 });
        if (gyf_btn("Accept and get##left", 1, 1)) { int mm = S.lic_ask - 1; lic_accept(mm); start_get(mm); }
        if (gyf_btn("Not now", 0, 1)) S.lic_ask = 0;
        gy_row(0, NULL);
    }
    {   int nc = 0; for (i = 0; i < S.nm; i++) nc += !usable(i);
        if (nc) { snprintf(lab, sizeof lab, "%d more model%s need ComfyUI (set comfy = in voxup.ini to use them)", nc, nc > 1 ? "s" : ""); gyf_wrap(DIM, lab); } }
    {   int ready = 0, rec = -1, rec2 = -1; for (i = 0; i < S.nm; i++) { ready += S.m[i].ready;
            if (S.m[i].recommended == 1 && usable(i) && rec < 0) rec = i; if (S.m[i].recommended == 2 && usable(i) && rec2 < 0) rec2 = i; }
        if (!ready && rec >= 0 && !S.dl_busy && !S.lic_ask) {     /* nothing to draw with yet: one click */
            gyf_wrap(GOLD, "Get a model first: one click.");
            snprintf(lab, sizeof lab, "Get %s (%.1f GB)##rec", S.m[rec].name, gb(model_missing(rec)));
            gy_row_h(36); if (gyf_btn(lab, 1, 1)) start_get(rec); gy_row_h(0);
            if (rec2 >= 0) {      /* the light second offer */
                snprintf(lab, sizeof lab, "or the lighter %s (%.1f GB)##rec2", S.m[rec2].name, gb(model_missing(rec2)));
                if (gyf_btn(lab, 0, 1)) start_get(rec2); }
        }
    }
    for (i = 0; i < S.nm; i++) {
        Model *M = &S.m[i]; int dl = S.dl_busy && S.dl_model == i;
        if (!usable(i)) continue;                           /* only ComfyUI draws it, and there is no comfy =: folded away */
        if (!M->ready && !dl && !S.show_get) continue;      /* the ones still to get: folded (the row below) */
        gy_id_push(i); gy_row(3, (float[]){ 0, 96, 84 });
        gyf_label(!M->ready ? DIM : M->n ? BLUET : nk_rgb(215, 215, 220), M->name);
        gy_tip(M->note[0] ? M->note : M->name);
        if (M->ready) { if (busy) gy_disable_begin(); gy_number_i("##n", &M->n, 0, 20); if (busy) gy_disable_end(); }
        else gy_spacer();
        if (dl) { snprintf(lab, sizeof lab, "Stop %d%%##get", S.dl_total ? (int)(S.dl_done * 100 / S.dl_total) : 0); if (gyf_btn(lab, 0, !S.dl_stop)) InterlockedExchange(&S.dl_stop, 1); }
        else if (!M->ready) { snprintf(lab, sizeof lab, "Get %.1f GB##get", gb(model_missing(i))); if (gyf_btn(lab, 0, !S.dl_busy)) start_get(i); }
        else if (gyf_btn("Only", 0, !busy)) { int j; for (j = 0; j < S.nm; j++) S.m[j].n = 0; M->n = 20; }
        gy_id_pop();
    }
    gy_row(0, NULL);
    if (S.nget) {
        snprintf(lab, sizeof lab, S.show_get ? "Hide the models still to get##more" : "%d more models to get...##more", S.nget);
        if (gyf_btn(lab, 0, 1)) S.show_get = !S.show_get;
    }
    EnterCriticalSection(&S.cs);
    if (S.dl_busy || S.dl_msg[0]) snprintf(lab, sizeof lab, "%s", S.dl_msg); else lab[0] = 0;
    LeaveCriticalSection(&S.cs);
    if (lab[0]) gyf_wrap(S.dl_busy ? GOLD : BLUET, lab);
    if (S.need_token) {      /* a model behind a Hugging Face login: the token, shown as dots, kept by Windows */
        gy_row(2, (float[]){ 0, 76 });
        gy_field("##hftoken", S.tok, sizeof S.tok, GY_FIELD_PASSWORD, "your Hugging Face token");
        if (gyf_btn("Keep it", 1, S.tok[0] != 0)) { if (hf_token_save(S.tok)) { S.need_token = 0; dl_say("Token kept in Windows' Credential Manager: press Get again."); } SecureZeroMemory(S.tok, sizeof S.tok); gy_unfocus(); }
        gy_row(0, NULL);
    }
    if (S.dl_busy) gy_progress(S.dl_total ? (float)((double)S.dl_done / (double)S.dl_total) : 0.0f);
    if (gy_tree("Prompts ({d} = what it is)##prompts")) {
        if (S.nm) {
            static const char *names[MAXM]; static gy_textdoc doc; static unsigned sum; int pm = S.pmodel < S.nm ? S.pmodel : 0; Model *M;
            for (i = 0; i < S.nm; i++) names[i] = S.m[i].name;
            gyf_combo("##pmodel", names, S.nm, &pm); S.pmodel = pm; M = &S.m[pm];
            gyf_textbox("##prompt", &doc, &sum, M->prompt, (int)sizeof M->prompt, 200);
            if (gyf_btn("Back to its standard prompt", 0, !busy)) wrap(std_prompt(M->edit), M->prompt, sizeof M->prompt, 34);
            /* a model that repaints the item's picture: how much it may change; its LoRA's strength (0 = none) */
            /* locked while a round draws: the worker draws with them and round-R.txt says them (w1a item 5) */
            if (M->sdimage == 2) { gy_row(2, (float[]){ 0, 96 }); gy_text("How much may change %%"); if (busy) gy_disable_begin(); gy_spin_i("##strength", &M->strength, 5, 5, 100); if (busy) { gy_disable_end(); gy_tip("Locked while a round draws: its pictures are drawn and written down with the value it started with."); } gy_row(0, NULL); }
            if (M->has_lora) { gy_row(2, (float[]){ 0, 96 }); gy_text("Its LoRA %%"); if (busy) gy_disable_begin(); gy_spin_i("##lora", &M->lora_w, 5, 0, 200); if (busy) { gy_disable_end(); gy_tip("Locked while a round draws: its pictures are drawn and written down with the value it started with."); } gy_row(0, NULL); }
        }
        gy_tree_end();
    }
}

/* ---------------------------------------------------------------- middle: the round's pictures */
/* one picture of the round: 128 x 128, its model and seed under it; rank: its place by S's guess (0: none shown) */
static void gyf_cell(Round *R, int k, int rank, int *dbl, int *rclick) {
    static DWORD click_t; static int click_k = -1, click_round = -1;
    Shot *s = &R->s[k]; gy_rect b; char t[96]; int hov;
    gy_id_push(k); gy_spacer(); b = gy_last_rect(); hov = gy_hovered();
    if (s->st == ST_DONE && s->res && (!s->bm || s->bmgen != s->gen)) {
        int z; EnterCriticalSection(&S.cs); z = 128 / (s->rw > s->rh ? s->rw : s->rh); if (z < 1) z = 1;
        if (s->bm) DeleteObject(s->bm); s->bm = mkbmp(s->res, s->rw, s->rh, z, 0); s->bmgen = s->gen; LeaveCriticalSection(&S.cs);
    }
    if (s->hid) {         /* thrown out with N: an empty cell until Ctrl+Z */
        gy_canvas_rect((gy_rect){ b.x, b.y, 128, 128 }, GY_RGB(36, 38, 44), 0);
        gy_canvas_text((int)b.x + 8, (int)b.y + 54, "thrown out (Ctrl+Z)", GYC(DIM));
    }
    else if (s->st == ST_DONE && s->bm) {
        int z = 128 / (s->rw > s->rh ? s->rw : s->rh), iw, ih; if (z < 1) z = 1; iw = s->rw * z; ih = s->rh * z;
        gy_canvas_rect((gy_rect){ b.x, b.y, 128, 128 }, GY_RGB(64, 68, 77), 0);
        gyf_img(s->bm, b.x + (128 - iw) / 2, b.y + (128 - ih) / 2, (float)iw, (float)ih);
        if (S.bm_mini) {    /* the original, small, in the corner: always there to compare with */
            gy_canvas_rect((gy_rect){ b.x + 128 - 35, b.y + 1, 34, 34 }, GY_RGB(30, 32, 38), 0);
            gyf_img(S.bm_mini, b.x + 128 - 34, b.y + 2, 32, 32);
        }
    }
    else {
        const char *m = s->st == ST_WAIT ? "waiting" : s->st == ST_DRAW ? "drawing..." : s->st == ST_FAIL ? "failed (right-click: again)" : "stopped (right-click: draw)";
        gy_canvas_rect((gy_rect){ b.x, b.y, 128, 128 }, GY_RGB(40, 42, 50), 0);
        gyf_text_cut(b.x + 8, b.y + 54, 116, m, s->st == ST_DRAW ? GYC(GOLD) : GYC(DIM));
        if (s->st == ST_DRAW) {   /* its progress: the built-in engine's steps, else the time against the model's usual */
            LONG st = S.sd_step, sn = S.sd_steps; DWORD el = GetTickCount() - S.draw_t0, avg = S.avg_ms[s->model]; double fr = 0; char pt[48];
            if (sn > 0) { fr = (double)st / sn; snprintf(pt, sizeof pt, "step %ld of %ld", (long)st, (long)sn); }
            else if (avg) { fr = (double)el / avg; if (fr > 0.98) fr = 0.98; snprintf(pt, sizeof pt, "%lu s of about %lu", el / 1000, (avg + 500) / 1000); }
            else snprintf(pt, sizeof pt, "%lu s", el / 1000);
            gy_canvas_text((int)b.x + 8, (int)b.y + 76, pt, GYC(DIM));
            gy_canvas_rect((gy_rect){ b.x + 8, b.y + 100, 112, 8 }, GY_RGB(60, 64, 72), 0);
            gy_canvas_rect((gy_rect){ b.x + 8, b.y + 100, (float)(112 * fr), 8 }, GYC(BLUE2), 0);
        }
    }
    /* the model's name (cut with "..." when it is longer than the cell) and, under it, the seed whole */
    gyf_text_cut(b.x, b.y + 130, 126, S.m[s->model].name, GYC(MODEL_COL[s->model % 6]));
    snprintf(t, sizeof t, "seed %u", s->seed); gy_canvas_text((int)b.x, (int)b.y + 147, t, GYC(DIM));
    if (rank) {     /* its place by the guess, in the top left corner (S) */
        char rk[8]; snprintf(rk, sizeof rk, "%d", rank);
        gy_canvas_rect((gy_rect){ b.x + 1, b.y + 1, 24, 18 }, GY_RGB(30, 32, 38), 0);
        gy_canvas_text((int)b.x + 4, (int)b.y + 2, rk, GYC(BLUET));
    }
    if (S.sel == k) gy_canvas_box((gy_rect){ b.x - 3, b.y - 3, 134, 134 }, 0, GYC(BLUE2), 0, 3);
    if (s->st == ST_FAIL) gy_tip(s->err);
    else { snprintf(t, sizeof t, "%s, seed %u", S.m[s->model].name, s->seed); gy_tip(t); }
    if (gy_clicked(0) && s->st == ST_DONE && !s->hid) {     /* a click chooses; a second one soon after on the same picture keeps */
        DWORD now = GetTickCount();
        if (click_k == k && click_round == S.cur && now - click_t <= GetDoubleClickTime()) { *dbl = k; click_k = -1; }
        else { click_k = k; click_round = S.cur; click_t = now; }
        S.sel = k; if (S.tab == 1) S.tab = 0; gy_again();
    }
    if (gy_clicked(1) && !s->hid) *rclick = k;
    (void)hov;
    gy_id_pop();
}
static void gyf_grid(void) {
    char lab[700]; int i, busy = S.busy != 0, r, c, kdone = 0, dbl = -1, rclick = -1; Round *R = S.nr ? &S.r[S.cur] : NULL;
    /* Draw and Stop over the pictures, the status line under them: always in sight (the pictures scroll under them) */
    gy_row_h(32); gy_row(2, (float[]){ 0.66f, 0.34f });
    {   int ready = 0, rec = -1; static int lic_said; for (i = 0; i < S.nm; i++) { ready += S.m[i].ready; if (S.m[i].recommended == 1 && usable(i) && rec < 0) rec = i; }
        if (!S.lic_ask) lic_said = 0;
        if (!ready && S.lic_ask > 0 && S.lic_ask <= S.nm && !S.dl_busy) {   /* the licence asked: Accept right here */
            int mm = S.lic_ask - 1; char l2[160];
            snprintf(l2, sizeof l2, S.ing >= 360 ? "Accept the licence and get %s" : "Accept and get", S.m[mm].name); snprintf(lab, sizeof lab, "%s##draw", l2);
            if (lic_said != S.lic_ask) { lic_said = S.lic_ask; status("%s's licence is listed on the left (Read opens it). Accept and get starts the download.", S.m[mm].name); }
            if (gyf_btn(lab, 1, 1)) { lic_accept(mm); start_get(mm); }
        } else if (!ready && (rec >= 0 || S.dl_busy)) {    /* no model yet: Get where Draw is, one click */
            if (S.dl_busy) snprintf(lab, sizeof lab, "Getting a model...##draw");
            else { char l2[160]; snprintf(l2, sizeof l2, S.ing >= 360 ? "Get %s first (%.1f GB)" : "Get a model", S.m[rec].name, gb(model_missing(rec))); snprintf(lab, sizeof lab, "%s##draw", l2); }
            if (gyf_btn(lab, 1, !S.dl_busy && !S.lic_ask)) { if (S.fold[0]) fold_set(0, 0); start_get(rec); }
        } else {
            if (S.ing >= 360) snprintf(lab, sizeof lab, S.nr ? "New %d seeds  (Space)##draw" : "Draw %d  (Space)##draw", round_size());
            else snprintf(lab, sizeof lab, S.nr ? "New %d##draw" : "Draw %d##draw", round_size());
            if (gyf_btn(lab, 1, !busy && round_size() > 0 && round_size() <= MAXSHOT)) start_round();
        }
    }
    if (gyf_btn(S.stop && busy ? "Stopping...##stop" : S.ing >= 360 ? "Stop  (Esc)##stop" : "Stop##stop", 0, busy && !S.stop)) {
        InterlockedExchange(&S.stop, 1); status("Stopping after this picture..."); S.qrun = 0;
#if SD_BUILT
        if (SDX_DRAWING && SDX) sd_cancel_generation(SDX, SD_CANCEL_ALL);     /* the built-in engine stops at once */
#endif
    }
    gy_row_h(0); gy_row(0, NULL);
    EnterCriticalSection(&S.cs); snprintf(lab, sizeof lab, "%.400s%s", S.status, S.sdstep); LeaveCriticalSection(&S.cs); gyf_wrap(GOLD, lab);
    {   static unsigned prob_h;     /* the hash of the whole logged line shown */
        if (vlog_problems() != S.prob_seen) {
            unsigned hsh = 5381; const char *ch; int g, gone = 0; S.prob_seen = vlog_problems();
            for (ch = vlog_last(); *ch; ch++) hsh = hsh * 33 + (unsigned char)*ch;
            for (g = 0; g < S.nprob_gone; g++) gone |= S.prob_gone[g] == hsh;
            if (!gone) { snprintf(S.problem, sizeof S.problem, "%s", vlog_last()); prob_h = hsh; }      /* one clicked away is not shown again */
        }
        if (S.problem[0]) {     /* every WARN/ERR reaches the user: the last one, its path and reason, until clicked */
            char pl[460];
            snprintf(pl, sizeof pl, "Problem: %.400s  (click to clear; all in voxup.log)", S.problem);
            if (gyf_wrap(GOLD, pl)) {
                gy_rect pb = gy_last_rect();
                if (S.nprob_gone == 32) { memmove(S.prob_gone, S.prob_gone + 1, sizeof S.prob_gone[0] * 31); S.nprob_gone--; }   /* the oldest goes */
                S.prob_gone[S.nprob_gone++] = prob_h;
                S.problem[0] = 0; S.prob_gap = pb.h; gy_again();      /* its room stays while the mouse is on it */
            }
            else gy_tip(S.problem);
        } else if (S.prob_gap > 0) {    /* cleared: nothing moves up under the mouse until it leaves that place */
            gy_row_h((int)(S.prob_gap + 0.5f)); gy_spacer(); gy_row_h(0);
            if (!gy_hovered()) { S.prob_gap = 0; gy_again(); }
        }
    }
    {   /* Back, Next, the round; the colours beside them when the grid is wide, else under them */
        int wide = S.ing >= 720;
        if (S.ing >= 360) gy_row(wide ? 5 : 3, (float[]){ 80, 80, 0, 170, 170 }); else gy_row(2, (float[]){ 0, 0 });
        if (gyf_btn("< Back", 0, S.cur > 0)) { S.cur--; S.sel = -1; kick_reshape(); }
        if (gyf_btn("Next >", 0, S.cur < S.nr - 1)) { S.cur++; S.sel = -1; kick_reshape(); }
        if (R) { int stale = 0, left = 0;     /* left: drawn, neither thrown out (N) nor kept: what a fast cull still has to look at */
                 for (i = 0; i < R->n; i++) { kdone += R->s[i].st == ST_DONE; stale += R->s[i].st == ST_DONE && R->s[i].gen != S.optgen; left += R->s[i].st == ST_DONE && !R->s[i].hid && !shot_kept(S.cur, &R->s[i]); }
                 if (stale) snprintf(lab, sizeof lab, "Round %d of %d: %d left, remaking %d...", S.cur + 1, S.nr, left, stale);
                 else snprintf(lab, sizeof lab, "Round %d of %d: %d drawn, %d left", S.cur + 1, S.nr, kdone, left); }
        else { int rd = 0; for (i = 0; i < S.nm; i++) rd += S.m[i].ready; snprintf(lab, sizeof lab, rd ? "No pictures yet: press Draw" : "No model yet: Get one above"); }
        if (S.ing < 360) gy_row(0, NULL);
        gyf_label(GOLD, lab); snprintf(ROUND_HEAD, sizeof ROUND_HEAD, "%s", lab);
        {   char tt[760]; snprintf(tt, sizeof tt, R ? "%s (left: not thrown out, not kept)" : "%s", lab); gy_tip(tt); }
        /* the sprites in the original's colours (clamped) or the model's own; Keep takes the one shown */
        if (!wide) { if (S.ing >= 300) gy_row(2, (float[]){ 0, 0 }); else gy_row(0, NULL); }
        if (gyf_chip("Original's colours", S.opt.colours == C_ORIGINAL, 1)) S.opt.colours = C_ORIGINAL;
        gy_tip("The sprites in the original's colours (O)");
        if (gyf_chip("Model's colours", S.opt.colours == C_OWN, 1)) S.opt.colours = C_OWN;
        gy_tip("The sprites in the model's own colours (M)");
        gy_row(0, NULL);
    }
    if (S.fold[1]) {   /* the right side folded: Keep (else only there) over the pictures too */
        Shot *ks = S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n ? &S.r[S.cur].s[S.sel] : NULL;
        if (gyf_btn(ks && ks->st == ST_DONE ? "Keep this one (Enter)##keep-grid" : "Keep (click a picture first)##keep-grid", 1, ks && ks->st == ST_DONE)) keep_next();
    }
    if (S.np) {      /* the presets: one click each (F1, F2, ...), the one in use ticked; a narrow grid: one list */
        int now = preset_now(), p;
        if (S.ing < 360) {
            static const char *names[17]; int idx[17], n = 0, sel = 0, was;
            names[n] = "(own settings)"; idx[n++] = -1;
            for (p = 0; p < S.np; p++) if (!S.phid[p]) { if (p == now) sel = n; names[n] = S.pname[p]; idx[n++] = p; }
            was = sel;
            gy_row(2, (float[]){ 50, 0 }); gyf_label(DIM, "Preset");
            if (gyf_combo("##preset", names, n, &sel) && sel != was && idx[sel] >= 0) { preset_apply_to(&S.opt, idx[sel]); status("Preset: %s", S.pname[idx[sel]]); }
            gy_row(0, NULL);
        } else {
            int per = (S.ing - 50) / 100, shown = 0; float w[13] = { 50 };     /* as many to a row as fit */
            if (per < 1) per = 1; if (per > 12) per = 12;
            for (p = 0; p < S.np; p++) {
                char t[80], h[480];
                if (S.phid[p]) continue;
                if (shown++ % per == 0) { gy_row(per + 1, w); gyf_label(DIM, shown > 1 ? "" : "Preset"); }
                snprintf(t, sizeof t, "%s##preset%d", S.pname[p], p);
                if (gyf_chip(t, p == now, 1)) { preset_apply_to(&S.opt, p); status("Preset: %s", S.pname[p]); }
                snprintf(h, sizeof h, "F%d. %s", p + 1, S.pset[p][0] ? S.pset[p] : "the standard settings"); gy_tip(h);
            }
            gy_row(0, NULL);
        }
    }
    gyf_label(DIM, S.keys_open ? "- Keys (click to fold)" : S.ing >= 420 ? "+ Keys: Space draws, Enter keeps, Esc stops (click for all)" : "+ Keys (click)");
    if (gy_clicked(0)) { S.keys_open = !S.keys_open; gy_again(); }
    if (S.keys_open) {
        static unsigned said; unsigned hsh = 5381; const char *ch;
        char kl[1200]; key_list(kl, sizeof kl);     /* made from the key table hotkey() uses (pick/actions.c) */
        for (ch = kl; *ch; ch++) hsh = hsh * 33 + (unsigned char)*ch;
        if (hsh != said) { said = hsh; vlog(VLOG_INFO, "keys", "GUICy face: key list shown: %s", kl); }
        gyf_wrap(DIM, "Mouse: click looks at a picture   double-click keeps it   right-click draws that one again");
        gyf_wrap(DIM, kl);
        gyf_wrap(DIM, "Ctrl + / Ctrl - / Ctrl 0: bigger, smaller, standard size");
    }
    {   int ord[MAXSHOT], rank[MAXSHOT], sorted = S.sorted && !S.x_sort_off && R;     /* S: the cells in best-guess order */
    if (R) shown_order(ord, rank);
    if (sorted) {
        gyf_label(BLUET, S.ing >= 420 ? "sorted by guess (S): the best guess first, S again: drawn order" : "sorted by guess (S)");
        gy_tip("The number in a picture's corner: its place by the guess. The guess comes from Compare's numbers (shape fit, colour distance, lone pixels); it is only a guess. S again: the drawn order.");
    }
    gy_scroll_begin("shots", 0);
    {   /* the grid's columns: as many 128-pixel pictures as fit beside each other */
        float w[10]; gy_rect a = gy_avail(); int per = ((int)a.w - 14 + 6) / 134;
        if (per < 1) per = 1; if (per > 10) per = 10;
        S.per = per;
        for (i = 0; i < 10; i++) w[i] = 128;
        for (r = 0; R && r * S.per < R->n; r++) {
            gy_row_h(128 + 36 + 6); gy_row(S.per, w);
            for (c = 0; c < S.per; c++) {
                int k = r * S.per + c;
                if (k >= R->n) { gy_spacer(); continue; }
                k = ord[k];     /* the shot this cell shows (the drawn order without S) */
                gyf_cell(R, k, sorted ? rank[k] : 0, &dbl, &rclick);
            }
        }
        gy_row_h(0); gy_row(0, NULL);
    }
    gy_scroll_end();
    }
    if (rclick >= 0) { redraw_one(rclick); gy_again(); }
    else if (dbl >= 0) { S.sel = dbl; keep_next(); gy_again(); }
}

/* ---------------------------------------------------------------- right: the chosen one, and Keep */
/* P's pins (Settings > Extras), as pins_strip draws them for the Nuklear face: the item's pinned shots at the game's
   size, a click chooses one again (its round shown), a right-click takes one off; a pin whose drawing was thrown out or
   whose file is gone: grey, "gone" */
static void gyf_pins(void) {
    int i, j, per = (S.inr + 4) / 42, at = pin_of_sel(), click = -1, drop = -1; float w[8];
    if (per < 1) per = 1; if (per > 8) per = 8;
    for (j = 0; j < per; j++) w[j] = 38;
    gyf_label(GOLD, "Pins (P): click one to choose it again");
    for (i = 0; i < S.npin; i++) {
        struct Pin *p = &S.pin[i]; int gone = pin_gone(p); gy_rect b; char tt[160];
        if (i % per == 0) { gy_row_h(38); gy_row(per, w); }
        gy_id_push(i); gy_spacer(); b = gy_last_rect();
        gy_canvas_rect((gy_rect){ b.x, b.y, 38, 38 }, GY_RGB(36, 38, 44), 0);
        if (gone ? p->grey : p->bm) gyf_img(gone ? p->grey : p->bm, b.x + 3, b.y + 3, 32, 32);
        if (gone) { gy_canvas_rect((gy_rect){ b.x + 1, b.y + 22, 36, 15 }, GY_RGB(36, 38, 44), 0); gy_canvas_text((int)b.x + 4, (int)b.y + 22, "gone", GYC(DIM)); }
        if (i == at) gy_canvas_box((gy_rect){ b.x, b.y, 38, 38 }, 0, GYC(BLUE2), 0, 2);
        snprintf(tt, sizeof tt, gone ? "Gone: round %d, %s seed %u (thrown out or its file deleted). Right-click: take it off." : "Round %d, %s seed %u. Click: choose it again. Right-click (or P on it): take it off.", p->round + 1, p->mid, p->seed);
        gy_tip(tt);
        if (gy_clicked(0)) click = i;
        if (gy_clicked(1)) drop = i;
        gy_id_pop();
    }
    for (j = S.npin % per; S.npin % per && j < per; j++) gy_spacer();      /* the last row filled up */
    gy_row_h(0); gy_row(0, NULL);
    if (drop >= 0) { pin_drop(drop); status("Pin %d taken off (%d pinned).", drop + 1, S.npin); gy_again(); }
    else if (click >= 0) { pin_choose(click); gy_again(); }
}
static void gyf_undo_row(int busy) { char ub[64], l[80]; if (!(S.nundo || S.nsundo || S.ncull)) return; snprintf(l, sizeof l, "%s##undo", undo_what(ub, sizeof ub)); if (gyf_btn(l, 0, !busy)) undo_any(); }
static void gyf_right(void) {
    char lab[700]; int busy = S.busy != 0; Shot *s = S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n ? &S.r[S.cur].s[S.sel] : NULL;
    {   float w[4] = { 0, 0, 0, 26 }; w[S.tab] = 0.36f;      /* the chosen tab a little wider: its tick fits */
        gy_row(4, w); }
    if (gyf_chip("Chosen (1)", S.tab == 0, 1)) S.tab = 0;
    if (gyf_chip("Settings (2)", S.tab == 1, 1)) S.tab = 1;
    if (gyf_chip("Compare (3)", S.tab == 2, 1)) S.tab = 2;
    if (gyf_btn(">##fold-r", 0, 1)) fold_set(1, 1);
    gy_tip("Fold this panel to a strip (Ctrl+])");
    gy_row(0, NULL);
    if (S.tab == 1) { gy_scroll_begin("settings", 0); gyf_settings(); gy_scroll_end(); return; }
    if (S.tab == 2) { gy_scroll_begin("compare", 0); gyf_compare(s); gy_scroll_end(); return; }
    if (S.npin && !S.x_pins_off) { gyf_pins(); s = S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n ? &S.r[S.cur].s[S.sel] : NULL; }     /* P: one click each */
    if (s && s->st == ST_DONE) {
        gy_row_h(40); if (gyf_btn("Keep this one (Enter)", 1, 1)) keep_next(); gy_row_h(0);      /* first, so it is in sight at any window size */
        gy_scroll_begin("chosen", 0);
        s = S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n ? &S.r[S.cur].s[S.sel] : NULL;      /* Keep may have gone on to the next item */
        if (s && s->st == ST_DONE) {
            preview(S.cur, S.sel);
            snprintf(lab, sizeof lab, "%s seed %u", S.m[s->model].name, s->seed); gyf_label(GOLD, lab);
            {   /* while B is held the original takes the sprite's place at the same size, and the sprite the original's
                   (a blink: the fastest check of pose and colour) */
                int bl = S.blink && S.pv_orig && S.pv_small; static int was_bl;
                if (bl != was_bl) { vlog(VLOG_INFO, "blink", bl ? "B held: the original in the chosen sprite's place, the sprite in the original's" : "B let go: back in place"); was_bl = bl; }
                if (bl) gyf_label(GOLD, "B held: the original, at the same size");
                else { snprintf(lab, sizeof lab, "As it will be in the game (%d x %d)", s->rw, s->rh); gyf_label(DIM, lab); }
                gyf_img_row(bl ? S.pv_orig : S.pv_small, S.pv_w ? S.pv_w : 192, S.pv_h ? S.pv_h : 192);
                gy_tip("Hold B: the original takes this place at the same size (to check pose and colours).");
            }
            {   int was = S.show_flags;      /* its own row, off by default; a look only, the sprite is not changed */
                gyf_scheck("Mark lone pixels and uneven steps", &S.show_flags);
                if (was != S.show_flags) { S.pv_for = -1; settings(1); }
                if (S.show_flags) { snprintf(lab, sizeof lab, S.pv_nflags ? "%d marked in gold (to look at; nothing is changed)" : "nothing to mark", S.pv_nflags); gyf_label(DIM, lab); } }
            {   /* what the model was given: the original, or the upright picture */
                int up = s->src == FROM_UP && S.pv_up, bl = S.blink && S.pv_orig && S.pv_small;
                gyf_label(bl ? GOLD : DIM, bl ? "B held: the chosen sprite" : up ? "The upright picture it was given" : "The original");
                if (bl) { gy_rect r = gyf_img_row(NULL, 192, 192); gyf_img(S.pv_small, r.x, r.y, (float)(S.pv_w ? S.pv_w : 192), (float)(S.pv_h ? S.pv_h : 192)); }
                else gyf_img_row(up ? S.pv_up : S.pv_orig, 192, 192);
            }
            gyf_label(DIM, "The model's drawing");
            gyf_img_row(S.pv_draw, 192, 192);
        }
        gyf_undo_row(busy);     /* this session only */
        gyf_scheck("After Keep: the next new item", &S.auto_next);
        { int was = S.keep_indexed; gyf_scheck("Keep writes an indexed PNG (8-bit, a palette)", &S.keep_indexed); if (was != S.keep_indexed) settings(1); }
        gy_scroll_end();
    } else {
        gy_scroll_begin("chosen", 0);
        gyf_label(DIM, "Click a picture to choose it (or the arrow keys).");
        gyf_undo_row(busy);
        gyf_scheck("After Keep: the next new item", &S.auto_next);
        { int was = S.keep_indexed; gyf_scheck("Keep writes an indexed PNG (8-bit, a palette)", &S.keep_indexed); if (was != S.keep_indexed) settings(1); }
        gyf_label(DIM, "The original");
        gyf_img_row(S.pv_orig, 192, 192);
        gy_scroll_end();
    }
}

/* ---------------------------------------------------------------- the three panels and the lines between them: drag
   one to make the panels beside it wider or narrower, double-click it for the standard widths; the widths are the
   same pick.ini split= the Nuklear face keeps, and a folded side is a narrow strip that cannot be dragged */
/* a divider's tooltip: GUICy gives a tip only to a widget, so the place between two panes is checked against the
   mouse here and the tip drawn the way GUICy draws its own (after half a second, beside the mouse) */
static void gyf_divider_tip(const gy_rect *pane) {
    static DWORD since; static int was = -1; POINT p; float sc = gy_scale(), mx, my; int k, on = -1;
    if (GetCursorPos(&p) && ScreenToClient(S.wnd, &p) && sc > 0) {
        mx = p.x / sc; my = p.y / sc;
        for (k = 0; k < 2; k++) {
            float x0 = pane[k].x + pane[k].w, x1 = pane[k + 1].x;
            if (mx >= x0 - 1 && mx <= x1 + 1 && my >= pane[k + 1].y && my < pane[k + 1].y + pane[k + 1].h) on = k;
        }
    }
    if (on != was) { was = on; since = GetTickCount(); }
    if (on < 0 || GetKeyState(VK_LBUTTON) < 0) return;      /* not while a divider is dragged */
    if (GetTickCount() - since < 500) { gy_animate((int)(500 - (GetTickCount() - since))); return; }
    {   const char *t = S.fold[on] ? "Click its strip: open the folded panel" : "Drag: wider or narrower. Double-click: the standard width. Ctrl+[ / Ctrl+]: fold the left / right panel.";
        const gy_theme *T = gy_theme_get(); float w = gy_text_width(t) + 12, h = gy_line_height() + 8, x = mx + 14, y = my + 18, W = gy_width() / sc;
        if (x + w > W - 4) x = W - 4 - w; if (x < 2) x = 2;
        gy_canvas_box((gy_rect){ x, y, w, h }, T->tip, T->border, 3, 1);
        gy_canvas_text((int)x + 6, (int)y + 4, t, T->text);
    }
}
static void gyf_main(void) {
    static int pend; float sz[3]; gy_item pn[3]; char id[16]; gy_rect a, pane[3]; int w0, w1;
    sz[0] = S.fold[0] ? STRIP_W : (float)S.want[0]; sz[1] = 0; sz[2] = S.fold[1] ? STRIP_W : (float)S.want[1];
    pn[0] = S.fold[0] ? GY_ITEM_ALL(GY_PX, STRIP_W, STRIP_W, STRIP_W, 0, GY_ITEM_LOCK, 0) : GY_ITEM_MM(GY_PX, LEFT_DEF, LEFT_MIN, 0);
    pn[1] = GY_ITEM_MM(GY_STRETCH, 1, GRID_MIN, 0);
    pn[2] = S.fold[1] ? GY_ITEM_ALL(GY_PX, STRIP_W, STRIP_W, STRIP_W, 0, GY_ITEM_LOCK, 0) : GY_ITEM_MM(GY_PX, RIGHT_DEF, RIGHT_MIN, 0);
    snprintf(id, sizeof id, "panels%d%d", S.fold[0], S.fold[1]);
    gy_splitn(id, GY_H, 3, sz, pn);
    if ((!S.fold[0] && sz[0] == 0) || (!S.fold[1] && sz[2] == 0)) status("Panel put back to its standard width.");   /* a double-click on a divider */
    a = pane[0] = gy_avail(); S.split[0] = (int)(a.w + 0.5f); S.inl = (int)a.w - 14;
    if (S.fold[0]) gyf_strip(0); else { gy_scroll_begin("item", 0); gyf_left(); gy_scroll_end(); }
    gy_pane_next();
    a = pane[1] = gy_avail(); S.ing = (int)a.w - 14;
    gyf_grid();
    gy_pane_next();
    a = pane[2] = gy_avail(); S.split[1] = (int)(a.w + 0.5f); S.inr = (int)a.w - 14;
    if (S.fold[1]) gyf_strip(1); else gyf_right();
    gy_split_end();
    gyf_divider_tip(pane);
    w0 = S.fold[0] ? S.want[0] : sz[0] <= 0 ? LEFT_DEF : (int)(sz[0] + 0.5f); w1 = S.fold[1] ? S.want[1] : sz[2] <= 0 ? RIGHT_DEF : (int)(sz[2] + 0.5f);
    if (w0 != S.want[0] || w1 != S.want[1]) { S.want[0] = w0; S.want[1] = w1; pend = 1; }      /* a divider moved */
    else if (pend) { pend = 0; settings(1); }                                                  /* and came to rest: kept in pick.ini */
}
static void gyf_empty(void) {   /* no sprites yet: one thing to do, said plainly */
    int i, ready = 0; char lab[200]; float W = gy_width() / gy_scale(), H = gy_height() / gy_scale(), bw = W < 640 ? W - 40 : 600, side = (W - bw) / 2, w[3];
    for (i = 0; i < S.nm; i++) ready += S.m[i].ready;
    w[0] = side > 2 ? side : 2; w[1] = bw; w[2] = 0;
    gy_row_h((int)(H / 2 - 150 > 8 ? H / 2 - 150 : 8)); gy_spacer(); gy_row_h(0);
    gy_row(3, w); gy_spacer(); gyf_label(GOLD, "voxup: the models draw your sprites anew, you keep the best"); gy_spacer();
    gy_spacer(); gy_text_wrap("First, the folder with your sprites: pictures of 16 x 16 named 000.png, 001.png, 002.png ..."); gy_spacer();
    gy_row_h(44); gy_row(3, w); gy_spacer(); if (gyf_btn("Choose the sprites folder", 1, 1)) choose_sprites(); gy_spacer(); gy_row_h(0);
    gy_row(3, w);
    if (S.empty_msg[0]) { gy_spacer(); gyf_wrap(GOLD, S.empty_msg); gy_spacer(); }
    snprintf(lab, sizeof lab, "%d models known, %d ready to draw%s", S.nm, ready, ready ? "" : " (Get one in the window once the sprites are in)");
    gy_spacer(); gyf_wrap(DIM, lab); gy_spacer();
    gy_row(0, NULL);
}

/* ---------------------------------------------------------------- the kept-set page (V), as pick/overview.c draws it
   for the Nuklear face. GUICy holds 255 pictures at most (gyf_pic keeps 220), so each cell's four pictures (the
   original and the kept one, at 1x and 2x) are put together into ONE bitmap the first time the cell is in sight, and
   only the cells in sight are drawn: a set of hundreds never pushes the pictures out of GUICy's store every frame. */
static void gyf_ov_put(HDC dd, HDC sd, HBITMAP b, float x, float y, float w, float h, float u) {   /* b at x, y (DIPs) w x h */
    BITMAP bm; HGDIOBJ o;
    if (!b || !GetObjectA(b, sizeof bm, &bm)) return;
    o = SelectObject(sd, b);
    StretchBlt(dd, (int)(x * u + 0.5f), (int)(y * u + 0.5f), (int)(w * u + 0.5f), (int)(h * u + 0.5f), sd, 0, 0, bm.bmWidth, bm.bmHeight, SRCCOPY);
    SelectObject(sd, o);
}
/* the strip of a cell's pictures, w x h DIPs, standing on its bottom line: [original 1x][kept 1x]  [original 2x][kept 2x] */
static HBITMAP gyf_ov_strip(const OvCell *c, int gap, float w, float h) {
    float u = S.ui > 0 ? S.ui : 1.0f, x; BITMAPINFO bi; void *bits; HBITMAP b; HDC dd, sd; HGDIOBJ od; HBRUSH br; RECT r;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = (LONG)(w * u + 0.5f); bi.bmiHeader.biHeight = -(LONG)(h * u + 0.5f);
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    if (!(b = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0))) return NULL;
    gyf_forget(b);
    dd = CreateCompatibleDC(NULL); sd = CreateCompatibleDC(NULL); od = SelectObject(dd, b);
    SetStretchBltMode(dd, COLORONCOLOR);
    r.left = r.top = 0; r.right = bi.bmiHeader.biWidth; r.bottom = -bi.bmiHeader.biHeight;
    br = CreateSolidBrush(RGB(40, 42, 50)); FillRect(dd, &r, br); DeleteObject(br);     /* the cell's ground */
    x = 0;
    gyf_ov_put(dd, sd, c->o1, x, h - 16, 16, 16, u); x += 16 + gap;
    gyf_ov_put(dd, sd, c->k1, x, h - c->kh, (float)c->kw, (float)c->kh, u); x += OV.kmw + 16;
    gyf_ov_put(dd, sd, c->o2, x, h - 32, 32, 32, u); x += 32 + gap;
    gyf_ov_put(dd, sd, c->k2, x, h - 2 * c->kh, (float)(2 * c->kw), (float)(2 * c->kh), u);
    GdiFlush();
    SelectObject(dd, od); DeleteDC(dd); DeleteDC(sd);
    return b;
}
static void gyf_overview(void) {
    char lab[300]; int i, gap = 6, per, cw, chh; float sw, sh; gy_rect view, b;
    gy_row_h(30); gy_row(2, (float[]){ 0, 130 });
    snprintf(lab, sizeof lab, "Kept set (%s): %d kept", INBOX_ON ? "the inbox" : "the game's", OV.n);
    gyf_label(GOLD, lab);
    if (gyf_btn("Close (Esc)", 1, 1)) { ov_close(); gy_row_h(0); gy_row(0, NULL); return; }
    gy_row_h(0); gy_row(0, NULL);
    gyf_wrap(DIM, "Each: the original, then the kept one, at 1x and at 2x. Only to look at: nothing here changes a file.");
    if (OV.gone || OV.big) {
        snprintf(lab, sizeof lab, "%d marked kept but without a picture; %d bigger than %d x %d left out.", OV.gone, OV.big, OV_KMAX, OV_KMAX);
        gyf_wrap(DIM, lab); }
    if (OV.marked) {
        snprintf(lab, sizeof lab, "%d framed in gold by the set check: hover one for why. A mark only: nothing is hidden or changed.", OV.marked);
        gyf_wrap(GOLD, lab); }
    else if (OV.n) gyf_wrap(DIM, "The set check marks nothing: every kept sprite keeps the set's rules.");
    /* a cell: the name, then [original 1x][kept 1x] | [original 2x][kept 2x], the pictures on one base line */
    cw = 8 + 16 + gap + OV.kmw + 16 + 32 + gap + 2 * OV.kmw + 8; if (cw < 150) cw = 150;
    sh = (float)(2 * OV.kmh > 32 ? 2 * OV.kmh : 32); sw = (float)(16 + gap + OV.kmw + 16 + 32 + gap + 2 * OV.kmw);
    chh = 22 + (int)sh + 22;
    view = gy_avail();          /* the scroll region takes the rest: a cell outside it is not drawn */
    gy_scroll_begin("ovgrid", 0);
    {   float w[64]; gy_rect a = gy_avail();
        per = ((int)a.w - 14 + 4) / (cw + 4); if (per < 1) per = 1; if (per > 64) per = 64;
        for (i = 0; i < per; i++) w[i] = (float)cw;
        if (!OV.n) gyf_label(DIM, "Nothing kept in this set yet.");
        for (i = 0; i < OV.n; i++) {
            OvCell *c = &OV.c[i]; float base;
            if (i % per == 0) { gy_row_h(chh); gy_row(per, w); }
            gy_id_push(i); gy_spacer(); b = gy_last_rect();
            if (b.y + b.h >= view.y && b.y <= view.y + view.h) {      /* in sight */
                gy_canvas_rect(b, GY_RGB(40, 42, 50), 0);
                snprintf(lab, sizeof lab, "%03d %s", c->item, S.name[c->item]); gyf_text_cut(b.x + 5, b.y + 3, (float)(cw - 10), lab, GYC(DIM));
                if (!c->gy) c->gy = gyf_ov_strip(c, gap, sw, sh);
                base = b.y + 22 + sh;       /* the pictures stand on this line */
                if (c->gy) gyf_img(c->gy, b.x + 8, base - sh, sw, sh);
                gy_canvas_text((int)b.x + 8, (int)(base + 3), "1x", GYC(DIM));
                gy_canvas_text((int)(b.x + 8 + 16 + gap + OV.kmw + 16), (int)(base + 3), "2x", GYC(DIM));
                if (c->bad) gy_canvas_box((gy_rect){ b.x + 1, b.y + 1, b.w - 2, b.h - 2 }, 0, GYC(GOLD), 0, 2);     /* the set check's mark */
                if (c->bad) snprintf(lab, sizeof lab, "%03d: %s", c->item, c->why);
                else snprintf(lab, sizeof lab, "%03d %s: the original, then the kept one (%d x %d); 1x, then 2x", c->item, S.name[c->item], c->kw, c->kh);
                gy_tip(lab);
            }
            gy_id_pop();
        }
        gy_row_h(0); gy_row(0, NULL);
    }
    gy_scroll_end();
}

/* ---------------------------------------------------------------- the triage sheet (T), as pick/triage.c draws it for
   the Nuklear face: the rows, keys and pictures are triage.c's (tr_view, tr_key, tr_pics); only the drawing is here.
   A row's pictures (the original, the kept one, the best guesses) are joined into ONE bitmap the first time the row is
   on screen and its own bitmaps given back, so a row holds one picture and GUICy's store never fills (as for V). */
#define TR_GX 200      /* the pictures start this far into the row */
#define TR_GW (170 + (TR_C - 1) * 76 + 64)
static void gyf_tr_join(TrRow *r) {
    float u = S.ui > 0 ? S.ui : 1.0f; BITMAPINFO bi; void *bits; HBITMAP b; HDC dd, sd; HGDIOBJ od; HBRUSH br; RECT rc; int j;
    if (r->gy || !r->pics) return;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = (LONG)(TR_GW * u + 0.5f); bi.bmiHeader.biHeight = -(LONG)(64 * u + 0.5f);
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    if (!(b = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0))) return;
    gyf_forget(b);
    dd = CreateCompatibleDC(NULL); sd = CreateCompatibleDC(NULL); od = SelectObject(dd, b);
    SetStretchBltMode(dd, COLORONCOLOR);
    rc.left = rc.top = 0; rc.right = bi.bmiHeader.biWidth; rc.bottom = -bi.bmiHeader.biHeight;
    br = CreateSolidBrush(RGB(40, 42, 50)); FillRect(dd, &rc, br); DeleteObject(br);     /* the row's ground */
    gyf_ov_put(dd, sd, r->bo, 0, 0, 64, 64, u);
    if (r->bk) gyf_ov_put(dd, sd, r->bk, 80 + (64 - r->kw) / 2.0f, (float)(64 - r->kh), (float)r->kw, (float)r->kh, u);
    for (j = 0; j < r->ncand; j++) gyf_ov_put(dd, sd, r->bc[j], 170 + j * 76.0f, 0, 64, 64, u);
    GdiFlush();
    SelectObject(dd, od); DeleteDC(dd); DeleteDC(sd);
    if (r->bo) { DeleteObject(r->bo); TR_BMS--; } if (r->bk) { DeleteObject(r->bk); TR_BMS--; }      /* in the joined one now */
    for (j = 0; j < TR_C; j++) if (r->bc[j]) { DeleteObject(r->bc[j]); TR_BMS--; }
    r->bo = r->bk = NULL; memset(r->bc, 0, sizeof r->bc);
    r->gy = b; TR_BMS++;
}
static void gyf_triage(void) {
    char lab[700], tag[96]; int i, j, end, hit_row = -1, hit_col = -1; float lh = gy_line_height(), ah; gy_rect a, b; gy_drag d;
    gy_row_h(30); gy_row(2, (float[]){ 0, 130 });
    snprintf(lab, sizeof lab, "Triage (%s): %d item%s%s%s%s", INBOX_ON ? "the inbox" : "the game's set", TR.n, TR.n == 1 ? "" : "s", S.find[0] ? " that fit \"" : "", S.find, S.find[0] ? "\"" : "");
    gyf_label(GOLD, lab);
    if (gyf_btn("Close (Esc)", 1, 1)) { tr_close(); gy_row_h(0); gy_row(0, NULL); return; }
    gy_row_h(0); gy_row(0, NULL);
    gyf_wrap(DIM, "Up / Down: item   Left / Right: picture   Enter: keep it (Ctrl+Z undoes)   Q: queue the item   Esc or T: close. Best guesses: the newest round's best 4 by S's guess.");
    a = gy_avail(); ah = a.h - lh - 14; if (ah < TR_ROWH) ah = TR_ROWH;
    end = tr_view((int)(ah + 4) / (TR_ROWH + 4));
    memset(&d, 0, sizeof d);
    gy_drag_area("triage", 0, ah, &d); b = gy_last_rect();      /* the rows: drawn here; the mouse and the wheel read here */
    for (i = TR.top; i < end; i++) {
        TrRow *r = &TR.r[i]; gy_rect rb = { b.x, b.y + (i - TR.top) * (float)(TR_ROWH + 4), b.w, TR_ROWH }; float x0 = rb.x + TR_GX, py = rb.y + 22; int sel = i == TR.row;
        tr_pics(r); gyf_tr_join(r);
        gy_canvas_rect(rb, GY_RGB(40, 42, 50), 0);
        if (sel) gy_canvas_box((gy_rect){ rb.x + 1, rb.y + 1, rb.w - 2, rb.h - 2 }, 0, GYC(BLUE2), 0, 1);
        snprintf(lab, sizeof lab, "%03d %s", r->item, S.name[r->item]); gyf_text_cut(rb.x + 8, rb.y + 8, 180, lab, GY_RGB(215, 215, 220));
        snprintf(tag, sizeof tag, "%s%s", S.kept[r->item] ? "kept" : "new", queued(r->item) ? ", queued" : "");
        gy_canvas_text((int)rb.x + 8, (int)rb.y + 30, tag, queued(r->item) ? GYC(BLUET) : S.kept[r->item] ? GYC(GOLD) : GYC(DIM));
        if (r->nround) snprintf(tag, sizeof tag, "%d round%s", r->nround, r->nround == 1 ? "" : "s"); else snprintf(tag, sizeof tag, "no rounds yet");
        gy_canvas_text((int)rb.x + 8, (int)rb.y + 52, tag, GYC(DIM));
        gy_canvas_text((int)x0, (int)rb.y + 3, "original", GYC(DIM));
        gy_canvas_text((int)x0 + 80, (int)rb.y + 3, "kept", GYC(DIM));
        if (r->gy) gyf_img(r->gy, x0, py, TR_GW, 64);
        if (!r->kw) gy_canvas_text((int)x0 + 80, (int)py + 24, "(none)", GYC(DIM));
        if (r->ncand) snprintf(tag, sizeof tag, "best guesses (%d of %d)", r->ncand, r->nshot); else snprintf(tag, sizeof tag, "best guesses: none drawn yet");
        gy_canvas_text((int)x0 + 170, (int)rb.y + 3, tag, GYC(DIM));
        if (sel && TR.col < r->ncand) gy_canvas_box((gy_rect){ x0 + 170 + TR.col * 76.0f - 3, py - 3, 70, 70 }, 0, GYC(BLUE2), 0, 2);
        if (d.hover && d.y >= rb.y - b.y && d.y < rb.y - b.y + TR_ROWH) {      /* the mouse on this row: which picture */
            hit_row = i;
            for (j = 0; j < r->ncand; j++) { float cx = x0 - b.x + 170 + j * 76.0f; if (d.x >= cx && d.x < cx + 64 && d.y >= py - b.y && d.y < py - b.y + 64) hit_col = j; }
        }
    }
    if (hit_row >= 0 && hit_col >= 0) {
        TrRow *r = &TR.r[hit_row];
        snprintf(lab, sizeof lab, "%03d: %s seed %u, guess %d (Enter keeps it)", r->item, r->c[hit_col].mid, r->c[hit_col].seed, r->c[hit_col].guess); gy_tip(lab);
    }
    if ((d.pressed & 1) && hit_row >= 0) {      /* a click: that row (and that picture) chosen */
        if (hit_col >= 0) { TR.row = hit_row; TR.col = hit_col; } else if (TR.row != hit_row) tr_go(hit_row);
        gy_again();
    }
    if (d.wheel != 0) { tr_wheel(d.wheel > 0 ? -1 : 1); gy_again(); }
    {   char st[600]; EnterCriticalSection(&S.cs); snprintf(st, sizeof st, "%s", S.status); LeaveCriticalSection(&S.cs);
        snprintf(lab, sizeof lab, "Rows %d-%d of %d.  %s", TR.top + 1, end, TR.n, st); gyf_label(DIM, lab); }
    tr_log_rows(end);
}
