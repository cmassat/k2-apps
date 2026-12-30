#include "ui.h"

#define FONT		0xf0a000ul          // VICKY's copy, put there by init_text()
#define W			40
#define DIALOG_X	2
#define DIALOG_Y	5
#define DIALOG_W	36
#define DIALOG_H	14
#define LINE_X		(DIALOG_X + 2)
#define LINE_W		(DIALOG_W - 4)

static unsigned char	font[128 * 8];
static Event			event;
static bool				waiting;
static unsigned			last_frame;

void ui_init(void)
{
	init_text();
	for (unsigned i = 0; i < sizeof(font); i++)
		font[i] = far_peek(FONT + i);
	init_bitmap();
	init_input();
}

void ui_box(char x, char y, char w, char h, char color)
{
	bitmap_box(x * 8, y * 8, w * 8, h * 8, color);
}

static void letter(char x, char y, char fg, char bg, char c)
{
	unsigned char *			p = K2_PTR(K2_BITMAP + y * 2560ul + x * 8u);
	const unsigned char *	f = font + (c & 127) * 8u;
	for (char i = 8; i; i--)
	{
		unsigned char	bits = *f++;
		if (!bits)
			memset(p, bg, 8), p += 8;
		else
			for (char k = 8; k; k--)
			{
				*p++ = bits & 0x80 ? fg : bg;
				bits <<= 1;
			}
		p += K2_WIDTH - 8;
	}
}

void ui_text(char x, char y, char fg, char bg, const char * text)
{
	for (; *text && x < W; text++)
		letter(x++, y, fg, bg, *text);
}

void ui_field(char x, char y, char w, char fg, char bg, const char * text)
{
	for (; *text && w; text++, w--)
		letter(x++, y, fg, bg, *text);
	if (w)
		ui_box(x, y, w, 1, bg);
}

void ui_help(const char * help)
{
	ui_field(1, 28, 38, DIM, DESK, help);
}

void ui_screen(const char * title, const char * help)
{
	bitmap_clear(DESK);
	ui_box(0, 0, W, 2, BAR);
	bitmap_box(0, 16, K2_WIDTH, 2, PICKED);
	ui_text(1, 1, TEXT, BAR, title);
	ui_text(26, 1, PICKED, BAR, "PRINT HAPPENS");
	ui_help(help);
}

// ---- What the user does. Keys that move repeat when held, and the joystick does the same.

static const struct
{
	char	key, joy, code;
}	moves[] = {
	{K2_KEY_UP, K2_JOY_UP, K2_CH_UP}, {K2_KEY_DOWN, K2_JOY_DOWN, K2_CH_DOWN},
	{K2_KEY_LEFT, K2_JOY_LEFT, K2_CH_LEFT}, {K2_KEY_RIGHT, K2_JOY_RIGHT, K2_CH_RIGHT},
	{K2_KEY_BACKSPACE, 0, K2_CH_BACKSPACE},
	{K2_KEY_COUNT, K2_JOY_BUTTON0, K2_CH_RETURN}, {K2_KEY_COUNT, K2_JOY_BUTTON1, K2_CH_STOP}
};
#define MOVES	(sizeof(moves) / sizeof(moves[0]))

bool ui_pending(void)
{
	static char	held[MOVES], old_joy;
	static bool	pointer;

	if (frame_count() == last_frame)
		return waiting;
	last_frame = frame_count();
	input_update();
	if (!pointer && mouse_found())
	{
		pointer = true;
		mouse_show(true);
	}
	char	joy = 0, again = 0;
	for (char i = 0; i < 2; i++)
	{
		char	j = joy_state(i);
		if ((j & (K2_JOY_UP | K2_JOY_DOWN)) != (K2_JOY_UP | K2_JOY_DOWN))   // no stick does that
			joy |= j;
	}
	for (char i = 0; i < MOVES; i++)
	{
		bool	stick = (joy & moves[i].joy) != 0;
		if (!stick && (moves[i].key == K2_KEY_COUNT || !key_down(moves[i].key)))
			held[i] = 0;
		else if (++held[i] == 24)
		{
			held[i] = 20;
			if (moves[i].key != K2_KEY_COUNT)
				again = moves[i].code;
		}
		if (stick && !(old_joy & moves[i].joy))
			again = moves[i].code;
	}
	old_joy = joy;
	if (waiting)
		return true;
	event.key = key_get();
	if (!event.key)
		event.key = again;
	if (event.key)
		waiting = true;
	else if (mouse_clicked(K2_MOUSE_LEFT))
	{
		event.x = mouse_x() >> 3;
		event.y = mouse_y() >> 3;
		waiting = true;
	}
	else if (mouse_clicked(K2_MOUSE_RIGHT))
	{
		event.key = K2_CH_STOP;
		waiting = true;
	}
	return waiting;
}

const Event * ui_event(void)
{
	while (!ui_pending())
		wait_frame();
	waiting = false;
	return &event;
}

bool ui_clicked(const Event * e, char x, char y, char w, char h)
{
	return !e->key && e->x >= x && e->x < x + w && e->y >= y && e->y < y + h;
}

// ---- Lists.

static char big(char c)
{
	return c >= 'a' && c <= 'z' ? c - 32 : c;
}

