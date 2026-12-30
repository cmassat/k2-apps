#include "render.h"

#define MAX_THINGS	64
#define MAX_EDGES	16000

typedef struct Thing
{
	Art				art;
	unsigned long	plane;              // bytes in one
	unsigned		stride;
	unsigned		cell, cells;        // along the row: pixels in one copy, with its gap; copies
	unsigned		size;               // of those, without the gap
	unsigned		cross_cell, cross_size, cross;  // the same down the page; cross: pixels in all
	bool			sideways;           // a row on the paper is a column of the picture
	bool			back, cross_back;   // mirrored
	bool			clipped;            // edge has only what is on the paper, and left is 0
	long			top, bottom;        // rows, the second not included
	int				left;               // may be outside the paper, a little
	unsigned		wide;
	const unsigned *	edge;           // where each pixel along the row starts, and the end
	long			next;               // the row at which another pixel row comes
	unsigned		at;                 // the pixel row now, and what is left of the division for it
	unsigned long	rest;
	unsigned long	high;               // bottom - top
	unsigned		step;               // cross / high, and what is left
	unsigned long	step_rest;
} Thing;

static Thing	things[MAX_THINGS];
static char		thing_count;
static unsigned	edges[MAX_EDGES];
static unsigned	edge_count;
static View		view;

static unsigned	row_width;

void render_begin(const View * v)
{
	static bool	ready;
	if (!ready)
		fast_init();
	ready = true;
	thing_count = 0;
	edge_count = 0;
	view = *v;
}

void render_view(const View * v)
{
	view = *v;
}

static long dots(long units)
{
	return (units * view.scale) >> 8;
}

// Many things share these, such as the four sides of a border.
static const unsigned * edges_for(unsigned pixels, unsigned wide)
{
	for (char i = 0; i < thing_count; i++)
		if (!things[i].clipped && things[i].cell * things[i].cells == pixels && things[i].wide == wide)
			return things[i].edge;
	if (edge_count + pixels + 1 > MAX_EDGES)
		return 0;
	unsigned *	p = edges + edge_count;
	unsigned	step = wide / pixels, rest = wide % pixels, at = 0, over = 0;
	edge_count += pixels + 1;
	const unsigned *	start = p;
	for (unsigned i = 0; i < pixels; i++)
	{
		*p++ = at;
		at += step;
		over += rest;
		if (over >= pixels)
		{
			over -= pixels;
			at++;
		}
	}
	*p = wide;
	return start;
}

void render_add(const Art * art, const Box * box, unsigned across, unsigned down, char pad_x, char pad_y)
{
	if (thing_count == MAX_THINGS || !art->bits || box->w <= 0 || box->h <= 0 || !across || !down)
		return;
	Thing *	t = &things[thing_count];
	long	x0 = dots(box->x), x1 = dots((long)box->x + box->w);
	long	y0 = dots(box->y), y1 = dots((long)box->y + box->h);
	long	w = dots(view.w), h = dots(view.h), left, right;

	t->art = *art;
	t->stride = (art->w + 7) >> 3;
	t->plane = (unsigned long)t->stride * art->h;
	t->sideways = view.turn & 1;
	if (view.turn == 0)
		left = x0, right = x1, t->top = y0, t->bottom = y1;
	else if (view.turn == 1)
		left = h - y1, right = h - y0, t->top = x0, t->bottom = x1;
	else if (view.turn == 2)
		left = w - x1, right = w - x0, t->top = h - y1, t->bottom = h - y0;
	else
		left = y0, right = y1, t->top = w - x1, t->bottom = w - x0;
	t->top += view.y;
	t->bottom += view.y;
	left += view.x;
	right += view.x;
	if (left < -10000 || right - left > 30000 || right > 30000 || left >= right || t->top >= t->bottom)
		return;
	t->left = (int)left;
	t->wide = (unsigned)(right - left);
	t->back = view.turn == 1 || view.turn == 2;
	t->cross_back = view.turn >= 2;
	t->clipped = false;

	unsigned	cw = art->w + pad_x, ch = art->h + pad_y;
	if (t->sideways)
	{
		t->cell = ch, t->cells = down, t->size = art->h;
		t->cross_cell = cw, t->cross = cw * across, t->cross_size = art->w;
	}
	else
	{
		t->cell = cw, t->cells = across, t->size = art->w;
		t->cross_cell = ch, t->cross = ch * down, t->cross_size = art->h;
	}
	if ((unsigned long)t->cell * t->cells > MAX_LINE)
		return;
	t->edge = edges_for(t->cell * t->cells, t->wide);
	if (!t->edge)
		return;
	t->high = t->bottom - t->top;
	t->step = (unsigned)(t->cross / t->high);
	t->step_rest = t->cross % t->high;
	thing_count++;
}

