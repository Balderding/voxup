# tests/run_all.py: voxup's hidden self-tests in one place (MCP review 2026-12-02, items 2 and 7).
# Every run is hidden (no window, no focus) and below normal; everything is made in the --work folder; nothing under
# the user's own work folder or out\inbox is touched. No GPU: drawings come from --fake-draw.
#
#   python -I tests\run_all.py --exe TEST.exe --work SCRATCH --sprites ORIGINALS --models MODELS --model-files FILES
#                              --model ID [--base-exe BASE.exe] [--pick PICKDIR] [--pngcheck PNGCHECK.exe]
#                              [--golden MANIFEST] [--llvm-env ENV.cmd] [--only NAME,...] [--no-skip]
#
#   --exe          the voxup.exe to test (build one with OUTEXE=..., never over an open voxup.exe)
#   --work         a scratch folder for the test folders (made; its test folders are replaced on each run)
#   --sprites      the 16 x 16 originals (NNN.png); items 000, 004, 059 and 001-020 are used
#   --models       voxup's models folder (models.txt); --model-files: where the model files are (model_files =)
#   --model        a model id that is ready there (its files present); only its name is used, nothing is drawn
#   --base-exe     an earlier voxup.exe: Keep must write byte-identical files to it (with the new options off)
#   --pick         a work folder with drawings: --shrinkcheck on it (read only)
#   --golden       a --goldencheck manifest (DRAWING|ORIGINAL|SETTINGS|SHA256) with its frozen corpus beside it;
#                  --shrinkrace runs its lines on 3 threads at once against one after another
#   --llvm-env     a .cmd that puts clang on the PATH (build.cmd's LLVM_ENV): build.cmd without sd is compiled too
#                  (not again when src, models, build.cmd and this file are the same as at the last passing build in --work)
#   --no-skip      that build made every time
#   --pngcheck     tests\pngcheck.c built against uwr's png.c: the indexed keep decoded by the game's own reader
# Exit code 0 when every check passed; each check prints PASS / FAIL / SKIP lines.
import argparse, hashlib, os, shutil, struct, subprocess, sys, time, zlib

HIDDEN = 0x00004000 | 0x08000000          # BELOW_NORMAL_PRIORITY_CLASS | CREATE_NO_WINDOW
A = None
RESULTS = []


def report(name, ok, note=""):
    RESULTS.append((name, ok))
    print("%-5s %s%s" % ("PASS" if ok is True else "SKIP" if ok is None else "FAIL", name, "  " + note if note else ""), flush=True)


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()


def tree(d, skip=(".log", ".ini", ".bmp")):
    out = {}
    for r, _, fs in os.walk(d):
        for f in fs:
            if f.endswith(skip): continue
            p = os.path.join(r, f); out[os.path.relpath(p, d)] = sha(p)
    return out


def folder(name, exe=None):
    """a fresh test folder in --work with a copy of the exe and a voxup.ini of its own"""
    T = os.path.join(A.work, name)
    if os.path.exists(T): shutil.rmtree(T)
    os.makedirs(T); shutil.copy(exe or A.exe, os.path.join(T, "voxup.exe"))
    with open(os.path.join(T, "voxup.ini"), "w", encoding="utf-8") as f:
        f.write("sprites = %s\nmodel_files = %s\nmodels = %s\nwork = %s\nitems = 320\n" % (
            A.sprites, A.model_files, A.models, os.path.join(T, "pick")))
    for it in (0, 4):                    # a description each: voxup draws nothing for an item without one
        d = os.path.join(T, "pick-selftest", "%03d" % it); os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "desc.txt"), "w", encoding="utf-8").write("a test item, standing straight upright")
    return T


def run(T, args, wait=True):
    cmd = [os.path.join(T, "voxup.exe"), "--selftest", os.path.join(T, "shot.bmp")] + args
    if not wait: return subprocess.Popen(cmd, creationflags=HIDDEN)
    subprocess.run(cmd, creationflags=HIDDEN, capture_output=True)
    p = os.path.join(T, "out", "voxup.log")
    return open(p, encoding="utf-8", errors="replace").read().split("voxup started")[-1] if os.path.exists(p) else ""


def aged(d, secs=120):
    """every file in d made secs old: sent a while ago, so voxup does not wait for its copy to finish"""
    t = time.time() - secs
    for f in os.listdir(d): os.utime(os.path.join(d, f), (t, t))


SEEDED = {}


def seeded(name, exe=None):
    """a test folder whose item 004 has a round of 4 stored (fake) drawings. The round is drawn once per exe and run
    (in "seed_master"); each caller gets a fresh folder with a copy of its pick-selftest (and its log)"""
    key = exe or A.exe
    if key not in SEEDED:
        M = folder("seed_master%d" % len(SEEDED), exe)
        run(M, ["4", "--fake-draw", "100", "--draw", A.model, "4"])
        SEEDED[key] = M
    M = SEEDED[key]; T = folder(name, exe)
    shutil.copytree(os.path.join(M, "pick-selftest"), os.path.join(T, "pick-selftest"), dirs_exist_ok=True)
    if os.path.exists(os.path.join(M, "out")): shutil.copytree(os.path.join(M, "out"), os.path.join(T, "out"), dirs_exist_ok=True)
    if os.path.exists(os.path.join(M, "shot.bmp")): shutil.copy2(os.path.join(M, "shot.bmp"), os.path.join(T, "shot.bmp"))
    return T


# ---------------------------------------------------------------- the checks
def t_shrinkcheck():
    if not A.pick: return report("shrinkcheck", None, "no --pick")
    r = subprocess.run([A.exe, "--shrinkcheck", A.pick], capture_output=True, text=True, creationflags=HIDDEN)
    last = (r.stdout + r.stderr).strip().splitlines()[-1] if (r.stdout + r.stderr).strip() else ""
    n = int(last.split()[0]) if last[:1].isdigit() else 0
    report("shrinkcheck", r.returncode == 0 and n > 0 and " 0 differ" in last, last)


def t_cull():
    T = folder("cull")
    log = run(T, ["4", "--fake-draw", "500", "--draw", A.model, "6", "--cull", "3", "--keep"])
    culled = [l.split("seed ")[1].split(")")[0] for l in log.splitlines() if "[selftest] N on picture" in l]
    kept = [l.split("seed ")[1].split()[0] for l in log.splitlines() if "[selftest] Keep on picture" in l]
    kt = os.path.join(T, "pick-selftest", "keep.txt")
    keep_line = open(kt, encoding="utf-8").read() if os.path.exists(kt) else ""
    ok = len(culled) == 3 and kept and kept[0] not in culled and ("seed %s " % kept[0]) in keep_line and " ERR " not in log
    report("cull during a draw, then Keep keeps the chosen seed", ok, "culled %s, kept %s" % (culled, kept))
    log2 = run(T, ["4"])
    rj = open(os.path.join(T, "pick-selftest", "004", "rejected.txt")).read().split()
    report("culled pictures stay out on reload", all(c in rj for c in culled) and " ERR " not in log2)


def t_undo_order():
    T = folder("undo")
    log = run(T, ["4", "--fake-draw", "300", "--draw", A.model, "4", "--cull", "2", "--keep", "--undo", "--undo", "--undo"])
    seq = [l for l in log.splitlines() if "keep is undone" in l or "brought back" in l]
    rj = open(os.path.join(T, "pick-selftest", "004", "rejected.txt")).read()
    ok = len(seq) == 3 and "keep is undone" in seq[0] and rj.count("UNREJECT") == 2
    report("Ctrl+Z order: the keep, then each cull (UNREJECT written)", ok)


def keep_files(T):
    g = os.path.join(T, "pick-selftest", "selftest-game")
    return {s: (sha(os.path.join(g, s, "004.png")) if os.path.exists(os.path.join(g, s, "004.png")) else None) for s in ("data", "dist")}


def t_keep_same():
    if not A.base_exe: return report("Keep byte-identical to --base-exe", None, "no --base-exe")
    src = seeded("seed_keep")
    res = {}
    for tag, exe in (("base", A.base_exe), ("new", A.exe)):
        for extra in ([], ["--undo"]):
            T = folder("keep_%s_%d" % (tag, len(extra)), exe)
            shutil.copytree(os.path.join(src, "pick-selftest"), os.path.join(T, "pick-selftest"), ignore=shutil.ignore_patterns("selftest-game", "backup"), dirs_exist_ok=True)
            run(T, ["4", "--keep"] + extra); res[(tag, len(extra))] = keep_files(T)
    ok = res[("base", 0)] == res[("new", 0)] and res[("base", 0)]["data"] and res[("base", 1)] == res[("new", 1)]
    report("Keep and Keep+undo byte-identical to --base-exe", bool(ok))


def png_chunks(p):
    d = open(p, "rb").read(); i = 8; out = {}
    while i < len(d):
        n = struct.unpack(">I", d[i:i + 4])[0]; t = d[i + 4:i + 8].decode()
        if struct.unpack(">I", d[i + 8 + n:i + 12 + n])[0] != zlib.crc32(d[i + 4:i + 8 + n]): raise ValueError("CRC " + t)
        out[t] = d[i + 8:i + 8 + n]; i += 12 + n
    return out


def t_indexed():
    try:
        import numpy as np
        from PIL import Image
    except ImportError:
        return report("indexed PNG keep", None, "needs numpy + Pillow")
    src = seeded("seed_ix")

    def keep(name, extra, noise=False):
        T = folder("ix_" + name)
        shutil.copytree(os.path.join(src, "pick-selftest"), os.path.join(T, "pick-selftest"), ignore=shutil.ignore_patterns("selftest-game", "backup"), dirs_exist_ok=True)
        if noise:
            rng = np.random.default_rng(1); d = os.path.join(T, "pick-selftest", "004")
            for f in os.listdir(d):
                if f.endswith(".png") and not f.endswith("-32.png") and "-s" in f:
                    a = np.asarray(Image.open(os.path.join(d, f)).convert("RGB")).astype(int)
                    Image.fromarray(np.clip(a + rng.integers(-40, 41, a.shape), 0, 255).astype(np.uint8)).save(os.path.join(d, f))
        log = run(T, ["4", "--keep"] + extra)
        ex = os.path.join(T, "pick-selftest", "export")
        if os.path.isdir(ex): fs = [os.path.join(ex, f) for f in os.listdir(ex) if f.endswith(".png")]; return fs + fs, log   # not the .recipe.txt beside it
        return [os.path.join(T, "pick-selftest", "selftest-game", g, "004.png") for g in ("data", "dist")], log

    def rgba(p): return np.asarray(Image.open(p).convert("RGBA"))

    def same(a, b):
        ca, cb = a[..., 3] == 0, b[..., 3] == 0
        return bool((ca == cb).all() and (a[~ca] == b[~cb]).all())

    def uwr(p):
        if not A.pngcheck: return None
        r = subprocess.run([A.pngcheck, p, p + ".raw"], capture_output=True, text=True, creationflags=HIDDEN)
        if r.returncode: return False
        w, h = map(int, r.stdout.split()); return np.frombuffer(open(p + ".raw", "rb").read(), np.uint8).reshape(h, w, 4)

    BIG = ["--set", "size=2", "--set", "cw=64", "--set", "ch=64"]
    base, _ = keep("rgba", [])
    cases = (("start", ["--indexed"], False, 3), ("ega", ["--indexed", "--set", "colours=7", "--set", "palid=1"], False, 3),
             ("export", ["--indexed"] + BIG, False, 3), ("fallback", ["--indexed", "--set", "colours=3", "--set", "size=2", "--set", "cw=128", "--set", "ch=128"], True, 6))
    for name, extra, noise, want_type in cases:
        files, log = keep(name, extra, noise)
        if not all(os.path.exists(f) for f in files): report("indexed: " + name, False, "no file"); continue
        c = png_chunks(files[0]); ok = c["IHDR"][8] == 8 and c["IHDR"][9] == want_type and sha(files[0]) == sha(files[1])
        note = "type %d" % c["IHDR"][9]
        if name == "start": ok &= same(rgba(files[0]), rgba(base[0])); note += ", pixels = the RGBA keep"
        if name == "ega":
            EGA = [int(x, 16) for x in "000000 0000AA 00AA00 00AAAA AA0000 AA00AA AA5500 AAAAAA 555555 5555FF 55FF55 55FFFF FF5555 FF55FF FFFF55 FFFFFF".split()]
            pl = c["PLTE"]; cols = [pl[i] << 16 | pl[i + 1] << 8 | pl[i + 2] for i in range(0, len(pl), 3)][1 if "tRNS" in c else 0:]
            pos = [EGA.index(x) if x in EGA else -1 for x in cols]; ok &= -1 not in pos and pos == sorted(pos); note += ", EGA order"
        if name == "fallback": ok &= "written as RGBA" in log
        u = uwr(files[0])
        if u is None: note += ", uwr decode skipped (no --pngcheck)"
        elif u is False: ok = False; note += ", uwr REFUSES it"
        else: ok &= same(u, rgba(files[0])); note += ", uwr = PIL"
        report("indexed: " + name, bool(ok), note)


