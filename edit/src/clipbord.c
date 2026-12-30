/* ----------- clipbord.c ------------ */
#include "dflat.h"

char *Clipboard;
unsigned ClipboardLength;

static BOOL CopyBytes(const char *text, unsigned len)
{
    char *next;
    if (!len)
        return FALSE;
    next = k2_document_realloc(Clipboard, len);
    if (!next) {
        MemoryWarning();
        return FALSE;
    }
    Clipboard = next;
    ClipboardLength = len;
    memmove(Clipboard, text, len);
    return TRUE;
}

void CopyTextToClipboard(char *text)
{
    CopyBytes(text, strlen(text));
}

BOOL CopyToClipboard(WINDOW wnd)
{
    if (TextBlockMarked(wnd)) {
        char *bb = (char *)TextBlockBegin(wnd);
        char *be = (char *)TextBlockEnd(wnd);
        return bb < be ? CopyBytes(bb, (unsigned)(be - bb))
                       : CopyBytes(be, (unsigned)(bb - be));
    }
    return FALSE;
}

void ClearClipboard(void)
{
    if (Clipboard != NULL)  {
        free(Clipboard);
        Clipboard = NULL;
        ClipboardLength = 0;
    }
}


/* Run once to size the index and text, then again to apply the breaks.
   A hard break inserts a byte, a soft break replaces an existing space. */
static unsigned WrapPaste(unsigned char *text, unsigned start, unsigned target,
                          int width, unsigned long *length, unsigned long *lines,
                          BOOL apply, unsigned gap)
{
    unsigned pos = start, cursor = target, copied = start;
    unsigned char *src = text + gap, *dst = text;
    /* Make room for every hard break with one shift. Read in original
       coordinates and copy completed spans back as the gap closes. */
    if (gap)
        memmove(src + start, text + start, *length - start + 1);
    while (pos < target && src[pos]) {
        unsigned first = pos, space = first;
        while (src[pos] && src[pos] != '\n' && pos - first < width) {
            if (src[pos] == ' ')
                space = pos;
            pos++;
        }
        if (src[pos] == '\n')
            pos++;
        else if (src[pos]) {
            (*lines)++;
            if (space > first) {
                if (apply)
                    src[space] = '\n';
                pos = space + 1;
            } else {
                if (apply) {
                    memmove(dst + copied, src + copied, pos - copied);
                    dst[pos] = '\n';
                    copied = pos;
                    dst++;
                    if (pos <= target)
                        cursor++;
                }
                (*length)++;
            }
        }
    }
    return cursor;
}

