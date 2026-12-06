/* pick/frame.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
enum { STRIP_W = 30, SPLIT_W = 12, LEFT_MIN = 290, RIGHT_MIN = 290, GRID_MIN = 160, LEFT_DEF = 330, RIGHT_DEF = 330, WIN_MIN_W = 900, WIN_MIN_H = 600 };
static void split_fit(int avail, int *gw) {     /* the wanted widths fitted into the window: the sides give way, never below their least */
    int l = S.want[0] < LEFT_MIN ? LEFT_MIN : S.want[0], r = S.want[1] < RIGHT_MIN ? RIGHT_MIN : S.want[1], room = avail - GRID_MIN;
    if (S.fold[0]) l = STRIP_W;
    if (S.fold[1]) r = STRIP_W;
    if (l + r > room && !S.fold[0] && !S.fold[1]) {
        int over = l + r - room, el = l - LEFT_MIN, er = r - RIGHT_MIN, dl;
        if (el + er > 0) { dl = el + er > over ? over * el / (el + er) : el; l -= dl; r -= el + er > over ? over - dl : er; }
    }
    else if (l + r > room) { if (!S.fold[0]) l = room - r < LEFT_MIN ? LEFT_MIN : room - r; if (!S.fold[1]) r = room - l < RIGHT_MIN ? RIGHT_MIN : room - l; }
    S.split[0] = l; S.split[1] = r; *gw = avail - l - r; if (*gw < 40) *gw = 40;
}
static void fold_set(int side, int f) {
    if (S.fold[side] == f) return;
    S.fold[side] = f; S.drag = 0;
    status(f ? "%s panel folded (%s or a click on its strip opens it)." : "%s panel open again.", side ? "The right" : "The left", side ? "Ctrl+]" : "Ctrl+[");
    settings(1);
}
/* a folded side panel: a strip with its name down it; a click anywhere on it opens the panel (B4) */
static void fold_strip(struct nk_context *ctx, int side) {
    const char *t = side ? "CHOSEN" : "ITEM"; struct nk_rect b = nk_widget_bounds(ctx);
    if (nk_group_begin(ctx, side ? "strip-r" : "strip-l", NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
        int i;
        nk_layout_row_dynamic(ctx, 24, 1); nk_label_colored(ctx, side ? "<" : ">", NK_TEXT_CENTERED, BLUET);
        for (i = 0; t[i]; i++) { char c[2] = { t[i], 0 }; nk_layout_row_dynamic(ctx, 16, 1); nk_label_colored(ctx, c, NK_TEXT_CENTERED, GOLD); }
        nk_group_end(ctx);
    }
    if (nk_input_is_mouse_hovering_rect(&ctx->input, b)) nk_ext_tooltip(ctx, side ? "Click: open the right panel again (Ctrl+])" : "Click: open the left panel again (Ctrl+[)");
    if (nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, b, nk_true)) fold_set(side, 0);
}
static void split_bar(struct nk_context *ctx, int which) {
    int r = nk_ext_splitter(ctx, S.drag == which, BLUE2, nk_rgb(70, 74, 84), S.drag ? NULL : S.fold[which - 1] ? "Click: open the folded panel" : "Drag: wider or narrower. Double-click: the standard width. Ctrl+[ / Ctrl+]: fold the left / right panel.");
    if ((r & NK_EXT_SPLIT_HOVER) || S.drag == which) S.cur_we = 1;
    if (r & NK_EXT_SPLIT_DOUBLE) { S.want[which - 1] = which == 1 ? LEFT_DEF : RIGHT_DEF; S.drag = 0; status("Panel put back to its standard width."); }
    else if ((r & NK_EXT_SPLIT_PRESS) && S.fold[which - 1]) fold_set(which - 1, 0);
    else if ((r & NK_EXT_SPLIT_PRESS) && !S.drag) { S.drag = which; S.drag_x = ctx->input.mouse.pos.x; S.drag_w = S.split[which - 1]; S.want[which - 1] = S.drag_w; }
}
/* the rows under the picture in the right panel: Undo, "After Keep", "Keep writes an indexed PNG" (MCP review 12-02, item 11:
   written out twice, with and without a picture chosen; pad = the 20-high row after each, as the no-picture side had it) */
static void keep_rows(struct nk_context *ctx, int busy, int pad) {
    if (S.nundo || S.nsundo || S.ncull) { char ub[64]; nk_layout_row_dynamic(ctx, 28, 1); if (button(ctx, undo_what(ub, sizeof ub), 0, !busy)) undo_any(); if (pad) nk_layout_row_dynamic(ctx, 20, 1); }
    s_check(ctx, "After Keep: the next new item", &S.auto_next); if (pad) nk_layout_row_dynamic(ctx, 20, 1);
    { int was = S.keep_indexed; s_check(ctx, "Keep writes an indexed PNG (8-bit, a palette)", &S.keep_indexed); if (was != S.keep_indexed) settings(1); if (pad) nk_layout_row_dynamic(ctx, 20, 1); }
}
/* P's pins (Settings > Extras): the item's pinned shots at the game's size, a click chooses one again (its round
   shown), a right-click takes one off. A pin whose drawing was thrown out or whose file is gone: grey, "gone" */
