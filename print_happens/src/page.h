// Where designs go on sheets of paper. All in dots of 1/300 inch.
#ifndef PAGE_H
#define PAGE_H

#include "design.h"

unsigned page_count(const Design * d, unsigned w, unsigned h);
// Page n, from 0, of paper this large: all of its rows, the empty ones too. false: stopped.
bool page_render(const Design * d, unsigned n, unsigned w, unsigned h, RowSink sink);

#endif
