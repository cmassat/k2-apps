// The Wi-Fi and printer dialogs.
#ifndef NET_H
#define NET_H

void net_init(void);                    // read the printer's address from the SD card
void net_wifi(void);                    // show the network, join one
bool net_printer(void);                 // ask for the printer's address
void net_print(void);                   // print the bitmap

#endif
