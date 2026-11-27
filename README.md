# Happy Cursor

Happy Cursor gives the stock AmigaShell a better cursor. It blinks, it can hop,
it can carry a scrolling copper rainbow, and you choose its shape and colour.
Text under the cursor stays readable: the cursor cell shows exactly two colours,
the cursor colour and the colour of the text.

It works in every console.device window: AmigaShell, CON: and RAW:.
It needs Kickstart 3.1 (V40) or newer and runs on a plain 68000. It needs no
third-party libraries. On RTG screens deeper than 8 bits it uses
cybergraphics.library when that is installed (Picasso96 and CyberGraphX both
provide it).

## Install

1. Copy `HappyCursor` to `C:` (or any directory in your path).
2. To start it at every boot, add this line to `S:User-Startup`:

       HappyCursor

   Put your own options on the same line, for example `HappyCursor JUMP RAINBOW`.

You can also start it from Workbench with a double-click. It then uses the
defaults.

## Usage

    HappyCursor [RATE=<ms>] [ON=<ms>] [OFF=<ms>]
                [PEN=<n>] [COLOR=#RRGGBB|<n>|NONE]
                [STYLE=BLOCK|LINE|UNDERLINE] [WIDTH=<px>]
                [RAINBOW] [NORAINBOW] [SPEED=<ticks>] [BARS=SCROLL|JUMP] [LEAD=<px>]
                [JUMP] [NOJUMP] [HEIGHT=<px>] [HOP=<ms>] [TYPING=JUMP|STILL]
                [QUIT]

The first run starts a background process and returns at once.

## Arguments

All times are in milliseconds and are rounded down to 20 ms steps. The program
counts real video frames, so the times hold when the machine is busy.

| Argument | What it does | Default | Example |
|---|---|---|---|
| `RATE=<ms>` | Sets ON and OFF to the same time. | 500 | `HappyCursor RATE=400` |
| `ON=<ms>` | How long the cursor is visible in each blink. | 500 | `HappyCursor ON=700` |
| `OFF=<ms>` | How long the cursor is hidden in each blink. | 500 | `HappyCursor OFF=300` |
| `PEN=<n>` | Palette index (0 to 255) for the cursor. Used first on planar screens. | none: the inverse of the background pen, like the stock cursor | `HappyCursor PEN=3` |
| `COLOR=#RRGGBB` | Cursor colour as red, green, blue. Used first on RTG screens. `$RRGGBB` and `0xRRGGBB` also work. | none | `HappyCursor COLOR=#FF8800` |
| `COLOR=<n>` | Same as `PEN=<n>`. | | `HappyCursor COLOR=2` |
| `COLOR=NONE` | Forget PEN and COLOR: back to the default colour. | | `HappyCursor COLOR=NONE` |
| `STYLE=BLOCK` | The cursor fills the whole character cell. | BLOCK | `HappyCursor STYLE=BLOCK` |
| `STYLE=LINE` | A vertical bar at the left of the cell. | | `HappyCursor STYLE=LINE` |
| `STYLE=UNDERLINE` | A bar at the bottom of the cell. | | `HappyCursor STYLE=UNDERLINE` |
| `WIDTH=<px>` | Bar size for LINE and UNDERLINE, in pixels. | 2 | `HappyCursor STYLE=LINE WIDTH=3` |
| `RAINBOW` | A copper rainbow scrolls through the cursor. Planar screens only. | off | `HappyCursor RAINBOW` |
| `NORAINBOW` | Switch the rainbow off. | | `HappyCursor NORAINBOW` |
| `SPEED=<ticks>` | Rainbow scroll step, in 1/50 second ticks. 1 is the fastest. | 1 | `HappyCursor RAINBOW SPEED=2` |
| `BARS=SCROLL` | The rainbow bars glide up and down through the cursor. | SCROLL | `HappyCursor RAINBOW BARS=SCROLL` |
| `BARS=JUMP` | The rainbow bars ride up and down with the hopping cursor. | | `HappyCursor RAINBOW JUMP BARS=JUMP` |
| `LEAD=<px>` | Rainbow fine tuning: how far left of the cursor the copper starts, in low resolution pixels. Change it only if the rainbow sits beside the cursor. | 11 | `HappyCursor LEAD=12` |
| `JUMP` | The cursor hops: up on an arc, with a small squash on landing. A hopping cursor does not blink. | off | `HappyCursor JUMP` |
| `NOJUMP` | Stop the hopping. | | `HappyCursor NOJUMP` |
| `HEIGHT=<px>` | How high the cursor hops, in pixels. | 16 | `HappyCursor JUMP HEIGHT=4` |
| `HOP=<ms>` | Time for one hop, take-off to take-off. At least 80. | 400 | `HappyCursor JUMP HOP=600` |
| `TYPING=JUMP` | The cursor keeps hopping while you type. | JUMP | `HappyCursor TYPING=JUMP` |
| `TYPING=STILL` | The cursor rests while you type or output arrives, and hops again after the last key. | | `HappyCursor TYPING=STILL` |
| `QUIT` | Stop the running copy and give every console its normal cursor back. | | `HappyCursor QUIT` |

Only the active window blinks and hops. Inactive windows show a steady cursor.
While you type or output arrives, the cursor stays on for one ON period, so it
does not blink away under your fingers.

### Rainbow and colour

PEN and COLOR turn RAINBOW off, both at first start and in the running copy,
because the rainbow sets the cursor colour itself. Give `RAINBOW` again to turn
it back on. `RAINBOW` in the same command as a colour wins:
`HappyCursor COLOR=#FF0000 RAINBOW` keeps the rainbow and stores red for later.

- Options that RAINBOW overrides: `PEN` and `COLOR`.
- Options that only matter with RAINBOW: `SPEED`, `BARS` and `LEAD`.
- Options that work together with RAINBOW: `STYLE`, `WIDTH`, `JUMP`, `HEIGHT`,
  `HOP` and `TYPING`. ON, OFF and RATE apply while the cursor does not hop.

## Planar and RTG screens

Happy Cursor picks the colour by the type of screen the window is on:

- Planar screens (OCS, ECS, AGA, 2 to 256 colours): `PEN` is used first. If you
  gave only `COLOR=#RRGGBB`, the nearest pen comes from `ObtainBestPen`.
- RTG screens (Picasso96, CyberGraphX): `COLOR=#RRGGBB` is used first, through
  `ObtainBestPen`. If you gave only `PEN`, that pen is used.
- With neither, the cursor uses the inverse of the background pen, the same
  colour as the stock cursor.

For a plain colour Happy Cursor never changes a palette register. A pen from
`ObtainBestPen` is shared, so the rest of the screen keeps its colours. The pen
is released when the window closes and on `QUIT`.

## Change the running copy

Run `HappyCursor` again with new options. The running copy gets them through
its public port `HappyCursor`. Only the options you give change:

    HappyCursor JUMP
    HappyCursor HEIGHT=6
    HappyCursor STYLE=UNDERLINE COLOR=#00FF00

## QUIT

    HappyCursor QUIT

This removes the copper list, releases any pen, takes out the console.device
patch and gives every console its own cursor back, where the program in it
wants one. If another program patched console.device after Happy Cursor, `QUIT`
waits and tries again every 5 seconds until that patch is gone, so it never
cuts the other patch out.

## How it works

Happy Cursor patches console.device `BeginIO` and `CloseDevice` with
`SetFunction`. It hides the console's own cursor and draws its own at the
console's cursor cell. It first copies the pixels under the cursor into a small
bitmap. It then draws the cell as inverse video: every background pixel takes
the cursor colour and every other pixel takes the background colour (or the
text colour, when the cursor colour is the background colour). Only its own
row is inverse: the part a hop lifts into the row above is solid cursor colour,
drawn over that row's text. To erase, it
puts the saved pixels back, so every pixel comes back exactly.

Before every console write the cursor is erased, so the console always draws
on clean pixels. Right after the write the cursor is drawn again inside the
patch, so a held or repeating key never leaves a frame without a cursor.

The patch also follows the program's own cursor requests (`CSI SP p`,
`CSI 0 SP p`, `ESC c`). A program that hides the cursor keeps it hidden.

