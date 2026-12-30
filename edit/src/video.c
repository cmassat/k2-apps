/* --------------------- video.c (Wildbits F256K2 / k2flat fast path) -------------------- */

#include "dflat.h"

BOOL ClipString;

static volatile uint16_t * const k2_text_mem  = (volatile uint16_t *)(far_t)K2_TEXT_ADDR;
static volatile uint16_t * const k2_color_mem = (volatile uint16_t *)(far_t)K2_COLOR_ADDR;

/* Precomputed y * 80 cell offsets (avoids 16-bit multiply on every character) */
static const unsigned row_off[K2_ROWS] = {
       0,   80,  160,  240,  320,  400,  480,  560,  640,  720,
     800,  880,  960, 1040, 1120, 1200, 1280, 1360, 1440, 1520,
    1600, 1680, 1760, 1840, 1920, 2000, 2080, 2160, 2240, 2320,
    2400, 2480, 2560, 2640, 2720, 2800, 2880, 2960, 3040, 3120,
    3200, 3280, 3360, 3440, 3520, 3600, 3680, 3760, 3840, 3920,
    4000, 4080, 4160, 4240, 4320, 4400, 4480, 4560, 4640, 4720
};

#define K2_COL_WORD(fg, bg) ((uint16_t)((((unsigned)(fg) & 0x0f) << 8) | ((unsigned)(bg) & 0x0f)))

/* Pack K2 (text, color) into D-Flat 16-bit word: low=char, high=(bg<<4)|fg */
static unsigned int k2_read_cell_idx(unsigned idx)
{
    unsigned char ch = (unsigned char)(k2_text_mem[idx] & 0xff);
    unsigned int col = k2_color_mem[idx];
    unsigned char bg = (unsigned char)(col & 0x0f);
    unsigned char fg = (unsigned char)((col >> 8) & 0x0f);
    return (unsigned int)ch | ((unsigned int)((bg << 4) | fg) << 8);
}

/* Unpack D-Flat 16-bit word into K2 text & color planes */
static void k2_write_cell_idx(unsigned idx, unsigned int cell)
{
    unsigned char ch = (unsigned char)(cell & 0xff);
    unsigned char attr = (unsigned char)((cell >> 8) & 0xff);
    k2_text_mem[idx]  = (uint16_t)ch;
    k2_color_mem[idx] = K2_COL_WORD(attr & 0x0f, attr >> 4);
}

/* -- read a rectangle of video memory into a save buffer -- */
void getvideo(RECT rc, void far *bf)
{
    unsigned int *dst = (unsigned int *)bf;
    int top = RectTop(rc), bot = RectBottom(rc);
    int lf  = RectLeft(rc), rt = RectRight(rc);
    int y, x;
    k2_cursor_suspend();
    for (y = top; y <= bot; y++) {
        if (y >= 0 && y < SCREENHEIGHT) {
            unsigned base = row_off[y];
            for (x = lf; x <= rt; x++) {
                if (x >= 0 && x < SCREENWIDTH)
                    *dst++ = k2_read_cell_idx(base + (unsigned)x);
                else
                    *dst++ = 0x0720;
            }
        } else {
            for (x = lf; x <= rt; x++)
                *dst++ = 0x0720;
        }
    }
    k2_cursor_resume();
}

/* -- write a rectangle of video memory from a save buffer -- */
void storevideo(RECT rc, void far *bf)
{
    const unsigned int *src = (const unsigned int *)bf;
    int top = RectTop(rc), bot = RectBottom(rc);
    int lf  = RectLeft(rc), rt = RectRight(rc);
    int y, x;
    k2_cursor_suspend();
    for (y = top; y <= bot; y++) {
        if (y >= 0 && y < SCREENHEIGHT) {
            unsigned base = row_off[y];
            for (x = lf; x <= rt; x++) {
                unsigned int v = *src++;
                if (x >= 0 && x < SCREENWIDTH)
                    k2_write_cell_idx(base + (unsigned)x, v);
            }
        } else {
            src += (rt - lf + 1);
        }
    }
    k2_cursor_resume();
}

/* -------- read a character of video memory ------- */
unsigned int GetVideoChar(int x, int y)
{
    unsigned int c;
    if (x < 0 || x >= SCREENWIDTH || y < 0 || y >= SCREENHEIGHT)
        return 0x0720;
    k2_cursor_suspend();
    c = k2_read_cell_idx(row_off[y] + (unsigned)x);
    k2_cursor_resume();
    return c;
}

