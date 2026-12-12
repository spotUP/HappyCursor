# How Happy Cursor works

## Overview

Happy Cursor is one small program with no startup code and no C library. The first run creates a background process (named `HappyCursor`, priority 1) and registers a public message port with the same name. Later runs find that port and write their options into the running copy's settings; the background process picks the new settings up on its next video frame. The ROM's console.device must be the one in use: the program checks that console.device lives in Kickstart and refuses UP-Term's own.

## The console.device hook

Happy Cursor patches two console.device functions with `SetFunction`: `BeginIO` and `CloseDevice`.

- The `BeginIO` patch sees every console write. It follows the program's own cursor requests (`CSI SP p`, `CSI 0 SP p`, `ESC c`) with a small escape parser, so a program that hides the cursor keeps it hidden.
- The `CloseDevice` patch drops its record of a console unit when the window closes, and releases the pen.
- Consoles that were open before the patch went in are found by asking the live CON handler processes for their console, so a shell opened earlier also gets the cursor.
- A second device named console.device can exist; the program patches the one a real console window uses, found this way, and falls back to the one it opened itself.
- At most 32 console units are tracked.
- The program hides the console's own cursor and draws its own at the console's cursor cell.

On `QUIT` the patches are removed only if they are still the top of the chain. If another program patched console.device later, Happy Cursor retries every 5 seconds, so it never cuts the other patch out.

## Timing

The main loop runs once per video frame (`WaitTOF`) and counts the frames that really passed, so blink and hop times hold when the machine is busy. Times are therefore in 20 ms steps (50 Hz). Each frame it reads the current settings, advances the blink and hop phase, scrolls the rainbow, and for each tracked console decides whether to draw or erase. Only the active window blinks and hops; inactive windows keep a steady cursor.

## Drawing the cursor

The cursor is always drawn as two colours, the cursor colour and the text colour, so text stays readable.

1. The pixels under the cursor cell are first copied into a small bitmap.
2. The cell is drawn as inverse video: every background pixel takes the cursor colour; every other pixel takes the background colour (or the text colour, when the cursor colour is the background colour).
3. To erase, the saved pixels are put back, so every pixel returns exactly.

Before every console write the cursor is erased, so the console always draws on clean pixels. Right after the write the cursor is drawn again inside the patch, so a held or repeating key never leaves a frame without a cursor. After a window resize the console redraws the window itself; Happy Cursor skips one erase then, so no stale cursor is left.

A hop lifts the cursor up on an arc with a small squash on landing. The part lifted into the row above is solid cursor colour, drawn over that row's text; only the cursor's own row is inverse.

### Planar and RTG screens

- Planar screens: the pixels are read and written through graphics.library as pens. The cursor pen is `PEN` if given; otherwise `COLOR=#RRGGBB` through `ObtainBestPen`; otherwise the inverse of the background pen. No palette register is changed for a plain colour. The shared pen from `ObtainBestPen` is released when the window closes and on `QUIT`.
- RTG screens (deeper than 8 bits): `COLOR=#RRGGBB` is used first and drawn as RGB, without a pen; with only `PEN`, that pen. Pixels are read and written through cybergraphics.library, which is opened if installed (version 40). Without it the cursor is a solid block that hides the character under it.

## The copper rainbow

RAINBOW draws the cursor in one pen and installs a user copper list on the screen that changes that pen's colour register on each line of a band of rows behind the cursor. The colours come from a 192-position colour wheel (six ramps of 32).

