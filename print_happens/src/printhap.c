// Print Happens: signs, greeting cards, letterheads and banners, after the Print Shop of 1985.
#include "design.h"
#include "files.h"
#include "net.h"
#include "preview.h"
#include "ready.h"
#include "ui.h"

static Design	d;                      // what the user is making
static char		part;                   // the panel of it that is on the screen
static bool		changed;                // since it was saved
static bool		drawn;                  // the preview is up to date and complete
static char		file[FILE_NAME];        // its name, if it has one

static const char * const	type_names[TYPES] = {"SIGN", "GREETING CARD", "LETTERHEAD", "BANNER"};
#define HELP_LIST	"ARROWS, LETTERS, RETURN. STOP: BACK"

// ---- The screen: a list at the left and the design at the right. A banner is below it.

#define LIST_X		1
#define LIST_Y		4
#define LIST_W		17

static char list_h(void)
{
	return d.type == BANNER ? 15 : 23;
}

static void show_design(void)
{
	drawn = d.type == BANNER ? preview(&d, part, 8, 164, 304, 56, DESK) : preview(&d, part, 152, 26, 160, 194, DESK);
	if (drawn && !preview_complete)
		ui_help("NOT ENOUGH MEMORY FOR ALL PICTURES");
}

static void screen(const char * what, const char * help)
{
	static char	title[26];
	const char *	which = d.type == CARD ? (part ? " INSIDE" : " FRONT") : d.type == LETTER ? (part ? " BOTTOM" : " TOP") : "";
	sprintf(title, "%s%s", d.type == CARD ? "CARD" : type_names[d.type], which);
	ui_screen(title, help);
	ui_field(LIST_X, 3, LIST_W, DIM, DESK, what);
	drawn = false;
}

// ---- Choosing one of the library's items for the design. Every one marked is tried at once.

#define MAX_ITEMS	160
static unsigned		items[MAX_ITEMS];       // NONE: no picture
static unsigned		item_count;
static uint16_t *	target;

static const char * item_name(unsigned n)
{
	return items[n] == NONE ? "NONE" : lib_item(items[n])->name;
}

static void try_item(unsigned n)
{
	*target = items[n];
	show_design();
}

static void add_items(Kind kind, char group)
{
	item_count += lib_list(kind, group, items + item_count, MAX_ITEMS - item_count);
}

static List * side_list(unsigned count, const char * (* name)(unsigned), void (* show)(unsigned))
{
	static List	l;
	l.x = LIST_X, l.y = LIST_Y, l.w = LIST_W, l.h = list_h();
	l.count = count;
	l.name = name;
	l.show = show;
	return &l;
}

static bool pick_item(const char * what, uint16_t * to)
{
	uint16_t	old = *to;
	unsigned	marked = 0;
	for (unsigned i = 0; i < item_count; i++)
		if (items[i] == old)
			marked = i;
	target = to;
	screen(what, HELP_LIST);
	unsigned	n = ui_pick_from(side_list(item_count, item_name, try_item), marked);
	*to = n == PICK_BACK ? old : items[n];
	if (*to != old)
		changed = true;
	return n != PICK_BACK;
}

// The same for a choice of words, which is a byte in the design.
static const char * const *	words;
static uchar *				value;

static const char * word_name(unsigned n)
{
	return words[n];
}

static void try_word(unsigned n)
{
	*value = (uchar)n;
	show_design();
}

static bool pick_word(const char * what, const char * const * names, char count, uchar * to)
{
	uchar	old = *to;
	words = names;
	value = to;
	screen(what, HELP_LIST);
	unsigned	n = ui_pick_from(side_list(count, word_name, try_word), old);
	*to = n == PICK_BACK ? old : (uchar)n;
	if (*to != old)
		changed = true;
	return n != PICK_BACK;
}

// ---- The parts of a design.

static bool pick_shape(void)
{
	static const char * const	shapes[] = {"TALL", "WIDE"};
	uchar						old = d.wide;
	bool						ok = pick_word("SHAPE", shapes, 2, &d.wide);
	if (d.wide != old)
		for (char i = 0; i < 2; i++)            // full pictures are made for one shape only
			if (d.panel[i].back != NONE && lib_item(d.panel[i].back)->kind != PATTERN)
				d.panel[i].back = NONE;
	return ok;
}

