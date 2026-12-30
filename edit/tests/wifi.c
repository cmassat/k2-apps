/* bash build.sh --test-wifi. Drive the real Wi-Fi dialog from Print Setup against
   the emulator's module. Its network and password exist only there. */
#include "dflat.h"

static int errors, infos, prompts, failed;
static BOOL confirm;
static char lastError[96];
static int Drive(WINDOW, MESSAGE, PARAM, PARAM);

#undef ErrorMessage
#undef MessageBox
#undef YesNoBox
#define ErrorMessage(msg) (++errors, strcpy(lastError, msg))
#define MessageBox(ttl, msg) (++infos)
#define YesNoBox(msg) (++prompts, confirm)
#define DialogBox(parent, db, modal, proc) (DialogBox)(parent, db, modal, Drive)
#include "../src/wifiset.c"
#undef DialogBox
#define main editor_main
#define errbuf edit_errbuf
#include "../src/edit.c"
#undef main
#undef errbuf

#define CHECK(test) do { if (!(test) && !failed) failed = __LINE__; } while (0)

static void Type(enum commands cmd, const char *text)
{
    WINDOW cwnd = ControlWindow(&WifiSetup, cmd);
    SendMessage(cwnd, SETFOCUS, TRUE, 0);
    SendMessage(cwnd, CLEARTEXT, 0, 0);
    while (*text)
        SendMessage(cwnd, KEYBOARD, *text++, 0);
}

static BOOL Shows(enum commands cmd, const char *text)
{
    static char buf[80];
    WINDOW cwnd = FindCommand(&WifiSetup, cmd, TEXT)->wnd;
    strncpy(buf, (char *)GetText(cwnd), sizeof(buf) - 1);
    return !strncmp(buf, text, strlen(text));
}

#define NET  "My \"Net\", a\\b"
#define PASS "pa,ss\"w\\rd"

static void Steps(WINDOW wnd)
{
    static char ip[16], err[96], buf[PASSWORDLEN + 1];
    static const char longest[] = "0123456789012345678901234567890123456789"
                                  "0123456789012345678901234567890123456789";
    CHECK(Shows(ID_WIFISTATUS, "Connected to " NET));
    CHECK(Shows(ID_WIFIADDRESS, "Address: 192.168.1.42"));
    GetItemText(wnd, ID_WIFINAME, buf, NAMELEN);
    CHECK(!strcmp(buf, NET));

    confirm = FALSE;
    SendMessage(wnd, COMMAND, ID_WIFILEAVE, 0);
    CHECK(prompts == 1 && Shows(ID_WIFISTATUS, "Connected"));
    confirm = TRUE;
    SendMessage(wnd, COMMAND, ID_WIFILEAVE, 0);
    CHECK(prompts == 2 && !errors && Shows(ID_WIFISTATUS, "Not connected"));
    CHECK(!k2_ensure_wifi(err, sizeof(err)) && strstr(err, "Print Setup"));
    CHECK(wifi_reset() && !wifi_network(buf));      /* it does not come back */

    /* Typing over the name put there replaces it on the screen too */
    {
        WINDOW cwnd = ControlWindow(&WifiSetup, ID_WIFINAME);
        PutItemText(wnd, ID_WIFINAME, NET);
        SendMessage(cwnd, SETFOCUS, TRUE, 0);
        SendMessage(cwnd, KEYBOARD, 'x', 0);
        GetItemText(wnd, ID_WIFINAME, buf, NAMELEN);
        CHECK(!strcmp(buf, "x"));
        CHECK(videochar(GetLeft(cwnd), GetTop(cwnd)) == 'x');
        CHECK(videochar(GetLeft(cwnd) + 3, GetTop(cwnd)) == ' ');
    }

    /* Full-length entries fit, and no more */
    Type(ID_WIFINAME, longest);
    GetItemText(wnd, ID_WIFINAME, buf, PASSWORDLEN);
    CHECK(strlen(buf) == NAMELEN);
    Type(ID_WIFIPASSWORD, longest);
    GetItemText(wnd, ID_WIFIPASSWORD, buf, PASSWORDLEN);
    CHECK(strlen(buf) == PASSWORDLEN && !strncmp(buf, longest, PASSWORDLEN));

    Type(ID_WIFINAME, "");
    SendMessage(wnd, COMMAND, ID_WIFIJOIN, 0);
    CHECK(errors == 1);
    Type(ID_WIFINAME, "nowhere");
    SendMessage(wnd, COMMAND, ID_WIFIJOIN, 0);
    CHECK(errors == 2 && !strncmp(lastError, "Network not found", 17));
    Type(ID_WIFINAME, NET);
    Type(ID_WIFIPASSWORD, "wrong");
    SendMessage(wnd, COMMAND, ID_WIFIJOIN, 0);
    CHECK(errors == 3 && !strcmp(lastError, "Wrong password."));

    /* Enter in the password box joins, and the dialog stays open */
    Type(ID_WIFIPASSWORD, PASS);
    SendMessage(ControlWindow(&WifiSetup, ID_WIFIPASSWORD), KEYBOARD, '\r', 0);
    CHECK(errors == 3 && infos == 1);
    CHECK(Shows(ID_WIFISTATUS, "Connected to " NET) && !password[0]);
    CHECK(k2_ensure_wifi(err, sizeof(err)));
    CHECK(wifi_reset() && wifi_address(ip, 10));    /* remembered */
}

static int Drive(WINDOW wnd, MESSAGE msg, PARAM p1, PARAM p2)
{
    if (msg == INITIATE_DIALOG) {
        Steps(wnd);
        PostMessage(ControlWindow(&WifiSetup, ID_CANCEL), KEYBOARD, '\r', 0);
    }
    return WifiSetupProc(wnd, msg, p1, p2);
}

static int DrivePrint(WINDOW wnd, MESSAGE msg, PARAM p1, PARAM p2)
{
    if (msg == INITIATE_DIALOG) {
        PostMessage(ControlWindow(&PrintSetup, ID_WIFISETUP), KEYBOARD, '\r', 0);
    }
    if (msg == COMMAND && (int)p1 == ID_WIFISETUP && !(int)p2) {
        int rtn = PrintSetupProc(wnd, msg, p1, p2);
        PostMessage(wnd, KEYBOARD, ESC, 0);     /* the Wi-Fi dialog is closed again */
        return rtn;
    }
    return PrintSetupProc(wnd, msg, p1, p2);
}

int main(void)
{
    WINDOW app;
    k2_edit_init();
    cfg.ScreenLines = SCREENHEIGHT;
    if (!init_messages() || setjmp(AllocError)) {
        init_text();
        puts("FAIL allocation");
        return 1;
    }
    app = CreateWindow(APPLICATION, "Wi-Fi test", 0, 0, -1, -1, &MainMenu,
                       NULL, MemoPadProc, MOVEABLE | SIZEABLE | HASSTATUSBAR);
    SendMessage(app, SETFOCUS, TRUE, 0);
    (DialogBox)(app, &PrintSetup, TRUE, DrivePrint);
    CHECK(infos == 1);
    init_text();
    if (failed)
        printf("FAIL line %d: %s\n", failed, lastError);
    else
        puts("WIFI PASSED");
    return failed != 0;
}
