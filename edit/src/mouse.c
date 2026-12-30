/* ------------- mouse.c (Wildbits F256K2 / k2flat) ------------- */

#include "dflat.h"

static bool prev_left = false;
static bool prev_right = false;

void resetmouse(void)
{
    mouse_show(true);
    prev_left = false;
    prev_right = false;
}

BOOL mouse_installed(void)
{
    return mouse_found() ? TRUE : FALSE;
}

int mousebuttons(void)
{
    int b = 0;
    k2_poll_input();
    if (!mouse_found())
        return 0;
    if (mouse_down(K2_MOUSE_LEFT))  b |= 1;
    if (mouse_down(K2_MOUSE_RIGHT)) b |= 2;
    return b;
}

void get_mouseposition(int *x, int *y)
{
    k2_poll_input();
    if (!mouse_found()) {
        *x = -1;
        *y = -1;
        return;
    }
    /* Bitmap coordinates are 320x240; each 80x60 text cell is 4x4 bitmap pixels */
    *x = mouse_x() / 4;
    *y = mouse_y() / 4;
    if (*x < 0) *x = 0;
    if (*x >= SCREENWIDTH) *x = SCREENWIDTH - 1;
    if (*y < 0) *y = 0;
    if (*y >= SCREENHEIGHT) *y = SCREENHEIGHT - 1;
}

void set_mouseposition(int x, int y)
{
    if (mouse_found())
        mouse_move(x * 4 + 2, y * 4 + 2);
}

/* Hardware sprite mouse cursor floats over text plane; no need to hide during draws */
void show_mousecursor(void)
{
}

void hide_mousecursor(void)
{
}

int button_releases(void)
{
    int rel = 0;
    bool now_l, now_r;
    k2_poll_input();
    if (!mouse_found())
        return 0;
    now_l = mouse_down(K2_MOUSE_LEFT);
    now_r = mouse_down(K2_MOUSE_RIGHT);
    if ((prev_left && !now_l) || (prev_right && !now_r))
        rel = 1;
    prev_left = now_l;
    prev_right = now_r;
    return rel;
}

void set_mousetravel(int minx, int maxx, int miny, int maxy)
{
    (void)minx;
    (void)maxx;
    (void)miny;
    (void)maxy;
}