static bool pick_back(void)
{
	items[0] = NONE;
	item_count = 1;
	if (d.type == LETTER && !part)
		add_items(LETTERHEAD, 0);
	else if (d.type == SIGN || d.type == CARD)
		add_items(d.wide ? WIDE : TALL, 0);
	add_items(PATTERN, 0);
	return pick_item("BACKGROUND", &d.panel[part].back);
}

static bool pick_frame(void)
{
	items[0] = NONE;
	item_count = 1;
	if (d.type == SIGN || d.type == CARD)
		add_items(FRAME, 0);
	add_items(THIN, 0);
	return pick_item("BORDER", &d.panel[part].frame);
}

static bool pick_graphic(void)
{
	static const char * const	sets[] = {"NONE", "COLOR", "BLACK AND WHITE", "CLASSIC", "C64 EXTRAS"};
	uint16_t *	to = &d.panel[part].graphic;
	unsigned	marked = *to == NONE ? 2 : lib_item(*to)->group + 1;
	for (;;)
	{
		words = sets;
		screen("GRAPHIC", HELP_LIST);
		show_design();
		marked = ui_pick_from(side_list(GRAPHIC_SETS + 1, word_name, 0), marked);
		if (marked == PICK_BACK)
			return false;
		if (!marked)
		{
			if (*to != NONE)
				changed = true;
			*to = NONE;
			return true;
		}
		item_count = 0;
		add_items(GRAPHIC, marked - 1);
		if (pick_item(sets[marked], to))
			return true;
	}
}

static bool pick_size(void)
{
	static const char * const	sizes[] = {"SMALL", "MEDIUM", "LARGE", "HUGE"};
	return pick_word("GRAPHIC SIZE", sizes, SIZES, &d.panel[part].size);
}

static bool pick_layout(void)
{
	static const char * const	layouts[] = {
		"CENTER", "TOP", "BOTTOM", "LEFT", "RIGHT", "BOTH SIDES", "FOUR CORNERS",
		"ROW AT TOP", "ROW AT BOTTOM", "TWO ROWS", "ALL OVER", "STAGGERED"
	};
	static const char * const	ends[] = {"START", "END", "BOTH ENDS"};
	static uchar				end;
	uchar *						to = &d.panel[part].layout;
	if (d.type != BANNER)
		return pick_word("GRAPHIC PLACE", layouts, LAYOUTS, to);

	// Three of them make sense, and their numbers follow each other
	end = *to >= LAY_LEFT && *to <= LAY_SIDES ? *to - LAY_LEFT : 2;
	screen("GRAPHIC PLACE", HELP_LIST);
	show_design();
	words = ends;
	unsigned	n = ui_pick_from(side_list(3, word_name, 0), end);
	if (n == PICK_BACK)
		return false;
	if (*to != LAY_LEFT + n)
		changed = true;
	*to = LAY_LEFT + (uchar)n;
	return true;
}

static bool pick_font(void)
{
	static Line		old[LINES];
	Panel *			p = &d.panel[part];
	bool			empty = true;
	for (char i = 0; i < LINES; i++)
		if (p->line[i].text[0])
			empty = false;
	if (empty)
	{
		// Something to see the font with
		memcpy(old, p->line, sizeof(old));
		strcpy(p->line[0].text, d.type == BANNER ? "ABCabc123" : "ABCDEFG");
		if (d.type != BANNER)
		{
			strcpy(p->line[1].text, "abcdefg");
			strcpy(p->line[2].text, "12345!?");
		}
	}
	item_count = 0;
	add_items(FONT, 0);
	bool	ok = pick_item("FONT", &p->font);
	if (empty)
		memcpy(p->line, old, sizeof(old));
	return ok;
}

static bool pick_place(void)
{
	static const char * const	places[] = {"MIDDLE", "TOP", "BOTTOM", "SPREAD OUT"};
	return pick_word("TEXT PLACE", places, PLACES, &d.panel[part].place);
}

