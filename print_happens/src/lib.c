#include "lib.h"
#include "fast.h"

#define HEAD	16

// 1.2 MB have no room in one place, so they go to three: all of gfx_alloc's memory, what is
// left behind the program's variables (build.sh checks that it is), and the rest to sram_alloc's.
#define GFX_TOP	0x100000ul
#define FREE_AT	0x130000ul
#define FREE_TOP 0x180000ul
#define PLACES	3

static Item *			items;
static unsigned			count;
static uint32_t			total;
static struct
{
	uint32_t		from, to;               // this part of the file
	const uchar *	at;
}	places[PLACES];

const Item * lib_item(unsigned n)
{
	return &items[n];
}

// ---- Reading the file.

#ifndef HOST
#define DEPTH	4                       // folders in folders; each level's list has a bank at FREE_AT
#define FOLDERS	400                     // enough: do not read a huge card for minutes

static unsigned	looked;

static bool search(char depth)          // the folders in the current one. If found, stays there
{
	const K2DirEntry *	e = (const K2DirEntry *)(FREE_AT + depth * 0x10000ul);
	unsigned			n = load_dir((far_t)e, 0x10000ul);
	for (; n; n--, e++)
	{
		if (!(e->attr & K2_DIR_FOLDER) || e->attr & (K2_DIR_HIDDEN | K2_DIR_SYSTEM) || e->name[0] == '.')
			continue;
		if (looked == FOLDERS)
			return false;
		looked++;
		if (!change_dir(e->name))
			continue;
		if (open_file(LIBRARY) || (depth + 1 < DEPTH && search(depth + 1)))
			return true;
		if (!change_dir(".."))
			return false;
	}
	return false;
}
#endif

// Nothing tells a program which folder it was started from: the current one is always the
// card's main folder. So look for the file, and stay in its folder, for designs and settings.
static LibError find_file(void)
{
	if (open_file(LIBRARY))
		return LIB_OK;
	if (file_error() != K2_FILE_NOT_FOUND)
		return LIB_NO_CARD;
	#ifndef HOST
	if (change_dir("PRINTHAP"))
	{
		if (open_file(LIBRARY))
			return LIB_OK;
		change_dir("/");
	}
	looked = 0;
	if (search(0))
		return LIB_OK;
	#endif
	return LIB_NO_FILE;
}

static bool read_part(uchar * to, uint32_t n, uint32_t done, void (* progress)(char percent))
{
	while (n)
	{
		uint32_t	part = n > 16384 ? 16384 : n;
		if (read_file_far((far_t)to, part) != part)
			return false;
		to += part;
		n -= part;
		done += part;
		if (progress)
			progress((char)(done / (total / 100 + 1)));
	}
	return true;
}

LibError lib_open(void (* progress)(char percent))
{
	static union
	{
		char		b[HEAD];
		uint32_t	l[HEAD / 4];
		uint16_t	w[HEAD / 2];
	}	head;

	if (!init_sd())
		return LIB_NO_CARD;
	LibError	found = find_file();
	if (found != LIB_OK)
		return found;
	if (read_file(head.b, HEAD) != HEAD || memcmp(head.b, "PHL1", 4) || file_size() != head.l[2])
		return LIB_BAD_FILE;
	count = head.w[2];
	total = head.l[2];

	uint32_t	heads = count * (uint32_t)sizeof(Item);
	if (sizeof(Item) != 52 || heads > 60000ul)
		return LIB_BAD_FILE;
	items = (Item *)gfx_alloc(heads);
	if (!items || !read_part((uchar *)items, heads, 0, 0))
		return LIB_BAD_FILE;

	// Each place takes as many whole items as fit
	uint32_t	from = HEAD + heads;
	unsigned	item = 0;
	for (char i = 0; i < PLACES && from < total; i++)
	{
		uint32_t	room = total;
		#ifndef HOST
		if (i == 0)
			room = GFX_TOP - ((far_t)items + heads + 64);
		else if (i == 1)
			room = FREE_TOP - FREE_AT;
		#endif
		uint32_t	to = from;
		while (item < count)
		{
			uint32_t	end = item + 1 < count ? items[item + 1].at : total;
			if (end - from > room)
				break;
			to = end;
			item++;
		}
		places[i].from = from;
		places[i].to = to;
		places[i].at = i == 1 ? (const uchar *)FREE_AT :
			(const uchar *)(i ? sram_alloc(to - from) : gfx_alloc(to - from));
		if (!places[i].at)
			return LIB_NO_ROOM;
		if (!read_part((uchar *)places[i].at, to - from, from, progress))
			return LIB_NO_CARD;
		from = to;
	}
	if (from < total)
		return LIB_NO_ROOM;
	close_file();
	return LIB_OK;
}

