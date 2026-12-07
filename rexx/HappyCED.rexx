/* HappyCED.rexx -- HappyCursor's cursor effect in a CygnusEd window (cursor-report API, ARexx form).
   Start it from CygnusEd's own ARexx menu or hotkey, so the CygnusEd window is the active window: HappyCursor
   binds this script to the window that is active at the first command. It follows the text cursor until
   CygnusEd quits, then sends GONE.

   Checked on CygnusEd Professional 4.20 (rig 32, 2026-12-02): ARexx port 'rexx_ced'; STATUS 44 / 45 are the
   cursor's column / row inside the window (0-based, tabs expanded, horizontal and vertical scroll already taken
   off; STATUS 46 / 47 are the column / line in the file, 42 / 43 the left column / top line shown). OX / OY: CED's
   text starts 16 / 8 pixels right of / below the window's inner top left (text at window 20,22, borders 4,14,
   Topaz 8, default screen font); change them if your borders or CED layout differ.
   CygnusEd keeps drawing its own cursor (4.20 has no command to hide it or stop it); HappyCursor draws over it and,
   on screens deeper than 8 bit, keeps it covered while its own blink is off */
OX = 16; OY = 8
EDPORT = 'rexx_ced'
options results
if ~show('L', 'rexxsupport.library') then call addlib('rexxsupport.library', 0, -30, 0)
if ~show('P', 'HappyCursor') then do; say 'HappyCursor is not running'; exit 10; end
last = ''
do while show('P', EDPORT)
    address value EDPORT
    'status 44'; col = result
    'status 45'; row = result
    if datatype(col, 'W') & datatype(row, 'W') then do
        now = col row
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