static void pins_strip(struct nk_context *ctx) {
    int i, per = (S.inr + 4) / 42, at = pin_of_sel(), click = -1, drop = -1; const struct nk_user_font *f = ctx->style.font;
    if (per < 1) per = 1; if (per > 8) per = 8;
    nk_layout_row_dynamic(ctx, 18, 1); nk_label_colored(ctx, "Pins (P): click one to choose it again", NK_TEXT_LEFT, GOLD);
    for (i = 0; i < S.npin; i++) {
        struct nk_rect b; enum nk_widget_layout_states ws; struct nk_command_buffer *cv; struct Pin *p = &S.pin[i]; int gone = pin_gone(p);
        if (i % per == 0) nk_layout_row_static(ctx, 38, 38, per);
        ws = nk_widget(&b, ctx); if (ws == NK_WIDGET_INVALID) continue;
        cv = nk_window_get_canvas(ctx);
        nk_fill_rect(cv, nk_rect(b.x, b.y, 38, 38), 0, nk_rgb(36, 38, 44));
        if (gone ? p->grey : p->bm) { struct nk_image im = nkimg(gone ? p->grey : p->bm, 32, 32); nk_draw_image(cv, nk_rect(b.x + 3, b.y + 3, 32, 32), &im, nk_rgb(255, 255, 255)); }
        if (gone) { nk_fill_rect(cv, nk_rect(b.x + 1, b.y + 22, 36, 15), 0, nk_rgb(36, 38, 44)); nk_draw_text(cv, nk_rect(b.x + 3, b.y + 21, 34, 16), "gone", 4, f, nk_rgb(36, 38, 44), DIM); }
        if (i == at) nk_stroke_rect(cv, nk_rect(b.x, b.y, 38, 38), 0, 2, BLUE2);
        if (nk_input_is_mouse_hovering_rect(&ctx->input, b)) { char tt[160];
            snprintf(tt, sizeof tt, gone ? "Gone: round %d, %s seed %u (thrown out or its file deleted). Right-click: take it off." : "Round %d, %s seed %u. Click: choose it again. Right-click (or P on it): take it off.", p->round + 1, p->mid, p->seed);
            nk_ext_tooltip(ctx, tt); }
        if (ws == NK_WIDGET_VALID && nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, b, nk_true)) click = i;
        if (ws == NK_WIDGET_VALID && nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_RIGHT, b, nk_true)) drop = i;
    }
    if (drop >= 0) { pin_drop(drop); status("Pin %d taken off (%d pinned).", drop + 1, S.npin); }
    else if (click >= 0) pin_choose(click);
}
static int tr_is_open(void); static int triage_frame(struct nk_context *ctx, int W, int H);    /* pick/triage.c: T */
static int gui_frame(struct nk_context *ctx, int W, int H) {
    char lab[700]; int i, busy = S.busy != 0, gw;
    if (tr_is_open()) return triage_frame(ctx, W, H);      /* the triage sheet over the whole window */
    nk_ext_frame(GetTickCount());
    if (!nk_begin(ctx, "voxup", nk_rect(0, 0, (float)W, (float)H), NK_WINDOW_NO_SCROLLBAR)) { nk_end(ctx); return 0; }
    if (S.unfocus) { nk_edit_unfocus(ctx); S.unfocus = 0; }
    {   /* the panels' widths: a divider being dragged moves its panel's edge with the mouse */
        int avail = W - (int)(2 * ctx->style.window.padding.x + 4 * ctx->style.window.spacing.x) - 2 * SPLIT_W - 4;
        S.cur_we = 0;
        if (S.drag && !ctx->input.mouse.buttons[NK_BUTTON_LEFT].down) { S.drag = 0; settings(1); }
        if (S.drag) {
            int dx = (int)(ctx->input.mouse.pos.x - S.drag_x), v = S.drag == 1 ? S.drag_w + dx : S.drag_w - dx;
            int most = avail - GRID_MIN - (S.drag == 1 ? S.split[1] : S.split[0]), least = S.drag == 1 ? LEFT_MIN : RIGHT_MIN;
            S.want[S.drag - 1] = v > most ? most : v < least ? least : v;
        }
        split_fit(avail, &gw);
        {   /* the grid's columns: as many 128-pixel pictures as fit beside each other */
            int inner = gw - (int)(2 * ctx->style.window.group_padding.x + ctx->style.window.scrollbar_size.x) - 8;
            S.per = (inner + 4) / 132; if (S.per < 1) S.per = 1; if (S.per > 10) S.per = 10;
            S.ing = inner; inner = (int)(2 * ctx->style.window.group_padding.x + ctx->style.window.scrollbar_size.x);
            S.inl = S.split[0] - inner; S.inr = S.split[1] - inner;
        }
    }
    nk_layout_row_begin(ctx, NK_STATIC, (float)(H - 16), 5);
    /* left: the item */
    nk_layout_row_push(ctx, (float)S.split[0]);
    if (S.fold[0]) fold_strip(ctx, 0);
    else if (nk_group_begin(ctx, "item", NK_WINDOW_BORDER)) {
        {   /* Q4: which pictures: the game's, or the inbox (pictures sent from pixelhunter); one click each */
            static DWORD last; static int waiting; static const int TW[] = { 62, 0, 0 };
            if (GetTickCount() - last > 2000) { last = GetTickCount(); waiting = inbox_waiting(); }
            nk_ext_row(ctx, 24, 3, TW); nk_label_colored(ctx, "Pictures", NK_TEXT_LEFT, DIM);
            {   struct nk_rect sb = nk_widget_bounds(ctx);      /* one click or one key each (G, I): pictures_set */
                if (button(ctx, "The game's", !INBOX_ON, !busy)) pictures_set(0);
                if (nk_input_is_mouse_hovering_rect(&ctx->input, sb)) nk_ext_tooltip(ctx, "The game's own pictures (G)");
                snprintf(lab, sizeof lab, waiting ? "Inbox (%d new)" : "Inbox", waiting);
                sb = nk_widget_bounds(ctx);
                if (button(ctx, lab, INBOX_ON, !busy)) { pictures_set(1); waiting = inbox_waiting(); }
                if (nk_input_is_mouse_hovering_rect(&ctx->input, sb)) nk_ext_tooltip(ctx, "The pictures sent from pixelhunter; new ones are taken in first (I)");
            }
            if (INBOX_ON) {      /* the kept inbox pictures' credits, one click (C); only here: the game's folders never get it */
                static const int CW[] = { 62, 0 }; struct nk_rect cb; nk_ext_row(ctx, 24, 2, CW); nk_spacing(ctx, 1);
                cb = nk_widget_bounds(ctx); if (button(ctx, "Write credits (C)", 0, 1)) write_credits();
                if (nk_input_is_mouse_hovering_rect(&ctx->input, cb)) nk_ext_tooltip(ctx, "CREDITS.txt in the kept folder: author, source and licence of every kept inbox picture whose licence asks for credit (CC-BY, OGA-BY); CC0 / Public Domain listed apart. Rebuilt each time.");
            }
        }
        {   /* Find: the list, < > and PgUp/PgDn keep to the items that fit; Enter goes to the first */
            struct nk_rect bb; nk_flags ef; char old[48]; snprintf(old, sizeof old, "%s", S.find);
            static const int TW[] = { 22, 36, 0, 64 }; nk_ext_row(ctx, 24, 4, TW);
            bb = nk_widget_bounds(ctx); if (button(ctx, "<", 0, 1)) fold_set(0, 1);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, bb)) nk_ext_tooltip(ctx, "Fold this panel to a strip (Ctrl+[)");
            nk_label_colored(ctx, "Item", NK_TEXT_LEFT, GOLD);
            bb = nk_widget_bounds(ctx);
            if (S.find_focus) { nk_edit_focus(ctx, NK_EDIT_FIELD | NK_EDIT_SIG_ENTER); S.find_focus = 0; }
            ef = nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD | NK_EDIT_SIG_ENTER, S.find, sizeof S.find, nk_filter_default);
            S.find_typing = (ef & NK_EDIT_ACTIVE) != 0;
            if (nk_input_is_mouse_hovering_rect(&ctx->input, bb)) nk_ext_tooltip(ctx, "Find (Ctrl+F or /): a number, part of the name, kept, new, tilted or queued; Enter goes to the first.");
            if ((ef & NK_EDIT_COMMITED) && !busy) { first_fit(); nk_edit_unfocus(ctx); }
            if (S.find[0]) { snprintf(lab, sizeof lab, "%d fit", count_fits()); nk_label_colored(ctx, lab, NK_TEXT_LEFT, DIM); }
            else nk_label_colored(ctx, "(find)", NK_TEXT_LEFT, DIM);
        }
        { static const int TW[] = { 30, 0, 30 }; nk_ext_row(ctx, 28, 3, TW); }
        if (button(ctx, "<", 0, !busy)) step_item(-1);
        snprintf(lab, sizeof lab, "%03d %s%s%s", S.item, S.name[S.item], S.kept[S.item] ? "  (kept)" : "", queued(S.item) ? "  (queued)" : "");
        if (!busy && nk_combo_begin_label(ctx, lab, nk_vec2(300, 520))) {
            nk_layout_row_dynamic(ctx, 22, 1); fits_sync();
            for (i = 0; i < S.nlist; i++) {
                int k = S.list[i]; char l[96];
                if (!fit_cached(k)) continue;
                snprintf(l, sizeof l, "%03d %s%s%s", k, S.name[k], S.kept[k] ? "  (kept)" : "", queued(k) ? "  (queued)" : "");
                if (nk_combo_item_label(ctx, l, NK_TEXT_LEFT)) choose(i);
            }
            nk_combo_end(ctx);
        } else if (busy) { nk_widget_disable_begin(ctx); nk_button_label(ctx, lab); nk_widget_disable_end(ctx); }
        if (button(ctx, ">", 0, !busy)) step_item(1);
        {   /* the queue: this item on or off (Q), every item found, Run */
            nk_layout_row_dynamic(ctx, 24, 3);
            if (button(ctx, queued(S.item) ? "Off queue" : "Queue it (Q)", 0, 1)) queue_toggle(S.item);
            if (button(ctx, "Queue found", 0, S.find[0] != 0)) queue_add_fits();
            if (S.qrun) { snprintf(lab, sizeof lab, "Stop queue (%d)", S.nq); if (button(ctx, lab, 0, 1)) S.qrun = 0; }
            else { snprintf(lab, sizeof lab, "Run queue (%d)", S.nq); if (button(ctx, lab, S.nq > 0, S.nq > 0 && !busy)) { S.qrun = 1; status("Running the queue: a round for each of %d item(s).", S.nq); } }
        }
        if (!S.x_report_off) {     /* H's progress line (Settings > Extras) */
            struct nk_rect pb; progress_text(lab, sizeof lab);
            nk_layout_row_dynamic(ctx, 18, 1); pb = nk_widget_bounds(ctx); nk_label_colored(ctx, lab, NK_TEXT_LEFT, DIM);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, pb)) { char tip[800]; snprintf(tip, sizeof tip, "%s. H writes the set report (report.html) and opens it.", lab); nk_ext_tooltip(ctx, tip); }
        }
        /* the three before pictures: the original, our tool's enlarged one, the upright one (voxup.ini upright =) */
        /* the three before pictures (the original, our tool's enlarged one, the upright one): a click on one = the
           models draw from it (framed) */
        nk_layout_row_dynamic(ctx, 18, 1); nk_label_colored(ctx, "Draw from: click a picture (framed)", NK_TEXT_LEFT, GOLD);
        {   static const int FR[3] = { FROM_ORIG, FROM_TOOL, FROM_UP }; static const char *const FL[3] = { "Original 16", "Enlarged 32", "Upright 32" };
            HBITMAP bm[3]; int c, c0, pick = -1, bper = (S.inl + 4) / 104;
            if (bper < 1) bper = 1; if (bper > 3) bper = 3;
            bm[0] = S.bm_orig; bm[1] = S.bm_tool; bm[2] = S.bm_up;
            for (c0 = 0; c0 < 3; c0 += bper) {     /* as many to a row as fit the panel */
            nk_layout_row_static(ctx, 18, 100, bper); for (c = c0; c < c0 + bper && c < 3; c++) nk_label_colored(ctx, FL[c], NK_TEXT_LEFT, DIM);
            nk_layout_row_static(ctx, 100, 100, bper);
            for (c = c0; c < c0 + bper && c < 3; c++) {
                struct nk_rect b; enum nk_widget_layout_states ws = nk_widget(&b, ctx); struct nk_command_buffer *cv;
                if (ws == NK_WIDGET_INVALID) continue;
                cv = nk_window_get_canvas(ctx);
                if (bm[c]) { struct nk_image im = nkimg(bm[c], 96, 96); nk_draw_image(cv, nk_rect(b.x + 2, b.y + 2, 96, 96), &im, nk_rgb(255, 255, 255)); }
                else { const char *t = c == 2 && S.up_note[0] ? S.up_note : "(none)"; nk_draw_text(cv, nk_rect(b.x + 4, b.y + 40, 96, 18), t, (int)strlen(t), ctx->style.font, nk_rgb(45, 45, 45), DIM); }
                if (S.from == FR[c]) nk_stroke_rect(cv, nk_rect(b.x, b.y, 100, 100), 0, 2, BLUE2);
                if (ws == NK_WIDGET_VALID && bm[c] && nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, b, nk_true)) pick = FR[c];
                if (nk_input_is_mouse_hovering_rect(&ctx->input, b)) nk_ext_tooltip(ctx, S.from == FR[c] ? "The models draw from this one." : "Click: the models draw from this one.");
            }
            }
            if (pick >= 0 && pick != S.from) { if (busy) status("Drawing: choose what it draws from when the round is done."); else set_from(pick); }
        }
        if (S.up_hand) { nk_layout_row_dynamic(ctx, 20, 1); nk_label_colored(ctx, "Upright: hand-made (your upright folder)", NK_TEXT_LEFT, DIM); }
        else {   /* the upright picture made here: how, and Remake (a touch-up in NNN\upright.png stays until then) */
            static const char *ml[] = { "Auto (if tilted)", "Turn right 45", "Turn left 45", "Off" }, *stl[] = { "Classic", "Centred" },
                              *sll[] = { "Grip as it is", "Slim sword grip", "Slim shaft" };
            int m = S.up_mode, st = S.up_style, sl = S.up_slim, remake = 0; struct nk_rect bb;
            if (busy) nk_widget_disable_begin(ctx);
            static const int TW[] = { 60, 0, 0 }; nk_ext_row(ctx, 24, 3, TW);
            bb = nk_widget_bounds(ctx); nk_label(ctx, "Upright", NK_TEXT_LEFT);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, bb)) nk_ext_tooltip(ctx, "Stands a tilted item upright at 32 x 32 from the original (cleanEdge turn, no new colours). Auto: only when it lies tilted.");
            m = nk_combo(ctx, ml, 4, m, 22, nk_vec2(150, 120));
            st = nk_combo(ctx, stl, 2, st, 22, nk_vec2(110, 70));
            nk_ext_row(ctx, 24, 3, TW);
            nk_label(ctx, "", NK_TEXT_LEFT);
            sl = nk_combo(ctx, sll, 3, sl, 22, nk_vec2(150, 100));
            bb = nk_widget_bounds(ctx); remake = nk_button_label(ctx, "Remake");
            if (nk_input_is_mouse_hovering_rect(&ctx->input, bb)) nk_ext_tooltip(ctx, "Makes the upright picture again from the original (a touch-up made by hand in its upright.png goes).");
            if (busy) nk_widget_disable_end(ctx);
            if (!busy && (m != S.up_mode || st != S.up_style || sl != S.up_slim || remake)) {
                S.up_mode = m; S.up_style = st; S.up_slim = sl; up_settings(S.item, 1);
                stop_reshape();         /* it may be shrinking into the box load_upright rewrites (review 2, P2-1) */
                load_upright(S.item, 1);
                if (S.bm_up) DeleteObject(S.bm_up); if (S.pv_up) DeleteObject(S.pv_up); S.bm_up = S.pv_up = NULL;
                if (S.has_up) { S.bm_up = mkbmp(S.up, 32, 32, 3, 0); S.pv_up = mkbmp(S.up, 32, 32, 6, 0); }
                if (S.from == FROM_UP && !S.has_up) { S.from = FROM_TOOL; save_from(S.item); load_desc_text(S.item); }
                S.upitem = -1;                                  /* the models' picture made again */
                InterlockedIncrement(&S.optgen); kick_reshape(); /* upright shots shrink into the new box */
                if (S.has_up) status("%03d: upright picture made (turned %.0f degrees).", S.item, S.up_turn);
                else status("%03d: no upright picture %s.", S.item, S.up_note);
            }
        }
        {   static const int TW[] = { 0, 104 }; struct nk_rect kb; nk_ext_row(ctx, 22, 2, TW);
            if (S.keptinfo[0]) nk_label_colored(ctx, S.keptinfo, NK_TEXT_LEFT, BLUET); else nk_label_colored(ctx, "Not kept yet", NK_TEXT_LEFT, DIM);
            kb = nk_widget_bounds(ctx); if (button(ctx, "Kept set (V)", 0, 1)) ov_open();      /* review 16 */
            if (nk_input_is_mouse_hovering_rect(&ctx->input, kb)) nk_ext_tooltip(ctx, "Every kept sprite of this set beside its original, at 1x and 2x (V; Esc closes)."); }
        nk_layout_row_dynamic(ctx, 20, 1);
        if (S.desc_made) S.desc_word = tilt_word(S.descbuf);      /* as the words are now (review 2, P3-4) */
        if (S.desc_made) nk_ext_wrap_label(ctx, S.desc_word ? "What it is: made from the other, still says it lies tilted" : "What it is: made from the other, check it", GOLD, S.inl);
        else nk_label_colored(ctx, "What it is (goes into the prompt)", NK_TEXT_LEFT, GOLD);
        nk_layout_row_dynamic(ctx, 110, 1);
        nk_edit_string_zero_terminated(ctx, NK_EDIT_BOX, S.descbuf, sizeof S.descbuf, nk_filter_default);
        /* 2026-11-21: the models (models.txt): how many pictures each draws; Only = this one alone; Get = download it */
        nk_layout_row_dynamic(ctx, 20, 1); nk_label_colored(ctx, "Models: how many pictures each", NK_TEXT_LEFT, GOLD);