LIC = {"a_cc0": "CC0", "b_ccby4": "CC-BY 4.0", "c_mix": "CC0 + CC-BY", "d_ccbysa": "CC-BY-SA 3.0", "e_nc": "CC-BY-NC 4.0",
       "f_nd": "CC Attribution-NoDerivs", "g_gpl": "GPL / CC-BY-SA", "h_see": "CC (see page)", "i_pd": "Public Domain",
       "k_noline": None, "l_oga": "OGA", "m_attr": "CC Attribution", "n_cc0dash": "CC0-1.0", "o_byor0": "CC-BY / CC0",
       "p_pdm": "Public Domain Mark", "q_ogaby": "OGA-BY 3.0", "r_pdcheck": "Public Domain (check)", "s_cc0unver": "CC0 (unverified)", "t_q": "CC-BY?"}
LIC_OK = {"a_cc0", "b_ccby4", "c_mix", "m_attr", "n_cc0dash", "o_byor0", "i_pd", "p_pdm", "q_ogaby"}
LIC_PD = {"i_pd", "p_pdm"}


def t_licence():
    T = folder("lic"); sb = os.path.join(T, "sb"); inbox = os.path.join(sb, "inbox"); os.makedirs(inbox)
    for i, (name, lic) in enumerate(list(LIC.items()) + [("j_late", "LATE")]):
        shutil.copy(os.path.join(A.sprites, "%03d.png" % (i + 1)), os.path.join(inbox, name + ".png"))
        if lic == "LATE": continue
        with open(os.path.join(inbox, name + ".LICENSE.txt"), "w", newline="") as f:
            f.write("Title       : %s\r\nAuthor      : someone\r\n" % name + ("License     : %s\r\n" % lic if lic else "") + "Edits       : none\r\n")
    args = ["--inbox", "--inbox-dir", sb]
    aged(inbox); run(T, args)
    imp = open(os.path.join(sb, "inbox-set", "imported.txt"), encoding="utf-8").read().splitlines()
    taken = {l.split(".png")[0] for l in imp if "\ttaken" in l}; refused = {l.split(".png")[0] for l in imp if "\trefused" in l}
    pd_ok = all(("licence PD (" in l) == (l.split(".png")[0] in LIC_PD) for l in imp if "\ttaken" in l)
    nlic = len(os.listdir(os.path.join(sb, "inbox-set", "licences")))
    report("licence lock: the right ones taken, the rest refused", taken == LIC_OK and refused == set(LIC) - LIC_OK and pd_ok and nlic == len(LIC_OK),
           "taken %d, refused %d" % (len(taken), len(refused)))
    with open(os.path.join(inbox, "j_late.LICENSE.txt"), "w", newline="") as f: f.write("License     : CC0\r\n")
    aged(inbox); run(T, args)
    imp2 = open(os.path.join(sb, "inbox-set", "imported.txt"), encoding="utf-8").read()
    report("licence lock: a picture whose licence comes late is taken then", "j_late.png\ttaken" in imp2)


def t_inbox_sandbox():
    T = folder("sandbox"); real = os.path.join(T, "out"); os.makedirs(os.path.join(real, "inbox")); os.makedirs(os.path.join(real, "inbox-set"))
    shutil.copy(os.path.join(A.sprites, "004.png"), os.path.join(real, "inbox", "real one.png"))
    open(os.path.join(real, "inbox", "real one.LICENSE.txt"), "w").write("License     : CC0\n")
    open(os.path.join(real, "inbox-set", "imported.txt"), "w").write("older.png\ttaken as 000, licence CC0\n")
    sb = os.path.join(T, "sb"); os.makedirs(os.path.join(sb, "inbox"))
    shutil.copy(os.path.join(A.sprites, "059.png"), os.path.join(sb, "inbox", "sandbox one.png"))
    open(os.path.join(sb, "inbox", "sandbox one.LICENSE.txt"), "w").write("License     : CC-BY 4.0\n")
    aged(os.path.join(real, "inbox")); aged(os.path.join(sb, "inbox"))
    before = tree(real); ok = True
    for extra, want in (([], None), (["--inbox"], "needs --inbox-dir"), (["--inbox", "--inbox-dir", real], "is the real inbox's folder"),
                        (["--inbox", "--inbox-dir", real + "\\"], "is the real inbox's folder"), (["--inbox", "--inbox-dir", sb], "took 1")):
        log = run(T, ["4"] + extra); ok &= tree(real) == before and (want is None or want in log)
    took = "sandbox one.png\ttaken" in open(os.path.join(sb, "inbox-set", "imported.txt")).read()
    report("self-tests never touch the real out\\inbox", ok and took)


def t_switch():
    def setup(name):
        T = seeded(name); g = os.path.join(T, "pick-selftest", "selftest-game")
        for sub in ("data", "dist"):
            os.makedirs(os.path.join(g, sub), exist_ok=True); shutil.copy(os.path.join(A.sprites, "000.png"), os.path.join(g, sub, "000.png"))
        sb = os.path.join(T, "sb"); os.makedirs(os.path.join(sb, "inbox"))
        shutil.copy(os.path.join(A.sprites, "059.png"), os.path.join(sb, "inbox", "shield.png"))
        open(os.path.join(sb, "inbox", "shield.LICENSE.txt"), "w").write("License     : CC0\n")
        aged(os.path.join(sb, "inbox"))
        return T, g, sb
    T, g, sb = setup("sw_a"); g0 = tree(g)
    run(T, ["--inbox", "--inbox-dir", sb, "--fake-draw", "200", "--draw", A.model, "1", "--keep", "--switch", "--undo"])
    report("undo across the set switch: an inbox keep never touches the game folder", tree(g) == g0)
    T, g, sb = setup("sw_b")
    run(T, ["4", "--inbox-dir", sb, "--keep", "--switch", "--undo"])
    kt = os.path.join(sb, "inbox-set", "pick", "keep.txt")
    report("undo across the set switch: a game keep stays", os.path.exists(os.path.join(g, "data", "004.png")) and not (os.path.exists(kt) and "UNDONE" in open(kt, encoding="utf-8").read()))
    T, g, sb = setup("sw_c")
    run(T, ["4", "--inbox-dir", sb, "--key", "81", "--switch"])
    gq = os.path.join(T, "pick-selftest", "queue.txt"); iq = os.path.join(sb, "inbox-set", "pick", "queue.txt")
    report("the queue stays in its set", os.path.exists(gq) and "4" in open(gq).read().split() and not (os.path.exists(iq) and "4" in open(iq).read().split()))
    T, g, sb = setup("sw_d"); g0 = tree(g)
    run(T, ["--inbox", "--inbox-dir", sb, "--fake-draw", "200", "--draw", A.model, "1", "--keep", "--switch", "--switch", "--undo"])
    kt = os.path.join(sb, "inbox-set", "pick", "keep.txt")
    report("undo after switching back works in its own set", os.path.exists(kt) and "UNDONE" in open(kt, encoding="utf-8").read() and tree(g) == g0)
    # item 13: the I and G keys pressed through the window (the --switch runs above press them too, after the keeps)
    T, g, sb = setup("sw_keys")
    log_i = run(T, ["4", "--inbox-dir", sb, "--key", "73"])
    log_g = run(T, ["--inbox", "--inbox-dir", sb, "--key", "71"])
    ok_i = "[selftest] key 73 pressed" in log_i and "the inbox set shown" in log_i.split("key 73 pressed")[-1]
    ok_g = "[selftest] key 71 pressed" in log_g and "the game's sprites shown" in log_g.split("key 71 pressed")[-1]
    report("keys I and G switch the set (I takes new inbox pictures first)", ok_i and ok_g and " ERR " not in log_i + log_g, "I %s, G %s" % (ok_i, ok_g))


def inbox_sb(T, src="059.png", name="shield"):
    """a sandbox inbox in T with one sent picture (CC0), sent a while ago"""
    sb = os.path.join(T, "sb"); os.makedirs(os.path.join(sb, "inbox"))
    shutil.copy(os.path.join(A.sprites, src), os.path.join(sb, "inbox", name + ".png"))
    open(os.path.join(sb, "inbox", name + ".LICENSE.txt"), "w").write("License     : CC0\n")
    aged(os.path.join(sb, "inbox"))
    return sb


def t_upload():
    """w1a item 1: ComfyUI's picture is keyed on the picture, not the item's number: the inbox set's 000 after the
    game's 000 (same Draw from) is sent again; the same item twice is not"""
    def ups(log): return [l.split("[upload] ", 1)[1] for l in log.splitlines() if "[upload] " in l]
    T = folder("upload"); sb = inbox_sb(T)
    u = ups(run(T, ["0", "--from", "original", "--inbox-dir", sb, "--upload-check", "--switch"]))   # the same Draw from in both sets
    frm = [x.split("from ", 1)[1].split(")")[0] for x in u]
    ok1 = len(u) == 2 and u[0].startswith("000 (game set,") and ": sent, picture" in u[0] and u[1].startswith("000 (inbox set,") and ": sent, picture" in u[1] and frm[0] == frm[1] and u[0].split("picture ")[1] != u[1].split("picture ")[1]
    T = folder("upload2")
    u2 = ups(run(T, ["0", "--upload-check"]))
    ok2 = len(u2) == 2 and ": sent, picture" in u2[0] and "not sent again" in u2[1]
    report("upload: the inbox set's 000 is sent again after the game's 000; the same picture is not", ok1 and ok2, " / ".join(u + u2))


def png_rgba(path, w, h):
    """a plain red RGBA PNG of w x h"""
    def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    raw = b"".join(b"\0" + b"\xff\0\0\xff" * w for _ in range(h))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def kept_004(sb):
    """a keep of 004 written under the inbox set's work folder (its keep.txt, or 004 kept.txt)"""
    kt = os.path.join(sb, "inbox-set", "pick", "keep.txt")
    return os.path.exists(os.path.join(sb, "inbox-set", "pick", "004", "kept.txt")) or (os.path.exists(kt) and " 004 " in open(kt, encoding="utf-8", errors="replace").read())


def t_inbox_skip():
    """w1a item 2: voxup.ini skip = / items = are the game's numbers, never the inbox set's; an inbox set with nothing to
    show goes back to the game's set, so Keep never puts a game item under the inbox set's folders"""
    T = seeded("inskip_a"); sb = inbox_sb(T)
    open(os.path.join(T, "voxup.ini"), "a", encoding="utf-8").write("skip = 0-3\n")
    log = run(T, ["4", "--inbox", "--inbox-dir", sb, "--keep"])
    bad_a = kept_004(sb)
    ok_a = "the inbox set shown: 1 items" in log and not bad_a
    T = seeded("inskip_b"); sb = os.path.join(T, "sb"); os.makedirs(os.path.join(sb, "inbox")); os.makedirs(os.path.join(sb, "inbox-set", "sprites"))
    png_rgba(os.path.join(sb, "inbox-set", "sprites", "000.png"), 32, 32)      # there, but not 16 x 16: nothing to show
    log2 = run(T, ["4", "--inbox", "--inbox-dir", sb, "--keep"])
    bad_b = kept_004(sb)
    ok_b = "no 16 x 16 pictures to show" in log2 and "the game's sprites shown" in log2 and not bad_b and os.path.exists(os.path.join(T, "pick-selftest", "004", "kept.txt"))
    report("inbox set: the game's skip = left out; an empty inbox set never keeps a game item into it", ok_a and ok_b,
           "skip: %s, empty set: %s" % ("ok" if ok_a else "inbox-set kept 004" if bad_a else "not 1 item", "ok" if ok_b else "inbox-set kept 004" if bad_b else "not back to the game's set"))


