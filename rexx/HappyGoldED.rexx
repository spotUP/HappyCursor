/* HappyGoldED.rexx -- HappyCursor's cursor effect in a GoldED window (cursor-report API, ARexx form).
   Start it from GoldED's own ARexx menu or hotkey, so the GoldED window is the active window: HappyCursor
   binds this script to the window that is active at the first command. It follows the text cursor until
   GoldED quits, then sends GONE.

   UNVERIFIED (written without a GoldED at hand; check each on a real GoldED and fix them here):
   - the ARexx port name 'GOLDED.1' (the first GoldED; later ones are GOLDED.2 ...)
   - QUERY LINE / QUERY COLUMN as the cursor's line / column and QUERY WINDOWTOP as the top line shown
     (counted from 1 here, as GoldED shows them)
   - OX / OY: the pixel offset of GoldED's text from the window's inner top left (a line-number gutter moves it)
   - GoldED keeps drawing its own cursor; HappyCursor draws over it */
OX = 0; OY = 0
EDPORT = 'GOLDED.1'
options results
if ~show('L', 'rexxsupport.library') then call addlib('rexxsupport.library', 0, -30, 0)
if ~show('P', 'HappyCursor') then do; say 'HappyCursor is not running'; exit 10; end
last = ''
do while show('P', EDPORT)
    address value EDPORT
    'QUERY LINE'; line = result
    'QUERY COLUMN'; col = result
    'QUERY WINDOWTOP'; top = result
    if datatype(line, 'W') & datatype(col, 'W') & datatype(top, 'W') then do
        now = (col - 1) (line - top)
        if now ~= last then do
            address 'HappyCursor' 'CELL ACTIVE' now OX OY
            if rc ~= 0 then leave   /* refused: the window closed, or the cell left it */
            last = now
        end
    end
    call delay(2)
end
if show('P', 'HappyCursor') then address 'HappyCursor' 'GONE ACTIVE'
exit 0
