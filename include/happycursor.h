/* happycursor.h -- the HappyCursor cursor-report API (public, version 1).
 *
 * An application that draws its own text cursor can let HappyCursor draw its cursor effect (blink, hop,
 * rainbow, STYLE, WIDTH) at that place, exactly as in a console window. HappyCursor runs a public message
 * port named HC_PORTNAME; send it a struct HappyCursorMsg and wait for the reply:
 *
 *   Forbid(); port = FindPort(HC_PORTNAME); if (port) PutMsg(port, &m.hm_Msg); Permit();
 *   if (port) { WaitPort(reply); GetMsg(reply); }   then m.hm_Result is HCERR_OK or an error.
 *
 * Fill every message as: hm_Msg.mn_Length = sizeof(struct HappyCursorMsg), hm_Msg.mn_ReplyPort = your port,
 * hm_Magic = HC_MAGIC, hm_Version = HC_VERSION, hm_Type = HC_SHOW / HC_HIDE / HC_GONE, hm_Window = your window.
 *
 * HC_SHOW   the cursor cell is at hm_X, hm_Y (window pixels, border included), hm_Width x hm_Height pixels.
 *           hm_BgPen is the text background pen in that cell and hm_FgPen the text pen (-1: the window
 *           RastPort's BgPen / FgPen). The cell is drawn in two pens so the text under it stays readable.
 *           Send a new SHOW whenever the cursor moves; draw your own cursor no more (HappyCursor draws it).
 * HC_HIDE   take the cursor away. HappyCursor saves the pixels under its cursor and puts them back when it
 *           erases, so: send HC_HIDE and wait for the reply BEFORE you draw into that cell (scrolling,
 *           typing, refresh), then HC_SHOW again. The reply comes within one video frame.
 *           A HIDE may name the cell it hides in hm_X, hm_Y, hm_Width, hm_Height: then it hides only while that
 *           cell is the one shown (an app with several panes in one window hides an old pane's cell safely).
 *           hm_Width 0 hides whatever is shown.
 * HC_GONE   forget this window. Send it before CloseWindow(). A window that closes without it is dropped on
 *           the next frame, but do not rely on that.
 *
 * Results: a message HappyCursor cannot use (wrong magic, short mn_Length, unknown version or type, a window
 * that is not open, a cell of zero size, over HC_MAXCELL or outside the window) is replied untouched apart
 * from hm_Result; nothing is drawn.
 *
 * ARexx: the same port takes ARexx commands (ADDRESS HappyCursor; result codes 0 ok, 10 refused):
 *   SHOW <win> <x> <y> <w> <h>       as HC_SHOW, pixels
 *   CELL <win> <col> <row> [<ox> <oy>] as HC_SHOW for character cell col,row of the window RastPort's font,
 *                                    counted from the window's inner top left plus ox,oy pixels
 *   HIDE <win>  GONE <win>
 *   <win> is ACTIVE or a window address ($hex, 0xhex or decimal). An ARexx script is bound to the first
 *   window it names: later commands from the same script use that window, so ACTIVE means "the window that
 *   was active when the script started", not whatever window is active now.
 */
#ifndef HAPPYCURSOR_H
#define HAPPYCURSOR_H

#ifndef HC_HOST_TEST
#include <exec/ports.h>
#endif

#define HC_PORTNAME "HappyCursor"
#define HC_MAGIC    0x48435552UL   /* 'HCUR' */
#define HC_VERSION  1
#define HC_MAXCELL  128            /* largest cursor cell side, pixels */

enum { HC_SHOW = 1, HC_HIDE, HC_GONE };
enum { HCERR_OK = 0, HCERR_MAGIC, HCERR_LENGTH, HCERR_VERSION, HCERR_TYPE, HCERR_WINDOW, HCERR_SIZE, HCERR_FULL };

struct Window;

struct HappyCursorMsg {
    struct Message hm_Msg;
    ULONG hm_Magic;                 /* HC_MAGIC */
    UWORD hm_Version;               /* HC_VERSION */
    UWORD hm_Type;                  /* HC_SHOW, HC_HIDE, HC_GONE */
    struct Window *hm_Window;
    WORD  hm_X, hm_Y, hm_Width, hm_Height;   /* HC_SHOW: the cell, window pixels */
    WORD  hm_BgPen, hm_FgPen;       /* HC_SHOW: background and text pen in the cell, -1 = the RastPort's */
    LONG  hm_Result;                /* set by HappyCursor: HCERR_* */
};

#endif
