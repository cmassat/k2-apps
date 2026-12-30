#include <stdint.h>
#include <string.h>
#include "hardware.h"
#include "server_config.h"
#include "wizfi.h"

#define WAIT_REPLY 32
#define WAIT_IDLE 80
#define WAIT_DATA 128
#define NO_LINK 255

enum event {
    IDLE, OTHER, OK, ERROR, PROMPT, SENT, BUSY
};

enum connection_mode {
    MUX_UNKNOWN, MUX_SINGLE, MUX_MULTIPLE
};

char station_ip[16];
char station_ssid[33];
unsigned char station_dhcp_off;
unsigned int uart_length;
static unsigned int bytes_left;
static unsigned int header_size;
static unsigned char waiting_probe;
static unsigned char link = NO_LINK;
static unsigned char closed;
static const char *frame_error;
static char failed_ipd[48];
static unsigned int failed_remaining;
static unsigned char request_token;
static enum connection_mode mux_mode;
static const char *command_error;
static const char *send_stage;
static unsigned char grant_sent;
static unsigned char ap_only;
static unsigned char diagnostic_lines;

static unsigned char send_text(const char *text)
{
    while (*text) {
        if (!uart_write((unsigned char)*text++)) return 0;
    }
    return 1;
}

static void print_text(const char *line)
{
    unsigned char byte;

    while (*line) {
        byte = (unsigned char)*line++;
        if (byte < 32 || byte > 126) byte = '?';
        display_put(byte);
    }
}

static void display_line(const char *line)
{
    print_text(line);
    display_newline();
}

static void parse_address(const char *value)
{
    unsigned char length = 0;
    unsigned char quoted = *value == '"';

    if (quoted) ++value;

    while (value[length] && value[length] != '"') {
        if (length == sizeof(station_ip) - 1 ||
            ((value[length] < '0' || value[length] > '9') && value[length] != '.')) return;
        ++length;
    }
    if (!length || strcmp(value + length, quoted ? "\"" : "")) return;
    memcpy(station_ip, value, length);
    station_ip[length] = 0;
    if (!strcmp(station_ip, "0.0.0.0")) station_ip[0] = 0;
}

static void parse_ssid(const char *value)
{
    unsigned char n = 0, byte;

    if (*value++ != '"') return;
    while (*value && *value != '"' && n < sizeof(station_ssid) - 1) {
        if (*value == '\\' && value[1]) ++value;
        byte = *value++;
        if (byte < 32 || byte > 126) byte = '?';
        station_ssid[n] = byte;
        ++n;
    }
    station_ssid[*value == '"' ? n : 0] = 0;
}

static unsigned int read_number(const char **field)
{
    const char *p = *field;
    unsigned int value = 0;

    while (*p == ' ') ++p;
    while (*p >= '0' && *p <= '9') {
        if (value > 6553u || (value == 6553u && *p > '5')) {
            return 0;
        }
        value = value * 10u + (*p++ - '0');
    }
    while (*p == ' ') ++p;
    *field = p;
    return value;
}

static void record_frame_error(const char *error, const char *header)
{
    if (!frame_error) {
        frame_error = error;
        failed_remaining = bytes_left;
        strncpy(failed_ipd, header, sizeof(failed_ipd) - 1);
        failed_ipd[sizeof(failed_ipd) - 1] = 0;
    }
}

static void receive_ipd(const char *header)
{
    const char *fields = header + 5;
    const char *next;
    unsigned char id, store;
    unsigned int length;

    id = link == NO_LINK ? 0 : link;
    uart_length = read_number(&fields);
    if (*fields == ',' && uart_length <= 4) {
        next = fields + 1;
        length = read_number(&next);
        if (length && (!*next || *next == ',')) {
            id = (unsigned char)uart_length;
            uart_length = length;
            fields = next;
        }
    }
    /* Accept the length-only form as well, using the active socket ID for
     * replies. Either form can carry optional remote IP and port fields. */
    if ((*fields && *fields != ',') || !uart_length) {
        record_frame_error("INVALID WIZFI360 IPD PREFIX", header);
        return;
    }
    if (waiting_probe && uart_length == 1) {
        if (uart_read(WAIT_REPLY) == '?') {
            link = id;
            closed = 0;
            waiting_probe = 0;
        }
        return;
    }
    /* No grant is in flight. Drain stray data without treating it as a
     * file header or writing it to the destination. */
    if (!bytes_left) {
        uart_receive(0);
        return;
    }
    if (link == NO_LINK) link = id;
    store = id == link && !closed && !frame_error && uart_length <= bytes_left;
    if (!uart_receive(store)) {
        if (id == link && !closed) {
            record_frame_error("WIZFI360 IPD PAYLOAD TIMED OUT", header);
        }
    } else if (store) {
        bytes_left -= uart_length;
        memory_position += uart_length;
    } else if (id == link && !closed && uart_length > bytes_left) {
        record_frame_error("WIZFI360 IPD EXCEEDED EXPECTED SIZE", header);
    }
}

