/* ----------- console.c (Wildbits F256K2 / k2flat) ---------- */

#include "dflat.h"

/* ----- table of alt keys for finding shortcut keys ----- */
static int altconvert[] = {
    ALT_A,ALT_B,ALT_C,ALT_D,ALT_E,ALT_F,ALT_G,ALT_H,
    ALT_I,ALT_J,ALT_K,ALT_L,ALT_M,ALT_N,ALT_O,ALT_P,
    ALT_Q,ALT_R,ALT_S,ALT_T,ALT_U,ALT_V,ALT_W,ALT_X,
    ALT_Y,ALT_Z,ALT_0,ALT_1,ALT_2,ALT_3,ALT_4,ALT_5,
    ALT_6,ALT_7,ALT_8,ALT_9
};

unsigned video_mode = 3;
unsigned video_page = 0;

/* ---------------- Software blinking cursor ---------------- */
static volatile uint16_t * const k2_color_mem = (volatile uint16_t *)(far_t)K2_COLOR_ADDR;

static int cur_x = 0, cur_y = 0;
static unsigned cur_shape = 0x0607;
static bool cur_visible = false;
static bool cur_drawn = false;
static uint16_t cur_saved_color = 0;
static int cur_suspend_depth = 0;
static bool cur_blink_on = true;
static bool cur_dirty = false;
static unsigned cur_blink_frame = 0;

static int cursorpos_x[MAXSAVES];
static int cursorpos_y[MAXSAVES];
static unsigned cursorshape[MAXSAVES];
static bool cursorvis[MAXSAVES];
static int cs = 0;

static void cursor_erase(void)
{
    if (cur_drawn) {
        if (cur_x >= 0 && cur_x < K2_COLS && cur_y >= 0 && cur_y < K2_ROWS) {
            unsigned idx = (unsigned)cur_y * K2_COLS + (unsigned)cur_x;
            k2_color_mem[idx] = cur_saved_color;
        }
        cur_drawn = false;
    }
}

static void cursor_draw(void)
{
    if (!cur_drawn && cur_visible && cur_blink_on && cur_suspend_depth == 0) {
        if (cur_x >= 0 && cur_x < K2_COLS && cur_y >= 0 && cur_y < K2_ROWS) {
            unsigned idx = (unsigned)cur_y * K2_COLS + (unsigned)cur_x;
            uint16_t orig = k2_color_mem[idx];
            unsigned char bg = (unsigned char)(orig & 0x0f);
            unsigned char fg = (unsigned char)((orig >> 8) & 0x0f);
            unsigned char nfg, nbg;
            cur_saved_color = orig;
            /* Swap FG/BG for crisp visibility; if equal, use black on yellow/white */
            if (fg == bg) {
                nfg = BLACK;
                nbg = WHITE;
            } else {
                nfg = bg;
                nbg = fg;
            }
            /* Block/overwrite cursor uses bright yellow background to distinguish */
            if ((cur_shape >> 8) < 4) {
                nfg = BLACK;
                nbg = YELLOW;
            }
            k2_color_mem[idx] = (uint16_t)(((unsigned int)nfg << 8) | nbg);
            cur_drawn = true;
        }
    }
}

void k2_cursor_suspend(void)
{
    if (cur_suspend_depth == 0) {
        cursor_erase();
        cur_dirty = true;
    }
    cur_suspend_depth++;
}

void k2_cursor_resume(void)
{
    if (cur_suspend_depth > 0) {
        cur_suspend_depth--;
        /* Defer cursor_draw() until next frame tick to prevent flicker during multi-row repaints */
    }
}

void k2_cursor_tick(void)
{
    unsigned now = frame_count();
    if ((unsigned)(now - cur_blink_frame) >= 20) {
        cur_blink_frame = now;
        cur_blink_on = !cur_blink_on;
        cur_dirty = true;
    }
    if (cur_dirty && cur_suspend_depth == 0) {
        cur_dirty = false;
        if (cur_visible && cur_blink_on)
            cursor_draw();
        else
            cursor_erase();
    }
}

/* ---------------- Keyboard queue & auto-repeat ---------------- */
#define KQ_SIZE 32
static int kq[KQ_SIZE];
static int kq_head = 0, kq_tail = 0;

static void kq_push(int key)
{
    int next = (kq_head + 1) & (KQ_SIZE - 1);
    if (next != kq_tail) {
        kq[kq_head] = key;
        kq_head = next;
    }
}

static int kq_pop(void)
{
    int key;
    if (kq_head == kq_tail)
        return 0;
    key = kq[kq_tail];
    kq_tail = (kq_tail + 1) & (KQ_SIZE - 1);
    return key;
}

