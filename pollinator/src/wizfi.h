#ifndef POLLINATOR_WIZFI_H
#define POLLINATOR_WIZFI_H

extern char station_ip[16];
extern char station_ssid[33];
extern unsigned char station_dhcp_off;

enum header_status {
    HEADER_IDLE, HEADER_ERROR, HEADER_READY
};

const char *wifi_setup(void);
const char *wifi_restart(void);
const char *wifi_enable_server_mode(void);
const char *wifi_error(void);
void wifi_show_diagnostics(void);
void wifi_status(void);
void wifi_enable_station(void);
const char *wifi_listen(void);
void wifi_prepare_header(unsigned char *header, unsigned int length);
enum header_status wifi_receive_header(void);
void wifi_show_header_error(void);
void wifi_show_data_error(void);
unsigned char wifi_receive(unsigned char token, unsigned int length);
unsigned int wifi_received(unsigned int length);
void wifi_close(void);

#endif
