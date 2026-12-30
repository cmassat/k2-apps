// A design on the screen, small and with smooth edges.
#ifndef PREVIEW_H
#define PREVIEW_H

#include "design.h"

// As large as fits into this box of pixels, in its middle. The rest of the box becomes `around`.
// false: it stopped because of ui_pending().
bool preview(const Design * d, char which, int x, int y, int w, int h, char around);
extern bool	preview_complete;           // false: not enough memory for a picture

#endif