RAINBOW draws the cursor in one pen and puts a user copper list on the screen
that changes that pen's colour register on every line of the rainbow band. An
exclusive pen is used when the screen has a free one. On a full 16-colour
screen the copper confines the colour to the cursor columns instead.

## Known limits

- Only console.device windows. Programs that draw their own cursor (editors on
  their own screen) are not changed. UP-Term's own console.device is refused.
- At most 32 console windows are tracked at a time.
- After a window resize the console redraws the window itself; Happy Cursor
  then skips one erase, so no stale cursor is left.
- RTG screens deeper than 8 bits need cybergraphics.library for readable text
  under the cursor. Without it the cursor is a solid block that hides the
  character under it.
- RAINBOW:
  - Native chipset screens only. On RTG the cursor stays plain and one message
    goes to the shell.
  - Colours are 12-bit on OCS and ECS, 24-bit on AGA with an exclusive pen, and
    12-bit with a shared pen.
  - With a shared pen (16-colour screen, no free pen), pixels in that pen near
    the cursor on the band lines show the rainbow too.
  - With an exclusive pen, programs that draw with fixed pen numbers can show
    the rainbow on the band lines.
  - LEAD is measured on FS-UAE. On real hardware the rainbow can sit one copper
    step off; correct it with `LEAD=<px>`.
  - One rainbow cursor at a time: the active window's.

## Build

Needs vbcc (`vc`, `vlink`) and the NDK 3.2 headers. Paths are in the Makefile.

    make
