# voxup's tests

`run_all.py` runs voxup's hidden self-tests against a test build. Each run is hidden (no window, no focus) and below
normal priority. There is no GPU work: the drawings come from `--fake-draw`. Everything is made in the `--work` folder.

```
build:  set OUTEXE=work\voxup-test.exe & set OBJDIR=work\obj & build.cmd sd
run:    python -E -P tests\run_all.py --exe work\voxup-test.exe --work work\tests --sprites ORIGINALS
            --models models --model-files MODEL_FILES --model erniet
            [--base-exe EARLIER.exe] [--pick WORKFOLDER] [--pngcheck pngcheck.exe] [--only cull,licence,...]
```

- `--model` must be a model that is ready (its files present). Only its name is used.
- `--base-exe`: Keep must write byte-identical files to that earlier build, with the new options off.
- `--pick`: `--shrinkcheck` on a work folder with drawings, and the replay check's drawings (copied). It only reads that folder.
- `--pngcheck`: `pngcheck.c` built against a game's own PNG reader, which decodes the indexed keep.
- The indexed-PNG check needs numpy and Pillow. Under `python -I` it is skipped.

It exits 0 when every check passed; each check prints PASS, FAIL or SKIP.

`--unitcheck` checks six things:
- the licence lock against the table;
- the indexed PNG round trip and its fallbacks;
- the Hugging Face token's hosts;
- every shrink setting's set, get and clamp;
- the pick.ini round trip;
- the key table: every entry has a handler, no key twice, every key taken comes from the table, and the shown key list
  (read back from its text) names each entry once.

`licences.txt` is the licence lock's table: `take|LICENCE` or `refuse|LICENCE`, one per line. Fields after the
second are free for other tools that share it.

A golden manifest's lines are `DRAWING|ORIGINAL|SETTINGS|SHA256`, with paths relative to the manifest. Write the
lines with `-` in place of the hash, then run `voxup --goldenmake IN OUT` once with a known-good build to fill them in.

| Check | What it proves |
|---|---|
| gyface | the window's second face, GUICy: the standard face is still Nuklear; `--face guicy` and voxup.ini `face = guicy` choose GUICy (`--face nuklear` wins over the ini); its shot is GUICy's own picture; a click on the second picture and Keep keep that picture; `--contrast` finds no text colour below 4.5 : 1 |
| keys | the key list (`--keys-open`) names every kind of key, Ctrl combos included; Q pressed through the window queues the item |
| left | the round line's "N left": a round of 4, one thrown out (Right, N), one kept: 2 left, also when loaded again |
| churn | a keep, then 70 setting changes, then 71 Ctrl+Z: the keep is still undone (setting changes have their own stack) |
| plain | (with `--llvm-env ENV.cmd`) `build.cmd` without `sd`, the ComfyUI-only build, compiles with no warning |
| unit | `voxup --unitcheck tests\licences.txt` checks six things (above) |
| golden | `voxup --goldencheck MANIFEST` (with `--golden`): a frozen corpus through the start set, every preset, outline 5, the EGA palette and more, against the sprites' pixel hashes as made once |
| race | `voxup --shrinkrace MANIFEST` (with `--golden`): the same lines shrunk on 3 threads at once give the same sprites and grids as one after another |
| poll | the inbox's 2 s poll stays under 1 ms with 500 entries (imported.txt cached) |
| half | a half-copied picture or licence waits and is taken once complete; an old broken one is refused |
| shrinkcheck | the standard pipeline is unchanged |
| cull | N during a draw, then Keep keeps the chosen seed; culled pictures stay out on reload |
| undo | Ctrl+Z order: keep, then each cull |
| keep_same | Keep and Keep+undo byte-identical to `--base-exe` |
| indexed | the indexed keep, the EGA order, export and the RGBA fallback (and the game's reader) |
| licence | the inbox licence lock on 20 planted files, and a licence that arrives late |
| sandbox | self-tests never touch the real `out\inbox` |
| switch | undo and the queue stay in their own set (game / inbox), switching with the I / G keys; I and G pressed through the window switch the set |
| blink | hold B: the chosen sprite and the original swap places in the right panel; two plain shots equal, the B shot differs only in the right panel |
| overview | V: the kept-set page: 8 planted keeps all shown, nothing in the set's folder changed, V then Esc gives the window back as it was |
| setcheck | the set check: a sandbox set of 7 keeps, one planted bad (2-pixel outline, lone pixels, a colour no original uses) is marked for all three, the six clean ones not |
| credits | Write credits (C): three planted sidecars (CC-BY with author and address, CC0, OGA-BY) kept, `CREDITS.txt` read back (ASCII, CRLF, each once, CC0 apart); one keep undone and the file written again without it; refused while the game's set is shown |
| replay | `--replayall`: five keeps (plain, indexed, EGA palette, an export, a fake draw) made again from their drawings equal the kept files; one item's SHA-256; `--out` inside the set refused; a changed setting, a lost drawing and an old record are each caught |