/* -------- write a character of video memory ------- */
void PutVideoChar(int x, int y, int c)
{
    if (x >= 0 && x < SCREENWIDTH && y >= 0 && y < SCREENHEIGHT) {
        k2_cursor_suspend();
        k2_write_cell_idx(row_off[y] + (unsigned)x, (unsigned int)c);
        k2_cursor_resume();
    }
}

BOOL CharInView(WINDOW wnd, int x, int y)
{
    WINDOW nwnd = NextWindow(wnd);
    WINDOW pwnd;
    RECT rc;
    int x1 = GetLeft(wnd) + x;
    int y1 = GetTop(wnd) + y;

    if (x1 < 0 || x1 >= SCREENWIDTH || y1 < 0 || y1 >= SCREENHEIGHT)
        return FALSE;
    if (!TestAttribute(wnd, VISIBLE))
        return FALSE;
    if (!TestAttribute(wnd, NOCLIP)) {
        WINDOW wnd1 = GetParent(wnd);
        while (wnd1 != NULL) {
            if (!TestAttribute(wnd1, VISIBLE))
                return FALSE;
            if (!InsideRect(x1, y1, ClientRect(wnd1)))
                return FALSE;
            wnd1 = GetParent(wnd1);
        }
    }
    while (nwnd != NULL) {
        if (!isHidden(nwnd) &&
            !(wnd->condition == ISMAXIMIZED && nwnd->condition == ISMINIMIZED)) {
            rc = WindowRect(nwnd);
            if (TestAttribute(nwnd, SHADOW)) {
                RectBottom(rc)++;
                RectRight(rc)++;
            }
            if (!TestAttribute(nwnd, NOCLIP)) {
                pwnd = nwnd;
                while (GetParent(pwnd)) {
                    pwnd = GetParent(pwnd);
                    rc = subRectangle(rc, ClientRect(pwnd));
                }
            }
            if (InsideRect(x1, y1, rc))
                return FALSE;
        }
        nwnd = NextWindow(nwnd);
    }
    return TRUE;
}

/* -------- write a character to a window ------- */
void wputch(WINDOW wnd, int c, int x, int y)
{
    if (CharInView(wnd, x, y)) {
        unsigned idx = row_off[GetTop(wnd) + y] + (unsigned)(GetLeft(wnd) + x);
        k2_cursor_suspend();
        k2_text_mem[idx]  = (uint16_t)(c & 255);
        k2_color_mem[idx] = K2_COL_WORD(foreground, background);
        k2_cursor_resume();
    }
}

