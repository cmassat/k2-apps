#include "design.h"

static bool		complete;               // all pictures could be loaded
static bool		measuring;              // a banner's length is wanted, not its pictures
static int		length;

// ---- A new design.

void design_new(Design * d, Type type)
{
	memset(d, 0, sizeof(*d));
	d->type = type;
	for (char p = 0; p < 2; p++)
	{
		Panel *	a = &d->panel[p];
		a->back = a->frame = a->graphic = NONE;
		a->font = lib_find(FONT, type == LETTER ? "RESUME" : "BLIPPO");
		a->back_ink = a->frame_ink = a->graphic_ink = a->text_ink = BLACK;
		a->size = type == LETTER ? SMALL : MEDIUM;
		a->layout = type == LETTER || type == BANNER ? LAY_SIDES : LAY_CENTER;
		for (char i = 0; i < LINES; i++)
			a->line[i].size = type == LETTER ? (p || i ? TEXT_TINY : TEXT_SMALL) :
				p ? TEXT_MEDIUM : TEXT_LARGE;
	}
}

// ---- Putting pictures in boxes.

static bool art_of(unsigned n, uchar ink, Art * a)
{
	const Item *	it = lib_item(n);
	if (measuring)
		return false;
	a->bits = lib_data(n);
	a->w = it->w;
	a->h = it->h;
	a->planes = it->planes;
	a->flags = it->flags;
	a->ink = ink;
	if (!a->bits)
		complete = false;
	return a->bits != 0;
}

static void put(unsigned n, uchar ink, int x, int y, int w, int h, unsigned across, unsigned down)
{
	static Art	a;
	static Box	b;
	if (!art_of(n, ink, &a))
		return;
	b.x = x, b.y = y, b.w = w, b.h = h;
	render_add(&a, &b, across, down, 0, 0);
}

static void shrink(Box * b, int x, int y)
{
	b->x += x;
	b->y += y;
	b->w -= 2 * x;
	b->h -= 2 * y;
}

static int units(unsigned pixels, uchar over, uchar under)
{
	return (int)(((unsigned long)pixels * over + (under >> 1)) / under);
}

// The part of a stretched picture that is free for text
static void use_area(const Item * it, Box * b)
{
	Box	all = *b;
	b->x = all.x + (int)((long)it->area_x * all.w / it->w) + 4;
	b->y = all.y + (int)((long)it->area_y * all.h / it->h) + 4;
	b->w = (int)((long)it->area_w * all.w / it->w) - 8;
	b->h = (int)((long)it->area_h * all.h / it->h) - 8;
}

// ---- The parts of a panel, each of which takes its share of the box.

static void draw_back(const Panel * p, Box * b, Box * inner)
{
	const Item *	it = lib_item(p->back);
	if (it->kind == PATTERN)
	{
		int			w = units(it->w, it->a, it->c), h = units(it->h, it->b, it->c);
		unsigned	across = (b->w + w / 2) / w, down = (b->h + h / 2) / h;
		if (!across)
			across = 1;
		if (!down)
			down = 1;
		// A long banner needs more copies than fit in one go
		for (unsigned x = 0, n; across; across -= n, x += n * w)
		{
			n = across > 24 ? 24 : across;
			put(p->back, p->back_ink, b->x + x, b->y, across == n ? b->w - x : n * w, b->h, n, down);
		}
		return;
	}
	put(p->back, p->back_ink, b->x, b->y, b->w, b->h, 1, 1);
	use_area(it, inner);
}

