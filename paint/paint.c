// K2 Paint: draw with the mouse in 16 colours, and print the drawing over Wi-Fi.
// F1 shows and hides the menu and the palette.
#include "ui.h"
#include "net.h"

static const unsigned char	c64[16][3] = {      // "Pepto" measurements of a real C64
	{0x00, 0x00, 0x00}, {0xff, 0xff, 0xff}, {0x68, 0x37, 0x2b}, {0x70, 0xa4, 0xb2},
	{0x6f, 0x3d, 0x86}, {0x58, 0x8d, 0x43}, {0x35, 0x28, 0x79}, {0xb8, 0xc7, 0x6f},
	{0x6f, 0x4f, 0x25}, {0x43, 0x39, 0x00}, {0x9a, 0x67, 0x59}, {0x44, 0x44, 0x44},
	{0x6c, 0x6c, 0x6c}, {0x9a, 0xd2, 0x84}, {0x6c, 0x5e, 0xb5}, {0x95, 0x95, 0x95}
};
#define BLACK	0
#define WHITE	1

static char	left_color = BLACK, right_color = WHITE;
static char	brush = 2;                      // pixels wide
static char	drawing_color;

// ---- The brush.

static unsigned char * pixel_at(int x, int y)
{
	return K2_PTR(K2_BITMAP + ((unsigned long)(unsigned)y << 8) + (((unsigned)y << 6) + (unsigned)x));
}

static void across(int x, int y, char n)
{
	if ((unsigned)y >= K2_HEIGHT)
		return;
	for (; n && x < 0; n--)
		x++;
	unsigned char *	p = pixel_at(x, y);
	for (; n && x < K2_WIDTH; n--, x++)
		*p++ = drawing_color;
}

static void down(int x, int y, char n)
{
	if ((unsigned)x >= K2_WIDTH)
		return;
	for (; n && y < 0; n--)
		y++;
	unsigned char *	p = pixel_at(x, y);
	for (; n && y < K2_HEIGHT; n--, y++)
	{
		*p = drawing_color;
		p += K2_WIDTH;
	}
}

static void dab(int x, int y)
{
	for (char i = 0; i < brush; i++)
		across(x - (brush >> 1), y - (brush >> 1) + i, brush);
}

// From one dab to the next only the leading edges of the square are new. That keeps up
// with a fast mouse, where whole squares did not.
static void stroke(int x0, int y0, int x1, int y1)
{
	int		dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
	int		sx = x1 > x0 ? 1 : -1, sy = y1 > y0 ? 1 : -1, err = dx - dy;
	int		half = brush >> 1, last = brush - 1;
	while (x0 != x1 || y0 != y1)
	{
		int		e = 2 * err;
		bool	sideways = e > -dy, upright = e < dx;
		if (sideways)
		{
			err -= dy;
			x0 += sx;
		}
		if (upright)
		{
			err += dx;
			y0 += sy;
		}
		int		left = x0 - half, top = y0 - half;
		if (sideways)
			down(sx > 0 ? left + last : left, top, brush);
		if (upright)
			across(left, sy > 0 ? top + last : top, brush);
	}
}

// ---- The menu along the top and the palette along the bottom.

#define TOP_H		3                       // rows of the menu; the outer one may be hidden
#define PALETTE_Y	24
#define TOOLS_Y		25
#define SWATCH_X	4
#define SWATCH_Y	26
#define MARK_Y		28

typedef struct
{
	char			x, y;
	const char *	label;
} Button;

enum
{
	WIFI, PRINTER_IP, PRINT, QUIT, CLEAR, SIZES
};

static const Button	buttons[] = {
	{2, 1, " WI-FI "}, {10, 1, " PRINTER "}, {20, 1, " PRINT "}, {32, 1, " QUIT "},
	{29, TOOLS_Y, " CLEAR "}, {10, TOOLS_Y, " 1 "}, {14, TOOLS_Y, " 2 "}, {18, TOOLS_Y, " 4 "}, {22, TOOLS_Y, " 8 "}
};
#define BUTTONS		(sizeof(buttons) / sizeof(buttons[0]))