def t_tilt_switch():
    """S.tilt is the shown set's: Find "tilted" in the game's set (its 000, the hand axe, lies tilted), then I to an
    inbox set whose only 000 is a plain square: it must fit 0, not the game's mark left over"""
    import re
    def fits(log):
        m = re.findall(r'Find "tilted": (\d+) fit \((inbox|game\'s) set\)', log)
        return (int(m[-1][0]), m[-1][1]) if m else (None, None)
    T = seeded("tiltsw"); sb = os.path.join(T, "sb"); os.makedirs(os.path.join(sb, "inbox")); os.makedirs(os.path.join(sb, "inbox-set", "sprites"))
    png_rgba(os.path.join(sb, "inbox-set", "sprites", "000.png"), 16, 16)      # a square: never tilted
    g_n, g_set = fits(run(T, ["0", "--inbox-dir", sb, "--find", "tilted"]))
    i_n, i_set = fits(run(T, ["0", "--inbox-dir", sb, "--find", "tilted", "--key", "73"]))
    ok = g_set == "game's" and (g_n or 0) >= 1 and i_set == "inbox" and i_n == 0
    report("set switch: Find \"tilted\" measures the shown set's pictures again", ok,
           "game's set %s fit, inbox set %s fit (want >= 1, then 0)" % (g_n, i_n))


def t_pickini():
    """w1a item 3: a setting changed while the inbox set is shown goes to the game set's pick.ini (the one read at the
    start), with the game's item; the inbox set gets no pick.ini of its own"""
    T = folder("pickini"); sb = inbox_sb(T)
    run(T, ["4", "--inbox", "--inbox-dir", sb, "--key", "51"])      # key 3: the third panel, while the inbox set is shown
    gp = os.path.join(T, "pick-selftest", "pick.ini"); ip = os.path.join(sb, "inbox-set", "pick", "pick.ini")
    g = open(gp, encoding="utf-8", newline="").read() if os.path.exists(gp) else ""
    ok = "\ntab=2\r" in g and g.startswith("item=4\r") and not os.path.exists(ip)
    report("pick.ini: a change made while the inbox set is shown is kept in the game's pick.ini", ok,
           "game pick.ini: %s, %s; inbox pick.ini %s" % ("tab=2" if "\ntab=2\r" in g else "tab not 2", g.split("\r")[0] or "missing", "there" if os.path.exists(ip) else "none"))


FAKE_COMFY = r'''# a stand-in for ComfyUI (run_all.py t_comfy_dies): takes the job, then ends without an answer
import http.server, json, os, sys
port = int(sys.argv[sys.argv.index("--port") + 1]); polls = [0]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def answer(self, body):
        b = json.dumps(body).encode(); self.send_response(200); self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        if self.path.startswith("/history/"):
            polls[0] += 1
            if polls[0] > 3: os._exit(3)          # ComfyUI dies in the middle of the job
        self.answer({})
    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        self.answer({"name": "voxup_000.png"} if self.path == "/upload/image" else {"prompt_id": "fake1"} if self.path == "/prompt" else {})
http.server.HTTPServer(("127.0.0.1", port), H).serve_forever()
'''


def t_comfy_dies():
    """w1a item 4: ComfyUI ending in the middle of a job: the picture fails within seconds with a plain message (it
    waited 20 minutes before), both for a ComfyUI voxup started (its process ended) and one already running (no answer)"""
    import socket
    def setup(name):
        T = folder(name); c = os.path.join(T, "comfy"); m = os.path.join(T, "models"); f = os.path.join(T, "mf", "checkpoints")
        for d in (c, m, f): os.makedirs(d, exist_ok=True)
        open(os.path.join(c, "main.py"), "w").write(FAKE_COMFY)
        open(os.path.join(f, "fake.bin"), "wb").write(b"fake")
        open(os.path.join(m, "models.txt"), "w").write("model fakec\nname Fake ComfyUI\nprompt draw\nfile checkpoints fake.bin 4 http://127.0.0.1/none\n")
        open(os.path.join(m, "fakec.json"), "w").write('{"1":{"class_type":"LoadImage","inputs":{"image":"@IMAGE@"}},"2":{"class_type":"Note","inputs":{"text":"@PROMPT@","seed":"@SEED@"}}}\n')
        s = socket.socket(); s.bind(("127.0.0.1", 0)); port = s.getsockname()[1]; s.close()
        open(os.path.join(T, "voxup.ini"), "a", encoding="utf-8").write("comfy = %s\nmodels = %s\nmodel_files = %s\nport = %d\n" % (c, m, os.path.join(T, "mf"), port))
        return T, c, port
    def start(T): return time.time(), run(T, ["4", "--draw", "fakec", "1"], wait=False)
    def wait(T, t0, p):
        try: p.wait(timeout=max(1, 150 - (time.time() - t0)))
        except subprocess.TimeoutExpired: p.kill(); p.wait(); return 999, ""
        lp = os.path.join(T, "out", "voxup.log")
        return time.time() - t0, open(lp, encoding="utf-8", errors="replace").read() if os.path.exists(lp) else ""
    # the two cases run at the same time (own folders, own ports): the second one's wait (about 25 s of refused
    # connections) no longer comes after the first one's
    T1, c1, port1 = setup("comfy_ours")
    subprocess.run([sys.executable, "-m", "venv", "--without-pip", os.path.join(c1, ".venv")], creationflags=HIDDEN, capture_output=True)
    T2, c2, port2 = setup("comfy_theirs")
    srv = subprocess.Popen([sys.executable, "-I", os.path.join(c2, "main.py"), "--port", str(port2)], creationflags=HIDDEN)
    time.sleep(1.5)
    r1, r2 = start(T1), start(T2)
    dt1, log1 = wait(T1, *r1)
    ok1 = dt1 < 60 and "ComfyUI stopped while drawing" in log1
    dt2, log2 = wait(T2, *r2)
    if srv.poll() is None: srv.kill()
    ok2 = dt2 < 90 and "ComfyUI stopped answering" in log2 and "started ComfyUI hidden" not in log2
    report("ComfyUI dying mid-job: the picture fails in seconds, not 20 minutes", ok1 and ok2, "voxup's own: %.0f s, one already running: %.0f s" % (dt1, dt2))


def t_busy_redraw():
    """w1a item 5: a picture thrown out (X) while its round still draws, after the description box changed, is drawn
    with the words its round-R.txt "redraw" line names (the worker kept the words of the round's start before)"""
    T = folder("busyredraw")
    log = run(T, ["4", "--fake-draw", "700", "--draw", A.model, "3", "--busy-redraw"])
    new = "a test item, drawn again with new words"
    hit = [l for l in log.splitlines() if "[selftest] --busy-redraw: picture" in l]
    seed = hit[0].split("new seed ")[1].split(",")[0] if hit else "?"
    drawn = [l.split("[draw] ", 1)[1] for l in log.splitlines() if "[draw] %s seed %s:" % (A.model, seed) in l]
    rp = os.path.join(T, "pick-selftest", "004", "round-1.txt")
    rt = open(rp, encoding="utf-8").read() if os.path.exists(rp) else ""
    ok = bool(hit) and len(drawn) == 1 and ('"%s"' % new) in drawn[0] and ("redraw %s %s description: %s" % (A.model, seed, new)) in rt
    report("X while the round draws: the new picture is drawn with the words round-R.txt names", ok, drawn[0] if drawn else "no redraw seen")


def t_winfiles():
    """w5a item 1: a preset saved and a prompt changed while the inbox set is shown go to the game set's work folder
    (the one read at the start), as pick.ini does; the inbox set's work folder gets neither"""
    T = folder("winfiles"); sb = inbox_sb(T)
    run(T, ["4", "--inbox", "--inbox-dir", sb, "--preset", "w5apreset", "--prompt", "w5a prompt words"])
    gw = os.path.join(T, "pick-selftest"); iw = os.path.join(sb, "inbox-set", "pick")
    def txt(p): return open(p, encoding="utf-8", errors="replace").read() if os.path.exists(p) else ""
    def prompts(d): return [f for f in (os.listdir(d) if os.path.isdir(d) else []) if f.endswith("-prompt.txt") and "w5a prompt words" in txt(os.path.join(d, f))]
    gp = "w5apreset|" in txt(os.path.join(gw, "presets.txt")); ip = os.path.exists(os.path.join(iw, "presets.txt"))
    gq = prompts(gw); iq = prompts(iw)
    report("presets.txt and ID-prompt.txt: changed while the inbox set is shown, kept in the game's work folder", gp and not ip and len(gq) == 1 and not iq,
           "game: preset %s, prompt %s; inbox: preset %s, prompt %s" % ("there" if gp else "missing", gq[0] if gq else "missing", "there" if ip else "none", iq[0] if iq else "none"))


def t_gdi():
    """w5a item 2: only the shown round keeps its pictures' Windows bitmaps: 50 stored rounds of 40 browsed to the first
    and back, the process's GDI objects stay near one round's worth (they grew by every round browsed past)"""
    T = seeded("gdi"); rp = os.path.join(T, "pick-selftest", "004", "rounds.txt")
    lines = [l.split(None, 1)[1] for l in open(rp, encoding="utf-8").read().splitlines() if l.strip()]
    nr = 50
    with open(rp, "w", encoding="utf-8", newline="\r\n") as f:
        for rd in range(nr):
            for i in range(40): f.write("%d %s\n" % (rd, lines[i % len(lines)]))
    log = run(T, ["4", "--browse", str(2 * nr)])
    ln = [l for l in log.splitlines() if "--browse:" in l]
    g = [int(x) for x in ln[0].split("GDI objects ")[1].replace(" at the start, at most ", " ").replace(", ", " ").replace(" now", "").split()] if ln else []
    ok = len(g) == 3 and g[1] - g[0] <= 120 and "over %d rounds" % nr in ln[0]
    report("GDI bitmaps: only the shown round keeps its own (50 rounds of 40 browsed)", ok,
           "GDI objects: start %d, at most %d (+%d), now %d" % (g[0], g[1], g[1] - g[0], g[2]) if len(g) == 3 else "no --browse line" if not ln else ln[0][-120:])


def t_modelsize():
    """w5a item 3: a models.txt shrink line that sets the size (custom 24 x 20): the picture is made and kept at that
    size, not at the window's (32 x 32, the 24 x 20 picture read as 32 x 32: garbled). A planted models folder"""
    T = folder("modelsize"); md = os.path.join(T, "models")
    shutil.copytree(A.models, md)
    mt = os.path.join(md, "models.txt"); t = open(mt, encoding="utf-8", newline="").read()
    i = t.find("model %s" % A.model); j = t.find("\n", i)
    open(mt, "w", encoding="utf-8", newline="").write(t[:j + 1] + "shrink size=2 cw=24 ch=20" + ("\r\n" if t[j - 1:j] == "\r" else "\n") + t[j + 1:])
    ini = os.path.join(T, "voxup.ini"); s = open(ini, encoding="utf-8").read().replace("models = %s\n" % A.models, "models = %s\n" % md)
    open(ini, "w", encoding="utf-8").write(s)
    run(T, ["4", "--fake-draw", "100", "--draw", A.model, "2", "--keep"])
    kt = os.path.join(T, "pick-selftest", "keep.txt"); k = open(kt, encoding="utf-8", errors="replace").read() if os.path.exists(kt) else ""
    sz = [w for w in k.split() if "x" in w and w.replace("x", "").isdigit()]
    ok = i >= 0 and sz[:1] == ["24x20"]
    report("models.txt shrink line size=2 cw=24 ch=20: the picture is made and kept 24 x 20", ok, "kept: %s" % (sz[0] if sz else "nothing"))


