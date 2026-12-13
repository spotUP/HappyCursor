# Changelog

## Unreleased

- `RAINBOW` works on RTG screens deeper than 8 bits with cybergraphics.library: the cursor's cell is painted row by row in the chipset rainbow's colours and repainted on every scroll step. 8-bit RTG stays plain. Not yet checked on a real RTG screen.

## v1.4 - 2026-12-12

- `RAINBOW` shares the screen's copper list with Super Type and UP-Term. Before, only one program at a time could colour a screen. All of them must use the same version of the shared list (7); with another version running, the rainbow stays off instead of disturbing the other program.
- The rainbow pauses while Super Type shows a picture on the same screen, so the picture keeps its colours.
- `COLOR=#RRGGBB` is drawn in exactly that colour on RTG screens deeper than 8 bits, without a palette pen. Not yet checked on a real RTG screen.
- HappyCursorPrefs: the colour swatches go through the same shared copper list.
- API: `HC_HIDE` can name its cell, so a program with several panes no longer hides the cursor of another pane.
- The background process runs at priority 0 (was 1).

## v1.3 - 2026-12-05

- Smaller: the HappyCursor file is 44832 bytes (was 47644) and the running copy uses about 9.6 KB less memory on planar screens (about 3.4 KB less on RTG). The 6 KB tile buffer used on RTG screens is now allocated only when cybergraphics.library opens; if that allocation fails, HappyCursor runs as on a planar screen.
- Smaller prefs app: HappyCursorPrefs is 25548 bytes (was 32272).
- No change in behaviour.

## v1.2 - 2026-12-05