static bool pick_colors(void)
{
	static const char * const	inks[] = {"WHITE", "YELLOW", "BLUE", "GREEN", "RED", "ORANGE", "VIOLET", "BLACK"};
	static const char * const	parts[] = {"BACKGROUND", "BORDER", "GRAPHIC", "TEXT"};
	unsigned	marked = 3;
	for (;;)
	{
		words = parts;
		screen("COLOR OF WHAT?", HELP_LIST);
		show_design();
		marked = ui_pick_from(side_list(4, word_name, 0), marked);
		if (marked == PICK_BACK)
			return true;
		pick_word(parts[marked], inks, 8, &d.panel[part].back_ink + marked);
	}
}

// ---- The text.

#define TEXT_X		3
#define TEXT_W		35

static const char * const	size_names[TEXT_SIZES] = {"TINY  ", "SMALL ", "MEDIUM", "LARGE ", "HUGE  ", "GIANT ", "FILL  "};
static const char * const	style_names[STYLES] = {"SOLID   ", "OUTLINE ", "SHADOW  ", "3-D     ", "REVERSED"};
static const char * const	align_names[ALIGNS] = {"MIDDLE", "LEFT  ", "RIGHT "};

static void draw_line(char i, bool on)
{
	const Line *	l = &d.panel[part].line[i];
	char			y = 4 + 3 * i, n = strlen(l->text);
	char			from = on && n >= TEXT_W ? n - TEXT_W + 1 : 0;
	static char		number[2];
	number[0] = '1' + i;
	ui_text(1, y, on ? PICKED : DIM, DESK, number);
	ui_field(TEXT_X, y, TEXT_W, on ? DARK : TEXT, on ? TEXT : PANEL, l->text + from);
	if (on)
		ui_text(TEXT_X + n - from, y, TEXT, BAR, " ");      // the cursor
	char	fg = on ? PICKED : BUTTON;
	ui_text(TEXT_X, y + 1, fg, DESK, "SIZE");
	ui_text(TEXT_X + 5, y + 1, on ? TEXT : DIM, DESK, size_names[l->size]);
	ui_text(TEXT_X + 12, y + 1, fg, DESK, "STYLE");
	ui_text(TEXT_X + 18, y + 1, on ? TEXT : DIM, DESK, style_names[l->style]);
	ui_text(TEXT_X + 27, y + 1, fg, DESK, "AT");
	ui_text(TEXT_X + 30, y + 1, on ? TEXT : DIM, DESK, align_names[l->align]);
}

static void step_value(uchar * v, char count)
{
	*v = *v + 1 < count ? *v + 1 : 0;
	changed = true;
}

static bool edit_text(void)
{
	char	lines = d.type == BANNER ? 2 : d.type == LETTER ? 3 : LINES, on = 0, old = 0;
	Line *	l = d.panel[part].line;

	screen("MESSAGE", "F1 SIZE  F3 STYLE  F5 PLACE  F7 DONE");
	for (char i = 0; i < lines; i++)
		draw_line(i, !i);
	for (;;)
	{
		const Event *	e = ui_event();
		char			c = e->key;
		Line *			at = &l[on];
		char			n = strlen(at->text);
		if (!c)
		{
			for (char i = 0; i < lines; i++)
			{
				char	y = 4 + 3 * i;
				if (!ui_clicked(e, 0, y, 40, 2))
					continue;
				on = i;
				if (e->y == y)
					continue;
				if (e->x < TEXT_X + 12)
					c = K2_CH_F1;
				else
					c = e->x < TEXT_X + 27 ? K2_CH_F3 : K2_CH_F5;
			}
			if (ui_clicked(e, 0, 28, 40, 2))
				c = e->x < 9 ? K2_CH_F1 : e->x < 19 ? K2_CH_F3 : e->x < 29 ? K2_CH_F5 : K2_CH_F7;
			at = &l[on];
			n = strlen(at->text);
		}
		if (c == K2_CH_F7 || c == K2_CH_STOP)
			return c == K2_CH_F7;
		if (c == K2_CH_F1)
			step_value(&at->size, TEXT_SIZES);
		else if (c == K2_CH_F3)
			step_value(&at->style, STYLES);
		else if (c == K2_CH_F5)
			step_value(&at->align, ALIGNS);
		else if (c == K2_CH_UP)
			on = on ? on - 1 : lines - 1;
		else if (c == K2_CH_DOWN || c == K2_CH_RETURN || c == K2_CH_TAB)
			on = on + 1 < lines ? on + 1 : 0;
		else if ((c == K2_CH_BACKSPACE || c == K2_CH_DELETE) && n)
		{
			at->text[n - 1] = 0;
			changed = true;
		}
		else if (c >= ' ' && c < 127 && n < LINE_TEXT - 1)
		{
			at->text[n] = c;
			at->text[n + 1] = 0;
			changed = true;
		}
		if (on != old)
			draw_line(old, false);
		draw_line(on, true);
		old = on;
	}
}

