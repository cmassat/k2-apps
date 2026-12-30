#include "files.h"

// In a file, pictures and fonts are known by their id: a later library may have another order.
typedef struct Saved
{
	char		mark[4];
	uint32_t	id[2][4];               // 0: none
	Design		design;
} Saved;

static const char	mark[4] = {'P', 'H', 'D', '1'};
static char			names[MAX_FILES][FILE_NAME];
static unsigned		count;
static Saved		saved;

static const char * full(const char * name)
{
	static char	text[FILE_NAME + 4];
	sprintf(text, "%s.PHD", name);
	return text;
}

unsigned files_list(void)
{
	count = 0;
	far_t	block = sram_alloc(65536ul);
	if (!block)
	{
		lib_forget();
		block = sram_alloc(65536ul);
	}
	if (!block)
		return 0;
	unsigned			n = load_dir(block, 65536ul);
	const K2DirEntry *	e = (const K2DirEntry *)block;
	for (; n && count < MAX_FILES; n--, e++)
	{
		char	base = e->length - 4;
		if (e->attr & (K2_DIR_FOLDER | K2_DIR_HIDDEN) || e->length < 5 || base >= FILE_NAME ||
			e->name[base] != '.' || (e->name[base + 1] | 32) != 'p' || (e->name[base + 2] | 32) != 'h' ||
			(e->name[base + 3] | 32) != 'd')
			continue;
		memcpy(names[count], e->name, base);
		names[count++][base] = 0;
	}
	sram_free(block);
	return count;
}

const char * files_name(unsigned n)
{
	return names[n];
}

bool files_save(const char * name, const Design * d)
{
	memcpy(saved.mark, mark, 4);
	saved.design = *d;
	for (char p = 0; p < 2; p++)
	{
		const uint16_t *	item = &d->panel[p].back;
		for (char i = 0; i < 4; i++)
			saved.id[p][i] = item[i] == NONE ? 0 : lib_item(item[i])->id;
	}
	return save_file(full(name), (far_t)&saved, sizeof(saved));
}

static bool in_range(const Design * d)
{
	if (d->type >= TYPES || d->wide > 1)
		return false;
	for (char p = 0; p < 2; p++)
	{
		const Panel *	a = &d->panel[p];
		if (a->back_ink > 7 || a->frame_ink > 7 || a->graphic_ink > 7 || a->text_ink > 7 ||
			a->size >= SIZES || a->layout >= LAYOUTS || a->place >= PLACES)
			return false;
		for (char i = 0; i < LINES; i++)
			if (a->line[i].text[LINE_TEXT - 1] || a->line[i].size >= TEXT_SIZES ||
				a->line[i].style >= STYLES || a->line[i].align >= ALIGNS)
				return false;
	}
	return true;
}

LoadResult files_load(const char * name, Design * d)
{
	if (!load_file(full(name), (far_t)&saved, sizeof(saved)))
		return LOAD_NO_FILE;
	if (file_size() != sizeof(saved) || memcmp(saved.mark, mark, 4) || !in_range(&saved.design))
		return LOAD_NOT_OURS;
	LoadResult	result = LOAD_OK;
	*d = saved.design;
	for (char p = 0; p < 2; p++)
	{
		static const uchar	kinds[4][5] = {
			{TALL, WIDE, LETTERHEAD, PATTERN, PATTERN}, {THIN, FRAME, FRAME, FRAME, FRAME},
			{GRAPHIC, GRAPHIC, GRAPHIC, GRAPHIC, GRAPHIC}, {FONT, FONT, FONT, FONT, FONT}
		};
		uint16_t *	item = &d->panel[p].back;
		for (char i = 0; i < 4; i++)
		{
			item[i] = NONE;
			if (!saved.id[p][i])
				continue;
			for (char k = 0; k < 5 && item[i] == NONE; k++)
				item[i] = lib_by_id(saved.id[p][i], (Kind)kinds[i][k]);
			if (item[i] == NONE)
				result = LOAD_PART;
		}
	}
	return result;
}

bool files_delete(const char * name)
{
	return delete_file(full(name));
}
