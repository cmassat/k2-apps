// The overlay: panels, text and buttons on tile map 0, in front of the bitmap. The drawing
// below is never touched. Positions are in cells of 8 x 8 pixels, 40 x 30 on the screen.
#ifndef UI_H
#define UI_H

#include <k2.h>

#define UI_W		40
#define UI_H_CELLS	30

// Palette numbers. 0 is see-through on tiles, so the 16 colours start at 1.
#define COLOR(i)	((char)((i) + 1))   // of the C64's 0 to 15
#define UI_COLORS	17                  // the overlay's own: 17 to 20

typedef enum UiStyle                    // also the number of the tile set
{
	UI_PLAIN, UI_BUTTON, UI_FIELD, UI_SOLID
} UiStyle;

// Tiles of UI_SOLID: see-through, one for each COLOR(), and the panel's grey
#define TILE_NONE	0
#define TILE_PANEL	17

bool ui_init(void);                     // after init_text() and init_bitmap(); false: no memory
void ui_show(bool on);
void ui_box(char x, char y, char w, char h, char tile);
void ui_text(char x, char y, UiStyle style, const char * text);
void ui_frame(void);                    // wait for the next frame, read mouse and keys
bool ui_over(char x, char y, char w, char h);       // is the pointer there?

// Dialogs. They use the middle of the overlay, and wait.
void ui_dialog(const char * title);     // an empty one; lines 7 to 16 are free
void ui_line(char y, const char * text);    // replaces that line
// A row of buttons: returns the number of the one clicked. Its first letter works too,
// RETURN is the first one and STOP (Esc) the last.
char ui_choose(char y, const char * const * labels, char count);
// Rows to pick from, on lines 8 to 15: returns the number, or count if none was picked.
char ui_pick(const char * title, const char * const * rows, char count);
bool ui_ask(const char * title, const char * what, char * text, char size, bool hidden);
void ui_message(const char * title, const char * line1, const char * line2);

#endif