static void draw_frame(const Panel * p, const Box * b, Box * inner, char scale)
{
	static Art		a;
	static Box		at;
	const Item *	it = lib_item(p->frame);
	if (it->kind == FRAME)
	{
		put(p->frame, p->frame_ink, b->x, b->y, b->w, b->h, 1, 1);
		Box	area = *b;
		use_area(it, &area);
		// Where the background and the border both leave room
		int	right = inner->x + inner->w, bottom = inner->y + inner->h;
		if (area.x > inner->x)
			inner->x = area.x;
		if (area.y > inner->y)
			inner->y = area.y;
		if (area.x + area.w < right)
			right = area.x + area.w;
		if (area.y + area.h < bottom)
			bottom = area.y + area.h;
		inner->w = right - inner->x;
		inner->h = bottom - inner->y;
		return;
	}

	// Eight pieces, one above the other in the picture: a row, the two sides, a row
	int			w = units(it->w * scale, it->a, it->c), h = units(it->h * scale, it->b, it->c);
	unsigned	across = (b->w - 2 * w + w / 2) / w, down = (b->h - 2 * h + h / 2) / h;
	unsigned	bytes = ((it->w + 7) >> 3) * it->h;
	int			mid = b->w - 2 * w;
	inner->x = b->x + w, inner->y = b->y + h, inner->w = mid, inner->h = b->h - 2 * h;
	shrink(inner, 8, 6);
	if (!art_of(p->frame, p->frame_ink, &a))
		return;
	for (char i = 0; i < 8; i++)
	{
		static const uchar	column[8] = {0, 1, 2, 0, 2, 0, 1, 2}, line[8] = {0, 0, 0, 1, 1, 2, 2, 2};
		uchar	c = column[i], r = line[i];
		at.y = r == 0 ? b->y : r == 1 ? b->y + h : b->y + b->h - h;
		at.h = r == 1 ? b->h - 2 * h : h;
		at.x = c == 0 ? b->x : c == 1 ? b->x + w : b->x + b->w - w;
		at.w = c == 1 ? mid : w;
		if (c == 1 && across > 120)         // the top or bottom of a banner, in parts
		{
			unsigned	left = across;
			for (unsigned x = 0, n; left; left -= n, x += n * w)
			{
				n = left > 120 ? 120 : left;
				at.x = b->x + w + x;
				at.w = left == n ? mid - x : n * w;
				render_add(&a, &at, n, 1, 0, 0);
			}
		}
		else
			render_add(&a, &at, c == 1 ? across : 1, r == 1 ? down : 1, 0, 0);
		a.bits += bytes;
	}
}

static bool has_text(const Panel * p)
{
	for (char i = 0; i < LINES; i++)
		for (const char * t = p->line[i].text; *t; t++)
			if (*t != ' ')
				return true;
	return false;
}

#define SPACE	12                          // between a graphic and the text

// Fills in where the text may go: one box, or two, above and below.
static char draw_graphic(const Panel * p, const Box * b, Box * text)
{
	static Art		a;
	static Box		at;
	const Item *	it = lib_item(p->graphic);
	bool			words = has_text(p);
	uchar			lay = p->layout;
	int				w = units(it->w, it->a, it->c) << p->size, h = units(it->h, it->b, it->c) << p->size;
	int				most_w = b->w, most_h = b->h;

	if (lay == LAY_CORNERS)
		most_w = b->w / 2 - 4, most_h = words ? b->h / 3 : b->h / 2 - 4;
	else if (lay == LAY_LEFT || lay == LAY_RIGHT)
		most_w = words ? b->w / 2 : b->w;
	else if (lay == LAY_SIDES)
		most_w = words ? b->w / 3 : b->w / 2 - 4;
	else if (lay == LAY_ROWS)
		most_h = words ? b->h / 3 : b->h / 2 - 4;
	else if (words && lay < LAY_TILED)
		most_h = b->h * 3 / 5;
	if (w > most_w)
	{
		h = (int)((long)h * most_w / w);
		w = most_w;
	}
	if (h > most_h)
	{
		w = (int)((long)w * most_h / h);
		h = most_h;
	}
	if (w < 8 || h < 8)
		return 1;

	unsigned	n = lib_sized(p->graphic, w > 240 || p->size >= LARGE ? LARGE : w > 120 ? MEDIUM : SMALL);
	int			right = b->x + b->w - w, bottom = b->y + b->h - h;
	int			mid_x = b->x + (b->w - w) / 2, mid_y = b->y + (b->h - h) / 2;
	uchar		ink = p->graphic_ink;
	text[0] = *b;

	switch (lay)
	{
	case LAY_CENTER:
		put(n, ink, mid_x, mid_y, w, h, 1, 1);
		text[1] = *b;
		text[0].h = text[1].h = mid_y - SPACE - b->y;
		text[1].y = mid_y + h + SPACE;
		return 2;
	case LAY_TOP:
	case LAY_BOTTOM:
		put(n, ink, mid_x, lay == LAY_TOP ? b->y : bottom, w, h, 1, 1);
		break;
	case LAY_LEFT:
	case LAY_RIGHT:
	case LAY_SIDES:
		if (lay != LAY_RIGHT)
		{
			put(n, ink, b->x, mid_y, w, h, 1, 1);
			text->x += w + SPACE;
			text->w -= w + SPACE;
		}
		if (lay != LAY_LEFT)
		{
			put(n, ink, right, mid_y, w, h, 1, 1);
			text->w -= w + SPACE;
		}
		return 1;
	case LAY_CORNERS:
		put(n, ink, b->x, b->y, w, h, 1, 1);
		put(n, ink, right, b->y, w, h, 1, 1);
		put(n, ink, b->x, bottom, w, h, 1, 1);
		put(n, ink, right, bottom, w, h, 1, 1);
		break;
	default:
		{
			// Rows: one picture with gaps, repeated
			const Item *	real = lib_item(n);
			if (!art_of(n, ink, &a))
				return 1;
			unsigned	pad = real->w / 11 + 1, pad_y = real->h / 11 + 1;
			int			cw = (int)((long)w * (real->w + pad) / real->w);
			int			ch = (int)((long)h * (real->h + pad_y) / real->h);
			unsigned	across = (b->w + cw - w) / cw, down = lay >= LAY_TILED ? (b->h + ch - h) / ch : 1;
			if (!across)
				across = 1;
			if (!down)
				down = 1;
			at.w = across * cw;
			at.h = down * ch;
			at.x = b->x + (b->w - at.w + cw - w) / 2;
			at.y = lay == LAY_ROW_BOTTOM ? bottom : lay >= LAY_TILED ? b->y + (b->h - at.h + ch - h) / 2 : b->y;
			if (lay == LAY_STAGGERED)
			{
				// Every second row is moved by half a picture, and has one less
				at.h = ch;
				for (unsigned i = 0; i < down; i++, at.y += ch)
				{
					Box	odd = at;
					if (i & 1)
						odd.x += cw / 2, odd.w -= cw;
					render_add(&a, &odd, across - (i & 1), 1, pad, pad_y);
				}
				return 1;
			}
			render_add(&a, &at, across, down, pad, pad_y);
			if (lay == LAY_TILED)
				return 1;
			if (lay == LAY_ROWS)
			{
				at.y = bottom;
				render_add(&a, &at, across, 1, pad, pad_y);
			}
		}
	}
	// What is left between top and bottom
	if (lay != LAY_BOTTOM && lay != LAY_ROW_BOTTOM)
		text->y += h + SPACE, text->h -= h + SPACE;
	if (lay != LAY_TOP && lay != LAY_ROW_TOP)
		text->h -= h + SPACE;
	return 1;
}

