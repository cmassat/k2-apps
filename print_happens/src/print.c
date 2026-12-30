#include "print.h"
#include "page.h"
#include "ui.h"

// k2flat prints text and the bitmap. Our pages need its inner parts, which send rows of colour
// runs, so its source is compiled in here once more, under other names. What is used of it:
// start_page(), begin_row(), run(), end_run(), blank(), to_grey(), and the page's size.
#define ipp_find	ph_find
#define ipp_open	ph_open
#define ipp_size	ph_size
#define ipp_color	ph_color
#define ipp_text	ph_text
#define ipp_bitmap	ph_bitmap
#define ipp_page	ph_page
#define ipp_close	ph_close
#define ipp_error	ph_error
#define ipp_status	ph_status
char ipp_find(K2Printer * list, char max);
bool ipp_open(const char * printer, bool color);
void ipp_size(char size);
void ipp_color(char r, char g, char b);
bool ipp_text(const char * text);
bool ipp_bitmap(char size);
bool ipp_page(void);
bool ipp_close(void);
#include "net/k2_ipp.c"
#undef in
#undef out

static const char	inks[8][3] = {
	{255, 255, 255}, {255, 230, 0}, {0, 70, 220}, {0, 165, 40}, {225, 25, 25}, {255, 130, 0}, {140, 20, 185}, {0, 0, 0}
};
static char			mixed[8][3];        // as this printer wants them
static unsigned		paper_w;            // of the part that we draw
static unsigned		next_row;           // the first that send_rows() has not had
static unsigned		pages, page;
static char			percent;
static bool			stopped;
// tests/run.py sets these, to print only one part of a page. The rest is left white.
volatile unsigned	print_from, print_to = 65535u;

static void show_progress(void)
{
	static char	text[33];
	char		now = (char)((height - rows_left) * 100ul / height);
	if (now == percent)
		return;
	percent = now;
	sprintf(text, "PAGE %u OF %u: %u%%", page + 1, pages, now);
	ui_line(12, text);
	bitmap_box(32, 112, (int)(now * 256ul / 100), 6, PICKED);
}

static bool send_rows(const uchar * row, unsigned same)
{
	(void)row;                          // it is fast_row
	unsigned	y = next_row, end = y + same;
	next_row = end;
	if (y < height - rows_left)         // start_page() has sent those already
		y = height - rows_left;
	if (y < print_from)
		y = print_from;
	if (end > print_to)
		end = print_to;
	if (y < end)
		blank(y - (height - rows_left));    // none, but in the tests
	FAST_ROW[paper_w] = 0xfe;           // unlike any colour
	while (y < end && !error)
	{
		char	n = end - y > 128 ? 128 : (char)(end - y);
		begin_row(n);
		for (unsigned x = 0; x < paper_w;)
		{
			unsigned	next = fast_run(x);
			run(mixed[FAST_ROW[x]], next - x);
			x = next;
		}
		if (width > paper_w)
			run(mixed[WHITE], width - paper_w);
		end_run();
		y += n;
	}
	show_progress();
	if (ui_pending() && ui_event()->key == K2_CH_STOP)
		stopped = true;
	return !error && !stopped && next_row < print_to;
}

static bool colored(const Design * d)
{
	char	n = d->type == CARD || d->type == LETTER ? 2 : 1;
	for (char i = 0; i < n; i++)
	{
		const Panel *		p = &d->panel[i];
		const uint16_t *	item = &p->back;
		const uchar *		ink = &p->back_ink;
		for (char k = 0; k < 4; k++)
			if (item[k] != NONE && (ink[k] != BLACK || lib_item(item[k])->planes == 3))
				return true;
	}
	return false;
}

PrintResult print_design(const Design * d, const char * printer)
{
	stopped = false;
	percent = 255;
	page = 0;
	if (!ph_open(printer, colored(d)))      // greys are half as many bytes
		return PRINT_FAILED;
	paper_w = width > MAX_WIDTH ? MAX_WIDTH : width;
	for (char i = 0; i < 8; i++)
	{
		memcpy(mixed[i], inks[i], 3);
		to_grey(mixed[i]);
	}
	pages = page_count(d, paper_w, height);
	ui_line(8, "PRINTING. STOP (ESC) ENDS IT.");

	for (; page < pages && !error && !stopped; page++)
	{
		start_page();
		next_row = 0;
		page_render(d, page, paper_w, height, send_rows);
		if (!stopped)
			blank(rows_left);           // none, but in the tests
		in_page = false;
	}
	if (stopped)
	{
		in_job = false;
		tcp_close();
		tcp_buffer(0, 0);
		return PRINT_STOPPED;
	}
	ui_line(8, "WAITING FOR THE PRINTER...");
	return ph_close() ? PRINT_DONE : PRINT_FAILED;
}

char print_error(void)
{
	return error;
}

unsigned print_status(void)
{
	return status;
}
