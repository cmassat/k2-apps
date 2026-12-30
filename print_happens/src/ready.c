#include "ready.h"

// "word value", one on each line:
//   sign, card, letter, banner   start a new design
//   wide, inside                 on its side; from here on the second panel
//   back, frame, font NAME
//   graphic SET NAME             0 color, 1 black and white, 2 icons, 3 C64
//   size, layout, place N        as in design.h
//   ink A B C D                  of back, frame, graphic and text: 4 red, 2 blue, 1 yellow
//   text SIZE STYLE ALIGN WORDS

typedef struct Ready
{
	uchar			type;
	const char *	name, * script;
} Ready;

const char	ready_logo[] =
	"banner\nframe MAZE\nink 7 2 4 4\ngraphic 1 PRINTER\nsize 2\nfont BALLOON\ntext 3 0 0 PRINT HAPPENS\n";

static const Ready	ready[] = {
	{SIGN, "GARAGE SALE", "sign\nwide\nframe STARFISH\nink 7 2 7 4\ngraphic 0 SALE SIGN\nlayout 3\nsize 2\n"
		"font BALLOON\ntext 3 0 0 GARAGE\ntext 6 2 0 SALE\ntext 1 0 0 SATURDAY 9-5\n"},
	{SIGN, "NO SMOKING", "sign\nframe NEON\nink 7 4 7 4\ngraphic 1 NO SMOKING\nsize 3\nfont MADERA\n"
		"text 3 0 0 THANK YOU\ntext 3 0 0 FOR NOT\ntext 6 0 0 SMOKING\n"},
	{SIGN, "LOST DOG", "sign\nframe PAWS\ngraphic 2 DOG\nsize 2\nfont COLORADO\ntext 4 0 0 LOST DOG\n"
		"text 2 0 0 Answers to Wizard\ntext 2 0 0 Call 555-0186\n"},
	{SIGN, "CERTIFICATE", "sign\nback CERTIFICATE\nfont MERCED\ntext 1 0 0 This certifies that\n"
		"text 2 0 0 Your Name Here\ntext 1 0 0 is a champion\n"},
	{SIGN, "PARTY", "sign\nback PARTY\nfont BLIPPO\nink 7 7 7 6\ntext 3 0 0 At My House\ntext 2 0 0 Friday 8 pm\n"
		"text 2 0 0 Bring Snacks!\n"},
	{CARD, "BIRTHDAY", "card\nframe BALLOONS\ngraphic 0 BIRTHDAY\nsize 2\nfont COLORADO\nink 7 2 7 4\n"
		"text 3 0 0 HAPPY\ntext 3 0 0 BIRTHDAY\ninside\nframe CANDY\nfont CHILDREN\nink 7 4 7 2\n"
		"text 2 0 0 Another year,\ntext 2 0 0 another level!\n"},
	{CARD, "VALENTINE", "card\ngraphic 2 HEART\nlayout 11\nsize 0\nink 7 7 4 7\nfont OCTOPUS\ntext 5 1 0 Be\n"
		"text 5 3 0 Mine\ninside\nframe HEARTS\nink 7 4 4 4\nfont PARISIAN\ntext 3 0 0 Happy\n"
		"text 3 0 0 Valentine's\ntext 3 0 0 Day\n"},
	{CARD, "CHRISTMAS", "card\nback SANTA\nfont MERCED\ntext 3 0 0 Merry Christmas\ninside\nframe HOLLY\n"
		"ink 7 3 3 4\nfont MERCED\ntext 2 0 0 and a\ntext 3 0 0 Happy\ntext 3 0 0 New Year\n"},
	{CARD, "THANK YOU", "card\nwide\nframe ORCHIDS\nink 7 6 4 6\ngraphic 1 ROSEBUD\nlayout 3\nsize 1\nfont PARISIAN\n"
		"text 4 0 0 Thank\ntext 4 0 0 You\ninside\nframe ORCHIDS\nink 7 6 7 7\nfont PARISIAN\n"
		"text 2 0 0 You made my day!\n"},
	{LETTER, "FROM THE DESK OF", "letter\nback FROM THE DESK OF\nfont PARISIAN\ntext 1 0 0 Your Name\n"
		"inside\ngraphic 1 PENS\ntext 0 0 0 12 Wildbits Way, Retroville\n"},
	{LETTER, "COMPUTER CLUB", "letter\nframe COMPUTERS\nink 7 2 7 4\ngraphic 1 COMPUTER\nfont TECH\n"
		"text 2 0 0 COMPUTER CLUB\ntext 0 0 0 MEETS EVERY TUESDAY\ninside\nframe CROSSED EDGE\nink 7 2 7 2\nfont MINI\n"
		"text 0 0 0 BRING YOUR OWN CARTRIDGES\n"},
	{LETTER, "MIDNIGHT MEMO", "letter\nback MIDNIGHT\nfont CLASSIC\ntext 1 0 0 Notes from the Night Shift\n"},
	{BANNER, "WELCOME HOME", "banner\nframe APPLES\nink 7 4 2 7\ngraphic 1 BALLOONS\nsize 2\nfont BLIPPO\n"
		"text 3 0 0 Welcome Home!\n"},
	{BANNER, "HAPPY NEW YEAR", "banner\nframe STARFISH\nink 7 2 4 2\ngraphic 1 BUBBLY\nsize 2\nfont COLORADO\n"
		"text 3 3 0 HAPPY NEW YEAR\n"},
	{BANNER, "CONGRATULATIONS", "banner\ngraphic 1 TROPHY\nsize 2\nfont DECO\nink 7 7 7 4\n"
		"text 3 0 0 CONGRATULATIONS\ntext 3 0 0 GRADUATES\n"},
};
#define READY	(sizeof(ready) / sizeof(ready[0]))

