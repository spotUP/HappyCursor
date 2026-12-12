# Happy Cursor usage reference

    HappyCursor [RATE=<ms>] [ON=<ms>] [OFF=<ms>] [PEN=<n>] [COLOR=#RRGGBB|<n>|NONE]
                [STYLE=BLOCK|LINE|UNDERLINE] [WIDTH=<px>] [RAINBOW] [NORAINBOW]
                [SPEED=<ticks>] [BARS=SCROLL|JUMP] [LEAD=<px>] [JUMP] [NOJUMP]
                [HEIGHT=<px>] [HOP=<ms>] [TYPING=JUMP|STILL] [GADGETS=ON|OFF] [EDITORS=ON|OFF]
                [API=ON|OFF] [EXCLUDE=<program>,...] [GRADIENT=<stops>|NONE] [QUIET] [QUIT]

The first run starts a background process named `HappyCursor` and returns at once. A later run does not start a second copy: it sends its options to the running copy (it prints `HappyCursor: running copy updated`). Only the options you give change; everything else keeps its value, and `ENV:HappyCursor.prefs` is not read again. Starting from Workbench takes no options and uses the defaults.

Times are in milliseconds and are rounded down to 20 ms steps (one video frame at 50 Hz); anything below 20 becomes 20. The program counts real video frames, so times hold when the machine is busy.

## Option reference

Types: `/K/N` is a keyword with a number, `/K` a keyword with text, `/S` a switch (no value).

| Keyword | Type | Default | Valid values | Example |
|---|---|---|---|---|
| `RATE` | number, ms | 500 | any number; sets ON and OFF to the same value | `HappyCursor RATE=400` |
| `ON` | number, ms | 500 | any number; visible time of a blink | `HappyCursor ON=700` |
| `OFF` | number, ms | 500 | any number; hidden time of a blink | `HappyCursor OFF=300` |
| `PEN` | number | none (inverse of the background pen) | 0 to 255; other values give an error | `HappyCursor PEN=3` |
| `COLOR` | text | none | `#RRGGBB`, `$RRGGBB`, `0xRRGGBB`, a pen number (same as PEN), or `NONE` | `HappyCursor COLOR=#FF8800` |
| `STYLE` | text | BLOCK | `BLOCK`, `LINE`, `UNDERLINE` (only the first letter is read, any case) | `HappyCursor STYLE=UNDERLINE` |
| `WIDTH` | number, px | 2 | above 0 (0 is ignored); bar size for LINE and UNDERLINE | `HappyCursor STYLE=LINE WIDTH=3` |
| `RAINBOW` | switch | off | present or absent | `HappyCursor RAINBOW` |
| `NORAINBOW` | switch | | present or absent; turns the rainbow off | `HappyCursor NORAINBOW` |
| `SPEED` | number, ticks | 1 | above 0 (0 is ignored); one tick is 1/50 second, 1 is fastest | `HappyCursor RAINBOW SPEED=2` |
| `BARS` | text | SCROLL | `SCROLL` or `JUMP` (first letter, any case) | `HappyCursor RAINBOW JUMP BARS=JUMP` |
| `LEAD` | number, px | 4 | any number; low resolution pixels the copper starts left of the cursor | `HappyCursor LEAD=5` |
| `JUMP` | switch | off | present or absent; hopping cursor, which does not blink | `HappyCursor JUMP` |
| `NOJUMP` | switch | | present or absent; stops hopping | `HappyCursor NOJUMP` |
| `HEIGHT` | number, px | 16 | 0 or more; hop height | `HappyCursor JUMP HEIGHT=4` |
| `HOP` | number, ms | 400 | at least 80 (smaller values are raised to 80); time of one hop | `HappyCursor JUMP HOP=600` |
| `TYPING` | text | STILL | `JUMP` or `STILL` (first letter, any case) | `HappyCursor TYPING=STILL` |
| `GADGETS` | text | ON | `ON` or `OFF` (any case) | `HappyCursor GADGETS=OFF` |
| `GRADIENT` | text | NONE | the rainbow colours: stops `<percent>:<RRGGBB>` with commas between, or `NONE` for the built-in rainbow | `HappyCursor RAINBOW GRADIENT=0:FF0000,50:0000FF` |
| `API` | text | ON | `ON` or `OFF` (any case) | `HappyCursor API=OFF` |
| `EXCLUDE` | text | none | program names with commas between, at most 127 characters in all; no value clears the list | `HappyCursor EXCLUDE=More,"Shell Process"` |
| `EDITORS` | text | OFF | `ON` or `OFF` (any case); experimental: guess the cursor in closed-source editors (CygnusEd without `HappyCED.rexx`, MUI BetterString and TextEditor gadgets) and draw ours there | `HappyCursor EDITORS=ON` |
| `QUIET` | switch | off | present or absent; this run and the running copy print nothing, return codes stay | `HappyCursor QUIET` |
| `QUIT` | switch | | present or absent; stops the running copy | `HappyCursor QUIT` |

If both a switch and its opposite are given, the opposite (`NORAINBOW`, `NOJUMP`) wins.

### Details

- `ON` and `OFF`: while the cursor is in the active window, it stays on for one ON period after you type or output arrives, so it does not blink away under your fingers. Inactive windows show a steady cursor. A hopping cursor does not blink.
- `PEN` and `COLOR`: see "Colour and rainbow" below. `COLOR=NONE` clears both PEN and COLOR. Giving any colour option replaces the whole stored colour setting: `COLOR=#FF0000` after `PEN=3` forgets the pen.
- `STYLE=BLOCK` fills the character cell, `LINE` is a vertical bar at the left of the cell, `UNDERLINE` a bar at the bottom.
- `JUMP`: the cursor hops up on an arc with a small squash on landing.
- `GADGETS=ON`: the cursor in the active window's active string gadget (also in requesters, GadTools and BOOPSI strgclass gadgets) gets the same style and effect. A hop stays inside the gadget box. A window whose program reports its own cursor through the API keeps that cursor. `GADGETS=OFF` leaves string gadgets to Intuition.
- `EDITORS=ON`: a best-effort guess, from the editor's own one-cell drawing, of where the cursor is in editors that do not report it: CygnusEd without `HappyCED.rexx`, and MUI BetterString and TextEditor gadgets. The guess can be wrong (a stray cursor or none), so it is off by default. `EDITORS=OFF` or an `EXCLUDE` entry drops a guessed cursor at once; `API=OFF` does not. A program that reports its own cursor (the ARexx scripts, DOpus) is never guessed.
- `API=OFF`: programs that report their own cursor through the port (the ARexx scripts for CygnusEd and GoldED, DOpus) are refused and their cursors are handed back. An ARexx script that gets the refusal (return code 10) ends; start it again after `API=ON`.
- `EXCLUDE`: the programs in the list never get the cursor; their windows keep the stock one. Each run replaces the whole list. Names are compared without case and without a path, and a name with a space needs quotes around the list: `EXCLUDE="Shell Process,More"`. Which name counts:
  - Console windows (Shell, CON:, RAW:, KingCON): the command the shell of that window is running (`More`, `Ed`), or the name of its process. A shell waiting at its prompt runs no command; it has the process name `Shell Process` (the boot shell: `Initial CLI`). The `Status` command lists the commands. A command started with `Run` from that window counts for the window too.
  - String gadgets and programs that ask through the port: the name of the task that owns the window (for a Workbench program its name as started, for a shell program its command name). The ARexx scripts are matched by their editor's window, so `EXCLUDE=CygnusEd` works and the script's own name does not.
  - A change is picked up within a fifth of a second, also for windows that are already open.
- `QUIET`: this run prints nothing, and the running copy writes no warning to the shell either (each run tells the running copy whether it may warn). Return codes stay.
- Every cursor mode works in console, KingCON, API (CygnusEd, GoldED, DOpus) and string gadget cursors. Limits: RAINBOW only on chipset screens; a hop in a short string gadget box disappears at the top of the hop; CygnusEd on chipset screens can leave a ghost. GoldED is not checked on a rig.
- `TYPING=STILL`: the cursor rests while you type or output arrives and hops again on the frame after the last key. `TYPING=JUMP` keeps hopping.
- `BARS=SCROLL`: the rainbow bars glide up and down through the cursor. `BARS=JUMP`: they ride up and down with the hopping cursor (use with `JUMP`).
- `SPEED`, `BARS`, `LEAD` only matter with RAINBOW.
- `LEAD`: change it only if the rainbow sits beside the cursor instead of in it.

### Colour and rainbow

The rainbow sets the cursor colour itself, so asking for a colour turns it off:

- `PEN` or `COLOR` in a command turns RAINBOW off, at first start and in the running copy.
- `RAINBOW` in the same command wins: `HappyCursor COLOR=#FF0000 RAINBOW` keeps the rainbow and stores red for later.
- Give `RAINBOW` again to turn it back on.
- `STYLE`, `WIDTH`, `JUMP`, `HEIGHT`, `HOP` and `TYPING` work together with RAINBOW. `ON`, `OFF` and `RATE` apply while the cursor does not hop.

Which colour is used depends on the screen:

- Planar screen: `PEN` first; with only `COLOR=#RRGGBB`, the nearest pen through `ObtainBestPen`.
- RTG screen: `COLOR=#RRGGBB` first, drawn in exactly that colour when the screen is deeper than 8 bits, otherwise through `ObtainBestPen`; with only `PEN`, that pen.
- Neither given: the inverse of the background pen, like the stock cursor.

### Return codes and messages

- 0 (OK): started, or running copy updated.
- 5 (WARN): `QUIT` found no running copy (`HappyCursor: not running`), or UP-Term's console is active (`needs the stock ROM console.device`), or `GADGETS`, `API`, `EXCLUDE` or `EDITORS` went to a running copy older than that option (`the running copy is older`): QUIT it and run again. Run the same version of HappyCursor and of its prefs app as the running copy: an older HappyCursor reports `the running copy is older` against a newer copy and changes only the oldest settings.
- 10 (ERROR): bad PEN, COLOR, STYLE, BARS, TYPING, GADGETS, GRADIENT, API or EDITORS, or an EXCLUDE list longer than 127 characters; the usage text is printed and nothing is changed.
- 20 (FAIL): the arguments cannot be read (usage text printed), or the background process cannot start.

## HappyCursorPrefs

`HappyCursorPrefs` (needs MUI 3.8 and the up-mcc classes that ship with the UP-Term kit) edits every setting in a window and writes it as one line of the options above to `ENV:HappyCursor.prefs`. HappyCursor reads that line only when it starts (no copy running yet), before its own arguments. A later run never reads the file: it changes the options you type and nothing else. Save keeps the line over a reboot (`ENVARC:`), Use only until the reboot; both also hand the whole line to a running copy, so the change shows at once.

- Presets: whole looks and single parts. A preset leaves the Programs page and Quiet alone.
- Cursor: style, width, blink times, colour and Quiet.
- Effects: rainbow, jump and typing.
- Gradient: the rainbow colours, built in or your own stops (`GRADIENT`).
- Programs: String Gadgets (`GADGETS`), Editors (`API`, Programs that ask through ARexx), and the list Programs Without the Cursor (`EXCLUDE`): type a program name, Add; pick a row, Remove. Shell windows always get the cursor unless the list names their program.
- Editors (`EDITORS`) has no switch in the prefs app. If `ENV:HappyCursor.prefs` already holds an `EDITORS` word, the app keeps it on Use and Save.

## Examples

Common setups:

    HappyCursor                                      ; defaults
    HappyCursor RATE=300                             ; faster blink
    HappyCursor ON=700 OFF=300                       ; long on, short off
    HappyCursor STYLE=UNDERLINE WIDTH=3 COLOR=#00FF00
    HappyCursor STYLE=LINE PEN=2                     ; bar in palette pen 2
    HappyCursor JUMP HEIGHT=8 HOP=500                ; small, slow hop
    HappyCursor JUMP TYPING=JUMP                     ; hop while typing too
    HappyCursor RAINBOW SPEED=2                      ; slower rainbow
    HappyCursor JUMP RAINBOW BARS=JUMP               ; rainbow rides with the hop

In S:User-Startup, put the same line (`HappyCursor JUMP RAINBOW`) once.

Change the running copy (only the options you give change):

    HappyCursor JUMP
    HappyCursor HEIGHT=6
    HappyCursor NOJUMP NORAINBOW
    HappyCursor COLOR=NONE
    HappyCursor STYLE=UNDERLINE COLOR=#00FF00
    HappyCursor QUIT

## Troubleshooting

- **No cursor change in an editor or other program.** Changed are console.device windows (also KingCON, including windows open before HappyCursor started), active string gadgets (`GADGETS=ON`) and programs that use the cursor-report API (`include/happycursor.h`; the DOpus 5 lister edit field is one, link not yet checked on a rig). For CygnusEd and GoldED start `rexx/HappyCED.rexx` or `rexx/HappyGoldED.rexx` from the editor; if the cursor sits beside the text, set `OX` / `OY` at the top of the script. These windows and string gadgets get every option the shell gets; RAINBOW needs a native chipset screen there too.
- **"needs the stock ROM console.device".** UP-Term's own console.device is active. Use its own cursor settings.
- **"HappyCursor: not running".** `QUIT` was given but no copy runs.
- **Rainbow does not show; one message "RAINBOW needs a native chipset screen, plain blink".** The window is on an RTG screen, or no rainbow pen was available. RAINBOW works on native chipset screens only.
- **Rainbow sits beside the cursor.** `LEAD` was measured on FS-UAE; on real hardware the rainbow can sit one copper step off. Adjust with `LEAD=<px>`, for example `LEAD=5`.
- **Rainbow colours leak.** With a shared pen (16-colour screen, no free pen), pixels in that pen near the cursor on the band lines show the rainbow too. With an exclusive pen, programs that draw with fixed pen numbers can show the rainbow on the band lines.
- **Ghost cursor in CygnusEd.** On chipset (planar) screens CygnusEd's own cursor can stay visible beside or under ours; on screens deeper than 8 bit it is kept covered.
- **Hop vanishes in a string gadget.** A hop stays inside the gadget box; in a short box the cursor disappears at the top of the hop.
- **GoldED.** `rexx/HappyGoldED.rexx` has not been checked on a rig or a real GoldED; the script lists what is unverified.
- **No messages at all.** `QUIET` was given: this run and the running copy print no errors or warnings; return codes stay.
- **Rainbow only in one window.** There is one rainbow cursor at a time: the active window's.
- **Cursor hides the character on an RTG screen.** Screens deeper than 8 bits need cybergraphics.library for readable text under the cursor.
- **A console window has no Happy Cursor.** At most 32 console windows are tracked.
- **QUIT seems to hang.** If another program patched console.device after Happy Cursor, `QUIT` retries every 5 seconds until that patch is gone.
- **Colour option did nothing for the rainbow.** PEN and COLOR turn RAINBOW off; give `RAINBOW` again.
