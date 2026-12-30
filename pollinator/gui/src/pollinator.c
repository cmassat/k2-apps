#include "pollinator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define POLLINATOR_INVALID_SOCKET INVALID_SOCKET
#define POLLINATOR_Closesocket closesocket
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int socket_t;
#define POLLINATOR_INVALID_SOCKET (-1)
#define POLLINATOR_Closesocket close
#endif

#include <SDL3/SDL.h>

#define BLOCK_SIZE 16384
#define UART_BURST_SIZE 1024
#define UART_BURST_INTERVAL_MS 100
#define CONNECT_TIMEOUT_MS 10000
#define IO_TIMEOUT_MS 120000

/* ------------------------------------------------------------------ */
/* CRC-32 (zlib compatible), same values as Python's zlib.crc32        */
/* ------------------------------------------------------------------ */

static unsigned long crc_table[256];

static void crc_init(void)
{
    for (unsigned long i = 0; i < 256; i++) {
        unsigned long c = i;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? (0xEDB88320UL ^ (c >> 1)) : (c >> 1);
        crc_table[i] = c;
    }
}

static uint32_t crc_update(uint32_t crc, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    crc ^= 0xFFFFFFFFUL;
    while (len--)
        crc = (uint32_t)crc_table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFUL;
}

/* ------------------------------------------------------------------ */
/* Filename validation, mirroring encode_name() in send.py             */
/* ------------------------------------------------------------------ */

static void set_error(char *err, size_t errlen, const char *message)
{
    if (err && errlen) {
        snprintf(err, errlen, "%s", message);
    }
}

