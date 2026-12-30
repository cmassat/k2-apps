/* k2_print.c -- IPP Everywhere printing with Bonjour/mDNS discovery for FreeDOS EDIT on K2 */
#include "k2_hal.h"

K2Printer k2_printers[K2_MAX_PRINTERS];
int k2_printer_count = 0;
int k2_printer_selected = -1;
char k2_printer_addr[24];
char k2_printer_name[48];
bool k2_printer_color = false;

static bool wifi_ready = false;

bool k2_ensure_wifi(char *errbuf, size_t errlen)
{
    char ip[16];
    if (wifi_ready)
        return true;
    if (!init_wifi()) {
        if (errbuf && errlen)
            snprintf(errbuf, errlen, "Wi-Fi module not found (err %d)", wifi_error());
        return false;
    }
    if (!wifi_address(ip, 10)) {
        if (errbuf && errlen)
            snprintf(errbuf, errlen, "Not on a Wi-Fi network.\n"
                     "Join one with File -> Print Setup -> Wi-Fi.");
        return false;
    }
    wifi_ready = true;
    return true;
}

static bool wifi_failed(char *errbuf, size_t errlen)
{
    const char *why;
    switch (wifi_error()) {
        case K2_WIFI_TIMEOUT:   why = "The network did not answer."; break;
        case K2_WIFI_PASSWORD:  why = "Wrong password."; break;
        case K2_WIFI_NOT_FOUND: why = "Network not found.\nOnly 2.4 GHz networks work."; break;
        case K2_WIFI_NO_REPLY:  why = "The Wi-Fi module does not answer."; break;
        case K2_WIFI_BAD_NAME:  why = "The name or password is too long."; break;
        default:
            snprintf(errbuf, errlen, "Wi-Fi error %d.", wifi_error());
            return false;
    }
    snprintf(errbuf, errlen, "%s", why);
    return false;
}

bool k2_wifi_open(char *errbuf, size_t errlen)
{
    return init_wifi() || wifi_failed(errbuf, errlen);
}

bool k2_wifi_status(char *ssid, char *ip)
{
    ip[0] = '\0';
    wifi_ready = wifi_network(ssid) && wifi_address(ip, 0);
    return ssid[0] != '\0';
}

bool k2_wifi_join(const char *ssid, const char *password, bool save,
                  char *errbuf, size_t errlen)
{
    char ip[16];
    wifi_ready = false;
    if (!init_wifi() || !wifi_join(ssid, password, save))
        return wifi_failed(errbuf, errlen);
    if (!wifi_address(ip, 10)) {
        snprintf(errbuf, errlen, "Joined, but the network\ngave no address.");
        return false;
    }
    wifi_ready = true;
    return true;
}

/* Also stops the module from joining the network at the next power-on. */
bool k2_wifi_leave(char *errbuf, size_t errlen)
{
    wifi_ready = false;
    return (init_wifi() && wifi_leave(true)) || wifi_failed(errbuf, errlen);
}

int k2_discover_printers(char *errbuf, size_t errlen)
{
    char n;
    if (errbuf && errlen)
        errbuf[0] = '\0';
    if (!k2_ensure_wifi(errbuf, errlen))
        return -1;

    n = ipp_find(k2_printers, K2_MAX_PRINTERS);
    if (ipp_error()) {
        if (errbuf && errlen)
            snprintf(errbuf, errlen, "Printer search failed (Wi-Fi err %d)", wifi_error());
        return -1;
    }
    k2_printer_count = (int)n;
    if (k2_printer_count > 0) {
        k2_printer_selected = 0;
        strncpy(k2_printer_addr, k2_printers[0].address, sizeof(k2_printer_addr) - 1);
        k2_printer_addr[sizeof(k2_printer_addr) - 1] = '\0';
        strncpy(k2_printer_name, k2_printers[0].name, sizeof(k2_printer_name) - 1);
        k2_printer_name[sizeof(k2_printer_name) - 1] = '\0';
        k2_printer_color = k2_printers[0].color;
    }
    return k2_printer_count;
}

