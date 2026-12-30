#include "fast.h"

// In a dot: red, green and blue from 0 to 3
const unsigned	fast_light[8] = {
	RGB(3, 3, 3), RGB(3, 3, 0), RGB(0, 1, 3), RGB(0, 2, 0), RGB(3, 0, 0), RGB(3, 2, 0), RGB(2, 0, 2), 0
};

far_t			fast_bits, fast_edge, fast_out;

#ifdef FAST_IN_C

NEAR unsigned char	fast_row[MAX_WIDTH + 24];
NEAR unsigned char	fast_line[MAX_LINE + 16];
NEAR unsigned		fast_sums[K2_WIDTH];
NEAR unsigned		fast_width, fast_count, fast_plane, fast_masked, fast_opaque, fast_ink, fast_left, fast_wide;
NEAR int			fast_shift;
NEAR unsigned		fast_color_too, fast_bit, fast_from, fast_step, fast_to;
NEAR unsigned char	fast_reds[30], fast_greens[30], fast_blues[30], fast_greys[30];

void fast_init(void) {}

void fast_white(void)
{
	memset(FAST_ROW, 0, fast_width);
}

static void pixels(char planes)
{
	const unsigned char *	p = (const unsigned char *)fast_bits;
	unsigned char *			to = FAST_LINE;
	for (unsigned n = 0; n < fast_count; n++, p++)
		for (unsigned char bit = 0x80; bit; bit >>= 1)
		{
			unsigned char	c = 0;
			for (char i = 0; i < planes; i++)
				c = c << 1 | ((p[i * fast_plane] & bit) != 0);
			if (c && planes == 1)
				c = (unsigned char)fast_ink;
			else if (!c && !fast_opaque && !(fast_masked && (p[planes * fast_plane] & bit)))
				c = 0xff;
			*to++ = c;
		}
}

void fast_mono(void)	{ pixels(1); }
void fast_color(void)	{ pixels(3); }

void fast_column(void)
{
	const unsigned char *	p = (const unsigned char *)fast_bits;
	unsigned char *			to = FAST_LINE + fast_to;
	char					planes = fast_color_too ? 3 : 1;
	for (unsigned n = fast_count, at = fast_from; n; n--, at = (at + fast_step) & 0xffff)
	{
		unsigned char	c = 0;
		for (char i = 0; i < planes; i++)
			c = c << 1 | ((p[at + i * fast_plane] & fast_bit) != 0);
		if (c && planes == 1)
			c = (unsigned char)fast_ink;
		else if (!c && !fast_opaque && !(fast_masked && (p[at + planes * fast_plane] & fast_bit)))
			c = 0xff;
		*to++ = c;
	}
}

void fast_flip(void)
{
	unsigned char *	a = FAST_LINE, * b = FAST_LINE + fast_count;
	while (a < b)
	{
		unsigned char	c = *a;
		*a++ = *--b;
		*b = c;
	}
}

unsigned fast_run(unsigned x)
{
	unsigned char	c = FAST_ROW[x];
	while (FAST_ROW[++x] == c)
		;
	return x;
}

void fast_runs(void)
{
	const unsigned *		edge = (const unsigned *)fast_edge;
	const unsigned char *	p = FAST_LINE;
	for (; *p != 0xfe; p++, edge++)
		if (*p != 0xff)
			memset(FAST_ROW + fast_left + edge[0], *p, edge[1] - edge[0]);
}

void fast_sum(void)
{
	const unsigned char *	p = FAST_ROW;
	for (unsigned i = 0; i < fast_wide; i++, p += 3)
		fast_sums[i] += fast_light[p[0]] + fast_light[p[1]] + fast_light[p[2]];
}

void fast_put(void)
{
	unsigned char *	p = (unsigned char *)fast_out;
	for (unsigned i = 0; i < fast_wide; i++)
	{
		unsigned	v = fast_sums[i];
		char		r = v >> 10, g = v >> 5 & 31, b = v & 31;
		*p++ = r == g && g == b ? fast_greys[r] : fast_reds[r] + fast_greens[g] + fast_blues[b];
		fast_sums[i] = 0;
	}
}

void fast_unpack(void)
{
	const unsigned char *	from = (const unsigned char *)fast_bits;
	unsigned char *			to = (unsigned char *)fast_out, * end = to + fast_count;
	for (;;)
	{
		unsigned char		token = *from++;
		unsigned	n = token >> 4;
		unsigned char		more;
		if (n == 15)
			do
			{
				more = *from++;
				n += more;
			}
			while (more == 255);
		if (n > 24)
		{
			far_copy((far_t)to, (far_t)from, n);
			to += n;
			from += n;
		}
		else
			for (; n; n--)
				*to++ = *from++;
		if (to >= end)
			return;
		n = from[0] | (unsigned)from[1] << 8;
		from += 2;
		const unsigned char *	back = to - n;
		bool			apart = n > 255;
		n = (token & 15) + 4;
		if (n == 19)
			do
			{
				more = *from++;
				n += more;
			}
			while (more == 255);
		if (n > 24 && back + 1 == to)
		{
			far_fill((far_t)to, *back, n);
			to += n;
		}
		else if (n > 24 && apart && back + n <= to)
		{
			far_copy((far_t)to, (far_t)back, n);
			to += n;
		}
		else
			for (; n; n--)
				*to++ = *back++;
		if (to >= end)
			return;
	}
}

void fast_or(void)
{
	unsigned char *			to = (unsigned char *)fast_out;
	const unsigned char *	from = (const unsigned char *)fast_bits;
	for (unsigned n = (fast_count + 1) & ~1u, i = 0; i < n; i++)
	{
		if (fast_shift < 0)
			to[i] |= (unsigned char)(from[i] << 1 | (i + 1 < n ? from[i + 1] >> 7 : 0));
		else if (!fast_shift)
			to[i] |= from[i];
		else if (fast_shift == 1 && !i)
			to[i] |= from[i] >> 1;
		else
			to[i] |= (unsigned char)((from[i] | (unsigned)(from - 1)[i] << 8) >> fast_shift);
	}
}

#else

void fast_init(void)
{
	// Four bits to two words of pixels, for each ink, and for what is around it: clear or white
	for (unsigned i = 0; i < 256; i++)
	{
		unsigned	ink = i >> 5, none = i & 16 ? 0 : 0xff;
		fast_two0[i] = (i & 8 ? ink : none) | (i & 4 ? ink : none) << 8;
		fast_two1[i] = (i & 2 ? ink : none) | (i & 1 ? ink : none) << 8;
	}
	for (unsigned a = 0; a < 8; a++)
		for (unsigned b = 0; b < 8; b++)
			fast_pair[a << 8 | b] = fast_light[a] + fast_light[b];
}

#endif
