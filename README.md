# Blink Mofo Blink

A blinking cursor for the stock AmigaShell (console.device CON: windows).
Kickstart 3.1+ (V40), plain 68000, no third-party libraries. One small binary: `BlinkMofoBlink`.

## Usage

    BlinkMofoBlink [RATE=<ms>] [ON=<ms>] [OFF=<ms>] [COLOR=<pen>|#RRGGBB|NONE]
                   [STYLE=BLOCK|LINE|UNDERLINE] [WIDTH=<px>]
                   [RAINBOW] [NORAINBOW] [SPEED=<ticks>]
                   [JUMP] [NOJUMP] [HEIGHT=<px>] [HOP=<ms>] [LEAD=<px>]
                   [BARS=SCROLL|JUMP] [TYPING=JUMP|STILL] [QUIT]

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
| `SPEED=<ticks>` | Rainbow scroll step, in 1/50 s ticks (1 = fastest). | 1 |
| `BARS=SCROLL\|JUMP` | RAINBOW copper bars. `SCROLL`: the bars glide up and down through the cursor in a smooth eased ping-pong loop. `JUMP`: the bars ride up and down with the hopping cursor while their colours roll on. | `SCROLL` |
| `JUMP` | The cursor hops like a happy little cursor: up on an arc, a small squash on landing. A hopping cursor does not blink. | off |
| `NOJUMP` | Stop the hopping. | |
| `TYPING=JUMP\|STILL` | `JUMP`: the cursor keeps hopping while you type. `STILL`: it rests on the ground while you type or output arrives, and hops again on the next frame after the last key. | `JUMP` |
| `HEIGHT=<px>` | How high it hops. With RAINBOW the rainbow is this much taller than the cell. | 16 |
| `HOP=<ms>` | Time for one hop, take-off to take-off (at least 80). | 400 |
| `LEAD=<px>` | RAINBOW fine tuning: how far left of the cursor the copper starts, in low resolution pixels. Change it only if the rainbow sits beside the cursor. | 11 |
| `QUIT` | Stop the running copy. | |

Times are rounded down to 20 ms steps. The program runs one step per video
frame (50 per second on PAL) and counts real frames, so the times hold when the
machine is busy. Only the active window blinks; inactive
windows show a steady cursor. With JUMP the cursor stays drawn and only hops. While you type or output arrives, the cursor
stays on for one ON period, so it does not flicker during typing.

Examples:

    BlinkMofoBlink RATE=400
    BlinkMofoBlink STYLE=UNDERLINE WIDTH=2 COLOR=#FF8800
    BlinkMofoBlink ON=700 OFF=300
    BlinkMofoBlink RAINBOW SPEED=2
    BlinkMofoBlink JUMP HEIGHT=4 HOP=600 RAINBOW
    BlinkMofoBlink QUIT

## How it works, and why this approach

The program patches console.device `BeginIO` and `CloseDevice` with
`SetFunction`. It hides the console's own cursor (`CSI 0 SP p`, sent only
between escape sequences) and draws its own cursor at the console's cursor
cell. First it copies the pixels under the cursor into a small bitmap
(`ClipBlit`), then fills the cursor solid in its pen (`RectFill`, `JAM1`), or
inverts it (`COMPLEMENT`) when no COLOR is set. Erasing blits the saved pixels
back, so every pixel comes back exactly. A solid fill keeps one colour over
text too; the earlier masked XOR fill turned text pixels a third colour when a
hopping cursor crossed the line above.

Why self-drawn instead of patching the console's internal cursor routine:
that routine is not a public vector and differs between console.device
versions, so a patch there breaks on some Kickstarts. Saving and restoring uses
only public calls. The program erases its cursor inside the
`BeginIO` patch, before every console write, under one semaphore. The console
therefore always draws on clean pixels, and typed text or output is never
corrupted.

The patch also follows the program's own cursor requests (`CSI SP p`,
`CSI 0 SP p`, `ESC c`). A program that hides the cursor keeps it hidden. On
`QUIT` the console cursor comes back wherever the program wants one.

RAINBOW: the program draws the cursor in one pen and a user copper list
(`UCopIns` on the screen's ViewPort) changes that pen's `COLORxx` register on
every scanline of the rainbow band. The band is the whole travel of the cursor:
the character cell plus HEIGHT lines above it with JUMP (24 lines with the
defaults), the cell alone without JUMP. One full turn of the colour wheel runs
from the top of the band to the bottom. On every SPEED step the list is rebuilt
with the colours shifted (4 of 192 wheel positions) and installed with
`RethinkDisplay`. When the cursor or the window moves, the list moves with it.

The pen: an exclusive pen (`ObtainPen`, highest free of pens 1-31) if the
screen has a free one. Then nothing else uses the pen, each line gets one
`CWAIT` and the colour holds for the whole line; on AGA (`GFXB_AA_ALICE`) it is
24-bit (high nibbles with `BPLCON3` LOCT=0, low nibbles with LOCT=1). A full
16-colour screen has no free pen; there the cursor uses the screen's own pen
(15 XOR background), which the backdrop or other windows can use too. In that
case the copper confines the colour to the cursor columns: each line waits for
the beam just left of the cursor (LEAD), sets the rainbow colour and with the
next instruction writes the stock colour back. A copper instruction takes 8 low
resolution pixels (2 hires text cells), so the rainbow window is 2 cells wide
and the colour is 12-bit (a 24-bit pair would end after the cursor). On AGA the
low nibbles of the stock colour follow 3 instructions later.

JUMP: on every 20 ms step the cursor rectangle is lifted by a parabolic arc
(3/4 of the hop in the air) and, just after landing, drawn a quarter flatter and
one pixel wider on each side. A moved cursor is erased (its saved pixels put back)
and drawn again, so drawing above the cell is as reversible as drawing in it, and
it is still erased before every console write. It works with every STYLE and with RAINBOW: with BARS=SCROLL the
bars glide up and down the band in an eased ping-pong loop (cosine easing, one
step per SPEED ticks, 128 steps per round trip); with BARS=JUMP they ride up
with the cursor on every hop. A hopping cursor does not blink: ON, OFF and RATE apply only
without JUMP. It keeps hopping while you type; TYPING=STILL keeps it on the
ground while you type. Inactive windows do not hop.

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
  - Colours are 12-bit on OCS/ECS, 24-bit on AGA with an exclusive pen, 12-bit
    with the shared pen.
  - Shared pen (16-colour screen with no free pen): pixels in that pen within
    about 2 text cells left and 1 right of the cursor on the band lines show the
    rainbow too. On AGA, pixels in that pen up to about 5 cells right of the
    cursor show the stock colour rounded to 12 bits. The landing squash can
    put its 1 pixel widening outside the rainbow window.
  - LEAD is measured on FS-UAE. On real hardware or other emulators the
    rainbow can sit one copper step off; correct it with `LEAD=<px>`.
  - Exclusive pen: programs that draw with fixed pen numbers can still show
    the rainbow on the band lines.
  - One rainbow cursor at a time: the active window. Other windows show a plain
    cursor.
  - The copper list is removed and the pen released on `QUIT`, on `NORAINBOW`
    and when the console window closes.

## Build

Needs vbcc (`vc`, `vlink`) and the NDK 3.2 headers. Paths are in the Makefile.

    make