/* Parse either "192.168.1.100[:631]" or "Printer Name [192.168.1.100]" into addr */
void k2_extract_printer_addr(const char *display, char *addr_out, size_t addr_len)
{
    const char *lb;
    const char *rb;
    if (!display || !addr_out || !addr_len)
        return;
    lb = strrchr(display, '[');
    rb = lb ? strchr(lb, ']') : NULL;
    if (lb && rb && rb > lb + 1) {
        size_t n = (size_t)(rb - lb - 1);
        if (n >= addr_len) n = addr_len - 1;
        memcpy(addr_out, lb + 1, n);
        addr_out[n] = '\0';
    } else {
        while (*display == ' ')
            display++;
        strncpy(addr_out, display, addr_len - 1);
        addr_out[addr_len - 1] = '\0';
        {
            size_t l = strlen(addr_out);
            while (l > 0 && addr_out[l - 1] == ' ')
                addr_out[--l] = '\0';
        }
    }
}

bool k2_ipp_print_text(const char *printer_spec, const unsigned char *text,
                       int left_margin, int right_margin,
                       int top_margin, int bottom_margin,
                       char *errbuf, size_t errlen)
{
    char addr[24];
    static char linebuf[96];
    int col = 0;
    int line = 0;
    int i;
    bool ok = true;

    if (errbuf && errlen)
        errbuf[0] = '\0';

    if (!k2_ensure_wifi(errbuf, errlen))
        return false;

    k2_extract_printer_addr(printer_spec, addr, sizeof(addr));
    if (!addr[0]) {
        if (errbuf && errlen)
            snprintf(errbuf, errlen, "No IPP printer address set");
        return false;
    }

    if (left_margin < 0) left_margin = 0;
    if (left_margin > 40) left_margin = 40;
    if (right_margin <= left_margin || right_margin > 80) right_margin = 80;
    if (top_margin < 0) top_margin = 0;
    if (top_margin > 20) top_margin = 20;
    if (bottom_margin <= top_margin || bottom_margin > 60) bottom_margin = 58;

    /* Use monochrome (grey) mode for fast text printing */
    if (!ipp_open(addr, false)) {
        if (errbuf && errlen)
            snprintf(errbuf, errlen, "IPP open failed (err %d, status $%x, Wi-Fi %d)",
                     ipp_error(), ipp_status(), wifi_error());
        return false;
    }

    ipp_size(1);
    ipp_color(0, 0, 0);

    for (i = 0; i < top_margin && ok; i++) {
        ok = ipp_text("\n");
        line++;
    }

    while (ok && text && *text) {
        unsigned char c = *text++;
        if (c == '\r')
            continue;
        if (c == '\f') {
            if (col > 0) {
                linebuf[col++] = '\n';
                linebuf[col] = '\0';
                ok = ipp_text(linebuf);
                col = 0;
            }
            if (ok) ok = ipp_page();
            line = 0;
            for (i = 0; i < top_margin && ok; i++) {
                ok = ipp_text("\n");
                line++;
            }
            continue;
        }
        if (c == '\n') {
            linebuf[col++] = '\n';
            linebuf[col] = '\0';
            ok = ipp_text(linebuf);
            col = 0;
            line++;
            if (line >= bottom_margin && ok && *text) {
                ok = ipp_page();
                line = 0;
                for (i = 0; i < top_margin && ok; i++) {
                    ok = ipp_text("\n");
                    line++;
                }
            }
            continue;
        }
        if (col == 0) {
            for (i = 0; i < left_margin && col < 80; i++)
                linebuf[col++] = ' ';
        }
        if (c == '\t') {
            int spaces = 4 - ((col - left_margin) & 3);
            while (spaces-- > 0 && col < right_margin && col < 80)
                linebuf[col++] = ' ';
        } else if (c >= 32 && c < 127) {
            linebuf[col++] = (char)c;
        } else {
            linebuf[col++] = ' ';
        }
        if (col >= right_margin || col >= 80) {
            linebuf[col++] = '\n';
            linebuf[col] = '\0';
            ok = ipp_text(linebuf);
            col = 0;
            line++;
            if (line >= bottom_margin && ok && *text) {
                ok = ipp_page();
                line = 0;
                for (i = 0; i < top_margin && ok; i++) {
                    ok = ipp_text("\n");
                    line++;
                }
            }
        }
    }

    if (ok && col > 0) {
        linebuf[col++] = '\n';
        linebuf[col] = '\0';
        ok = ipp_text(linebuf);
    }

    if (!ipp_close() || ipp_error()) {
        if (errbuf && errlen)
            snprintf(errbuf, errlen, "IPP print failed (err %d, status $%x, Wi-Fi %d)",
                     ipp_error(), ipp_status(), wifi_error());
        return false;
    }

    return true;
}
