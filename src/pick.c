/* pick.c: voxup's window: an item's sprite redrawn by image models with random seeds, one of them chosen and kept.
   Folders: voxup.ini beside the exe (voxup.ini.example).

     voxup                         the window: load an item, draw a round (the models and counts set in the window, random
                                   seeds), new seeds as often as wanted, pick one, Keep -> NNN.png in voxup.ini's game folders
     voxup IN.raw OUT.raw ...      retired 2026-12-02 (the old voxel upscaler, kept in old\voxup.c): says so, exit code 2
     voxup --to32 DRAWING.png ITEM OUT.png      one drawing to the 32 x 32 sprite (the window's own step; for checks)
     voxup --upright SPRITE.png OUT.png [turn= style= slim= outline= big=]   the sprite stood upright at 32 x 32
     voxup --selftest SHOT.bmp [ITEM] [--get ID] [--draw ID N [ID N ...]] [--keep [--keep-pick N] [--undo]] [--credits] [--find T] [--redraw N] [--key CODE] [--keys-open]   the window off screen (never
                                   shown): optionally gets a model, draws for real, then writes the window's picture
     voxup --models                the model list: which are ready, what each still needs
     voxup --replay SETDIR ITEM [--out FILE]   a kept sprite made again from its drawing and Keep's recipe: its SHA-256,
                                   equal to the kept file or not (--replayall SETDIR [--out DIR]: every kept item)
     voxup --face guicy            the window drawn by GUICy instead of Nuklear (also voxup.ini face = guicy; --face nuklear:
                                   the standard one). Works with --selftest too: the shot is then GUICy's picture

   The models are data: models\models.txt + one ComfyUI API graph each (written after ComfyUI's own workflow
   templates). A missing model is downloaded from its links into ComfyUI's models folder when Get is pressed.

   ComfyUI runs hidden (no window, no browser), started from its command line on voxup.ini's port (8189 if not set);
   jobs go over its local HTTP API. If one is already running there it is used and
   left running; one voxup started is stopped when voxup closes (and by a job object if voxup dies).
   Everything voxup makes goes to the work folder (voxup.ini; out\pick beside the exe if not set): NNN\ (in.png, MODEL-sSEED.png drawings, -32.png sprites,
   rounds.txt, desc.txt, kept.txt), keep.txt (every keep), backup\ (a game picture before it was replaced), comfy.log. */
#define WIN32_LEAN_AND_MEAN
#define _CRT_RAND_S
#include <windows.h>
#include <winhttp.h>
#include <shlobj.h>
#include <shellapi.h>
#include <commdlg.h>
#include <bcrypt.h>
#include <wincred.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <ctype.h>
#include "nk_conf.h"
#include "third_party/nuklear.h"
#include "third_party/nuklear_gdi.h"
#include "nk_ext.h"
#include "third_party/guicy.h"     /* GUICy: the window's second face (pick\gy_face.c); its code is compiled in gy_impl.c */
#include "third_party/stb_image.h"
#include "third_party/stb_image_write.h"
#include "vlog.h"
#include "embed.h"
#include "shrink.h"
#include "upright.h"
/* the built-in engine (stable-diffusion.cpp, built in with -DVOXUP_SD): models drawn inside voxup, no ComfyUI */
#ifdef VOXUP_SD
#include "stable-diffusion.h"
#define SD_BUILT 1
#else
#define SD_BUILT 0
#endif

HDC nk_gdi_memdc(void);
HBITMAP nk_gdi_membitmap(void);
/* the window's face: 0 Nuklear (the standard one), 1 GUICy (voxup --face guicy, or voxup.ini face = guicy). Everything
   but the drawing and the layout is shared; the GUICy face is pick\gy_face.c, gy_settings.c and gy_frame.c */
static int FACE;
static int GYF_WAKE;                        /* the GUICy face: voxup has news to show (a status line): draw a frame */
static void gyf_forget(HBITMAP b);          /* the GUICy face: a new bitmap, so no older picture is shown for its handle */

/* ---------------------------------------------------------------- where things are */
/* every folder comes from voxup.ini beside the exe (voxup.ini.example says what each one is) */
static char P_SPRITES[MAX_PATH], P_NAMES[MAX_PATH], P_DESC[4][MAX_PATH], P_ENLARGED[MAX_PATH], P_COMFY[MAX_PATH], P_YAML[MAX_PATH], P_SHARED[MAX_PATH];
static char P_UPRIGHT[4][MAX_PATH]; static int N_UPRIGHT;
static char P_PALETTE[MAX_PATH];     /* voxup.ini palette = : a palette file for Colours: A palette (B8) */     /* upright = folders of NNN.png, 32 x 32, the item stood upright */
static char P_GAME[4][MAX_PATH]; static int N_DESC, N_GAME, PORT = 8189, ITEMS_MAX = 512, GAME_MAX = 32;
static char SKIP[512];                      /* items left out of the list (voxup.ini skip = ...) */
static const char *GAMEDIRS[4]; static char GAMETAG[4][16];

#define BG "a flat, even, solid bright magenta background (pure pink-purple, the same everywhere; the item itself has no " \
           "magenta in it and no pink glow on it)"
/* the standard prompts: "draw" (describe and draw anew) and "edit" (an instruction); {d} = what the item is */
static const char *KLEIN_T = "This is a tiny, rough picture of an item from a fantasy dungeon game. It is {d}. Draw a new, richly "
    "detailed picture of this same item, laid out exactly as in the picture: the same pose, direction and proportions. Match "
    "the original picture's colours exactly: every part keeps the colour it has there, and no other colours are added. "
    "Hand-painted, crisp and clean, alone on " BG ", no shadow on the ground, no text, no border.";
static const char *KONTEXT_T = "This is a rough picture of an item from a fantasy dungeon game. It is {d}. Redraw it as a new, "
    "richly detailed hand-painted game item, laid out exactly as in the picture: the same pose, direction, size and "
    "proportions. Keep the picture's colours: every part keeps the colour it has there. Crisp and clean, alone on " BG
    ", no shadow on the ground, no text, no border.";
/* "tags": Stable Diffusion's kind of prompt (short phrases), for models that repaint the item's picture */
static const char *SD_T = "pixel art, game item icon, {d}, single item, centered, crisp clean pixels, bold dark outline, "
    "flat solid bright magenta background, no text, no border";
static const char *std_prompt(int kind) { return kind == 1 ? KONTEXT_T : kind == 2 ? SD_T : KLEIN_T; }

/* ---------------------------------------------------------------- small helpers */
static char WORK[MAX_PATH];                 /* out\pick beside the exe */
static int INBOX_ON; static char INBOX_SET[MAX_PATH];    /* the inbox set is shown (Q4); its folder, out\inbox-set */
static const char *win_work(void);          /* pick/inbox.c: the game set's work folder, also while the inbox set is shown */
static char EXEDIR[MAX_PATH];               /* the folder voxup.exe is in: voxup.ini is there */
static char MODELS[MAX_PATH];               /* voxup.ini models = (else models beside the exe): models.txt and one ComfyUI graph per model */

static void *xmalloc(size_t n) { void *p = malloc(n ? n : 1); if (!p) { vlog(VLOG_ERR, "mem", "out of memory (%u bytes)", (unsigned)n); exit(3); } return p; }
static int exists(const char *p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
static void mkdirs(const char *p) {
    char b[MAX_PATH]; size_t i, n = strlen(p);
    if (n >= sizeof b) return;
    memcpy(b, p, n + 1);
    for (i = 3; i <= n; i++) if (b[i] == '\\' || b[i] == 0) { char c = b[i]; b[i] = 0; CreateDirectoryA(b, NULL); b[i] = c; }
}
static char *read_all(const char *p, size_t *len) {
    FILE *f = fopen(p, "rb"); long n; char *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    b = xmalloc((size_t)n + 1);
    if (n > 0 && fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f); b[n] = 0; if (len) *len = (size_t)n; return b;
}
/* written whole or not at all (MCP review 12-02, item 8): NAME.tmp first, then moved over NAME, so a crash or a power
   cut mid-write never leaves NAME half written. When anything fails the old NAME stays as it was; a NAME.tmp left
   behind is replaced by the next write */
static int write_all(const char *p, const void *d, size_t n) {
    char t[MAX_PATH + 8]; FILE *f; int ok;
    snprintf(t, sizeof t, "%s.tmp", p);
    if (!(f = fopen(t, "wb"))) { vlog(VLOG_ERR, "file", "could not write %s: %s", t, vlog_errno()); return 0; }
    ok = fwrite(d, 1, n, f) == n; ok &= fflush(f) == 0; ok &= fclose(f) == 0;
    if (!ok) { vlog(VLOG_ERR, "file", "could not write %s: %s (%s kept as it was)", t, vlog_errno(), p); return 0; }
    errno = 0;      /* vlog_errno then names the move's own reason */
    if (!MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        vlog(VLOG_ERR, "file", "could not put %s in place of %s: %s (%s kept as it was)", t, p, vlog_errno(), p); return 0; }
    return 1;
}
/* one entry on top of an undo stack (keeps, setting changes, culls; 64 each): when full the oldest falls off.
   Returns the new entry's index (MCP review 12-02, item 11: was written out three times) */
static int undo_push(void *stack, int *n, size_t size, int cap) {
    if (*n == cap) { memmove(stack, (char *)stack + size, size * (size_t)(cap - 1)); (*n)--; }
    return (*n)++;
}
#define UNDO_PUSH(a, n) undo_push((a), &(n), sizeof (a)[0], (int)(sizeof (a) / sizeof (a)[0]))
/* one line added at the end. A file whose last line was cut off (a crash in the middle of an add) gets that line ended
   first, so the new line never joins it ("0 erniet 12" + "1 erniet 345" would read as seed 121) */
static void append_line(const char *p, const char *line) {
    FILE *f = fopen(p, "a+b"); int last = '\n';
    if (!f) { vlog(VLOG_ERR, "file", "could not add to %s: %s", p, vlog_errno()); return; }
    if (fseek(f, -1, SEEK_END) == 0) last = fgetc(f);     /* an empty file has no last byte: nothing to end */
    fseek(f, 0, SEEK_END);
    if (last == '\r') fputs("\n", f);
    else if (last != '\n' && last != EOF) { fputs("\r\n", f); vlog(VLOG_WARN, "file", "%s: its last line had no end (cut off?): ended it before adding", p); }
    fputs(line, f); fputs("\r\n", f); fclose(f);
}
typedef struct { unsigned char *p; size_t n, cap; } Buf;
static void buf_add(Buf *b, const void *d, size_t n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->p = realloc(b->p, b->cap); if (!b->p) { vlog(VLOG_ERR, "mem", "out of memory"); exit(3); } }
    memcpy(b->p + b->n, d, n); b->n += n; b->p[b->n] = 0;
}
static void buf_str(Buf *b, const char *s) { buf_add(b, s, strlen(s)); }
static void png_cb(void *ctx, void *d, int n) { buf_add((Buf *)ctx, d, (size_t)n); }

#include "pick/shrinkcli.c"
#include "pick/comfy.c"
/* ---------------------------------------------------------------- the state */
enum { ST_EMPTY, ST_WAIT, ST_DRAW, ST_DONE, ST_FAIL, ST_STOP };
/* a shot: its sprite as the settings make it (res, rw x rh, made with settings generation gen), the drawing kept in memory
   while its round is shown (drw), the window's picture of it (bm, of generation bmgen) */