def t_keys():
    """the key list shown (made from the one key table hotkey() uses, item 12): every kind of key named in it, and a key
    pressed through the window (Q) does what the list says"""
    T = seeded("keys")
    log = run(T, ["4", "--keys-open", "--key", "81"])
    line = ([l.split("key list: ", 1)[1] for l in log.splitlines() if "[selftest] key list: " in l] or [""])[-1]
    want = ("Space / Ctrl+Enter: draw", "Enter / K: keep", "Del / X: draw that one again", "N: throw out", "Esc: stop", "Left / Right / Up / Down: choose",
            "PgUp / PgDn: item", "Ctrl+Z: undo", "Ctrl+F / /: find", "Q: queue", "R: run the queue", "1 / 2 / 3: panels", "Ctrl+Left / Ctrl+[: fold the left side",
            "Ctrl+Right / Ctrl+]: fold the right side", "O: the original's colours", "M: the model's colours", "I: the inbox set", "G: the game's set", "C: write", "V: the kept set", "hold B: the chosen one and the original swap",
            "S: sort by best guess", "P: pin / unpin", "F1..F12: presets", "H: the set report (report.html)", "T: the triage sheet (Esc closes it)")
    missing = [w for w in want if w not in line]
    q = os.path.join(T, "pick-selftest", "queue.txt")
    queued = os.path.exists(q) and "4" in open(q).read().split()
    report("key list made from the key table; Q through the window queues", line != "" and not missing and queued and os.path.exists(os.path.join(T, "shot.bmp")),
           "missing %s" % missing if missing else "queued %s" % queued)


def t_left():
    """the round line's "N left" (item 14): a round of 4, one thrown out (Right, then N), one kept: 2 left; loaded again,
    the kept one is known from kept.txt and the thrown-out one stays out: still 2 left"""
    T = seeded("left")
    def line(log):
        return ([l.split("round line: ", 1)[1] for l in log.splitlines() if "[selftest] round line: " in l] or [""])[-1]
    l0 = line(run(T, ["4"]))
    l1 = line(run(T, ["4", "--key", "39", "--key", "78", "--keep"]))
    l2 = line(run(T, ["4"]))
    ok = l0.endswith(": 4 drawn, 4 left") and l1.endswith(": 4 drawn, 2 left") and l2.endswith(", 2 left")
    report("round line counts the pictures left (not thrown out, not kept)", ok, "%r -> %r -> %r" % (l0, l1, l2))


def t_half_copied():
    """a picture or licence still being copied waits (it is taken once complete); an old broken one is refused"""
    T = folder("half"); sb = os.path.join(T, "sb"); inbox = os.path.join(sb, "inbox"); os.makedirs(inbox)
    full = open(os.path.join(A.sprites, "004.png"), "rb").read()
    open(os.path.join(inbox, "half pic.png"), "wb").write(full[:60])                 # fresh, cut short
    open(os.path.join(inbox, "half pic.LICENSE.txt"), "w").write("License     : CC0\n")
    shutil.copy(os.path.join(A.sprites, "059.png"), os.path.join(inbox, "half lic.png"))
    open(os.path.join(inbox, "half lic.LICENSE.txt"), "w").write("Title       : x\n")  # fresh, no License line yet
    open(os.path.join(inbox, "old bad.png"), "wb").write(full[:60])                  # old and broken: refused
    open(os.path.join(inbox, "old bad.LICENSE.txt"), "w").write("License     : CC0\n")
    old = time.time() - 300; os.utime(os.path.join(inbox, "old bad.png"), (old, old)); os.utime(os.path.join(inbox, "old bad.LICENSE.txt"), (old, old))
    args = ["--inbox", "--inbox-dir", sb]
    run(T, args)
    imp = os.path.join(sb, "inbox-set", "imported.txt")
    t1 = open(imp, encoding="utf-8").read() if os.path.exists(imp) else ""
    first = "half pic.png" not in t1 and "half lic.png" not in t1 and "old bad.png\trefused" in t1
    open(os.path.join(inbox, "half pic.png"), "wb").write(full)                       # the copies finish
    open(os.path.join(inbox, "half lic.LICENSE.txt"), "w").write("Title       : x\nLicense     : CC0\n")
    aged(inbox, 10)          # older than the 5 s settling time, younger than the 60 s give-up (it slept 6 s before)
    run(T, args)
    t2 = open(imp, encoding="utf-8").read()
    report("inbox: half-copied files wait, then are taken; old broken ones refused",
           first and "half pic.png\ttaken" in t2 and "half lic.png\ttaken" in t2, "first run: %s" % ("waited" if first else "REFUSED or took too early"))


def t_poll():
    """the 2 s inbox poll: 500 sent pictures already in imported.txt; with the cache it must take under 1 ms"""
    T = folder("poll"); sb = os.path.join(T, "sb"); inbox = os.path.join(sb, "inbox"); os.makedirs(inbox); os.makedirs(os.path.join(sb, "inbox-set"))
    with open(os.path.join(sb, "inbox-set", "imported.txt"), "w", encoding="utf-8") as f:
        for i in range(500):
            shutil.copy(os.path.join(A.sprites, "004.png"), os.path.join(inbox, "pic %03d.png" % i))
            f.write("pic %03d.png\ttaken as %03d, licence CC0\n" % (i, i))
    aged(inbox)
    log = run(T, ["4", "--inbox-dir", sb, "--poll-time"])
    line = [l for l in log.splitlines() if "--poll-time" in l]
    if not line: return report("inbox poll under 1 ms with 500 entries", False, "no timing in the log")
    w = line[-1].split("--poll-time: ")[1]; cached = float(w.split(" ms")[0].split()[-1])
    report("inbox poll under 1 ms with 500 entries", cached < 1.0 and "(0 waiting)" in w, w)


def t_unit():
    table = os.path.join(os.path.dirname(os.path.abspath(__file__)), "licences.txt")
    r = subprocess.run([A.exe, "--unitcheck", table], capture_output=True, text=True, creationflags=HIDDEN)
    lines = r.stdout.strip().splitlines()
    for l in lines:
        if l.startswith("FAIL"): print("      ", l)
    report("--unitcheck (licence table, indexed PNG, token hosts, settings, pick.ini, keys)", r.returncode == 0 and lines and lines[-1].endswith(" 0 failed"), lines[-1] if lines else "no output")


def t_golden():
    if not A.golden: return report("--goldencheck", None, "no --golden")
    r = subprocess.run([A.exe, "--goldencheck", A.golden], capture_output=True, text=True, creationflags=HIDDEN)
    last = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ""
    report("--goldencheck (the start set, every preset, outline 5, EGA ...)", r.returncode == 0 and last.endswith(" 0 differ") and not last.startswith("0 "), last)


def t_race():
    # the golden lines (and each palette line with three other palettes) shrunk on 3 threads at once = one after another
    if not A.golden: return report("--shrinkrace", None, "no --golden")
    r = subprocess.run([A.exe, "--shrinkrace", A.golden], capture_output=True, text=True, creationflags=HIDDEN)
    last = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ""
    report("--shrinkrace (shrinks on 3 threads at once = one after another: pixels, palette, grid)", r.returncode == 0 and last.endswith(" 0 differ") and not last.startswith("0 "), last)


def t_plain_build():
    """build.cmd without sd (voxup drawing with ComfyUI only) must still compile, with no warning (review 12-02)"""
    if not A.llvm_env: return report("build.cmd without sd compiles", None, "no --llvm-env")
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    h = hashlib.sha256()          # the build's inputs: every file under src and models (embed.c), build.cmd and the --llvm-env file
    for p in sorted([os.path.join(r, f) for d in ("src", "models") for r, _, fs in os.walk(os.path.join(root, d)) for f in fs] + [os.path.join(root, "build.cmd"), A.llvm_env]):
        h.update(os.path.relpath(p, root).lower().encode() + b"\0" + open(p, "rb").read() + b"\0")
    stamp = os.path.join(A.work, "plain", "passed.sha256")
    if not A.no_skip and os.path.exists(stamp) and open(stamp).read().strip() == h.hexdigest():
        return report("build.cmd without sd compiles, no warning", True, "same sources as the last passing build (%s...): not built again; --no-skip builds" % h.hexdigest()[:12])
    if os.path.exists(stamp): os.remove(stamp)
    env = dict(os.environ, LLVM_ENV=A.llvm_env, OUTEXE=os.path.join(A.work, "plain", "voxup-plain.exe"), OBJDIR=os.path.join(A.work, "plain", "obj"))
    os.makedirs(os.path.join(A.work, "plain"), exist_ok=True)
    exe = env["OUTEXE"]
    if os.path.exists(exe): os.remove(exe)        # this check's own build
    r = subprocess.run(["cmd", "/c", os.path.join(root, "build.cmd")], env=env, capture_output=True, text=True, creationflags=HIDDEN)
    out = r.stdout + r.stderr
    probs = [l for l in out.splitlines() if " error" in l or "warning:" in l]
    for l in probs[:5]: print("      ", l[:160])
    ok = r.returncode == 0 and os.path.exists(exe) and not probs
    if ok: open(stamp, "w").write(h.hexdigest() + "\n")
    report("build.cmd without sd compiles, no warning", ok, "%d problem lines" % len(probs))


def t_keep_not_pushed_off():
    """a keep, then 70 setting changes (more than the 64 undo places), then 71 Ctrl+Z: the keep is still undone last"""
    src = seeded("seed_churn"); T = folder("churn")
    shutil.copytree(os.path.join(src, "pick-selftest"), os.path.join(T, "pick-selftest"), ignore=shutil.ignore_patterns("selftest-game", "backup"), dirs_exist_ok=True)
    log = run(T, ["4", "--keep", "--churn", "70", "--undos", "71"])
    kt = os.path.join(T, "pick-selftest", "keep.txt")
    undone = os.path.exists(kt) and "UNDONE" in open(kt, encoding="utf-8").read()
    settings = log.count("settings back to before")
    report("setting changes never push a keep off the undo stack", undone and " ERR " not in log, "keep undone: %s, setting changes undone: %d" % (undone, settings))