/* ------- write a string to a window (fast native K2 plane path) ---------- */
void wputs(WINDOW wnd, void *s, int x, int y)
{
    int x1 = GetLeft(wnd) + x;
    int y1 = GetTop(wnd) + y;

    if (x1 < SCREENWIDTH && y1 >= 0 && y1 < SCREENHEIGHT && isVisible(wnd)) {
        static uint16_t tbuf[84];
        static uint16_t cbuf[84];
        int fg = foreground;
        int bg = background;
        uint16_t colw = K2_COL_WORD(fg, bg);
        int len = 0;
        int off = 0;
        int max_len = SCREENWIDTH - x1;
        unsigned char *str = (unsigned char *)s;
        bool need_clip = ClipString && (NextWindow(wnd) != NULL);

        if (max_len > 80)
            max_len = 80;
        if (max_len <= 0)
            return;

        k2_cursor_suspend();

        if (!need_clip) {
            /* Fast path: no sibling clipping needed, write straight into tbuf/cbuf */
            while (*str && len < max_len) {
                unsigned char ch = *str;
                if (ch == CHANGECOLOR) {
                    unsigned char fgcode = str[1];
                    unsigned char bgcode = str[2];
                    if ((fgcode & 0x80) && (bgcode & 0x80) &&
                        !(fgcode & 0x70) && !(bgcode & 0x70)) {
                        foreground = fgcode & 0x7f;
                        background = bgcode & 0x7f;
                        colw = K2_COL_WORD(foreground, background);
                        str += 3;
                        continue;
                    }
                } else if (ch == RESETCOLOR) {
                    foreground = fg & 0x7f;
                    background = bg & 0x7f;
                    colw = K2_COL_WORD(foreground, background);
                    str++;
                    continue;
                }
                tbuf[len] = (uint16_t)ch;
                cbuf[len] = colw;
                len++;
                str++;
            }
        } else {
            /* Sibling clipping path */
            int x2 = x1;
            unsigned base = row_off[y1];
            while (*str && len < max_len) {
                unsigned char ch = *str;
                if (ch == CHANGECOLOR) {
                    unsigned char fgcode = str[1];
                    unsigned char bgcode = str[2];
                    if ((fgcode & 0x80) && (bgcode & 0x80) &&
                        !(fgcode & 0x70) && !(bgcode & 0x70)) {
                        foreground = fgcode & 0x7f;
                        background = bgcode & 0x7f;
                        colw = K2_COL_WORD(foreground, background);
                        str += 3;
                        continue;
                    }
                } else if (ch == RESETCOLOR) {
                    foreground = fg & 0x7f;
                    background = bg & 0x7f;
                    colw = K2_COL_WORD(foreground, background);
                    str++;
                    continue;
                }
                if (CharInView(wnd, x, y)) {
                    tbuf[len] = (uint16_t)ch;
                    cbuf[len] = colw;
                } else if (x2 >= 0 && x2 < SCREENWIDTH) {
                    unsigned idx = base + (unsigned)x2;
                    tbuf[len] = k2_text_mem[idx];
                    cbuf[len] = k2_color_mem[idx];
                } else {
                    tbuf[len] = ' ';
                    cbuf[len] = K2_COL_WORD(LIGHTGRAY, BLACK);
                }
                len++;
                str++;
                x++;
                x2++;
            }
        }

        foreground = fg;
        background = bg;

        if (x1 < 0) {
            off = -x1;
            len -= off;
        }

        if (len > 0 && !need_clip && !TestAttribute(wnd, NOCLIP)) {
            RECT rc = WindowRect(wnd);
            WINDOW nwnd = GetParent(wnd);

            while (len > 0 && nwnd != NULL) {
                if (!isVisible(nwnd)) {
                    len = 0;
                    break;
                }
                rc = subRectangle(rc, ClientRect(nwnd));
                nwnd = GetParent(nwnd);
            }

            if (len > 0) {
                if (y1 < RectTop(rc) || y1 > RectBottom(rc)) {
                    len = 0;
                } else {
                    int sx = x1 + off;
                    int ex = sx + len - 1;
                    if (sx < RectLeft(rc)) {
                        int d = RectLeft(rc) - sx;
                        off += d;
                        len -= d;
                    }
                    if (ex > RectRight(rc)) {
                        len -= (ex - RectRight(rc));
                    }
                }
            }
        }

        if (len > 0) {
            unsigned long dst_off = ((unsigned long)row_off[y1] + (unsigned long)(x1 + off)) * 2ul;
            unsigned long bytes = (unsigned long)len * 2ul;
            far_copy(K2_TEXT_ADDR  + dst_off, (far_t)(tbuf + off), bytes);
            far_copy(K2_COLOR_ADDR + dst_off, (far_t)(cbuf + off), bytes);
        }

        k2_cursor_resume();
    }
}