/* src: what the model was given, so the drawing is shrunk into that picture's box (FROM_UP: the upright one) */
enum { FROM_TOOL, FROM_UP, FROM_ORIG };
typedef struct { int model; unsigned seed; int src; volatile int st; unsigned char *res; int rw, rh; volatile LONG gen; HBITMAP bm; LONG bmgen;
                 unsigned char *drw; int dw, dh; char err[200];
                 int hid;             /* hid: thrown out with N (no new one drawn): an empty cell until Ctrl+Z or the item is loaded again */
                 double gcx, gcy; int gstars;   /* its sprite's grid snap (ShrinkCtx's grid_*), with res */
                 unsigned rver, gver; int guess;    /* rver: res made again (set_res); guess: S's score of res, made at gver */
                 LONG dseq; } Shot;                 /* dseq: drw's load number, new for every drawing read (its kept cut-out, CUTS) */
#define MAXSHOT 40
typedef struct { int n; Shot s[MAXSHOT]; } Round;
#define MAXR 200
/* a model of models.txt: its graph, the files it needs, how many pictures a round, its prompt */
#define MAXM 48
#define MAXF 6
typedef struct { char dir[32], name[112], url[512], sha[65]; long long size; } MFile;     /* sha: its SHA-256 (hex), checked after Get */
/* the built-in engine's lines of a model ("sd ctx KEY VALUE", "sd img KEY VALUE"): where 'c' context, 'i' each picture */
#define MAXSD 24
typedef struct { char where, key[64], val[600]; } SdLine;
typedef struct {
    char id[24], name[40], note[240]; int edit; char *graph; MFile f[MAXF]; int nf;
    char licu[4][200], licn[4][80]; int nlic, licrev, gated, recommended;     /* its files' licences (asked once before Get; licence_rev N > 1 asks again); needs a login; the one to get first */
    int n, ready; char prompt[4096];
    /* the built-in engine: its lines; how the item's picture goes in (1 a reference picture, 2 the start picture, so
       strength says how much may change); a LoRA (models.txt "sd lora DIR NAME") at lora_w % */
    SdLine sd[MAXSD]; int nsd, sdimage, strength, has_lora, lora_w; char lora[MAX_PATH];
    char xlora[3][MAX_PATH]; int xlora_w[3], nxlora;     /* more "sd lora" lines: added at their own strength (2026-11-22) */
    char shrink[240];     /* models.txt "shrink KEY=VALUE ...": set over the user's settings for this model's drawings only (Iris, 2026-12-02) */
} Model;
static struct {
    int list[512], nlist, pos;                 /* the items with a 16 x 16 original, minus voxup.ini's skip list */
    char name[512][48]; char *desc[512]; unsigned char kept[512];
    int item;
    Round *r; int nr, cur, sel;                 /* the item's rounds, the one shown, the chosen shot (-1) */
    char descbuf[4096];                         /* what it is */
    Model m[MAXM]; int nm, pmodel;
    ShrinkOpt opt; volatile LONG optgen;        /* the shrink settings (shrink.h) and their generation */
    unsigned char pal[256 * 3]; int npal;       /* C_PALETTE's colours (palette_apply), under cs: each shrink job copies them (job_ctx) */
    volatile LONG rs_busy, rs_abort; int tab;   /* the reshaping thread; the right panel: 0 chosen, 1 settings */              /* the models; the one whose prompt is shown */
    volatile LONG dl_busy, dl_stop; int dl_model; volatile LONGLONG dl_done, dl_total; char dl_msg[300];
    volatile LONG dl_ready;                     /* model + 1 when a Get just finished: the window thread sets its count */
    unsigned char orig[16 * 16 * 4], tool[32 * 32 * 4], up[32 * 32 * 4];
    unsigned char upfit[16 * 16 * 4];           /* the upright picture's box at 16 x 16, in the original's colours */
    unsigned char upfit32[32 * 32 * 4];         /* the same box at 32 x 32, exact (not snapped to the 16 grid; A17) */
    int has_up, from;                           /* an upright picture found; what the models are given (FROM_*) */
    /* the upright picture: hand-made (an upright = folder) or made here (NNN\upright.png, settings in NNN\upright.txt) */
    int up_hand, up_mode, up_style, up_slim;    /* UPM_*, 0 classic / 1 centred, UP_SLIM_* */
    double up_turn; char up_note[80];           /* the turn it was made with; why there is none */
    HBITMAP bm_orig, bm_tool, bm_up, pv_up, pv_draw, pv_small, pv_orig; int pv_for, pv_w, pv_h; LONG pv_gen;
    int show_flags, pv_nflags;                  /* 6.4: mark lone pixels and uneven steps on the chosen sprite; how many */
    int keep_indexed;                           /* A2: Keep writes an indexed PNG (pick.ini keep_indexed=1; off by default) */
    int blink;                                  /* B held: the chosen sprite and the original swap places (review 15) */
    HBITMAP bm_mini;                            /* the original at 32 x 32, in each picture's corner */
    int undo_item, undo_had[4]; char undo_stamp[32];   /* the keep being undone: the item, which game pictures it replaced */
    struct UndoE { int kind, item, had[4], own; char stamp[32]; ShrinkOpt opt; unsigned seq; int set; } undo[64], sundo[64]; int nundo, nsundo;   /* keeps; setting changes (review 12-02: own stack) */
    struct { int item, round, k, model; unsigned seed, seq; int set; } cull[64]; int ncull; unsigned useq;
    /* set: INBOX_ON when the entry was made; Ctrl+Z refuses an entry of the other set (the folders differ: review 12-02) */   /* N's throw-outs: their own undo stack, so
                                                    they never push a keep off the other one; seq orders the two for Ctrl+Z */   /* own: the item's own settings were changed */   /* B5: 1 a keep, 2 the settings before a change */
    char keptinfo[200];
    volatile LONG busy, stop; int drawing_round;
    CRITICAL_SECTION cs; char status[600];
    HWND wnd; HANDLE comfy, job; int upitem; char upname[128]; unsigned long long uphash;   /* the picture ComfyUI has: its item (-1: none), name, pixels' hash */
    int engine; char sdstep[40];                /* 0: models with sd lines drawn by the built-in engine, 1: all by ComfyUI */
    /* 2026-11-21, fewer clicks: keys (none while a text box is typed in), the item filter, the queue, presets,
       the item's own settings, the Compare tab, each picture's progress */
    int typing, find_focus, find_typing, auto_next; char find[48]; signed char tilt[512];   /* tilt: -1 not measured */
    int desc_made; const char *desc_word;
    char problem[400]; int prob_seen;          /* the last WARN/ERR, shown under the status until clicked (review A11) */      /* the upright description was made from the other; a tilt word left in it */
    int queue[512], nq, qrun;                   /* items to draw a round of, in turn (work\queue.txt) */
    int own_opt; ShrinkOpt gopt; int opt_loaded; /* the item has its own settings (NNN\shrink.txt); everyone else's */
    char pname[16][32], pset[16][400]; int np, nbuiltin; char newpreset[32]; unsigned char phid[16];   /* phid: a Compare-only preset (not on the bar, no F key) */
    int cmp_for; LONG cmp_gen; HBITMAP cmp_bm[17], cmp_bm1[17]; int cmp_w[17], cmp_h[17], cmp_w1[17], cmp_h1[17];   /* ...; bm1: the same at 1x (A17) */ char cmp_score[17][64];
    volatile LONG sd_step, sd_steps; DWORD draw_t0; DWORD avg_ms[MAXM]; int nkeeps;
    int show_get, nget, unfocus; WINDOWPLACEMENT wp; int have_wp;   /* models to get shown; Esc in a text box; the window's place */
    /* the side panels' widths: wanted (pick.ini split=), shown; a divider dragged; the grid's columns; the panels'
       inner widths */
    int want[2], split[2], drag, drag_w, cur_we, per; float drag_x; int inl, ing, inr;
    int empty; char empty_msg[400];             /* no sprites yet: the window asks for the folder (one exe) */
    int lic_ask, need_token; char tok[256];     /* Get waits for the licence click (model + 1); a Hugging Face token asked for (never saved in a file or log) */
    float ui;                                   /* the window's scale: its monitor's DPI / 96 (B9) */
    unsigned folds; int keys_open; int fold[2];   /* ...; a side panel folded to a strip (0 left, 1 right; pick.ini fold=) */              /* Settings sections folded (bit per section); the key list shown */
    unsigned prob_gone[32]; int nprob_gone; float prob_gap; struct nk_rect prob_rect;   /* Problem texts clicked away (not shown again); the room it kept */
    /* Settings > Extras (2026-12-04): each one off in pick.ini (extra_sort=0, extra_pins=0, written only when off).
       sorted: S, the grid in best-guess order (never saved: every start shows the drawn order). The pins: P, up to 8
       chosen shots of the item kept in a strip (NNN\pins.txt "ROUND MODEL SEED"); bm/grey: its 32 x 32 sprite */
    int x_sort_off, x_pins_off, sorted;
    /* H (the set report, WORK\report.html) and T (the triage sheet): Extras too (extra_report=0, extra_triage=0 when off) */
    int x_report_off, x_triage_off;
    struct Pin { int round; char mid[24]; unsigned seed; HBITMAP bm, grey; int file; DWORD chk; } pin[8]; int npin;
} S;
/* drawn inside voxup: the built-in engine is in this voxup, the model has its lines, and the engine is chosen (or the
   model has no ComfyUI graph) */
static int use_sd(int m) { return SD_BUILT && S.m[m].nsd > 0 && (S.engine == 0 || !S.m[m].graph); }

static void status(const char *fmt, ...) {
    va_list a; char b[600];
    va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    EnterCriticalSection(&S.cs); strcpy(S.status, b); LeaveCriticalSection(&S.cs);
    vlog(VLOG_INFO, "pick", "%s", b);
    if (S.wnd) PostMessageA(S.wnd, WM_APP, 0, 0);
}
static void itemdir(int item, char *o, int n) { snprintf(o, (size_t)n, "%s\\%03d", WORK, item); }
static void shotpath(int item, const Shot *s, int small, char *o, int n) {
    char d[MAX_PATH]; itemdir(item, d, sizeof d);
    snprintf(o, (size_t)n, "%s\\%s-s%u%s.png", d, S.m[s->model].id, s->seed, small == 2 ? "-32u" : small ? "-32" : "");
}

/* the self-test's --bench (pick/bench.c): how much work the window did, counted where it is done: drawings read from
   disk, Find answers worked out, imported.txt reads, free-number probes, 1024 x 1024 PNGs encoded */