static void draw_choices(void)
{
	for (char i = SIZES; i < BUTTONS; i++)
		ui_text(buttons[i].x, buttons[i].y, brush == 1 << (i - SIZES) ? UI_FIELD : UI_BUTTON, buttons[i].label);
	ui_box(SWATCH_X, MARK_Y, 32, 1, TILE_PANEL);
	ui_text(SWATCH_X + 2 * right_color + 1, MARK_Y, UI_PLAIN, "R");
	ui_text(SWATCH_X + 2 * left_color, MARK_Y, UI_PLAIN, "L");
}

static void draw_menu(void)
{
	ui_box(0, 0, UI_W, UI_H_CELLS, TILE_NONE);
	ui_box(0, 0, UI_W, TOP_H, TILE_PANEL);
	ui_box(0, PALETTE_Y, UI_W, UI_H_CELLS - PALETTE_Y, TILE_PANEL);
	ui_text(SWATCH_X, TOOLS_Y, UI_PLAIN, "BRUSH");
	for (char i = 0; i < SIZES; i++)
		ui_text(buttons[i].x, buttons[i].y, UI_BUTTON, buttons[i].label);
	for (char i = 0; i < 16; i++)
		ui_box(SWATCH_X + 2 * i, SWATCH_Y, 2, 2, COLOR(i));
	draw_choices();
}

static bool sure(const char * title, const char * question)
{
	static const char * const	answers[] = {"YES", "NO"};
	ui_dialog(title);
	ui_line(9, question);
	return ui_choose(17, answers, 2) == 0;
}

static void press(char button)
{
	if (button >= SIZES)
	{
		brush = 1 << (button - SIZES);
		draw_choices();
		return;
	}
	if (button == WIFI)
		net_wifi();
	else if (button == PRINTER_IP)
		net_printer();
	else if (button == PRINT)
		net_print();
	else if (button == CLEAR)
	{
		if (sure("CLEAR", "CLEAR THE WHOLE DRAWING?"))
			bitmap_clear(COLOR(WHITE));
	}
	else if (sure("QUIT", "QUIT? THE DRAWING WILL BE LOST"))
		k2_reset();
	draw_menu();
}

static void click_menu(void)
{
	if (ui_over(SWATCH_X, SWATCH_Y, 32, 2))
	{
		char	color = ((mouse_x() >> 3) - SWATCH_X) >> 1;
		if (mouse_clicked(K2_MOUSE_LEFT))
			left_color = color;
		else
			right_color = color;
		draw_choices();
	}
	else if (mouse_clicked(K2_MOUSE_LEFT))
		for (char i = 0; i < BUTTONS; i++)
			if (ui_over(buttons[i].x, buttons[i].y, strlen(buttons[i].label), 1))
			{
				press(i);
				return;
			}
}

int main(void)
{
	init_text();                            // for the font
	init_bitmap();
	for (char i = 0; i < 16; i++)
		set_palette(COLOR(i), c64[i][0], c64[i][1], c64[i][2]);
	bitmap_clear(COLOR(WHITE));
	if (!ui_init())
		return 1;
	net_init();
	init_input();
	draw_menu();
	ui_show(true);
	mouse_show(true);

	bool	menu = true;
	char	held = 0;                       // the button that is drawing
	int		x = 0, y = 0;
	for (;;)
	{
		ui_frame();
		if (key_get() == K2_CH_F1)
		{
			menu = !menu;
			ui_show(menu);
		}

		bool	clicked = mouse_clicked(K2_MOUSE_LEFT) || mouse_clicked(K2_MOUSE_RIGHT);
		if (clicked && !held)
		{
			if (menu && (ui_over(0, 0, UI_W, TOP_H) || ui_over(0, PALETTE_Y, UI_W, UI_H_CELLS - PALETTE_Y)))
			{
				click_menu();
				continue;
			}
			held = mouse_clicked(K2_MOUSE_LEFT) ? K2_MOUSE_LEFT : K2_MOUSE_RIGHT;
			drawing_color = COLOR(held == K2_MOUSE_LEFT ? left_color : right_color);
			x = mouse_x();
			y = mouse_y();
			dab(x, y);
		}
		if (held)
		{
			int		nx = mouse_x(), ny = mouse_y();
			if (nx != x || ny != y)
				stroke(x, y, nx, ny);
			x = nx;
			y = ny;
			if (!mouse_down(held))
				held = 0;
		}
	}
	return 0;
}