/* +IPD payload is length-delimited binary. Consume it inside this parser,
 * even while waiting for SEND OK, because the PC can reply before SEND OK. */
static enum event read_event(unsigned char timeout, unsigned char command_reply)
{
    char line[80];
    unsigned char length = 0;
    int byte;

    for (;;) {
        byte = uart_read(timeout);
        if (byte < 0) return IDLE;
        if (!length && byte == '>') return PROMPT;
        if (!length && byte == ' ') continue;
        if (byte == ':' && length >= 5 && length < sizeof(line) &&
            !memcmp(line, "+IPD,", 5)) {
            line[length] = 0;
            receive_ipd(line);
            return OTHER;
        }
        if (byte == '\r') continue;
        if (byte == '\n') break;
        if (length < sizeof(line) - 1) line[length++] = (char)byte;
    }
    line[length] = 0;
    if (command_reply && length && diagnostic_lines) {
        display_line(line);
        --diagnostic_lines;
    }
    if (command_reply && !strncmp(line, "+CWJAP_CUR", 10) &&
        (line[10] == ':' || line[10] == '=')) {
        parse_ssid(line + 11);
    }
    if (length >= sizeof(line) - 1) return OTHER;
    if (!strcmp(line, "OK")) return OK;
    if (!strcmp(line, "SEND OK")) return SENT;
    if (!strcmp(line, "ERROR") || !strcmp(line, "FAIL") ||
        !strcmp(line, "SEND FAIL")) return ERROR;
    if (!strncmp(line, "busy ", 5)) return BUSY;
    if (command_reply) {
        if (!strncmp(line, "+CIFSR:STAIP,", 13)) parse_address(line + 13);
        if (!strncmp(line, "+CIPSTA_CUR:ip:", 15)) parse_address(line + 15);
        if (!strcmp(line, "+CWMODE_CUR:2")) ap_only = 1;
        if (!strcmp(line, "+CWDHCP_CUR:0") || !strcmp(line, "+CWDHCP_CUR:1")) {
            station_dhcp_off = 1;
        }
        if (!strcmp(line, "+CIPMUX:0")) mux_mode = MUX_SINGLE;
        if (!strcmp(line, "+CIPMUX:1")) mux_mode = MUX_MULTIPLE;
    }
    if (length && line[0] >= '0' && line[0] <= '4') {
        if (link == NO_LINK && !strcmp(line + 1, ",CONNECT")) link = line[0] - '0';
        if (line[0] == '0' + link && !strcmp(line + 1, ",CLOSED")) closed = 1;
    }
    return OTHER;
}

static enum event wait_reply(enum event expected, unsigned int granted)
{
    unsigned char i;
    enum event event;

    for (i = 0; i < 64; ++i) {
        event = read_event(WAIT_REPLY, 1);
        if (event == expected) return event;
        /* An in-order reply from the PC confirms the grant reached it.
         * The module may emit SEND OK after the first +IPD frame. */
        if (granted && bytes_left < granted && !frame_error && !closed) return SENT;
        if (event == BUSY) {
            command_error = "WIZFI360 STILL BUSY";
            return BUSY;
        }
        if (event == ERROR) {
            command_error = "WIZFI360 RETURNED ERROR";
            return ERROR;
        }
        if (event == IDLE) break;
    }
    command_error = "TIMED OUT WAITING FOR WIZFI360";
    return IDLE;
}

