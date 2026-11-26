#!/bin/zsh
# rig 16 rerun of rigtest.py: start (screenmode.name re-applies AGA), wasabi probe, test, stop --keep
cd /Users/spot/Code/UP-Term/vtcon
export UPTERM_RIG=16 UPTERM_ROOT=/Users/spot/Code/UP-Term
S=/private/tmp/claude-501/-Users-spot-Code-UP-Term/214f0454-cf8c-4fd8-8570-bd8878260ace/scratchpad/blink
python3 tools/rig/rig.py start --purpose "up-term-b3: blink rigtest rerun" > $S/start.log 2>&1; echo "start rc $?" > $S/rerun-done.txt
python3 /Users/spot/Code/BlinkMofoBlink/probe.py > $S/probe.txt 2>&1; echo "probe rc $?" >> $S/rerun-done.txt
cd /Users/spot/Code/BlinkMofoBlink
SKIP_AGA=1 python3 rigtest.py > rigtest-run.log 2>&1; echo "rigtest rc $?" >> $S/rerun-done.txt
cd /Users/spot/Code/UP-Term/vtcon; python3 tools/rig/rig.py stop --keep >> $S/rerun-done.txt 2>&1
