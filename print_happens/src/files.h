// Designs on the SD card, as NAME.PHD.
#ifndef FILES_H
#define FILES_H

#include "design.h"

#define FILE_NAME	9                   // 8 letters and the 0
#define MAX_FILES	64

typedef enum LoadResult
{
	LOAD_OK, LOAD_NO_FILE, LOAD_NOT_OURS, LOAD_PART     // part: the library lacks something in it
} LoadResult;

unsigned files_list(void);              // reads the folder; returns how many there are
const char * files_name(unsigned n);    // without .PHD
bool files_save(const char * name, const Design * d);
LoadResult files_load(const char * name, Design * d);
bool files_delete(const char * name);

#endif
