#ifndef POLLINATOR_STORAGE_H
#define POLLINATOR_STORAGE_H

#include <stdint.h>

const char *storage_begin(const char *name);
const char *storage_write_batch(uint32_t length);
const char *storage_begin_verify(uint32_t size);
const char *storage_verify_batch(uint32_t length);
const char *storage_publish(const char *name);
const char *storage_cancel(const char *error);

#endif
