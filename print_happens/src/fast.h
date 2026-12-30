// The inner loops of render.c and preview.c: fast.s on the K2. fast.c is the same in C, for the
// PC and for checking fast.s. Compiled C takes several times as long.
#ifndef FAST_H
#define FAST_H

#include <k2.h>

#ifdef HOST
#define NEAR
#else
#define NEAR	__near
#endif

#define MAX_WIDTH	2600                // dots in a row
#define MAX_LINE	4000                // pixels of one picture in a row, with its copies

// Never &fast_row[i]: Calypsi loses the bank. These are full addresses.
#define FAST_ROW	((unsigned char *)(far_t)fast_row)
#define FAST_LINE	((unsigned char *)(far_t)fast_line)

extern NEAR unsigned char	fast_row[MAX_WIDTH + 24];   // the row being made: colour numbers
extern NEAR unsigned char	fast_line[MAX_LINE + 16];   // one picture's pixels for it, or CLEAR
extern NEAR unsigned		fast_sums[K2_WIDTH];

void fast_init(void);                   // the tables. Once, before all others

// Not near: Calypsi 5.19 copies 4 bytes from memory to a near variable in bank 0 instead.
extern far_t				fast_bits, fast_edge, fast_out;

extern NEAR unsigned		fast_width;
void fast_white(void);                  // fast_row, fast_width dots of it

// fast_count bytes from fast_bits to fast_line
extern NEAR unsigned		fast_count;
extern NEAR unsigned		fast_plane;     // from one plane to the next, and to the mask
extern NEAR unsigned		fast_masked, fast_opaque;   // 0 or 1
extern NEAR unsigned		fast_ink;
void fast_mono(void);
void fast_color(void);

// For a picture that lies on its side: a column of it, fast_count pixels, to fast_line + fast_to.
// The first is at fast_bits[fast_from] in the bit fast_bit, the next fast_step bytes further.
extern NEAR unsigned		fast_color_too, fast_bit, fast_from, fast_step, fast_to;
void fast_column(void);

void fast_flip(void);                   // the first fast_count pixels of fast_line, mirrored

unsigned fast_run(unsigned x);          // where another colour than at x begins in fast_row

// fast_line, up to a pixel 0xfe, onto fast_row. fast_edge: where each pixel starts, from fast_left
extern NEAR unsigned		fast_left;
void fast_runs(void);

// Three dots of fast_row to each of fast_wide sums
extern NEAR unsigned		fast_wide;
void fast_sum(void);

// The sums to palette numbers at fast_out, and back to 0
extern NEAR unsigned char	fast_reds[30], fast_greens[30], fast_blues[30], fast_greys[30];
void fast_put(void);

#define RGB(r, g, b)	((r) << 10 | (g) << 5 | (b))
#define ALL_WHITE		RGB(27, 27, 27)     // = 0x6f7b in fast.s

// An LZ4 block at fast_bits to fast_out, fast_count bytes unpacked. Neither has more than 64 KB
void fast_unpack(void);

// fast_out |= fast_bits, moved right by fast_shift bits (-1 to 7) as one long row of bits, over
// fast_count bytes, or one more: that has to be there. fast_bits[-1] is what enters at the left,
// but with a shift of 1 nothing does, and with -1 nothing does at the right.
extern NEAR int				fast_shift;
void fast_or(void);

// Tables of fast.s
extern NEAR unsigned		fast_two0[256], fast_two1[256], fast_pair[0x710];
extern const unsigned		fast_light[8];

#endif