def t_credits():
    """Write credits (C): four planted sidecars (CC-BY with author and address, CC0, OGA-BY, CC0); the first three kept,
    CREDITS.txt written and read; then the fourth kept and undone, the file written again: the undone one is gone, nothing
    twice. (The undone keep is its item's first: undoing a later keep puts the earlier one back, kept.txt too, so that
    item stays credited.)"""
    T = folder("credits"); sb = os.path.join(T, "sb"); inbox = os.path.join(sb, "inbox"); os.makedirs(inbox)
    side = {"a_ccby": ("Gold Sword", "Ann Artist", "OpenGameArt", "CC-BY 4.0", "https://example.org/gold-sword"),
            "b_cc0": ("Plain Shield", "Ben Builder", "Kenney", "CC0", "https://example.org/shield"),
            "c_ogaby": ("Blue Potion", "José Painter", "OpenGameArt", "OGA-BY 3.0", "https://example.org/potion"),
            "d_cc0": ("Iron Key", "Dee Drawer", "Kenney", "CC0", "https://example.org/key")}
    for i, (name, (title, author, site, lic, url)) in enumerate(side.items()):
        shutil.copy(os.path.join(A.sprites, "%03d.png" % (i + 1)), os.path.join(inbox, name + ".png"))
        with open(os.path.join(inbox, name + ".LICENSE.txt"), "w", encoding="utf-8", newline="") as f:
            f.write("====\r\nPIXELHUNTER - CREDITS AND LICENCE FOR THIS DOWNLOAD\r\nTitle       : %s\r\nAuthor      : %s\r\nSource      : %s\r\n"
                    "License     : %s\r\nEdits       : none\r\nSource URL  : %s\r\nFiles downloaded (1):\r\n  [1] x.png\r\n      URL: https://example.org/file.png\r\n" % (title, author, site, lic, url))
    aged(inbox)
    base = ["--inbox", "--inbox-dir", sb, "--fake-draw", "100", "--draw", A.model, "1"]
    cred = os.path.join(sb, "inbox-set", "pick", "selftest-game", "data", "CREDITS.txt")
    def read():
        return open(cred, "rb").read() if os.path.exists(cred) else b""
    def ok_text(b):          # plain ASCII, CRLF only, each item once
        return b and max(b) < 128 and b.count(b"\n") == b.count(b"\r\n") and all(b.count(b"\r\n%03d  " % k) <= 1 for k in range(4))
    def section(b, k):       # 1: needs credit, 0: no credit needed, None: not listed
        t = b.decode("ascii", "replace"); i = t.find("\r\n%03d  " % k); n = t.find("No attribution needed")
        return None if i < 0 else (1 if i < n else 0)
    logs = [run(T, ["0"] + base + ["--keep", "--credits"]), run(T, ["1"] + base + ["--keep", "--credits"]), run(T, ["2"] + base + ["--keep", "--credits"])]
    b3 = read()
    t3 = b3.decode("ascii", "replace")
    want = ("000  Gold Sword\r\n     Author : Ann Artist\r\n     Source : https://example.org/gold-sword  (OpenGameArt)\r\n     Licence: CC-BY 4.0\r\n" in t3 and
            "002  Blue Potion\r\n     Author : Jos? Painter\r\n     Source : https://example.org/potion  (OpenGameArt)\r\n     Licence: OGA-BY 3.0\r\n" in t3 and
            "001  Plain Shield\r\n" in t3 and "Attribution required (CC-BY, OGA-BY): 2" in t3 and "No attribution needed (CC0, Public Domain): 1" in t3)
    places = [section(b3, k) for k in range(3)]
    said = all("CREDITS.txt written" in l for l in logs)
    report("credits: three keeps, CREDITS.txt as the sidecars say", bool(ok_text(b3)) and want and places == [1, 0, 1] and said and not any(" ERR " in l for l in logs),
           "sections %s" % places)
    log4 = run(T, ["3"] + base + ["--keep", "--credits", "--undo", "--credits"])
    b4 = read(); places4 = [section(b4, k) for k in range(4)]
    lines = [l for l in log4.splitlines() if "[credits] wrote" in l]
    first = len(lines) == 2 and "2 needing credit (000 002), 2 without (001 003)" in lines[0] and "2 needing credit (000 002), 1 without (001)" in lines[1]
    report("credits: an undone keep drops out when written again", bool(ok_text(b4)) and places4 == [1, 0, 1, None] and first and "keep is undone" in log4, "sections %s" % places4)
    gs = os.path.join(T, "pick-selftest", "selftest-game")
    log5 = run(T, ["4", "--inbox-dir", sb, "--credits"])
    found = [os.path.join(r, f) for r, _, fs in os.walk(T) for f in fs if f == "CREDITS.txt"]
    report("credits: refused while the game's set is shown; written nowhere else", "not written: the game's set is shown" in log5 and found == [cred] and not os.path.exists(os.path.join(gs, "data", "CREDITS.txt")))
    print("      sample CREDITS.txt (the three keeps):"); print("\n".join("        | " + l for l in b3.decode("ascii", "replace").split("\r\n")))


def bmp_px(p):
    from PIL import Image
    import numpy as np
    return np.asarray(Image.open(p).convert("RGB")).astype(int)


def t_blink():
    """hold B (review 15): with B down the chosen sprite and the original swap places in the right panel; let go, back.
    Two plain shots are equal (the picture is steady), the B shot differs from them, and only inside the right panel"""
    T = seeded("blink"); shot = os.path.join(T, "shot.bmp"); px = []
    for i, extra in enumerate(([], [], ["--key", "66"])):
        log = run(T, ["4"] + extra); px.append(bmp_px(shot)); shutil.copy(shot, os.path.join(T, "blink-%d.bmp" % i))
    diff = (px[2] != px[0]).any(2); cols = diff.any(0).nonzero()[0]
    steady = (px[0] == px[1]).all()
    right = cols.size > 0 and cols.min() > px[0].shape[1] - 360      # the right panel (330 wide by default)
    report("hold B: the chosen sprite and the original swap (right panel only)", bool(steady and right and "B held: the original in the chosen" in log),
           "steady %s, %d columns differ from x=%s" % (steady, cols.size, cols.min() if cols.size else "-"))


def plant_kept(T, sprites):
    """a kept set in the test folder only: {item: RGBA array} -> selftest-game\\data\\NNN.png + NNN\\kept.txt"""
    from PIL import Image
    g = os.path.join(T, "pick-selftest", "selftest-game", "data"); os.makedirs(g, exist_ok=True)
    for it, a in sprites.items():
        Image.fromarray(a, "RGBA").save(os.path.join(g, "%03d.png" % it))
        d = os.path.join(T, "pick-selftest", "%03d" % it); os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "kept.txt"), "w").write("planted by run_all")


def orig(it):
    from PIL import Image
    import numpy as np
    return np.asarray(Image.open(os.path.join(A.sprites, "%03d.png" % it)).convert("RGBA"))


def made_sprite(it, ring, noise):
    """a 32 x 32 kept sprite for item it: a disc in its original's two commonest colours with a black outline ring
    pixels thick; noise: that many lone pixels in a colour none of the originals use"""
    import numpy as np
    o = orig(it); op = o[..., 3] >= 128; cols = {}
    for px in o[op][:, :3]:
        t = tuple(int(v) for v in px)
        if t != (0, 0, 0): cols[t] = cols.get(t, 0) + 1
    c = sorted(cols, key=lambda k: -cols[k])[:2]
    y, x = np.mgrid[0:32, 0:32]; r = np.hypot(x - 15.5, y - 15.5)
    a = np.zeros((32, 32, 4), np.uint8)
    a[r < 13] = c[0] + (255,); a[(r < 13) & (y > 15)] = c[1] + (255,)
    inside = r < 13
    for _ in range(ring):          # the outline: the shape's edge ring (a clear 4-neighbour), ring times inwards
        p = np.pad(inside, 1); edge = inside & ~(p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:])
        a[edge] = (0, 0, 0, 255); inside = inside & ~edge
    if noise:
        pal = set()
        for f in os.listdir(A.sprites):
            if f.endswith(".png"):
                q = orig(int(f[:3])) if f[:3].isdigit() else None
                if q is not None and q.shape[:2] == (16, 16): pal |= {tuple(int(v) for v in p) for p in q[q[..., 3] >= 128][:, :3]}
        odd = next((v, 7, 200) for v in range(1, 255) if (v, 7, 200) not in pal)
        n = 0
        for yy in range(6, 26, 3):
            for xx in range(6, 26, 3):
                if inside[yy, xx] and n < noise: a[yy, xx] = odd + (255,); n += 1
    return a


def t_setcheck():
    """the set check (review 17): a sandbox set of 7 kept sprites; six keep the set's rules (one-pixel outline, no lone
    pixels, the originals' colours), one planted bad (2-pixel outline, lone pixels in a colour no original uses). The bad
    one must be marked for all three reasons, the clean ones not at all; the page's picture is kept as setcheck.bmp"""
    T = folder("setcheck"); clean = [1, 2, 3, 5, 6, 7]; bad = 4
    kept = {it: made_sprite(it, 1, 0) for it in clean}; kept[bad] = made_sprite(bad, 2, 30)
    plant_kept(T, kept)
    log = run(T, ["4", "--key", "86"]); shutil.copy(os.path.join(T, "shot.bmp"), os.path.join(T, "setcheck.bmp"))
    marks = [l.split("[setcheck] ")[1] for l in log.splitlines() if "[setcheck] " in l and " marked:" in l]
    want = [m for m in marks if m.startswith("%03d marked: thick lone colours " % bad)]
    ok = len(marks) == 1 and len(want) == 1 and "[setcheck] 7 kept, 1 marked" in log
    report("set check: the planted bad sprite marked (outline, lone, colours), the clean ones not", ok, "; ".join(marks)[:200] or "nothing marked")


def t_overview():
    """the kept-set page (review 16, V): 8 planted keeps (the originals doubled) all shown; the page's picture differs
    from the window's; the set folder is not changed by it; V then Esc gives the window back as it was"""
    T = folder("overview"); items = list(range(1, 9))
    plant_kept(T, {it: orig(it).repeat(2, 0).repeat(2, 1) for it in items})
    shot = os.path.join(T, "shot.bmp"); run(T, ["4"]); run(T, ["4"]); plain = bmp_px(shot)     # the second: the first start writes pick.ini
    before = tree(os.path.join(T, "pick-selftest"), skip=(".log", ".ini", ".bmp"))
    log = run(T, ["4", "--key", "86"]); page = bmp_px(shot); shutil.copy(shot, os.path.join(T, "overview.bmp"))
    after = tree(os.path.join(T, "pick-selftest"), skip=(".log", ".ini", ".bmp"))
    run(T, ["4", "--key", "86", "--key", "27"]); shut = bmp_px(shot)          # V, then Esc: the window as before
    ok = "the game's set: 8 kept shown, 0 without a picture" in log and (plain != page).any() and before == after and (shut == plain).all()
    report("V: the kept-set page shows every kept sprite, changes nothing, Esc shuts it", bool(ok), "log %s" % ("ok" if "8 kept shown" in log else "MISSING the line"))


def t_replay():
    """item 19: kept sprites made again from their drawings and Keep's recipe. A sandbox copy of a few items' last
    rounds from --pick (read only), kept through the hidden keep self-test with different settings, then --replayall"""
    if not A.pick: return report("replay", None, "no --pick")
    T = folder("replay"); sb = os.path.join(T, "pick-selftest"); items = []
    for it in ("010", "034", "059", "061"):
        rt = os.path.join(A.pick, it, "rounds.txt")
        if not os.path.exists(rt): continue
        rows = [l.split() for l in open(rt, encoding="utf-8").read().splitlines() if len(l.split()) >= 3]
        last = max(int(r[0]) for r in rows); rows = [r for r in rows if int(r[0]) == last][:3]
        d = os.path.join(sb, it); os.makedirs(d, exist_ok=True)
        for r in rows:
            for suf in ("", "-32"):
                f = "%s-s%s%s.png" % (r[1], r[2], suf)
                if os.path.exists(os.path.join(A.pick, it, f)): shutil.copy(os.path.join(A.pick, it, f), os.path.join(d, f))
        open(os.path.join(d, "rounds.txt"), "w", encoding="utf-8").write("".join("0 %s\n" % " ".join(r[1:]) for r in rows))
        items.append(it)
    if len(items) < 4: return report("replay", None, "--pick has fewer than 4 of the items 010 034 059 061")
    logs = [run(T, ["4", "--fake-draw", "100", "--draw", A.model, "2", "--keep", "--set", "method=8", "--set", "outline=3"]),
            run(T, [items[0], "--keep"]),
            run(T, [items[1], "--keep", "--indexed"]),
            run(T, [items[2], "--keep", "--indexed", "--set", "colours=7", "--set", "palid=1"]),
            run(T, [items[3], "--keep", "--set", "size=2", "--set", "cw=40", "--set", "ch=40"])]   # 40 x 40: an export keep
    kept = [os.path.exists(os.path.join(sb, i, "kept.txt")) for i in ("004",) + tuple(items[:3])]
    exp = [f for f in os.listdir(os.path.join(sb, "export")) if f.endswith(".recipe.txt")] if os.path.isdir(os.path.join(sb, "export")) else []
    report("replay: 5 keeps made (4 kept.txt with a recipe, 1 export recipe)", all(kept) and len(exp) == 1 and all(" ERR " not in l for l in logs), "kept %s, export %s" % (kept, exp))

    def replayall(d, out=None):
        r = subprocess.run([A.exe, "--replayall", d] + (["--out", out] if out else []), capture_output=True, text=True, creationflags=HIDDEN)
        return r.returncode, (r.stdout + r.stderr).strip().splitlines()
    rc, lines = replayall(sb, os.path.join(T, "replayed"))
    last = lines[-1] if lines else ""
    made = sorted(os.listdir(os.path.join(T, "replayed"))) if os.path.isdir(os.path.join(T, "replayed")) else []
    report("replay: every keep made again equals the kept file", rc == 0 and last == "5 replayed, 5 equal, 0 differ, 0 missing drawing" and len(made) == 5, last)
    for l in lines: print("        | " + l)
    one = subprocess.run([A.exe, "--replay", sb, items[1]], capture_output=True, text=True, creationflags=HIDDEN)
    ks = sha(os.path.join(sb, "selftest-game", "data", "%s.png" % items[1]))
    report("replay: one item prints the kept file's SHA-256", one.returncode == 0 and ("equal  sha256 " + ks) in one.stdout, one.stdout.strip())
    bad = os.path.join(sb, "nope.png")
    ref = subprocess.run([A.exe, "--replay", sb, items[1], "--out", bad], capture_output=True, text=True, creationflags=HIDDEN)
    report("replay: --out inside the set is refused", ref.returncode == 255 and not os.path.exists(bad))
    # proof it can fail: a copy with one setting changed, one drawing gone and one old kept.txt (first line only)
    sb2 = os.path.join(T, "broken"); shutil.copytree(sb, sb2)
    kt = os.path.join(sb2, items[0], "kept.txt"); t = open(kt, encoding="utf-8", newline="").read()
    head, opt = t.split("\r\nopt:", 1)               # the recipe's shrink method changed (nearest <-> another)
    m = opt.split(" method=")[1].split()[0]
    open(kt, "w", encoding="utf-8", newline="").write(head + "\r\nopt:" + opt.replace(" method=%s " % m, " method=%d " % (1 if m != "1" else 0), 1))
    rows = open(os.path.join(sb2, "004", "kept.txt"), encoding="utf-8").read()
    draw = [l.split(": ", 1)[1] for l in rows.splitlines() if l.startswith("drawing: ")][0]
    os.rename(os.path.join(sb2, draw), os.path.join(sb2, draw + ".gone"))
    k3 = os.path.join(sb2, items[2], "kept.txt"); first = open(k3, encoding="utf-8", newline="").read().split("\r\n")[0]
    open(k3, "w", encoding="utf-8", newline="").write(first)
    rc2, lines2 = replayall(sb2)
    last2 = lines2[-1] if lines2 else ""
    why = [l for l in lines2 if l.startswith(items[0] + ": DIFFER")]
    report("replay: a changed setting, a lost drawing and an old record are each caught", rc2 == 1 and last2 == "3 replayed, 2 equal, 1 differ, 1 missing drawing, 1 old record (no recipe)" and why and "pixels differ" in why[0], last2)
    for l in lines2: print("        | " + l)


