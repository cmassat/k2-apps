/* bash build.sh --test-search. Drive the dialog choices without a keyboard. */
#define main editor_main
#include "../src/edit.c"
#undef main

static BOOL accept = TRUE, confirm = TRUE, failGrowth;
static unsigned errors, misses, prompts, warnings;
static void *grow(void *ptr, size_t bytes)
{
    return failGrowth ? NULL : k2_document_realloc(ptr, bytes);
}

#undef ErrorMessage
#undef MessageBox
#undef YesNoBox
#define ErrorMessage(msg) (++errors)
#define MessageBox(title,msg) (++misses)
#define YesNoBox(msg) (++prompts, confirm)
#define DialogBox(parent,db,modal,proc) accept
#define MemoryWarning() (++warnings)
#define k2_document_realloc grow
#include "../src/search.c"
#undef k2_document_realloc

#define CHECK(test) do { if (!(test)) { printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
static struct window one, two;
static char large[MAXTEXTLEN + 1];

static void document(WINDOW wnd, char *text)
{
    wnd->Class = EDITBOX;
    wnd->wndproc = EditBoxProc;
    wnd->attrib = MULTILINE;
    wnd->MaxTextLength = MAXTEXTLEN + 1;
    wnd->wd = 40;
    wnd->ht = 10;
    SendMessage(wnd, SETTEXT, (PARAM)text, 0);
}

static void replace(WINDOW wnd, char *query, char *value, BOOL all)
{
    SetEditBoxText(&ReplaceTextDB, ID_SEARCHFOR, query);
    SetEditBoxText(&ReplaceTextDB, ID_REPLACEWITH, value);
    ControlSetting(&ReplaceTextDB, ID_REPLACEALL, CHECKBOX, all);
    ReplaceText(wnd);
}

int main(void)
{
    WINDOW wnd = &one;
    init_text();
    if (setjmp(AllocError)) {
        puts("FAIL unexpected allocation failure");
        return 1;
    }
    document(wnd, "aaaaa");
    replace(wnd, "aa", "aaa", TRUE);
    CHECK(!strcmp((char *)wnd->text, "aaaaaaa") && wnd->TextChanged);
    CHECK(wnd->CurrCol == 6 && !TextBlockMarked(wnd));
    document(wnd, "abcabcabc");
    replace(wnd, "abc", "", TRUE);
    CHECK(!wnd->text[0] && !wnd->wlines && !wnd->CurrCol && !wnd->CurrLine);
    CHECK(!wnd->text[1]);
    SearchNext(wnd);
    CHECK(misses == 1);

    document(wnd, "abcabc");
    replace(wnd, "abc", "abc", TRUE);
    CHECK(!wnd->TextChanged);
    replace(wnd, "", "bad", TRUE);
    CHECK(errors == 1 && !wnd->TextChanged);

    document(wnd, "a a a");
    wnd->MaxTextLength = 8;
    replace(wnd, "a", "aa", TRUE);
    CHECK(errors == 2 && !strcmp((char *)wnd->text, "a a a"));
    CHECK(!wnd->TextChanged && !wnd->CurrCol);
    wnd->MaxTextLength = 9;
    failGrowth = TRUE;
    replace(wnd, "a", "aa", TRUE);
    CHECK(warnings == 1 && !wnd->TextChanged && !strcmp((char *)wnd->text, "a a a"));
    failGrowth = FALSE;
    replace(wnd, "a", "aa", TRUE);
    CHECK(!strcmp((char *)wnd->text, "aa aa aa"));

    document(&two, "a");
    SearchNext(&two);
    CHECK(!two.TextChanged && two.BlkEndCol == 1);
    document(wnd, "aAa");
    matchCase = FALSE;
    replace(wnd, "a", "x", TRUE);
    CHECK(!strcmp((char *)wnd->text, "xxx"));
    matchCase = TRUE;

    document(wnd, "ab\ncd\nab\ncd\n");
    replace(wnd, "b c", "Z", TRUE);
    CHECK(!strcmp((char *)wnd->text, "aZd\naZd\n"));
    CHECK(wnd->wlines == 2 && wnd->TextPointers[1] == 4 && wnd->CurrLine == 1);

    document(wnd, "cat cat cat");
    confirm = FALSE;
    replace(wnd, "cat", "kitten", FALSE);
    CHECK(prompts == 1 && !wnd->TextChanged && wnd->BlkEndCol == 3);
    confirm = TRUE;
    SearchNext(wnd);
    CHECK(prompts == 2 && !strcmp((char *)wnd->text, "cat kitten cat"));
    SearchNext(wnd);
    CHECK(prompts == 3 && !strcmp((char *)wnd->text, "cat kitten kitten"));
    SearchNext(wnd);
    CHECK(misses == 2);

    document(&two, "cat");
    AddAttribute(&two, READONLY);
    SearchNext(&two);
    CHECK(prompts == 3 && !two.TextChanged && two.BlkEndCol == 3);
    CHECK(!strcmp((char *)two.text, "cat"));

    document(wnd, "xx xx");
    SetEditBoxText(&SearchTextDB, ID_SEARCHFOR, "xx");
    SearchText(wnd);
    CHECK(wnd->CurrCol == 0 && wnd->BlkEndCol == 2);
    accept = FALSE;
    ReplaceText(wnd);
    accept = TRUE;
    SearchNext(wnd);
    CHECK(wnd->CurrCol == 3 && wnd->BlkEndCol == 5 && !wnd->TextChanged);
    document(&two, "x");
    SearchNext(&two);
    CHECK(misses == 3 && !two.TextChanged);

    memset(large, 'q', 33000U);
    large[16000] = '\n';
    strcpy(large + 33000U, "end");
    document(wnd, large);
    wnd->CurrLine = 1;
    wnd->CurrCol = 16999;
    replace(wnd, "end", "finish", TRUE);
    CHECK(!strcmp((char *)wnd->text + 33000U, "finish"));
    CHECK(wnd->CurrLine == 1 && wnd->CurrCol == 17005);
    wnd->CurrCol = 0;
    wnd->CurrLine = 0;
    wnd->wleft = 0;
    wnd->TextChanged = FALSE;
    replace(wnd, " ", "", TRUE);
    CHECK(errors == 3 && wnd->text[16000] == '\n' && !wnd->TextChanged);
    document(wnd, "one two\n");
    replace(wnd, " ", "-", TRUE);
    CHECK(!strcmp((char *)wnd->text, "one-two\n"));

    /* Expand at a high offset, both one byte over and exactly at the limit. */
    memset(large, 'q', 64998U);
    large[22000] = large[44000U] = '\n';
    strcpy(large + 64996U, "aa");
    document(wnd, large);
    wnd->CurrLine = 2;
    wnd->CurrCol = 20995;
    replace(wnd, "a", "aaa", TRUE);
    CHECK(errors == 4 && !wnd->TextChanged && !strcmp((char *)wnd->text, large));
    replace(wnd, "a", "aa", TRUE);
    CHECK(strlen((char *)wnd->text) == MAXTEXTLEN);
    CHECK(!strcmp((char *)wnd->text + 64996U, "aaaa"));
    CHECK(wnd->CurrLine == 2 && wnd->CurrCol == 20999);
    puts("SEARCH PASSED");
    return 0;
}