- `EDITORS=ON|OFF` (default OFF): switch for a guessed cursor in closed-source editors: CygnusEd without `HappyCED.rexx`, and MUI BetterString and TextEditor gadgets (the cursor is guessed from the editor's own one-cell fills and blits). It is a best-effort guess that can be wrong, so it is off by default; `EDITORS=OFF` or `EXCLUDE` drops a guessed cursor. It is parsed, kept and forwarded by a rerun to the running copy (an older copy is left unchanged with a warning, return code 5). The prefs app keeps an `EDITORS` word it finds in the prefs file.
- Fix: with `EDITORS=ON`, clicking from a MUI TextEditor gadget into a BetterString gadget now shows the guessed cursor in the BetterString gadget. Before, the TextEditor repainting its own cursor cell in the same frame made HappyCursor drop the guess.

## v1.1 - 2026-12-04

- `ENV:HappyCursor.prefs` is read only at the first start. A rerun changes the options typed and nothing else (before, every rerun put the whole prefs line into the running copy first). Save and Use in HappyCursorPrefs hand their line to the running copy themselves.
- `EXCLUDE`: a list entry with a path (`C:More`) matches by its file name; a Shell back at its prompt is no longer taken for the last command it ran; a new console of an excluded program no longer shows the cursor for its first frames.
- HappyCursorPrefs: `COLOR=0xRRGGBB` in the prefs line is read as a colour, not as pen 0; Use and Save no longer leave a file handle open.
- `EXCLUDE=<program>,...`: programs that never get the cursor, matched by the command or task name that owns the window (console windows, string gadgets, API clients); `EXCLUDE=` clears the list. A rerun forwards it to the running copy.
- `API=ON|OFF`: switch for programs that ask through the port (CygnusEd and GoldED scripts, DOpus); off refuses `HC_SHOW` with the new error `HCERR_OFF` (ARexx return code 10).
- HappyCursorPrefs: the tabs sit on their page and the window fits a 640x512 screen (487 rows on the rig, before 600 with an empty band below the pages). Rainbow, jump and typing moved from the Cursor page to a new Effects page; the part presets stand in two columns.
- HappyCursorPrefs: new Programs page with the String Gadgets (`GADGETS`) and Editors (`API`) switches and an editable list for `EXCLUDE`. Its defaults now match HappyCursor's (`TYPING=STILL`), and it no longer reads `GADGETS` as the gradient.
- `TYPING=STILL` is now the default: a hopping cursor rests while you type and hops again 600 ms after the last key. `TYPING=JUMP` keeps the old behaviour.
- String gadgets: the cursor in the active Intuition string gadget (old style, GadTools, requesters, BOOPSI strgclass) gets the HappyCursor style and effects, hop clipped to the gadget box. On by default; `GADGETS=OFF` turns it off, a rerun forwards it to the running copy. A running copy older than this option is left unchanged (warning, return code 5) instead of being written past its port. Not yet tested on a real Kickstart.
- Cursor-report API: programs that draw their own cursor send its window and cell to the `HappyCursor` port (`HC_SHOW`, `HC_HIDE`, `HC_GONE`; public header `include/happycursor.h`, version 1) and get the same effect as console windows. Every message is validated; bad ones are refused with an error code.
- The port takes ARexx commands too (`SHOW`, `CELL`, `HIDE`, `GONE`); clients `rexx/HappyCED.rexx` (CygnusEd) and `rexx/HappyGoldED.rexx` (GoldED), editor commands unverified.
- An editor that keeps its own cursor under ours (CygnusEd): on screens deeper than 8 bit that cursor no longer leaves ghosts and no longer shows while ours is in the off phase of its blink. Ours now follows that cursor in the same call the editor draws it, so the editor's cursor no longer shows while the cursor moves or keys repeat.
- Every cursor mode (JUMP, STYLE=LINE and UNDERLINE, blink, RAINBOW where the screen allows it) now works the same in API windows (CygnusEd, GoldED, DOpus) and string gadgets as in the shell. On screens deeper than 8 bit an editor's own cursor stays covered while ours hops or is thinner than the cell, and a hopping cursor is moved in place, with no erase between frames.
- KingCON windows (`KCON:`) get the cursor, also those already open when HappyCursor starts.
- Docs: README, USAGE and HOW-IT-WORKS list which programs get the cursor and the limits (RAINBOW on chipset screens only, hop clipped in short string gadget boxes, CygnusEd ghost on chipset screens); GoldED is not checked on a rig.
- `make test` also runs the host test of the API checks and ARexx parser.
- RAINBOW on a screen with no free pen: the colour no longer spills onto pixels left of the cursor (the copper wait now rounds up to its 4-pixel grid).
- HappyCursorPrefs: colour swatches show the copper colours on planar screens, the Gradient page lists the named gradients in a dropdown, and the window fits its pages with the tabs seated on them.
- RAINBOW on interlaced screens: the copper colour starts on the cursor's own row and pixel (copper waits use screen rows, colour lead is 4 low resolution pixels).
- Fast typing in an editor that runs at HappyCursor's own priority (CygnusEd): the cursor no longer drops out for single frames while keys come in.
- Cursor on a cell whose background is not pen 0 (a marked block in CygnusEd): drawn on the cell's own background, no longer as a solid block in pen 0.

## v1.0 - 2026-11-27

First release.

- Blinking, hopping cursor for the stock AmigaShell in every console.device window (AmigaShell, CON:, RAW:), with blink times `RATE`, `ON`, `OFF`, shapes `STYLE` and `WIDTH`, and hop settings `JUMP`, `NOJUMP`, `HEIGHT`, `HOP`.
- Cursor drawn in two pens, so text under the cursor stays readable; `PEN` option and redraw after console writes.
- Text stays readable under the cursor on deep RTG screens (through cybergraphics.library when present).
- Copper rainbow through the cursor (`RAINBOW`, `NORAINBOW`, `SPEED`, `BARS`, `LEAD`); takes a free pen from the screen and follows the console's character position; confined to the cursor.
- Hop's lifted part drawn solid over the row above; a hopping cursor does not blink; `TYPING=JUMP|STILL`.
- Changing the running copy through the public port `HappyCursor`; `QUIT` restores the normal cursor.
- Patches the console.device a real window uses, refuses a console.device that is not the ROM's and UP-Term's own, and asks only CON handler processes for their console.
- Renamed from BlinkMofoBlink to Happy Cursor; build with vbcc and NDK 3.2 headers.