def t_keep_twice():
    """two keeps of one item (pictures 1 then 2, --keep-pick), then Ctrl+Z: picture 1 is back in the game folders AND
    kept.txt names it again (it named picture 2 before the fix), so --replay says equal"""
    from PIL import Image
    src = seeded("seed_twice"); d4 = os.path.join(src, "pick-selftest", "004")
    rows = [l.split() for l in open(os.path.join(d4, "rounds.txt"), encoding="utf-8").read().splitlines() if len(l.split()) >= 3]
    for suf in ("", "-32"):              # picture 2's drawing turned upside down: the two keeps give different sprites
        f = os.path.join(d4, "%s-s%s%s.png" % (rows[1][1], rows[1][2], suf))
        Image.open(f).transpose(Image.FLIP_TOP_BOTTOM).save(f)
    def fresh(name):
        T = folder(name)
        shutil.copytree(os.path.join(src, "pick-selftest"), os.path.join(T, "pick-selftest"), ignore=shutil.ignore_patterns("selftest-game", "backup"), dirs_exist_ok=True)
        return T
    def seeds(log): return [l.split("seed ")[1].split()[0] for l in log.splitlines() if "[selftest] Keep on picture" in l]
    TA = fresh("twice_a"); la = run(TA, ["4", "--keep-pick", "1", "--keep"])
    TB = fresh("twice_b"); lb = run(TB, ["4", "--keep-pick", "1", "--keep", "--keep-pick", "2", "--keep", "--undo"])
    sa, sb = seeds(la), seeds(lb)
    a_png = os.path.join(TA, "pick-selftest", "selftest-game", "data", "004.png"); b_png = os.path.join(TB, "pick-selftest", "selftest-game", "data", "004.png")
    undone = [os.path.join(r, "004.png") for r, _, fs in os.walk(os.path.join(TB, "pick-selftest", "backup")) if r.endswith("-undone\\data") and "004.png" in fs]
    kt = os.path.join(TB, "pick-selftest", "004", "kept.txt"); first = open(kt, encoding="utf-8").read().splitlines()[0] if os.path.exists(kt) else ""
    rp = subprocess.run([A.exe, "--replay", os.path.join(TB, "pick-selftest"), "4"], capture_output=True, text=True, creationflags=HIDDEN)
    ok_pics = len(sb) == 2 and sb[0] != sb[1] and sa == sb[:1] and os.path.exists(b_png) and sha(b_png) == sha(a_png) and len(undone) == 1 and sha(undone[0]) != sha(a_png)
    ok_kept = ("seed %s " % sb[0] if sb else "?") in first
    report("keep twice then Ctrl+Z: the first picture is back and kept.txt names it, --replay equal",
           ok_pics and ok_kept and rp.returncode == 0 and " equal " in rp.stdout and " ERR " not in la + lb,
           "pictures %s, kept.txt \"%s\", replay: %s" % ("ok" if ok_pics else "WRONG", first[:60], rp.stdout.strip()[:80]))


def t_typed_kept():
    """words typed in "What it is" and not drawn with: kept when the window shuts (both faces) and on PgDn (another
    item), and shown again when the item is loaded next time"""
    res = []
    for name, word, extra in (("typed_exit", "XYZZY", ["--click", "160,480"]), ("typed_pgdn", "QWERT", ["--click", "160,480", "--key", "27", "--key", "34"]),
                              ("typed_gy", "GYTXT", ["--face", "guicy", "--click", "160,490"])):
        T = folder(name)
        log = run(T, ["4"] + extra[:2] + ["--type", " " + word] + extra[2:])
        p = os.path.join(T, "pick-selftest", "004", "desc-upright.txt")
        saved = os.path.exists(p) and open(p, encoding="utf-8").read().endswith(" " + word)
        again = run(T, ["4"])
        shown = [l for l in again.splitlines() if "[selftest] text boxes:" in l]
        res.append(saved and bool(shown) and shown[0].rstrip().endswith(word + '"') and " ERR " not in log + again)
    report("typed description kept on close (Nuklear, GUICy) and on PgDn", all(res), "close %s, PgDn %s, GUICy close %s" % tuple(res))


def t_torn_lines():
    """rounds.txt, rejected.txt and imported.txt whose last line has no end (a crash in the middle of an add): the next
    line is put on a line of its own, never joined to it"""
    T = folder("torn"); d4 = os.path.join(T, "pick-selftest", "004")
    open(os.path.join(d4, "rounds.txt"), "wb").write(("0 %s 12" % A.model).encode())
    open(os.path.join(d4, "rejected.txt"), "wb").write(("%s 99" % A.model).encode())
    sb = os.path.join(T, "sb"); os.makedirs(os.path.join(sb, "inbox")); os.makedirs(os.path.join(sb, "inbox-set"))
    open(os.path.join(sb, "inbox-set", "imported.txt"), "wb").write(b"older.png\ttaken as 000, licence CC0")
    shutil.copy(os.path.join(A.sprites, "059.png"), os.path.join(sb, "inbox", "torn one.png"))
    open(os.path.join(sb, "inbox", "torn one.LICENSE.txt"), "w").write("License     : CC0\n")
    aged(os.path.join(sb, "inbox"))
    log = run(T, ["4", "--fake-draw", "500", "--draw", A.model, "4", "--cull", "1"])
    log2 = run(T, ["4", "--inbox", "--inbox-dir", sb])
    def lines(p): b = open(p, "rb").read(); return b, b.split(b"\r\n")
    rb, rl = lines(os.path.join(d4, "rounds.txt")); jb, jl = lines(os.path.join(d4, "rejected.txt")); ib, il = lines(os.path.join(sb, "inbox-set", "imported.txt"))
    new_rounds = [l.split() for l in rl[1:-1]]
    ok_r = rl[0] == ("0 %s 12" % A.model).encode() and len(new_rounds) == 4 and all(len(r) >= 3 and r[1] == A.model.encode() and r[2].isdigit() for r in new_rounds) and rl[-1] == b""
    ok_j = jl[0] == ("%s 99" % A.model).encode() and len(jl) == 3 and jl[1].split()[0] == A.model.encode() and jl[2] == b""
    ok_i = il[0] == b"older.png\ttaken as 000, licence CC0" and len(il) == 3 and il[1].startswith(b"torn one.png\ttaken") and il[2] == b""
    errs = [l for l in (log + log2).splitlines() if " ERR " in l and "-s12-32.png" not in l]     # the planted line's picture is not there: said, and fine
    report("a cut-off last line: rounds.txt, rejected.txt and imported.txt get the next line on its own",
           ok_r and ok_j and ok_i and not errs, "rounds %s, rejected %s, imported %s" % (ok_r, ok_j, ok_i))


