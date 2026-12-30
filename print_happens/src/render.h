// Draws a page row by row, at any size and turned any way, for the preview and the printer.
// A page is a list of pictures. Their places are in units of 1/120 inch on a card (twice as
// large on a sign); a View says where those units are on the paper or screen, in dots.
#ifndef RENDER_H
#define RENDER_H

#include "lib.h"
#include "fast.h"

#define CLEAR		0xff                // no colour: what is below shows
#define WHITE		0                   // the others are bits: 4 red, 2 blue, 1 yellow ink
#define BLACK		7

typedef struct View
{
	long		x, y;                   // of the panel's top left corner as it lies on the paper
	unsigned	scale;                  // dots for a unit, times 256
	char		turn;                   // quarter turns clockwise
	int			w, h;                   // of the panel, in units, before the turn
} View;

typedef struct Art                      // a picture in memory
{
	const uchar *	bits;
	unsigned		w, h;
	uchar			planes, flags;
	uchar			ink;                // for one plane
} Art;

typedef struct Box
{
	int		x, y, w, h;
} Box;

void render_begin(const View * v);      // an empty page
void render_view(const View * v);       // for what is added from now on
// Stretched to the box. across, down: how often, with gaps of pad_x and pad_y pixels after each.
void render_add(const Art * art, const Box * box, unsigned across, unsigned down, char pad_x, char pad_y);

// Rows of colour numbers, from the first to before the last. `same` is how many like this one
// follow each other. The sink returns false to stop. row is fast_row, and may be changed behind
// its end.
typedef bool (* RowSink)(const uchar * row, unsigned same);
bool render_rows(long from, long to, unsigned width, RowSink sink);

#endif