static int map_alt_char(unsigned char ch)
{
    if (ch >= 'a' && ch <= 'z')
        return altconvert[ch - 'a'];
    if (ch >= 'A' && ch <= 'Z')
        return altconvert[ch - 'A'];
    if (ch >= '0' && ch <= '9')
        return altconvert[26 + (ch - '0')];
    return 0;
}

static int translate_k2_key(unsigned char c)
{
    bool shift = key_down(K2_KEY_LSHIFT) || key_down(K2_KEY_RSHIFT);
    bool ctrl  = key_down(K2_KEY_CTRL);
    bool alt   = key_down(K2_KEY_ALT);

    if (alt) {
        int a = map_alt_char(c);
        if (a) return a;
        if (c == K2_CH_BACKSPACE) return CTRL_Z;
        if (c == K2_CH_F4) return ALT_F4;
        if (c == K2_CH_F6) return ALT_F6;
        if (c == '-') return ALT_HYPHEN;
    }

    switch (c) {
        case K2_CH_UP:        return ctrl ? PGUP : UP;
        case K2_CH_DOWN:      return ctrl ? PGDN : DN;
        case K2_CH_LEFT:      return ctrl ? CTRL_LARROW : LARROW;
        case K2_CH_RIGHT:     return ctrl ? CTRL_RARROW : RARROW;
        case K2_CH_HOME:      return ctrl ? CTRL_HOME : (shift ? END : HOME);
        case K2_CH_BACKSPACE: return BS;
        case K2_CH_DELETE:    return shift ? CTRL_X : DEL;
        case K2_CH_TAB:       return shift ? SHIFT_HT : TAB;
        case K2_CH_RETURN:    return '\r';
        case K2_CH_STOP:      return ESC;
        case K2_CH_F1:        return ctrl ? CTRL_F1 : (alt ? ALT_F1 : F1);
        case K2_CH_F2:        return ctrl ? CTRL_F2 : (alt ? ALT_F2 : F2);
        case K2_CH_F3:        return ctrl ? CTRL_F3 : (alt ? ALT_F3 : F3);
        case K2_CH_F4:        return ctrl ? CTRL_F4 : (alt ? ALT_F4 : F4);
        case K2_CH_F5:        return ctrl ? CTRL_F5 : (alt ? ALT_F5 : F5);
        case K2_CH_F6:        return ctrl ? CTRL_F6 : (alt ? ALT_F6 : F6);
        case K2_CH_F7:        return ctrl ? CTRL_F7 : (alt ? ALT_F7 : F7);
        case K2_CH_F8:        return ctrl ? CTRL_F8 : (alt ? ALT_F8 : F8);
        default:              return (int)c;
    }
}

/* Simple repeat for navigation & editing keys */
typedef struct {
    char k2key;
    unsigned char ch;
} RepeatEntry;

static const RepeatEntry repeat_keys[] = {
    { K2_KEY_UP,        K2_CH_UP },
    { K2_KEY_DOWN,      K2_CH_DOWN },
    { K2_KEY_LEFT,      K2_CH_LEFT },
    { K2_KEY_RIGHT,     K2_CH_RIGHT },
    { K2_KEY_BACKSPACE, K2_CH_BACKSPACE },
    { K2_KEY_DELETE,    K2_CH_DELETE }
};

static char held_repeat_key = -1;
static unsigned char held_repeat_ch = 0;
static unsigned held_repeat_frames = 0;

void k2_console_pump_input(void)
{
    unsigned char raw;
    unsigned i;
    bool any_held = false;

    while ((raw = (unsigned char)key_get()) != 0) {
        int mapped = translate_k2_key(raw);
        if (mapped)
            kq_push(mapped);
    }

    for (i = 0; i < sizeof(repeat_keys) / sizeof(repeat_keys[0]); i++) {
        if (key_down(repeat_keys[i].k2key)) {
            any_held = true;
            if (held_repeat_key == repeat_keys[i].k2key) {
                held_repeat_frames++;
                if (held_repeat_frames >= 24 && ((held_repeat_frames - 24) % 3) == 0) {
                    int mapped = translate_k2_key(repeat_keys[i].ch);
                    if (mapped)
                        kq_push(mapped);
                }
            } else {
                held_repeat_key = repeat_keys[i].k2key;
                held_repeat_ch = repeat_keys[i].ch;
                held_repeat_frames = 0;
            }
            break;
        }
    }
    if (!any_held) {
        held_repeat_key = -1;
        held_repeat_frames = 0;
    }
}

/* ------------- clear the screen -------------- */
void clearscreen(void)
{
    k2_cursor_suspend();
    text_color(LIGHTGRAY, BLACK);
    text_clear();
    cur_x = 0;
    cur_y = 0;
    k2_cursor_resume();
}