def t_gyface():
    """the window's second face (GUICy): chosen by --face guicy or voxup.ini face = guicy, never without one of them;
    its shot is GUICy's own picture; a click on the second picture, then Keep, keeps that picture; its text colours"""
    def bmp(p):
        if not os.path.exists(p): return (0, 0, 0, 0)
        d = open(p, "rb").read(); off, w, h, bits = struct.unpack_from("<I", d, 10)[0], struct.unpack_from("<i", d, 18)[0], abs(struct.unpack_from("<i", d, 22)[0]), struct.unpack_from("<H", d, 28)[0]
        return (w, h, bits, len(set(d[off:off + w * h * bits // 8:97 * (bits // 8)])))
    src = seeded("seed_gyface")
    def fresh(name, ini=""):
        T = folder(name)
        shutil.copytree(os.path.join(src, "pick-selftest"), os.path.join(T, "pick-selftest"), ignore=shutil.ignore_patterns("selftest-game", "backup"), dirs_exist_ok=True)
        if ini: open(os.path.join(T, "voxup.ini"), "a", encoding="utf-8").write(ini)
        return T
    T = fresh("gyface_nk"); log = run(T, ["4"]); nk = bmp(os.path.join(T, "shot.bmp"))
    report("the standard face is Nuklear (no switch: no GUICy)", "GUICy" not in log and "wrote" in log and nk[:3] == (1440, 940, 24), "shot %dx%d, %d bits" % nk[:3])
    T = fresh("gyface_gy"); log = run(T, ["4", "--face", "guicy", "--click", "540,230", "--keep", "--contrast"]); gy = bmp(os.path.join(T, "shot.bmp"))
    second = [l for l in log.splitlines() if "[selftest] Keep on picture 2:" in l]
    kt = os.path.join(T, "pick-selftest", "keep.txt"); kept = open(kt, encoding="utf-8").read() if os.path.exists(kt) else ""
    seed = second[0].split("seed ")[1].split()[0] if second else "?"
    report("--face guicy: GUICy draws the window, a click chooses, Keep keeps it",
           "(GUICy face, 1440 x 940" in log and gy[:3] == (1440, 940, 32) and gy[3] > 8 and bool(second) and ("seed " + seed) in kept and " ERR " not in log,
           "shot %dx%d, %d bits, %d colours sampled; kept seed %s" % (gy + (seed,)))
    low = [l for l in log.splitlines() if "[contrast] GUICy face:" in l]
    report("--face guicy: every text colour at least 4.5 : 1", bool(low) and ", 0 below 4.5" in low[0] and "BELOW" not in log, low[0].split("[contrast] ")[1] if low else "no contrast line")
    T = fresh("gyface_ini", "face = guicy\n"); log = run(T, ["4"]); log2 = run(T, ["4", "--face", "nuklear"])
    report("voxup.ini face = guicy chooses it; --face nuklear on the command line wins", "(GUICy face," in log and "GUICy" not in log2 and "wrote" in log2)
    # the GUICy face as the Nuklear one: hold B swaps the pictures (right panel only), V opens the kept-set page
    # (the set check's gold frame on the planted bad sprite), the key list shown is made from the key table
    G = ["4", "--face", "guicy"]
    T = fresh("gyface_blink"); shot = os.path.join(T, "shot.bmp"); px = []
    for i, extra in enumerate(([], [], [], ["--key", "66"])):
        log = run(T, G + extra); px.append(bmp_px(shot)); shutil.copy(shot, os.path.join(T, "blink-%d.bmp" % i))
    diff = (px[3] != px[2]).any(2); cols = diff.any(0).nonzero()[0]
    steady = (px[1] == px[2]).all()
    right = cols.size > 0 and cols.min() > px[2].shape[1] - 360
    report("--face guicy: hold B swaps the chosen sprite and the original (right panel only)", bool(steady and right and "B held: the original in the chosen" in log),
           "steady %s, %d columns differ from x=%s" % (steady, cols.size, cols.min() if cols.size else "-"))
    def gold_run(a):          # the longest run of the set check's gold (230, 200, 110) along one row of the picture
        import numpy as np
        m = (np.abs(a - np.array([230, 200, 110])) <= 6).all(2).astype(np.int8); best = 0
        for row in m:
            if not row.any(): continue
            d = np.diff(np.concatenate(([0], row, [0]))); s, e = (d == 1).nonzero()[0], (d == -1).nonzero()[0]
            best = max(best, int((e - s).max()))
        return best
    T = folder("gyface_set"); clean = [1, 2, 3, 5, 6, 7]; bad = 4
    kept = {it: made_sprite(it, 1, 0) for it in clean}; kept[bad] = made_sprite(bad, 2, 30)
    plant_kept(T, kept); shot = os.path.join(T, "shot.bmp")
    run(T, G); run(T, G); plain = bmp_px(shot)          # the second: the first start writes pick.ini
    log = run(T, G + ["--key", "86"]); page = bmp_px(shot); shutil.copy(shot, os.path.join(T, "overview.bmp"))
    run(T, G + ["--key", "86", "--key", "27"]); shut = bmp_px(shot)           # V, then Esc: the window as before
    gp, gw = gold_run(page), gold_run(plain)
    ok = "the game's set: 7 kept shown" in log and "[setcheck] 7 kept, 1 marked" in log and gp >= 100 and gw < 100 and (shut == plain).all()
    report("--face guicy: V opens the kept-set page, the bad sprite framed in gold, Esc shuts it", bool(ok),
           "log %s, gold run %d px on the page, %d in the window, Esc back %s" % ("ok" if "7 kept shown" in log else "MISSING the line", gp, gw, bool((shut == plain).all())))
    T = fresh("gyface_keys"); log = run(T, G + ["--keys-open"])
    line = ([l.split("key list shown: ", 1)[1] for l in log.splitlines() if "GUICy face: key list shown: " in l] or [""])[-1]
    want = ("V: the kept set", "hold B: the chosen one and the original swap", "Space / Ctrl+Enter: draw", "F1..F12: presets")
    missing = [w for w in want if w not in line]
    report("--face guicy: the key list shown is made from the key table (V and B in it)", line != "" and not missing, "missing %s" % missing if missing else "ok")


def round_rows(T, it=4, rd=0):
    """rounds.txt's rows of one round: [model, seed] in drawn order (picture 1, 2 ...)"""
    rt = os.path.join(T, "pick-selftest", "%03d" % it, "rounds.txt")
    return [l.split()[1:3] for l in open(rt, encoding="utf-8").read().splitlines() if len(l.split()) >= 3 and int(l.split()[0]) == rd]


GY = ["--face", "guicy"]          # the GUICy face: the checks of S, P and T run in it too


def face_name(face, name): return ("--face guicy: " if face else "") + name


def t_sort():
    """S (Settings > Extras): a round of 4 whose drawings differ (noise of four strengths), S lists the pictures by the
    guess, which is not the drawn order; Right then N twice throw out the first two shown, in that order. In both faces"""
    try:
        import numpy as np
        from PIL import Image
    except ImportError:
        return report("S: best-guess order", None, "needs numpy + Pillow")
    def noisy(name):
        T = seeded(name); d4 = os.path.join(T, "pick-selftest", "004")
        for i, (m, s) in enumerate(round_rows(T)):          # picture 1 the noisiest, picture 2 clean
            amt = (70, 0, 45, 20)[i]
            if not amt: continue
            f = os.path.join(d4, "%s-s%s.png" % (m, s)); a = np.asarray(Image.open(f).convert("RGB")).astype(int)
            Image.fromarray(np.clip(a + np.random.default_rng(i).integers(-amt, amt + 1, a.shape), 0, 255).astype(np.uint8)).save(f)
        return T, d4
    first = None
    for face in ([], GY):
        T, d4 = noisy("sort_gy" if face else "sort")
        log = run(T, ["4"] + face + ["--key", "83", "--key", "39", "--key", "78", "--key", "78"])
        line = ([l.split("sorted by guess: ", 1)[1] for l in log.splitlines() if "[sort] " in l and "sorted by guess: " in l] or [""])[-1]
        order = [int(w.split("(")[0]) for w in line.split()] if line else []
        culled = [int(l.split("Picture ")[1].split()[0]) for l in log.splitlines() if "[pick] Picture " in l and " thrown out" in l]
        ok = sorted(order) == [1, 2, 3, 4] and order != [1, 2, 3, 4] and culled == order[:2] and " ERR " not in log and (not face or "(GUICy face," in log)
        report(face_name(face, "S: best-guess order differs from the drawn order; Right and N follow it"), ok, "order %s, N threw out %s" % (line or "none", culled))
        if first is None: first = (T, d4, order)
    T, d4, order = first
    # --guesseval (read only): a planted kept.txt naming the guess's first one, in a copy without the thrown-out ones
    G = os.path.join(T, "geval"); os.makedirs(os.path.join(G, "004"))
    rows = round_rows(T)
    open(os.path.join(G, "004", "rounds.txt"), "w").write("".join("0 %s %s\n" % (m, s) for m, s in rows))
    for m, s in rows: shutil.copy(os.path.join(d4, "%s-s%s-32.png" % (m, s)), os.path.join(G, "004"))
    if order: open(os.path.join(G, "004", "kept.txt"), "w").write("x seed %s (round 1)\n" % rows[order[0] - 1][1])
    before = tree(G, skip=())
    r = subprocess.run([A.exe, "--guesseval", G, A.sprites], capture_output=True, text=True, creationflags=HIDDEN)
    ge = [l for l in r.stdout.splitlines() if l.startswith("004 round 1: kept seed")]
    report("--guesseval: the kept shot's rank by each guess, nothing written", r.returncode == 0 and bool(ge) and "2fit-col-lone (S) " in ge[0] and "all items: 1 items" in r.stdout and tree(G, skip=()) == before,
           ge[0] if ge else (r.stdout + r.stderr).strip()[-120:])


def t_pins():
    """P (Settings > Extras): round 1's picture 2 pinned while round 2 is shown; the pin is in pins.txt, kept over a
    round change and a new start, and a click on it shows round 1 with that picture chosen; P on it again takes it off;
    pinned again and thrown out (N), it shows as gone, also after a new start. In both faces"""
    for face in ([], GY): pins_run(face)


def pins_run(face):
    T = seeded("pins_gy" if face else "pins"); run(T, ["4", "--fake-draw", "100", "--draw", A.model, "3"])
    m, s = round_rows(T)[1]; pf = os.path.join(T, "pick-selftest", "004", "pins.txt")
    def line(log, what): return ([l.split(what, 1)[1] for l in log.splitlines() if "[selftest] " + what in l] or [""])[-1]
    def pins(): return open(pf, encoding="utf-8", newline="").read().split("\r\n") if os.path.exists(pf) else None
    pick2 = ["--key", "36", "--key", "39", "--key", "39"]          # Home: round 1; Right twice: picture 2
    l1 = run(T, ["4"] + face + pick2 + ["--key", "80", "--key", "35"])    # P, then End: round 2 again
    want = "1: round 1 %s seed %s" % (m, s)
    ok1 = "Pinned: round 1, picture 2" in l1 and pins() == ["0 %s %s" % (m, s), ""] and line(l1, "pins: ") == want + " (there)" and line(l1, "round line: ").startswith("Round 2 of 2")
    l2 = run(T, ["4"] + face + ["--pin", "1"])
    ok2 = "1 pin(s) loaded" in l2 and "Pin 1: round 1, picture 2 chosen." in l2 and line(l2, "round line: ").startswith("Round 1 of 2") and line(l2, "pins: ") == want + " (there)"
    l3 = run(T, ["4"] + face + pick2 + ["--key", "80"])
    ok3 = "Pin taken off: round 1, picture 2 (0 pinned)" in l3 and pins() == [""]
    l4 = run(T, ["4"] + face + pick2 + ["--key", "80", "--key", "78"])
    l5 = run(T, ["4"] + face + ["--pin", "1"])
    ok4 = "Pinned: round 1, picture 2" in l4 and line(l4, "pins: ") == want + " (gone)" and line(l5, "pins: ") == want + " (gone)" and "Pin 1 is gone" in l5
    gy_ok = not face or all("(GUICy face," in l for l in (l1, l2, l3, l4, l5))
    report(face_name(face, "P: a pin kept over a round change and a new start, a click shows it, P takes it off, thrown out shows gone"),
           ok1 and ok2 and ok3 and ok4 and gy_ok and " ERR " not in l1 + l2 + l3 + l4 + l5, "pin %s, again %s, off %s, gone %s" % (ok1, ok2, ok3, ok4))


def t_extras_off():
    """Settings > Extras off (pick.ini extra_sort=0, extra_pins=0): S and P only say so on the status line (no order, no
    pin), and pick.ini keeps saying off; the same in the GUICy face. Left on (not written to pick.ini), the GUICy face
    sorts and pins and never points to the other face"""
    oks = []
    for face in ([], GY):
        T = seeded("extras_off_gy" if face else "extras_off"); ini = os.path.join(T, "pick-selftest", "pick.ini")
        open(ini, "ab").write(b"extra_sort=0\r\nextra_pins=0\r\n")
        log = run(T, ["4"] + face + ["--key", "83", "--key", "39", "--key", "80"])
        after = open(ini, encoding="utf-8").read()
        oks.append("Best-guess order is off in Settings > Extras." in log and "Pins are off in Settings > Extras." in log and "sorted by guess:" not in log
                   and not os.path.exists(os.path.join(T, "pick-selftest", "004", "pins.txt")) and "extra_sort=0" in after and "extra_pins=0" in after
                   and (not face or "(GUICy face," in log))
    ok = oks[0] and oks[1]
    T2 = seeded("extras_gy"); lg = run(T2, ["4"] + GY + ["--key", "83", "--key", "39", "--key", "80"])
    ok_gy = ("sorted by guess: " in lg and "Pinned: round 1, picture " in lg and os.path.exists(os.path.join(T2, "pick-selftest", "004", "pins.txt"))
             and "Nuklear face" not in lg and "(GUICy face," in lg)
    ini2 = open(os.path.join(T2, "pick-selftest", "pick.ini"), encoding="utf-8").read()
    report("Extras off: S and P only say so (both faces); on (not written to pick.ini) the GUICy face sorts and pins",
           ok and ok_gy and "extra_" not in ini2, "off %s, GUICy on %s" % (oks, ok_gy))


def private_hits(html):
    """what the set report must never hold: a drive letter path, backslash-Users, the user's or the computer's name. The base64
    pictures are left out first (random letters could spell a short name)"""
    import re
    text = re.sub(r"base64,[^\"]*", "base64,", html)
    hits = re.findall(r"(?<![A-Za-z])[A-Za-z]:[\\/]", text)
    if re.search(r"\\users", text, re.I): hits.append("\\Users")
    for env in ("USERNAME", "COMPUTERNAME"):
        v = os.environ.get(env, "")
        if len(v) >= 2 and v.lower() in text.lower(): hits.append(env)
    return hits


def t_report():
    """H, the set report (Settings > Extras): a real keep of 004 (with its recipe and drawing), three planted keeps (one
    bad for the set check, one whose kept.txt names a private path and the user's name); H writes report.html (not
    opened in a self-test) with every kept item, the set check's reason and the progress line; the privacy scan finds
    nothing (and does find a planted path, so the scan itself works). Off in Extras: nothing written. The GUICy face
    writes it too"""
    import re
    T = seeded("report"); run(T, ["4", "--keep"])
    plant_kept(T, {1: made_sprite(1, 1, 0), 2: made_sprite(2, 1, 0), 3: made_sprite(3, 2, 30)})
    who = os.environ.get("USERNAME", "someone")
    BS = chr(92); CO = chr(58)          # planted paths are built from parts, so no path text sits in this file
    fake = "C" + CO + BS + "Us" + "ers" + BS + who + BS + "pal.hex"
    open(os.path.join(T, "pick-selftest", "002", "kept.txt"), "w").write(
        "ERNIE turbo seed 5 (round 1, 32x32, palette %s from %s, 2026-12-04_101010)\nrecipe: 1\nmodel: erniet\nseed: 5\n" % (fake, who))
    rp = os.path.join(T, "pick-selftest", "report.html")
    log = run(T, ["4", "--key", "72"])
    html = open(rp, encoding="utf-8").read() if os.path.exists(rp) else ""
    shutil.copy(rp, os.path.join(T, "report-sample.html")) if html else None
    items = [it for it in (1, 2, 3, 4) if "<h2>%03d " % it in html]
    m4 = re.search(r"seed (\d+) \(round 1", open(os.path.join(T, "pick-selftest", "004", "kept.txt")).read())
    seed4 = m4.group(1) if m4 else "?"
    hits = private_hits(html)
    scan_works = (private_hits('<p>C' + CO + BS + 'x</p>') and private_hits('a "d' + CO + '/y"') and not private_hits('<a href="https://x">')
                  and private_hits('data base64,abc" X' + CO + BS + 'q'))
    ok = (items == [1, 2, 3, 4] and "erniet-s%s.png" % seed4 in html and "<dt>Seed</dt><dd>%s</dd>" % seed4 in html
          and "the outline is 2 pixels thick" in html and "Not kept yet:" in html and "<script" not in html.lower() and "image-rendering:pixelated" in html
          and "(a file)" in html and html.count("data:image/png;base64,") == 9
          and "[report] wrote report.html: 4 kept of " in log and re.search(r"kept 4 of \d+, 0 queued, \d+ marked by the set check", log) and "self-test: report.html not opened" in log
          and not hits and scan_works and " ERR " not in log)
    report("H: report.html with every kept item, the set check and the progress line; privacy scan clean", bool(ok),
           "items %s, %d bytes, %d pictures, private hits %s, scan works %s" % (items, len(html), html.count("data:image/png;base64,"), hits, bool(scan_works)))
    T2 = seeded("report_off"); run(T2, ["4", "--keep"])
    open(os.path.join(T2, "pick-selftest", "pick.ini"), "ab").write(b"extra_report=0\r\n")
    l2 = run(T2, ["4", "--key", "72"]); ini = open(os.path.join(T2, "pick-selftest", "pick.ini"), encoding="utf-8").read()
    off = "The set report is off in Settings > Extras." in l2 and not os.path.exists(os.path.join(T2, "pick-selftest", "report.html")) and "extra_report=0" in ini
    T3 = seeded("report_gy"); run(T3, ["4", "--keep"]); l3 = run(T3, ["4", "--face", "guicy", "--key", "72"])
    gy_html = open(os.path.join(T3, "pick-selftest", "report.html"), encoding="utf-8").read() if os.path.exists(os.path.join(T3, "pick-selftest", "report.html")) else ""
    gy = "<h2>004 " in gy_html and not private_hits(gy_html) and "[report] wrote report.html: 1 kept" in l3
    report("H: off in Extras writes nothing; the GUICy face writes report.html too", off and gy, "off %s, GUICy %s" % (off, gy))
    # the inbox set (a sandbox): the kept picture's credit line, as CREDITS.txt gives it
    T4 = folder("report_inbox"); sb = os.path.join(T4, "sb"); inbox = os.path.join(sb, "inbox"); os.makedirs(inbox)
    shutil.copy(os.path.join(A.sprites, "001.png"), os.path.join(inbox, "a_ccby.png"))
    with open(os.path.join(inbox, "a_ccby.LICENSE.txt"), "w", encoding="utf-8", newline="") as f:
        f.write("Title       : Gold Sword\r\nAuthor      : Ann Artist\r\nSource      : OpenGameArt\r\nLicense     : CC-BY 4.0\r\nSource URL  : https://example.org/gold-sword\r\n")
    aged(inbox)
    run(T4, ["0", "--inbox", "--inbox-dir", sb, "--fake-draw", "100", "--draw", A.model, "1", "--keep"])
    l4 = run(T4, ["0", "--inbox", "--inbox-dir", sb, "--key", "72"])
    found = [os.path.join(r, f) for r, _, fs in os.walk(sb) for f in fs if f == "report.html"]
    ih = open(found[0], encoding="utf-8").read() if found else ""
    cr = "Gold Sword by Ann Artist. Licence: CC-BY 4.0. Source: https://example.org/gold-sword (credit needed)" in ih
    report("H: the inbox set's report gives each kept picture's credit line; privacy scan clean", cr and "Set report: the inbox set" in ih and not private_hits(ih) and " ERR " not in l4,
           "credit %s, private hits %s, %s" % (cr, private_hits(ih), "found" if found else "no report.html"))


def t_triage():
    """T, the triage sheet (Settings > Extras): opens on the shown item; Right then Enter keeps its second best guess
    through the normal Keep: keep.txt and kept.txt name that seed and the game's data 004.png is byte-equal to a plain
    Keep of the same picture; --undo (Ctrl+Z's undo_any) takes it back; Down then Q queues the next item; End on a big
    set holds pictures for the rows on screen only; off in Extras T only says so. In both faces"""
    src = seeded("triage_src")
    def copy(name):
        T = folder(name)
        shutil.copytree(os.path.join(src, "pick-selftest"), os.path.join(T, "pick-selftest"), ignore=shutil.ignore_patterns("selftest-game", "backup"), dirs_exist_ok=True)
        return T
    for face in ([], GY): triage_run(face, copy)


def triage_run(face, copy):
    import re
    g = "_gy" if face else ""
    def go(T, keys): return run(T, ["4"] + face + keys)
    T = copy("triage" + g); log = go(T, ["--key", "84", "--key", "39", "--key", "13"]); shutil.copy(os.path.join(T, "shot.bmp"), os.path.join(T, "triage.bmp"))
    m = re.search(r"\[triage\] Enter: 004 (\S+) seed (\d+) kept \(round 1, picture (\d+), best guess 2 of (\d+)\)", log)
    data = os.path.join(T, "pick-selftest", "selftest-game", "data", "004.png")
    kt = open(os.path.join(T, "pick-selftest", "keep.txt"), encoding="utf-8").read() if os.path.exists(os.path.join(T, "pick-selftest", "keep.txt")) else ""
    kd = open(os.path.join(T, "pick-selftest", "004", "kept.txt"), encoding="utf-8").read() if os.path.exists(os.path.join(T, "pick-selftest", "004", "kept.txt")) else ""
    same = False
    if m:
        R = copy("triage_ref" + g); run(R, ["4", "--keep-pick", m.group(3), "--keep"])
        ref = os.path.join(R, "pick-selftest", "selftest-game", "data", "004.png")
        same = os.path.exists(data) and os.path.exists(ref) and sha(data) == sha(ref)
    ok1 = bool(m) and "[triage] open: " in log and ("seed %s " % m.group(2)) in kt and (" seed %s (round 1" % m.group(2)) in kd and same and " ERR " not in log and (not face or "(GUICy face," in log)
    report(face_name(face, "T: Enter keeps the chosen best guess through Keep (keep.txt, kept.txt, data 004.png = a plain Keep of it)"), ok1,
           "kept %s, equal to a plain Keep %s" % (m.group(0).split("Enter: ")[1] if m else "nothing", same))
    U = copy("triage_undo" + g); lu = go(U, ["--key", "84", "--key", "13", "--undo"])
    du = os.path.join(U, "pick-selftest", "selftest-game", "data", "004.png")
    ku = open(os.path.join(U, "pick-selftest", "keep.txt"), encoding="utf-8").read() if os.path.exists(os.path.join(U, "pick-selftest", "keep.txt")) else ""
    ok2 = "[triage] Enter: 004 " in lu and "keep is undone" in lu and not os.path.exists(du) and "UNDONE" in ku and not os.path.exists(os.path.join(U, "pick-selftest", "004", "kept.txt"))
    Q = copy("triage_q" + g); lq = go(Q, ["--key", "84", "--key", "40", "--key", "81"])
    mq = re.search(r"\[triage\] Q: (\d+) on the queue", lq)
    qf = os.path.join(Q, "pick-selftest", "queue.txt")
    ok3 = bool(mq) and int(mq.group(1)) != 4 and os.path.exists(qf) and str(int(mq.group(1))) in open(qf).read().split()
    report(face_name(face, "T: undo takes the keep back; Down then Q queues the next item"), ok2 and ok3, "undo %s, queue %s" % (ok2, mq.group(1) if mq else None))
    G = copy("triage_gdi" + g); lg = go(G, ["--key", "84", "--key", "35"])
    rows = re.findall(r"\[triage\] rows (\d+)-(\d+) of (\d+) on screen: (\d+) pictures held \(at most (\d+)\)", lg)
    last = rows[-1] if rows else None
    ok4 = bool(last) and len(rows) >= 2 and int(last[1]) == int(last[2]) and int(last[2]) > 100 and int(last[3]) <= int(last[4]) and int(last[0]) > 1
    O = copy("triage_off" + g); open(os.path.join(O, "pick-selftest", "pick.ini"), "ab").write(b"extra_triage=0\r\n")
    lo = go(O, ["--key", "84"])
    ok5 = "The triage sheet is off in Settings > Extras." in lo and "[triage] open" not in lo and "Nuklear face" not in lg + lo and (not face or "(GUICy face," in lg + lo)
    report(face_name(face, "T: only the rows on screen hold pictures (End on a big set); off in Extras T only says so"), ok4 and ok5,
           "last %s, off %s" % ("rows %s-%s of %s: %s held (at most %s)" % last if last else "none", ok5))


CHECKS = {"blink": t_blink, "overview": t_overview, "setcheck": t_setcheck, "keys": t_keys, "left": t_left, "churn": t_keep_not_pushed_off, "plain": t_plain_build, "unit": t_unit, "golden": t_golden, "race": t_race, "poll": t_poll, "half": t_half_copied, "shrinkcheck": t_shrinkcheck, "cull": t_cull, "undo": t_undo_order, "keep_same": t_keep_same, "indexed": t_indexed,
          "licence": t_licence, "sandbox": t_inbox_sandbox, "switch": t_switch, "upload": t_upload, "inskip": t_inbox_skip, "tiltsw": t_tilt_switch, "pickini": t_pickini, "winfiles": t_winfiles, "gdi": t_gdi, "modelsize": t_modelsize, "comfydies": t_comfy_dies, "busyredraw": t_busy_redraw, "credits": t_credits,
          "gyface": t_gyface,
          "replay": t_replay, "keep_twice": t_keep_twice, "typed": t_typed_kept, "torn": t_torn_lines,
          "sort": t_sort, "pins": t_pins, "extras": t_extras_off,
          "report": t_report, "triage": t_triage}


def main():
    global A
    ap = argparse.ArgumentParser()
    for k in ("exe", "work", "sprites", "models", "model-files", "model"): ap.add_argument("--" + k, required=True)
    for k in ("base-exe", "pick", "pngcheck", "golden", "llvm-env", "only"): ap.add_argument("--" + k)
    ap.add_argument("--no-skip", action="store_true", help="build.cmd without sd is built even when its sources match the last passing build")
    A = ap.parse_args()
    for k in ("exe", "work", "sprites", "models", "model_files", "base_exe", "pick", "pngcheck", "golden", "llvm_env"):
        if getattr(A, k): setattr(A, k, os.path.abspath(getattr(A, k)))
    os.makedirs(A.work, exist_ok=True)
    t0 = time.time(); took = []
    for name, fn in CHECKS.items():
        if A.only and name not in A.only.split(","): continue
        t1 = time.time()
        try: fn()
        except Exception as e: report(name, False, "the check itself failed: %r" % e)
        took.append((time.time() - t1, name)); print("      (%s: %.1f s)" % (name, took[-1][0]), flush=True)
    print("slowest checks:")
    for s, name in sorted(took, reverse=True)[:10]: print("  %7.1f s  %s" % (s, name))
    fails = [n for n, ok in RESULTS if ok is False]
    print("%d passed, %d failed, %d skipped (%.0f s)" % (sum(1 for _, ok in RESULTS if ok is True), len(fails), sum(1 for _, ok in RESULTS if ok is None), time.time() - t0))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