static volatile LONG BN_DRWLOAD, BN_FIT, BN_IMPREAD, BN_PROBE, BN_PNGENC;
#include "pick/models.c"
#include "pick/presets.c"
#include "pick/worker.c"
#include "pick/engine.c"
#include "pick/keep.c"
#include "pick/replay.c"
#include "pick/actions.c"
#include "pick/get.c"
#include "pick/settings_ui.c"
#include "pick/inbox.c"
#include "pick/frame.c"
#include "pick/overview.c"
#include "pick/report.c"
#include "pick/triage.c"
static void remake_pics(void) {
    int i, j, tool = S.bm_tool != NULL;
    if (S.empty) return;
    if (S.bm_orig) DeleteObject(S.bm_orig); if (S.pv_orig) DeleteObject(S.pv_orig); if (S.bm_mini) DeleteObject(S.bm_mini);
    if (S.bm_tool) DeleteObject(S.bm_tool); if (S.bm_up) DeleteObject(S.bm_up); if (S.pv_up) DeleteObject(S.pv_up);
    S.bm_orig = mkbmp(S.orig, 16, 16, 6, 0); S.pv_orig = mkbmp(S.orig, 16, 16, 12, 0); S.bm_mini = mkbmp(S.orig, 16, 16, 2, 0);
    S.bm_tool = tool ? mkbmp(S.tool, 32, 32, 3, 0) : NULL;
    S.bm_up = S.has_up ? mkbmp(S.up, 32, 32, 3, 0) : NULL; S.pv_up = S.has_up ? mkbmp(S.up, 32, 32, 6, 0) : NULL;
    EnterCriticalSection(&S.cs);
    for (i = 0; i < S.nr; i++) for (j = 0; j < S.r[i].n; j++) S.r[i].s[j].bmgen = S.r[i].s[j].gen - 1;
    LeaveCriticalSection(&S.cs);
    S.cmp_for = -1; S.pv_for = -1;
    if (OV.open) ov_build();       /* the kept-set page's pictures at the new scale too */
    vlog(VLOG_INFO, "dpi", "pictures made again at scale %.2f", S.ui);
}
static int DPI_REDO;      /* set by WM_DPICHANGED, taken by the window's loop */

static LRESULT CALLBACK wndproc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_DESTROY) { S.wp.length = sizeof S.wp; S.have_wp = GetWindowPlacement(w, &S.wp) != 0; PostQuitMessage(0); return 0; }
    if (m == WM_APP) { GYF_WAKE = 1; return 0; }
    if (m == WM_SETCURSOR && !FACE && LOWORD(lp) == HTCLIENT && (S.cur_we || S.drag)) { SetCursor(LoadCursor(NULL, IDC_SIZEWE)); return TRUE; }   /* over a divider */
    if (m == WM_TIMER && FACE && wp == 8) { if (S.busy || S.dl_busy || S.rs_busy) GYF_WAKE = 1; return 0; }   /* the GUICy face: a drawing's progress */
    if (m == WM_DPICHANGED && !FACE) {     /* moved to a monitor of another scale (B9) */
        RECT *r = (RECT *)lp; S.ui = HIWORD(wp) / 96.0f; nk_gdi_set_scale(S.ui); DPI_REDO = 1;
        vlog(VLOG_INFO, "dpi", "the window's scale: %.2f (%u DPI)", S.ui, (unsigned)HIWORD(wp));
        SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0;
    }
    if (m == WM_GETMINMAXINFO) {   /* never smaller than the three panels at their least (Draw, Keep and the original stay in sight) */
        RECT r = { 0, 0, (LONG)(WIN_MIN_W * (S.ui > 0 ? S.ui : 1)), (LONG)(WIN_MIN_H * (S.ui > 0 ? S.ui : 1)) }; MINMAXINFO *mi = (MINMAXINFO *)lp;
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
        mi->ptMinTrackSize.x = r.right - r.left; mi->ptMinTrackSize.y = r.bottom - r.top; return 0;
    }
    if (m == WM_CLOSE && S.busy) {
        InterlockedExchange(&S.stop, 1);
#if SD_BUILT
        if (SDX_DRAWING && SDX) sd_cancel_generation(SDX, SD_CANCEL_ALL);     /* not a 10 s wait for the picture (review A16) */
#endif
    }
    if ((m == WM_KEYUP && wp == 'B') || m == WM_KILLFOCUS) { if (S.blink) GYF_WAKE = 1; S.blink = 0; }     /* B let go (or the window left): back in place (both faces) */
    if (m == WM_KEYDOWN && wp == VK_RETURN && GetKeyState(VK_CONTROL) < 0 && FACE) { if (!S.busy) start_round(); return 0; }   /* GUICy face: Ctrl+Enter draws, even while typing */
    if (FACE) return gy_event(w, m, (uintptr_t)wp, (intptr_t)lp) ? 0 : DefWindowProcW(w, m, wp, lp);   /* the GUICy face: its input and painting; the keys come back in gyf_keys */
    /* every key through the one key table (pick/actions.c): Ctrl+Enter and Esc also while typing; F10 comes as a system key */
    if ((m == WM_KEYDOWN || (m == WM_SYSKEYDOWN && wp == VK_F10)) && hotkey((int)wp)) return 0;
    if (nk_gdi_handle_event(w, m, wp, lp)) return 0;
    return DefWindowProcW(w, m, wp, lp);
}
static void save_bmp(const char *path, int W, int H) {      /* the window's real pixels (scaled, B9) */
    BITMAPINFO bi; BITMAPFILEHEADER fh; int row = (W * 3 + 3) & ~3; unsigned char *px = xmalloc((size_t)row * H); FILE *f;
    memset(&bi, 0, sizeof bi); bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    GetDIBits(nk_gdi_memdc(), nk_gdi_membitmap(), 0, (UINT)H, px, &bi, DIB_RGB_COLORS);
    memset(&fh, 0, sizeof fh); fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof(BITMAPINFOHEADER); fh.bfSize = fh.bfOffBits + (DWORD)(row * H);
    if ((f = fopen(path, "wb"))) { fwrite(&fh, sizeof fh, 1, f); fwrite(&bi.bmiHeader, sizeof(BITMAPINFOHEADER), 1, f); fwrite(px, (size_t)row, (size_t)H, f); fclose(f); }
    else vlog(VLOG_ERR, "selftest", "could not write %s: %s", path, vlog_errno());
    free(px);
}
/* the window's settings: ONE pick.ini, in the game set's work folder, also while the inbox set is shown (WORK is the
   inbox's then, and startup reads only the game's: a change made there was lost; review 12-03, w1a item 3). item= is
   the game's item. An item's own settings stay in its own set (NNN shrink.txt) */
static void settings(int save) {
    char p[MAX_PATH], *t, *q; snprintf(p, sizeof p, "%s\\pick.ini", win_work());
    int i, m, any = 0;
    if (save) {       /* item=NNN, then n.ID=N: how many pictures each model draws */
        Buf b = { 0 }; char l[80];
        snprintf(l, sizeof l, "item=%d\r\n", INBOX_ON ? GAME_PATHS.item : S.item); buf_str(&b, l);
        const ShrinkOpt *g = S.own_opt ? &S.gopt : &S.opt;      /* the common settings (an item's own are in its folder) */
        if (S.own_opt) item_opt_save(S.item);
        for (i = 0; SHRINK_KEYS[i]; i++) { int v; shrink_get(g, SHRINK_KEYS[i], &v); snprintf(l, sizeof l, "shrink.%s=%d\r\n", SHRINK_KEYS[i], v); buf_str(&b, l); }
        snprintf(l, sizeof l, "auto_next=%d\r\ntab=%d\r\nshow_get=%d\r\nflags=%d\r\n", S.auto_next, S.tab, S.show_get, S.show_flags); buf_str(&b, l);
        if (S.keep_indexed) buf_str(&b, "keep_indexed=1\r\n");     /* written only when on: pick.ini stays as before A2 otherwise */
        if (S.x_sort_off) buf_str(&b, "extra_sort=0\r\n");         /* Settings > Extras: written only when off */
        if (S.x_pins_off) buf_str(&b, "extra_pins=0\r\n");
        if (S.x_report_off) buf_str(&b, "extra_report=0\r\n");
        if (S.x_triage_off) buf_str(&b, "extra_triage=0\r\n");
        if (S.have_wp) { RECT r = S.wp.rcNormalPosition; snprintf(l, sizeof l, "window=%ld,%ld,%ld,%ld,%d\r\n", r.left, r.top, r.right, r.bottom, S.wp.showCmd == SW_SHOWMAXIMIZED); buf_str(&b, l); }
        for (m = 0; m < S.nm; m++) { snprintf(l, sizeof l, "n.%s=%d\r\n", S.m[m].id, S.m[m].n); buf_str(&b, l); }
        for (m = 0; m < S.nm; m++) if (S.m[m].sdimage == 2) { snprintf(l, sizeof l, "strength.%s=%d\r\n", S.m[m].id, S.m[m].strength); buf_str(&b, l); }
        for (m = 0; m < S.nm; m++) if (S.m[m].has_lora) { snprintf(l, sizeof l, "lora.%s=%d\r\n", S.m[m].id, S.m[m].lora_w); buf_str(&b, l); }
        snprintf(l, sizeof l, "engine=%d\r\nsplit=%d,%d\r\nfolds=%u\r\nkeys=%d\r\nfold=%d,%d\r\n", S.engine, S.want[0], S.want[1], S.folds, S.keys_open, S.fold[0], S.fold[1]); buf_str(&b, l);
        write_all(p, b.p, b.n); free(b.p); return;
    }
    for (m = 0; m < S.nm; m++) S.m[m].n = !strcmp(S.m[m].id, "klein") || !strcmp(S.m[m].id, "kontext") ? 10 : 0;
    if (!(t = read_all(p, NULL))) {      /* no pick.ini yet: the first one or two models on this computer draw 10 each */
        for (m = 0; m < S.nm; m++) any += S.m[m].ready ? S.m[m].n : 0;
        if (!any) for (m = 0; m < S.nm; m++) if (S.m[m].ready) { S.m[m].n = 10; if (++any == 2) break; }
        start_set(&S.opt);      /* and the shrink starts from the start settings (only here: a pick.ini keeps its own) */
        return;
    }
    if ((q = strstr(t, "item="))) { int k = atoi(q + 5); for (i = 0; i < S.nlist; i++) if (S.list[i] == k) S.pos = i; }
    for (m = 0; m < S.nm; m++) {
        char k[40]; snprintf(k, sizeof k, "\nn.%s=", S.m[m].id);
        if ((q = strstr(t, k))) S.m[m].n = atoi(q + strlen(k));
        else if (!strcmp(S.m[m].id, "klein") && (q = strstr(t, "\nklein="))) S.m[m].n = atoi(q + 7);       /* 2026-11-20's pick.ini */
        else if (!strcmp(S.m[m].id, "kontext") && (q = strstr(t, "\nkontext="))) S.m[m].n = atoi(q + 9);
        if (S.m[m].n < 0 || S.m[m].n > 20) S.m[m].n = 0;
        snprintf(k, sizeof k, "\nstrength.%s=", S.m[m].id); if ((q = strstr(t, k)) && atoi(q + strlen(k)) >= 5 && atoi(q + strlen(k)) <= 100) S.m[m].strength = atoi(q + strlen(k));
        snprintf(k, sizeof k, "\nlora.%s=", S.m[m].id); if ((q = strstr(t, k)) && atoi(q + strlen(k)) >= 0 && atoi(q + strlen(k)) <= 200) S.m[m].lora_w = atoi(q + strlen(k));
        any += S.m[m].ready ? S.m[m].n : 0;
    }
    if (!any) for (m = 0; m < S.nm; m++) if (S.m[m].ready) { S.m[m].n = 10; if (++any == 2) break; }
    if ((q = strstr(t, "\nengine="))) S.engine = atoi(q + 8) == 1;
    if ((q = strstr(t, "\nfolds="))) S.folds = (unsigned)strtoul(q + 7, NULL, 10);
    if ((q = strstr(t, "\nkeys="))) S.keys_open = atoi(q + 6) == 1;
    if ((q = strstr(t, "\nfold="))) { int a = 0, b2 = 0; if (sscanf(q + 6, "%d,%d", &a, &b2) == 2) { S.fold[0] = a == 1; S.fold[1] = b2 == 1; } }
    if ((q = strstr(t, "\nsplit="))) { int a, b2; if (sscanf(q + 7, "%d,%d", &a, &b2) == 2) {     /* fitted to the least widths (review 2, P3-8) */
        S.want[0] = a < LEFT_MIN ? LEFT_MIN : a > 3999 ? 3999 : a; S.want[1] = b2 < RIGHT_MIN ? RIGHT_MIN : b2 > 3999 ? 3999 : b2; } }
    if ((q = strstr(t, "\nauto_next="))) S.auto_next = atoi(q + 11) == 1;
    if ((q = strstr(t, "\ntab="))) S.tab = atoi(q + 5) >= 0 && atoi(q + 5) <= 2 ? atoi(q + 5) : 0;
    if ((q = strstr(t, "\nshow_get="))) S.show_get = atoi(q + 10) == 1;
    if ((q = strstr(t, "\nflags="))) S.show_flags = atoi(q + 7) == 1;
    S.keep_indexed = (q = strstr(t, "\nkeep_indexed=")) && atoi(q + 14) == 1;
    S.x_sort_off = (q = strstr(t, "\nextra_sort=")) && atoi(q + 12) == 0;
    S.x_pins_off = (q = strstr(t, "\nextra_pins=")) && atoi(q + 12) == 0;
    S.x_report_off = (q = strstr(t, "\nextra_report=")) && atoi(q + 14) == 0;
    S.x_triage_off = (q = strstr(t, "\nextra_triage=")) && atoi(q + 14) == 0;
    if ((q = strstr(t, "\nwindow="))) { long a, b2, c, d; int mx = 0;
        if (sscanf(q + 8, "%ld,%ld,%ld,%ld,%d", &a, &b2, &c, &d, &mx) >= 4 && c - a >= 600 && d - b2 >= 400) {
            memset(&S.wp, 0, sizeof S.wp); S.wp.length = sizeof S.wp; S.wp.rcNormalPosition.left = a; S.wp.rcNormalPosition.top = b2;
            S.wp.rcNormalPosition.right = c; S.wp.rcNormalPosition.bottom = d; S.wp.showCmd = mx ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL; S.have_wp = 2; } }
    if ((q = strstr(t, "\nown="))) S.opt.colours = atoi(q + 5) == 1 ? C_OWN : C_ORIGINAL;      /* 2026-11-21 morning's pick.ini */
    for (i = 0; SHRINK_KEYS[i]; i++) { char k[48]; snprintf(k, sizeof k, "\nshrink.%s=", SHRINK_KEYS[i]); if ((q = strstr(t, k))) shrink_set(&S.opt, SHRINK_KEYS[i], atoi(q + strlen(k))); }
    free(t);
}