void SwapCursorStack(void)
{
    if (cs > 1) {
        swap(cursorpos_x[cs - 2], cursorpos_x[cs - 1]);
        swap(cursorpos_y[cs - 2], cursorpos_y[cs - 1]);
        {
            unsigned t = cursorshape[cs - 2];
            cursorshape[cs - 2] = cursorshape[cs - 1];
            cursorshape[cs - 1] = t;
        }
        {
            bool v = cursorvis[cs - 2];
            cursorvis[cs - 2] = cursorvis[cs - 1];
            cursorvis[cs - 1] = v;
        }
    }
}

int Xbioskey(int cmd)
{
    k2_poll_input();
    if (cmd == 1)
        return (kq_head != kq_tail) ? 1 : 0;
    while (kq_head == kq_tail)
        k2_idle_frame();
    return kq_pop();
}

/* ---- Test for keystroke ---- */
BOOL keyhit(void)
{
    k2_poll_input();
    return (kq_head != kq_tail) ? TRUE : FALSE;
}

/* ---- Read a keystroke ---- */
int getkey(void)
{
    k2_poll_input();
    while (kq_head == kq_tail)
        k2_idle_frame();
    return kq_pop();
}

/* ---------- read the keyboard shift status --------- */
int getshift(void)
{
    int s = 0;
    k2_poll_input();
    if (key_down(K2_KEY_RSHIFT)) s |= RIGHTSHIFT;
    if (key_down(K2_KEY_LSHIFT)) s |= LEFTSHIFT;
    if (key_down(K2_KEY_CTRL))   s |= CTRLKEY | LCTRLKEY;
    if (key_down(K2_KEY_ALT))    s |= ALTKEY | LALTKEY;
    if (key_down(K2_KEY_CAPS))   s |= CAPSLOCK;
    return s;
}

/* -------- sound a short beep via PSG ---------- */
static const K2Note beep_notes[] = {
    { 880, 10, 4 },
    { 0, 0, 0 }
};

void beep(void)
{
    psg_play(0, beep_notes);
}

/* -------- get the video mode -------- */
void videomode(void)
{
    video_mode = 3;
    video_page = 0;
}

/* ------ position the cursor ------ */
void cursor(int x, int y)
{
    cursor_erase();
    if (x < 0) x = 0;
    if (x >= SCREENWIDTH) x = SCREENWIDTH - 1;
    if (y < 0) y = 0;
    if (y >= SCREENHEIGHT) y = SCREENHEIGHT - 1;
    cur_x = x;
    cur_y = y;
    cur_blink_on = true;
    cur_blink_frame = frame_count();
    cur_dirty = true;
}

/* ------- get the current cursor position ------- */
void curr_cursor(int *x, int *y)
{
    *x = cur_x;
    *y = cur_y;
}

/* ------ save the current cursor configuration ------ */
void savecursor(void)
{
    if (cs < MAXSAVES) {
        cursorpos_x[cs] = cur_x;
        cursorpos_y[cs] = cur_y;
        cursorshape[cs] = cur_shape;
        cursorvis[cs]   = cur_visible;
        cs++;
    }
}

/* ---- restore the saved cursor configuration ---- */
void restorecursor(void)
{
    if (cs > 0) {
        cs--;
        cursor_erase();
        cur_x = cursorpos_x[cs];
        cur_y = cursorpos_y[cs];
        cur_shape = cursorshape[cs];
        cur_visible = cursorvis[cs];
        cur_blink_on = true;
        cur_blink_frame = frame_count();
        cursor_draw();
    }
}

/* ------ make a normal cursor ------ */
void normalcursor(void)
{
    set_cursor_type(0x0607);
}

/* ------ hide the cursor ------ */
void hidecursor(void)
{
    cursor_erase();
    cur_visible = false;
}

/* ------ unhide the cursor ------ */
void unhidecursor(void)
{
    cur_visible = true;
    cur_blink_on = true;
    cur_blink_frame = frame_count();
    cursor_draw();
}

/* ---- set the cursor type ---- */
void set_cursor_type(unsigned t)
{
    cursor_erase();
    cur_shape = t;
    if ((t >> 8) & HIDECURSOR)
        cur_visible = false;
    else
        cur_visible = true;
    cursor_draw();
}

BOOL isEGA(void) { return FALSE; }
BOOL isVGA(void) { return TRUE; }
void Set25(void) { }
void Set43(void) { }
void Set50(void) { }

/* ------ convert an Alt+ key to its letter equivalent ----- */
int AltConvert(int c)
{
    int i, a = 0;
    for (i = 0; i < 36; i++)
        if (c == altconvert[i])
            break;
    if (i < 26)
        a = 'a' + i;
    else if (i < 36)
        a = '0' + i - 26;
    return a;
}