// ---- Text. The size of a line is the height of its capitals.

static const uchar	capitals[TEXT_SIZES] = {18, 28, 42, 60, 88, 130, 42};

static struct
{
	Art		art;
	int		w, h;                           // on the page, without the padding
}	set[LINES];

// The part of a line's picture that counts as its size, in pixels: the letters and what
// their style adds, but not the white edge.
static Box * extent(const Art * a, uchar style)
{
	static Box	b;
	static const uchar	left[STYLES] = {0, 2, 0, 1, 5}, top[STYLES] = {0, 1, 0, 1, 3},
						right[STYLES] = {0, 2, 5, 5, 5}, bottom[STYLES] = {0, 1, 3, 3, 3};
	b.x = TEXT_PAD_X - left[style];
	b.y = TEXT_PAD_Y - top[style];
	b.w = a->w - b.x - TEXT_PAD_X + right[style];
	b.h = a->h - b.y - TEXT_PAD_Y + bottom[style];
	return &b;
}

// Where the whole picture has to go, so that this part of it fills the box
static void around(const Art * a, const Box * part, Box * to)
{
	int		w = to->w, h = to->h;
	to->w = (int)((long)w * a->w / part->w);
	to->h = (int)((long)h * a->h / part->h);
	to->x -= (int)((long)w * part->x / part->w);
	to->y -= (int)((long)h * part->y / part->h);
}

