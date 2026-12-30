/* ---------------- search.c ------------- */
#include "dflat.h"

extern DBOX SearchTextDB;
extern DBOX ReplaceTextDB;
static DBOX *lastDialog;
static BOOL matchCase = TRUE;

/* Preserve the editor's convention that a space can match a line break. */
static BOOL Matches(const unsigned char *text, const char *query)
{
    while (*query) {
        int a = (unsigned char)*query++;
        int b = *text++;
        if (!b)
            return FALSE;
        if (b == '\n') {
            /* Only an internal line break separates words. The trailing
               newline has no following row for a selection endpoint. */
            if (!*text)
                return FALSE;
            b = ' ';
        }
        if (matchCase ? a != b : tolower(a) != tolower(b))
            return FALSE;
    }
    return TRUE;
}

/* Keep offsets unsigned: the second half of a document is above INT_MAX. */
static void ShowMatch(WINDOW wnd, unsigned start, unsigned size)
{
    char *text = (char *)wnd->text;
    int line;

    ClearTextBlock(wnd);
    if (!size && start && !text[start] && text[start-1] == '\n')
        start--;  /* No indexed empty row after a trailing newline. */
    line = wnd->wlines ? TextLineNumber(wnd, text + start) : 0;
    wnd->CurrLine = line;
    wnd->CurrCol = start - wnd->TextPointers[line];
    if (size) {
        unsigned end = start + size;
        int last = TextLineNumber(wnd, text + end);
        MarkTextBlock(wnd, line, wnd->CurrCol, last, end - wnd->TextPointers[last]);
    }
    if (line < wnd->wtop || line - wnd->wtop >= ClientHeight(wnd))
        wnd->wtop = line;
    wnd->WndRow = line - wnd->wtop;
    if (WndCol < 0 || WndCol >= ClientWidth(wnd))
        wnd->wleft = wnd->CurrCol;
    SendMessage(wnd, PAINT, 0, 0);
    SendMessage(wnd, KEYBOARD_CURSOR, WndCol, wnd->WndRow);
}

/* Single-line replacement fields cannot add rows. Check the full result
   before changing any bytes, including lines joined by a space match. */
static BOOL ReplaceMatches(WINDOW wnd, unsigned first, const char *query,
                           const char *replacement, BOOL all)
{
    unsigned oldlen = strlen(query), newlen = strlen(replacement);
    unsigned length = strlen((char *)wnd->text);
    unsigned long result = length, col = 0;
    unsigned i = first, cursor = first;
    unsigned char *src, *dst;
    BOOL changed = FALSE;

    if (!oldlen || first >= length || TestAttribute(wnd, READONLY))
        return FALSE;
    if (strchr(replacement, '\n')) {
        ErrorMessage("Replacement must be a single line.");
        return FALSE;
    }
    while (i && wnd->text[i-1] != '\n')
        i--;
    col = first - i;
    i = first;
    while (i < length) {
        if ((all || i == first) && Matches(wnd->text + i, query)) {
            if (oldlen != newlen || memcmp(wnd->text + i, replacement, oldlen))
                changed = TRUE;
            result = result - oldlen + newlen;
            if (result >= wnd->MaxTextLength) {
                ErrorMessage("Replacement exceeds the document limit.");
                return FALSE;
            }
            col += newlen;
            i += oldlen;
        } else if (wnd->text[i++] == '\n') {
            if (!all)
                break;
            col = 0;
        } else {
            col++;
        }
        if (col > 32767UL) {
            ErrorMessage("Replacement would make a line too long.");
            return FALSE;
        }
    }

    if (result + 1 > wnd->textlen) {
        unsigned char *next = k2_document_realloc(wnd->text, result + 3);
        if (!next) {
            MemoryWarning();
            return FALSE;
        }
        wnd->text = next;
        wnd->textlen = result + 1;
    }

    /* Shift the unread suffix once for expansion. The write pointer can
       then advance without overwriting input or searching inserted text. */
    dst = src = wnd->text + first;
    if (result > length) {
        src += result - length;
        memmove(src, dst, length - first + 1);
    }
    while (*src) {
        if (Matches(src, query)) {
            src += oldlen;
            memcpy(dst, replacement, newlen);
            dst += newlen;
            cursor = (unsigned)(dst - wnd->text);
            if (!all) {
                memmove(dst, src, strlen((char *)src) + 1);
                break;
            }
        } else {
            *dst++ = *src++;
        }
    }
    /* Cursor navigation can look one byte beyond the end of text. */
    wnd->text[result] = 0;
    wnd->text[result + 1] = 0;
    if (changed) {
        wnd->TextChanged = TRUE;
        BuildTextPointers(wnd);
    }
    ShowMatch(wnd, cursor, 0);
    return TRUE;
}

static void SearchTextBox(WINDOW wnd, BOOL next)
{
    const char *query = GetEditBoxText(lastDialog, ID_SEARCHFOR);
    BOOL replacing = lastDialog == &ReplaceTextDB;
    BOOL all = replacing && CheckBoxSetting(lastDialog, ID_REPLACEALL);
    unsigned size, pos, len = strlen((char *)wnd->text);

    if (!query || !*query || strchr(query, '\n')) {
        ErrorMessage("Enter a single line of text to find.");
        return;
    }
    size = strlen(query);
    if (!len || wnd->CurrLine < 0 || wnd->CurrLine >= wnd->wlines) {
        MessageBox("Edit", "Edit was unable to find a match");
        return;
    }
    pos = (unsigned)(CurrChar - wnd->text);
    /* Skip only a still-selected match at this cursor. A previous window's
       match length must never advance a different document's cursor. */
    if (next && pos < len && size <= len - pos &&
        wnd->BlkBegLine == wnd->CurrLine && wnd->BlkBegCol == wnd->CurrCol &&
        wnd->BlkEndLine >= 0 && wnd->BlkEndLine < wnd->wlines &&
        (unsigned long)wnd->TextPointers[wnd->BlkEndLine] + wnd->BlkEndCol == pos + size &&
        Matches(wnd->text + pos, query))
        pos += size;

    while (pos < len && !Matches(wnd->text + pos, query))
        pos++;
    if (pos >= len) {
        MessageBox("Edit", "Edit was unable to find a match");
        return;
    }

    /* F3 can continue prompted replacements, but never repeat Replace All. */
    if (TestAttribute(wnd, READONLY) || (all && next))
        replacing = FALSE;
    if (!replacing || !all)
        ShowMatch(wnd, pos, size);
    if (replacing && (all || YesNoBox("Replace the text?"))) {
        const char *replacement = GetEditBoxText(lastDialog, ID_REPLACEWITH);
        ReplaceMatches(wnd, pos, query, replacement ? replacement : "", all);
    }
}

static void SearchDialog(WINDOW wnd, DBOX *db)
{
    ControlSetting(db, ID_MATCHCASE, CHECKBOX, matchCase ? ON : OFF);
    if (DialogBox(NULL, db, TRUE, NULL)) {
        lastDialog = db;
        matchCase = CheckBoxSetting(db, ID_MATCHCASE);
        SearchTextBox(wnd, FALSE);
    }
}

void ReplaceText(WINDOW wnd)
{
    if (!TestAttribute(wnd, READONLY))
        SearchDialog(wnd, &ReplaceTextDB);
}

void SearchText(WINDOW wnd)
{
    SearchDialog(wnd, &SearchTextDB);
}

void SearchNext(WINDOW wnd)
{
    if (lastDialog)
        SearchTextBox(wnd, TRUE);
    else
        SearchText(wnd);
}
