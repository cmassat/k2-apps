/* bash build.sh --test-wheel. The emulator's mouse turns its wheel at its frames 330
   (2 down), 390 (1 up), 800 (2 down, over a dialog) and 1000 and 1030 (14 down each). This program's
   count is about 10 behind. Print Setup takes some 300 frames to open. */
#define main editor_main
#include "../src/edit.c"
#undef main
void WheelScroll(int turned);

static int failed, inDialog = -1;
static unsigned ready, closed;
static WINDOW doc;

#define CHECK(test) do { if (!(test) && !failed) failed = __LINE__; } while (0)

static void RunTo(unsigned frame)
{
    while (frame_count() < frame)
        dispatch_message();
}

/* The number of the line that the screen shows in this row */
static int Shown(WINDOW wnd, int row)
{
    int i, n = 0;
    for (i = 5; i < 8; i++)
        n = n * 10 + videochar(GetClientLeft(wnd) + i, GetClientTop(wnd) + row) - '0';
    return n;
}

static int Drive(WINDOW wnd, MESSAGE msg, PARAM p1, PARAM p2)
{
    if (msg == CLOCKTICK || msg == MOUSE_MOVED)
        return TRUE;
    if (msg == INITIATE_DIALOG) {
        RunTo(840);
        inDialog = doc->wtop;
        CHECK(!k2_take_wheel());        /* it came, and was used up */
        PostMessage(wnd, KEYBOARD, ESC, 0);
    }
    return PrintSetupProc(wnd, msg, p1, p2);
}

int main(void)
{
    static char text[2000];
    WINDOW app;
    int i;
    k2_edit_init();
    cfg.ScreenLines = SCREENHEIGHT;
    if (!init_messages() || setjmp(AllocError)) {
        init_text();
        puts("FAIL allocation");
        return 1;
    }
    app = CreateWindow(APPLICATION, "Wheel test", 0, 0, -1, -1, &MainMenu,
                       NULL, MemoPadProc, MOVEABLE | SIZEABLE | HASSTATUSBAR);
    SendMessage(app, SETFOCUS, TRUE, 0);
    NewFile(app, NULL);
    doc = inFocus;
    for (i = 0; i < 100; i++)
        sprintf(text + 15 * i, "line %03d text.\n", i);
    SendMessage(doc, SETTEXT, (PARAM)text, 0);
    SendMessage(doc, MAXIMIZE, 0, 0);
    SendMessage(doc, PAINT, 0, 0);
    ready = frame_count();
    CHECK(ready < 310);     /* or the reports come too early */
    RunTo(360);
    CHECK(doc->wtop == 6 && doc->CurrLine == 6);
    CHECK(Shown(doc, 0) == 6 && Shown(doc, 1) == 7);
    CHECK(Shown(doc, ClientHeight(doc) - 1) == 6 + ClientHeight(doc) - 1);
    CHECK(strstr((char *)GetText(app->StatusBar), "Line:    7") != NULL);
    RunTo(420);
    CHECK(doc->wtop == 3 && !doc->TextChanged);
    DialogBox(app, &PrintSetup, TRUE, Drive);
    closed = frame_count();
    CHECK(closed < 980);
    CHECK(inDialog == 3 && doc->wtop == 3);
    CHECK(cfg.LeftMargin == 6);
    RunTo(1150);
    CHECK(doc->wtop == doc->wlines - ClientHeight(doc));    /* stops at the end */
    CHECK(doc->CurrLine >= doc->wtop && doc->CurrLine < doc->wlines);
    i = doc->wtop;

    /* A window behind another one scrolls too, and shows it. */
    SendMessage(app, SETFOCUS, TRUE, 0);
    CHECK(inFocus != doc);
    WheelScroll(-1);
    CHECK(doc->wtop == i - 3 && Shown(doc, 0) == i - 3 && !WheelScrolling);
    mouse_use_wheel(false);
    init_text();
    if (failed)
        printf("FAIL line %d: top %d, in dialog %d, ready %u, closed %u\n", failed, i, inDialog, ready, closed);
    else
        puts("WHEEL PASSED");
    return failed != 0;
}
