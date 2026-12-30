#include "ui.h"

#define FONT		0xf0a000ul      // VICKY's copy, put there by init_text()
#define PANEL		UI_COLORS
#define INK			(UI_COLORS + 1)
#define BUTTON		(UI_COLORS + 2)
#define FIELD		(UI_COLORS + 3)

#define DIALOG_X	2
#define DIALOG_Y	5
#define DIALOG_W	36
#define DIALOG_H	16
#define LINE_X		(DIALOG_X + 2)
#define LINE_W		(DIALOG_W - 4)

static far_t	cells;

// Direct, because tilemap_put() is slow for a whole panel.
static unsigned * cell_at(char x, char y)
{
	return (unsigned *)(cells + 2 * (UI_W * (unsigned)y + x));
}

static bool make_font(char set, char paper, char ink)
{
	static char	tile[64];
	far_t	at = gfx_alloc(128 * 64);
	if (!at)
		return false;
	for (char c = 0; c < 128; c++)
	{
		char *	p = tile;
		for (char y = 0; y < 8; y++)
		{
			char	bits = far_peek(FONT + 8 * (unsigned)c + y);
			for (char x = 0; x < 8; x++)
			{
				*p++ = bits & 0x80 ? ink : paper;
				bits <<= 1;
			}
		}
		far_write(at + 64 * (unsigned)c, tile, 64);
	}
	tile_set(set, at);
	return true;
}

bool ui_init(void)
{
	set_palette(PANEL, 40, 44, 60);
	set_palette(INK, 236, 236, 236);
	set_palette(BUTTON, 60, 96, 190);
	set_palette(FIELD, 16, 16, 24);

	far_t	solid = gfx_alloc((TILE_PANEL + 1) * 64);
	far_t	block = gfx_alloc(2 * UI_W * UI_H_CELLS + 2);
	if (!solid || !block || !make_font(UI_PLAIN, PANEL, INK) ||
		!make_font(UI_BUTTON, BUTTON, INK) || !make_font(UI_FIELD, FIELD, INK))
		return false;
	for (char i = 0; i <= TILE_PANEL; i++)      // tile and palette number are the same
		far_fill(solid + 64 * (unsigned)i, i, 64);
	tile_set(UI_SOLID, solid);
	far_fill(block, 0, 2);                      // hardware reads two bytes before the map
	cells = block + 2;
	tilemap_show(0, cells, UI_W, UI_H_CELLS);
	tilemap_hide(0);
	ui_box(0, 0, UI_W, UI_H_CELLS, TILE_NONE);
	return true;
}

void ui_show(bool on)
{
	if (on)
		tilemap_show(0, cells, UI_W, UI_H_CELLS);
	else
		tilemap_hide(0);
}

void ui_box(char x, char y, char w, char h, char tile)
{
	for (; h; h--, y++)
	{
		unsigned *	p = cell_at(x, y);
		for (char i = w; i; i--)
			*p++ = UI_SOLID * 256u + tile;
	}
}

void ui_text(char x, char y, UiStyle style, const char * text)
{
	unsigned *	p = cell_at(x, y);
	for (; *text && x < UI_W; text++, x++)
		*p++ = style * 256u + (*text & 127);
}

void ui_frame(void)
{
	wait_frame();
	input_update();
}

bool ui_over(char x, char y, char w, char h)
{
	char	mx = mouse_x() >> 3, my = mouse_y() >> 3;
	return mx >= x && mx < x + w && my >= y && my < y + h;
}

void ui_dialog(const char * title)
{
	ui_box(DIALOG_X, DIALOG_Y, DIALOG_W, DIALOG_H, TILE_PANEL);
	for (char x = 0; x < DIALOG_W; x++)
		ui_text(DIALOG_X + x, DIALOG_Y, UI_BUTTON, " ");
	ui_text(LINE_X, DIALOG_Y, UI_BUTTON, title);
	ui_show(true);
}

void ui_line(char y, const char * text)
{
	char	n = 0;
	for (; text[n] && n < LINE_W; n++)
		*cell_at(LINE_X + n, y) = UI_PLAIN * 256u + (text[n] & 127);
	ui_box(LINE_X + n, y, LINE_W - n, 1, TILE_PANEL);
}

char ui_choose(char y, const char * const * labels, char count)
{
	char	left[6], x = LINE_X;
	for (char i = 0; i < count; i++)
	{
		left[i] = x;
		ui_text(x, y, UI_BUTTON, " ");
		ui_text(x + 1, y, UI_BUTTON, labels[i]);
		x += 1 + strlen(labels[i]);
		ui_text(x, y, UI_BUTTON, " ");
		x += 2;
	}
	left[count] = x;
	for (;;)
	{
		ui_frame();
		char	c = key_get();
		if (c == K2_CH_RETURN)
			return 0;
		if (c == K2_CH_STOP)
			return count - 1;
		for (char i = 0; i < count; i++)
			if ((c >= 'A' && (c & 0xdf) == labels[i][0]) ||
				(mouse_clicked(K2_MOUSE_LEFT) && ui_over(left[i], y, left[i + 1] - left[i] - 1, 1)))
				return i;
	}
}

char ui_pick(const char * title, const char * const * rows, char count)
{
	static const char	cancel[] = " CANCEL ";
	ui_dialog(title);
	for (char i = 0; i < count; i++)
	{
		static char	row[LINE_W + 1];
		char		n = 3;
		row[0] = '1' + i;
		row[1] = row[2] = ' ';
		for (const char * p = rows[i]; *p && n < LINE_W; p++)
			row[n++] = *p;
		while (n < LINE_W)
			row[n++] = ' ';
		row[n] = 0;
		ui_text(LINE_X, 8 + i, UI_FIELD, row);
	}
	ui_text(LINE_X, 17, UI_BUTTON, cancel);
	for (;;)
	{
		ui_frame();
		char	c = key_get();
		bool	click = mouse_clicked(K2_MOUSE_LEFT);
		if (c == K2_CH_STOP || (click && ui_over(LINE_X, 17, sizeof(cancel) - 1, 1)))
			return count;
		for (char i = 0; i < count; i++)
			if (c == '1' + i || (click && ui_over(LINE_X, 8 + i, LINE_W, 1)))
				return i;
	}
}

bool ui_ask(const char * title, const char * what, char * text, char size, bool hidden)
{
	char	n = strlen(text);
	ui_dialog(title);
	ui_line(8, what);
	ui_line(14, "RETURN: OK    STOP (ESC): CANCEL");
	for (;;)
	{
		// The end of the text, if it is too long for the field
		char	from = n >= LINE_W ? n - LINE_W + 1 : 0;
		for (char i = 0; i < LINE_W; i++)
		{
			char	at = from + i;
			char	c = at < n ? (hidden ? '*' : text[at]) : at == n ? '_' : ' ';
			*cell_at(LINE_X + i, 10) = UI_FIELD * 256u + (c & 127);
		}
		char	c;
		do
		{
			ui_frame();
			c = key_get();
		}
		while (!c);
		if (c == K2_CH_RETURN || c == K2_CH_STOP)
		{
			text[n] = 0;
			return c == K2_CH_RETURN;
		}
		if ((c == K2_CH_BACKSPACE || c == K2_CH_DELETE) && n)
			n--;
		else if (c >= ' ' && c < 127 && n < size - 1)
			text[n++] = c;
	}
}

void ui_message(const char * title, const char * line1, const char * line2)
{
	static const char * const	ok[] = {"OK"};
	ui_dialog(title);
	ui_line(9, line1);
	ui_line(11, line2);
	ui_choose(17, ok, 1);
}