- The pen: an exclusive pen (`ObtainPen`) when the screen has a free one. On a full 16-colour screen the screen's own pen is used and the copper confines the colour to the cursor columns instead. On RTG screens, or when no pen can be had, there is no rainbow and one message goes to the shell.
- Colour depth: 24-bit on AGA with an exclusive pen, 12-bit on OCS and ECS, and 12-bit with a shared pen. AGA is detected from the chipset revision bits.
- Horizontal position: the copper waits for a position measured from the screen's display window left edge (DIWSTRT) and its own BPLCON3 setting, minus `LEAD` low resolution pixels, rounded up to the copper's 4-pixel wait grid, so the colour change starts on the cursor and never on pixels to its left. `LEAD` is a measured default (4, on FS-UAE AGA 640x256 and 640x512 interlaced); real hardware can be one copper step off.
- Motion: with `BARS=SCROLL` the band ping-pongs over its height with a cosine ease (128 steps up and down); with `BARS=JUMP` the colour wheel advances 4 positions per step, a full turn in 48 steps, and the bars follow the hop. `SPEED` sets how many frames each step takes.
- Only the active window's cursor carries the rainbow. The copper list is rebuilt when the cursor moves; inside the console patch it is not rebuilt (small caller stacks) and one rebuild is owed to the next frame.
- `RAINBOW` is removed by `NORAINBOW`, by a colour option, and on `QUIT`.

## The cursor-report API

The public port also takes messages (header `include/happycursor.h`). Once per video frame the background process first drops API windows that closed without `HC_GONE` (it walks Intuition's screen and window lists under `LockIBase`), then empties the port. Every message is checked before use: length, magic, version, type, a window that is really open, and a cell inside the window of 1 to 128 pixels a side; a bad one is replied with an error code and nothing is drawn. ARexx messages are told apart by their `REXX` node name, parsed by `hcmsg.h` (shared with the host test `test/hcmsg_test.c`) and answered with result 0 or 10. An API window is a record like a console's, keyed by its window instead of its console unit, so the same draw, blink, hop and rainbow code runs; only the cell comes from the message instead of the ConUnit. `HC_SHOW` stores the cell and the frame loop draws it; `HC_HIDE` erases before the reply. Because an ARexx client cannot wait for a hide, an API cell is read back before it is erased: if the program drew there since (the pens differ from what Happy Cursor drew), the saved pixels are not put back.

## KingCON and string gadgets

- KingCON: its devices (`KCON:`) are found in the DOS list by name when HappyCursor starts, so windows open before the start get the cursor; others are found at their first write, like any console. ViNCEd and other handlers are not asked (untested).
- String gadgets (`GADGETS=ON`, default): each frame the active window is checked for a selected string gadget. If there is one, it becomes an API-style record (the same draw, blink, hop and rainbow code), the cell comes from the gadget's text position, and Intuition's own cursor is repainted away. A hop is clipped to the gadget box, so in a short box the cursor disappears at the top of the hop. A window whose program reports its own cursor through the API keeps that one.
- Guessed editors (`EDITORS=ON`, default off): graphics.library's RectFill and BltBitMapRastPort are patched to record one-cell pen fills into the active window. CygnusEd's cursor steps (fill pairs in the same millisecond) and the cursor that MUI TextEditor fills straight into its window or BetterString blits from an offscreen bitmap are taken as the cursor cell, which then becomes an API-style record like a string gadget. It is a guess and can be wrong, so it is off by default; `EDITORS=OFF` or `EXCLUDE` drops it, and a program that reports through the port is never guessed.
- Clients: `rexx/HappyCED.rexx` (CygnusEd, checked on 4.20) and `rexx/HappyGoldED.rexx` (GoldED, not checked on a rig) poll the editor's cursor position and send `CELL`; the DOpus 5 lister edit field uses the binary messages (link not yet checked on a rig). CygnusEd keeps drawing its own cursor; on screens deeper than 8 bit it is kept covered, on planar screens a ghost can remain. RAINBOW works in all of these only on chipset screens.

## Starting and stopping

Started from a shell, the program creates its background process with its own segment list (16 KB stack) and returns. Started from Workbench it takes the startup message, starts the same process if none is running, and replies. `QUIT` signals the background process with Ctrl-C; it erases its cursors, gives every console its own cursor back, removes the copper list, releases pens, unpatches console.device, waits for patches in progress to finish, and exits.
