#include <ctype.h>
#include "hardware.h"
#include "storage.h"
#include "fatfs/ff.h"

static FATFS volume;
static FIL file;
static char temporary[] = "POLLIN00.TMP";
static const char backup[] = "POLLIN.BAK";
static unsigned char file_open;
static unsigned char temp_owned;

static unsigned char destination_is_directory(const char *name)
{
    if (f_open(&file, name, FA_READ) != FR_OK) return 1;
    f_close(&file);
    return 0;
}

static unsigned char same_temp_name(const char *name)
{
    unsigned char i;

    for (i = 0; temporary[i]; ++i) {
        if (toupper((unsigned char)name[i]) != temporary[i]) return 0;
    }
    return name[i] == 0;
}

const char *storage_begin(const char *name)
{
    unsigned char index;
    FRESULT result;

    if (f_mount(&volume, "", 1) != FR_OK) return "SD MOUNT FAILED";
    if (volume.fs_type != FS_FAT32) return "SD CARD NEEDS FAT32";
    result = f_stat(name, 0);
    if (result == FR_OK) {
        if (destination_is_directory(name)) return "DESTINATION IS A DIRECTORY";
    } else if (result == FR_INVALID_NAME) {
        return "INVALID FAT32 FILENAME";
    } else if (result != FR_NO_FILE) {
        return "SD DIRECTORY READ FAILED";
    }

    for (index = 0; index < 100; ++index) {
        temporary[6] = '0' + index / 10;
        temporary[7] = '0' + index % 10;
        if (same_temp_name(name)) continue;
        result = f_open(&file, temporary, FA_WRITE | FA_CREATE_NEW);
        if (result == FR_EXIST) continue;
        if (result != FR_OK) break;
        file_open = temp_owned = 1;
        return 0;
    }
    return "CANNOT CREATE SD TEMP FILE";
}

const char *storage_write_batch(uint32_t remaining)
{
    unsigned int count;

    memory_position = SRAM_BASE;
    while (remaining) {
        block_length = remaining > BLOCK_SIZE ? BLOCK_SIZE : (unsigned int)remaining;
        copy_from_sram();
        if (f_write(&file, io_buffer, block_length, &count) != FR_OK ||
            count != block_length) return "SD WRITE FAILED OR CARD FULL";
        update_transfer_crc(io_buffer);
        remaining -= block_length;
        memory_position += block_length;
    }
    if (f_sync(&file) != FR_OK) return "SD SYNC FAILED";
    return 0;
}

static const char *close_file(void)
{
    file_open = 0;
    if (f_close(&file) != FR_OK) {
        temp_owned = 0;
        return "SD CLOSE FAILED. CHECK TEMP FILE.";
    }
    return 0;
}

const char *storage_begin_verify(uint32_t size)
{
    const char *error = close_file();

    if (error) return error;
    if (f_open(&file, temporary, FA_READ) != FR_OK) return "CANNOT REOPEN SD TEMP FILE";
    file_open = 1;
    if (f_size(&file) != size) return "SD FILE SIZE DID NOT MATCH";
    return 0;
}

const char *storage_verify_batch(uint32_t remaining)
{
    unsigned int count;

    while (remaining) {
        block_length = remaining > BLOCK_SIZE ? BLOCK_SIZE : (unsigned int)remaining;
        if (f_read(&file, io_buffer, block_length, &count) != FR_OK ||
            count != block_length) return "SD READBACK FAILED";
        update_transfer_crc(io_buffer);
        remaining -= block_length;
    }
    return 0;
}

const char *storage_publish(const char *name)
{
    FRESULT result;
    const char *error = close_file();

    if (error) return error;
    /* A failed rename may leave two entries pointing to the same chain. */
    temp_owned = 0;

    result = f_stat(name, 0);
    if (result == FR_OK) {
        if (destination_is_directory(name)) return "DESTINATION IS A DIRECTORY";
        if (f_unlink(backup) != FR_OK && f_stat(backup, 0) == FR_OK)
            return "SD REPLACE FAILED. CHECK POLLIN.BAK";
        if (f_rename(name, backup) != FR_OK)
            return "SD REPLACE FAILED. OLD FILE KEPT.";
        if (f_rename(temporary, name) != FR_OK) {
            f_rename(backup, name);
            return "SD RENAME FAILED. CHECK TEMP FILE.";
        }
        f_unlink(backup);
        return 0;
    }
    if (result != FR_NO_FILE) return "SD DIRECTORY READ FAILED";
    if (f_rename(temporary, name) != FR_OK) return "SD RENAME FAILED. CHECK TEMP FILE.";
    return 0;
}

const char *storage_cancel(const char *error)
{
    if (file_open) {
        const char *close_error = close_file();
        if (close_error) return close_error;
    }
    if (temp_owned) {
        temp_owned = 0;
        if (f_unlink(temporary) != FR_OK) return "SD SAVE FAILED. CHECK TEMP FILE.";
    }
    return error;
}