// ---- A new design, step by step.

static bool (* const	steps[])(void) = {pick_shape, pick_back, pick_frame, pick_graphic, pick_size, pick_layout, pick_font, edit_text};
#define STEPS	((int)(sizeof(steps) / sizeof(steps[0])))

static bool step_fits(int i)
{
	if (steps[i] == pick_shape)
		return (d.type == SIGN || d.type == CARD) && !part;
	if (steps[i] == pick_size || steps[i] == pick_layout)
		return d.panel[part].graphic != NONE;
	return true;
}

enum { OTHER_HALF, FINISH, GO_BACK };

static char half_done(void)
{
	static const char * const	card[] = {"INSIDE", "FINISH", "GO BACK"}, * const letter[] = {"BOTTOM", "FINISH", "GO BACK"};
	bool						is_card = d.type == CARD;
	ui_dialog(is_card ? "THE FRONT IS DONE" : "THE TOP IS DONE");
	ui_line(8, is_card ? "DESIGN THE INSIDE NOW," : "DESIGN THE BOTTOM NOW,");
	ui_line(9, "OR FINISH AND LEAVE IT EMPTY?");
	ui_line(11, "YOU CAN STILL CHANGE IT LATER.");
	return ui_choose(17, is_card ? card : letter, 3);
}

static bool make_new(void)                  // false: the user went back out of it
{
	int			i = 0;                  // not signed char: Calypsi 5.19 compares the wrong byte of it
	bool		back = false;
	part = 0;
	for (;;)
	{
		if (step_fits(i))
			back = !steps[i]();
		i += back ? -1 : 1;
		if (i < 0)
		{
			if (!part)
				return false;
			part = 0;
			i = STEPS - 1;
		}
		else if (i == STEPS)
		{
			if (part || (d.type != CARD && d.type != LETTER))
				return true;
			char	next = half_done();
			if (next == FINISH)
				return true;
			if (next == GO_BACK)
				i = STEPS - 1;
			else
			{
				part = 1;
				i = 0;
			}
		}
	}
}

// ---- The finished design: change any part, save, print.

static void save(void)
{
	static char	name[FILE_NAME];
	strcpy(name, file);
	for (;;)
	{
		if (!ui_ask("SAVE", "A NAME, UP TO 8 LETTERS:", name, sizeof(name), false))
			return;
		char	good = 0;
		for (char * p = name; *p; p++)
		{
			if (*p >= 'a' && *p <= 'z')
				*p -= 32;
			if ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_')
				good++;
		}
		if (good && good == strlen(name))
			break;
		ui_message("SAVE", "ONLY LETTERS AND DIGITS, PLEASE", "");
	}
	if (strcmp(name, file))
	{
		unsigned	n = files_list();
		while (n && strcmp(files_name(n - 1), name))
			n--;
		if (n)
		{
			static const char * const	answers[] = {"REPLACE", "CANCEL"};
			ui_dialog("SAVE");
			ui_line(9, "THERE IS ONE WITH THIS NAME.");
			if (ui_choose(17, answers, 2))
				return;
		}
	}
	if (files_save(name, &d))
	{
		strcpy(file, name);
		changed = false;
		ui_message("SAVE", "SAVED ON THE SD CARD AS", name);
	}
	else
	{
		static char	text[33];
		sprintf(text, "SD CARD ERROR %u", file_error());
		ui_message("SAVE", "NOT SAVED", text);
	}
}

