// The artwork: PRINTHAP.LIB, made by tools/mklib.py. All of it is in memory from the start,
// packed. lib_data() unpacks an item, and keeps the last ones.
#ifndef LIB_H
#define LIB_H

#include <k2.h>

typedef unsigned char	uchar;

typedef enum Kind
{
	GRAPHIC, TALL, WIDE, LETTERHEAD, FRAME, THIN, PATTERN, FONT
} Kind;

typedef enum GraphicSet
{
	COLOR_SET, BW_SET, ICON_SET, C64_SET, GRAPHIC_SETS
} GraphicSet;

#define HAS_MASK	1                   // one more plane: 1 where the picture is not see-through
#define IS_OPAQUE	2

typedef struct Item                     // as in the file: 52 bytes
{
	char		name[20];
	uchar		kind, group, size, planes;
	uint32_t	id;                     // in saved designs
	uint16_t	w, h;
	uchar		flags;
	uchar		a, b, c;                // a pixel is a/c by b/c units of 1/120 inch
	uint16_t	area_x, area_y, area_w, area_h;     // the best place for text
	uint32_t	at, raw;
} Item;

#define NONE	0xffffu
#define LIBRARY	"PRINTHAP.LIB"

typedef enum LibError
{
	LIB_OK, LIB_NO_CARD, LIB_NO_FILE, LIB_BAD_FILE, LIB_NO_ROOM
} LibError;

LibError lib_open(void (* progress)(char percent));
const Item * lib_item(unsigned n);
unsigned lib_find(Kind kind, const char * name);        // NONE if there is no such item
unsigned lib_by_id(uint32_t id, Kind kind);
// The items of a kind, each name once, in order. Returns how many.
unsigned lib_list(Kind kind, char group, unsigned * list, unsigned max);
unsigned lib_sized(unsigned n, char size);              // the same graphic, drawn for this size

// Unpacked, or 0: no memory. It stays until lib_begin(), and beyond if there is room.
const uchar * lib_data(unsigned n);
void lib_begin(void);                   // nothing that lib_data() returned is in use any more
void lib_forget(void);                  // free it all

#endif
