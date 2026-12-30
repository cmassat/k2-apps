#include "page.h"

#define SIDE	75                      // printers cannot reach the very edge
#define TOP		150

static View	v;

// The largest scale at which w x h units fit into so many dots
static unsigned fit(int w, int h, unsigned room_w, unsigned room_h)
{
	unsigned	a = (unsigned)((unsigned long)room_w * 256 / w);
	unsigned	b = (unsigned)((unsigned long)room_h * 256 / h);
	return a < b ? a : b;
}

// Centre the view in this part of the paper.
static void centre(unsigned x, unsigned y, unsigned w, unsigned h)
{
	long	vw = (long)(v.turn & 1 ? v.h : v.w) * v.scale >> 8;
	long	vh = (long)(v.turn & 1 ? v.w : v.h) * v.scale >> 8;
	v.x = x + ((long)w - vw) / 2;
	v.y = y + ((long)h - vh) / 2;
}

unsigned page_count(const Design * d, unsigned w, unsigned h)
{
	if (d->type != BANNER)
		return 1;
	int		length, high;
	design_measure(d, 0, &length, &high);
	unsigned	rows = h - 2 * TOP;
	long		all = (long)length * fit(1, high, 60000u, w - 2 * SIDE) >> 8;
	return (unsigned)((all + rows - 1) / rows);
}

// A card is folded twice. Unfolded, the front is at the bottom right and the inside at the top
// left, upside down. For a card on its side, that is so when the paper lies on its side.
static bool render_card(const Design * d, unsigned w, unsigned h, RowSink sink)
{
	unsigned	half_w = w / 2, half_h = h / 2;
	uchar		wide = d->wide;

	design_measure(d, 0, &v.w, &v.h);
	v.scale = wide ? fit(v.w, v.h, half_h - 2 * TOP, half_w - 2 * SIDE) : fit(v.w, v.h, half_w - 2 * SIDE, half_h - 2 * TOP);
	v.turn = wide ? 3 : 2;
	centre(wide ? half_w : 0, 0, half_w, half_h);
	render_begin(&v);
	design_draw(d, 1);
	if (!render_rows(0, half_h, w, sink))
		return false;

	v.turn = wide ? 1 : 0;
	centre(wide ? 0 : half_w, half_h, half_w, half_h);
	render_begin(&v);
	design_draw(d, 0);
	// The back
	v.turn = wide ? 3 : 0;
	v.w = 280;
	v.h = 24;
	v.scale = 640;
	centre(wide ? half_w : 0, half_h, half_w, half_h);
	if (wide)
		v.x = w - TOP - 60;
	else
		v.y = h - TOP - 60;
	render_view(&v);
	design_draw_credit();
	return render_rows(half_h, h, w, sink);
}

static bool blank_rows(unsigned rows, unsigned w, RowSink sink)
{
	fast_width = w;
	fast_white();
	return sink(FAST_ROW, rows);
}

bool page_render(const Design * d, unsigned n, unsigned w, unsigned h, RowSink sink)
{
	if (d->type == CARD)
		return render_card(d, w, h, sink);
	design_measure(d, 0, &v.w, &v.h);
	if (d->type == BANNER)
	{
		// Along the paper, page after page. White above and below keeps clear of the edges.
		unsigned	rows = h - 2 * TOP;
		v.turn = 1;
		v.scale = fit(1, v.h, 60000u, w - 2 * SIDE);
		centre(0, 0, w, h);
		v.y = TOP - (long)n * rows;
		render_begin(&v);
		design_draw(d, 0);
		return blank_rows(TOP, w, sink) && render_rows(TOP, h - TOP, w, sink) && blank_rows(TOP, w, sink);
	}
	v.turn = d->type == SIGN && d->wide;
	v.scale = v.turn ? fit(v.h, v.w, w - 2 * SIDE, h - 2 * TOP) : fit(v.w, v.h, w - 2 * SIDE, h - 2 * TOP);
	centre(0, 0, w, h);
	render_begin(&v);
	design_draw(d, 0);
	return render_rows(0, h, w, sink);
}