static void draw_lines(const Panel * p, char from, char to, const Box * b, uchar place)
{
	const Item *	font = lib_item(p->font);
	uchar			capital = text_capital(p->font);
	int				total = 0;
	char			count = 0;

	if (!capital || b->w < 10 || b->h < 6)
		return;
	for (char i = from; i < to; i++)
	{
		const Line *	l = &p->line[i];
		if (!text_make(l->text, p->font, (Style)l->style, &set[i].art))
		{
			set[i].art.bits = 0;            // an empty line: half as high as a normal one
			set[i].w = 0;
			set[i].h = capitals[l->size] / 2;
			total += set[i].h;
			continue;
		}
		set[i].art.ink = p->text_ink;
		const Box *	e = extent(&set[i].art, l->style);
		long	w = e->w, h = e->h;
		long	real = (long)capital * font->b;                     // the capitals' height, times c
		long	cap = capitals[l->size];
		w = w * font->a * cap / real;
		h = h * cap / capital;
		if (w > b->w || l->size == TEXT_FILL)
		{
			h = h * b->w / w;
			w = b->w;
			if (h > b->h)
				w = w * b->h / h, h = b->h;
		}
		set[i].w = (int)w;
		set[i].h = (int)h;
		total += (int)h;
		count++;
	}
	if (!count)
		return;

	// The space between lines gives way first, then the letters
	char	gaps = to - from - 1;
	int		gap = gaps ? total / (to - from) / 4 + 2 : 0;
	if (total + gaps * gap > b->h)
	{
		int	room = b->h - gaps * 3;
		gap = 3;
		if (total > room)
		{
			int	sum = 0;
			for (char i = from; i < to; i++)
			{
				set[i].w = (int)((long)set[i].w * room / total);
				set[i].h = (int)((long)set[i].h * room / total);
				sum += set[i].h;
			}
			total = sum;
		}
	}
	else if (place == PLACE_SPREAD && gaps)
		gap = (b->h - total) / gaps;
	total += gaps * gap;

	int		y = b->y + (place == PLACE_TOP ? 0 : place == PLACE_BOTTOM ? b->h - total : (b->h - total) / 2);
	for (char i = from; i < to; y += set[i].h + gap, i++)
	{
		static Box	at;
		const Art *	a = &set[i].art;
		if (!a->bits || !set[i].w || !set[i].h)
			continue;
		uchar	align = p->line[i].align;
		int		x = align == LEFT ? b->x : align == RIGHT ? b->x + b->w - set[i].w : b->x + (b->w - set[i].w) / 2;
		at.x = x, at.y = y, at.w = set[i].w, at.h = set[i].h;
		around(a, extent(a, p->line[i].style), &at);
		render_add(a, &at, 1, 1, 0, 0);
	}
}

static void draw_text(const Panel * p, const Box * b, char boxes)
{
	char	first = LINES, last = 0;
	for (char i = 0; i < LINES; i++)
		if (p->line[i].text[0])
		{
			if (first == LINES)
				first = i;
			last = i + 1;
		}
	if (first == LINES || p->font == NONE)
		return;
	if (boxes == 1)
	{
		draw_lines(p, first, last, b, p->place);
		return;
	}
	// Around the graphic: the first half above it. One line goes below.
	char	half = first + (last - first) / 2;
	if (half > first)
		draw_lines(p, first, half, &b[0], p->place);
	draw_lines(p, half, last, &b[1], p->place);
}

static void draw_panel(const Panel * p, const Box * b)
{
	static Box	inner, text[2], all;
	all = *b;
	inner = all;
	shrink(&inner, 6, 6);
	if (p->back != NONE)
		draw_back(p, &all, &inner);
	if (p->frame != NONE)
		draw_frame(p, &all, &inner, 1);
	text[0] = inner;
	char	boxes = 1;
	if (p->graphic != NONE)
		boxes = draw_graphic(p, &inner, text);
	draw_text(p, text, boxes);
}

// ---- Letterheads: the head and the foot of a page.

static void draw_letter(const Design * d)
{
	static Box		b;
	const Panel *	p = &d->panel[0];
	b.x = b.y = 0, b.w = LETTER_W, b.h = 180;
	if (p->back != NONE && !lib_item(p->back)->area_w)
	{
		// No room for text in this picture: it goes below
		static Box	below[2];
		put(p->back, p->back_ink, 0, 0, LETTER_W, 180, 1, 1);
		below[0].x = 6, below[0].y = 186, below[0].w = LETTER_W - 12, below[0].h = 90;
		if (p->graphic != NONE)
			draw_graphic(p, &below[0], &below[0]);
		draw_text(p, below, 1);
	}
	else
		draw_panel(p, &b);
	b.y = LETTER_H - 100, b.h = 100;
	draw_panel(&d->panel[1], &b);
}

// ---- Banners: as long as their text needs. Everything fills the height.

#define BANNER_GAP	30

