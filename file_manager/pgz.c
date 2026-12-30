#include "pgz.h"

#define HANDOFF_ADDR 0x1fff00ul
#define HANDOFF_ARGS 0x40ul

extern const char pgz_handoff[], pgz_handoff_end[];

static unsigned long read_field(far_t address, char width)
{
    unsigned long value = 0;
    far_read(&value, address, width);
    return value;
}

static bool load_range(far_t start, unsigned long size, far_t staging, unsigned long bytes)
{
    if (start < 0x0200ul || start >= HANDOFF_ADDR || size > HANDOFF_ADDR - start)
        return false;

    far_t end = start + size;
    // Bank 0 above $BFFF contains the SD module, firmware and vectors.
    // $010000-$011FFF is scratch for the k2flat startup.
    if (start < 0x012000ul && end > 0xc000ul)
        return false;

    return end <= staging || start >= staging + bytes;
}

const char *pgz_launch(const char *name, far_t staging)
{
    if (!open_file(name))
        return "Could not open the PGZ.";
    unsigned long bytes = file_size();
    if (bytes > HANDOFF_ADDR - staging)
    {
        close_file();
        return "PGZ is too large to stage (511 KiB maximum).";
    }
    bool read_ok = read_file_far(staging, bytes) == bytes;
    close_file();
    if (!read_ok)
        return "Could not read the complete PGZ.";

    char magic = far_peek(staging);
    if (magic != 'Z' && magic != 'z')
        return "Invalid PGZ signature.";
    unsigned width = magic == 'Z' ? 3 : 4;
    unsigned header = 2 * width;
    if (bytes < 1ul + 2u * header)
        return "Incomplete PGZ.";

    far_t last = staging + bytes - header;
    far_t entry = read_field(last, width);
    if (read_field(last + width, width))
        return "PGZ has no final start address.";

    bool entry_loaded = false;
    far_t at = staging + 1;
    while (at < last && last - at >= header)
    {
        far_t dest = read_field(at, width);
        unsigned long length = read_field(at + width, width);
        at += header;
        if (!length || length > last - at)
            return "Invalid PGZ segment length.";
        if (!load_range(dest, length, staging, bytes))
            return "PGZ loads into reserved or unavailable memory.";
        if (entry >= dest && entry - dest < length)
            entry_loaded = true;
        at += length;
    }

    if (at != last || !entry_loaded)
        return "PGZ start address is outside its loaded data.";

    unsigned stub_size = (unsigned)(pgz_handoff_end - pgz_handoff);
    if (stub_size > 256)
        return "PGZ handoff does not fit in memory.";
    mouse_use_wheel(false);
    mouse_show(false);
    far_copy(HANDOFF_ADDR, (far_t)pgz_handoff, stub_size);
    far_t first_header = staging + 1;
    far_write(HANDOFF_ARGS, &first_header, sizeof(first_header));
    far_write(HANDOFF_ARGS + 0x10, &width, sizeof(width));
    ((void (*)(void))HANDOFF_ADDR)();
    return "PGZ handoff returned unexpectedly.";
}
