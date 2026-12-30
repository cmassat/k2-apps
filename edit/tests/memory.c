/* bash build.sh --test-memory: use the real 65816 allocator and window code.
   Only the keypress acknowledging each warning is simulated. */
#define main editor_main
#include "../src/edit.c"
#undef main
#include "../src/fileopen.c"
static unsigned warnings;
#define getkey() (++warnings)
#include "../src/dfalloc.c"
#undef getkey

#define CHECK(test) do { if (!(test)) { init_text(); printf("FAIL line %d %s\n", __LINE__, #test); return 1; } } while (0)

static void *blocks[80];
static struct window doc;
static char many[4096];

int main(void)
{
    unsigned n = 0;
    void *ui;
    WINDOW wnd = &doc;
    init_text();
    if (setjmp(AllocError)) {
        puts("FAIL unexpected UI allocation");
        return 1;
    }
    wnd->Class = EDITBOX;
    wnd->attrib = MULTILINE;
    wnd->wd = 10;
    wnd->ht = 8;
    wnd->MaxTextLength = MAXTEXTLEN + 1;
    wnd->textlen = 128;
    wnd->text = malloc(130);
    strcpy((char *)wnd->text, "keep\n");
    ClearTextPointers(wnd);
    BuildTextPointers(wnd);
    CopyTextToClipboard("ok");
    memset(many, 'x', sizeof(many)-1);
    while (n < 80 && (blocks[n] = k2_document_realloc(NULL, 4096)) != NULL)
        n++;
    CHECK(n > 40 && n < 80 && !k2_can_open_document());
    CHECK(!PasteText(wnd, many, sizeof(many)-1));
    CHECK(!strcmp((char *)wnd->text, "keep\n") && !wnd->TextChanged);
    CopyTextToClipboard(many);
    CHECK(ClipboardLength == 2 && !memcmp(Clipboard, "ok", 2));
    CHECK(!ReserveLines(wnd, 5000) && wnd->TextPointers[0] == 0);
    CHECK(warnings == 2);
    /* Leave room for the insertion but force the new line index to fail. */
    {
        void *last[80];
        unsigned j = 0;
        while (j < 80 && (last[j] = k2_document_realloc(NULL, 64)) != NULL)
            j++;
        CHECK(j < 80);
        memset(many, '\n', 110);
        CHECK(!PasteText(wnd, many, 110));
        CHECK(warnings == 3 && !strcmp((char *)wnd->text, "keep\n"));
        CHECK(!wnd->TextChanged && wnd->wlines == 1 && wnd->CurrCol == 0);
        while (j)
            free(last[--j]);
    }
    ui = malloc(60000U);
    CHECK(ui != NULL);
    free(ui);
    while (n)
        free(blocks[--n]);
    CHECK(k2_can_open_document());
    wnd->WordWrapMode = TRUE;
    CHECK(PasteText(wnd, "123456789012", 12));
    CHECK(!strcmp((char *)wnd->text, "123456789\n012keep\n"));
    CHECK(wnd->TextChanged && wnd->wlines == 2 && wnd->TextPointers[1] == 10);
    CHECK(ReserveLines(wnd, 32767UL));
    free(wnd->TextPointers);
    free(wnd->text);
    ClearClipboard();
    /* Exercise creation, editing, and close through the real window chain. */
    {
        WINDOW app, pad, other;
        cfg.ScreenLines = SCREENHEIGHT;
        CHECK(init_messages());
        app = CreateWindow(APPLICATION, "Memory", 0, 0, -1, -1, &MainMenu,
                           NULL, MemoPadProc, MOVEABLE | SIZEABLE | HASSTATUSBAR);
        SendMessage(app, SETFOCUS, TRUE, 0);
        NewFile(app, NULL);
        pad = inFocus;
        CHECK(pad && GetClass(pad) == EDITBOX);
        SendMessage(pad, KEYBOARD, 'x', 0);
        CHECK(pad->TextChanged && pad->text[0] == 'x');
        NewFile(app, NULL);
        other = inFocus;
        CHECK(other && other != pad && GetClass(other) == EDITBOX);
        other->DeletedText = k2_document_realloc(NULL, 60000U);
        CHECK(other->DeletedText != NULL);
        other->DeletedLength = 60000U;
        while (n < 80 && (blocks[n] = k2_document_realloc(NULL, 4096)) != NULL)
            n++;
        CHECK(!k2_can_open_document());
        NewFile(app, NULL);
        CHECK(inFocus == other && warnings == 4);
        memset(many, 'z', sizeof(many)-1);
        CHECK(!k2_document_realloc(NULL, 4096));
        CHECK(pad->textlen < 1024 && pad->text[0] == 'x');
        CHECK(!PasteText(pad, many, sizeof(many)-1));
        CHECK(pad->TextChanged && !strcmp((char *)pad->text, "x\n"));
        SendMessage(other, CLOSE_WINDOW, 0, 0);
        CHECK(k2_can_open_document());
        CHECK(PasteText(pad, many, sizeof(many)-1));
        CHECK(pad->text[0] == 'x' && pad->text[1] == 'z');
        while (n)
            free(blocks[--n]);
        pad->TextChanged = FALSE;
        SendMessage(pad, CLOSE_WINDOW, 0, 0);
        CHECK(k2_can_open_document());
    }
    /* Route a mouse selection through the file dialog and its limited edit
       control. Use two rows so the initial selection cannot pass the test. */
    for (int keyboard = 0; keyboard < 2; keyboard++) {
        WINDOW dlg = CreateWindow(DIALOG, FileOpen.dwnd.title, -1, -1,
                                  FileOpen.dwnd.h, FileOpen.dwnd.w,
                                  &FileOpen, NULL, DlgFnOpen, SAVESELF);
        WINDOW list = FindCommand(&FileOpen, ID_FILES, LISTBOX)->wnd;
        char name[MAXPATH + 1];
        dlg->Modal = TRUE;
        SendMessage(dlg, SETFOCUS, TRUE, 0);
        SendMessage(list, ADDTEXT, (PARAM)"first.txt", 0);
        SendMessage(list, ADDTEXT, (PARAM)"second.txt", 0);
        SendMessage(list, SETFOCUS, TRUE, 0);
        SendMessage(list, LEFT_BUTTON, GetLeft(list)+1, GetTop(list)+2);
        SendMessage(list, BUTTON_RELEASED, 0, 0);
        GetItemText(dlg, ID_FILENAME, name, MAXPATH);
        CHECK(!strcmp(name, "second.txt"));
        if (keyboard)
            SendMessage(list, KEYBOARD, '\r', 0);
        else
            SendMessage(list, DOUBLE_CLICK, GetLeft(list)+1, GetTop(list)+2);
        CHECK(dlg->ReturnCode == ID_OK && !strcmp(SelectedPath, "/second.txt"));
        SendMessage(dlg, CLOSE_WINDOW, TRUE, 0);
    }
    init_text();
    puts("MEMORY PASSED");
    return 0;
}