static bool leave(void)
{
	static const char * const	answers[] = {"SAVE", "LEAVE", "CANCEL"};
	if (!changed)
		return true;
	ui_dialog("MAIN MENU");
	ui_line(9, "THIS DESIGN IS NOT SAVED.");
	char	n = ui_choose(17, answers, 3);
	if (n == 0)
		save();
	return n == 1 || !changed;
}

typedef struct Part
{
	const char *	name;
	bool			(* change)(void);
} Part;

static void show_once(unsigned n)
{
	(void)n;
	if (!drawn)
		show_design();
}

static const Part *	hub[16];

static const char * hub_name(unsigned n)
{
	return hub[n]->name;
}

static void finish_design(void)
{
	static const Part	print = {"PRINT", 0}, keep = {"SAVE", 0}, other[4] = {
		{"SEE THE INSIDE", 0}, {"SEE THE FRONT", 0}, {"EDIT THE BOTTOM", 0}, {"EDIT THE TOP", 0}
	}, menu = {"MAIN MENU", 0};
	static const Part	parts[] = {
		{"MESSAGE", edit_text}, {"FONT", pick_font}, {"TEXT PLACE", pick_place}, {"COLORS", pick_colors},
		{"GRAPHIC", pick_graphic}, {"GRAPHIC SIZE", pick_size}, {"GRAPHIC PLACE", pick_layout},
		{"BORDER", pick_frame}, {"BACKGROUND", pick_back}, {"SHAPE", pick_shape}
	};
	unsigned			marked = 0;

	part = 0;
	for (;;)
	{
		char	n = 0;
		hub[n++] = &print;
		if (d.type == CARD || d.type == LETTER)
			hub[n++] = &other[(d.type == LETTER ? 2 : 0) + part];
		for (char i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
		{
			if (parts[i].change == pick_shape && d.type != SIGN && d.type != CARD)
				continue;
			if (parts[i].change == pick_place && d.type == BANNER)
				continue;
			if ((parts[i].change == pick_size || parts[i].change == pick_layout) && d.panel[part].graphic == NONE)
				continue;
			hub[n++] = &parts[i];
		}
		hub[n++] = &keep;
		hub[n++] = &menu;

		screen("YOUR DESIGN", HELP_LIST);
		unsigned	choice = ui_pick_from(side_list(n, hub_name, show_once), marked);
		if (choice == PICK_BACK)
			choice = n - 1;
		marked = choice;
		const Part *	p = hub[choice];
		if (p->change)
			p->change();
		else if (p == &print)
			net_print(&d);
		else if (p == &keep)
			save();
		else if (p == &menu)
		{
			if (leave())
				return;
		}
		else
			part ^= 1;
	}
}

// ---- Starting one.

static const char * ready_or_own(unsigned n)
{
	return n ? ready_name((Type)d.type, n - 1) : "DESIGN YOUR OWN";
}

static void try_ready(unsigned n)
{
	Type	type = (Type)d.type;
	if (n)
		ready_make(type, n - 1, &d);
	else
		design_new(&d, type);
	show_design();
}

static void start(Type type)
{
	unsigned	n = 0;
	for (;;)
	{
		design_new(&d, type);
		part = 0;
		file[0] = 0;
		screen("NEW OR READY-MADE", HELP_LIST);
		n = ui_pick_from(side_list(ready_count(type) + 1, ready_or_own, try_ready), n);
		if (n == PICK_BACK)
			return;
		if (n)
			ready_make(type, n - 1, &d);
		else
			design_new(&d, type);
		changed = false;
		if (n || make_new())
			break;
	}
	finish_design();
}

static const char * saved_name(unsigned n)
{
	return files_name(n);
}

static void try_saved(unsigned n)
{
	ui_box(19, 3, 21, 25, DESK);
	if (files_load(files_name(n), &d) <= LOAD_OK)
		preview(&d, 0, 152, 26, 160, 194, DESK);
	else
		ui_text(20, 12, TEXT, DESK, "NOT READABLE");
}

static void open_saved(void)
{
	static const char * const	choices[] = {"OPEN", "DELETE", "CANCEL"};
	unsigned	n = 0;
	for (;;)
	{
		unsigned	count = files_list();
		part = 0;
		d.type = SIGN;                      // for the size of the list
		ui_screen("SAVED DESIGNS", HELP_LIST);
		if (!count)
		{
			ui_message("SAVED DESIGNS", "THERE ARE NONE YET", "");
			return;
		}
		n = ui_pick_from(side_list(count, saved_name, try_saved), n);
		if (n == PICK_BACK)
			return;
		ui_dialog("SAVED DESIGNS");
		ui_line(9, files_name(n));
		char	choice = ui_choose(17, choices, 3);
		if (choice == 1 && !files_delete(files_name(n)))
			ui_message("DELETE", "IT COULD NOT BE DELETED", "");
		if (choice)
			continue;
		LoadResult	result = files_load(files_name(n), &d);
		if (result == LOAD_OK || result == LOAD_PART)
		{
			if (result == LOAD_PART)
				ui_message("OPEN", "PRINTHAP.LIB HAS NOT GOT", "ALL OF ITS PICTURES");
			strcpy(file, files_name(n));
			changed = false;
			finish_design();
			return;
		}
		ui_message("OPEN", "IT COULD NOT BE READ", "");
	}
}

// ---- The main menu.

enum { SAVED = TYPES, PRINTER_MENU, WIFI_MENU, QUIT, CHOICES };

static const char * menu_name(unsigned n)
{
	static const char * const	others[] = {"SAVED DESIGNS", "PRINTER", "WI-FI", "QUIT"};
	return n < TYPES ? type_names[n] : others[n - TYPES];
}

static bool	logo_drawn;

static void show_menu(unsigned n)
{
	if (!logo_drawn)
	{
		ready_script(&d, ready_logo);
		logo_drawn = preview(&d, 0, 8, 22, 304, 58, DESK);
		if (!logo_drawn)
			return;
	}
	if (n < TYPES)
	{
		ready_make((Type)n, n == CARD ? 1 : 0, &d);
		preview(&d, 0, 152, 82, 160, 138, DESK);
		return;
	}
	ui_box(19, 11, 21, 17, DESK);
	if (n == PRINTER_MENU)
	{
		ui_text(20, 14, DIM, DESK, "YOUR PRINTER:");
		ui_field(20, 16, 19, TEXT, DESK, net_printer_name());
	}
}

static void failed(LibError why)
{
	static const char * const	reasons[] = {"", "THE SD CARD CANNOT BE READ", LIBRARY " IS NOT ON THE CARD",
		LIBRARY " IS DAMAGED OR TOO OLD", "NOT ENOUGH MEMORY"};
	ui_message("PRINT HAPPENS", reasons[why], "COPY " LIBRARY " TO THE CARD");
	k2_reset();
}

static void loading(char percent)
{
	bitmap_box(32, 112, (int)(percent * 256ul / 100), 6, PICKED);
}

int main(void)
{
	ui_init();
	ui_screen("WARMING UP THE PRINTER", "");
	ui_dialog("ONE MOMENT");
	ui_line(9, "UNPACKING PAPER AND INK...");
	LibError	error = lib_open(loading);
	if (error)
		failed(error);
	net_init();

	unsigned	choice = 0;
	for (;;)
	{
		static List	l;
		ui_screen("MAIN MENU", "ARROWS AND RETURN, OR CLICK TWICE");
		logo_drawn = false;
		l.x = LIST_X, l.y = 12, l.w = LIST_W, l.h = CHOICES;
		l.count = CHOICES;
		l.name = menu_name;
		l.show = show_menu;
		unsigned	n = ui_pick_from(&l, choice);
		if (n == PICK_BACK)
			continue;
		choice = n;
		if (n < TYPES)
			start((Type)n);
		else if (n == SAVED)
			open_saved();
		else if (n == PRINTER_MENU)
			net_printer();
		else if (n == WIFI_MENU)
			net_wifi();
		else
		{
			static const char * const	answers[] = {"QUIT", "STAY"};
			ui_dialog("QUIT");
			ui_line(9, "DONE PRINTING FOR TODAY?");
			if (!ui_choose(17, answers, 2))
				k2_reset();
		}
	}
	return 0;
}