static unsigned char at(const char *command, enum event expected)
{
    unsigned char attempt, lines, gap = 1;
    unsigned char attempts = expected == PROMPT ? 7 : 3;
    enum event reply;

    for (attempt = 0; attempt < attempts; ++attempt) {
        /* A late OK/ERROR belongs to the preceding command. During the
         * quiet interval still parse socket events and receive +IPD data. */
        for (lines = 0; lines < 32; ++lines) {
            reply = read_event(gap, 0);
            if (reply == IDLE) break;
            /* A late prompt for this CIPSEND is usable. Sending another
             * AT command here would put its bytes in the TCP payload. */
            if (attempt && expected == PROMPT && reply == PROMPT) return 1;
        }
        if (lines == 32) {
            command_error = "WIZFI360 UART DID NOT GO IDLE";
            return 0;
        }
        if (!send_text(command) || !send_text("\r\n")) {
            command_error = "WIZFI360 UART TRANSMIT TIMED OUT";
            return 0;
        }
        reply = wait_reply(expected, 0);
        if (reply == IDLE && expected == PROMPT) return wait_reply(PROMPT, 0) == PROMPT;
        if (reply != BUSY) return reply == expected;
        if (!attempt) gap = 4;
        else if (expected == PROMPT && gap < WAIT_REPLY) gap <<= 1;
    }
    return 0;
}

const char *wifi_setup(void)
{
    if (!at("AT", OK)) {
        uart_guard_delay();
        send_text("+++");
        uart_guard_delay();
        if (!at("AT", OK)) return "AT";
    }
    if (!at("ATE0", OK)) return "ATE0";
    if (!at("AT+CIPMODE=0", OK)) return "AT+CIPMODE=0";
    return 0;
}

const char *wifi_restart(void)
{
    unsigned char attempt;

    if (!at("AT+RST", OK)) return "AT+RST";
    uart_guard_delay();
    for (attempt = 0; attempt < 4; ++attempt) {
        if (at("AT", OK)) return wifi_setup();
    }
    return "AT (AFTER RESTART)";
}

static enum connection_mode query_mux(void)
{
    mux_mode = MUX_UNKNOWN;
    if (!at("AT+CIPMUX?", OK)) return MUX_UNKNOWN;
    return mux_mode;
}

const char *wifi_enable_server_mode(void)
{
    static const char mux_command[] = "AT+CIPMUX=1";
    enum connection_mode mode = query_mux();
    const char *mux_error;

    if (mode != MUX_SINGLE) {
        at("AT+CIPSERVER=0", OK);
        at("AT+CIPCLOSE=5", OK);
    }
    if (mode != MUX_MULTIPLE) at("AT+CIPCLOSE", OK);
    if (mode != MUX_MULTIPLE && !at(mux_command, OK)) {
        mux_error = command_error;
        if (query_mux() != MUX_MULTIPLE) {
            command_error = mux_error;
            return mux_command;
        }
    }
    /* This limit is optional. The receive path checks the active link ID. */
    at("AT+CIPSERVERMAXCONN=1", OK);
    return 0;
}

const char *wifi_error(void)
{
    return command_error;
}

void wifi_show_diagnostics(void)
{
    static const char *const commands[] = {
        "AT+GMR", "AT+CIPMODE?", "AT+CIPMUX?", "AT+CIPSTATUS"
    };
    unsigned char i;

    for (i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        display_line(commands[i]);
        diagnostic_lines = 6;
        if (!at(commands[i], OK) && diagnostic_lines == 6) display_line(command_error);
        diagnostic_lines = 0;
    }
}

void wifi_status(void)
{
    station_ssid[0] = 0;
    station_ip[0] = 0;
    station_dhcp_off = 0;
    at("AT+CWJAP_CUR?", OK);
    at("AT+CIFSR", OK);
    if (!station_ip[0]) {
        at("AT+CIPSTA_CUR?", OK);
        if (!station_ip[0] && station_ssid[0]) at("AT+CWDHCP_CUR?", OK);
    }
}

void wifi_enable_station(void)
{
    ap_only = 0;
    if (at("AT+CWMODE_CUR?", OK) && ap_only) at("AT+CWMODE_CUR=1", OK);
}