// ---- Looking things up.

unsigned lib_find(Kind kind, const char * name)
{
	const Item *	p = items;
	for (unsigned i = 0; i < count; i++, p++)
		if (p->kind == kind && p->name[0] == *name && !strcmp(p->name, name))
			return i;
	return NONE;
}

unsigned lib_by_id(uint32_t id, Kind kind)
{
	for (unsigned i = 0; i < count; i++)
		if (items[i].id == id && items[i].kind == kind)
			return i;
	return NONE;
}

unsigned lib_list(Kind kind, char group, unsigned * list, unsigned max)
{
	unsigned	n = 0;
	for (unsigned i = 0; i < count && n < max; i++)
		if (items[i].kind == kind && items[i].group == group && !items[i].size)
			list[n++] = i;
	return n;
}

unsigned lib_sized(unsigned n, char size)
{
	const Item *	it = &items[n];
	unsigned		best = n;
	if (it->kind != GRAPHIC)
		return n;
	const Item *	o = items;
	for (unsigned i = 0; i < count; i++, o++)
	{
		if (o->kind == GRAPHIC && o->group == it->group && o->size <= size &&
			o->size > items[best].size && !strcmp(o->name, it->name))
			best = i;
	}
	return best;
}

// ---- What is unpacked at the moment.

#define KEEP	12

static struct
{
	unsigned	item;
	far_t		block;
	unsigned	used;                   // lib_begin()s so far when it was last asked for
}	cache[KEEP];
static unsigned	round = 1;

void lib_begin(void)
{
	round++;
}

static bool drop_oldest(void)
{
	char	oldest = KEEP;
	for (char i = 0; i < KEEP; i++)
		if (cache[i].block && cache[i].used != round &&
			(oldest == KEEP || round - cache[i].used > round - cache[oldest].used))
			oldest = i;
	if (oldest == KEEP)
		return false;
	sram_free(cache[oldest].block);
	cache[oldest].block = 0;
	return true;
}

void lib_forget(void)
{
	round++;
	while (drop_oldest())
		;
}

static far_t room(uint32_t n)
{
	for (;;)
	{
		far_t	block = sram_alloc(n);
		if (block || !drop_oldest())
			return block;
	}
}

const uchar * lib_data(unsigned n)
{
	if (n >= count)
		return 0;
	char	slot = KEEP;
	for (char i = 0; i < KEEP; i++)
	{
		if (!cache[i].block)
			slot = i;
		else if (cache[i].item == n)
		{
			cache[i].used = round;
			return (const uchar *)cache[i].block;
		}
	}
	if (slot == KEEP)
	{
		if (!drop_oldest())
			return 0;
		for (slot = 0; cache[slot].block; slot++)
			;
	}

	const Item *	it = &items[n];
	far_t			block = room(it->raw);
	char			place = 0;
	if (!block)
		return 0;
	while (it->at >= places[place].to)
		place++;
	fast_bits = (far_t)places[place].at + (it->at - places[place].from);
	fast_out = block;
	fast_count = (unsigned)it->raw;
	fast_unpack();
	cache[slot].item = n;
	cache[slot].block = block;
	cache[slot].used = round;
	return (const uchar *)block;
}
