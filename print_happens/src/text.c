#include "text.h"
#include "fast.h"

#define FIRST	33                      // ASCII; the font has 94 characters
#define CHARS	94
#define GAP		2                       // pixels between letters

typedef struct Font                     // as tools/mklib.py packs it
{
	uchar		capital, high, space, spare;
	struct
	{
		uchar		w, h;
		uint16_t	at;
	}			letter[CHARS];
	uchar		bits[1];
} Font;

#define MAX_TEXTS	20

static far_t	blocks[MAX_TEXTS];
static char		block_count;

void text_begin(void)
{
	while (block_count)
		sram_free(blocks[--block_count]);
}

char text_capital(unsigned font)
{
	const Font *	f = (const Font *)lib_data(font);
	return f ? f->capital : 0;
}

static unsigned	stride, size;           // of the line being made: bytes in a row, in a picture

// to |= from, moved right and down; negative is left and up. What leaves the picture at the
// side comes back a row further, so the edges have to be empty.
static void add(uchar * to, const uchar * from, int right, int down)
{
	int			skip = down * (int)stride + (right >> 3);
	unsigned	n = size;
	char		bits = right & 7;
	if (skip >= 0)
	{
		to += skip;
		n -= skip;
	}
	else
	{
		from -= skip;
		n += skip;
	}
	fast_out = (far_t)to;
	fast_bits = (far_t)from;
	fast_count = n;
	fast_shift = bits;
	if (bits == 7 && skip == -1)
	{
		fast_bits--;                        // quicker as one to the left
		fast_shift = -1;
	}
	else if (bits > 1 && skip >= 0)
	{
		fast_out++;                         // the first byte is empty, and there is none before it
		fast_bits++;
		fast_count--;
	}
	fast_or();
}

static void take_out(uchar * to, const uchar * from)
{
	for (unsigned n = size; n; n--)
		*to++ &= ~*from++;
}

// to = from, made larger by this much on both sides
static void spread(uchar * to, const uchar * from, char x, char y)
{
	far_copy((far_t)to, (far_t)from, size);
	add(to, from, x, y);
	add(to, from, -x, -y);
}

static void draw_letters(uchar * to, const Font * f, const char * text)
{
	unsigned	x = TEXT_PAD_X;
	to += TEXT_PAD_Y * stride;
	for (; *text; text++)
	{
		uchar	c = (uchar)*text - FIRST;
		if (c >= CHARS || !f->letter[c].w)
		{
			x += f->space;
			continue;
		}
		const uchar *	from = f->bits + f->letter[c].at;
		char			bytes = (f->letter[c].w + 7) >> 3, bits = x & 7;
		uchar *			p = to + (x >> 3);
		for (char y = f->letter[c].h; y; y--)
		{
			uchar *	q = p;
			for (char i = bytes; i; i--)
			{
				unsigned	pair = (unsigned)*from++ << 8 >> bits;
				*q++ |= (uchar)(pair >> 8);
				*q |= (uchar)pair;
			}
			p += stride;
		}
		x += f->letter[c].w + GAP;
	}
}

bool text_make(const char * text, unsigned font, Style style, Art * out)
{
	const Font *	f = (const Font *)lib_data(font);
	if (!f || block_count >= MAX_TEXTS)
		return false;

	unsigned	w = 0;
	uchar		h = f->capital;
	bool		any = false;
	for (const char * p = text; *p; p++)
	{
		uchar	c = (uchar)*p - FIRST;
		if (c >= CHARS || !f->letter[c].w)
			w += f->space;
		else
		{
			any = true;
			w += f->letter[c].w + GAP;
			if (f->letter[c].h > h)
				h = f->letter[c].h;
		}
	}
	if (!any || w > 3600)
		return false;
	w += 2 * TEXT_PAD_X;
	stride = (w + 7 + 8) >> 3;              // draw_letters() may touch one byte more
	size = stride * (h + 2 * TEXT_PAD_Y);
	far_t	block = sram_alloc(4ul * size + 2);     // fast_or() may touch one byte more
	if (!block)
		return false;
	blocks[block_count++] = block;
	far_fill(block, 0, 4ul * size + 2);

	uchar *	ink = (uchar *)block, * mask = ink + size, * plain = mask + size, * more = plain + size;
	draw_letters(plain, f, text);
	if (style == SOLID)
		far_copy((far_t)ink, (far_t)plain, size);
	else if (style == OUTLINE)
	{
		spread(more, plain, 1, 0);
		spread(mask, more, 1, 0);
		spread(ink, mask, 0, 1);
	}
	else if (style == SHADOW)
	{
		spread(more, plain, 2, 0);
		spread(mask, more, 0, 1);
		add(ink, plain, 5, 3);
		take_out(ink, mask);
		add(ink, plain, 0, 0);
	}
	else if (style == BLOCK_3D)
	{
		spread(ink, plain, 1, 0);
		add(ink, plain, 0, -1);
		for (char i = 1; i <= 5; i++)
			add(ink, plain, i, (i + 1) >> 1);
	}

	if (style == REVERSED)
	{
		memset(ink, 0xff, size);
		take_out(ink, plain);
		memset(mask, 0xff, size);
	}
	else
	{
		// The mask is all of it, with a white edge
		add(ink, plain, 0, 0);
		spread(more, ink, 1, 0);
		spread(mask, more, 2, 0);
		spread(more, mask, 0, 1);
		spread(mask, more, 0, 1);
		if (style == OUTLINE || style == BLOCK_3D)
			take_out(ink, plain);
	}

	out->bits = ink;
	out->w = stride << 3;
	out->h = h + 2 * TEXT_PAD_Y;
	out->planes = 1;
	out->flags = HAS_MASK;
	out->ink = BLACK;
	return true;
}