static void draw_banner(const Design * d)
{
	const Panel *	p = &d->panel[0];
	static Box		all, inner, b;
	bool			framed = p->frame != NONE;
	static Art		text[2];
	int				w[2], widest = 0;
	char			lines = 0, line[2];

	inner.x = inner.y = 0, inner.w = 1000, inner.h = SHORT_SIDE;
	if (framed)
	{
		const Item *	it = lib_item(p->frame);
		inner.x = units(it->w * 2, it->a, it->c);
		inner.y = units(it->h * 2, it->b, it->c);
	}
	inner.x += 20;
	inner.y += 14;
	inner.h -= 2 * inner.y;

	for (char i = 0; i < LINES && lines < 2; i++)
		if (p->font != NONE && text_make(p->line[i].text, p->font, (Style)p->line[i].style, &text[lines]))
			line[lines++] = i;
	const Item *	font = p->font == NONE ? 0 : lib_item(p->font);
	int				high = lines == 2 ? (inner.h - 16) / 2 : inner.h;
	for (char i = 0; i < lines; i++)
	{
		const Box *	e = extent(&text[i], p->line[line[i]].style);
		long		wide = (long)high * e->w / e->h * font->a / font->b;
		if (wide > 12000)                   // more than the longest banner
			wide = 12000;
		w[i] = (int)wide;
		if (w[i] > widest)
			widest = w[i];
	}

	int		gw = 0, gh = 0;
	char	copies = 0;
	unsigned	graphic = NONE;
	if (p->graphic != NONE)
	{
		const Item *	it = lib_item(p->graphic);
		long			iw = units(it->w, it->a, it->c), ih = units(it->h, it->b, it->c);
		gh = p->size == SMALL ? inner.h / 2 : p->size == MEDIUM ? inner.h * 3 / 4 : inner.h;
		gw = (int)(iw * gh / ih);
		copies = p->layout == LAY_SIDES ? 2 : 1;
		graphic = lib_sized(p->graphic, LARGE);
	}
	length = 2 * inner.x + widest + copies * gw + (widest ? copies * BANNER_GAP : (copies - 1) * BANNER_GAP);
	if (length < 600)
		length = 600;
	if (measuring)
		return;

	all.x = all.y = 0, all.w = length, all.h = SHORT_SIDE;
	if (p->back != NONE)
	{
		b = all;
		draw_back(p, &all, &b);
	}
	if (framed)
	{
		b = all;
		draw_frame(p, &all, &b, 2);
	}
	int		x = inner.x, right = length - inner.x;
	int		gy = inner.y + (inner.h - gh) / 2;
	if (copies && p->layout != LAY_RIGHT)
	{
		put(graphic, p->graphic_ink, x, gy, gw, gh, 1, 1);
		x += gw + BANNER_GAP;
	}
	if (copies && (p->layout == LAY_RIGHT || copies == 2))
	{
		right -= gw;
		put(graphic, p->graphic_ink, right, gy, gw, gh, 1, 1);
		right -= BANNER_GAP;
	}
	for (char i = 0; i < lines; i++)
	{
		uchar	align = p->line[line[i]].align;
		int		free = right - x - w[i];
		text[i].ink = p->text_ink;
		b.w = w[i];
		b.h = high;
		b.x = x + (align == LEFT ? 0 : align == RIGHT ? free : free / 2);
		b.y = inner.y + i * (high + 16);
		around(&text[i], extent(&text[i], p->line[line[i]].style), &b);
		render_add(&text[i], &b, 1, 1, 0, 0);
	}
}

// ---- The calls.

void design_measure(const Design * d, char which, int * w, int * h)
{
	(void)which;
	*w = d->wide ? LONG_SIDE : SHORT_SIDE;
	*h = d->wide ? SHORT_SIDE : LONG_SIDE;
	if (d->type == LETTER)
	{
		*w = LETTER_W;
		*h = LETTER_H;
	}
	else if (d->type == BANNER)
	{
		text_begin();
		lib_begin();
		measuring = true;
		draw_banner(d);
		measuring = false;
		*w = length;
		*h = SHORT_SIDE;
	}
}

bool design_draw(const Design * d, char which)
{
	static Box	b;
	text_begin();
	lib_begin();
	complete = true;
	if (d->type == LETTER)
		draw_letter(d);
	else if (d->type == BANNER)
		draw_banner(d);
	else
	{
		b.x = b.y = 0;
		design_measure(d, which, &b.w, &b.h);
		draw_panel(&d->panel[which], &b);
	}
	return complete;
}

void design_draw_credit(void)
{
	static Art	a;
	static Box	b;
	if (!text_make("MADE WITH PRINT HAPPENS ON A WILDBITS K2", lib_find(FONT, "MINI"), SOLID, &a))
		return;
	b.w = a.w * 3 / 5;
	b.h = a.h;
	b.x = 0;
	b.y = 0;
	render_add(&a, &b, 1, 1, 0, 0);
}