#include "pick/checks.c"
static void scan_items(void) {
    char p[MAX_PATH]; int k;
    S.nlist = 0;
    if (!P_SPRITES[0]) return;
    /* voxup.ini items = and skip = are the game's numbers: the inbox set shows every picture it has (review 12-03, w1a item 2) */
    for (k = 0; k < (INBOX_ON ? 512 : ITEMS_MAX); k++) {
        if (!INBOX_ON && SKIP[k]) continue;
        snprintf(p, sizeof p, "%s\\%03d.png", P_SPRITES, k);
        { int w, h, n; if (!stbi_info(p, &w, &h, &n) || w != 16 || h != 16) continue; }    /* the window works with 16 x 16 originals */
        S.list[S.nlist++] = k;
        itemdir(k, p, sizeof p); strcat(p, "\\kept.txt"); S.kept[k] = (unsigned char)exists(p);
    }
}
/* voxup.ini beside the exe: "key = value" set (the line replaced, else added), the rest of the file as it was */
static void ini_set(const char *key, const char *val) {
    char p[MAX_PATH], *t, *l, *e; Buf b = { 0 }; int done = 0; size_t kn = strlen(key);
    snprintf(p, sizeof p, "%s\\voxup.ini", EXEDIR);
    t = read_all(p, NULL);
    for (l = t; l && *l; l = e) {
        char *q = l; e = strchr(l, '\n'); e = e ? e + 1 : l + strlen(l);
        while (*q == ' ' || *q == '\t') q++;
        if (!done && !strncmp(q, key, kn) && (q[kn] == ' ' || q[kn] == '\t' || q[kn] == '=')) {
            char line[MAX_PATH + 64]; snprintf(line, sizeof line, "%s = %s\r\n", key, val); buf_str(&b, line); done = 1;
        } else { size_t n = (size_t)(e - l); char *c = xmalloc(n + 1); memcpy(c, l, n); c[n] = 0; buf_str(&b, c); free(c); }
    }
    if (!done) { char line[MAX_PATH + 64]; snprintf(line, sizeof line, "%s = %s\r\n", key, val); buf_str(&b, line); }
    if (write_all(p, b.p, b.n)) vlog(VLOG_INFO, "ini", "%s: %s = %s", p, key, val);
    free(b.p); free(t);
}
/* the first start: a voxup.ini with plain words, so the next start finds it (nothing else is needed) */
static void ini_first(void) {
    char p[MAX_PATH], t[2 * MAX_PATH + 900];
    snprintf(p, sizeof p, "%s\\voxup.ini", EXEDIR);
    if (exists(p)) return;
    snprintf(t, sizeof t,
        "# voxup.ini: made by voxup on its first start. Lines are \"key = value\"; # starts a comment.\r\n"
        "# Every key: https://github.com/Balderding/voxup/blob/main/voxup.ini.example (also names =, desc =, comfy =).\r\n"
        "\r\n"
        "# the original sprites, NNN.png (000.png, 001.png ...): voxup asks for this folder\r\n"
        "sprites =\r\n"
        "# where Get puts the model files (several GB each): voxup makes this folder\r\n"
        "model_files = %s\\model-files\r\n"
        "# optional: where Keep also writes NNN.png (may repeat); without it keeps go to out\\pick\\export\r\n"
        "# game = <the game's sprites folder>\r\n", EXEDIR);
    if (write_all(p, t, strlen(t))) vlog(VLOG_INFO, "ini", "first start: wrote %s", p);
}
/* Windows' own folder picker; the self-test gives the answer itself (--pick-folder DIR) */
static int pick_folder(char *out, size_t n) {
    BROWSEINFOW bi; PIDLIST_ABSOLUTE id; wchar_t w[MAX_PATH];
    if (TEST_PICK) { snprintf(out, n, "%s", TEST_PICK); return 1; }
    memset(&bi, 0, sizeof bi); bi.hwndOwner = S.wnd; bi.lpszTitle = L"The folder with your sprites (000.png, 001.png ...)";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (!(id = SHBrowseForFolderW(&bi))) return 0;
    if (!SHGetPathFromIDListW(id, w)) { CoTaskMemFree(id); return 0; }
    CoTaskMemFree(id); WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)n, NULL, NULL); return 1;
}
static void ini_set(const char *key, const char *val);
static void choose_palette(void) {     /* Windows' own file dialog; the choice is kept in voxup.ini palette = (B8) */
    OPENFILENAMEA of; char f[MAX_PATH] = "";
    if (TEST_PICK) snprintf(f, sizeof f, "%s", TEST_PICK);
    else {
        memset(&of, 0, sizeof of); of.lStructSize = sizeof of; of.hwndOwner = S.wnd; of.lpstrFile = f; of.nMaxFile = sizeof f;
        of.lpstrFilter = "Palettes (*.hex;*.gpl;*.txt;*.png)\0*.hex;*.gpl;*.txt;*.png\0All files\0*.*\0"; of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameA(&of)) return;
    }
    snprintf(P_PALETTE, MAX_PATH, "%s", f); ini_set("palette", f); status("Palette: %s", f);
}
static void choose_sprites(void) {
    char d[MAX_PATH]; const unsigned char *c;
    if (!pick_folder(d, sizeof d)) return;
    for (c = (const unsigned char *)d; *c && *c < 128; c++) ;
    if (*c) {   /* the picker gives UTF-8; the files are read with plain (ANSI) names: the folder's short name (review 3, P3-7) */
        wchar_t w[MAX_PATH], sh[MAX_PATH]; char a[MAX_PATH]; const unsigned char *q;
        MultiByteToWideChar(CP_UTF8, 0, d, -1, w, MAX_PATH);
        if (GetShortPathNameW(w, sh, MAX_PATH) && WideCharToMultiByte(CP_ACP, 0, sh, -1, a, sizeof a, NULL, NULL)) {
            for (q = (const unsigned char *)a; *q && *q < 128 && *q != '?'; q++) ;
            if (!*q) { vlog(VLOG_INFO, "pick", "%s is read as %s (its short name)", d, a); snprintf(d, sizeof d, "%s", a); }
        }
        for (c = (const unsigned char *)d; *c && *c < 128; c++) ;
        if (*c) { snprintf(S.empty_msg, sizeof S.empty_msg, "%s has letters voxup cannot read file names with: rename the folder with plain letters (A-Z, 0-9), or copy the sprites to such a folder.", d);
            vlog(VLOG_WARN, "pick", "%s: not plain letters and no short name", d); return; }
    }
    snprintf(P_SPRITES, MAX_PATH, "%s", d); scan_items();
    if (!S.nlist) { snprintf(S.empty_msg, sizeof S.empty_msg, "%s holds no 16 x 16 pictures named 000.png, 001.png ...: choose another folder.", d);
        vlog(VLOG_WARN, "pick", "%s holds no 16 x 16 NNN.png pictures", d); return; }
    ini_set("sprites", d);
    S.empty = 0; S.pos = 0; choose(0);
    status("%d items in %s (saved in voxup.ini). Press Space to draw.", S.nlist, d);
}
static void empty_frame(struct nk_context *ctx, int W, int H) {   /* no sprites yet: one thing to do, said plainly */
    int bw = W < 640 ? W - 40 : 600; struct nk_rect r = nk_rect((float)(W - bw) / 2, (float)(H / 2 - 110), (float)bw, 210);
    if (!nk_begin(ctx, "voxup", nk_rect(0, 0, (float)W, (float)H), NK_WINDOW_NO_SCROLLBAR)) { nk_end(ctx); return; }
    nk_layout_space_begin(ctx, NK_STATIC, (float)(H - 16), 1);
    nk_layout_space_push(ctx, nk_rect(r.x, r.y, r.w, r.h));
    if (nk_group_begin(ctx, "start", NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
        int i, ready = 0; char lab[200];
        for (i = 0; i < S.nm; i++) ready += S.m[i].ready;
        nk_layout_row_dynamic(ctx, 30, 1); nk_label_colored(ctx, "voxup: the models draw your sprites anew, you keep the best", NK_TEXT_CENTERED, GOLD);
        nk_ext_wrap_label(ctx, "First, the folder with your sprites: pictures of 16 x 16 named 000.png, 001.png, 002.png ...", nk_rgb(215, 215, 220), bw - 20);
        nk_layout_row_dynamic(ctx, 44, 1);
        if (button(ctx, "Choose the sprites folder", 1, 1)) choose_sprites();
        if (S.empty_msg[0]) nk_ext_wrap_label(ctx, S.empty_msg, GOLD, bw - 20);
        snprintf(lab, sizeof lab, "%d models known, %d ready to draw%s", S.nm, ready, ready ? "" : " (Get one in the window once the sprites are in)");
        nk_ext_wrap_label(ctx, lab, DIM, bw - 20);
        nk_group_end(ctx);
    }
    nk_layout_space_end(ctx);
    nk_end(ctx);
}
/* per-monitor DPI v2 (Windows 10 1703+; looked up, so an older Windows simply runs unscaled) (B9) */
static void dpi_aware(void) {
    typedef BOOL (WINAPI *SetCtx)(HANDLE); HMODULE u = GetModuleHandleA("user32.dll"); SetCtx f = u ? (SetCtx)(void *)GetProcAddress(u, "SetProcessDpiAwarenessContext") : NULL;
    if (f && !f((HANDLE)(INT_PTR)-4)) vlog(VLOG_INFO, "dpi", "per-monitor DPI v2 not set: %s", vlog_errno());
}
static float dpi_of(HWND w) {
    typedef UINT (WINAPI *GetDpi)(HWND); HMODULE u = GetModuleHandleA("user32.dll"); GetDpi f = u ? (GetDpi)(void *)GetProcAddress(u, "GetDpiForWindow") : NULL;
    UINT d = f && w ? f(w) : 96; return d ? d / 96.0f : 1.0f;
}
#include "pick/gy_face.c"
#include "pick/gy_settings.c"
#include "pick/gy_frame.c"
#include "pick/bench.c"
static int gui(int argc, char **argv) {
    const char *shot = NULL, *test_get = NULL; char *draws[2 * MAXM]; int ndraw = 0, drawn = 0; char *sets[64]; int nsets = 0;
    int test_busy_redraw = 0, test_upload = 0, test_accept = 0, test_contrast = 0, test_dpi = 0, test_quit_loading = 0, test_dpi_move = 0, test_inbox = 0; const char *test_fold = NULL, *test_inbox_dir = NULL; const char *test_from = NULL, *test_split = NULL; int TEV[48][4], ntev = 0, kev = 0;
    int test_churn = 0, test_credits = 0, test_poll = 0, test_switch = 0, test_indexed = 0, test_cull = 0, test_keep = 0, test_undo = 0, test_tab = -1, test_keys_open = 0, test_item = -1, test_redraw = -1, test_keys[8], ntest_keys = 0, test_clk[8][3], ntest_clk = 0, test_kpick[8], ntest_kpick = 0, kpi = 0, test_pin = 0; const char *test_find = NULL, *test_preset = NULL, *test_prompt = NULL; int test_browse = 0, i, k, W = 1440, H = 940, running = 1, refresh = 1, frames = 0;
    WNDCLASSW wc; RECT rc; DWORD style = WS_OVERLAPPEDWINDOW; HDC dc; GdiFont *font; struct nk_context *ctx; char p[MAX_PATH], *t;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jl;
    if (argc > 1 && !strcmp(argv[1], "--selftest")) {
        shot = argc > 2 ? argv[2] : "selftest.bmp";
        for (i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--draw")) { while (i + 2 < argc && argv[i + 1][0] != '-' && ndraw < 2 * MAXM - 1) { draws[ndraw++] = argv[i + 1]; draws[ndraw++] = argv[i + 2]; i += 2; } }
            else if (!strcmp(argv[i], "--get") && i + 1 < argc) test_get = argv[++i];   /* Get pressed for that model first */
            else if (!strcmp(argv[i], "--load-sleep") && i + 1 < argc) TEST_LOADSLEEP = atoi(argv[++i]);   /* loading = a wait (no engine) */
            else if (!strcmp(argv[i], "--fake-draw") && i + 1 < argc) TEST_FAKEDRAW = atoi(argv[++i]);     /* drawing = a wait + the input picture (no GPU) */
            else if (!strcmp(argv[i], "--poll-time")) test_poll = 1;                                     /* the inbox poll timed (with --inbox-dir) */
            else if (!strcmp(argv[i], "--credits")) test_credits++;                                      /* Write credits (C) after the keeps; a second one after the undos */
            else if (!strcmp(argv[i], "--churn") && i + 1 < argc) test_churn = atoi(argv[++i]);              /* after the keeps: that many setting changes, each its own undo entry */
            else if (!strcmp(argv[i], "--undos") && i + 1 < argc) test_undo += atoi(argv[++i]);              /* Ctrl+Z that many times (after the keeps) */
            else if (!strcmp(argv[i], "--switch")) test_switch++;                                         /* after the keeps, before the undos: the other set shown */
            else if (!strcmp(argv[i], "--busy-redraw")) test_busy_redraw = 1;                           /* while the round draws: the description changed, a finished picture drawn again */
            else if (!strcmp(argv[i], "--upload-check")) test_upload = 1;                             /* the models' picture "sent" (logged, no ComfyUI) twice: before and after --switch */
            else if (!strcmp(argv[i], "--indexed")) test_indexed = 1;                                   /* "Keep writes an indexed PNG" on */
            else if (!strcmp(argv[i], "--cull") && i + 1 < argc) test_cull = atoi(argv[++i]);              /* N pressed on that many finished pictures while the round still draws */
            else if (!strcmp(argv[i], "--quit-loading")) test_quit_loading = 1;    /* close the window while a model loads */
            else if (!strcmp(argv[i], "--inbox")) test_inbox = 1;                  /* take the sent pictures and show the inbox set */
            else if (!strcmp(argv[i], "--inbox-dir") && i + 1 < argc) test_inbox_dir = argv[++i];   /* the sandbox: DIR\inbox, DIR\inbox-set (never EXEDIR\out) */
            else if (!strcmp(argv[i], "--dpi-move") && i + 1 < argc) test_dpi_move = atoi(argv[++i]);   /* moved to a monitor of that DPI */
            else if (!strcmp(argv[i], "--set") && i + 1 < argc && nsets < 64) sets[nsets++] = argv[++i];   /* a shrink setting, key=value */
            else if (!strcmp(argv[i], "--tab") && i + 1 < argc) test_tab = atoi(argv[++i]);                 /* the right panel shown (0-2), over pick.ini's */
            else if (!strcmp(argv[i], "--keys-open")) test_keys_open = 1;      /* the key list shown (as clicking "+ Keys"); it goes in the log too */
            else if (!strcmp(argv[i], "--from") && i + 1 < argc) test_from = argv[++i];               /* tool, upright or original */
            else if (!strcmp(argv[i], "--keep")) test_keep++;        /* may repeat: Keep pressed that many times */     /* Keep pressed too, into out\pick\selftest-game, never the game */
            else if (!strcmp(argv[i], "--keep-pick") && i + 1 < argc && ntest_kpick < 8) test_kpick[ntest_kpick++] = atoi(argv[++i]);   /* may repeat: the picture (1, 2 ...) chosen before the next keep */
            else if (!strcmp(argv[i], "--undo")) test_undo++;        /* may repeat: Ctrl+Z that many times (after the keeps) */     /* and that keep undone again */
            else if (!strcmp(argv[i], "--redraw") && i + 1 < argc) test_redraw = atoi(argv[++i]);   /* that picture thrown out, drawn again */
            else if (!strcmp(argv[i], "--pin") && i + 1 < argc) test_pin = atoi(argv[++i]);         /* after the keys: pin N (1, 2 ...) clicked */
            else if (!strcmp(argv[i], "--find") && i + 1 < argc) test_find = argv[++i];             /* the Find box, Enter pressed */
            else if (!strcmp(argv[i], "--browse") && i + 1 < argc) test_browse = atoi(argv[++i]);   /* Back / Next that many times (to the first round and back), GDI objects logged */
            else if (!strcmp(argv[i], "--preset") && i + 1 < argc) test_preset = argv[++i];         /* "Save as preset" with that name (after --inbox) */
            else if (!strcmp(argv[i], "--prompt") && i + 1 < argc) test_prompt = argv[++i];         /* the first model's prompt typed (after --inbox; saved at the end) */
            else if (!strcmp(argv[i], "--click") && i + 1 < argc && ntest_clk < 8) { test_clk[ntest_clk][2] = 1; sscanf(argv[++i], "%d,%d,%d", &test_clk[ntest_clk][0], &test_clk[ntest_clk][1], &test_clk[ntest_clk][2]); ntest_clk++; }   /* X,Y[,N]: N 1 a click, 2 a double-click, 3 a right-click */
            else if (!strcmp(argv[i], "--size") && i + 1 < argc) { sscanf(argv[++i], "%dx%d", &W, &H); if (W < WIN_MIN_W) W = WIN_MIN_W; if (H < WIN_MIN_H) H = WIN_MIN_H; }   /* the hidden window's size */
#if SD_BUILT
            else if (!strcmp(argv[i], "--novulkan")) TEST_NOVK = 1;      /* acts as if vulkan-1.dll were missing */
#endif
            else if (!strcmp(argv[i], "--contrast")) test_contrast = 1;
            else if (!strcmp(argv[i], "--bench")) BENCH = 1;      /* timings and work counts in the log, after the shot (pick/bench.c) */
            else if (!strcmp(argv[i], "--hostcheck")) {   /* which hosts would get the Hugging Face token */
                static const wchar_t *H[] = { L"huggingface.co", L"HuggingFace.CO", L"cdn-lfs.huggingface.co", L"huggingface.co.example.net", L"xhuggingface.co", L"example.com", L"127.0.0.1" }; int h;
                for (h = 0; h < 7; h++) vlog(VLOG_INFO, "hostcheck", "%-28ls %s", H[h], hf_host(H[h]) ? "gets the token" : "no token"); return 0; }
            else if (!strcmp(argv[i], "--dpi") && i + 1 < argc) test_dpi = atoi(argv[++i]);     /* the window drawn as on a monitor of that DPI (96, 144, 192) */
            else if (!strcmp(argv[i], "--fold") && i + 1 < argc) test_fold = argv[++i];   /* L,R: 1 folds that side (over pick.ini's) */     /* each text colour against its ground, in the log */
            else if (!strcmp(argv[i], "--accept-licence")) test_accept = 1;     /* Accept and get, when the licence is asked */
            else if (!strcmp(argv[i], "--pick-folder") && i + 1 < argc) TEST_PICK = argv[++i];    /* the folder picker's answer, Choose pressed */
            else if (!strcmp(argv[i], "--split") && i + 1 < argc) test_split = argv[++i];        /* L,R: the side panels' widths, over pick.ini's */
            else if (!strcmp(argv[i], "--type") && i + 1 < argc) {   /* TEXT typed (WM_CHAR, after the clicks): a text box gets it as from the keyboard */
                const char *c = argv[++i]; for (; *c && ntev < 48; c++) { TEV[ntev][0] = WM_CHAR; TEV[ntev][1] = (unsigned char)*c; TEV[ntev][2] = 0; TEV[ntev++][3] = 0; } }
            else if (!strcmp(argv[i], "--drag") && i + 1 < argc && ntev < 40) {   /* X1,Y1,X2,Y2: a divider dragged, as the window gets the mouse */
                int x1 = 0, y1 = 0, x2 = 0, y2 = 0, st; sscanf(argv[++i], "%d,%d,%d,%d", &x1, &y1, &x2, &y2);
                TEV[ntev][0] = WM_MOUSEMOVE; TEV[ntev][1] = 0; TEV[ntev][2] = x1; TEV[ntev++][3] = y1;
                TEV[ntev][0] = WM_LBUTTONDOWN; TEV[ntev][1] = MK_LBUTTON; TEV[ntev][2] = x1; TEV[ntev++][3] = y1;
                for (st = 1; st <= 4; st++) { TEV[ntev][0] = WM_MOUSEMOVE; TEV[ntev][1] = MK_LBUTTON; TEV[ntev][2] = x1 + (x2 - x1) * st / 4; TEV[ntev++][3] = y1 + (y2 - y1) * st / 4; }
                TEV[ntev][0] = WM_LBUTTONUP; TEV[ntev][1] = 0; TEV[ntev][2] = x2; TEV[ntev++][3] = y2;
            }
            else if (!strcmp(argv[i], "--key") && i + 1 < argc && ntest_keys < 8) test_keys[ntest_keys++] = atoi(argv[++i]);   /* a key pressed (Windows key code), as the window gets it */
            else if (!strcmp(argv[i], "--seeds") && i + 1 < argc) {  /* "A,B,C": the round's seeds, to redraw a known picture */
                char *s = argv[++i]; while (*s && ntest_seeds < 64) { test_seeds[ntest_seeds++] = (unsigned)strtoul(s, &s, 10); if (*s == ',') s++; else break; } }
            else test_item = atoi(argv[i]);
        }
    }
    InitializeCriticalSection(&S.cs);
    S.want[0] = LEFT_DEF; S.want[1] = RIGHT_DEF; S.per = 5; S.folds = FOLDS_DEFAULT;
    S.r = xmalloc(sizeof(Round) * MAXR); S.sel = -1; S.pv_for = -1; S.upitem = -1; S.undo_item = -1;
    S.job = CreateJobObjectA(NULL, NULL);
    if (S.job) { memset(&jl, 0, sizeof jl); jl.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(S.job, JobObjectExtendedLimitInformation, &jl, sizeof jl); }
    mkdirs(WORK);
    load_names(); for (k = 0; k < N_DESC; k++) load_desc(P_DESC[k]);
    scan_items();
    if (!S.nlist) {     /* no sprites yet: the window opens and asks for the folder (no message box, no quitting) */
        S.empty = 1;
        if (P_SPRITES[0]) snprintf(S.empty_msg, sizeof S.empty_msg, "%s (voxup.ini sprites =) holds no 16 x 16 pictures named 000.png, 001.png ...", P_SPRITES);
        vlog(VLOG_WARN, "pick", "no items%s%s: the window asks for the sprites folder", P_SPRITES[0] ? " in " : " (sprites = not set)", P_SPRITES);
    }
    load_models();
    if (!S.nm) vlog(VLOG_ERR, "models", "no models at all: the list built into voxup.exe is missing too");
#if SD_BUILT
    vk_there();         /* said at the start (the Problem line), not at the first Draw */
#endif
    for (i = 0; i < S.nm; i++) {     /* each model's prompt: out\pick\ID-prompt.txt when changed, else its standard one */
        snprintf(p, sizeof p, "%s\\%s-prompt.txt", win_work(), S.m[i].id);
        if ((t = read_all(p, NULL))) { wrap(t, S.m[i].prompt, sizeof S.m[i].prompt, 34); free(t); }
        else wrap(std_prompt(S.m[i].edit), S.m[i].prompt, sizeof S.m[i].prompt, 34);
    }
    shrink_defaults(&S.opt);
    settings(0);
    if (test_tab >= 0 && test_tab <= 2) S.tab = test_tab;
    if (test_keys_open) { char kl[1200]; S.keys_open = 1; key_list(kl, sizeof kl); vlog(VLOG_INFO, "selftest", "key list: %s", kl); }
    if (test_split) { int a, b2; if (sscanf(test_split, "%d,%d", &a, &b2) == 2) { S.want[0] = a; S.want[1] = b2; } }
    memset(S.tilt, -1, sizeof S.tilt); S.cmp_for = -1;
    load_presets(); queue_load();
    for (i = 0; i < nsets; i++) { char k[40]; int v; if (sscanf(sets[i], "%39[^=]=%d", k, &v) != 2 || !shrink_set(&S.opt, k, v)) vlog(VLOG_ERR, "selftest", "--set: not a setting: %s", sets[i]); }
    if (test_item >= 0) for (i = 0; i < S.nlist; i++) if (S.list[i] == test_item) S.pos = i;
    if (ndraw) {
        for (i = 0; i < S.nm; i++) S.m[i].n = 0;
        if (ndraw == 2 && isdigit((unsigned char)draws[0][0])) {             /* the old "--draw KLEIN KONTEXT" */
            if ((k = find_model("klein")) >= 0) S.m[k].n = atoi(draws[0]);
            if ((k = find_model("kontext")) >= 0) S.m[k].n = atoi(draws[1]);
        } else for (i = 0; i + 1 < ndraw; i += 2) {
            int m = find_model(draws[i]);
            if (m < 0) vlog(VLOG_ERR, "selftest", "--draw: no model \"%s\"", draws[i]); else S.m[m].n = atoi(draws[i + 1]);
        }
    }

    memset(&wc, 0, sizeof wc);
    wc.style = CS_DBLCLKS; wc.lpfnWndProc = wndproc; wc.hInstance = GetModuleHandleW(0);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION); wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"voxupWindow";
    RegisterClassW(&wc);
    if (!shot) dpi_aware();
    S.ui = shot ? (test_dpi > 0 ? test_dpi / 96.0f : 1.0f) : 1.0f;
    rc.left = 0; rc.top = 0; rc.right = (LONG)(W * S.ui); rc.bottom = (LONG)(H * S.ui); AdjustWindowRectEx(&rc, style, FALSE, WS_EX_APPWINDOW);
    /* the self-test window is never shown: it is drawn into its own surface and written to a file */
    S.wnd = CreateWindowExW(shot ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : WS_EX_APPWINDOW, wc.lpszClassName, L"voxup: draw 20, keep the best",
                            style | (shot ? 0 : WS_VISIBLE), shot ? -4000 : CW_USEDEFAULT, shot ? -4000 : CW_USEDEFAULT,
                            rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, wc.hInstance, NULL);
    if (!S.wnd) { vlog(VLOG_ERR, "pick", "could not make the window: %s", vlog_errno()); return 1; }
    if (!shot && S.have_wp == 2) {        /* where it was last time (pick.ini window=), if that is still on a screen */
        RECT r = S.wp.rcNormalPosition; if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) SetWindowPlacement(S.wnd, &S.wp); }
    if (!shot) {     /* the monitor it opened on: its scale, and the window that big */
        S.ui = dpi_of(S.wnd);
        if (S.ui != 1.0f && S.have_wp != 2) { RECT r = { 0, 0, (LONG)(W * S.ui), (LONG)(H * S.ui) }; AdjustWindowRectEx(&r, style, FALSE, WS_EX_APPWINDOW);
            SetWindowPos(S.wnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
    }
    nk_gdi_set_scale(S.ui);
    vlog(VLOG_INFO, "dpi", "the window's scale: %.2f (%d DPI)", S.ui, (int)(S.ui * 96 + 0.5f));
    dc = GetDC(S.wnd);
    font = nk_gdifont_create("Segoe UI", 16);
    {   /* the surface as big as the window really is: a restored (maximised) placement came before the surface, its size message was lost */
        RECT cr; unsigned cw = (unsigned)(W * S.ui), ch = (unsigned)(H * S.ui);
        if (!shot && GetClientRect(S.wnd, &cr) && cr.right > 0 && cr.bottom > 0) { cw = (unsigned)cr.right; ch = (unsigned)cr.bottom; }
        ctx = nk_gdi_init(font, dc, cw, ch);
        vlog(VLOG_INFO, "pick", "the window's surface: %u x %u", cw, ch);
    }
    if (shot) {   /* a self-test never keeps into the real game folders (a test click or key can keep too) */
        static char g0[MAX_PATH], g1[MAX_PATH];
        snprintf(g0, sizeof g0, "%s\\selftest-game\\data", WORK); snprintf(g1, sizeof g1, "%s\\selftest-game\\dist", WORK);
        GAMEDIRS[0] = g0; GAMEDIRS[1] = g1; N_GAME = 2; snprintf(GAMETAG[0], 16, "data"); snprintf(GAMETAG[1], 16, "dist");
    }
    if (FACE) gyf_open(shot != NULL);
    if (test_contrast) { if (FACE) gyf_contrast(); else contrast_report(ctx); }
    if (test_fold) { int a = 0, b2 = 0; sscanf(test_fold, "%d,%d", &a, &b2); S.fold[0] = a == 1; S.fold[1] = b2 == 1; }
    if (!S.empty) choose(S.pos);
    if (shot) {   /* a self-test never reads, marks or takes the real inbox: --inbox-dir DIR, else a sandbox in its work folder */
        char real[MAX_PATH], want[MAX_PATH], fr[MAX_PATH], fw[MAX_PATH];
        snprintf(real, sizeof real, "%s\\out", EXEDIR);
        if (test_inbox_dir) snprintf(want, sizeof want, "%s", test_inbox_dir); else snprintf(want, sizeof want, "%s\\selftest-inbox", WORK);
        if (!GetFullPathNameA(real, MAX_PATH, fr, NULL)) snprintf(fr, sizeof fr, "%s", real);
        if (!GetFullPathNameA(want, MAX_PATH, fw, NULL)) snprintf(fw, sizeof fw, "%s", want);
        { size_t n = strlen(fw); while (n > 3 && (fw[n - 1] == '\\' || fw[n - 1] == '/')) fw[--n] = 0; }
        if (!_stricmp(fr, fw)) { vlog(VLOG_ERR, "selftest", "--inbox-dir %s is the real inbox's folder: refused (a test never touches it)", fw); test_inbox = 0; snprintf(fw, sizeof fw, "%s\\selftest-inbox", WORK); }
        snprintf(INBOX_ROOT, sizeof INBOX_ROOT, "%s", fw);
        if (test_inbox && !test_inbox_dir) { vlog(VLOG_ERR, "selftest", "--inbox needs --inbox-dir DIR (a sandbox with DIR\\inbox): not run"); test_inbox = 0; }
    }
    inbox_paths();
    if (shot && test_poll) {      /* self-test --poll-time: the 2 s inbox poll timed, with imported.txt cached and read every time */
        LARGE_INTEGER f, a, b; int r, n0 = 0; double ms[2];
        QueryPerformanceFrequency(&f);
        for (IMP_NOCACHE = 1; IMP_NOCACHE >= 0; IMP_NOCACHE--) {
            inbox_waiting(); QueryPerformanceCounter(&a);
            for (r = 0; r < 20; r++) n0 = inbox_waiting();
            QueryPerformanceCounter(&b); ms[IMP_NOCACHE] = (double)(b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart / 20; }
        IMP_NOCACHE = 0;
        vlog(VLOG_INFO, "selftest", "--poll-time: one inbox poll %.3f ms with the cache, %.3f ms reading imported.txt every time (%d waiting)", ms[0], ms[1], n0); }
    if (shot && test_inbox) {     /* self-test --inbox: take what was sent to the sandbox, then show its inbox set */
        int got; vlog(VLOG_INFO, "selftest", "--inbox: the sandbox %s", INBOX_IN);
        { LARGE_INTEGER a = bn_now(); LONG r0 = BN_IMPREAD, p0 = BN_PROBE;
          got = inbox_take(); vlog(VLOG_INFO, "selftest", "--inbox: took %d", got);
          if (BENCH) vlog(VLOG_INFO, "bench", "inbox: took %d in %.1f ms; imported.txt read %ld times, %ld free-number probes", got, bn_ms(a, bn_now()), BN_IMPREAD - r0, BN_PROBE - p0); }
        inbox_show(1);
        if (test_item >= 0) for (i = 0; i < S.nlist; i++) if (S.list[i] == test_item) { choose(i); break; } }   /* ITEM: that one of the inbox set */
    if (test_from) { int f; for (f = 0; f < 3; f++) if (!strcmp(test_from, FROM_NAMES[f]) && (f != FROM_UP || S.has_up)) { S.from = f; load_desc_text(S.item); } }
    if (test_find) { snprintf(S.find, sizeof S.find, "%s", test_find); first_fit(); }
    if (shot && test_preset) save_preset(test_preset);
    if (shot && test_prompt && S.nm) wrap(test_prompt, S.m[0].prompt, sizeof S.m[0].prompt, 34);
    if (shot && test_get) { if ((k = find_model(test_get)) < 0) vlog(VLOG_ERR, "selftest", "--get: no model \"%s\"", test_get); else start_get(k); }
    vlog(VLOG_INFO, "pick", "window open%s, %d items, %d models", shot ? " (self-test, off screen)" : "", S.nlist, S.nm);
    while (running) {
        MSG msg;
        nk_input_begin(ctx);
        if (shot) {   /* self-test: no wait while nothing works in the background (each step is a frame); while a worker
                         does, up to 40 ms, woken early by its WM_APP post or any other message */
            if (S.busy || S.dl_busy || S.rs_busy || S.qrun || SD_LOADING) MsgWaitForMultipleObjects(0, NULL, FALSE, 40, QS_ALLINPUT);
            refresh = 1; }
        else if (!refresh) {
            if (GetMessageW(&msg, NULL, 0, 0) <= 0) running = 0;
            else { TranslateMessage(&msg); DispatchMessageW(&msg); }
            refresh = 1;
        } else refresh = 0;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) running = 0;
            TranslateMessage(&msg); DispatchMessageW(&msg); refresh = 1;
        }
        nk_input_end(ctx);
        if (DPI_REDO) { DPI_REDO = 0; remake_pics(); }
        {   LONG got = InterlockedExchange(&S.dl_ready, 0);       /* a Get just finished: nothing set to draw -> 10 with it */
            if (got > 0 && got <= S.nm && S.m[got - 1].ready && round_size() == 0) {
                S.m[got - 1].n = 10; settings(1);
                status("%s is ready: Draw makes 10 pictures with it (Space).", S.m[got - 1].name);
            } }
        GetClientRect(S.wnd, &rc);
        if (shot) { rc.right = W; rc.bottom = H; }
        else { rc.right = (LONG)(rc.right / S.ui); rc.bottom = (LONG)(rc.bottom / S.ui); }     /* logical pixels (B9) */
        rounds_trim();    /* before the frame: the last frame's drawing is done with any round it showed */
        bench_frame_begin();
        if (FACE) gyf_frame(shot != NULL);
        else if (S.empty) empty_frame(ctx, rc.right > 200 ? rc.right : W, rc.bottom > 200 ? rc.bottom : H);
        else if (OV.open) overview_frame(ctx, rc.right > 200 ? rc.right : W, rc.bottom > 200 ? rc.bottom : H);
        else gui_frame(ctx, rc.right > 200 ? rc.right : W, rc.bottom > 200 ? rc.bottom : H);
        bench_frame_end();
        opt_check();      /* a changed setting: a new generation, the shown round made again in the background */
        if (!S.empty) queue_tick();
        if (!shot && !FACE) { static int tm; if (nk_ext_tip_waiting() && !tm) { SetTimer(S.wnd, 7, 100, NULL); tm = 1; } else if (!nk_ext_tip_waiting() && tm) { KillTimer(S.wnd, 7); tm = 0; } }
        if (!FACE) nk_gdi_render(nk_rgb(30, 32, 38));
        frames++;
        if (shot && test_quit_loading && SD_LOADING) { vlog(VLOG_INFO, "selftest", "closing while a model loads"); break; }
        if (shot && test_busy_redraw && S.busy && S.nr && S.drawing_round == S.cur) {   /* X on a finished picture while the round draws, the box changed first */
            Round *R = &S.r[S.cur]; int q, waiting = 0;
            for (q = 0; q < R->n; q++) waiting += R->s[q].st == ST_WAIT;
            for (q = 0; q < R->n && waiting; q++) if (R->s[q].st == ST_DONE && !R->s[q].hid) {
                wrap("a test item, drawn again with new words", S.descbuf, sizeof S.descbuf, 34);
                redraw_one(q); vlog(VLOG_INFO, "selftest", "--busy-redraw: picture %d, new seed %u, %d waiting", q + 1, R->s[q].seed, waiting);
                test_busy_redraw = 0; break; }
        }
        if (shot && test_cull && S.busy && S.nr && S.drawing_round == S.cur) {   /* N while the round still draws */
            Round *R = &S.r[S.cur]; int q, waiting = 0;
            for (q = 0; q < R->n; q++) waiting += R->s[q].st == ST_WAIT;
            for (q = 0; q < R->n && waiting; q++) if (R->s[q].st == ST_DONE && !R->s[q].hid) {
                vlog(VLOG_INFO, "selftest", "N on picture %d (%s seed %u), %d still waiting", q + 1, S.m[R->s[q].model].id, R->s[q].seed, waiting);
                S.sel = q; cull_one(q); test_cull--; break; }
        }
        if (shot && !S.busy && !S.dl_busy && !S.rs_busy && !S.qrun && frames > 3) {
            if (ntest_clk) {   /* the mouse as the window gets it: moved there, then the button(s) */
                static int kc, ph; static const UINT SEQ[4][5] = { { 0 }, { WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP, 0 },
                    { WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_LBUTTONUP }, { WM_MOUSEMOVE, WM_RBUTTONDOWN, WM_RBUTTONUP, 0 } };
                int n = test_clk[kc][2] >= 1 && test_clk[kc][2] <= 3 ? test_clk[kc][2] : 1; UINT msg = SEQ[n][ph];
                PostMessageA(S.wnd, msg, msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK ? MK_LBUTTON : msg == WM_RBUTTONDOWN ? MK_RBUTTON : 0, MAKELPARAM(test_clk[kc][0], test_clk[kc][1]));
                if (++ph == 5 || !SEQ[n][ph]) { vlog(VLOG_INFO, "selftest", "mouse %d at %d,%d", n, test_clk[kc][0], test_clk[kc][1]); ph = 0; if (++kc == ntest_clk) ntest_clk = 0; }
                continue; }
            if (S.empty && TEST_PICK) { choose_sprites(); TEST_PICK = NULL; continue; }
            if (S.lic_ask && test_accept) { int mm = S.lic_ask - 1; lic_accept(mm); start_get(mm); test_accept = 0; continue; }
            if (kev < ntev) {   /* a drag: posted to the hidden window one message a frame, the real mouse never moves */
                PostMessageA(S.wnd, (UINT)TEV[kev][0], (WPARAM)TEV[kev][1], MAKELPARAM(TEV[kev][2], TEV[kev][3]));
                if (TEV[kev][0] == WM_LBUTTONUP) vlog(VLOG_INFO, "selftest", "dragged to %d,%d: panels %d | %d", TEV[kev][2], TEV[kev][3], S.want[0], S.want[1]);
                kev++; continue; }
            if (test_dpi_move) {      /* as Windows does when the window moves to another monitor */
                RECT wr; GetWindowRect(S.wnd, &wr); vlog(VLOG_INFO, "selftest", "moved to a %d DPI monitor", test_dpi_move);
                SendMessageA(S.wnd, WM_DPICHANGED, MAKEWPARAM(test_dpi_move, test_dpi_move), (LPARAM)&wr); test_dpi_move = 0; frames = 0; continue; }
            if (ntest_keys) { static int kk; PostMessageA(S.wnd, WM_KEYDOWN, (WPARAM)test_keys[kk], 0); vlog(VLOG_INFO, "selftest", "key %d pressed", test_keys[kk]); if (++kk == ntest_keys) ntest_keys = 0; continue; }
            if (test_pin > 0) { pin_choose(test_pin - 1); test_pin = 0; continue; }
            if (test_redraw >= 0 && S.nr) { redraw_one(test_redraw); test_redraw = -1; continue; }
            if (test_browse && S.nr > 1) {    /* rounds browsed as Back / Next do it: one a frame, so each one's cells are drawn */
                static int dir = -1, steps; static DWORD g0, gmax; DWORD g = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
                if (!steps) g0 = g; if (g > gmax) gmax = g;
                if (S.cur == 0) dir = 1; else if (S.cur == S.nr - 1) dir = -1;
                k_round(dir < 0 ? VK_HOME : VK_END); steps++;
                if (!--test_browse) vlog(VLOG_INFO, "selftest", "--browse: %d steps over %d rounds, GDI objects %lu at the start, at most %lu, %lu now",
                                         steps, S.nr, (unsigned long)g0, (unsigned long)gmax, (unsigned long)g);
                continue; }
            if (ndraw && !drawn) { drawn = 1; if (round_size() > 0) { start_round(); continue; } vlog(VLOG_ERR, "selftest", "--draw: no ready model to draw with"); }
            if (S.nr && S.sel < 0) { int ord[MAXSHOT], n = shown_order(ord, NULL);      /* the first one shown (S: in best-guess order) */
                for (i = 0; i < n; i++) if (S.r[S.cur].s[ord[i]].st == ST_DONE && !S.r[S.cur].s[ord[i]].hid) { S.sel = ord[i]; break; } if (S.sel >= 0) continue; }
            if (test_keep && S.sel >= 0 && S.nr && kpi < ntest_kpick) {     /* --keep-pick: another picture chosen for this keep */
                int q = test_kpick[kpi++] - 1;
                if (q >= 0 && q < S.r[S.cur].n) S.sel = q; else vlog(VLOG_ERR, "selftest", "--keep-pick: no picture %d", q + 1); }
            if (test_keep && S.sel >= 0 && S.nr) vlog(VLOG_INFO, "selftest", "Keep on picture %d: %s seed %u%s", S.sel + 1, S.m[S.r[S.cur].s[S.sel].model].id, S.r[S.cur].s[S.sel].seed, S.r[S.cur].s[S.sel].hid ? " (THROWN OUT)" : "");
            if (!test_keep && test_credits && (test_credits > 1 || !test_undo)) { write_credits(); test_credits--; continue; }   /* --credits: after the keeps, then after the undos */
            if (!test_keep && test_churn) { TEST_NOMERGE = 1; S.opt.dither_amt = (S.opt.dither_amt + 1) % 100; opt_check(); TEST_NOMERGE = 0; if (!--test_churn) vlog(VLOG_INFO, "selftest", "--churn: done"); continue; }
            if (!test_keep && (test_upload == 1 || (test_upload == 2 && !test_switch))) { TEST_FAKEUP = 1; upload_input(S.item); TEST_FAKEUP = 0; test_upload++; continue; }
            if (!test_keep && test_switch) { int kk = INBOX_ON ? 'G' : 'I'; vlog(VLOG_INFO, "selftest", "--switch: key %c, to %s", kk, INBOX_ON ? "the game's set" : "the inbox set"); hotkey(kk); test_switch--; continue; }   /* as the I / G keys do it */
            if (!test_keep && test_undo) { undo_any(); test_undo--; continue; }
            if (test_keep && S.sel >= 0) {
                static char g0[MAX_PATH], g1[MAX_PATH];
                snprintf(g0, sizeof g0, "%s\\selftest-game\\data", WORK); snprintf(g1, sizeof g1, "%s\\selftest-game\\dist", WORK);
                GAMEDIRS[0] = g0; GAMEDIRS[1] = g1; N_GAME = 2; snprintf(GAMETAG[0], 16, "data"); snprintf(GAMETAG[1], 16, "dist"); if (test_indexed) S.keep_indexed = 1; keep(); test_keep--; continue;
            }
            if (frames > 6 && S.empty) { if (FACE) gyf_shot(shot); else save_bmp(shot, (int)(W * S.ui), (int)(H * S.ui)); vlog(VLOG_INFO, "selftest", "wrote %s (the empty start)", shot); break; }
            if (frames > 6) { char dsc[4096]; size_t dl; unwrap(S.descbuf, dsc, sizeof dsc); dl = strlen(dsc);
                vlog(VLOG_INFO, "selftest", "text boxes: Find \"%s\", What it is \"%.40s ... %s\"", S.find, dsc, dl > 40 ? dsc + dl - 40 : "");
                vlog(VLOG_INFO, "selftest", "round line: %s", ROUND_HEAD);
                if (S.find[0]) vlog(VLOG_INFO, "selftest", "Find \"%s\": %d fit (%s set)", S.find, count_fits(), INBOX_ON ? "inbox" : "game's");
                if (S.npin) { char pl[600]; pins_line(pl, sizeof pl); vlog(VLOG_INFO, "selftest", "pins: %s", pl); }
                if (FACE) gyf_shot(shot); else save_bmp(shot, (int)(W * S.ui), (int)(H * S.ui));
                vlog(VLOG_INFO, "selftest", "wrote %s (%s%d x %d, panels %d | grid %d columns | %d%s%s)", shot, FACE ? "GUICy face, " : "", W, H, S.split[0], S.per, S.split[1], S.fold[0] ? ", left folded" : "", S.fold[1] ? ", right folded" : "");
                if (BENCH) bench_run();
                break; }
        }
    }
    settings(1);      /* first: saved even when the end below is cut short (review 4, P3-3) */
    save_typed();     /* the description and prompts typed and not drawn with yet (both faces) */
    if (S.busy) { InterlockedExchange(&S.stop, 1); for (i = 0; i < 100 && S.busy && !SD_LOADING; i++) Sleep(100); }   /* a model loading cannot stop: no wait */
    stop_reshape();
    if (S.dl_busy) { InterlockedExchange(&S.dl_stop, 1); for (i = 0; i < 300 && S.dl_busy; i++) Sleep(100); }   /* its .part stays: Get goes on */
    /* the venv's python.exe starts the real Python as its child: closing the job ends the whole tree at once */
    if (S.comfy) { TerminateProcess(S.comfy, 0); CloseHandle(S.comfy); vlog(VLOG_INFO, "comfy", "stopped the ComfyUI voxup started"); }
    if (S.job) { CloseHandle(S.job); S.job = NULL; }
    if (S.busy) {     /* still inside the engine (a model loading): end now, never let the C runtime close under it */
        vlog(VLOG_WARN, "engine", "a model was still loading at the end: voxup ended without waiting (settings were saved)");
        vlog_close(); TerminateProcess(GetCurrentProcess(), 0);
    }
    if (FACE && GYF_ON) { KillTimer(S.wnd, 8); gy_shutdown(); }
    nk_gdifont_del(font); ReleaseDC(S.wnd, dc);
    if (shot) DestroyWindow(S.wnd);
    return 0;
}

