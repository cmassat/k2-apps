#ifndef FAT_OPS_H
#define FAT_OPS_H
#include <k2.h>

#define FM_DEST_EXISTS 0x40

bool fm_mkdir(const char *name);
bool fm_check_entry(const K2DirEntry *entry);
bool fm_rename(const K2DirEntry *source, const char *name);
bool fm_copy(const K2DirEntry *source, const char *folder, const char *name);
#endif
