// The screen, the keyboard, mouse and joystick, lists and dialogs. Text positions are in cells
// of 8 x 8 pixels, 40 x 30 of them; the outer ones may be hidden by the monitor.
#ifndef UI_H
#define UI_H

#include <k2.h>

#define DESK		K2_RGB(0, 1, 2)     // behind everything
#define PANEL		K2_RGB(0, 0, 1)     // behind lists
#define BAR			K2_RGB(4, 0, 2)     // titles
#define TEXT		K2_RGB(5, 5, 5)
#define DIM			K2_RGB(2, 4, 5)
#define PICKED		K2_RGB(5, 4, 0)
#define DARK		K2_RGB(0, 0, 0)
#define BUTTON		K2_RGB(0, 2, 5)

void ui_init(void);
void ui_box(char x, char y, char w, char h, char color);
void ui_text(char x, char y, char fg, char bg, const char * text);
// The same, and w cells wide: cut off or filled up
void ui_field(char x, char y, char w, char fg, char bg, const char * text);
void ui_screen(const char * title, const char * help);  // an empty one with its title
void ui_help(const char * help);        // the line at the bottom

typedef struct Event
{
	char	key;                        // as key_get(), or 0 if it was a click
	char	x, y;                       // the cell clicked
} Event;
const Event * ui_event(void);           // waits for one
bool ui_pending(void);                  // has one come? For long work that it should end
bool ui_clicked(const Event * e, char x, char y, char w, char h);

// A list to pick from. show() is called for the marked one, as soon as nothing else is to do.
#define PICK_BACK	0xffffu
typedef struct List
{
	char			x, y, w, h;         // in cells
	unsigned		count;
	const char *	(* name)(unsigned n);
	void			(* show)(unsigned n);
} List;
unsigned ui_pick_from(const List * list, unsigned marked);

// Dialogs, in the middle of the screen. They wait, and leave the screen spoilt.
void ui_dialog(const char * title);     // an empty one; lines 7 to 16 are free
void ui_line(char y, const char * text);    // replaces that line
// A row of buttons: returns the number of the one chosen. Its first letter works too,
// RETURN is the first one and STOP (Esc) the last.
char ui_choose(char y, const char * const * labels, char count);
char ui_pick(const char * title, const char * const * rows, char count);    // count: none
bool ui_ask(const char * title, const char * what, char * text, char size, bool hidden);
void ui_message(const char * title, const char * line1, const char * line2);

#endif
