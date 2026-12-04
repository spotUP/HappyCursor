#!/usr/bin/env python3
"""rigtest.py -- HappyCursor on rig $UPTERM_RIG (16 if unset): waits for the build and the rig, switches to AGA,
checks the tool refuses UP-Term's console.device, then on the ROM console measures blink / jump / text /
rainbow / quit with pixel reads, writes rigtest-result.txt, leaves the rig up.
Run: UPTERM_RIG=16 UPTERM_ROOT=... python3 rigtest.py"""
import os, shutil, struct, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
RIGN = os.environ.get('UPTERM_RIG', '16')
RIGDIR = '/Users/spot/Code/UP-Term/vtcon/tools/rig'
sys.path.insert(0, RIGDIR)
OUT = os.path.join(HERE, 'rigtest-result.txt')
SHOTS = os.path.join(HERE, 'rigtest-shots')
log = open(OUT, 'w')
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); log.write(s + '\n'); log.flush()
def rig(*a):
    return subprocess.run(['python3', os.path.join(RIGDIR, 'rig.py')] + list(a), cwd='/Users/spot/Code/UP-Term/vtcon',
                          capture_output=True, text=True)

# 1. wait for the build and the rig (this is the background job's own wait)
src, binp = os.path.join(HERE, 'happycursor.c'), os.path.join(HERE, 'HappyCursor')
t0 = time.time()
while os.path.getmtime(binp) < os.path.getmtime(src):
    if time.time() - t0 > 7200: say('[ERROR] build never landed'); sys.exit(1)
    time.sleep(10)
say('binary', os.path.getsize(binp), 'bytes', time.ctime(os.path.getmtime(binp)))
while 'wasabid' not in rig('status').stdout:
    if time.time() - t0 > 7200: say('[ERROR] rig never up'); sys.exit(1)
    time.sleep(15)
import ami
# typed lines end in \r: the ROM console takes a typed \n (Ctrl-J) as a line feed that does not send the line, so the
# shell never ran it (rig 16 eye check 2026-11-26: command on screen, cursor one line below, tool not started)
def ex(cmd, secs=20):
    b = ami.req(0x02, struct.pack('>H', secs) + cmd.encode('latin-1'))
    return struct.unpack('>I', b[:4])[0], b[4:].decode('latin-1')
