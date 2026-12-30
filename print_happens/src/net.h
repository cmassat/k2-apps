// The Wi-Fi and printer dialogs.
#ifndef NET_H
#define NET_H

#include "design.h"

void net_init(void);                    // read the printer's address from the SD card
void net_wifi(void);                    // show the network, join one
bool net_printer(void);                 // ask for the printer's address
const char * net_printer_name(void);
void net_print(const Design * d);

#endif