#if SD_BUILT
        {   /* which engine draws the models that both can draw */
            static const char *el[] = { "Built-in", "ComfyUI" }; struct nk_rect bb;
            static const int TW[] = { 90, 0 }; nk_ext_row(ctx, 24, 2, TW); bb = nk_widget_bounds(ctx); nk_label(ctx, "Engine", NK_TEXT_LEFT);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, bb)) nk_ext_tooltip(ctx, "Built-in: drawn inside voxup, no ComfyUI. ComfyUI: started hidden. A model only one can draw uses that one.");
            if (busy) nk_widget_disable_begin(ctx);
            S.engine = nk_combo(ctx, el, 2, S.engine, 22, nk_vec2(180, 80));
            if (busy) nk_widget_disable_end(ctx);
        }
#endif
        {   int nget = 0; for (i = 0; i < S.nm; i++) nget += !S.m[i].ready && usable(i);
            S.nget = nget; }
        if (S.lic_ask > 0 && S.lic_ask <= S.nm) {    /* Get pressed: the model's licences, one click to accept */
            Model *M = &S.m[S.lic_ask - 1]; int j;
            snprintf(lab, sizeof lab, "Before getting %s (%.1f GB): its licence%s", M->name, gb(model_missing(S.lic_ask - 1)), M->nlic > 1 ? "s" : "");
            nk_ext_wrap_label(ctx, lab, GOLD, S.inl);
            for (j = 0; j < M->nlic; j++) {
                static const int TW[] = { 0, 56 }; struct nk_rect lb; nk_ext_row(ctx, 22, 2, TW);
                lb = nk_widget_bounds(ctx); nk_label_colored(ctx, M->licn[j], NK_TEXT_LEFT, strstr(M->licn[j], "Non-Commercial") ? GOLD : BLUET);
                if (nk_input_is_mouse_hovering_rect(&ctx->input, lb)) nk_ext_tooltip(ctx, M->licu[j]);
                if (button(ctx, "Read", 0, 1)) ShellExecuteA(S.wnd, "open", M->licu[j], NULL, NULL, SW_SHOWNORMAL);
            }
            nk_layout_row_dynamic(ctx, 28, 2);
            if (button(ctx, "Accept and get", 1, 1)) { int mm = S.lic_ask - 1; lic_accept(mm); start_get(mm); }
            if (button(ctx, "Not now", 0, 1)) S.lic_ask = 0;
        }
        {   int nc = 0; for (i = 0; i < S.nm; i++) nc += !usable(i);
            if (nc) { snprintf(lab, sizeof lab, "%d more model%s need ComfyUI (set comfy = in voxup.ini to use them)", nc, nc > 1 ? "s" : ""); nk_ext_wrap_label(ctx, lab, DIM, S.inl); } }
        {   int ready = 0, rec = -1, rec2 = -1; for (i = 0; i < S.nm; i++) { ready += S.m[i].ready;
                if (S.m[i].recommended == 1 && usable(i) && rec < 0) rec = i; if (S.m[i].recommended == 2 && usable(i) && rec2 < 0) rec2 = i; }
            if (!ready && rec >= 0 && !S.dl_busy && !S.lic_ask) {     /* nothing to draw with yet: one click */
                nk_ext_wrap_label(ctx, "Get a model first: one click.", GOLD, S.inl);
                snprintf(lab, sizeof lab, "Get %s (%.1f GB)", S.m[rec].name, gb(model_missing(rec)));
                nk_layout_row_dynamic(ctx, 36, 1); if (button(ctx, lab, 1, 1)) start_get(rec);
                if (rec2 >= 0) {      /* the light second offer (the user's pick, 2026-12-01) */
                    snprintf(lab, sizeof lab, "or the lighter %s (%.1f GB)", S.m[rec2].name, gb(model_missing(rec2)));
                    nk_layout_row_dynamic(ctx, 28, 1); if (button(ctx, lab, 0, 1)) start_get(rec2); }
            }
        }
        for (i = 0; i < S.nm; i++) {
            Model *M = &S.m[i]; struct nk_rect bb; int dl = S.dl_busy && S.dl_model == i;
            if (!usable(i)) continue;                           /* only ComfyUI draws it, and there is no comfy =: folded away */
            if (!M->ready && !dl && !S.show_get) continue;      /* the ones still to get: folded (the row below) */
            { static const int TW[] = { 0, 80, 80 }; nk_ext_row(ctx, 24, 3, TW); }
            bb = nk_widget_bounds(ctx);
            nk_label_colored(ctx, M->name, NK_TEXT_LEFT, !M->ready ? DIM : M->n ? BLUET : nk_rgb(215, 215, 220));
            if (nk_input_is_mouse_hovering_rect(&ctx->input, bb)) nk_ext_tooltip(ctx, M->note[0] ? M->note : M->name);
            if (M->ready) { if (busy) nk_widget_disable_begin(ctx); nk_property_int(ctx, "#n", 0, &M->n, 20, 1, 1); if (busy) nk_widget_disable_end(ctx); }
            else nk_spacing(ctx, 1);
            if (dl) { snprintf(lab, sizeof lab, "Stop %d%%", S.dl_total ? (int)(S.dl_done * 100 / S.dl_total) : 0); if (button(ctx, lab, 0, !S.dl_stop)) InterlockedExchange(&S.dl_stop, 1); }
            else if (!M->ready) { snprintf(lab, sizeof lab, "Get %.1f GB", gb(model_missing(i))); if (button(ctx, lab, 0, !S.dl_busy)) start_get(i); }
            else if (button(ctx, "Only", 0, !busy)) { int j; for (j = 0; j < S.nm; j++) S.m[j].n = 0; M->n = 20; }
        }
        if (S.nget) {
            nk_layout_row_dynamic(ctx, 24, 1);
            snprintf(lab, sizeof lab, S.show_get ? "Hide the models still to get" : "%d more models to get...", S.nget);
            if (button(ctx, lab, 0, 1)) S.show_get = !S.show_get;
        }
        EnterCriticalSection(&S.cs);
        if (S.dl_busy || S.dl_msg[0]) nk_ext_wrap_label(ctx, S.dl_msg, S.dl_busy ? GOLD : BLUET, S.inl);
        LeaveCriticalSection(&S.cs);
        if (S.need_token) {      /* a model behind a Hugging Face login: the token, shown as stars, kept by Windows */
            static char stars[256]; size_t ol = strlen(S.tok), nl; static const int TW[] = { 0, 70 };
            memset(stars, '*', ol); stars[ol] = 0;
            nk_ext_row(ctx, 24, 2, TW);
            {   static int tok_active; static nk_hash tok_name; struct nk_window *w = ctx->current; nk_flags ef;
                /* the cursor stays at the end, but only while the box being edited is this one (review 4, P3-6) */
                if (tok_active && w && w->edit.active && w->edit.name == tok_name) { int e = (int)strlen(stars); w->edit.cursor = w->edit.sel_start = w->edit.sel_end = e; }
                ef = nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, stars, sizeof stars, nk_filter_default);
                tok_active = (ef & NK_EDIT_ACTIVE) != 0; if (tok_active && w) tok_name = w->edit.name; }
            nl = strlen(stars);
            if (nl != ol || strspn(stars, "*") != nl) {    /* rebuilt from the box: a * is the old letter in its turn (review 3, P3-4) */
                char t[256]; size_t j, k = 0, ns = 0, q = 0;
                for (j = 0; j < nl; j++) ns += stars[j] == '*';
                if (ns == ol || (ns < ol && strspn(stars, "*") == nl && nl == ns)) {   /* letters put in anywhere; or cut off at the end */
                    for (j = 0; j < nl && q < sizeof t - 1; j++) t[q++] = stars[j] == '*' ? S.tok[k++] : stars[j];
                    t[q] = 0; snprintf(S.tok, sizeof S.tok, "%s", t);
                } else if (!ns) snprintf(S.tok, sizeof S.tok, "%s", stars);      /* all replaced (a paste over all) */
                else { S.tok[0] = 0; dl_say("Part of the token was changed in the middle: type or paste the whole token again."); }
                SecureZeroMemory(t, sizeof t);
            }
            SecureZeroMemory(stars, sizeof stars);
            if (button(ctx, "Keep it", 1, S.tok[0] != 0)) { if (hf_token_save(S.tok)) { S.need_token = 0; dl_say("Token kept in Windows' Credential Manager: press Get again."); } SecureZeroMemory(S.tok, sizeof S.tok); }
        }
        if (S.dl_busy) { nk_size d = (nk_size)(S.dl_done >> 20), t = (nk_size)(S.dl_total >> 20); nk_layout_row_dynamic(ctx, 14, 1); nk_progress(ctx, &d, t ? t : 1, 0); }
        if (nk_tree_push_hashed(ctx, NK_TREE_TAB, "Prompts ({d} = what it is)", NK_MINIMIZED, "prompts", 7, 0)) {    /* a fixed id, not __FILE__:__LINE__ (the file may move) */
            if (S.nm) {
                Model *M = &S.m[S.pmodel < S.nm ? S.pmodel : 0];
                nk_layout_row_dynamic(ctx, 24, 1);
                if (nk_combo_begin_label(ctx, M->name, nk_vec2(260, 320))) {
                    nk_layout_row_dynamic(ctx, 22, 1);
                    for (i = 0; i < S.nm; i++) if (nk_combo_item_label(ctx, S.m[i].name, NK_TEXT_LEFT)) S.pmodel = i;
                    nk_combo_end(ctx);
                }
                nk_layout_row_dynamic(ctx, 200, 1); nk_edit_string_zero_terminated(ctx, NK_EDIT_BOX, M->prompt, sizeof M->prompt, nk_filter_default);
                nk_layout_row_dynamic(ctx, 26, 1);
                if (button(ctx, "Back to its standard prompt", 0, !busy)) wrap(std_prompt(M->edit), M->prompt, sizeof M->prompt, 34);
                /* a model that repaints the item's picture: how much it may change; its LoRA's strength (0 = none) */
                /* locked while a round draws: the worker draws with them and round-R.txt says them (w1a item 5) */
                if (M->sdimage == 2) { struct nk_rect pb; nk_layout_row_dynamic(ctx, 24, 1); pb = nk_widget_bounds(ctx);
                    if (busy) nk_widget_disable_begin(ctx); nk_property_int(ctx, "#How much may change %:", 5, &M->strength, 100, 5, 1); if (busy) nk_widget_disable_end(ctx);
                    if (busy && nk_input_is_mouse_hovering_rect(&ctx->input, pb)) nk_ext_tooltip(ctx, "Locked while a round draws: its pictures are drawn and written down with the value it started with."); }
                if (M->has_lora) { struct nk_rect pb; nk_layout_row_dynamic(ctx, 24, 1); pb = nk_widget_bounds(ctx);
                    if (busy) nk_widget_disable_begin(ctx); nk_property_int(ctx, "#Its LoRA %:", 0, &M->lora_w, 200, 5, 1); if (busy) nk_widget_disable_end(ctx);
                    if (busy && nk_input_is_mouse_hovering_rect(&ctx->input, pb)) nk_ext_tooltip(ctx, "Locked while a round draws: its pictures are drawn and written down with the value it started with."); }
            }
            nk_tree_pop(ctx);
        }
        nk_group_end(ctx);
    }
    nk_layout_row_push(ctx, SPLIT_W); split_bar(ctx, 1);
    /* middle: the round's pictures */
    nk_layout_row_push(ctx, (float)gw);
    if (nk_group_begin(ctx, "grid", NK_WINDOW_BORDER)) {
        Round *R = S.nr ? &S.r[S.cur] : NULL; int r, c, kdone = 0, dbl = -1, rclick = -1;
        /* Draw and Stop over the pictures, the status line under them: always in sight */
        { static const float RT[] = { 0.66f, 0.34f }; nk_layout_row(ctx, NK_DYNAMIC, 32, 2, RT); }
        {   int ready = 0, rec = -1; static int lic_said; for (i = 0; i < S.nm; i++) { ready += S.m[i].ready; if (S.m[i].recommended == 1 && usable(i) && rec < 0) rec = i; }
            if (!S.lic_ask) lic_said = 0;
            if (!ready && S.lic_ask > 0 && S.lic_ask <= S.nm && !S.dl_busy) {   /* the licence asked: Accept right here (review 4, P3-1) */
                int mm = S.lic_ask - 1;
                snprintf(lab, sizeof lab, S.ing >= 360 ? "Accept the licence and get %s" : "Accept and get", S.m[mm].name);
                if (lic_said != S.lic_ask) { lic_said = S.lic_ask; status("%s's licence is listed on the left (Read opens it). Accept and get starts the download.", S.m[mm].name); }
                if (button(ctx, lab, 1, 1)) { lic_accept(mm); start_get(mm); }
            } else if (!ready && (rec >= 0 || S.dl_busy)) {    /* no model yet: Get where Draw is, one click (review 3, P3-2) */
                if (S.dl_busy) snprintf(lab, sizeof lab, "Getting a model...");
                else snprintf(lab, sizeof lab, S.ing >= 360 ? "Get %s first (%.1f GB)" : "Get a model", S.m[rec].name, gb(model_missing(rec)));
                if (button(ctx, lab, 1, !S.dl_busy && !S.lic_ask)) { if (S.fold[0]) fold_set(0, 0); start_get(rec); }
            } else {
                if (S.ing >= 360) snprintf(lab, sizeof lab, S.nr ? "New %d seeds  (Space)" : "Draw %d  (Space)", round_size());
                else snprintf(lab, sizeof lab, S.nr ? "New %d" : "Draw %d", round_size());
                if (button(ctx, lab, 1, !busy && round_size() > 0 && round_size() <= MAXSHOT)) start_round();
            }
        }
        if (button(ctx, S.stop && busy ? "Stopping..." : S.ing >= 360 ? "Stop  (Esc)" : "Stop", 0, busy && !S.stop)) {
            InterlockedExchange(&S.stop, 1); status("Stopping after this picture..."); S.qrun = 0;
#if SD_BUILT
            if (SDX_DRAWING && SDX) sd_cancel_generation(SDX, SD_CANCEL_ALL);     /* the built-in engine stops at once */
#endif
        }
        EnterCriticalSection(&S.cs); snprintf(lab, sizeof lab, "%.400s%s", S.status, S.sdstep); LeaveCriticalSection(&S.cs); nk_ext_wrap_label(ctx, lab, GOLD, S.ing);
        static unsigned prob_h;     /* the hash of the whole logged line shown (S.problem may hold only its start: review 4, P3-4) */
        if (vlog_problems() != S.prob_seen) {
            unsigned hsh = 5381; const char *c; int g, gone = 0; S.prob_seen = vlog_problems();
            for (c = vlog_last(); *c; c++) hsh = hsh * 33 + (unsigned char)*c;
            for (g = 0; g < S.nprob_gone; g++) gone |= S.prob_gone[g] == hsh;
            if (!gone) { snprintf(S.problem, sizeof S.problem, "%s", vlog_last()); prob_h = hsh; }      /* one clicked away is not shown again */
        }
        if (S.problem[0]) {     /* every WARN/ERR reaches the user: the last one, its path and reason, until clicked */
            char pl[460]; struct nk_rect pb;
            snprintf(pl, sizeof pl, "Problem: %.400s  (click to clear; all in voxup.log)", S.problem);
            pb = nk_ext_wrap_label(ctx, pl, GOLD, S.ing);
            if (nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, pb, nk_true)) {
                unsigned hsh = prob_h;
                if (S.nprob_gone == 32) { memmove(S.prob_gone, S.prob_gone + 1, sizeof S.prob_gone[0] * 31); S.nprob_gone--; }   /* the oldest goes */
                S.prob_gone[S.nprob_gone++] = hsh;
                S.problem[0] = 0; S.prob_gap = pb.h; S.prob_rect = pb;        /* its room stays while the mouse is on it */
            }
            if (S.problem[0] && nk_input_is_mouse_hovering_rect(&ctx->input, pb)) nk_ext_tooltip(ctx, S.problem);
        } else if (S.prob_gap > 0) {    /* cleared: nothing moves up under the mouse until it leaves that place */
            if (nk_input_is_mouse_hovering_rect(&ctx->input, S.prob_rect)) { nk_layout_row_dynamic(ctx, S.prob_gap, 1); nk_spacing(ctx, 1); }
            else S.prob_gap = 0;
        }
        {   /* Back, Next, the round; the colours beside them when the grid is wide, else under them */
            static const int TW1[] = { 80, 80, 0, 150, 150 }, TW2[] = { 80, 80, 0 }; int wide = S.ing >= 720;
            if (S.ing >= 360) nk_ext_row(ctx, 28, wide ? 5 : 3, wide ? TW1 : TW2); else nk_layout_row_dynamic(ctx, 28, 2);
        }
        if (button(ctx, "< Back", 0, S.cur > 0)) { S.cur--; S.sel = -1; kick_reshape(); }
        if (button(ctx, "Next >", 0, S.cur < S.nr - 1)) { S.cur++; S.sel = -1; kick_reshape(); }
        if (R) { int stale = 0, left = 0;     /* left: drawn, neither thrown out (N) nor kept: what a fast cull still has to look at (item 14) */
                 for (i = 0; i < R->n; i++) { kdone += R->s[i].st == ST_DONE; stale += R->s[i].st == ST_DONE && R->s[i].gen != S.optgen; left += R->s[i].st == ST_DONE && !R->s[i].hid && !shot_kept(S.cur, &R->s[i]); }
                 if (stale) snprintf(lab, sizeof lab, "Round %d of %d: %d left, remaking %d...", S.cur + 1, S.nr, left, stale);
                 else snprintf(lab, sizeof lab, "Round %d of %d: %d drawn, %d left", S.cur + 1, S.nr, kdone, left); }
        else { int rd = 0; for (i = 0; i < S.nm; i++) rd += S.m[i].ready; snprintf(lab, sizeof lab, rd ? "No pictures yet: press Draw" : "No model yet: Get one above"); }
        {   struct nk_rect lb; if (S.ing < 360) nk_layout_row_dynamic(ctx, 20, 1);
            lb = nk_widget_bounds(ctx); nk_label_colored(ctx, lab, NK_TEXT_LEFT, GOLD); snprintf(ROUND_HEAD, sizeof ROUND_HEAD, "%s", lab);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, lb)) { char tt[760]; snprintf(tt, sizeof tt, R ? "%s (left: not thrown out, not kept)" : "%s", lab); nk_ext_tooltip(ctx, tt); } }
        /* 2026-11-21: the sprites in the original's colours (clamped) or the model's own; Keep takes the one shown */
        if (S.ing < 720) nk_layout_row_dynamic(ctx, 28, S.ing >= 300 ? 2 : 1);
        if (button(ctx, "Original's colours", S.opt.colours == C_ORIGINAL, 1)) S.opt.colours = C_ORIGINAL;
        if (button(ctx, "Model's colours", S.opt.colours == C_OWN, 1)) S.opt.colours = C_OWN;
        if (S.fold[1]) {   /* the right side folded: Keep (else only there) over the pictures too (review 3, P3-1) */
            Shot *ks = S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n ? &S.r[S.cur].s[S.sel] : NULL;
            nk_layout_row_dynamic(ctx, 30, 1);
            if (button(ctx, ks && ks->st == ST_DONE ? "Keep this one (Enter)" : "Keep (click a picture first)", 1, ks && ks->st == ST_DONE)) keep_next();
        }
        if (S.ing < 360 && S.np) {      /* a narrow grid: the presets as one list, so the pictures stay in sight (P2-4) */
            static const int TW[] = { 50, 0 }; int now = preset_now(), p; char cur[48];
            snprintf(cur, sizeof cur, "%s", now >= 0 ? S.pname[now] : "(own settings)");
            nk_ext_row(ctx, 24, 2, TW); nk_label_colored(ctx, "Preset", NK_TEXT_LEFT, DIM);
            if (nk_combo_begin_label(ctx, cur, nk_vec2(220, 26.0f * S.np + 10))) {
                nk_layout_row_dynamic(ctx, 22, 1);
                for (p = 0; p < S.np; p++) if (!S.phid[p] && nk_combo_item_label(ctx, S.pname[p], NK_TEXT_LEFT)) { preset_apply_to(&S.opt, p); status("Preset: %s", S.pname[p]); }
                nk_combo_end(ctx);
            }
        } else
        {   /* the presets: one click each (F1, F2, ...), the one in use lit */
            int now = preset_now(), p, per = (S.ing - 50) / 96;     /* as many to a row as fit */
            if (per < 1) per = 1; if (per > 12) per = 12;
            int shown = 0;
            for (p = 0; p < S.np; p++) {
                struct nk_rect bb; char t[48];
                if (S.phid[p]) continue;
                if (shown++ % per == 0) { int tw[13] = { 50 }; nk_ext_row(ctx, 24, per + 1, tw); nk_label_colored(ctx, shown > 1 ? "" : "Preset", NK_TEXT_LEFT, DIM); }
                bb = nk_widget_bounds(ctx);
                snprintf(t, sizeof t, "%s", S.pname[p]);
                if (button(ctx, t, p == now, 1)) { preset_apply_to(&S.opt, p); status("Preset: %s", S.pname[p]); }
                if (nk_input_is_mouse_hovering_rect(&ctx->input, bb)) { char h[480]; snprintf(h, sizeof h, "F%d. %s", p + 1, S.pset[p][0] ? S.pset[p] : "the standard settings"); nk_ext_tooltip(ctx, h); }
            }
        }
        {   struct nk_rect kb; nk_layout_row_dynamic(ctx, 18, 1); kb = nk_widget_bounds(ctx);
            nk_label_colored(ctx, S.keys_open ? "- Keys (click to fold)" : S.ing >= 420 ? "+ Keys: Space draws, Enter keeps, Esc stops (click for all)" : "+ Keys (click)", NK_TEXT_LEFT, DIM);
            if (nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, kb, nk_true)) S.keys_open = !S.keys_open;
            if (S.keys_open) {
                char kl[1200]; key_list(kl, sizeof kl);     /* made from the key table hotkey() uses (pick/actions.c) */
                nk_ext_wrap_label(ctx, "Mouse: click looks at a picture   double-click keeps it   right-click draws that one again", DIM, S.ing);
                nk_ext_wrap_label(ctx, kl, DIM, S.ing);
            }
        }
        {   int ord[MAXSHOT], rank[MAXSHOT], sorted = S.sorted && !S.x_sort_off && R;     /* S: the cells in best-guess order */
        if (R) shown_order(ord, rank);
        if (sorted) { struct nk_rect lb; nk_layout_row_dynamic(ctx, 18, 1); lb = nk_widget_bounds(ctx);
            nk_label_colored(ctx, S.ing >= 420 ? "sorted by guess (S): the best guess first, S again: drawn order" : "sorted by guess (S)", NK_TEXT_LEFT, BLUET);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, lb)) nk_ext_tooltip(ctx, "The number in a picture's corner: its place by the guess. The guess comes from Compare's numbers (shape fit, colour distance, lone pixels); it is only a guess. S again: the drawn order."); }
        for (r = 0; R && r * S.per < R->n; r++) {
            nk_layout_row_static(ctx, 128 + 36, 128, S.per);
            for (c = 0; c < S.per; c++) {
                struct nk_rect b; enum nk_widget_layout_states ws; struct nk_command_buffer *cv; Shot *s; int k = r * S.per + c;
                const struct nk_user_font *f = ctx->style.font; char t[64];
                if (k >= R->n) { nk_spacing(ctx, 1); continue; }
                k = ord[k];     /* the shot this cell shows (the drawn order without S) */
                s = &R->s[k];
                ws = nk_widget(&b, ctx);
                if (ws == NK_WIDGET_INVALID) continue;
                cv = nk_window_get_canvas(ctx);
                if (s->st == ST_DONE && s->res && (!s->bm || s->bmgen != s->gen)) {
                    int z; EnterCriticalSection(&S.cs); z = 128 / (s->rw > s->rh ? s->rw : s->rh); if (z < 1) z = 1;
                    if (s->bm) DeleteObject(s->bm); s->bm = mkbmp(s->res, s->rw, s->rh, z, 0); s->bmgen = s->gen; LeaveCriticalSection(&S.cs);
                }
                if (s->hid) {         /* thrown out with N: an empty cell until Ctrl+Z */
                    const char *m = "thrown out (Ctrl+Z)";
                    nk_fill_rect(cv, nk_rect(b.x, b.y, 128, 128), 0, nk_rgb(36, 38, 44));
                    nk_draw_text(cv, nk_rect(b.x + 8, b.y + 54, 120, 20), m, (int)strlen(m), f, nk_rgb(36, 38, 44), DIM);
                }
                else if (s->st == ST_DONE && s->bm) {
                    int z = 128 / (s->rw > s->rh ? s->rw : s->rh), iw, ih; struct nk_image im; if (z < 1) z = 1; iw = s->rw * z; ih = s->rh * z;
                    nk_fill_rect(cv, nk_rect(b.x, b.y, 128, 128), 0, nk_rgb(64, 68, 77));
                    im = nkimg(s->bm, iw, ih); nk_draw_image(cv, nk_rect(b.x + (128 - iw) / 2, b.y + (128 - ih) / 2, (float)iw, (float)ih), &im, nk_rgb(255, 255, 255));
                    if (S.bm_mini) {    /* the original, small, in the corner: always there to compare with */
                        nk_fill_rect(cv, nk_rect(b.x + 128 - 35, b.y + 1, 34, 34), 0, nk_rgb(30, 32, 38));
                        im = nkimg(S.bm_mini, 32, 32); nk_draw_image(cv, nk_rect(b.x + 128 - 34, b.y + 2, 32, 32), &im, nk_rgb(255, 255, 255));
                    }
                }
                else {
                    const char *m = s->st == ST_WAIT ? "waiting" : s->st == ST_DRAW ? "drawing..." : s->st == ST_FAIL ? "failed (right-click: again)" : "stopped (right-click: draw)";
                    nk_fill_rect(cv, nk_rect(b.x, b.y, 128, 128), 0, nk_rgb(40, 42, 50));
                    nk_draw_text(cv, nk_rect(b.x + 8, b.y + 54, 120, 20), m, (int)strlen(m), f, nk_rgb(40, 42, 50), s->st == ST_DRAW ? GOLD : DIM);
                    if (s->st == ST_DRAW) {   /* its progress: the built-in engine's steps, else the time against the model's usual */
                        LONG st = S.sd_step, sn = S.sd_steps; DWORD el = GetTickCount() - S.draw_t0, avg = S.avg_ms[s->model]; double fr = 0; char pt[48];
                        if (sn > 0) { fr = (double)st / sn; snprintf(pt, sizeof pt, "step %ld of %ld", (long)st, (long)sn); }
                        else if (avg) { fr = (double)el / avg; if (fr > 0.98) fr = 0.98; snprintf(pt, sizeof pt, "%lu s of about %lu", el / 1000, (avg + 500) / 1000); }
                        else snprintf(pt, sizeof pt, "%lu s", el / 1000);
                        nk_draw_text(cv, nk_rect(b.x + 8, b.y + 76, 120, 18), pt, (int)strlen(pt), f, nk_rgb(40, 42, 50), DIM);
                        nk_fill_rect(cv, nk_rect(b.x + 8, b.y + 100, 112, 8), 0, nk_rgb(60, 64, 72));
                        nk_fill_rect(cv, nk_rect(b.x + 8, b.y + 100, (float)(112 * fr), 8), 0, BLUE2);
                    }
                }
                {   /* the model's name (cut with "..." when it is longer than the cell) and, under it, the seed whole (review 2, P2-3) */
                    char nm[64]; int len; snprintf(nm, sizeof nm, "%s", S.m[s->model].name); len = (int)strlen(nm);
                    while (len > 1 && f->width(f->userdata, f->height, nm, len) > 126) { len--; nm[len] = 0; if (len > 3) { nm[len - 1] = nm[len - 2] = nm[len - 3] = '.'; } }
                    nk_draw_text(cv, nk_rect(b.x, b.y + 130, 128, 17), nm, len, f, nk_rgb(45, 45, 45), MODEL_COL[s->model % 6]);
                    snprintf(t, sizeof t, "seed %u", s->seed);
                    nk_draw_text(cv, nk_rect(b.x, b.y + 147, 128, 17), t, (int)strlen(t), f, nk_rgb(45, 45, 45), DIM);
                    if (nk_input_is_mouse_hovering_rect(&ctx->input, nk_rect(b.x, b.y + 128, 128, 36))) { char tt[96]; snprintf(tt, sizeof tt, "%s, seed %u", S.m[s->model].name, s->seed); nk_ext_tooltip(ctx, tt); }
                }
                if (sorted && rank[k]) {     /* its place by the guess, in the top left corner */
                    char rk[8]; snprintf(rk, sizeof rk, "%d", rank[k]);
                    nk_fill_rect(cv, nk_rect(b.x + 1, b.y + 1, 24, 18), 0, nk_rgb(30, 32, 38));
                    nk_draw_text(cv, nk_rect(b.x + 4, b.y + 1, 20, 18), rk, (int)strlen(rk), f, nk_rgb(30, 32, 38), BLUET);
                }
                if (S.sel == k) nk_stroke_rect(cv, nk_rect(b.x - 3, b.y - 3, 134, 134), 0, 3, BLUE2);
                if (ws == NK_WIDGET_VALID && s->st == ST_DONE && !s->hid && nk_input_mouse_clicked(&ctx->input, NK_BUTTON_LEFT, b)) { S.sel = k; if (S.tab == 1) S.tab = 0; }
                if (ws == NK_WIDGET_VALID && s->st == ST_DONE && !s->hid && nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_DOUBLE, b, nk_true)) dbl = k;
                if (ws == NK_WIDGET_VALID && !s->hid && nk_input_is_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_RIGHT, b, nk_true)) rclick = k;
                if (s->st == ST_FAIL && nk_input_is_mouse_hovering_rect(&ctx->input, b)) nk_ext_tooltip(ctx, s->err);
            }
        }
        }
        nk_group_end(ctx);
        if (rclick >= 0) redraw_one(rclick);
        else if (dbl >= 0) { S.sel = dbl; keep_next(); }
    }
    nk_layout_row_push(ctx, SPLIT_W); split_bar(ctx, 2);
    /* right: the chosen one, and Keep */
    nk_layout_row_push(ctx, (float)S.split[1]);
    if (S.fold[1]) fold_strip(ctx, 1);
    else if (nk_group_begin(ctx, "chosen", NK_WINDOW_BORDER)) {
        Shot *s = S.sel >= 0 && S.nr && S.sel < S.r[S.cur].n ? &S.r[S.cur].s[S.sel] : NULL;
        {   static const int TW[] = { 0, 0, 0, 22 }; struct nk_rect fb; nk_ext_row(ctx, 28, 4, TW);
            if (button(ctx, "Chosen (1)", S.tab == 0, 1)) S.tab = 0;
            if (button(ctx, "Settings (2)", S.tab == 1, 1)) S.tab = 1;
            if (button(ctx, "Compare (3)", S.tab == 2, 1)) S.tab = 2;
            fb = nk_widget_bounds(ctx); if (button(ctx, ">", 0, 1)) fold_set(1, 1);
            if (nk_input_is_mouse_hovering_rect(&ctx->input, fb)) nk_ext_tooltip(ctx, "Fold this panel to a strip (Ctrl+])"); }
        if (S.tab == 1) settings_panel(ctx);
        else if (S.tab == 2) compare_panel(ctx, s);
        else {
        if (S.npin && !S.x_pins_off) pins_strip(ctx);     /* P: the pinned shots, one click each */
        nk_layout_row_dynamic(ctx, 20, 1);
        if (s && s->st == ST_DONE) {
            nk_layout_row_dynamic(ctx, 40, 1);      /* first, so it is in sight at any window size */
            if (button(ctx, "Keep this one (Enter)", 1, 1)) keep_next();
            preview(S.cur, S.sel);
            snprintf(lab, sizeof lab, "%s seed %u", S.m[s->model].name, s->seed); nk_label_colored(ctx, lab, NK_TEXT_LEFT, GOLD);
            {   /* review 15: while B is held the original takes the sprite's place at the same size, and the sprite the
                   original's (a blink: the fastest check of pose and colour) */
                int bl = S.blink && S.pv_orig && S.pv_small; static int was_bl; struct nk_rect pb;
                if (bl != was_bl) { vlog(VLOG_INFO, "blink", bl ? "B held: the original in the chosen sprite's place, the sprite in the original's" : "B let go: back in place"); was_bl = bl; }
                if (bl) nk_label_colored(ctx, "B held: the original, at the same size", NK_TEXT_LEFT, GOLD);
                else { snprintf(lab, sizeof lab, "As it will be in the game (%d x %d)", s->rw, s->rh); nk_label_colored(ctx, lab, NK_TEXT_LEFT, DIM); }
                nk_layout_row_static(ctx, (float)(S.pv_h ? S.pv_h : 192), S.pv_w ? S.pv_w : 192, 1); pb = nk_widget_bounds(ctx);
                if (bl) nk_image(ctx, nkimg(S.pv_orig, S.pv_w, S.pv_h)); else if (S.pv_small) nk_image(ctx, nkimg(S.pv_small, S.pv_w, S.pv_h)); else nk_spacing(ctx, 1);
                if (nk_input_is_mouse_hovering_rect(&ctx->input, pb)) nk_ext_tooltip(ctx, "Hold B: the original takes this place at the same size (to check pose and colours).");
            }
            {   int was = S.show_flags;      /* 6.4: its own row, off by default; a look only, the sprite is not changed */
                s_check(ctx, "Mark lone pixels and uneven steps", &S.show_flags);
                if (was != S.show_flags) { S.pv_for = -1; settings(1); }
                if (S.show_flags) { snprintf(lab, sizeof lab, S.pv_nflags ? "%d marked in gold (to look at; nothing is changed)" : "nothing to mark", S.pv_nflags);
                    nk_layout_row_dynamic(ctx, 18, 1); nk_label_colored(ctx, lab, NK_TEXT_LEFT, DIM); } }
            {   /* what the model was given: the original, or the upright picture */
                int up = s->src == FROM_UP && S.pv_up, bl = S.blink && S.pv_orig && S.pv_small;
                nk_layout_row_dynamic(ctx, 20, 1); nk_label_colored(ctx, bl ? "B held: the chosen sprite" : up ? "The upright picture it was given" : "The original", NK_TEXT_LEFT, bl ? GOLD : DIM);
                nk_layout_row_static(ctx, 192, 192, 1);
                if (bl) nk_image(ctx, nkimg(S.pv_small, S.pv_w, S.pv_h)); else if (up) nk_image(ctx, nkimg(S.pv_up, 192, 192)); else if (S.pv_orig) nk_image(ctx, nkimg(S.pv_orig, 192, 192));
            }
            nk_layout_row_dynamic(ctx, 20, 1); nk_label_colored(ctx, "The model's drawing", NK_TEXT_LEFT, DIM);
            nk_layout_row_static(ctx, 192, 192, 1); if (S.pv_draw) nk_image(ctx, nkimg(S.pv_draw, 192, 192));
            keep_rows(ctx, busy, 0);   /* Undo (this session only), After Keep, indexed PNG */
        } else {
            nk_label_colored(ctx, "Click a picture to choose it (or the arrow keys).", NK_TEXT_LEFT, DIM);
            keep_rows(ctx, busy, 1);
            nk_layout_row_dynamic(ctx, 20, 1); nk_label_colored(ctx, "The original", NK_TEXT_LEFT, DIM);
            nk_layout_row_static(ctx, 192, 192, 1); if (S.pv_orig) nk_image(ctx, nkimg(S.pv_orig, 192, 192));
        }
        }
        nk_group_end(ctx);
    }
    nk_layout_row_end(ctx);
    {   /* a text box or a number being typed in: the keys go to it, not to the window's actions */
        struct nk_window *w = ctx->current;
        S.typing = S.find_typing || (w && (w->edit.active || w->property.active));
    }
    nk_end(ctx);
    return 1;
}

/* the window moved to a monitor of another scale: every picture made again at the new whole zoom (review 4, P2-2).
   The item's pictures from the copies kept in memory, the shots on their next frame, Compare and the preview anew. */