def open_window(title, w=520, h=110, secs=30):
    # plain NewShell: under wasabi exec 'Run >NIL: NewShell' opens no window (rig 16, 2026-11-26). It returns before
    # the CON: window is up; poll the uitree, and fail with the windows we did see
    # the first NewShell after a boot can open no window on UP-Term's CON: (rc 0, no output; rig 17, 2026-11-26,
    # twice): ask up to three times and say which try opened it
    for attempt in (1, 2, 3):
        ns = ex('NewShell "CON:40/30/%d/%d/%s"' % (w, h, title))
        t = time.time(); win = None
        while not win and time.time() - t < secs:
            win = ami.window(title)
            if not win: time.sleep(1)
        if win: break
        say('[WARN] window %r not open %d s after NewShell try %d (answered %r)' % (title, secs, attempt, ns))
    else:
        seen = [l for l in ami.req(0x0D).decode('latin-1').splitlines() if l.startswith(('S ', 'W '))]
        say('[ERROR] window %r not open after 3 tries; uitree screens/windows: %s' % (title, seen)); sys.exit(2)
    box = win['box']; ami.click_px(box[0] + box[2] // 2, box[1] + box[3] // 2); time.sleep(1)
    return box
# a rig booted in the aga screen mode from the start needs no switch and no reboot mid-test
SMODE = os.path.join('/Users/spot/Code/UP-Term/vtcon/build/rig%s' % RIGN, 'screenmode.name')
if os.environ.get('SKIP_AGA') != '1' and not (os.path.exists(SMODE) and open(SMODE).read().strip() == 'aga'):
    r = rig('aga'); say('rig aga rc', r.returncode, r.stdout.strip().splitlines()[-1:] if r.stdout else '')
    while 'wasabid' not in rig('status').stdout: time.sleep(10)
    time.sleep(10)
# the rig boots with UP-Term's own CON: handler and console.device; this tool is for the ROM's. A copy left running
# and shells left open by an earlier run would keep the UP-Term device in play (the tool patches the first it finds)
ex('RAM:BMB QUIT'); ex('RAM:HappyCursor QUIT'); time.sleep(2)   # the old name too: a copy from before the rename
for t in ('HappyTest', 'HappyTest2', 'AmigaShell'):
    for _ in range(3):
        w = ami.window(t)
        if not w: break
        ami.raise_window(t); time.sleep(1); b = w['box']; ami.click_px(b[0] + b[2] // 2, b[1] + b[3] // 2); time.sleep(1)
        ami.req(0x08, bytes([4]) + b'EndShell\r'); time.sleep(2)
results = {}
# what the rig image has: consoles and editors the clients and the tool are meant for
say('inventory', ex('List SYS: ALL PAT=#?(KingCON#?|KCON#?|ViNCEd#?|Vinced#?|CygnusEd#?|GoldED#?) LFORMAT %p%n', 90)[1].strip().splitlines()[:12])
say('devices', [d for d in ex('Assign DEVICES')[1].split() if d.rstrip(':').upper() in ('KCON', 'VNC', 'NEWCON', 'GOLDED', 'CED')])
def verdict(name, ok, detail):
    results[name] = ok; say('[%s] %s: %s' % ('PASS' if ok else 'FAIL', name, detail))
ami.put(binp, 'RAM:HappyCursor')
# UP-Term's console.device in a real window: the tool must say so, return WARN and start nothing (no port, no patch)
ex('UPConsole CON ON'); ex('UPConsole DEVICE ON')
say('console', ' / '.join(ex('UPConsole STATUS')[1].strip().splitlines()[:3]))
open_window('HappyUP')
rc, o = ex('RAM:HappyCursor'); time.sleep(2)
rcq, oq = ex('RAM:HappyCursor QUIT')
verdict('refuses UP-Term console', rc == 5 and 'needs the stock ROM console.device' in o and rcq == 5 and 'not running' in oq,
        'rc %d %r; then QUIT rc %d %r' % (rc, o.strip(), rcq, oq.strip()))
ami.req(0x08, bytes([4]) + b'EndShell\r'); time.sleep(2)
ex('UPConsole CON OFF'); ex('UPConsole DEVICE OFF')
say('console', ' / '.join(ex('UPConsole STATUS')[1].strip().splitlines()[:3]))
say('scrmode', ex('Version graphics.library')[1].strip())
box = open_window('HappyTest')
say('window', box, 'active', ami.window('HappyTest')['active'])
inner = (box[0] + 6, box[1] + 14, box[2] - 30, box[3] - 18)

def grab():
    return ami.grab(inner)[2]   # grab rows are screen rows here (full grab of the 640x256 screen is 640x256, measured 2026-11-26)
def bbox(a, b):
    xs, ys = [], []
    for y, (ra, rb) in enumerate(zip(a, b)):
        if ra != rb:
            for x in range(0, len(ra), 3):
                if ra[x:x + 3] != rb[x:x + 3]: xs.append(x // 3); ys.append(y)
    return (min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1) if xs else None
def frames(n, dt):
    f = []
    for _ in range(n): f.append(grab()); time.sleep(dt)
    return f
def bmb(args): rc, o = ex('RAM:HappyCursor ' + args); return rc, o.strip()
g0 = grab()                                         # the stock cursor, steady
say('start', bmb('ON=20 OFF=5000'))
time.sleep(1.5); ref = grab()                      # our cursor hidden (1 tick on per 5 s)
for st, chk in (('BLOCK', lambda b: b[2] >= 6 and b[3] >= 6), ('LINE', lambda b: b[2] == 2), ('UNDERLINE', lambda b: b[3] == 2)):
    bmb('STYLE=%s RATE=500 NOJUMP' % st); time.sleep(1)
    fs = frames(12, 0.12); bs = [bbox(ref, f) for f in fs]
    if st == 'BLOCK':   # our default block is the stock cursor: same cell, same colour
        verdict('block matches stock cursor', bbox(ref, g0) is not None and any(f == g0 for f in fs),
                'stock cell %s, ours %s, frames equal to stock %d' % (bbox(ref, g0), sorted(set(b for b in bs if b)), sum(f == g0 for f in fs)))
    on = [b for b in bs if b]; off = len(bs) - len(on)
    verdict('blink ' + st, bool(on) and off > 0 and all(chk(b) for b in on), 'on %d off %d boxes %s' % (len(on), off, sorted(set(on))))
    bmb('ON=5000 OFF=20 JUMP HEIGHT=4 HOP=600'); time.sleep(1)
    bs = [bbox(ref, f) for f in frames(20, 0.05)]
    ys = sorted(set(b[1] for b in bs if b))
    verdict('jump ' + st, len(ys) >= 3 and ys[-1] - ys[0] >= 3, 'top y values %s, shapes %s' % (ys, sorted(set((b[2], b[3]) for b in bs if b))))
bmb('STYLE=BLOCK RATE=300 JUMP'); time.sleep(1)
bs = [bbox(ref, f) for f in frames(24, 0.05)]
ys = set(b[1] for b in bs if b)
verdict('jump does not blink', bs.count(None) == 0 and len(ys) >= 2, 'off frames %d of %d, top ys %s' % (bs.count(None), len(bs), sorted(ys)))

# typed text and output while jumping, then compare with the stock console's own drawing
bmb('ON=1000 OFF=20 JUMP HEIGHT=6 HOP=300'); time.sleep(0.5)   # short ON: output holds the cursor on for one ON period
for i in range(3):
    req = ami.req(0x08, bytes([4]) + b'echo ABCDEFGHIJ0123456789\r'); time.sleep(1.0)
bmb('ON=20 OFF=5000 NOJUMP'); time.sleep(6.5); a = grab()   # the hold ran out (the tool's ticks run slower than the clock: 5 s took over 6.5 s)
rc, o = bmb('QUIT'); time.sleep(2); b = grab()
d = bbox(a, b)
verdict('text intact', d is not None and d[3] <= 10, 'only diff after QUIT (stock cursor cell): %s' % (d,))
qs = [bbox(b, f) for f in frames(8, 0.15)]
rc2, o2 = bmb('QUIT')
verdict('quit restores stock cursor', d is not None and all(q is None for q in qs) and rc2 == 5, 'stock cursor steady %s, second QUIT rc %d %r' % (all(q is None for q in qs), rc2, o2))

# item 2: the cursor over text is one solid colour and the text under it stays readable, in two pens only. The old
# COMPLEMENT fill turned text pixels into pen^(n-1), a colour that is neither the text pen nor the background pen
def cell_pairs(a, b, c):
    x0, y0, w, h = c
    return [(b[y][x * 3:x * 3 + 3], a[y][x * 3:x * 3 + 3]) for y in range(y0, y0 + h) for x in range(x0, x0 + w)]
# type with a short ON: every console write holds the cursor on for one ON period (r->hold = cfg.on), so typing under
# ON=9000 kept it on through the "off" grab and both grabs matched (rig 13, 2026-11-26: 'cell None'). Off first, then on
bmb('ON=20 OFF=9000 NOJUMP STYLE=BLOCK'); time.sleep(1)
ami.req(0x08, bytes([4]) + b'XXXXXXXX')
for _ in range(4): ami.key(0x4F)                  # cursor left: the cursor now sits on an X
time.sleep(1.5); b = grab()
bmb('ON=9000 OFF=20'); time.sleep(1); a = grab()
if a == b: time.sleep(1.5); a = grab()            # the blink clock was at the end of its old 9 s cycle: it wraps to on
c = bbox(a, b)
if c:
    pairs = cell_pairs(a, b, c)
    from collections import Counter
    under = Counter(p[0] for p in pairs); bgc = under.most_common(1)[0][0]
    txt = set(under) - {bgc}
    on_bg = set(p[1] for p in pairs if p[0] == bgc); on_txt = set(p[1] for p in pairs if p[0] != bgc)
    cp = next(iter(on_bg)) if len(on_bg) == 1 else None
    ok = bool(txt) and cp is not None and cp != bgc and len(on_txt) == 1 and on_txt <= ({bgc} | txt) and cp not in on_txt
else:
    ok, txt, on_bg, on_txt, cp = False, set(), set(), set(), None
verdict('cursor over text is solid and readable', ok, 'cell %s, under: background %s text %s; drawn: on background %s on text %s'
        % (c, bgc if c else None, sorted(txt), sorted(on_bg), sorted(on_txt)))
# item 3: PEN=<n> draws the cursor in that pen (planar, no palette write): one solid colour per pen, two pens differ
def drawn(args):
    bmb('ON=20 OFF=9000 ' + args); time.sleep(1.5); off = grab()
    bmb('ON=9000 OFF=20'); time.sleep(1); on = grab()
    if on == off: time.sleep(1.5); on = grab()
    c = bbox(on, off)
    if not c: return c, set()
    from collections import Counter
    bg = Counter(off[y][x * 3:x * 3 + 3] for y in range(c[1], c[1] + c[3]) for x in range(c[0], c[0] + c[2])).most_common(1)[0][0]
    return c, set(on[y][x * 3:x * 3 + 3] for y in range(c[1], c[1] + c[3]) for x in range(c[0], c[0] + c[2]) if off[y][x * 3:x * 3 + 3] == bg)
(c2_, p2), (c3_, p3) = drawn('PEN=2'), drawn('PEN=3')
verdict('PEN picks the cursor pen', len(p2) == 1 and len(p3) == 1 and p2 != p3, 'PEN=2 cell %s colours %s; PEN=3 cell %s colours %s' % (c2_, sorted(p2), c3_, sorted(p3)))
# EXCLUDE: an idle shell's task is "Shell Process"; a path in the entry counts by its file part. Each run replaces
# the list, and a bare EXCLUDE= clears it
bmb('EXCLUDE="RAM:Shell Process" ON=200 OFF=200 PEN=3'); time.sleep(1.5); ne = len(set(tuple(f) for f in frames(10, 0.12)))
rc_ex, _ = bmb('EXCLUDE='); time.sleep(1.5); nb = len(set(tuple(f) for f in frames(10, 0.12)))
verdict('EXCLUDE stops the cursor, EXCLUDE= brings it back', ne == 1 and nb >= 2 and rc_ex == 0, 'different frames excluded %d, cleared %d, rc %d' % (ne, nb, rc_ex))
# API: a SHOW for a window that is not one (address 0) is refused with rc 10 and the tool keeps running
ex('Run >NIL: RexxMast >NIL:'); time.sleep(3)
rc, o = ex('''rx "address 'HappyCursor' 'SHOW 0 1 2 3 4'; say 'rc' rc; say 'port' show('P', 'HappyCursor')"''', 30)
verdict('ARexx SHOW 0 refused rc 10, still running', 'rc 10' in o and 'port 1' in o, 'rx rc %d %r' % (rc, o.strip()))
ami.key(0x32, 0x0008)                             # Ctrl-X: the shell drops the typed line

# item 4: the cursor stays on screen while a key is held and repeats (typing, then backspace)
bmb('ON=9000 OFF=20'); time.sleep(1)
def count(f, col): return sum(r[x:x + 3] == col for r in f for x in range(0, len(r), 3))
def hold(code, secs):
    with ami._conn() as conn: ami._keys(conn, [(code, 0)])
    fs, t = [], time.time()
    while time.time() - t < secs: fs.append(grab())
    with ami._conn() as conn: ami._keys(conn, [(code | 0x80, 0)])
    return fs
# the PEN test left the running copy on PEN=3: count that colour, not the default pen's (rig 32, 2026-11-30: max 0)
cp = next(iter(p3)) if len(p3) == 1 else cp
base_n = count(b, cp) if cp else 0   # b: the cursor off, so other pixels in the cursor colour
fs = hold(0x32, 2.5) + hold(0x41, 3.5)            # x held, then backspace held
time.sleep(0.5); ami.key(0x32, 0x0008)
ns = [count(f, cp) - base_n for f in fs] if cp else []
verdict('cursor stays during key repeat', bool(ns) and min(ns) >= 20, 'frames %d, cursor pixels min %s max %s, frames without cursor %d'
        % (len(ns), min(ns, default=None), max(ns, default=None), sum(n < 20 for n in ns)))

# the hop lifts the cursor into the row above: there it must be drawn over that row's text, one solid colour, and
# the text must come back when it lands (owner, rig 21, 2026-11-27: "draws behind the text on the row above")
# off first, then type: a console write holds the cursor on for one ON period, so typing under ON=5000 kept it on
# through the "off" grab and both grabs matched (rig 21, 2026-11-27: 'no cursor cell found')
bmb('ON=20 OFF=9000 NOJUMP STYLE=BLOCK'); time.sleep(0.5)
ami.req(0x08, bytes([4]) + b'echo ' + b'M' * 40 + b'\r'); time.sleep(1.5)   # text on every column above the prompt
hid = grab(); bmb('ON=9000 OFF=20'); time.sleep(1); ground = grab()
if ground == hid: time.sleep(1.5); ground = grab()   # the blink clock was at the end of its old 9 s cycle
cell = bbox(hid, ground)
if cell:
    cx, cy, cw, ch = cell
    def above(f): return [f[y][cx * 3:(cx + cw) * 3] for y in range(cy - ch, cy)]
    has_text = len(set(px[x:x + 3] for px in above(hid) for x in range(0, len(px), 3))) >= 2
    bmb('ON=9000 OFF=20 JUMP HEIGHT=%d HOP=600' % ch); time.sleep(0.5)
    fs = frames(40, 0.02); peak = min(fs, key=lambda f: (bbox(hid, f) or (0, 9999))[1]); pb = bbox(hid, peak)
    lifted = [peak[y][cx * 3:(cx + cw) * 3] for y in range(pb[1], cy)] if pb and pb[1] < cy else []
    cols = set(px[x:x + 3] for px in lifted for x in range(0, len(px), 3))
    bmb('ON=20 OFF=9000 NOJUMP'); time.sleep(1.5); back = above(grab()) == above(hid)
    ok = has_text and len(lifted) >= ch // 2 and len(cols) == 1 and back
    detail = 'cell %s, text above %s, peak box %s, lifted rows %d, colours there %d, text back %s' % (cell, has_text, pb, len(lifted), len(cols), back)
else:
    ok, detail = False, 'no cursor cell found'
verdict('jump draws over the row above', ok, detail)
bmb('QUIT'); time.sleep(1)

# rainbow: the copper output is only on the emulator's real picture, not in the guest's pens: capture the FS-UAE window
def capture(name):
    import pathlib, re
    os.makedirs(SHOTS, exist_ok=True)
    # the window id once per run: the swift lookup takes 4 to 27 s on a loaded host (rig 21, 2026-11-27)
    if not capture.big:
        pid = subprocess.run(['pgrep', '-f', '[f]s-uae.*build/rig%s/' % RIGN], capture_output=True, text=True).stdout.split()[0]
        sw = os.path.join(SHOTS, 'w.swift')
        open(sw, 'w').write(__import__('emuwin').SWIFT_WINDOWS)
        wins = [l.split() for l in subprocess.run(['swift', sw], capture_output=True, text=True).stdout.splitlines()]
        capture.big = [x for x in wins if len(x) == 4 and x[1] == pid and int(x[2]) > 600 and int(x[3]) > 400]   # not the 1800x43 menu-bar strips
    big = capture.big
    # BMP, not PNG: no PIL on the rig hosts (rig 13, 2026-11-26: 'No module named PIL'), and an uncompressed 32-bit
    # BMP needs no inflate or row filters, so reading a full-window capture stays quick in plain Python
    p = os.path.join(SHOTS, name + '.bmp')
    subprocess.run(['screencapture', '-x', '-o', '-t', 'bmp', '-l' + big[0][0], p], check=True)
    return read_bmp(p)
capture.big = None
def settle(name, done, secs=20):
    # the emulator's picture trails the guest by seconds on a loaded host: one fixed sleep read a rainbow 6 s after
    # QUIT that was gone 5 s later (rig 21, 2026-11-27). Capture until the state shows or secs run out
    t = time.time()
    while True:
        r = saturated(capture(name)); ys = [y for y in r if y not in base]
        if done(ys) or time.time() - t > secs: return r, ys, time.time() - t
def read_bmp(p):
    b = open(p, 'rb').read()
    off, = struct.unpack('<I', b[10:14]); W, H = struct.unpack('<ii', b[18:26]); bpp, = struct.unpack('<H', b[28:30])
    comp, = struct.unpack('<I', b[30:34]); step = bpp // 8; stride = (W * step + 3) & ~3
    # channel byte from the BI_BITFIELDS masks (screencapture writes 32-bit, compression 3); plain BI_RGB is B, G, R
    masks = struct.unpack('<III', b[54:66]) if comp == 3 else (0xFF0000, 0xFF00, 0xFF)
    ch = [(m & -m).bit_length() // 8 for m in masks]
    rows = [b[off + y * stride:off + (y + 1) * stride] for y in range(abs(H))]
    if H > 0: rows.reverse()   # bottom-up file: make row 0 the top
    return W, abs(H), step, ch, rows
def saturated(im):
    rows = {}; saturated.xs = {}   # xs: row -> every x that is saturated (for the confinement check)
    W, H, step, (ri, gi, bi), lines = im
    for y in range(H):
        ln = lines[y]
        for x in range(W):
            o = x * step; r, g, b = ln[o + ri], ln[o + gi], ln[o + bi]
            if max(r, g, b) - min(r, g, b) > 140 and max(r, g, b) > 200: rows.setdefault(y, set()).add((r, g, b)); saturated.xs.setdefault(y, []).append(x)
    return rows
def bands(xs, skip, gap=8):
    # one entry per separate saturated band: (x0, x1, first row, last row, row count); x runs split at gaps > `gap` px
    cols = sorted({x for y, v in xs.items() if y not in skip for x in v}); out = []
    for x in cols:
        if out and x - out[-1][1] <= gap: out[-1][1] = x
        else: out.append([x, x])
    return [(a, b, min(ys), max(ys), len(ys)) for a, b in out
            for ys in [[y for y, v in xs.items() if y not in skip and any(a <= x <= b for x in v)]]]
def band_report(xs, skip):
    return '; '.join('band x %d..%d rows %d..%d (%d)' % b for b in bands(xs, skip))
def keep_fail(xs, skip):
    # keep the capture the check read: a second band was gone before anyone saw its rows (22/24 run)
    keep = os.path.join(HERE, 'rigtest-rb1-fail.bmp'); shutil.copy(os.path.join(SHOTS, 'rb1.bmp'), keep)
    say('  bands in %s: %s' % (keep, band_report(xs, skip)))
box = open_window('HappyTest2')
base = saturated(capture('base'))
ami.req(0x08, bytes([4]) + b'XXXXXXXX'); time.sleep(1)   # text right up to the cursor: a spill shows on its pixels
say('rainbow start', bmb('RAINBOW ON=5000 OFF=20 STYLE=BLOCK SPEED=1'))
r1, _, t_on = settle('rb1', lambda ys: len(ys) >= 4); xs1 = dict(saturated.xs); x1 = [x for y, v in saturated.xs.items() if y not in base for x in v]; # the scroll is an eased ping-pong: its offset stands still for ~22 ticks at each end, so one capture 0.5 s later
# can land in that still phase (rig 32, 2026-11-30: 0 of 64 rows changed; 64 of 64 three seconds later)
t = time.time()
while True:
    time.sleep(0.5); r2 = saturated(capture('rb2'))
    if any(y in r2 and r2[y] != v for y, v in r1.items() if y not in base) or time.time() - t > 10: break
c1 = set().union(*[v for y, v in r1.items() if y not in base]) if r1 else set()
c2 = set().union(*[v for y, v in r2.items() if y not in base]) if r2 else set()
rowcols = [sorted(v)[0] for y, v in sorted(r1.items()) if y not in base]
# 4, not 6: the same 8-line rainbow counted 5 to 9 colours over 8 captures (saturation filter and the host's colour
# conversion drop hues; a hop squashes the block to 6 lines); one solid colour would count 1
verdict('rainbow distinct per line', len(c1) >= 4, '%d colours, rows sample %s, shown after %.1f s' % (len(c1), rowcols[:16], t_on))
# the backdrop is drawn in the same pen as the cursor: the copper colour must not leave the cursor columns
# (one text cell is 32 host pixels; the copper window is 2 cells, the cursor 1)
verdict('rainbow confined to cursor', bool(x1) and max(x1) - min(x1) < 72, 'saturated host x %s..%s on %d rows' % (min(x1, default=None), max(x1, default=None), len([y for y in r1 if y not in base])))
if not results['rainbow confined to cursor']: keep_fail(xs1, base)
# copper spill (HC-COPPER-SPILL, 72498b1): per row the copper colour starts at the cursor's left edge and spans one
# cell (32 host px), never the 3 lores / 7 hires px before it
ext = {y: (min(v), max(v)) for y, v in xs1.items() if y not in base}
verdict('no copper spill left of cursor', bool(ext) and len(set(a for a, b in ext.values())) == 1 and all(24 <= b - a + 1 <= 34 for a, b in ext.values()),
        'row extents (left, right) %s' % sorted(set(ext.values())))
if not results['no copper spill left of cursor']: keep_fail(xs1, base)
# per row, not as a set: BARS=SCROLL moves a whole wheel turn by whole lines, so the set of colours can stay the same
m1 = {y: v for y, v in r1.items() if y not in base}; m2 = {y: v for y, v in r2.items() if y not in base}
moved = sum(1 for y in m1 if y in m2 and m1[y] != m2[y])
verdict('rainbow scrolls', moved > 0 and bool(c2), 'rows changed %d of %d, colours t0 %d, t1 %d' % (moved, len(m1), len(c1), len(c2)))
bmb('JUMP HEIGHT=4 HOP=600'); time.sleep(1)
tops = set()
for i in range(6):
    r = saturated(capture('rj%d' % i)); ys = [y for y in r if y not in base]
    if ys: tops.add(min(ys))
verdict('rainbow follows jump', len(tops) >= 2, 'rainbow top rows %s' % sorted(tops))
# item 5: an explicit colour turns RAINBOW off in the running copy; RAINBOW turns it back on
bmb('COLOR=1'); _, left, t1 = settle('rc', lambda ys: not ys)
bmb('RAINBOW'); _, back, t2 = settle('rr', lambda ys: len(ys) >= 4)
verdict('COLOR turns rainbow off', not left and len(back) >= 4, 'saturated rows after COLOR=1: %d (%.1f s), after RAINBOW: %d (%.1f s)' % (len(left), t1, len(back), t2))
bmb('QUIT'); rq, left, tq = settle('rq', lambda ys: not ys)
xs = [x for y in left for x in saturated.xs[y]]
where = 'y %s..%s x %s..%s colours %s' % (min(left, default=None), max(left, default=None), min(xs, default=None), max(xs, default=None), sorted(set().union(*[rq[y] for y in left]))[:4] if left else [])
verdict('quit removes copper list', not left, 'saturated rows left %d (%s), gone after %.1f s' % (len(left), where, tq))

subprocess.run(['rm', '-rf', SHOTS])
say('ALL PASS' if all(results.values()) else 'SOME FAIL', sum(results.values()), '/', len(results))
# leave the rig up for the owner's eye check: a fresh shell with the tool running
box = open_window('AmigaShell', 560, 160)
ami.req(0x08, bytes([4]) + b'RAM:HappyCursor JUMP RAINBOW\r'); time.sleep(2)
say('eye check: AmigaShell window open, RAM:HappyCursor JUMP RAINBOW typed, rig %s left running' % RIGN)
