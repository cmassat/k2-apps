/* bash build.sh --test-performance. Compare frames at fixed emulator steps. */
#define main editor_main
#include "../src/edit.c"
#undef main
#define CHECK(test) do { if (!(test)) { init_text(); printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
static struct window doc;
static char word[640];

int main(void)
{
    WINDOW wnd = &doc;
    unsigned start, load, typing, split, paste, i;
    if (setjmp(AllocError)) {
        init_text();
        puts("FAIL allocation");
        return 1;
    }
    k2_edit_init();
    CHECK(k2_sd_ok());
    cfg.ScreenLines = SCREENHEIGHT;
    CHECK(init_messages());
    wnd->Class = EDITBOX;
    wnd->wndproc = EditBoxProc;
    wnd->attrib = MULTILINE;
    wnd->MaxTextLength = MAXTEXTLEN + 1;
    wnd->wd = 80;
    wnd->ht = 20;
    wnd->InsertMode = TRUE;
    wnd->extension = "/BENCH.TXT";
    SendMessage(wnd, CLEARTEXT, 0, 0);
    start = frame_count();
    CHECK(LoadFile(wnd));
    load = frame_count() - start;
    CHECK(wnd->wlines == 128 && strlen((char *)wnd->text) == 8192);
    CaptureKeyboard = inFocus = wnd;
    start = frame_count();
    for (i = 0; i < 6; i++)
        SendMessage(wnd, KEYBOARD, 'z', 0);
    typing = frame_count() - start;
    CHECK(wnd->CurrCol == 6 && wnd->TextPointers[127] == 8134);
    wnd->wtop = wnd->CurrLine = 127;
    wnd->CurrCol = 63;
    start = frame_count();
    for (i = 0; i < 6; i++)
        SendMessage(wnd, KEYBOARD, '\r', 0);
    split = frame_count() - start;
    CHECK(wnd->wlines == 134 && wnd->TextPointers[133] == 8203);
    wnd->wtop = wnd->CurrLine = wnd->CurrCol = wnd->WndRow = 0;
    wnd->WordWrapMode = TRUE;
    memset(word, 'a', sizeof(word));
    start = frame_count();
    CHECK(PasteText(wnd, word, sizeof(word)));
    paste = frame_count() - start;
    CHECK(*CurrChar == 'z' && wnd->wlines == 142);
    CHECK(wnd->TextPointers[141] == 8851 && wnd->text[8852] == 0);

    /* Split a widest line with both earlier and later rows. */
    SendMessage(wnd, SETTEXT, (PARAM)"ab\n12345678\nend", 0);
    wnd->CurrLine = wnd->WndRow = 1;
    wnd->CurrCol = 4;
    SendMessage(wnd, KEYBOARD, '\r', 0);
    CHECK(!strcmp((char *)wnd->text, "ab\n1234\n5678\nend"));
    CHECK(wnd->textwidth == 4 && wnd->wlines == 4 && wnd->TextPointers[3] == 13);
    CHECK(wnd->CurrLine == 2 && wnd->CurrCol == 0);

    /* More hard breaks than the first line has columns, plus a soft break. */
    SendMessage(wnd, SETTEXT, (PARAM)"tail\n", 0);
    wnd->wd = 5;
    CHECK(PasteText(wnd, "ab cdefghijklmnopqrstuvwxyz", 27));
    CHECK(!strcmp((char *)wnd->text, "ab\ncdef\nghij\nklmn\nopqr\nstuv\nwxyz\ntail\n"));
    CHECK(*CurrChar == 't' && wnd->CurrLine == 7 && !wnd->CurrCol);

    /* Cross the signed offset boundary and split the unterminated last row. */
    SendMessage(wnd, CLEARTEXT, 0, 0);
    wnd->extension = "/LARGE.TXT";
    wnd->wd = 80;
    CHECK(LoadFile(wnd));
    CHECK(wnd->wlines == 1000 && wnd->TextPointers[999] == 64935U);
    wnd->wtop = wnd->CurrLine = 999;
    wnd->CurrCol = 30;
    SendMessage(wnd, KEYBOARD, '\r', 0);
    CHECK(wnd->wlines == 1001 && wnd->TextPointers[1000] == 64966U);
    CHECK(wnd->text[64965U] == '\n' && wnd->text[64999U] == 'y' && !wnd->text[65000U]);
    CHECK(TextLineNumber(wnd, (char *)wnd->text + 64999U) == 1000);
    init_text();
    printf("LOAD %u TYPE %u ENTER %u PASTE %u\n", load, typing, split, paste);
    puts("PERFORMANCE PASSED");
    return 0;
}
