#!/usr/bin/env python3
# probe.py -- wasabi uitree check: which screen/windows are up, and how long a NewShell CON: window takes to appear
import struct, sys, time
sys.path.insert(0, '/Users/spot/Code/UP-Term/vtcon/tools/rig')
import ami
def tree(): return [l for l in ami.req(0x0D).decode('latin-1').splitlines() if l.startswith(('S ', 'W '))]
print('before:', tree(), flush=True)
ami.req(0x02, struct.pack('>H', 20) + b'Run >NIL: NewShell "CON:40/30/520/110/ProbeWin"')
t = time.time()
while time.time() - t < 30:
    w = ami.window('ProbeWin')
    if w: print('ProbeWin after %.1f s: %s' % (time.time() - t, w), flush=True); break
    time.sleep(0.5)
else: print('ProbeWin NOT seen in 30 s', flush=True)
print('after:', tree(), flush=True)
ami.req(0x08, bytes([4]) + b'EndShell\n')