/* ------- ultra-fast solid span fill (for ClearWindow and blank editor lines) ---------- */
void k2_fill_span(WINDOW wnd, int x, int y, int len, unsigned char ch)
{
    static uint16_t fill_t[80];
    static uint16_t fill_c[80];
    static unsigned char last_ch = 0xff;
    static uint16_t last_colw = 0xffff;
    int x1 = GetLeft(wnd) + x;
    int y1 = GetTop(wnd) + y;
    uint16_t colw;

    if (len <= 0 || y1 < 0 || y1 >= SCREENHEIGHT || x1 >= SCREENWIDTH || !isVisible(wnd))
        return;

    /* Fall back to wputs if sibling clipping is active */
    if (ClipString && NextWindow(wnd) != NULL) {
        static char tmp[82];
        int n = len > 80 ? 80 : len;
        memset(tmp, ch, (size_t)n);
        tmp[n] = '\0';
        wputs(wnd, tmp, x, y);
        return;
    }

    if (x1 < 0) {
        len += x1;
        x1 = 0;
    }
    if (x1 + len > SCREENWIDTH)
        len = SCREENWIDTH - x1;
    if (len <= 0)
        return;

    if (!TestAttribute(wnd, NOCLIP)) {
        RECT rc = WindowRect(wnd);
        WINDOW nwnd = GetParent(wnd);
        while (nwnd != NULL) {
            if (!isVisible(nwnd))
                return;
            rc = subRectangle(rc, ClientRect(nwnd));
            nwnd = GetParent(nwnd);
        }
        if (y1 < RectTop(rc) || y1 > RectBottom(rc))
            return;
        if (x1 < RectLeft(rc)) {
            len -= (RectLeft(rc) - x1);
            x1 = RectLeft(rc);
        }
        if (x1 + len - 1 > RectRight(rc))
            len = RectRight(rc) - x1 + 1;
        if (len <= 0)
            return;
    }

    colw = K2_COL_WORD(foreground, background);
    if (ch != last_ch) {
        int i;
        for (i = 0; i < 80; i++)
            fill_t[i] = (uint16_t)ch;
        last_ch = ch;
    }
    if (colw != last_colw) {
        int i;
        for (i = 0; i < 80; i++)
            fill_c[i] = colw;
        last_colw = colw;
    }

    k2_cursor_suspend();
    {
        unsigned long dst_off = ((unsigned long)row_off[y1] + (unsigned long)x1) * 2ul;
        unsigned long bytes = (unsigned long)len * 2ul;
        far_copy(K2_TEXT_ADDR  + dst_off, (far_t)fill_t, bytes);
        far_copy(K2_COLOR_ADDR + dst_off, (far_t)fill_c, bytes);
    }
    k2_cursor_resume();
}

/* --------- get the current video mode -------- */
void get_videomode(void)
{
    videomode();
}

/* --------- scroll the window using 65816 hardware mvn (far_copy) ---------- */
void scroll_window(WINDOW wnd, RECT rc, int d)
{
    int top = RectTop(rc);
    int bot = RectBottom(rc);
    int lf  = RectLeft(rc);
    int rt  = RectRight(rc);
    int y, x, width;
    uint16_t colw;
    unsigned long bytes;

    if (top >= bot)
        return;
    if (lf < 0) lf = 0;
    if (rt >= SCREENWIDTH) rt = SCREENWIDTH - 1;
    if (top < 0) top = 0;
    if (bot >= SCREENHEIGHT) bot = SCREENHEIGHT - 1;

    width = rt - lf + 1;
    bytes = (unsigned long)width * 2ul;
    colw = K2_COL_WORD(WndForeground(wnd), WndBackground(wnd));

    k2_cursor_suspend();

    if (d) {
        /* Scroll up: copy row y+1 -> y (dst < src, safe for far_copy/mvn) */
        for (y = top; y < bot; y++) {
            unsigned long dst_off = ((unsigned long)row_off[y] + (unsigned long)lf) * 2ul;
            unsigned long src_off = ((unsigned long)row_off[y + 1] + (unsigned long)lf) * 2ul;
            far_copy(K2_TEXT_ADDR  + dst_off, K2_TEXT_ADDR  + src_off, bytes);
            far_copy(K2_COLOR_ADDR + dst_off, K2_COLOR_ADDR + src_off, bytes);
        }
        {
            unsigned base = row_off[bot] + (unsigned)lf;
            for (x = 0; x < width; x++) {
                k2_text_mem[base + (unsigned)x]  = ' ';
                k2_color_mem[base + (unsigned)x] = colw;
            }
        }
    } else {
        /* Scroll down: copy row y-1 -> y (use scratch row buffer since dst > src) */
        static uint16_t s_tbuf[80];
        static uint16_t s_cbuf[80];
        for (y = bot; y > top; y--) {
            unsigned long dst_off = ((unsigned long)row_off[y] + (unsigned long)lf) * 2ul;
            unsigned long src_off = ((unsigned long)row_off[y - 1] + (unsigned long)lf) * 2ul;
            far_copy((far_t)s_tbuf, K2_TEXT_ADDR  + src_off, bytes);
            far_copy((far_t)s_cbuf, K2_COLOR_ADDR + src_off, bytes);
            far_copy(K2_TEXT_ADDR  + dst_off, (far_t)s_tbuf, bytes);
            far_copy(K2_COLOR_ADDR + dst_off, (far_t)s_cbuf, bytes);
        }
        {
            unsigned base = row_off[top] + (unsigned)lf;
            for (x = 0; x < width; x++) {
                k2_text_mem[base + (unsigned)x]  = ' ';
                k2_color_mem[base + (unsigned)x] = colw;
            }
        }
    }

    k2_cursor_resume();
}
