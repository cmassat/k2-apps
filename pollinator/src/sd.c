/* Core2x SPI transport. SD v2, block-addressed cards, 512-byte sectors. */
#include "hardware.h"
#include "fatfs/ff.h"
#include "fatfs/diskio.h"

#define SELECT_CARD 1
#define SLOW_CLOCK 2
#define IDLE_BYTE 255
#define DATA_TOKEN 254
#define SECTOR_SIZE 512

static unsigned char clock_flags = SLOW_CLOCK;
static DSTATUS status = STA_NOINIT;
static unsigned char wait_ready(void);

static unsigned char release_card(void)
{
    spi_control(clock_flags);
    return spi_exchange(IDLE_BYTE) >= 0;
}

static int command(unsigned char number, LBA_t argument, unsigned char crc)
{
    unsigned int tries;
    unsigned char shift;
    int response;

    if (!release_card()) return -1;
    spi_control(clock_flags | SELECT_CARD);
    if (!wait_ready()) return -1;
    if (spi_exchange(0x40 | number) < 0) return -1;
    shift = 24;
    for (;;) {
        if (spi_exchange((unsigned char)(argument >> shift)) < 0) return -1;
        if (!shift) break;
        shift -= 8;
    }
    if (spi_exchange(crc) < 0) return -1;

    for (tries = 0; tries < 255; ++tries) {
        response = spi_exchange(IDLE_BYTE);
        if (response < 0 || response < 128) return response;
    }
    return -1;
}

DSTATUS disk_initialize(BYTE drive)
{
    unsigned int i;
    int r1, ocr;
    static const unsigned char r7[] = {0, 0, 1, 0xAA};

    if (drive) return STA_NOINIT;
    status = STA_NOINIT;
    clock_flags = SLOW_CLOCK;
    spi_control(clock_flags);
    for (i = 0; i < 80; ++i) {
        if (spi_exchange(IDLE_BYTE) < 0) goto done;
    }

    for (i = 0; i < 16; ++i) {
        if (command(0, 0, 0x95) == 1) break;
    }
    if (i == 16 || command(8, 0x1AA, 0x87) != 1) goto done;
    for (i = 0; i < sizeof(r7); ++i) {
        if (spi_exchange(IDLE_BYTE) != r7[i]) goto done;
    }

    for (i = 0; i < 1000; ++i) {
        r1 = command(55, 0, 1);
        if (r1 != 0 && r1 != 1) goto done;
        r1 = command(41, 0x40000000UL, 1);
        if (r1 == 0) break;
        if (r1 != 1) goto done;
    }
    if (i == 1000 || command(58, 0, 1) != 0) goto done;
    ocr = spi_exchange(IDLE_BYTE);
    if (ocr < 0 || (ocr & 0xC0) != 0xC0) goto done;
    for (i = 0; i < 3; ++i) {
        if (spi_exchange(IDLE_BYTE) < 0) goto done;
    }
    clock_flags = 0;
    status = 0;

done:
    if (!release_card()) status = STA_NOINIT;
    return status;
}

DSTATUS disk_status(BYTE drive)
{
    return drive ? STA_NOINIT : status;
}

static unsigned char read_sector(BYTE *data, LBA_t sector)
{
    unsigned int i;
    int value, crc_high, crc_low;
    unsigned char ok = 0;

    if (command(17, sector, 1) != 0) goto done;
    for (i = 0; i < 65535u; ++i) {
        value = spi_exchange(IDLE_BYTE);
        if (value != IDLE_BYTE) break;
    }
    if (i == 65535u || value != DATA_TOKEN) goto done;
    for (i = 0; i < SECTOR_SIZE; ++i) {
        value = spi_exchange(IDLE_BYTE);
        if (value < 0) goto done;
        data[i] = (BYTE)value;
    }
    crc_high = spi_exchange(IDLE_BYTE);
    crc_low = spi_exchange(IDLE_BYTE);
    if (crc_high < 0 || crc_low < 0) goto done;
    ok = sector_crc(data) == (((uint16_t)crc_high << 8) | crc_low);

done:
    return release_card() && ok;
}

static unsigned char wait_ready(void)
{
    unsigned int i;
    unsigned char tries;
    int value;

    for (tries = 0; tries < 4; ++tries) {
        for (i = 0; i < 65535u; ++i) {
            value = spi_exchange(IDLE_BYTE);
            if (value == IDLE_BYTE) return 1;
            if (value < 0) return 0;
        }
    }
    return 0;
}

static unsigned char write_sector(const BYTE *data, LBA_t sector)
{
    unsigned int i;
    uint16_t crc = sector_crc(data);
    int response;
    unsigned char ok = 0;

    if (command(24, sector, 1) != 0) goto done;
    if (spi_exchange(IDLE_BYTE) < 0 || spi_exchange(DATA_TOKEN) < 0) goto done;
    for (i = 0; i < SECTOR_SIZE; ++i) {
        if (spi_exchange(data[i]) < 0) goto done;
    }
    if (spi_exchange((unsigned char)(crc >> 8)) < 0 ||
        spi_exchange((unsigned char)crc) < 0) goto done;
    for (i = 0; i < 255; ++i) {
        response = spi_exchange(IDLE_BYTE);
        if (response != IDLE_BYTE) break;
    }
    /* Even a rejected packet can be followed by a busy period. */
    if (!wait_ready()) goto done;
    if (i == 255 || response < 0 || (response & 0x1F) != 5) goto done;
    /* CMD13/R2 reports errors discovered during internal programming. */
    if (command(13, 0, 1) != 0 || spi_exchange(IDLE_BYTE) != 0) goto done;
    ok = 1;

done:
    return release_card() && ok;
}

DRESULT disk_read(BYTE drive, BYTE *data, LBA_t sector, UINT count)
{
    if (drive || !count) return RES_PARERR;
    if (status) return RES_NOTRDY;
    while (count--) {
        if (!read_sector(data, sector++)) return RES_ERROR;
        data += SECTOR_SIZE;
    }
    return RES_OK;
}

DRESULT disk_write(BYTE drive, const BYTE *data, LBA_t sector, UINT count)
{
    if (drive || !count) return RES_PARERR;
    if (status) return RES_NOTRDY;
    while (count--) {
        /* A failed write can leave both the sector and the card state
         * uncertain. FatFs must see this at CTRL_SYNC even if it was writing
         * a secondary FAT or FSInfo sector. */
        if (!write_sector(data, sector++)) {
            status = STA_NOINIT;
            return RES_ERROR;
        }
        data += SECTOR_SIZE;
    }
    return RES_OK;
}

DRESULT disk_ioctl(BYTE drive, BYTE request, void *data)
{
    (void)data;
    if (drive || request != CTRL_SYNC) return RES_PARERR;
    if (status) return RES_NOTRDY;
    /* Every successful write already waited for programming and checked R2. */
    return RES_OK;
}