const char *wifi_listen(void)
{
    static const char command[] = "AT+CIPSERVER=1," SERVER_PORT;
    if (!at(command, OK)) return command;
    at("AT+CIPSTO=600", OK);
    return 0;
}

static unsigned char receive_remaining(unsigned char timeout)
{
    while (bytes_left && !frame_error && !closed) {
        if (read_event(timeout, 0) == IDLE) break;
    }
    return !bytes_left && !frame_error && !closed;
}

/* An idle timeout lets the caller refresh the displayed DHCP address. Keep
 * the destination armed during that query so a racing connection can send. */
void wifi_prepare_header(unsigned char *header, unsigned int length)
{
    link = NO_LINK;
    closed = 0;
    frame_error = 0;
    waiting_probe = 1;
    memory_position = (uintptr_t)header;
    bytes_left = 0;
    header_size = length;
}

enum header_status wifi_receive_header(void)
{
    while (waiting_probe && !frame_error) {
        if (read_event(WAIT_IDLE, 0) == IDLE) return HEADER_IDLE;
    }
    if (!frame_error && wifi_receive('H', header_size)) return HEADER_READY;
    return HEADER_ERROR;
}

static unsigned char show_frame_error(void)
{
    unsigned int count;
    unsigned char digit;

    if (frame_error) {
        display_line(frame_error);
        display_line(failed_ipd);
        print_text("EXPECTED REMAINING BYTES $");
        count = failed_remaining;
        for (digit = 0; digit < 4; ++digit) {
            display_put("0123456789ABCDEF"[count >> 12]);
            count <<= 4;
        }
        print_text("  REQUEST ");
        display_put(request_token);
        display_newline();
        return 1;
    }
    return 0;
}

static void show_send_error(void)
{
    if (send_stage) display_line(send_stage);
    display_line(command_error);
}

void wifi_show_header_error(void)
{
    if (show_frame_error()) return;
    if (closed) display_line("PC DISCONNECTED DURING HEADER");
    else if (command_error) show_send_error();
    else display_line("TRANSFER HEADER TIMED OUT");
}

void wifi_show_data_error(void)
{
    if (show_frame_error()) return;
    if (closed) display_line("PC DISCONNECTED DURING DATA");
    else if (command_error) show_send_error();
    else display_line("WAITING FOR PC DATA TIMED OUT");
}

static unsigned char send_token(unsigned char token, unsigned int length,
                                unsigned char retry)
{
    char command[] = "AT+CIPSEND=0,1";

    if (!retry) bytes_left = 0;
    command_error = 0;
    send_stage = 0;
    grant_sent = 0;
    if (link == NO_LINK || closed) return 0;
    command[11] = '0' + link;
    if (!at(command, PROMPT)) {
        send_stage = "WAITING FOR CIPSEND PROMPT";
        return 0;
    }
    request_token = token;
    if (!retry) bytes_left = length;
    if (!uart_write(token)) {
        command_error = "WIZFI360 UART TRANSMIT TIMED OUT";
        return 0;
    }
    grant_sent = 1;
    if (wait_reply(SENT, length) == SENT) return 1;
    send_stage = "WAITING FOR SEND OK";
    return 0;
}

unsigned char wifi_receive(unsigned char token, unsigned int length)
{
    unsigned char attempt;
    unsigned char data_request = token == 'N' || token == 'n';

    for (attempt = 0; attempt < 3; ++attempt) {
        if (send_token(token, length, attempt)) command_error = 0;
        if (!grant_sent) return 0;
        /* Let a delayed PC reply complete even if SEND OK went missing. */
        if (receive_remaining(data_request ? WAIT_DATA : WAIT_REPLY)) return 1;
        /* Never replay a partly received block. The PC ignores duplicate
         * alternating data grants it has already answered. */
        if (!data_request || bytes_left != length || frame_error || closed) return 0;
    }
    return 0;
}

unsigned int wifi_received(unsigned int length)
{
    return grant_sent ? length - bytes_left : 0;
}

void wifi_close(void)
{
    char command[] = "AT+CIPCLOSE=0";
    bytes_left = 0;
    if (link != NO_LINK && !closed) {
        command[12] = '0' + link;
        at(command, OK);
    }
}
