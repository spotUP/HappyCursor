# HappyCursor

HappyCursor (formerly BlinkMofoBlink) is an AmigaOS command-line tool (KS 3.1+) that gives the stock AmigaShell a blinking, hopping or rainbow cursor using copper colours and sprites, with a public port so a rerun changes the running copy, plus a prefs app (Prefs window, presets, `rexx/`). Written in C, cross-built with the vtcon m68k toolchain via `make`. GitHub: spotUP/HappyCursor (MIT, release v1.0). Personal repo: act as GitHub user `spotUP`; never push without owner OK. No AI attribution lines in commits. No emojis anywhere.

## Commands

- Build (QUICK BUILD, no queue, never buildq): `cd ~/Code/HappyCursor && nice -n 19 make HappyCursor` (hook block_bare_build.py rejects the `make -C` form)
- Type-check / lint: n/a (C). Host tests: `make -C ~/Code/HappyCursor test` (rbwait, rbstep, hcmsg, colnear).
- Clean: `make -C ~/Code/HappyCursor clean`
- Rig test (emulated Amiga, owned by UP-Term/vtcon): `UPTERM_RIG=<n> python3 ~/Code/HappyCursor/rigtest.py` (default rig 16; helpers `rerun.sh`, `chain.sh`, `probe.py`). One rig per session; subagents take turns.
- Start a rig: `python3 /Users/spot/Code/UP-Term/vtcon/tools/rig/rig.py start --idle-minutes 15 --purpose "<session>: <task>"` (purpose mandatory; stop with `rig.py stop --keep`). Rig starts never queue.
- Debug with wasabi first: `/Users/spot/Code/UP-Term/vtcon/build/wasabi/wasabi`.
- Eye checks: start the rig and open the exact screen first (Shell with text, JUMP RAINBOW etc.), then ask the owner; stop the rig when the verdict is in.

## Docs and ledger

- Ledger: `thoughts/spot/todos.md` (rows moved from UP-Term 2026-12-01; rows touching UP-Term console, DOpus, patina, kit or makerelease stayed in /Users/spot/Code/UP-Term/thoughts/spot/todos.md, IDs listed at the end of the ledger). Tick rows with proof the moment they finish.
- Design notes: `thoughts/spot/hc-systemwide.md` (system-wide cursor options, API for editors/CED/GoldED). User docs: `docs/USAGE.md`, `docs/HOW-IT-WORKS.md`, `README.md`, `CHANGELOG.md`.
- `thoughts/spot/` is git-ignored here; commit shareable docs under `thoughts/shared/`.

## Lessons

- This repo is the reference for shell overlay tools (SuperType reuses it): PEN on planar vs RGB colour on RTG; no flicker while keys repeat or the console redraws; conflicting modes auto-disable each other; fast default speed; rig tests check per row.
- Copper colour spill left of the cursor was a rounding bug (fixed 72498b1); do not regress it.
- Software Failure #8000000B (Line-F) on rig 21 was a patina issue, not HappyCursor (excluded in findings).
- Handle square and non-square pixel aspect in every drawn element.

## Shipping

HappyCursor and its prefs app ship through the UP-Term kit (makerelease) in /Users/spot/Code/UP-Term; kit changes are made there. HappyCursor's UP-Term console support (`HC-UPTERM` rows) is tracked in the UP-Term ledger.
- HappyCursor has no startup code: the first code in the binary is the entry. A header with code included above `entry()` becomes the entry and the tool fails silently (rc 12644, 2026-12-03). Keep shared headers that sit above `entry()` free of code (`lead.h` holds only defines).
- Copper on interlaced screens: a CWAIT line is a screen row, never `y >> lace`. Copper colour LEAD is 4 low resolution pixels (`lead.h`).
