#include "preview.h"
#include "ui.h"

// 3 x 3 dots of the page become one pixel. Each has red, green and blue from 0 to 3, and the
// sums of nine, up to 27 each, fit together in one word.
static unsigned char *	out;
static int				wide;
static char				filled;                 // rows of dots in sums
bool					preview_complete;

static bool sink(const uchar * row, unsigned same)
{
	(void)row;                                  // it is fast_row
	while (same)
	{
		for (; same && filled < 3; same--, filled++)
			fast_sum();
		if (filled < 3)
			break;
		fast_out = (far_t)out;
		fast_put();
		filled = 0;
		out += K2_WIDTH;
		for (; same >= 3; same -= 3)            // the same again
		{
			far_copy((far_t)out, (far_t)out - K2_WIDTH, wide);
			out += K2_WIDTH;
		}
		if (ui_pending())
			return false;
	}
	return true;
}

bool preview(const Design * d, char which, int x, int y, int w, int h, char around)
{
	static View	v;

	if (!fast_greys[27])
		for (char i = 0; i < 28; i++)
		{
			char	n = (i * 5 + 13) / 27;
			fast_blues[i] = n;
			fast_greens[i] = 6 * n;
			fast_reds[i] = 16 + 36 * n;
			fast_greys[i] = !i ? K2_RGB(0, 0, 0) : i == 27 ? K2_RGB(5, 5, 5) : 232 + (i * 23) / 27;
		}
	design_measure(d, which, &v.w, &v.h);
	unsigned long	a = (w - 4) * 768ul / v.w, b = (h - 4) * 768ul / v.h;
	v.scale = (unsigned)(a < b ? a : b);
	v.turn = 0;
	v.x = v.y = 0;
	wide = (int)(((long)v.w * v.scale >> 8) / 3);
	int		high = (int)(((long)v.h * v.scale >> 8) / 3);
	int		left = x + (w - 3 - wide) / 2, top = y + (h - 3 - high) / 2;

	// The paper and its shadow. What is around it was there before, if nothing changed size.
	bitmap_box(x, y, w, top - y, around);
	bitmap_box(x, top + high, w, y + h - top - high, around);
	bitmap_box(x, top, left - x, high, around);
	bitmap_box(left + wide, top, x + w - left - wide, high, around);
	bitmap_box(left + 3, top + high, wide, 3, DARK);
	bitmap_box(left + wide, top + 3, 3, high, DARK);

	render_begin(&v);
	preview_complete = design_draw(d, which);
	if (ui_pending())
		return false;
	out = K2_PTR(K2_BITMAP + (unsigned long)(unsigned)top * K2_WIDTH + (unsigned)left);
	filled = 0;
	fast_wide = wide;
	for (int i = 0; i < wide; i++)
		fast_sums[i] = 0;
	return render_rows(0, 3l * high, 3 * wide, sink);
}