unsigned ui_pick_from(const List * l, unsigned marked)
{
	unsigned	first = 0, drawn_first = 0xffff, drawn = 0, shown = 0xffff;
	char		w = l->w - 1;               // the last column has the arrows
	if (marked >= l->count)
		marked = 0;
	ui_box(l->x, l->y, l->w, l->h, PANEL);
	for (;;)
	{
		if (marked < first)
			first = marked;
		if (marked >= first + l->h)
			first = marked - l->h + 1;
		for (char i = 0; i < l->h && first + i < l->count; i++)
		{
			unsigned	n = first + i;
			if (first == drawn_first && n != marked && n != drawn)
				continue;
			bool		on = n == marked;
			ui_field(l->x, l->y + i, w, on ? DARK : TEXT, on ? PICKED : PANEL, l->name(n));
		}
		if (first != drawn_first && l->count > l->h)
		{
			ui_text(l->x + w, l->y, first ? PICKED : PANEL, PANEL, "^");
			ui_text(l->x + w, l->y + l->h - 1, first + l->h < l->count ? PICKED : PANEL, PANEL, "v");
		}
		drawn_first = first;
		drawn = marked;
		if (l->show && shown != marked && !ui_pending())
		{
			l->show(marked);
			if (!ui_pending())
				shown = marked;
		}

		const Event *	e = ui_event();
		char			c = big(e->key);
		if (ui_clicked(e, l->x, l->y, l->w, l->h))
		{
			unsigned	n = first + (e->y - l->y);
			if (e->x == l->x + w && l->count > l->h)
			{
				unsigned	page = l->h - 1;
				if (e->y < l->y + (l->h >> 1))
					marked = marked > page ? marked - page : 0;
				else
					marked = marked + page < l->count ? marked + page : l->count - 1;
			}
			else if (n < l->count)
			{
				if (n == marked)
					return n;
				marked = n;
			}
		}
		else if (c == K2_CH_RETURN)
			return marked;
		else if (c == K2_CH_STOP || ui_clicked(e, 0, 28, W, 2))
			return PICK_BACK;
		else if (c == K2_CH_UP)
			marked = marked ? marked - 1 : l->count - 1;
		else if (c == K2_CH_DOWN)
			marked = marked + 1 < l->count ? marked + 1 : 0;
		else if (c == K2_CH_LEFT)
			marked = marked > l->h ? marked - l->h : 0;
		else if (c == K2_CH_RIGHT)
			marked = marked + l->h < l->count ? marked + l->h : l->count - 1;
		else if (c > ' ' && c < 127)
			for (unsigned i = 1; i <= l->count; i++)        // the next with this first letter
			{
				unsigned	n = (marked + i) % l->count;
				if (big(l->name(n)[0]) == c)
				{
					marked = n;
					break;
				}
			}
	}
}

// ---- Dialogs.

void ui_dialog(const char * title)
{
	int		x = DIALOG_X * 8, y = DIALOG_Y * 8;
	bitmap_box(x + 6, y + 6, DIALOG_W * 8, DIALOG_H * 8, DARK);
	ui_box(DIALOG_X, DIALOG_Y, DIALOG_W, DIALOG_H, PANEL);
	ui_box(DIALOG_X, DIALOG_Y, DIALOG_W, 1, BAR);
	bitmap_frame(x - 1, y - 1, DIALOG_W * 8 + 2, DIALOG_H * 8 + 2, PICKED);
	ui_text(LINE_X, DIALOG_Y, TEXT, BAR, title);
}

void ui_line(char y, const char * text)
{
	ui_field(LINE_X, y, LINE_W, TEXT, PANEL, text);
}

char ui_choose(char y, const char * const * labels, char count)
{
	char	left[6], x = LINE_X, on = 0, drawn = 255;
	for (char i = 0; i < count; i++)
	{
		left[i] = x;
		x += 3 + strlen(labels[i]);
	}
	left[count] = x;
	for (;;)
	{
		if (on != drawn)
			for (char i = 0; i < count; i++)
			{
				char	fg = i == on ? DARK : TEXT, bg = i == on ? PICKED : BUTTON;
				ui_text(left[i], y, fg, bg, " ");
				ui_text(left[i] + 1, y, fg, bg, labels[i]);
				ui_text(left[i + 1] - 2, y, fg, bg, " ");
			}
		drawn = on;
		const Event *	e = ui_event();
		char			c = big(e->key);
		if (c == K2_CH_RETURN)
			return on;
		if (c == K2_CH_STOP)
			return count - 1;
		if (c == K2_CH_LEFT && on)
			on--;
		else if (c == K2_CH_RIGHT && on + 1 < count)
			on++;
		for (char i = 0; i < count; i++)
			if (c == labels[i][0] || ui_clicked(e, left[i], y, left[i + 1] - left[i] - 1, 1))
				return i;
	}
}

static const char * const *	pick_rows;

static const char * pick_name(unsigned n)
{
	return pick_rows[n];
}

char ui_pick(const char * title, const char * const * rows, char count)
{
	static List	l;
	ui_dialog(title);
	ui_line(17, "RETURN: OK   STOP (ESC): CANCEL");
	pick_rows = rows;
	l.x = LINE_X, l.y = 7, l.w = LINE_W, l.h = 9;
	l.count = count;
	l.name = pick_name;
	l.show = 0;
	unsigned	n = ui_pick_from(&l, 0);
	return n == PICK_BACK ? count : (char)n;
}

bool ui_ask(const char * title, const char * what, char * text, char size, bool hidden)
{
	char	n = strlen(text);
	ui_dialog(title);
	ui_line(8, what);
	ui_line(17, "RETURN: OK   STOP (ESC): CANCEL");
	for (;;)
	{
		// The end of the text, if it is too long for the field
		char	from = n >= LINE_W ? n - LINE_W + 1 : 0;
		for (char i = 0; i < LINE_W; i++)
		{
			char	at = from + i;
			letter(LINE_X + i, 10, TEXT, DARK, at < n ? (hidden ? '*' : text[at]) : at == n ? '_' : ' ');
		}
		char	c = ui_event()->key;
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
