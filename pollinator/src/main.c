#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "hardware.h"
#include "storage.h"
#include "server_config.h"
#include "wizfi.h"

#define NAME_BYTES 765
#define HEADER_BYTES 10
#define NETWORK_BLOCK_SIZE 16384u
#define TITLE "POLLINATOR 3.6 - WILDBITS K2 FILE RECEIVER"

uint32_t memory_position;
unsigned int block_length;
unsigned char io_buffer[BLOCK_SIZE];
uint32_t transfer_crc;

static unsigned char packet[HEADER_BYTES];
static char filename[NAME_BYTES + 1];

static void print_text(const char *text)
{
    while (*text) display_put((unsigned char)*text++);
}

static void show(const char *text)
{
    print_text(text);
    display_newline();
}

static unsigned char valid_name(unsigned int length)
{
    unsigned int i;
    unsigned char byte;

    if (filename[0] == ' ' || filename[length - 1] == ' ' ||
        filename[length - 1] == '.') return 0;
    for (i = 0; i < length; ++i) {
        byte = (unsigned char)filename[i];
        if (byte < 32 || byte == 127 || strchr("\\/:\"*?<>|", byte)) return 0;
    }
    return 1;
}

static uint32_t little_endian(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static void show_progress(unsigned int row, uint32_t received, uint32_t saved, uint32_t total)
{
    char number[11];

    display_seek(row);
    print_text("RX ");
    print_text(ultoa(received, number, 10));
    print_text(" / ");
    print_text(ultoa(total, number, 10));
    print_text(" BYTES   SD SAVED ");
    print_text(ultoa(saved, number, 10));
    print_text("   TIME ");
    timer_show();
    display_seek(row + 80);
}

static const char *receive_file(uint32_t size)
{
    uint32_t batch, pending, remaining = size, received = 0;
    unsigned int row = display_line_position();
    unsigned char token = 'N';
    const char *error;

    display_newline();
    show_progress(row, 0, 0, size);
    while (remaining) {
        batch = remaining > SRAM_BATCH_SIZE ? SRAM_BATCH_SIZE : remaining;
        memory_position = SRAM_BASE;
        pending = batch;
        while (pending) {
            block_length = pending > NETWORK_BLOCK_SIZE ? NETWORK_BLOCK_SIZE : (unsigned int)pending;
            if (!wifi_receive(token, block_length)) {
                show_progress(row, received + wifi_received(block_length), size - remaining, size);
                wifi_show_data_error();
                return "DATA TRANSFER FAILED";
            }
            received += block_length;
            token ^= 'N' ^ 'n';
            pending -= block_length;
            show_progress(row, received, size - remaining, size);
        }
        error = storage_write_batch(batch);
        if (error) return error;
        remaining -= batch;
        show_progress(row, received, size - remaining, size);
    }
    return 0;
}

static unsigned char confirm_pc(unsigned char token)
{
    memory_position = (uintptr_t)packet;
    return wifi_receive(token, 1) && packet[0] == 'A';
}

static const char *verify_file(uint32_t remaining)
{
    uint32_t batch;
    const char *error;

    while (remaining) {
        if (!confirm_pc('V')) return "PC DID NOT CONFIRM VERIFICATION STATUS";
        timer_update();
        batch = remaining > SRAM_BATCH_SIZE ? SRAM_BATCH_SIZE : remaining;
        error = storage_verify_batch(batch);
        if (error) return error;
        remaining -= batch;
    }
    return 0;
}

static const char *transfer(void)
{
    unsigned int name_length, i;
    unsigned char byte;
    uint32_t size, crc_seed, received_crc;
    const char *error;

    if (memcmp(packet, "P6FT", 4)) return "SENDER VERSION MISMATCH";
    size = little_endian(packet + 4);
    name_length = packet[8] | ((unsigned int)packet[9] << 8);
    if (!name_length || name_length > NAME_BYTES) return "INVALID FILENAME LENGTH";
    memory_position = (uintptr_t)filename;
    if (!wifi_receive('F', name_length) || !valid_name(name_length)) {
        return "INVALID OR INCOMPLETE FILENAME";
    }
    filename[name_length] = 0;
    transfer_crc = UINT32_C(0xFFFFFFFF);
    block_length = sizeof(packet);
    update_transfer_crc(packet);
    block_length = name_length;
    update_transfer_crc((const unsigned char *)filename);
    crc_seed = transfer_crc;

    for (i = 0; i < name_length && i < 76; ++i) {
        byte = (unsigned char)filename[i];
        if (byte >= 128) byte = '?';
        display_put(byte);
    }
    if (i < name_length) print_text("...");
    display_newline();
    error = storage_begin(filename);
    if (error) return error;

    show("RECEIVING AND SAVING TO SD");
    error = receive_file(size);
    if (error) return storage_cancel(error);
    memory_position = (uintptr_t)packet;
    if (!wifi_receive('C', 4)) return storage_cancel("MISSING TRANSFER CRC32");
    received_crc = little_endian(packet);
    if (~transfer_crc != received_crc) return storage_cancel("TRANSFER CRC32 MISMATCH");

    show("VERIFYING SD FILE");
    error = storage_begin_verify(size);
    if (error) return storage_cancel(error);
    transfer_crc = crc_seed;
    error = verify_file(size);
    if (error) return storage_cancel(error);
    if (~transfer_crc != received_crc) return storage_cancel("SD READBACK CRC32 MISMATCH");
    return storage_publish(filename);
}

static void show_network(unsigned char listening)
{
    display_clear();
    show(TITLE);
    if (station_ssid[0]) {
        print_text("WI-FI NETWORK ");
        show(station_ssid);
    } else if (station_ip[0]) {
        show("WI-FI NETWORK NAME UNAVAILABLE");
    } else {
        show("WI-FI: NO ASSOCIATION REPORTED");
    }
    if (!station_ip[0]) {
        if (station_ssid[0]) {
            show("JOINED WI-FI. WAITING FOR IPV4.");
            if (station_dhcp_off) show("STATION DHCP IS OFF");
        } else {
            show("JOIN YOUR ROUTER IN WIZNET2X, THEN RELAUNCH");
        }
        return;
    }
    print_text(station_ip);
    if (listening) {
        show(":" SERVER_PORT);
        show("READY TO RECEIVE A FILE");
    } else {
        display_newline();
    }
}

static void show_wifi_error(const char *command)
{
    show("WI-FI COMMAND FAILED");
    show(command);
    show(wifi_error());
}

static void wait_for_wifi(void)
{
    wifi_status();
    if (!station_ip[0] && !station_ssid[0]) wifi_enable_station();
    for (;;) {
        show_network(0);
        if (station_ip[0]) return;
        uart_guard_delay();
        wifi_status();
    }
}

void main(void)
{
    const char *error, *mode_command, *mode_error;
    char displayed_ip[sizeof(station_ip)];
    char displayed_ssid[sizeof(station_ssid)];

    display_init();
    show(TITLE);
    error = wifi_setup();
    if (error) {
        show_wifi_error(error);
        wifi_show_diagnostics();
        return;
    }

    wait_for_wifi();
    error = wifi_enable_server_mode();
    if (error) {
        mode_command = error;
        mode_error = wifi_error();
        show("RESTARTING WIZFI360 AND RETRYING");
        error = wifi_restart();
        if (error) {
            show("ORIGINAL SERVER MODE FAILURE");
            show(mode_command);
            show(mode_error);
            show_wifi_error(error);
            show("POWER THE K2 OFF AND ON, THEN RELAUNCH POLLINATOR");
            wifi_show_diagnostics();
            return;
        }
        wait_for_wifi();
        error = wifi_enable_server_mode();
        if (error) {
            show_wifi_error(error);
            wifi_show_diagnostics();
            return;
        }
    }

    wifi_prepare_header(packet, sizeof(packet));
    error = wifi_listen();
    if (error) {
        show_wifi_error(error);
        wifi_show_diagnostics();
        return;
    }

    show_network(1);
    strcpy(displayed_ip, station_ip);
    strcpy(displayed_ssid, station_ssid);
    for (;;) {
        switch (wifi_receive_header()) {
        case HEADER_READY:
            show_network(1);
            timer_start();
            error = transfer();
            if (error) show(error);
            else show("SAVED AND VERIFIED");
            print_text("ELAPSED TIME ");
            timer_show();
            display_newline();
            if (!confirm_pc(error ? 'E' : 'K')) show("RESULT DELIVERY NOT CONFIRMED");
            wifi_close();
            wifi_prepare_header(packet, sizeof(packet));
            show("READY FOR ANOTHER FILE");
            break;
        case HEADER_ERROR:
            show_network(1);
            wifi_show_header_error();
            confirm_pc('E');
            wifi_close();
            wifi_prepare_header(packet, sizeof(packet));
            break;
        default:
            wifi_status();
            if (strcmp(displayed_ip, station_ip) || strcmp(displayed_ssid, station_ssid)) {
                show_network(1);
                strcpy(displayed_ip, station_ip);
                strcpy(displayed_ssid, station_ssid);
            }
            break;
        }
    }
}
