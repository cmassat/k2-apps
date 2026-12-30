/* wifiset.c -- join or leave a Wi-Fi network (WizFi360), from Print Setup */

#include "dflat.h"

#define NAMELEN     32
#define PASSWORDLEN 64

extern DBOX WifiSetup;

static char ssid[NAMELEN+1];
static char password[PASSWORDLEN+1];
static char errbuf[96];

static void ShowStatus(WINDOW wnd)
{
    char name[NAMELEN+1], ip[16], line[48];
    if (k2_wifi_status(name, ip)) {
        snprintf(line, sizeof(line), "Connected to %s", name);
        PutItemText(wnd, ID_WIFISTATUS, line);
        snprintf(line, sizeof(line), "Address: %s", ip[0] ? ip : "none yet");
        PutItemText(wnd, ID_WIFIADDRESS, line);
    } else {
        PutItemText(wnd, ID_WIFISTATUS, "Not connected");
        PutItemText(wnd, ID_WIFIADDRESS, "");
    }
}

static void Join(WINDOW wnd)
{
    WINDOW mwnd;
    BOOL ok;
    GetItemText(wnd, ID_WIFINAME, ssid, NAMELEN);
    if (!ssid[0]) {
        ErrorMessage("Type the name of the network first.");
        return;
    }
    GetItemText(wnd, ID_WIFIPASSWORD, password, PASSWORDLEN);
    mwnd = MomentaryMessage("Joining the network...\nThis can take 40 seconds.");
    ok = k2_wifi_join(ssid, password, CheckBoxSetting(&WifiSetup, ID_WIFISAVE),
                      errbuf, sizeof(errbuf));
    memset(password, 0, sizeof(password));
    ShowStatus(wnd);
    SendMessage(mwnd, CLOSE_WINDOW, 0, 0);
    if (ok)
        MessageBox("Wi-Fi", "Connected.");
    else
        ErrorMessage(errbuf);
}

static void Leave(WINDOW wnd)
{
    WINDOW mwnd;
    BOOL ok;
    if (!YesNoBox("Leave the network, and stop\njoining it at power-on?"))
        return;
    mwnd = MomentaryMessage("Leaving the network...");
    ok = k2_wifi_leave(errbuf, sizeof(errbuf));
    ShowStatus(wnd);
    SendMessage(mwnd, CLOSE_WINDOW, 0, 0);
    if (!ok)
        ErrorMessage(errbuf);
}

static int WifiSetupProc(WINDOW wnd, MESSAGE msg, PARAM p1, PARAM p2)
{
    int rtn;
    WINDOW cwnd;
    switch (msg)    {
        case CREATE_WINDOW:
            rtn = DefaultWndProc(wnd, msg, p1, p2);
            cwnd = ControlWindow(&WifiSetup, ID_WIFINAME);
            SendMessage(cwnd, SETTEXTLENGTH, NAMELEN, 0);
            cwnd = ControlWindow(&WifiSetup, ID_WIFIPASSWORD);
            SendMessage(cwnd, SETTEXTLENGTH, PASSWORDLEN, 0);
            SetProtected(cwnd);
            if (k2_wifi_status(ssid, errbuf))
                PutItemText(wnd, ID_WIFINAME, ssid);
            ShowStatus(wnd);
            return rtn;
        case COMMAND:
            if ((int) p2 != 0)
                break;
            switch ((int) p1)    {
                case ID_OK:         /* Enter in a text box */
                case ID_WIFIJOIN:
                    Join(wnd);
                    return TRUE;
                case ID_WIFILEAVE:
                    Leave(wnd);
                    return TRUE;
                default:
                    break;
            }
            break;
        default:
            break;
    }
    return DefaultWndProc(wnd, msg, p1, p2);
}

void WifiSetupDialog(WINDOW parent)
{
    WINDOW mwnd = MomentaryMessage("Looking for the Wi-Fi module...");
    BOOL ok = k2_wifi_open(errbuf, sizeof(errbuf));
    SendMessage(mwnd, CLOSE_WINDOW, 0, 0);
    if (!ok) {
        ErrorMessage(errbuf);
        return;
    }
    SetCheckBox(&WifiSetup, ID_WIFISAVE);
    DialogBox(parent, &WifiSetup, TRUE, WifiSetupProc);
}
