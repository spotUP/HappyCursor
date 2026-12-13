# Happy Cursor

Happy Cursor gives the stock AmigaShell a better cursor: it blinks, hops, can carry a scrolling copper rainbow, and you choose its shape and colour.
It works in every console.device window (AmigaShell, CON: and RAW:) and keeps the text under the cursor readable. Other programs that draw their own cursor get it too; see "Which programs get the cursor".

## Features

- Blinking cursor with separate ON and OFF times.
- Three shapes: block, vertical line, underline, with a selectable bar width.
- Hopping cursor with adjustable height and speed.
- Copper rainbow that scrolls through the cursor (planar screens).
- Cursor colour by palette pen or by RGB value.
- The cursor cell shows exactly two colours, the cursor colour and the text colour, so text stays readable.
- Only the active window blinks and hops; other windows show a steady cursor.
- Change options in the running copy at any time; `QUIT` restores the normal cursor.

## Requirements

- Kickstart 3.1 or newer (tested on 3.1 and later).
- Any 68000 or better: the binary is built for the plain 68000.
- No third-party libraries. On RTG screens deeper than 8 bits it uses cybergraphics.library when it is installed (Picasso96 and CyberGraphX both provide it), for readable text under the cursor and for `RAINBOW`.
- The stock ROM console.device. UP-Term's own console.device is refused.

## Install

1. Copy `HappyCursor` to `C:` (or any directory in your path).
2. To start it at every boot, add this line to `S:User-Startup`:

       HappyCursor

   Put your options on the same line, for example `HappyCursor JUMP RAINBOW`.

You can also start it from Workbench with a double-click; it then uses the defaults.

## Quick start

    HappyCursor                                  ; blinking block, default colour
    HappyCursor STYLE=LINE COLOR=#FF8800         ; orange bar
    HappyCursor JUMP RAINBOW                     ; hopping cursor with a scrolling rainbow
    HappyCursor QUIT                             ; stop and restore the normal cursor

The first run starts a background process and returns at once. Running `HappyCursor` again with options changes the running copy.

## Options

All times are in milliseconds, rounded down to 20 ms steps (minimum 20). Full details, valid values and examples are in [docs/USAGE.md](docs/USAGE.md).

| Option | Meaning | Default |
|---|---|---|
| `RATE=<ms>` | ON and OFF time together | 500 |
| `ON=<ms>` / `OFF=<ms>` | Visible / hidden time of a blink | 500 / 500 |
| `PEN=<n>` | Palette pen (0 to 255) for the cursor | inverse of background |
| `COLOR=#RRGGBB`, `<n>`, `NONE` | Cursor colour; `NONE` clears PEN and COLOR | none |
| `STYLE=BLOCK/LINE/UNDERLINE` | Cursor shape | BLOCK |
| `WIDTH=<px>` | Bar size for LINE and UNDERLINE | 2 |
| `RAINBOW` / `NORAINBOW` | Copper rainbow on or off | off |
| `SPEED=<ticks>` | Rainbow step in 1/50 s ticks at the default HOP; scales with HOP (HOP=200 steps twice as fast) | 1 |
| `BARS=SCROLL/JUMP` | Rainbow glides or rides with the hop | SCROLL |
| `LEAD=<px>` | Rainbow horizontal fine tuning | 4 |
| `JUMP` / `NOJUMP` | Hopping cursor on or off | off |
| `HEIGHT=<px>` | Hop height | 16 |
| `HOP=<ms>` | Hop pace: one hop takes twice this time (minimum 80); also paces the rainbow, with or without JUMP | 400 |
| `TYPING=JUMP/STILL` | Keep hopping or rest while typing (STILL stays down until 600 ms after the last key) | STILL |
| `GADGETS=ON/OFF` | Cursor effect in Intuition string gadgets | ON |
| `API=ON/OFF` | Cursor effect for programs that ask through the port (CygnusEd and GoldED scripts, DOpus) | ON |
| `EDITORS=ON/OFF` | Experimental best-effort guess of the cursor in closed-source editors (CygnusEd without `HappyCED.rexx`, MUI BetterString and TextEditor); can be wrong, so off by default | OFF |
| `EXCLUDE=<program>,...` | Programs that never get the cursor, by name, any case; `EXCLUDE=` with no value clears the list | none |
| `QUIET` | Print nothing, not even errors or warnings; return codes stay | |
| `QUIT` | Stop the running copy | |

## Which programs get the cursor

| Program | How | Status |
|---|---|---|
| console.device programs (AmigaShell, CON:, RAW:, anything that writes to a console) | console.device patch | automatic |
| KingCON windows (`KCON:`), also windows already open when HappyCursor starts | the same patch; open KingCON consoles are found at start | checked on a rig |
| CygnusEd | `rexx/HappyCED.rexx` through the ARexx port | checked on CygnusEd 4.20 on a rig |
| GoldED | `rexx/HappyGoldED.rexx` through the ARexx port | NOT checked on a rig or a real GoldED; the script's editor commands are unverified |
| DOpus 5 lister edit field | the binary cursor-report API (below), from a DOpus build with a HappyCursor client | link not yet checked on a rig |
| Intuition string gadgets (requesters, GadTools, BOOPSI strgclass, prefs windows) | polled in the active window; `GADGETS` switch, on by default | checked on a rig |
| CygnusEd without the script, MUI BetterString and TextEditor gadgets | guessed from the editor's own cursor drawing; `EDITORS` switch, off by default | experimental, checked on a rig |