int pollinator_check_name(const char *name, char *err, size_t errlen)
{
    if (!name || !*name) {
        set_error(err, errlen, "destination name is empty");
        return -1;
    }
    if (name[0] == ' ') {
        set_error(err, errlen, "destination name starts with a space");
        return -1;
    }
    size_t len = strlen(name);
    if (name[len - 1] == ' ' || name[len - 1] == '.') {
        set_error(err, errlen, "destination name ends with a space or a dot");
        return -1;
    }

    /* Count UTF-16 code units and reject characters FAT32 cannot store. */
    unsigned long units = 0;
    const unsigned char *p = (const unsigned char *)name;
    while (*p) {
        unsigned long cp;
        int extra;
        if (*p < 0x80) {
            cp = *p;
            extra = 0;
        } else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
            cp = ((unsigned long)(*p & 0x1F) << 6) | (p[1] & 0x3F);
            extra = 1;
        } else if ((*p & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80
                   && (p[2] & 0xC0) == 0x80) {
            cp = ((unsigned long)(*p & 0x0F) << 12) | ((unsigned long)(p[1] & 0x3F) << 6)
               | (p[2] & 0x3F);
            extra = 2;
        } else if ((*p & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80
                   && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
            cp = ((unsigned long)(*p & 0x07) << 18) | ((unsigned long)(p[1] & 0x3F) << 12)
               | ((unsigned long)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
            extra = 3;
        } else {
            set_error(err, errlen, "destination name has invalid characters");
            return -1;
        }
        for (int i = 1; i <= extra; i++) {
            if ((p[i] & 0xC0) != 0x80) {
                set_error(err, errlen, "destination name has invalid characters");
                return -1;
            }
        }
        if (cp < 32 || cp == 127 || strchr("\\/:*?\"<>|", (char)cp)) {
            set_error(err, errlen, "destination name has invalid characters");
            return -1;
        }
        units += (cp > 0xFFFF) ? 2 : 1;
        p += extra + 1;
    }
    if (units > 510) {
        set_error(err, errlen, "destination name is too long for FAT32");
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Sockets                                                             */
/* ------------------------------------------------------------------ */

static void socket_init(void)
{
#ifdef _WIN32
    static int done = 0;
    if (!done) {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
        done = 1;
    }
#endif
}

static void set_receive_timeout(socket_t sock, unsigned ms)
{
#ifdef _WIN32
    DWORD timeout = ms;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof(timeout));
#else
    struct timeval tv;
    tv.tv_sec = (time_t)(ms / 1000);
    tv.tv_usec = (suseconds_t)(ms % 1000) * 1000;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
}

static socket_t tcp_connect(const char *ip, int port, char *err, size_t errlen)
{
    struct addrinfo hints, *result = NULL;
    char service[16];
    socket_t sock = POLLINATOR_INVALID_SOCKET;

    snprintf(service, sizeof(service), "%d", port);
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(ip, service, &hints, &result) != 0 || !result) {
        set_error(err, errlen, "cannot resolve the K2 address");
        return POLLINATOR_INVALID_SOCKET;
    }

    for (struct addrinfo *ai = result; ai; ai = ai->ai_next) {
        sock = (socket_t)socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock == POLLINATOR_INVALID_SOCKET)
            continue;

        /* Non-blocking connect so we can apply our own timeout. */
#ifdef _WIN32
        u_long nonblocking = 1;
        ioctlsocket(sock, FIONBIO, &nonblocking);
#else
        {
            int fl = 1;
            ioctl(sock, FIONBIO, &fl);
        }
#endif
        int pending = connect(sock, ai->ai_addr, (int)ai->ai_addrlen);
        if (pending != 0) {
#ifdef _WIN32
            if (WSAGetLastError() != WSAEWOULDBLOCK) {
#else
            if (errno != EINPROGRESS) {
#endif
                POLLINATOR_Closesocket(sock);
                sock = POLLINATOR_INVALID_SOCKET;
                continue;
            }
            fd_set wfds;
            struct timeval tv;
            FD_ZERO(&wfds);
            FD_SET(sock, &wfds);
            tv.tv_sec = CONNECT_TIMEOUT_MS / 1000;
            tv.tv_usec = (CONNECT_TIMEOUT_MS % 1000) * 1000;
#ifdef _WIN32
            int ready = select(0, NULL, &wfds, NULL, &tv);
#else
            int ready = select((int)(sock + 1), NULL, &wfds, NULL, &tv);
#endif
            if (ready <= 0) {
                POLLINATOR_Closesocket(sock);
                sock = POLLINATOR_INVALID_SOCKET;
                set_error(err, errlen,
                          "the K2 did not answer. Is Pollinator running and "
                          "showing READY TO RECEIVE A FILE?");
                continue;
            }
            int sockerr = 0;
            socklen_t socklen = sizeof(sockerr);
            getsockopt(sock, SOL_SOCKET, SO_ERROR, (char *)&sockerr, &socklen);
            if (sockerr) {
                POLLINATOR_Closesocket(sock);
                sock = POLLINATOR_INVALID_SOCKET;
                continue;
            }
        }

        /* Connected: back to blocking mode with IO timeouts. */
#ifdef _WIN32
        nonblocking = 0;
        ioctlsocket(sock, FIONBIO, &nonblocking);
#else
        {
            int fl = 0;
            ioctl(sock, FIONBIO, &fl);
        }
#endif
        set_receive_timeout(sock, IO_TIMEOUT_MS);
        {
            int yes = 1;
            setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof(yes));
        }
        break;
    }
    freeaddrinfo(result);
    if (sock == POLLINATOR_INVALID_SOCKET && err && errlen && !err[0])
        set_error(err, errlen, "cannot connect to the K2");
    return sock;
}

static int send_all(socket_t sock, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    while (len) {
        int sent = (int)send(sock, (const char *)p, (int)len, 0);
        if (sent <= 0)
            return -1;
        p += sent;
        len -= (size_t)sent;
    }
    return 0;
}

static int recv_token(socket_t sock, char *token, char *err, size_t errlen)
{
    char c;
    int got = (int)recv(sock, &c, 1, 0);
    if (got == 1) {
        *token = c;
        return 0;
    }
    if (got == 0) {
        set_error(err, errlen, "the K2 disconnected");
    } else {
        set_error(err, errlen,
                  "timed out waiting for the K2. It may have gone to sleep or "
                  "lost the network.");
    }
    return -1;
}

/* Waits for one of the expected tokens, skipping a duplicate of `previous`
   the same way send.py does. An 'E' from the K2 is acknowledged and ends
   the transfer at any phase, like token_from() in send.py. */
static char expect_token(socket_t sock, char expected, char previous,
                         char *err, size_t errlen)
{
    for (;;) {
        char token;
        if (recv_token(sock, &token, err, errlen) != 0)
            return 0;
        if (token == 'E') {
            send_all(sock, "A", 1);
            set_error(err, errlen,
                      "the K2 reported a failure. Check its display for details.");
            return 0;
        }
        if (token == previous)
            continue;
        if (token != expected) {
            char detail[96];
            snprintf(detail, sizeof(detail),
                     "unexpected K2 response '%c' (expected '%c')", token, expected);
            set_error(err, errlen, detail);
            return 0;
        }
        return token;
    }
}

/* ------------------------------------------------------------------ */
/* The transfer                                                        */
/* ------------------------------------------------------------------ */

int pollinator_send(const char *ip, int port, const char *file_path,
                    const char *name, uint64_t size,
                    const PollinatorCallbacks *callbacks, void *user,
                    char *err, size_t errlen)
{
    socket_t sock;
    FILE *source = NULL;
    unsigned char header[10];
    unsigned char crc_bytes[4];
    unsigned char *block = NULL;
    uint32_t crc;
    int result = -1;

    if (err && errlen)
        err[0] = 0;
    socket_init();
    crc_init();

    if (size > POLLINATOR_MAX_SIZE) {
        set_error(err, errlen, "file exceeds FAT32's 4 GiB minus 1 byte limit");
        return -1;
    }

    if (callbacks && callbacks->status)
        callbacks->status("Connecting...", user);
    sock = tcp_connect(ip, port, err, errlen);
    if (sock == POLLINATOR_INVALID_SOCKET)
        return -1;

    source = fopen(file_path, "rb");
    if (!source) {
        set_error(err, errlen, "cannot open the file");
        POLLINATOR_Closesocket(sock);
        return -1;
    }
    block = (unsigned char *)malloc(BLOCK_SIZE);
    if (!block) {
        set_error(err, errlen, "out of memory");
        fclose(source);
        POLLINATOR_Closesocket(sock);
        return -1;
    }

    /* Header handshake. */
    if (send_all(sock, "?", 1) != 0) {
        set_error(err, errlen, "cannot ask the K2 to start");
        goto done;
    }
    {
        char token;
        if (recv_token(sock, &token, err, errlen) != 0)
            goto done;
        if (token != 'H') {
            set_error(err, errlen,
                      "header handshake failed. Check that the K2 is running "
                      "POLLIN36.PGZ and shows POLLINATOR 3.6.");
            goto done;
        }
    }
    header[0] = 'P';
    header[1] = '6';
    header[2] = 'F';
    header[3] = 'T';
    header[4] = (unsigned char)(size & 0xFF);
    header[5] = (unsigned char)((size >> 8) & 0xFF);
    header[6] = (unsigned char)((size >> 16) & 0xFF);
    header[7] = (unsigned char)((size >> 24) & 0xFF);
    header[8] = (unsigned char)(strlen(name) & 0xFF);
    header[9] = (unsigned char)((strlen(name) >> 8) & 0xFF);
    if (send_all(sock, header, sizeof(header)) != 0) {
        set_error(err, errlen, "cannot send the header");
        goto done;
    }
    {
        char token;
        if (recv_token(sock, &token, err, errlen) != 0)
            goto done;
        if (token != 'F') {
            set_error(err, errlen,
                      "header handshake failed. Check that the K2 is running "
                      "POLLIN36.PGZ and shows POLLINATOR 3.6.");
            goto done;
        }
    }
    if (send_all(sock, name, strlen(name)) != 0) {
        set_error(err, errlen, "cannot send the file name");
        goto done;
    }

    /* Data blocks, alternating tokens, 1 KiB UART bursts. */
    crc = crc_update(0, header, sizeof(header));
    crc = crc_update(crc, name, strlen(name));
    {
        char previous = 0;
        for (uint64_t offset = 0; offset < size; offset += BLOCK_SIZE) {
            size_t count = (size - offset < BLOCK_SIZE) ? (size_t)(size - offset) : BLOCK_SIZE;
            size_t got = fread(block, 1, count, source);
            if (got != count) {
                set_error(err, errlen, "the file changed during the transfer");
                goto done;
            }
            char expected = (unsigned)(offset / BLOCK_SIZE) & 1 ? 'n' : 'N';
            char token = expect_token(sock, expected, previous, err, errlen);
            if (!token)
                goto done;
            previous = token;
            crc = crc_update(crc, block, count);

            for (size_t burst = 0; burst < count; burst += UART_BURST_SIZE) {
                if (burst)
                    SDL_Delay(UART_BURST_INTERVAL_MS);
                size_t n = (count - burst < UART_BURST_SIZE) ? (count - burst) : UART_BURST_SIZE;
                if (send_all(sock, block + burst, n) != 0) {
                    set_error(err, errlen, "the connection broke during the transfer");
                    goto done;
                }
            }
            if (callbacks && callbacks->progress)
                callbacks->progress(offset + count, size, user);
        }

        char token = expect_token(sock, 'C', previous, err, errlen);
        if (!token)
            goto done;

        /* Check the file did not grow. */
        {
            int c = fgetc(source);
            if (c != EOF) {
                set_error(err, errlen, "the file changed during the transfer");
                goto done;
            }
        }
    }

    crc_bytes[0] = (unsigned char)(crc & 0xFF);
    crc_bytes[1] = (unsigned char)((crc >> 8) & 0xFF);
    crc_bytes[2] = (unsigned char)((crc >> 16) & 0xFF);
    crc_bytes[3] = (unsigned char)((crc >> 24) & 0xFF);
    if (send_all(sock, crc_bytes, sizeof(crc_bytes)) != 0) {
        set_error(err, errlen, "cannot send the checksum");
        goto done;
    }

    /* SD readback: 'V' heartbeats answered with 'A', then 'K' or 'E'. */
    if (callbacks && callbacks->status)
        callbacks->status("Waiting for K2 SD readback...", user);
    for (;;) {
        char token;
        if (recv_token(sock, &token, err, errlen) != 0)
            goto done;
        if (token == 'V') {
            send_all(sock, "A", 1);
            continue;
        }
        if (token == 'K') {
            send_all(sock, "A", 1);
            result = 0;
            break;
        }
        if (token == 'E') {
            send_all(sock, "A", 1);
            set_error(err, errlen,
                      "the K2 reported a failure. Check its display for details.");
            goto done;
        }
        {
            char detail[96];
            snprintf(detail, sizeof(detail),
                     "unexpected K2 verification response '%c'", token);
            set_error(err, errlen, detail);
        }
        goto done;
    }

done:
    if (block)
        free(block);
    if (source)
        fclose(source);
    if (sock != POLLINATOR_INVALID_SOCKET)
        POLLINATOR_Closesocket(sock);
    return result;
}