// ---- One row of pixels of one picture, as colour numbers.

// The first n bytes again and again after them
static void repeat(uchar * at, unsigned n, unsigned more)
{
	#ifdef HOST
	for (uchar * to = at + n; more; more--)
		*to++ = *at++;
	#else
	far_copy((far_t)at + n, (far_t)at, more);       // from low to high, so it copies its copies
	#endif
}

static void draw(const Thing * t)
{
	uchar *		line = FAST_LINE;
	unsigned	at = t->cross_back ? t->cross - 1 - t->at : t->at, pixels = t->cell * t->cells;
	if (t->cross_cell != t->cross)
		at %= t->cross_cell;
	if (at >= t->cross_size)
		return;                         // in the gap

	// One copy. A mirrored one has its gap first
	unsigned	gap = t->cell - t->size;
	far_t		bits = (far_t)t->art.bits;
	fast_plane = (unsigned)t->plane;    // no picture has 64 KB
	fast_color_too = t->art.planes == 3;
	fast_masked = t->art.flags & HAS_MASK ? 1 : 0;
	fast_opaque = t->art.flags & IS_OPAQUE ? 1 : 0;
	fast_ink = t->art.ink;
	if (t->sideways)
	{
		fast_bits = bits + (at >> 3);
		fast_bit = 0x80 >> (at & 7);
		fast_count = t->size;
		fast_from = t->back ? (t->size - 1) * t->stride : 0;
		fast_step = t->back ? 0 - t->stride : t->stride;
		fast_to = t->back ? gap : 0;
		fast_column();
		if (gap)
			memset(t->back ? line : line + t->size, CLEAR, gap);
	}
	else
	{
		fast_bits = bits + at * t->stride;
		fast_count = t->stride;
		if (fast_color_too)
			fast_color();
		else
			fast_mono();
		if (gap)
			memset(line + t->size, CLEAR, gap);
		if (t->back)
		{
			fast_count = t->cell;
			fast_flip();
		}
	}
	if (t->cells > 1)
		repeat(line, t->cell, pixels - t->cell);

	line[pixels] = 0xfe;                // unlike any colour
	fast_edge = (far_t)t->edge;
	fast_left = t->left;
	fast_runs();
}

// Whatever is not on the paper gets no width. False: no room for the edges.
static bool clip(Thing * t)
{
	unsigned			n = t->cell * t->cells + 1;
	const unsigned *	from = t->edge;
	unsigned *			to = edges + edge_count;
	if (edge_count + n > MAX_EDGES)
		return false;
	edge_count += n;
	t->edge = to;
	for (; n; n--)
	{
		int	x = t->left + (int)*from++;
		*to++ = x < 0 ? 0 : x > (int)row_width ? row_width : (unsigned)x;
	}
	t->left = 0;
	t->clipped = true;
	return true;
}

bool render_rows(long from, long to, unsigned width, RowSink sink)
{
	row_width = fast_width = width;
	for (char i = 0; i < thing_count; i++)
	{
		Thing *	t = &things[i];
		t->next = -1;
		if (!t->clipped && (t->left < 0 || (long)t->left + t->wide > width) && !clip(t))
			t->bottom = t->top;         // rather nothing than what is next in memory
	}
	while (from < to)
	{
		long	next = to;
		fast_white();
		for (char i = 0; i < thing_count; i++)
		{
			Thing *	t = &things[i];
			if (from >= t->bottom)
				continue;
			if (from < t->top)
			{
				if (t->top < next)
					next = t->top;
				continue;
			}
			if (from >= t->next)
			{
				if (t->next == from && t->step)
				{
					// The next row of dots skips no dots, so it needs no division
					t->at += t->step;
					t->rest += t->step_rest;
					if (t->rest >= t->high)
					{
						t->rest -= t->high;
						t->at++;
					}
				}
				else
				{
					unsigned long	n = (unsigned long)(from - t->top) * t->cross;
					t->at = (unsigned)(n / t->high);
					t->rest = n % t->high;
				}
				t->next = t->step ? from + 1 : t->top + (long)(((t->at + 1ul) * t->high + t->cross - 1) / t->cross);
			}
			if (t->next < next)
				next = t->next;
			draw(t);
		}
		if (!sink(FAST_ROW, (unsigned)(next - from)))
			return false;
		from = next;
	}
	return true;
}