/* the window's face by name: guicy (or gy), nuklear (or nk); another word leaves it as it was, and says so */
static int face_of(const char *v, int was) {
    if (!_stricmp(v, "guicy") || !_stricmp(v, "gy")) return 1;
    if (!_stricmp(v, "nuklear") || !_stricmp(v, "nk")) return 0;
    vlog(VLOG_WARN, "pick", "face: \"%s\" is not a face (guicy or nuklear): kept %s", v, was ? "guicy" : "nuklear");
    return was;
}
/* voxup.ini beside the exe: "key = value" lines, # comments (voxup.ini.example has them all) */
static void read_ini(const char *exe, int selftest) {
    char p[MAX_PATH], *t, *l; int i;
    snprintf(p, sizeof p, "%s\\voxup.ini", exe);
    if (!(t = read_all(p, NULL))) return;
    for (l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char k[40] = "", *v, *e; while (*l == ' ' || *l == '\t') l++;
        if (!*l || *l == '#' || !(v = strchr(l, '='))) continue;
        e = v; while (e > l && (e[-1] == ' ' || e[-1] == '\t')) e--;
        snprintf(k, sizeof k, "%.*s", (int)(e - l), l);
        v++; while (*v == ' ' || *v == '\t') v++;
        e = v + strlen(v); while (e > v && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
        if (!strcmp(k, "sprites")) snprintf(P_SPRITES, MAX_PATH, "%s", v);
        else if (!strcmp(k, "names")) snprintf(P_NAMES, MAX_PATH, "%s", v);
        else if (!strcmp(k, "desc") && N_DESC < 4) snprintf(P_DESC[N_DESC++], MAX_PATH, "%s", v);
        else if (!strcmp(k, "enlarged")) snprintf(P_ENLARGED, MAX_PATH, "%s", v);
        else if (!strcmp(k, "upright") && N_UPRIGHT < 4) snprintf(P_UPRIGHT[N_UPRIGHT++], MAX_PATH, "%s", v);
        else if (!strcmp(k, "comfy")) snprintf(P_COMFY, MAX_PATH, "%s", v);
        else if (!strcmp(k, "comfy_paths")) snprintf(P_YAML, MAX_PATH, "%s", v);
        else if (!strcmp(k, "model_files")) snprintf(P_SHARED, MAX_PATH, "%s", v);
        else if (!strcmp(k, "game") && N_GAME < 4) { snprintf(P_GAME[N_GAME], MAX_PATH, "%s", v); GAMEDIRS[N_GAME] = P_GAME[N_GAME]; snprintf(GAMETAG[N_GAME], 16, "game%d", N_GAME + 1); N_GAME++; }
        else if (!strcmp(k, "palette")) snprintf(P_PALETTE, MAX_PATH, "%s", v);
        else if (!strcmp(k, "face")) FACE = face_of(v, FACE);
        else if (!strcmp(k, "licence_ok")) snprintf(LIC_OK, sizeof LIC_OK, "%s", v);
        else if (!strcmp(k, "game_max")) GAME_MAX = atoi(v) > 0 ? atoi(v) : 32;
        else if (!strcmp(k, "work")) snprintf(WORK, MAX_PATH, selftest ? "%s-selftest" : "%s", v);
        else if (!strcmp(k, "models")) snprintf(MODELS, MAX_PATH, "%s", v);
        else if (!strcmp(k, "port")) PORT = atoi(v) > 0 ? atoi(v) : 8189;
        else if (!strcmp(k, "items")) ITEMS_MAX = atoi(v) > 0 && atoi(v) <= 512 ? atoi(v) : 512;
        else if (!strcmp(k, "skip")) {        /* "64-127, 15, 27-30" */
            char *q = v;
            while (*q) { int a, b; char *z; a = (int)strtol(q, &z, 10); if (z == q) { q++; continue; } b = a; q = z;
                if (*q == '-') { b = (int)strtol(q + 1, &z, 10); q = z; }
                for (i = a; i <= b && i < 512; i++) if (i >= 0) SKIP[i] = 1; }
        }
    }
    free(t);
}
int main(int argc, char **argv) {
    char exe[MAX_PATH], *e; int r;
    GetModuleFileNameA(NULL, exe, sizeof exe);
    if ((e = strrchr(exe, '\\'))) *e = 0;
    snprintf(EXEDIR, sizeof EXEDIR, "%s", exe);
    /* the self-test keeps to a folder of its own: its rounds and keeps never show in the real window */
    snprintf(WORK, sizeof WORK, argc > 1 && !strcmp(argv[1], "--selftest") ? "%s\\out\\pick-selftest" : "%s\\out\\pick", exe);
    snprintf(MODELS, sizeof MODELS, "%s\\models", exe);
    SELFTEST_RUN = argc > 1 && !strcmp(argv[1], "--selftest");      /* H never opens the browser in a self-test */
    if (argc == 1 || !strcmp(argv[1], "--selftest")) ini_first();     /* the window's first start: voxup.ini made */
    read_ini(exe, argc > 1 && !strcmp(argv[1], "--selftest"));
    if (!P_SHARED[0]) snprintf(P_SHARED, MAX_PATH, "%s\\model-files", exe);      /* Get's folder: beside the exe unless set */
    {   /* --face NAME, anywhere on the command line: taken out, so "voxup --face guicy" alone opens the window. It wins over voxup.ini */
        int i, j; const char *f = NULL;
        for (i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--face")) { f = argv[i + 1]; for (j = i; j + 2 < argc; j++) argv[j] = argv[j + 2]; argc -= 2; i--; }
        if (f) FACE = face_of(f, FACE);
    }
    if (argc > 1 && strcmp(argv[1], "--selftest")) {
        /* the command line: a window program has no console unless its parent's is borrowed */
        if (GetStdHandle(STD_ERROR_HANDLE) == NULL || GetStdHandle(STD_ERROR_HANDLE) == INVALID_HANDLE_VALUE) {
            if (AttachConsole(ATTACH_PARENT_PROCESS)) { freopen("CONOUT$", "w", stdout); freopen("CONOUT$", "w", stderr); }
        }
        if (!strcmp(argv[1], "--models")) {
            int m, f; vlog_open(NULL, 0); vlog_echo(1); load_models();
            for (m = 0; m < S.nm; m++) {
                printf("%-10s %-16s %s\n", S.m[m].id, S.m[m].name, S.m[m].ready ? "ready" : "not got");
                for (f = 0; f < S.m[m].nf; f++) printf("    %-8s %6.2f GB  %s\\%s\n", file_there(&S.m[m].f[f]) ? "there" : "MISSING", gb(S.m[m].f[f].size), S.m[m].f[f].dir, S.m[m].f[f].name);
            }
            vlog_close(); return 0;
        }
        if (!strcmp(argv[1], "--to32")) { vlog_open(NULL, 0); vlog_echo(1); r = to32_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--shrink")) { vlog_open(NULL, 0); vlog_echo(1); r = shrink_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--upright")) { vlog_open(NULL, 0); vlog_echo(1); r = upright_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--shrinkall")) { vlog_open(NULL, 0); vlog_echo(1); r = shrinkall_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--shrinkcheck")) { vlog_open(NULL, 0); vlog_echo(1); r = shrinkcheck_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--shrinkrace")) { vlog_open(NULL, 0); vlog_echo(0); r = race_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--replay") || !strcmp(argv[1], "--replayall")) { vlog_open(NULL, 0); vlog_echo(0); r = replay_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--guesseval")) { vlog_open(NULL, 0); vlog_echo(0); r = guesseval_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--unitcheck")) { vlog_open(NULL, 0); vlog_echo(0); r = unitcheck_cli(argc, argv); vlog_close(); return r; }
        if (!strcmp(argv[1], "--goldencheck") || !strcmp(argv[1], "--goldenmake")) { vlog_open(NULL, 0); vlog_echo(1); r = golden_cli(argc, argv, argv[1][8] == 'm'); vlog_close(); return r; }
        {   /* the old voxel upscaler's command line (voxup IN.raw OUT.raw [switches]) was retired: say so */
            size_t n = strlen(argv[1]);
            if (n >= 4 && !_stricmp(argv[1] + n - 4, ".raw")) {
                fprintf(stderr, "The voxel upscaler (voxup IN.raw OUT.raw) was retired on 2026-12-02. Its source is kept in old\\voxup.c.\n");
                return 2;
            }
        }
        fprintf(stderr, "voxup: unknown command line: %s (README.md lists the switches)\n", argv[1]);
        return 2;
    }
    vlog_open(NULL, 0);
    r = gui(argc, argv);
    vlog_close();
    return r;
}
