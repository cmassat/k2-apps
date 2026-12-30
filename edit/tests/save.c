/* bash build.sh --test-save. Script the chosen path and user keypress,
   retaining the actual confirmation dialog, document windows and FAT driver. */
#include "dflat.h"

static char *destination;
static int prompts, errors, answer;
static BOOL defaultNo = TRUE;

static int Respond(WINDOW wnd, MESSAGE msg, PARAM p1, PARAM p2)
{
    if (msg == INITIATE_DIALOG) {
        prompts++;
        if (!inFocus || GetControl(inFocus)->command != ID_CANCEL)
            defaultNo = FALSE;
        PostMessage(answer == '\r' ? inFocus : wnd, KEYBOARD, answer, 0);
    }
    return YesNoBoxProc(wnd, msg, p1, p2);
}

#undef ErrorMessage
#define ErrorMessage(msg) (++errors)
#define SaveAsDialogBox(filter,spec,path) (destination && strcpy(path, destination))
#define YesNoBoxProc Respond
#define main editor_main
#include "../src/edit.c"
#undef main

#define CHECK(test) do { if (!(test)) { init_text(); printf("FAIL line %d\n", __LINE__); return 1; } } while (0)

static BOOL contents(const char *path, const char *expected)
{
    char data[32];
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return FALSE;
    size_t n = fread(data, 1, sizeof(data), fp);
    fclose(fp);
    return n == strlen(expected) && !memcmp(data, expected, n);
}

int main(void)
{
    WINDOW app, doc, other;
    k2_edit_init();
    CHECK(k2_sd_ok());
    cfg.ScreenLines = SCREENHEIGHT;
    CHECK(init_messages());
    if (setjmp(AllocError)) {
        init_text();
        puts("FAIL allocation");
        return 1;
    }
    app = CreateWindow(APPLICATION, "Save test", 0, 0, -1, -1, &MainMenu,
                       NULL, MemoPadProc, MOVEABLE | SIZEABLE | HASSTATUSBAR);
    SendMessage(app, SETFOCUS, TRUE, 0);
    NewFile(app, NULL);
    doc = inFocus;
    SendMessage(doc, SETTEXT, (PARAM)"edited", 0);
    doc->TextChanged = TRUE;

    destination = "/existing.txt";
    answer = '\r';
    SaveFile(doc, FALSE);
    CHECK(prompts == 1 && defaultNo && doc->TextChanged && !doc->extension);
    CHECK(contents(destination, "original"));

    destination = "/new.txt";
    SaveFile(doc, FALSE);
    CHECK(prompts == 1 && !doc->TextChanged && contents(destination, "edited"));
    SendMessage(doc, SETTEXT, (PARAM)"updated", 0);
    doc->TextChanged = TRUE;
    destination = "/EXISTING.TXT";
    answer = ESC;
    SaveFile(doc, TRUE);
    CHECK(prompts == 2 && contents(destination, "original"));
    CHECK(!strcmp(doc->extension, "/new.txt") && doc->TextChanged);
    CHECK(!strcmp(GetTitle(doc), "new.txt"));
    destination = "/missing/file.txt";
    SaveFile(doc, TRUE);
    CHECK(errors == 1 && prompts == 2 && doc->TextChanged);
    destination = "/EXISTING.TXT";
    answer = 'y';
    SaveFile(doc, TRUE);
    CHECK(prompts == 3 && !doc->TextChanged && contents(destination, "updated"));
    CHECK(!strcmp(doc->extension, destination));
    SendMessage(doc, SETTEXT, (PARAM)"ordinary", 0);
    doc->TextChanged = TRUE;
    SaveFile(doc, FALSE);
    CHECK(prompts == 3 && !doc->TextChanged && contents(destination, "ordinary"));

    /* The short name EXISTING.TXT must not mask a distinct long filename. */
    destination = "/existing-long.txt";
    SaveFile(doc, TRUE);
    CHECK(prompts == 3 && !strcmp(doc->extension, destination));
    CHECK(contents(destination, "ordinary"));
    CHECK(contents("/EXISTING.TXT", "ordinary"));
    answer = 'n';
    SaveFile(doc, TRUE);
    CHECK(prompts == 4 && !doc->TextChanged);

    NewFile(app, NULL);
    other = inFocus;
    SendMessage(other, SETTEXT, (PARAM)"other", 0);
    other->TextChanged = TRUE;
    destination = "/EXISTING-LONG.TXT";
    SaveFile(other, TRUE);
    CHECK(errors == 2 && prompts == 4 && other->TextChanged && !other->extension);
    CHECK(contents(destination, "ordinary"));
    destination = "/OTHER/EXISTING-LONG.TXT";
    SaveFile(other, TRUE);
    CHECK(!other->TextChanged && contents(destination, "other"));
    CHECK(prompts == 4 && errors == 2);
    init_text();
    puts("SAVE PASSED");
    return 0;
}
