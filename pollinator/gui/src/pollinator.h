/* Pollinator sender protocol, ported from tools/send.py in the pollinator
   repository. The K2 receiver (POLLIN36.PGZ, "POLLINATOR 3.6") speaks:

     PC -> K2: '?'                      ask to start a file
     K2 -> PC: 'H'                      header accepted
     PC -> K2: "P6FT" + u32 size + u16 name length (little endian)
     K2 -> PC: 'F'                      send the name
     PC -> K2: the UTF-8 name bytes
     then, for every 16 KiB block, alternating:
     K2 -> PC: 'N' (even block) or 'n' (odd block); a duplicate token may be
               skipped. PC -> K2: the block, in 1 KiB bursts with 100 ms
               pauses between bursts.
     K2 -> PC: 'C'                      all blocks received
     PC -> K2: u32 CRC-32 (zlib) of header + name + all data, little endian
     K2 -> PC: 'V' heartbeats during SD readback; answer each with 'A'
     K2 -> PC: 'K' verified, or 'E' failure (acknowledge with 'A' either way)
*/

#ifndef POLLINATOR_H
#define POLLINATOR_H

#include <stddef.h>
#include <stdint.h>

#define POLLINATOR_DEFAULT_PORT 6502
#define POLLINATOR_MAX_SIZE ((uint64_t)1 << 32) - 1

typedef struct PollinatorCallbacks {
    /* Called after each block with bytes sent so far and the total. */
    void (*progress)(uint64_t sent, uint64_t total, void *user);
    /* Called at phase changes ("Connecting...", "Waiting for K2 SD readback"). */
    void (*status)(const char *message, void *user);
} PollinatorCallbacks;

/* Checks that name is a legal FAT32 destination filename (same rules as
   tools/send.py). Returns 0, or -1 and fills err. */
int pollinator_check_name(const char *name, char *err, size_t errlen);

/* Sends file_path (size bytes) to ip:port as name on the K2's SD card.
   Returns 0 on success, -1 on failure with a human-readable message in err.
   Callbacks may be NULL. */
int pollinator_send(const char *ip, int port, const char *file_path,
                    const char *name, uint64_t size,
                    const PollinatorCallbacks *callbacks, void *user,
                    char *err, size_t errlen);

#endif /* POLLINATOR_H */