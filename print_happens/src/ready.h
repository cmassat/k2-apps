// Ready-made designs, and the little language they are written in.
#ifndef READY_H
#define READY_H

#include "design.h"

unsigned ready_count(Type type);
const char * ready_name(Type type, unsigned n);
void ready_make(Type type, unsigned n, Design * d);
// One line of it changes the design. false: not a word it knows, or no such picture.
bool ready_line(Design * d, const char * text, char * panel);
extern const char	ready_logo[];
void ready_script(Design * d, const char * script);

#endif