BOOL PasteText(WINDOW wnd, char *SaveTo, unsigned len)
{
    unsigned off, i, start, target;
    unsigned long plen, lines, col;
    int ch = ClientHeight(wnd), cw = ClientWidth(wnd);
    BOOL wrap = isMultiLine(wnd) && (wnd->WordWrapMode || cfg.WordWrap) && cw > 2;
    if (!SaveTo || !len)
        return FALSE;
    plen = (unsigned long)strlen((char *)wnd->text) + len;
    if (plen >= wnd->MaxTextLength) {
        beep();
        return FALSE;
    }
    off = (unsigned)((char *)CurrChar - (char *)wnd->text);
    start = off - wnd->CurrCol;
    target = off + len;
    lines = wnd->wlines ? wnd->wlines : 1;
    col = wnd->CurrCol;
    for (i = 0; i < len; i++) {
        if (SaveTo[i] == '\n') {
            lines++;
            col = 0;
        } else if (++col > 32767UL) {
            beep();
            return FALSE;
        }
    }
    for (i = off; wnd->text[i] && wnd->text[i] != '\n'; i++)
        col++;
    if (lines > 32767UL || col > 32767UL) {
        beep();
        return FALSE;
    }
    if (plen + 1 > wnd->textlen) {
        unsigned char *next = k2_document_realloc(wnd->text, plen + 3);
        if (!next) {
            MemoryWarning();
            return FALSE;
        }
        wnd->text = next;
        wnd->textlen = plen + 1;
    }
    memmove(wnd->text + target, wnd->text + off, plen - target + 1);
    memmove(wnd->text + off, SaveTo, len);
    {
        unsigned long needed = plen, rows = lines;
        unsigned char *next = wnd->text;
        if (wrap)
            WrapPaste(wnd->text, start, target, cw - 1, &needed, &rows, FALSE, 0);
        if (needed >= wnd->MaxTextLength || rows > 32767UL || !ReserveLines(wnd, rows))
            next = NULL;
        else if (needed + 1 > wnd->textlen)
            next = k2_document_realloc(wnd->text, needed + 3);
        if (!next) {
            /* No breaks have been applied yet, so undo just the insertion. */
            memmove(wnd->text + off, wnd->text + target, plen - target + 1);
            if (needed >= wnd->MaxTextLength || rows > 32767UL)
                beep();
            else
                MemoryWarning();
            return FALSE;
        }
        wnd->text = next;
        if (needed + 1 > wnd->textlen)
            wnd->textlen = needed + 1;
        if (wrap)
            target = WrapPaste(wnd->text, start, target, cw - 1, &plen, &lines,
                               TRUE, (unsigned)(needed - plen));
    }
    BuildTextPointers(wnd);
    {
        int ln = TextLineNumber(wnd, (char *)wnd->text + target);
        if (ln < 0) ln = 0;
        if (wnd->wlines > 0 && ln >= wnd->wlines)
            ln = wnd->wlines - 1;
        wnd->CurrLine = ln;
        wnd->CurrCol = (int)(target - wnd->TextPointers[ln]);
        if (wnd->CurrLine < wnd->wtop)
            wnd->wtop = wnd->CurrLine;
        else if (ch > 0 && wnd->CurrLine >= wnd->wtop + ch)
            wnd->wtop = wnd->CurrLine - ch + 1;
        wnd->WndRow = wnd->CurrLine - wnd->wtop;
        if (wnd->CurrCol < wnd->wleft)
            wnd->wleft = wnd->CurrCol;
        else if (cw > 0 && wnd->CurrCol - wnd->wleft >= cw)
            wnd->wleft = wnd->CurrCol - cw + 1;
    }
    wnd->TextChanged = TRUE;
    return TRUE;
}

/* NEW 7/2005 - not actually clipboard related but editbox.c is */
/* already tooo long anyway ;-) In-place text section stuff...  */
/* toupper/tolower: see ctype.h  -  do they support COUNTRY...? */

void UpCaseMarked(WINDOW wnd)
{
    if (TextBlockMarked(wnd))    {
        char *bb = TextBlockBegin(wnd);	/* near pointers */
        char *be = TextBlockEnd(wnd);	/* near pointers */
        if (bb >= be) {
            bb = TextBlockEnd(wnd);	/* sic! */
            be = TextBlockBegin(wnd);	/* sic! */
        }
        while (bb < be) {
            char converted = toupper((unsigned char)*bb);
            if (*bb != converted) {
                *bb = converted;
                wnd->TextChanged = TRUE;
            }
            bb++;
        }
    }
}

void DownCaseMarked(WINDOW wnd)
{
    if (TextBlockMarked(wnd))    {
        char *bb = TextBlockBegin(wnd);	/* near pointers */
        char *be = TextBlockEnd(wnd);	/* near pointers */
        if (bb >= be) {
            bb = TextBlockEnd(wnd);	/* sic! */
            be = TextBlockBegin(wnd);	/* sic! */
        }
        while (bb < be) {
            char converted = tolower((unsigned char)*bb);
            if (*bb != converted) {
                *bb = converted;
                wnd->TextChanged = TRUE;
            }
            bb++;
        }
    }
}

void StatsForMarked(WINDOW wnd, unsigned *bytes, unsigned *words, unsigned *lines)
{
    bytes[0] = words[0] = lines[0] = 0;
    if (TextBlockMarked(wnd))    {
    	int inWord = 0;
        char *bb = TextBlockBegin(wnd);	/* near pointers */
        char *be = TextBlockEnd(wnd);	/* near pointers */
        if (bb >= be) {
            bb = TextBlockEnd(wnd);	/* sic! */
            be = TextBlockBegin(wnd);	/* sic! */
        }
        while (bb < be) {
           char c = bb[0];
           if (c == '\n') lines[0]++;
           if (isspace(c)) {
           	if (inWord) words[0]++;
           	inWord = 0;
           } else {
           	inWord = 1;
           }
           bytes[0]++;
           bb++;
        }
        if (inWord) words[0]++;
    }
}

