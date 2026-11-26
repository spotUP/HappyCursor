# Blink Mofo Blink

A blinking cursor for the stock AmigaShell (console.device CON: windows).
Kickstart 3.1+ (V40), plain 68000, no third-party libraries. One small binary: `BlinkMofoBlink`.

## Usage

    BlinkMofoBlink [RATE=<ms>] [ON=<ms>] [OFF=<ms>] [COLOR=<pen>|#RRGGBB|NONE]
                   [STYLE=BLOCK|LINE|UNDERLINE] [WIDTH=<px>]
                   [RAINBOW] [NORAINBOW] [SPEED=<ticks>]
                   [JUMP] [NOJUMP] [HEIGHT=<px>] [HOP=<ms>] [QUIT]

The first run starts a background process and returns. Running it again with
arguments changes the running copy (through its public port `BlinkMofoBlink`);
only the options you give change. `QUIT` stops it and gives every console its
normal cursor back. It can also be started from Workbench (defaults only).

| Option | Meaning | Default |
|---|---|---|
| `RATE=<ms>` | Sets ON and OFF to the same time (symmetric blink). | 500 |
| `ON=<ms>` | Time the cursor is visible in each blink. | 500 |
| `OFF=<ms>` | Time the cursor is hidden in each blink. | 500 |
| `COLOR=<pen>` | Draw the cursor in that pen number (0-255). | complement |
| `COLOR=#RRGGBB` | Use the screen pen nearest to that colour (`$RRGGBB` and `0xRRGGBB` also work). | |
| `COLOR=NONE` | Back to complement (invert all bitplanes, like the stock cursor). | |
| `STYLE=BLOCK` | Full character cell. | BLOCK |
| `STYLE=LINE` | Vertical bar at the left of the cell, WIDTH pixels wide. | |
| `STYLE=UNDERLINE` | Bar at the bottom of the cell, WIDTH pixels high. | |
| `WIDTH=<px>` | Bar size for LINE and UNDERLINE. | 2 |
| `RAINBOW` | Scroll a copper rainbow through the cursor (native chipset only). | off |
| `NORAINBOW` | Switch the rainbow off again. | |
| `SPEED=<ticks>` | Rainbow scroll step, in 1/50 s ticks (1 = fastest). | 2 |
| `JUMP` | The cursor hops like a happy little cursor: up on an arc, a small squash on landing. | off |
| `NOJUMP` | Stop the hopping. | |
| `HEIGHT=<px>` | How high it hops. | 4 |
| `HOP=<ms>` | Time for one hop, take-off to take-off (at least 80). | 600 |
| `QUIT` | Stop the running copy. | |

Times are rounded down to 20 ms steps. Only the active window blinks; inactive
windows show a steady cursor. While you type or output arrives, the cursor
stays on for one ON period, so it does not flicker during typing.

Examples:

    BlinkMofoBlink RATE=400
    BlinkMofoBlink STYLE=UNDERLINE WIDTH=2 COLOR=#FF8800
    BlinkMofoBlink ON=700 OFF=300
    BlinkMofoBlink RAINBOW SPEED=1
    BlinkMofoBlink JUMP HEIGHT=5 HOP=500 RAINBOW
    BlinkMofoBlink QUIT

## How it works, and why this approach

The program patches console.device `BeginIO` and `CloseDevice` with
`SetFunction`. It hides the console's own cursor (`CSI 0 SP p`, sent only
between escape sequences) and draws its own cursor with `RectFill` in
`COMPLEMENT` mode at the console's cursor cell (`cu_XCCP`/`cu_YCCP` in the
ConUnit). The write mask is "cell background pen XOR wanted pen", so the
background of the cell becomes the wanted colour and the glyph stays readable.

Why self-drawn XOR instead of patching the console's internal cursor routine:
that routine is not a public vector and differs between console.device
versions, so a patch there breaks on some Kickstarts. The XOR approach uses only
public calls. It is also exactly reversible: drawing the same rectangle with the
same mask twice restores every pixel. The program erases its cursor inside the
`BeginIO` patch, before every console write, under one semaphore. The console
therefore always draws on clean pixels, and typed text or output is never
corrupted.

The patch also follows the program's own cursor requests (`CSI SP p`,
`CSI 0 SP p`, `ESC c`). A program that hides the cursor keeps it hidden. On
`QUIT` the console cursor comes back wherever the program wants one.

RAINBOW: the program takes one exclusive pen (`ObtainPen`, highest free of pens
1-31) on the window's screen and draws the cursor in that pen. A user copper
list (`UCopIns` on the screen's ViewPort) has one `CWAIT` per scanline of the
cursor cell and a `CMOVE` of a rainbow colour into that pen's `COLORxx`
register. On every SPEED step the list is rebuilt with the colours shifted and
installed with `RethinkDisplay`. When the cursor row or window moves, the waits
move with it. On AGA (`GfxBase->ChipRevBits0` has `GFXB_AA_ALICE`) each line gets a
24-bit colour: the high nibbles with `BPLCON3` LOCT=0, then the low nibbles with
LOCT=1; the screen's other `BPLCON3` bits are kept and the register is restored
after the last line. The wheel has 192 positions; the scroll moves 2 per step on
AGA and 6 on OCS/ECS (12-bit), so the AGA rainbow scrolls 3 times smoother.

JUMP: on every 40 ms step the cursor rectangle is lifted by a parabolic arc
(3/4 of the hop in the air) and, just after landing, drawn a quarter flatter and
one pixel wider on each side. A moved cursor is erased (the same COMPLEMENT fill)
and drawn again, so drawing above the cell is as reversible as drawing in it, and
it is still erased before every console write. It works with every STYLE, with
the blink (it hops while visible) and with RAINBOW (the copper waits follow the
drawn position). While you type it stays on the ground; inactive windows do not
hop.

## Limits

- Only console.device windows (CON:, RAW:, AmigaShell). Programs that draw their
  own cursor (editors with their own screen) are not changed.
- Window resize: the console redraws the window itself; the program then skips
  its erase, so a resize never leaves a stale cursor.
- At most 32 console windows are tracked at a time.
- If another program patches console.device after this one, `QUIT` waits (and
  retries every 5 s) until that patch is gone, so it never cuts the other patch.
- RAINBOW:
  - Native chipset screens only (OCS/ECS/AGA planar). On RTG (Picasso96,
    CyberGraphX) the cursor falls back to a plain blink and the program writes
    one message to the shell.
  - Colours are 12-bit on OCS/ECS, 24-bit on AGA.
  - The rainbow pen must not be used anywhere else on those scanlines. The pen
    is taken exclusively, so normal programs do not get it, but programs that
    draw with fixed pen numbers can still show the rainbow there.
  - One rainbow cursor at a time: the active window. Other windows show a plain
    cursor.
  - The copper list is removed and the pen released on `QUIT`, on `NORAINBOW`
    and when the console window closes.

## Build

Needs vbcc (`vc`, `vlink`) and the NDK 3.2 headers. Paths are in the Makefile.

    make
