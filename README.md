# voxup

Redraws small game sprites with AI image models and lets you pick the best one.

You load a 16 x 16 sprite and voxup asks one or more image models (run in [ComfyUI](https://github.com/comfyanonymous/ComfyUI),
hidden in the background) to redraw it 20 times with random seeds. It shrinks every drawing back into a sprite: 32 x 32,
16 x 16 or any size you type. You see them side by side, press **New 20 seeds** until one is right, click it and press
**Keep**: it is written into your game's sprite folder. Then load the next sprite.

One Windows program in plain C: the window is [Nuklear](https://github.com/Immediate-Mode-UI/Nuklear) with its GDI
backend, pictures are read and written with [stb](https://github.com/nothings/stb). The models run either inside voxup
(the built-in engine, [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) on Vulkan, when built with
it) or in ComfyUI, driven over its local HTTP API. No Python of its own, no installer.

The window has a second face, drawn by [GUICy](https://github.com/Balderding/guicy) instead of Nuklear: start
`voxup --face guicy`, or put `face = guicy` in `voxup.ini` (`--face nuklear` goes back for one start). Nuklear is the
standard one. Both faces show the same three panels, do the same things and use the same keys; in the GUICy face
Ctrl + and Ctrl - also make everything bigger or smaller (Ctrl 0: the standard size).

## Screenshots
The items in these pictures are five small demo sprites made for this page (`docs/screenshots/demo-items.png`), not
from any game. The drawings are FLUX.2 Klein 4B (distilled) and Stable Diffusion XL + Pixel Art XL, run by the built-in
engine (four pictures in about 20 s on an RTX 4090).

![A sword: the original lies tilted, voxup stands it upright and four drawings are shrunk back to 32 x 32](docs/screenshots/main.png)

*A sword. On the left the original 16 x 16 sprite and the upright one voxup made from it (framed: the models draw
from it). In the middle the round, each with the original in its corner. On the right the chosen one as it will be in
the game, the upright picture it was given and the model's own drawing.*

![The Compare panel: the chosen drawing through every preset, each with a score](docs/screenshots/compare.png)

*Compare (key 3): the same drawing through every preset, with fit, colour distance and lone pixels. Click one to use
it.*

![A potion drawn by two models in one round](docs/screenshots/two-models.png)

*Two models in one round: three by Klein 4B fast and three by SDXL pixel art. The potion stands upright already, so
there is no upright picture; the original is framed.*

![The shrink settings](docs/screenshots/settings.png)

*Settings (key 2): every step between the drawing and the sprite; changing one redoes the round from the stored
drawings at once.*

## Examples
Free 16 x 16 sprites redrawn as 32 x 32 sprites by voxup with one model, FLUX.2 Klein 4B (distilled, 4 steps, about
5 s a picture). The colours are the original's own, with darker and lighter shades of them. For each item: the
original, the model's drawing, and the sprite voxup shrank it into, all shown at 4x. One seed of 8 was picked per item.

![Eight free sprites, the model's drawings and voxup's 32 x 32 sprites](docs/examples.png)

A round is many seeds side by side. Click the one you like; press **New seeds** for more:

![16 seeds of one sword](docs/round.png)

The window, after a round of 8 seeds of a key:

![The voxup window](docs/window.png)

The sprites in these pictures are from OpenGameArt and are CC0 (public domain):
[16x16 RPG items](https://opengameart.org/content/16x16-rpg-items) by Jetrel and
[16x16 RPG Icon Pack](https://opengameart.org/content/16x16-rpg-icon-pack) by stealthix. Thank you to both.

## What's new
- **One exe, nothing else needed.** `voxup.exe` runs from an empty folder: the model list is built in, the first start
  writes its own `voxup.ini` and asks for the sprites folder (one button), and **Get a model first** downloads the
  recommended model with one click. Every download shows the model's licence first (one click to accept), is checked
  against its SHA-256, and goes on from where it stopped. Vulkan (part of the graphics driver) is only loaded to draw.
  No Python and no ComfyUI are needed; the models only ComfyUI can draw are folded away until `comfy =` is set.
- **Panels you can resize**: drag the lines between the three panels (double-click: the standard width; kept in
  `work\pick.ini` `split=`); the grid shows as many pictures a row as fit, and every row fits its panel, down to a
  900 x 600 window. A side panel folds to a thin strip (its **<** / **>** button, **Ctrl+Left** / **Ctrl+Right**, or **Ctrl+[** / **Ctrl+]**) and the
  pictures take the room; a click on the strip opens it again.
- **Sharp on any screen**: at 150 % or 200 % Windows scaling voxup draws itself at the real size (per-monitor DPI):
  text is crisp and every sprite pixel a whole number of screen pixels.
- **Undo everything this session**: **Ctrl+Z** takes back keeps and setting changes, one at a time, newest first.
- **Palettes**: Colours: **A palette**: a palette file (`.hex` from Lospec, GIMP `.gpl`, Paint.NET `.txt`, or a `.png`
  of the colours; `palette =` in voxup.ini), EGA 16, PICO-8, Game Boy, C64, or **the set's colours**: every colour of
  the originals the Find box lets through, so a set of items shares one palette.
- **Settings fold**: only Size, Colours and Outline are open at first; a section's title opens or folds it. Methods
  that were tried but are not better by default (Grid snap, the colours found by k-means / median cut / Wu, the
  edge-speck rule) are under **More methods**, each with a line on when it helps, and in Compare.
- **Easier to read**: every text colour at least 4.5 : 1 against its ground; the key list is one line until clicked;
  tooltips wait until the mouse rests on a thing; Compare shows each sprite at 1x too.
- **Fewer clicks.** Every feature is one click or one key away: Space draws, double-click or Enter keeps, right-click
  or Delete draws that one picture again, PgUp/PgDn change the item, Ctrl+Z undoes the last keep, 1 2 3 change the
  right panel, F1... take a preset (the full list is below).
- **Draw** and **Stop** sit over the pictures, with the status line under them.
- **Draw from**: click one of the three pictures on the left; the one in use is framed.
- **Find** box: an item by number or name, or `kept`, `new`, `tilted`, `queued`.
- **Queue**: put items on a queue and draw a round of each in turn, e.g. overnight.
- **Presets** bar and the **Compare** panel with scores.
- **Per-item settings**: the shrink settings can be kept for one item only.
- **Upright**: voxup stands a tilted item upright itself (`src/upright.c`), and the models draw from that picture.
- A progress bar on the picture being drawn; **After Keep: the next new item**.
- The models not on the computer yet are folded into one row; the window opens where it was left.
- **Built-in engine**: models can run inside voxup (stable-diffusion.cpp on Vulkan), without ComfyUI.
- **New models** on the built-in engine: FLUX.3 Image Klein and Qwen-Image-Edit 2511 with its 4-step Lightning LoRA.
- **Steadier**: the shrink and drawing threads no longer share buffers; a warning or error shows on a Problem line under
  the status until clicked; each round keeps what it was drawn with in `NNN\round-R.txt`; the queue stops and says why
  when an item cannot be drawn; Majority and 2-step vote over the original's colours (no black speckle).
- Fixed: an item without an enlarged picture no longer points the models at the empty slot; the status line counts
  the whole round after a picture was drawn again.

## Setting it up
1. Build it (below) and put `voxup.exe` in any folder. Nothing else is needed beside it.
2. Start `voxup.exe`. The first time it writes `voxup.ini` beside itself and asks for the folder with your sprites
   (`000.png`, `001.png` ... at 16 x 16); the choice is kept in `voxup.ini`.
3. With no model on the computer yet, **Get a model first** gets the recommended one (its licence is shown first).
   Model files go to `model-files` beside `voxup.exe` (`model_files =` in voxup.ini to put them elsewhere, e.g.
   ComfyUI's models folder).
4. Optional, in `voxup.ini` (every key is in `voxup.ini.example`): `game =` folders Keep writes into (else
   `work\export`), `names =` and `desc =` files, `comfy =` for the models only ComfyUI draws. A `models` folder beside
   `voxup.exe` (or `models =`) overrides the built-in model list, file by file.

## Using it
Everything is one click or one key away:

| key / mouse | does |
|---|---|
| click a picture | look at it large (the right panel shows it) |
| double-click, **Enter** or **K** | keep it |
| right-click, **Delete** or **X** | throw it out and draw a new one in its place (it stays out when the item is loaded again; its files stay) |
| **N** | throw it out with **no** new one drawn, and go to the next picture (a fast cull costs no drawing time; it stays out when the item is loaded again; **Ctrl+Z** brings it back) |
| **Space**, or **Ctrl+Enter** (also while typing) | draw / new seeds |
| click a picture on the left | the models draw from it |
| **Esc** | stop (and stop the queue) |
| arrow keys | choose a picture in the round |
| **PgUp** / **PgDn** | item before / after (only the items the Find box lets through) |
| **Home** / **End** (or `,` `.`) | earlier / later round |
| **Ctrl+Z** | undo: the last keep, setting change or N, then the one before (this session; one done while the other set of pictures was shown, the game's or the inbox, waits until that set is shown again) |
| **Ctrl+Left** / **Ctrl+Right** (or **Ctrl+[** / **Ctrl+]**) | fold or open the left / right panel |
| **Ctrl+F** or **/** | the Find box |
| **Q** / **R** | this item on or off the queue / run the queue |
| **1** **2** **3** | the right panel: Chosen, Settings, Compare |
| **F1** to **F12** | the presets, in the order of the bar |
| **O** / **M** | the original's colours / the model's own |
| **V**, or **Kept set** under the item | the kept set: every kept sprite of the set shown (the game's or the inbox) beside its original, at 1x and 2x; only to look at, **Esc** closes it. The set check frames in gold (a mark only, never a filter) a kept sprite whose outline is 2 pixels thick in places, whose lone pixels are well above the set's middle (over 1.5 x the median and 5 points), or that has colours none of the set's originals use; hover it for why. Not in the GUICy face yet (`--face guicy`): there V only says so |
| hold **B** | the chosen sprite and the original swap places at the same size while held (the fastest check of pose and colour); the Nuklear face only, the GUICy face does not take B |
| **C**, or **Write credits** under Pictures (inbox set only) | write `CREDITS.txt` in `out\inbox-set\kept`: title, author, source and licence of each kept inbox picture whose licence asks for credit (CC-BY, OGA-BY), CC0 / Public Domain listed apart; rebuilt each time, so an undone keep drops out |

No key does anything while a text box or a number is being typed in (but Ctrl+Enter); **Esc** leaves the text box.
The lines between the panels can be dragged (double-click: the standard width); the window is never smaller than
900 x 600, so Draw, Keep and the original stay in sight.
**Draw** and **Stop** sit over the pictures with the status line under them; the models still to get are folded into
one row (**N more models to get...**). The window comes back where and as big as it was, on the panel it showed.

- **Item**: choose a sprite from the list, or step with `<` and `>`. **Find** narrows the list (and `<` `>`, PgUp/PgDn):
  words that must all fit, each a number (the item's number starts with it), `kept`, `new` (not kept), `tilted`,
  `queued`, or a part of the name; Enter goes to the first. Three pictures are shown: the original, your own
  enlarged one (`enlarged =`) and the item stood upright.
- **Queue**: **Queue it** puts the item on the queue (**Queue found**: every item the Find box lets through); **Run
  queue** draws a round of each in turn, with the model counts and settings as they are, e.g. overnight
  (`work\queue.txt`).
- **Upright**: a hand-made upright picture (`upright =` folders, 32 x 32) always wins. Otherwise voxup stands the item up
  itself (`src/upright.c`): turned with cleanEdge (torcado's pixel-art rotation, no new colours), black outline steps
  only when the original has an outline, drawn at 1.5 x and smaller until it fits 32 x 32. **Auto** does this only
  when the original lies tilted (its long axis 20 to 70 degrees off level; snapped to 45, 26.6 or 63.4 degrees);
  **Turn right 45** / **Turn left 45** force it; **Off**. **Classic** (blade centre between two pixel columns) or
  **Centred** (one-pixel point); the grip as it is, a slimmer sword grip (below the crossguard), or a slimmer shaft.
  It is kept as `work\NNN\upright.png` (a touch-up made there stays) until **Remake**. The models are given the same
  turn drawn large and clean from the original.
- **Draw from**: click one of the three pictures: the models are given that one (it is framed; saved per item; the
  upright one when the item has it). A drawing
  made from the upright picture is shrunk into the upright picture's box. Each has its own description
  (`desc.txt`, `desc-upright.txt`). With no upright description yet, one is made from the other ("lying diagonally"
  becomes "standing straight upright", or a sentence saying so is added); check it before drawing.
- **What it is**: a description of the item; it goes into the prompt in place of `{d}`. Saved per item.
- **Engine**: **Built-in** draws the models that have `sd` lines inside voxup (no ComfyUI; the model stays loaded between
  rounds); **ComfyUI** draws them in ComfyUI. A model only one of them can draw always uses that one.
- **Models**: how many pictures each model draws in a round (0 to 20, at most 40 a round). **Only** = that model alone.
  A model not on your computer yet shows **Get N GB**: first its licences are shown (**Read** opens one; **Accept and
  get**, asked once per model and kept in voxup.ini `licence_ok =`), then its files are downloaded in the background
  into `model_files =` (each file as `.part` until it is complete, the right size and its SHA-256 matches; a damaged one
  is removed and got again; a stopped download goes on from where it stopped; files two models share are got once;
  free disk space is checked first). A model behind a Hugging Face login asks for a token once: it is typed as stars
  and kept in Windows' Credential Manager, never in a file or the log.
- **Draw / New seeds**: ComfyUI is started hidden the first time (about 30 s). Each picture appears as soon as it is
  ready; the one drawing shows its progress (the built-in engine's steps, else the time against that model's usual).
  **Stop** stops after the picture being drawn.
- **< Back / Next >**: earlier rounds; they are kept on disk.
- **Click a picture**: it is shown large beside the original and the model's own drawing. **Keep this one** writes it
  into every `game =` folder of voxup.ini (a picture already there is backed up first, under `work\backup`); one bigger
  than `game_max` goes to `work\export`. Every keep is a line in `work\keep.txt`. **Undo the last keep** (until voxup is closed) puts the
  pictures from before back (a kept picture that replaced nothing is moved to `work\backup\STAMP-undone`, not deleted).
  **Keep writes an indexed PNG** (under the chosen picture; off by default, pick.ini `keep_indexed=1`): the kept picture
  is written as an 8-bit palette PNG (colour type 3) instead of RGBA:
  - index 0 is clear when the sprite has clear pixels;
  - then the palette's own order when the colours come from a palette, else the order the colours first appear in
    the original;
  - then any other colours.
  A sprite with more than 256 colours or half-clear pixels is written as RGBA, as before, and the status line says so.
  Every game folder (and `work\export`) gets the same file.
  Each picture in a round shows the original small in its corner. **After Keep: the next new item** goes on to the
  next item not kept yet by itself.
- **Presets** (the bar over the pictures): one click takes a set of shrink settings (Standard, Clean patches, Sword,
  Round thing, No outline, Outline auto, and your own: **Save as preset** in the settings). The size, fit and colours
  stay as they are. The one in use is lit.
- **Compare** (right panel): the chosen drawing through every preset side by side, the original and the upright
  picture beside, each with a score: **fit** (how much the sprite and the original's, or the upright picture's, shape
  cover each other), **col** (how far its colours are from the original's), **lone** (single pixels of a colour).
  Click one to use it.
- **Prompts**: each model's prompt, editable, with a button back to the standard one. For a model that repaints the
  item's picture (Stable Diffusion): **How much may change** (5 to 100 %) and **Its LoRA** (0 to 200 %), saved per model.
- **Shrink settings** (right panel): every step between the model's drawing and the sprite, below. Changing a setting
  makes the shown round again from the stored drawings, without drawing again. **These settings for this item only**
  keeps them in the item's folder (`shrink.txt`); the other items keep the common ones.
- **Pictures: The game's / Inbox**: the inbox takes pictures sent from elsewhere (for example a picture-finding tool
  that saves `TITLE.png` and `TITLE.LICENSE.txt` into `out\inbox` beside voxup.exe). **Inbox** takes each new 16 x 16
  .png into a set of its own (`out\inbox-set`: numbered sprites, its names, its licences) and shows it; anything else is
  named in the Problem line with the reason.
  - A picture is taken only when its `TITLE.LICENSE.txt` has a `License :` line naming CC0, CC-BY (also written
    "CC BY" or "CC Attribution"), OGA-BY, or Public Domain / Public Domain Mark (recorded as PD).
  - Refused: NC, ND, SA (ShareAlike), GPL, "see page", a licence marked not sure ("(check)", "unverified" or "?"), and
    any other or unknown licence (e.g. "OGA" alone).
  - A picture whose licence file has not arrived yet waits, and is taken once it is there.
  - A picture or licence written in the last 5 s waits (it may still be being copied).
  - One that cannot be read, or a licence with no `License :` line, waits for up to a minute before it is refused.

  Keeps go to `out\inbox-set\kept`, each with its licence beside it; the
  game's folders are never touched while the inbox is shown. **The game's** goes back.

## The models
`models/models.txt` lists them. A model can have a ComfyUI API graph `models/ID.json` (written from ComfyUI's own
workflow templates; `"@IMAGE@"`, `"@PROMPT@"`, `"@SEED@"`, `"@PREFIX@"`, `"@STRENGTH@"` and `"@LORA@"` are filled in
for each picture), `sd` lines for the built-in engine (the files it loads and its settings, by stable-diffusion.cpp's
option names), or both. Adding a model is a block in models.txt (and a graph file); no code changes.

| id | model | steps | built-in | ComfyUI |
|---|---|---|---|---|
| klein | FLUX.2 Klein 4B (base) | 20 | yes | yes |
| kontext | FLUX.1 Kontext dev | 24 | yes | yes |
| klein4f | FLUX.2 Klein 4B (distilled) | 4 | yes | yes |
| klein9kv | FLUX.2 Klein 9B KV | 4 | | yes |
| flux3k | FLUX.3 Image Klein (GGUF Q8) | 8 | yes | |
| qwen2511g | Qwen-Image-Edit 2511 (GGUF Q4_K_M) + Lightning LoRA | 4 | yes | |
| qwen2511f | Qwen-Image-Edit 2511 + Lightning | 4 | | yes |
| qwen2511 | Qwen-Image-Edit 2511 | 40 | | yes |
| longcat | LongCat-Image-Edit | 50 | | yes |
| mageturbo | Mage-Flow-Edit turbo | 4 | | yes |
| boogu | Boogu-Image 0.1 edit | 25 | | yes |
| joyai | JoyAI-Image-Edit | 40 | | yes |
| omnigen2 | OmniGen2 | 20 | | yes |
| sdxlpix | Stable Diffusion XL 1.0 + Pixel Art XL LoRA (repaints the picture) | 30 | yes | yes |
| iris | Iris-3B turbo: more detail, more lone pixels (about 17 % vs 7 %), sometimes draws small | 4 | yes | |

A `shrink KEY=VALUE ...` line in a model's block sets those shrink settings over yours, for that model's drawings only.
Iris has one: its settings were fixed before a fair test on 12 items it was not tuned on, where it matched the originals
better than ERNIE turbo (local notes, 2026-12-02). ERNIE turbo stays the one recommended.

Each model's own licence applies to its files (see their Hugging Face pages, linked in models.txt).

## Shrink settings
A new work folder starts with **the start settings**: Grid snap, lone pixels and doubled corners cleaned, and the
original's small colours kept, and the outline always one pixel thick (Outline, "Always one pixel": the model's own
dark rim inside the outline is filled with the colour beside it). **Back to Lanczos** gives the standard pipeline (the one `--shrinkcheck` proves); **The
start settings** brings the start set back. Settings already saved in pick.ini are never changed.

In pipeline order (`src/shrink.c`, sources in its header):
- **Size**: 16 x 16, 32 x 32, or any width and height (1 to 128). **Fit**: the original's own box (scaled), the whole
  sprite, or stretched; a margin kept free.
- **Cutting out the background**: distance from the corners' colour; plain magenta too; the cover a pixel needs;
  optionally a flood from the border through near-background pixels (the pink fringe and the model's shadow go too,
  holes inside the item stay).
- **Before shrinking**: contrast, brightness, saturation; median or bilateral smoothing; sharpening at the size of a
  sprite pixel.
- **Method**: Lanczos (standard), Nearest, Box, Bilinear, Bicubic, Mitchell-Netravali, Gaussian, Median, Majority (the
  commonest colour of each pixel's area), **DPID** (Weber et al., *Rapid, Detail-Preserving Image Downscaling*,
  SIGGRAPH Asia 2016), **SAID** (Arjun, Mitra, Ghosh, *Structure Aware Image Downscaling*, arXiv 2510.22551, 2025; the
  paper gives no values, ours are our own reading), **Superpixels** (after Gerstner et al., *Pixelated Image
  Abstraction*, NPAR 2012), **2-step** (Lanczos to 4 x, then the commonest colour 4 x to 2 x to 1 x). Optionally in
  linear light (thin bright and dark edges are not muddied), and the shape decided on its own (half-covered pixels and
  thin lines kept). Then pinholes filled.
- **Colours**: the original's own, the original's with darker and lighter shades, the model's own (background pink
  still snapped), the model's own as drawn, or N colours found (k-means or median cut); nearest by RGB, Lab or weighted
  RGB; Floyd-Steinberg, Atkinson or ordered (Bayer) dithering; or one colour per patch (each patch of like colour
  takes the palette colour most of its pixels are nearest to, in Lab).
- **The model's black line**: take it off (1 to 4 layers) or leave it.
- **Clean-up**: lone pixels take their neighbours' colour; doubled corners in black lines removed.
- **Outline**: none, black, black with corners, selective (a darker shade of the colour beside it), or auto (black
  only when the original has an outline); 1 to 4 pixels thick (1 standard). Black bites into the body can be filled
  and 2 x 2 black blocks broken up. Without an outline the edge can be rough (as shrunk) or smooth (steps evened out with whole
  pixels, no see-through pixels).

## Command line
- `voxup --models`: which models are ready and what each still needs.
- `voxup --to32 DRAWING.png ITEM OUT.png [--own]`: one drawing to the standard 32 x 32 sprite.
- `voxup --shrink DRAWING.png ITEM OUT.png [key=value ...]`: one drawing through any shrink settings (the names are
  those in `work\pick.ini`'s `shrink.` lines, e.g. `method=9 outline=3 othick=2 size=2 cw=24 ch=40`).
- `voxup --upright SPRITE.png OUT.png [turn=auto|force|DEG] [style=classic|centred] [slim=off|sword|shaft]
  [outline=auto|on|off] [big=PX]`: a sprite stood upright at 32 x 32 (with `big=`: the large clean picture the models
  get). `turn=auto` leaves an item that is not tilted alone and says so; `turn=force` turns it anyway.
- `voxup --shrinkall DIR OUTDIR [key=value ...] [palfile=PATH]`: every drawing in `DIR\NNN\*-sSEED.png` through those
  settings into `OUTDIR\NNN-*.png`, to measure settings against each other.
- `voxup --shrinkcheck DIR`: the pipeline with its standard settings against `--to32` on every drawing in
  `DIR\NNN\*-sSEED.png` (they must be equal).
- `voxup --face guicy` (or `--face nuklear`): which library draws the window, for this start (it wins over voxup.ini's
  `face =`). It may stand anywhere on the command line, with `--selftest` too: the shot is then GUICy's picture (a
  32-bit BMP).
- `voxup --selftest SHOT.bmp [ITEM] [--get ID] [--draw ID N ...] [--seeds A,B] [--set key=value] [--tab 0|1|2] [--from tool|upright|original] [--keep ...] [--undo ...] [--find TEXT] [--redraw N] [--fake-draw MS] [--cull N] [--indexed] [--inbox --inbox-dir DIR] [--credits ...] [--switch ...] [--poll-time] [--churn N] [--undos N] [--key CODE ...] [--click X,Y[,N]] [--size WxH] [--split L,R] [--drag X1,Y1,X2,Y2] [--fold L,R] [--dpi N] [--type TEXT] [--contrast] [--pick-folder DIR] [--accept-licence] [--novulkan]`:
  the window off screen, never shown; it can get a model, draw, set shrink settings, press Keep (into
  `work-selftest\selftest-game`) and undo it, use the Find box, throw picture N out, and press keys (Windows key
  codes, e.g. 34 PgDn, 82 R), click the mouse (N: 1 click, 2 double-click, 3 right-click; never into the real game folders), then writes the window's picture.
  `--keep` and `--undo` may repeat; `--size` the window, `--split` the side panels' widths, `--drag` a divider (posted to
  the hidden window), `--fold` a side folded, `--dpi` the window as on a monitor of that DPI, `--type` text typed into the box clicked last, `--contrast` each text
  colour's contrast in the log, `--pick-folder` the folder picker's answer, `--accept-licence` the licence click,
  `--novulkan` as if the graphics driver had no Vulkan.
  `--fake-draw MS` draws with no engine and no GPU: each picture is a wait, then the model's own input picture saved as
  the drawing. `--cull N` presses N (throw out, no new one) on N finished pictures while the round still draws. `--indexed` turns
  "Keep writes an indexed PNG" on for `--keep`.
  `--inbox --inbox-dir DIR` takes the pictures in the sandbox `DIR\inbox` into `DIR\inbox-set` and shows that set.
  `--inbox` without `--inbox-dir`, or with the exe's own `out` folder, is refused. A self-test never reads, marks or
  takes the real `out\inbox`; without `--inbox-dir` its inbox is `work-selftest\selftest-inbox`. `--poll-time` logs how long the inbox's 2 s poll takes. `--churn N` makes N setting changes after the keeps, each
  its own undo step; `--undos N` presses Ctrl+Z N times. `--switch` (may repeat) shows
  the other set (the game's / the inbox) after the keeps and before the undos. `--credits` presses Write credits after the keeps; a second one
  presses it again after the undos. With `--inbox`, ITEM chooses that picture of the inbox set.
- `voxup IN.raw OUT.raw [switches]`: the older voxel upscaler, retired on 2026-12-02. It now only says so and exits
  with code 2; its source is kept in `old/voxup.c`, which the build no longer compiles.

## Building
`build.cmd` with [LLVM clang](https://github.com/llvm/llvm-project) for the MinGW target on the PATH (or set `LLVM_ENV`
to a .cmd that puts it there). It builds `voxup.exe` beside it, drawing with ComfyUI.
- `OUTEXE` sets where the exe goes, and `OBJDIR` the object files' folder. A test build while voxup is open uses its own,
  e.g. `set OUTEXE=work\voxup-test.exe` and `set OBJDIR=work\obj`.
- A voxup.exe that is running is never overwritten: the build stops before compiling and says so.
- `tests\run_all.py` runs the hidden self-tests against such a test build; `tests\README.md` says how.
- `voxup --unitcheck tests\licences.txt` checks the pure parts on their own.
- `voxup --goldencheck MANIFEST` makes a frozen corpus again with the settings people use, and compares each sprite's
  pixel hash. `--goldenmake IN OUT` fills a manifest in.
- `voxup --shrinkrace MANIFEST` shrinks the same lines (and each palette line with three other palettes) on three
  threads at once and checks each sprite and grid is the same as one after another.
- `voxup --replay SETDIR ITEM [--out FILE]` makes a kept sprite again from its stored drawing with the settings Keep
  recorded in `NNN\kept.txt`, and prints its SHA-256 and whether it equals the kept file. `--replayall SETDIR [--out DIR]`
  does every kept item. Nothing is written without `--out`, and never into the set or a game folder.

### The built-in engine
`build.cmd sd` builds voxup with [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) (MIT) inside,
on Vulkan, so models with `sd` lines draw without ComfyUI. stable-diffusion.cpp is not in this repository; get it and
build it first with the same clang and the [Vulkan SDK](https://vulkan.lunarg.com/):

```
git clone --recursive https://github.com/leejet/stable-diffusion.cpp
cmake -S stable-diffusion.cpp -B sd-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang ^
  -DCMAKE_CXX_COMPILER=clang++ -DSD_VULKAN=ON -DGGML_OPENMP=OFF -DSD_WEBP=OFF -DSD_WEBM=OFF
cmake --build sd-build
set SDCPP=%CD%\stable-diffusion.cpp
set SDCPP_BUILD=%CD%\sd-build
build.cmd sd
```

(clang for MinGW also needs `--target=x86_64-w64-windows-gnu`, `-D_WIN32_WINNT=0x0A00` and `-static` at link time,
in `CMAKE_C_FLAGS`, `CMAKE_CXX_FLAGS` and `CMAKE_EXE_LINKER_FLAGS`.) The engine uses the same model files as ComfyUI.
On the graphics card it shares, voxup asks a ComfyUI it started to let go of its models before drawing built-in.

## Third-party code
`src/third_party`: Nuklear and its GDI backend, stb_image and stb_image_write, each public domain / MIT, and GUICy (MIT), at the commits
in `src/third_party/VERSIONS.txt`. stable-diffusion.cpp and its ggml (MIT) are linked in by `build.cmd sd`, not kept here. The resampling follows Pillow's and the model graphs follow ComfyUI's workflow
templates; their notices are in [THIRD_PARTY.md](THIRD_PARTY.md). No AI model is included.

## Licence
voxup's own code is under the [MIT licence](LICENSE). The third-party code keeps its own notices (above), and each
model's own licence applies to its files.

## Credits
Most of voxup was written by Claude, Anthropic's AI, working on the design with the repository's owner.