static const Ready * find(Type type, unsigned n)
{
	for (char i = 0; i < READY; i++)
		if (ready[i].type == type && !n--)
			return &ready[i];
	return 0;
}

unsigned ready_count(Type type)
{
	unsigned	n = 0;
	while (find(type, n))
		n++;
	return n;
}

const char * ready_name(Type type, unsigned n)
{
	return find(type, n)->name;
}

static unsigned number(const char ** p)
{
	unsigned	n = 0;
	while (**p == ' ')
		++*p;
	while (**p >= '0' && **p <= '9')
		n = n * 10 + (*(*p)++ - '0');
	return n;
}

static unsigned first_of(Kind a, Kind b, const char * name)
{
	unsigned	n = lib_find(a, name);
	return n == NONE ? lib_find(b, name) : n;
}

bool ready_line(Design * d, const char * text, char * panel)
{
	static const char * const	types[] = {"sign", "card", "letter", "banner"};
	char						word[10];
	char						i = 0;
	while (*text > ' ' && i < sizeof(word) - 1)
		word[i++] = *text++;
	word[i] = 0;
	if (*text == ' ')
		text++;
	for (i = 0; i < TYPES; i++)
		if (!strcmp(word, types[i]))
		{
			design_new(d, (Type)i);
			*panel = 0;
			return true;
		}

	Panel *			p = &d->panel[*panel];
	const char *	q = text;
	if (!strcmp(word, "wide"))
		d->wide = 1;
	else if (!strcmp(word, "inside"))
		*panel = 1;
	else if (!strcmp(word, "back"))
		return (p->back = first_of(d->type == LETTER ? LETTERHEAD : d->wide ? WIDE : TALL, PATTERN, text)) != NONE;
	else if (!strcmp(word, "frame"))
		return (p->frame = first_of(THIN, FRAME, text)) != NONE;
	else if (!strcmp(word, "font"))
		return (p->font = lib_find(FONT, text)) != NONE;
	else if (!strcmp(word, "graphic"))
	{
		static unsigned	list[128];
		unsigned		n = lib_list(GRAPHIC, (char)number(&q), list, 128);
		while (n && strcmp(lib_item(list[n - 1])->name, q + 1))
			n--;
		p->graphic = n ? list[n - 1] : NONE;
		return n != 0;
	}
	else if (!strcmp(word, "size"))
		p->size = number(&q);
	else if (!strcmp(word, "layout"))
		p->layout = number(&q);
	else if (!strcmp(word, "place"))
		p->place = number(&q);
	else if (!strcmp(word, "ink"))
	{
		p->back_ink = number(&q);
		p->frame_ink = number(&q);
		p->graphic_ink = number(&q);
		p->text_ink = number(&q);
	}
	else if (!strcmp(word, "text"))
	{
		Line *	l = p->line;
		while (l->text[0] && l < p->line + LINES - 1)
			l++;
		l->size = number(&q);
		l->style = number(&q);
		l->align = number(&q);
		if (*q)
			q++;
		strncpy(l->text, *q ? q : " ", LINE_TEXT - 1);
	}
	else
		return false;
	return true;
}

void ready_script(Design * d, const char * p)
{
	static char	line[64];
	char		panel = 0;
	while (*p)
	{
		char	n = 0;
		while (*p && *p != '\n')
		{
			if (n < sizeof(line) - 1)
				line[n++] = *p;
			p++;
		}
		line[n] = 0;
		if (*p)
			p++;
		ready_line(d, line, &panel);
	}
}

void ready_make(Type type, unsigned n, Design * d)
{
	ready_script(d, find(type, n)->script);
}
