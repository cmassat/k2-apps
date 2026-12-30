// What the user makes, and how it becomes a page.
#ifndef DESIGN_H
#define DESIGN_H

#include "text.h"

#define LINES		8
#define LINE_TEXT	41                  // with the 0 at the end

typedef enum Type
{
	SIGN, CARD, LETTER, BANNER, TYPES
} Type;

typedef enum Size
{
	SMALL, MEDIUM, LARGE, FULL, SIZES
} Size;

typedef enum TextSize
{
	TEXT_TINY, TEXT_SMALL, TEXT_MEDIUM, TEXT_LARGE, TEXT_HUGE, TEXT_GIANT, TEXT_FILL, TEXT_SIZES
} TextSize;

typedef enum Align
{
	MIDDLE, LEFT, RIGHT, ALIGNS
} Align;

typedef enum Place                      // of all the lines together
{
	PLACE_MIDDLE, PLACE_TOP, PLACE_BOTTOM, PLACE_SPREAD, PLACES
} Place;

typedef enum Layout
{
	LAY_CENTER, LAY_TOP, LAY_BOTTOM, LAY_LEFT, LAY_RIGHT, LAY_SIDES, LAY_CORNERS,
	LAY_ROW_TOP, LAY_ROW_BOTTOM, LAY_ROWS, LAY_TILED, LAY_STAGGERED, LAYOUTS
} Layout;

typedef struct Line
{
	char	text[LINE_TEXT];
	uchar	size, style, align;
} Line;

typedef struct Panel
{
	uint16_t	back, frame, graphic, font;     // items, or NONE
	uchar		back_ink, frame_ink, graphic_ink, text_ink;
	uchar		size, layout, place, spare;     // size and layout: of the graphic
	Line		line[LINES];
} Panel;

typedef struct Design
{
	uchar	type, wide;                 // wide: a sign or card on its side
	Panel	panel[2];                   // card: front, inside. Letter: head, foot
} Design;

#define SHORT_SIDE	437                 // of a sign or card, in units
#define LONG_SIDE	607
#define LETTER_W	960
#define LETTER_H	1200

void design_new(Design * d, Type type);
// How large a design (or this panel of a card) is, in units. A banner has to be measured.
void design_measure(const Design * d, char which, int * w, int * h);
// Add this panel, or all of a letterhead, at the view that render_begin() or _view() set.
// false: something is missing in it, because of memory.
bool design_draw(const Design * d, char which);
void design_draw_credit(void);          // the small print on the back of a card

#endif
