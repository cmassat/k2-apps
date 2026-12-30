// Lines of text as pictures, in one of the library's fonts.
#ifndef TEXT_H
#define TEXT_H

#include "render.h"

typedef enum Style
{
	SOLID, OUTLINE, SHADOW, BLOCK_3D, REVERSED, STYLES
} Style;

// Makes one line of text. Its picture has a mask, so that it can be read on top of others,
// and TEXT_PAD_X and _Y empty pixels around the letters. false: nothing to see, or no memory.
#define TEXT_PAD_X	8
#define TEXT_PAD_Y	5
bool text_make(const char * text, unsigned font, Style style, Art * out);
void text_begin(void);                  // free all lines made before
char text_capital(unsigned font);       // the height of a capital, in pixels. 0: no font

#endif