Every cursor mode (blink, `JUMP`, `STYLE=LINE` and `UNDERLINE`, `RAINBOW`) works in all of these. Limits:

- `RAINBOW` on chipset screens (OCS, ECS, AGA) and on RTG screens deeper than 8 bits with cybergraphics.library; on 8-bit RTG the cursor stays plain. Program cells reported through the port (CygnusEd script) on RTG stay plain too.
- A hop in a short string gadget box disappears at the top of the hop: the hop stays inside the box, so the part above it is clipped.
- CygnusEd on chipset (planar) screens can leave a ghost: CygnusEd draws its own cursor under ours and on planar screens it is not kept covered.

`GADGETS=OFF` leaves string gadgets to Intuition. `API=OFF` refuses programs that ask through the port. `EXCLUDE=More,"Shell Process"` keeps the cursor out of single programs; [docs/USAGE.md](docs/USAGE.md) says which name each kind of window is matched by. `HappyCursorPrefs` (needs MUI) edits all settings in a window, with these on its Programs page, and saves them to `ENV:HappyCursor.prefs`, which HappyCursor reads when it starts (a rerun changes only the options typed); it has no `EDITORS` switch but keeps an `EDITORS` word already in the file. `QUIET` stops all messages (errors, warnings) from this run and from the running copy.

## Planar and RTG screens

- Planar screens (OCS, ECS, AGA): `PEN` is used first; with only `COLOR=#RRGGBB` a close pen comes from `ObtainBestPen`; with none close (a full palette) the pen nearest that colour among those that stand out from the background is used (the stock cursor pen if none does), and one warning names the screen and the pen.
- RTG screens: `COLOR=#RRGGBB` is used first. Deeper than 8 bits it is drawn in exactly that colour, without a pen; at 8 bits it goes through `ObtainBestPen`. With only `PEN` that pen is used.
- With neither, the cursor is the inverse of the background pen, like the stock cursor.
- RAINBOW on chipset screens recolours the cursor's pen with the copper. RTG has no copper: on screens deeper than 8 bits with cybergraphics.library the cursor's cell is painted row by row in the same colours, and repainted on every scroll step. On 8-bit RTG (or without cybergraphics.library) the cursor stays plain and one message goes to the shell.
- RTG screens deeper than 8 bits need cybergraphics.library for readable text under the cursor. Without it the cursor is a solid block that hides the character.

Happy Cursor never changes a palette register for a plain colour; pens from `ObtainBestPen` are shared and released when the window closes and on `QUIT`.

## QUIT

    HappyCursor QUIT

Removes the copper list, releases any pen, takes out the console.device patch and gives every console its own cursor back (where the program in it wants one). If another program patched console.device after Happy Cursor, `QUIT` waits and retries every 5 seconds until that patch is gone, so it never cuts the other patch out.

## Cursor-report API (programs and editors)

A program that draws its own text cursor can tell Happy Cursor where the cursor is; Happy Cursor then draws its effect there, exactly as in a console window. Send `struct HappyCursorMsg` messages (`HC_SHOW` with the cell, `HC_HIDE` before you draw into it, `HC_GONE` before `CloseWindow`) to the public port `HappyCursor`. The header [include/happycursor.h](include/happycursor.h) has the protocol, fields and result codes.

The same port takes ARexx commands (`ADDRESS HappyCursor`): `SHOW <win> x y w h`, `CELL <win> col row [ox oy]`, `HIDE <win>`, `GONE <win>`, where `<win>` is `ACTIVE` or a window address. Two clients are included: [rexx/HappyCED.rexx](rexx/HappyCED.rexx) for CygnusEd and [rexx/HappyGoldED.rexx](rexx/HappyGoldED.rexx) for GoldED. Start one from the editor's ARexx menu.

## Known limits

- Console.device windows, KingCON, string gadgets and programs that report their cursor through the API (below). Other programs that draw their own cursor are not changed. Not covered: other console handlers such as ViNCEd (untested), MUI string gadgets.
- `rexx/HappyCED.rexx` is checked on CygnusEd 4.20; `rexx/HappyGoldED.rexx` is not checked on a rig (its editor commands are marked unverified in the script).
- Limits of the extra programs: see "Which programs get the cursor".
- At most 32 console windows are tracked at a time.
- RAINBOW: native chipset screens only; colours are 12-bit on OCS/ECS and with a shared pen, 24-bit on AGA with an exclusive pen; one rainbow cursor at a time (the active window's); `LEAD` was measured on FS-UAE and may need adjusting on real hardware.

More in [docs/USAGE.md](docs/USAGE.md#troubleshooting).

## Documentation

- [docs/USAGE.md](docs/USAGE.md): full option reference, examples, troubleshooting.
- [docs/HOW-IT-WORKS.md](docs/HOW-IT-WORKS.md): how the console hook, drawing and rainbow work.
- [CHANGELOG.md](CHANGELOG.md)

## Build from source

Needs vbcc (`vc`, `vlink`) and the NDK 3.2 headers. The paths are set at the top of the `Makefile` (`NDK` and `CFG`); override them on the command line.

    make

The result is `HappyCursor`, a 68000 binary with no startup code and no C library.

## Licence

MIT. See [LICENSE](LICENSE).
