#ifndef FILE_MANAGER_PGZ_H
#define FILE_MANAGER_PGZ_H
#include <k2.h>

// Staging reuses the directory-list buffer. Returns an error, or launches
// without returning.
const char *pgz_launch(const char *name, far_t staging);

#endif
