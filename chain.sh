#!/bin/zsh
cd /Users/spot/Code/UP-Term/vtcon
export UPTERM_RIG=16 UPTERM_ROOT=/Users/spot/Code/UP-Term
python3 tools/rig/rig.py start --purpose "up-term-b3: Happy Cursor AGA + jump test" > /Users/spot/Code/HappyCursor/rig16-start.log 2>&1
cd /Users/spot/Code/HappyCursor
python3 rigtest.py > rigtest-run.log 2>&1
