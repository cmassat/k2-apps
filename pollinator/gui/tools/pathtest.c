/* pathtest - verifies the Windows path logic of the Pollinator sender GUI
   (go_up / open_directory) under wine. Includes the real main.c so the
   code under test is the shipped code, not a copy. */
#define SDL_MAIN_HANDLED
#define main gui_unused_main
#include "src/main.c"
#undef main

#include <stdio.h>
#include <string.h>

static int failures = 0;

static Gui make_gui(void)
{
    Gui g;
    memset(&g, 0, sizeof(g));
    g.xfer.lock = SDL_CreateMutex();
    g.entries = (Entry *)calloc((size_t)MAX_ENTRIES, sizeof(Entry));
    return g;
}

static void check_up(const char *in, const char *expect)
{
    Gui g = make_gui();
    snprintf(g.directory, sizeof(g.directory), "%s", in);
    go_up(&g);
    int ok = strcmp(g.directory, expect) == 0;
    printf("%s  go_up(\"%s\") -> \"%s\" (expected \"%s\")\n",
           ok ? "PASS" : "FAIL", in, g.directory, expect);
    if (!ok)
        failures++;
    free(g.entries);
    SDL_DestroyMutex(g.xfer.lock);
}

static void check_open(const char *dir, const char *name, const char *expect)
{
    Gui g = make_gui();
    snprintf(g.directory, sizeof(g.directory), "%s", dir);
    open_directory(&g, name);
    int ok = strcmp(g.directory, expect) == 0;
    printf("%s  open_directory(\"%s\", \"%s\") -> \"%s\" (expected \"%s\")\n",
           ok ? "PASS" : "FAIL", dir, name, g.directory, expect);
    if (!ok)
        failures++;
    free(g.entries);
    SDL_DestroyMutex(g.xfer.lock);
}

int main(void)
{
#ifdef _WIN32
    /* Windows paths as wine reports them (Z: = the Unix root). */
    check_up("Z:\\Users\\bill", "Z:\\Users");
    check_up("Z:\\foo", "Z:\\");
    check_up("Z:\\", "Z:\\");           /* stays at the drive root */
    check_up("C:\\a\\b\\c", "C:\\a\\b");
    check_up("Z:/mixed/seps", "Z:/mixed");
    check_up("nosep", "nosep");          /* nothing to strip */

    check_open("Z:\\Users", "bill", "Z:\\Users\\bill");
    check_open("Z:\\", "foo", "Z:\\foo");
    check_open("Z:\\Users\\bill", "x", "Z:\\Users\\bill\\x");
#else
    /* POSIX paths. */
    check_up("/home/bill", "/home");
    check_up("/foo", "/");
    check_up("/", "/");
    check_up("/home", "/");
    check_open("/home", "bill", "/home/bill");
    check_open("/", "tmp", "/tmp");
    check_open("/home/bill", "x", "/home/bill/x");
#endif

    printf("%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASS",
           failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}