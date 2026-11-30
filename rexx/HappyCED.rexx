/* HappyCED.rexx -- HappyCursor's cursor effect in a CygnusEd window (cursor-report API, ARexx form).
   Start it from CygnusEd's own ARexx menu or hotkey, so the CygnusEd window is the active window: HappyCursor
   binds this script to the window that is active at the first command. It follows the text cursor until
   CygnusEd quits, then sends GONE.

   UNVERIFIED (written without a CygnusEd at hand; check each on a real CygnusEd and fix the numbers here):
   - the ARexx port name 'rexx_ced'
   - STATUS 46 / 47 as the cursor's line / column, and STATUS 66 as the top line shown in the window
     (all counted from 0 here; set ONE to 1 if CygnusEd counts from 1)
   - OX / OY: the pixel offset of CygnusEd's text from the window's inner top left
   - CygnusEd keeps drawing its own cursor; HappyCursor draws over it */
OX = 0; OY = 0; ONE = 0
EDPORT = 'rexx_ced'
options results
if ~show('L', 'rexxsupport.library') then call addlib('rexxsupport.library', 0, -30, 0)
if ~show('P', 'HappyCursor') then do; say 'HappyCursor is not running'; exit 10; end
last = ''
do while show('P', EDPORT)
    address value EDPORT
    'status 46'; line = result
    'status 47'; col = result
    'status 66'; top = result
    if datatype(line, 'W') & datatype(col, 'W') & datatype(top, 'W') then do
        now = (col - ONE) (line - top)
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
