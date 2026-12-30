/* Pollinator Sender - a cross-platform GUI for sending files to a Wildbits
   K2 running Pollinator (POLLIN36.PGZ). SDL3 only; the font is embedded.

   Build: see CMakeLists.txt / README.md.
   Run:   pollinator-gui                          (GUI)
          pollinator-gui --send ADDRESS PORT FILE [--name NAME]  (scripted)
*/

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <io.h>
#else
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> /* renames main to SDL_main on platforms where
                              SDL provides the entry point (Windows) */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pollinator.h"
#include "font_data.h"

/* ------------------------------------------------------------------ */
/* Layout constants and colours                                        */
/* ------------------------------------------------------------------ */

#define WIN_W 960
#define WIN_H 640
#define PAD 8

#define TOP_Y 8
#define FIELD_H 40
#define ADDR_LABEL_X 8
#define ADDR_X 128
#define ADDR_W 320
#define PORT_LABEL_X 456
#define PORT_X 528
#define PORT_W 96
#define SEND_X 648
#define SEND_W 128
#define CLOSE_X (WIN_W - PAD - 96)
#define CLOSE_W 96

#define PATHBAR_Y 64
#define PATHBAR_H 36
#define UP_W 72

#define LIST_Y 112
#define LIST_H (WIN_H - LIST_Y - 84)
#define ROW_H 32

#define STATUS_Y (WIN_H - 68)
#define BAR_Y (WIN_H - 28)
#define BAR_H 16

#define MAX_PATH_LEN 4096
#define MAX_NAME_LEN 512
#define MAX_ENTRIES 8192

#define COL_BG_R 0x12
#define COL_BG_G 0x16
#define COL_BG_B 0x1C
#define COL_PANEL_R 0x1A
#define COL_PANEL_G 0x20
#define COL_PANEL_B 0x28
#define COL_TEXT_R 0xD8
#define COL_TEXT_G 0xDE
#define COL_TEXT_B 0xE6
#define COL_DIM_R 0x8A
#define COL_DIM_G 0x93
#define COL_DIM_B 0x9E
#define COL_ACC_R 0x3F
#define COL_ACC_G 0xA7
#define COL_ACC_B 0xFF
#define COL_SEL_R 0x1E
#define COL_SEL_G 0x3A
#define COL_SEL_B 0x5F
#define COL_DIR_R 0x7F
#define COL_DIR_G 0xD1
#define COL_DIR_B 0xFF
#define COL_ERR_R 0xE5
#define COL_ERR_G 0x6B
#define COL_ERR_B 0x6B
#define COL_OK_R 0x7B
#define COL_OK_G 0xC9
#define COL_OK_B 0x7B

/* Transfer states shared between the GUI thread and the worker. */
#define XFER_IDLE 0
#define XFER_BUSY 1
#define XFER_DONE 2
#define XFER_ERROR 3

/* ------------------------------------------------------------------ */
/* Shared transfer state                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    SDL_Mutex *lock;
    int state;
    uint64_t sent;
    uint64_t total;
    char message[256];
} XferState;

typedef struct {
    char address[64];
    int port;
    char path[MAX_PATH_LEN];
    char name[MAX_NAME_LEN];
    uint64_t size;
    XferState *state;
} SendJob;

/* ------------------------------------------------------------------ */
/* Platform helpers: current directory, file size, directory listing  */
/* ------------------------------------------------------------------ */

static int platform_getcwd(char *buf, size_t buflen)
{
#ifdef _WIN32
    wchar_t wide[MAX_PATH_LEN];
    if (!GetCurrentDirectoryW(MAX_PATH_LEN, wide))
        return -1;
    int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, buf, (int)buflen - 1, NULL, NULL);
    return (n > 0) ? 0 : -1;
#else
    return getcwd(buf, buflen) ? 0 : -1;
#endif
}

static int platform_file_size(const char *path, uint64_t *size)
{
#ifdef _WIN32
    wchar_t wide[MAX_PATH_LEN];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_PATH_LEN);
    struct _stati64 info;
    if (_wstati64(wide, &info) != 0)
        return -1;
#ifdef _MSC_VER
    *size = (uint64_t)info._st_size;
#else
    *size = (uint64_t)info.st_size; /* mingw-w64 names it without the underscore */
#endif
#else
    struct stat info;
    if (stat(path, &info) != 0)
        return -1;
    *size = (uint64_t)info.st_size;
#endif
    return 0;
}

typedef struct {
    char name[MAX_NAME_LEN];
    int is_dir;
    uint64_t size;
} Entry;

static int entry_compare(const void *a, const void *b)
{
    const Entry *ea = (const Entry *)a;
    const Entry *eb = (const Entry *)b;
    if (ea->is_dir != eb->is_dir)
        return eb->is_dir - ea->is_dir; /* directories first */
#ifdef _WIN32
    return _stricmp(ea->name, eb->name);
#else
    return strcasecmp(ea->name, eb->name);
#endif
}

/* Path helpers. Windows paths use "\", POSIX uses "/"; Win32 also accepts
   "/", but keeping the native separator makes go_up() and the root check
   work on both. */
#ifdef _WIN32
#define PATH_SEP '\\'

static int is_path_sep(char c)
{
    return c == '\\' || c == '/';
}

/* True for "Z:", "Z:\", "Z:/" - the top of a drive, no parent. */
static int is_drive_root(const char *p)
{
    size_t n = strlen(p);
    if (n < 2 || n > 3 || p[1] != ':')
        return 0;
    if (n == 3 && !is_path_sep(p[2]))
        return 0;
    return (p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z');
}
#else
#define PATH_SEP '/'

static int is_path_sep(char c)
{
    return c == '/';
}

static int is_drive_root(const char *p)
{
    return strcmp(p, "/") == 0;
}
#endif

/* Join dir and name with the platform separator; dirs that already end in
   a separator (including the roots "/" and "Z:\") are not doubled up. */
static void path_join(char *dst, size_t dstlen, const char *dir, const char *name)
{
    size_t dlen = strlen(dir);
    if (dlen == 0 || is_path_sep(dir[dlen - 1]))
        snprintf(dst, dstlen, "%s%s", dir, name);
    else
        snprintf(dst, dstlen, "%s%c%s", dir, PATH_SEP, name);
}

static int list_directory(const char *path, Entry *entries, int max)
{
    int count = 0;
#ifdef _WIN32
    wchar_t wide[MAX_PATH_LEN];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_PATH_LEN);
    wcscat(wide, L"\\*");
    WIN32_FIND_DATAW data;
    HANDLE handle = FindFirstFileW(wide, &data);
    if (handle == INVALID_HANDLE_VALUE)
        return -1;
    do {
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
            continue;
        if (count >= max)
            break;
        Entry *entry = &entries[count];
        entry->is_dir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        entry->size = entry->is_dir ? 0
                                    : ((uint64_t)data.nFileSizeHigh << 32) | data.nFileSizeLow;
        int n = WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1,
                                    entry->name, MAX_NAME_LEN - 1, NULL, NULL);
        if (n <= 0)
            continue;
        entry->name[MAX_NAME_LEN - 1] = 0;
        count++;
    } while (FindNextFileW(handle, &data));
    FindClose(handle);
#else
    DIR *dir = opendir(path);
    if (!dir)
        return -1;
    struct dirent *item;
    while ((item = readdir(dir)) != NULL && count < max) {
        if (strcmp(item->d_name, ".") == 0 || strcmp(item->d_name, "..") == 0)
            continue;
        Entry *entry = &entries[count];
        snprintf(entry->name, sizeof(entry->name), "%s", item->d_name);
        char full[MAX_PATH_LEN];
        snprintf(full, sizeof(full), "%s/%s", path, entry->name);
        struct stat info;
        entry->is_dir = (stat(full, &info) == 0 && S_ISDIR(info.st_mode));
        entry->size = (entry->is_dir || stat(full, &info) != 0) ? 0 : (uint64_t)info.st_size;
        count++;
    }
    closedir(dir);
#endif
    qsort(entries, (size_t)count, sizeof(Entry), entry_compare);
    return count;
}

/* ------------------------------------------------------------------ */
/* GUI state                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;

    char directory[MAX_PATH_LEN];
    Entry *entries; /* heap: 8192 entries would overflow a 1 MB stack */
    int entry_count;
    int selected;
    int scroll;
    int visible_rows;

    char address[64];
    char port[16];
    int focus; /* 0 = address, 1 = port, -1 = none */

    XferState xfer;

    Uint32 last_click_ms;
    int last_click_row;
} Gui;

static int g_running = 1;

static void set_message(XferState *state, const char *message)
{
    SDL_LockMutex(state->lock);
    snprintf(state->message, sizeof(state->message), "%s", message);
    SDL_UnlockMutex(state->lock);
}

static void progress_callback(uint64_t sent, uint64_t total, void *user)
{
    XferState *state = (XferState *)user;
    SDL_LockMutex(state->lock);
    state->sent = sent;
    state->total = total;
    SDL_UnlockMutex(state->lock);
}

static void status_callback(const char *message, void *user)
{
    set_message((XferState *)user, message);
}

static void format_size(uint64_t size, char *buf, size_t buflen)
{
    if (size >= 1024 * 1024)
        snprintf(buf, buflen, "%.1f MB", (double)size / (1024.0 * 1024.0));
    else if (size >= 1024)
        snprintf(buf, buflen, "%.1f KB", (double)size / 1024.0);
    else
        snprintf(buf, buflen, "%lu B", (unsigned long)size);
}

/* ------------------------------------------------------------------ */
/* Drawing with the embedded font                                      */
/* ------------------------------------------------------------------ */

typedef struct {
    Gui *gui;
    SDL_FRect rects[128];
    int rect_count;
} Pen;

static void pen_begin(Pen *pen, Gui *gui, int r, int g, int b)
{
    pen->gui = gui;
    pen->rect_count = 0;
    SDL_SetRenderDrawColor(gui->renderer, r, g, b, 255);
}

static void pen_flush(Pen *pen)
{
    if (pen->rect_count) {
        SDL_RenderFillRects(pen->gui->renderer, pen->rects, pen->rect_count);
        pen->rect_count = 0;
    }
}

static void pen_char(Pen *pen, int x, int y, unsigned char c)
{
    if (c < FONT_FIRST_CHAR || c > FONT_FIRST_CHAR + FONT_CHAR_COUNT - 1)
        c = '?';
    const unsigned short *glyph = font_glyphs[c - FONT_FIRST_CHAR];
    for (int row = 0; row < FONT_GLYPH_H; row++) {
        unsigned short bits = glyph[row];
        int col = 0;
        while (col < FONT_GLYPH_W) {
            if (!(bits & (1 << (FONT_GLYPH_W - 1 - col)))) {
                col++;
                continue;
            }
            int start = col;
            while (col < FONT_GLYPH_W && (bits & (1 << (FONT_GLYPH_W - 1 - col))))
                col++;
            if (pen->rect_count >= 120)
                pen_flush(pen);
            pen->rects[pen->rect_count].x = (float)(x + start);
            pen->rects[pen->rect_count].y = (float)(y + row);
            pen->rects[pen->rect_count].w = (float)(col - start);
            pen->rects[pen->rect_count].h = 1.0f;
            pen->rect_count++;
        }
    }
    pen_flush(pen);
}

static void pen_text(Pen *pen, int x, int y, const char *text)
{
    for (; *text; text++, x += FONT_GLYPH_W)
        pen_char(pen, x, y, (unsigned char)*text);
}

static int text_width(const char *text)
{
    return (int)strlen(text) * FONT_GLYPH_W;
}

/* Draws as much text as fits in width pixels, appending "..." if cut. */
static void pen_text_clip(Pen *pen, int x, int y, int width, const char *text)
{
    int max_chars = width / FONT_GLYPH_W;
    if ((int)strlen(text) <= max_chars) {
        pen_text(pen, x, y, text);
        return;
    }
    char clipped[MAX_NAME_LEN + 8];
    snprintf(clipped, sizeof(clipped), "%.*s...", max_chars > 3 ? max_chars - 3 : 0, text);
    pen_text(pen, x, y, clipped);
}

static void fill_rect(Gui *gui, int x, int y, int w, int h, int r, int g, int b)
{
    SDL_FRect rect = { (float)x, (float)y, (float)w, (float)h };
    SDL_SetRenderDrawColor(gui->renderer, r, g, b, 255);
    SDL_RenderFillRect(gui->renderer, &rect);
}

static void draw_button(Gui *gui, int x, int y, int w, int h,
                        const char *label, int accent)
{
    fill_rect(gui, x, y, w, h,
              accent ? COL_ACC_R : COL_PANEL_R,
              accent ? COL_ACC_G : COL_PANEL_G,
              accent ? COL_ACC_B : COL_PANEL_B);
    Pen pen;
    pen_begin(&pen, gui, 0x10, 0x14, 0x1A);
    pen_text(&pen, x + (w - text_width(label)) / 2, y + (h - FONT_GLYPH_H) / 2, label);
    pen_flush(&pen);
}

/* ------------------------------------------------------------------ */
/* File browser actions                                                */
/* ------------------------------------------------------------------ */

static void reload_entries(Gui *gui)
{
    gui->entry_count = list_directory(gui->directory, gui->entries, MAX_ENTRIES);
    if (gui->entry_count < 0) {
        gui->entry_count = 0;
        set_message(&gui->xfer, "Cannot read this directory.");
    }
    gui->selected = -1;
    gui->scroll = 0;
}

static void open_directory(Gui *gui, const char *name)
{
    char next[MAX_PATH_LEN];
    path_join(next, sizeof(next), gui->directory, name);
    snprintf(gui->directory, sizeof(gui->directory), "%s", next);
    reload_entries(gui);
}

static void go_up(Gui *gui)
{
    char *sep = NULL;
    for (char *p = gui->directory; *p; p++) {
        if (is_path_sep(*p))
            sep = p;
    }
    if (!sep)
        return;
    *sep = 0;
#ifdef _WIN32
    if (is_drive_root(gui->directory)) {
        size_t len = strlen(gui->directory);
        gui->directory[len] = '\\'; /* "Z:" -> "Z:\"; no parent above a drive root */
        gui->directory[len + 1] = 0;
    }
#else
    if (gui->directory[0] == 0) {
        gui->directory[0] = '/'; /* "/foo" -> "/" (the tail must go too) */
        gui->directory[1] = 0;
    }
#endif
    reload_entries(gui);
}

static const Entry *selected_entry(Gui *gui)
{
    if (gui->selected < 0 || gui->selected >= gui->entry_count)
        return NULL;
    return &gui->entries[gui->selected];
}

/* ------------------------------------------------------------------ */
/* Sending                                                             */
/* ------------------------------------------------------------------ */

static int worker_thread(void *arg)
{
    SendJob *job = (SendJob *)arg;
    XferState *state = job->state;
    PollinatorCallbacks callbacks = { progress_callback, status_callback };
    char err[256] = { 0 };

    SDL_LockMutex(state->lock);
    state->state = XFER_BUSY;
    state->sent = 0;
    state->total = job->size;
    snprintf(state->message, sizeof(state->message), "Connecting to %s:%d...",
             job->address, job->port);
    SDL_UnlockMutex(state->lock);

    int ok = pollinator_send(job->address, job->port, job->path, job->name,
                             job->size, &callbacks, state, err, sizeof(err));
    if (ok == 0) {
        SDL_LockMutex(state->lock);
        state->state = XFER_DONE;
        snprintf(state->message, sizeof(state->message),
                 "K2 saved and verified %s", job->name);
        SDL_UnlockMutex(state->lock);
    } else {
        SDL_LockMutex(state->lock);
        state->state = XFER_ERROR;
        snprintf(state->message, sizeof(state->message), "%s", err);
        SDL_UnlockMutex(state->lock);
    }
    free(job);
    return 0;
}

static void start_send(Gui *gui)
{
    SDL_LockMutex(gui->xfer.lock);
    int busy = gui->xfer.state == XFER_BUSY;
    SDL_UnlockMutex(gui->xfer.lock);
    if (busy)
        return;

    const Entry *entry = selected_entry(gui);
    if (!entry || entry->is_dir) {
        set_message(&gui->xfer, "Select a file to send first.");
        return;
    }
    if (gui->address[0] == 0) {
        set_message(&gui->xfer, "Enter the K2's IP address first.");
        gui->focus = 0;
        return;
    }
    int port = atoi(gui->port);
    if (port < 1 || port > 65535) {
        set_message(&gui->xfer, "The port must be between 1 and 65535.");
        gui->focus = 1;
        return;
    }

    char path[MAX_PATH_LEN];
    path_join(path, sizeof(path), gui->directory, entry->name);

    char name_err[128];
    if (pollinator_check_name(entry->name, name_err, sizeof(name_err)) != 0) {
        char message[256];
        snprintf(message, sizeof(message), "Cannot send: %s", name_err);
        set_message(&gui->xfer, message);
        return;
    }

    uint64_t size = 0;
    if (platform_file_size(path, &size) != 0) {
        set_message(&gui->xfer, "Cannot read the size of that file.");
        return;
    }

    SendJob *job = (SendJob *)calloc(1, sizeof(SendJob));
    if (!job) {
        set_message(&gui->xfer, "Out of memory.");
        return;
    }
    snprintf(job->address, sizeof(job->address), "%s", gui->address);
    job->port = port;
    snprintf(job->path, sizeof(job->path), "%s", path);
    snprintf(job->name, sizeof(job->name), "%s", entry->name);
    job->size = size;
    job->state = &gui->xfer;

    if (!SDL_CreateThread(worker_thread, "pollinator-send", job)) {
        char message[256];
        snprintf(message, sizeof(message), "Cannot start the transfer: %s",
                 SDL_GetError());
        set_message(&gui->xfer, message);
        free(job);
    }
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

static int point_in(int px, int py, int x, int y, int w, int h)
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

static void list_row_at(Gui *gui, float my)
{
    if (my < LIST_Y || my >= LIST_Y + gui->visible_rows * ROW_H)
        return;
    int row = (int)((my - LIST_Y) / ROW_H);
    int index = gui->scroll + row;
    if (index >= 0 && index < gui->entry_count)
        gui->selected = index;
}

static void open_selected(Gui *gui)
{
    const Entry *entry = selected_entry(gui);
    if (entry && entry->is_dir)
        open_directory(gui, entry->name);
}

static void handle_click(Gui *gui, float mx, float my)
{
    if (my < TOP_Y + FIELD_H) {
        if (point_in((int)mx, (int)my, ADDR_X, TOP_Y, ADDR_W, FIELD_H)) {
            gui->focus = 0;
        } else if (point_in((int)mx, (int)my, PORT_X, TOP_Y, PORT_W, FIELD_H)) {
            gui->focus = 1;
        } else if (point_in((int)mx, (int)my, SEND_X, TOP_Y, SEND_W, FIELD_H)) {
            gui->focus = -1;
            start_send(gui);
        } else if (point_in((int)mx, (int)my, CLOSE_X, TOP_Y, CLOSE_W, FIELD_H)) {
            g_running = 0;
        } else {
            gui->focus = -1;
        }
        return;
    }
    if (point_in((int)mx, (int)my, PAD, PATHBAR_Y, UP_W, PATHBAR_H)) {
        go_up(gui);
        return;
    }

    /* In the list: click selects, a second click within 400 ms opens. */
    int old_selected = gui->selected;
    list_row_at(gui, my);
    if (gui->selected >= 0) {
        Uint32 now = SDL_GetTicks();
        int row = (int)((my - LIST_Y) / ROW_H);
        if (gui->selected == old_selected && now - gui->last_click_ms < 400
            && row == gui->last_click_row) {
            open_selected(gui);
            gui->last_click_ms = 0;
        } else {
            gui->last_click_ms = now;
            gui->last_click_row = row;
        }
        gui->focus = -1;
    }
}

static void scroll_list(Gui *gui, int lines)
{
    int max_scroll = gui->entry_count - gui->visible_rows;
    if (max_scroll < 0)
        max_scroll = 0;
    gui->scroll += lines;
    if (gui->scroll < 0)
        gui->scroll = 0;
    if (gui->scroll > max_scroll)
        gui->scroll = max_scroll;
}

static void handle_key(Gui *gui, SDL_Scancode key, int repeat)
{
    switch (key) {
    case SDL_SCANCODE_ESCAPE:
        g_running = 0;
        break;
    case SDL_SCANCODE_TAB:
        gui->focus = (gui->focus + 1) % 2;
        break;
    case SDL_SCANCODE_BACKSPACE:
        if (gui->focus == 0 && gui->address[0])
            gui->address[strlen(gui->address) - 1] = 0;
        else if (gui->focus == 1 && gui->port[0])
            gui->port[strlen(gui->port) - 1] = 0;
        break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: {
        const Entry *entry = selected_entry(gui);
        if (entry && entry->is_dir)
            open_directory(gui, entry->name);
        else if (entry)
            start_send(gui);
        break;
    }
    case SDL_SCANCODE_UP:
        if (!repeat && gui->selected > 0) {
            gui->selected--;
            if (gui->selected < gui->scroll)
                gui->scroll = gui->selected;
        }
        break;
    case SDL_SCANCODE_DOWN:
        if (!repeat && gui->selected < gui->entry_count - 1) {
            gui->selected++;
            if (gui->selected >= gui->scroll + gui->visible_rows)
                gui->scroll = gui->selected - gui->visible_rows + 1;
        }
        break;
    case SDL_SCANCODE_PAGEUP:
        scroll_list(gui, -gui->visible_rows);
        break;
    case SDL_SCANCODE_PAGEDOWN:
        scroll_list(gui, gui->visible_rows);
        break;
    case SDL_SCANCODE_HOME:
        gui->scroll = 0;
        break;
    case SDL_SCANCODE_END:
        gui->scroll = gui->entry_count > gui->visible_rows
                          ? gui->entry_count - gui->visible_rows : 0;
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Rendering                                                           */
/* ------------------------------------------------------------------ */

static void draw_field(Gui *gui, int x, int y, int w, const char *text, int focused)
{
    fill_rect(gui, x, y, w, FIELD_H, COL_PANEL_R, COL_PANEL_G, COL_PANEL_B);
    if (focused) {
        fill_rect(gui, x - 2, y - 2, w + 4, 2, COL_ACC_R, COL_ACC_G, COL_ACC_B);
        fill_rect(gui, x - 2, y + FIELD_H, w + 4, 2, COL_ACC_R, COL_ACC_G, COL_ACC_B);
        fill_rect(gui, x - 2, y - 2, 2, FIELD_H + 4, COL_ACC_R, COL_ACC_G, COL_ACC_B);
        fill_rect(gui, x + w, y - 2, 2, FIELD_H + 4, COL_ACC_R, COL_ACC_G, COL_ACC_B);
    }
    Pen pen;
    pen_begin(&pen, gui, COL_TEXT_R, COL_TEXT_G, COL_TEXT_B);
    pen_text_clip(&pen, x + 8, y + (FIELD_H - FONT_GLYPH_H) / 2, w - 16, text);
    pen_flush(&pen);
}

static void render(Gui *gui)
{
    SDL_SetRenderDrawColor(gui->renderer, COL_BG_R, COL_BG_G, COL_BG_B, 255);
    SDL_RenderClear(gui->renderer);

    Pen pen;

    /* Top bar: title, address, port, send. */
    pen_begin(&pen, gui, COL_TEXT_R, COL_TEXT_G, COL_TEXT_B);
    pen_text(&pen, ADDR_LABEL_X, TOP_Y + 4, "Address");
    pen_flush(&pen);
    draw_field(gui, ADDR_X, TOP_Y, ADDR_W, gui->address, gui->focus == 0);
    pen_begin(&pen, gui, COL_DIM_R, COL_DIM_G, COL_DIM_B);
    pen_text(&pen, PORT_LABEL_X, TOP_Y + 4, "Port");
    pen_flush(&pen);
    draw_field(gui, PORT_X, TOP_Y, PORT_W, gui->port, gui->focus == 1);

    SDL_LockMutex(gui->xfer.lock);
    int busy = gui->xfer.state == XFER_BUSY;
    SDL_UnlockMutex(gui->xfer.lock);
    draw_button(gui, SEND_X, TOP_Y, SEND_W, FIELD_H,
                busy ? "SENDING" : "SEND", !busy);
    draw_button(gui, CLOSE_X, TOP_Y, CLOSE_W, FIELD_H, "CLOSE", 1);

    /* Path bar. */
    draw_button(gui, PAD, PATHBAR_Y, UP_W, PATHBAR_H, "UP", 1);
    pen_begin(&pen, gui, COL_DIM_R, COL_DIM_G, COL_DIM_B);
    pen_text_clip(&pen, PAD + UP_W + 12, PATHBAR_Y + 2,
                  WIN_W - PAD * 2 - UP_W - 12, gui->directory);
    pen_flush(&pen);

    /* File list. */
    int list_x = PAD;
    int list_w = WIN_W - PAD * 2;
    fill_rect(gui, list_x, LIST_Y, list_w, gui->visible_rows * ROW_H,
              COL_PANEL_R, COL_PANEL_G, COL_PANEL_B);
    for (int row = 0; row < gui->visible_rows; row++) {
        int index = gui->scroll + row;
        if (index >= gui->entry_count)
            break;
        const Entry *entry = &gui->entries[index];
        int y = LIST_Y + row * ROW_H;
        if (index == gui->selected)
            fill_rect(gui, list_x, y, list_w, ROW_H,
                      COL_SEL_R, COL_SEL_G, COL_SEL_B);

        char label[MAX_NAME_LEN + 8];
        if (entry->is_dir)
            snprintf(label, sizeof(label), "%s/", entry->name);
        else
            snprintf(label, sizeof(label), "%s", entry->name);

        pen_begin(&pen, gui,
                  entry->is_dir ? COL_DIR_R : COL_TEXT_R,
                  entry->is_dir ? COL_DIR_G : COL_TEXT_G,
                  entry->is_dir ? COL_DIR_B : COL_TEXT_B);
        pen_text_clip(&pen, list_x + 12, y + (ROW_H - FONT_GLYPH_H) / 2,
                      list_w - 150, label);
        pen_flush(&pen);

        if (!entry->is_dir) {
            char size_text[32];
            format_size(entry->size, size_text, sizeof(size_text));
            int tw = text_width(size_text);
            pen_begin(&pen, gui, COL_DIM_R, COL_DIM_G, COL_DIM_B);
            pen_text(&pen, list_x + list_w - tw - 12,
                     y + (ROW_H - FONT_GLYPH_H) / 2, size_text);
            pen_flush(&pen);
        }
    }

    /* Status line and progress bar. */
    SDL_LockMutex(gui->xfer.lock);
    int state = gui->xfer.state;
    uint64_t sent = gui->xfer.sent;
    uint64_t total = gui->xfer.total;
    char message[256];
    snprintf(message, sizeof(message), "%s", gui->xfer.message);
    SDL_UnlockMutex(gui->xfer.lock);

    int r = COL_TEXT_R, g = COL_TEXT_G, b = COL_TEXT_B;
    if (state == XFER_ERROR) {
        r = COL_ERR_R; g = COL_ERR_G; b = COL_ERR_B;
    } else if (state == XFER_DONE) {
        r = COL_OK_R; g = COL_OK_G; b = COL_OK_B;
    } else if (state == XFER_IDLE && message[0] == 0) {
        snprintf(message, sizeof(message),
                 "Pick a file and press SEND. The K2 shows READY TO RECEIVE");
        r = COL_DIM_R; g = COL_DIM_G; b = COL_DIM_B;
    }
    pen_begin(&pen, gui, r, g, b);
    pen_text_clip(&pen, PAD, STATUS_Y, WIN_W - PAD * 2, message);
    pen_flush(&pen);

    fill_rect(gui, PAD, BAR_Y, WIN_W - PAD * 2, BAR_H,
              COL_PANEL_R, COL_PANEL_G, COL_PANEL_B);
    if (state == XFER_BUSY && total > 0) {
        int width = (int)((double)sent / (double)total * (WIN_W - PAD * 2));
        if (width > WIN_W - PAD * 2)
            width = WIN_W - PAD * 2;
        fill_rect(gui, PAD, BAR_Y, width, BAR_H,
                  COL_ACC_R, COL_ACC_G, COL_ACC_B);
    }

    SDL_RenderPresent(gui->renderer);
}

/* ------------------------------------------------------------------ */
/* CLI mode: pollinator-gui --send ADDRESS PORT FILE [--name NAME]    */
/* ------------------------------------------------------------------ */

static uint64_t cli_last_report;

static void cli_progress(uint64_t sent, uint64_t total, void *user)
{
    (void)user;
    if (sent - cli_last_report >= 128 * 1024 || sent == total) {
        printf("Sent %lu of %lu bytes\n", (unsigned long)sent, (unsigned long)total);
        fflush(stdout);
        cli_last_report = sent;
    }
}

static void cli_status(const char *message, void *user)
{
    (void)user;
    printf("%s\n", message);
    fflush(stdout);
}

static int cli_send(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "usage: %s --send ADDRESS PORT FILE [--name NAME]\n", argv[0]);
        return 2;
    }
    const char *address = argv[2];
    int port = atoi(argv[3]);
    const char *path = argv[4];
    const char *name = NULL;
    if (argc >= 7 && strcmp(argv[5], "--name") == 0)
        name = argv[6];
    if (!name) {
        const char *slash = strrchr(path, '/');
        const char *backslash = strrchr(path, '\\');
        const char *base = slash > backslash ? slash : backslash;
        name = base ? base + 1 : path;
    }
    if (port < 1 || port > 65535) {
        fprintf(stderr, "The port must be between 1 and 65535\n");
        return 2;
    }

    uint64_t size = 0;
    if (platform_file_size(path, &size) != 0) {
        fprintf(stderr, "Cannot read %s\n", path);
        return 1;
    }
    char name_err[128];
    if (pollinator_check_name(name, name_err, sizeof(name_err)) != 0) {
        fprintf(stderr, "Invalid name: %s\n", name_err);
        return 1;
    }

    char err[256] = { 0 };
    PollinatorCallbacks callbacks = { cli_progress, cli_status };
    printf("Sending %s (%lu bytes) to %s:%d\n", name, (unsigned long)size,
           address, port);
    int ok = pollinator_send(address, port, path, name, size, &callbacks,
                             NULL, err, sizeof(err));
    if (ok != 0) {
        fprintf(stderr, "Transfer failed: %s\n", err);
        return 1;
    }
    printf("K2 saved and verified %s\n", name);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Offscreen render test: --render-test FILE.bmp draws one frame with  */
/* the software renderer and saves it, for layout checks without a     */
/* visible window.                                                     */
/* ------------------------------------------------------------------ */

static int save_bmp(SDL_Surface *src, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    int rowbytes = (src->w * 3 + 3) & ~3;
    unsigned int filesize = 54 + (unsigned int)rowbytes * src->h;
    unsigned char hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    hdr[2] = (unsigned char)(filesize & 0xFF);
    hdr[3] = (unsigned char)((filesize >> 8) & 0xFF);
    hdr[4] = (unsigned char)((filesize >> 16) & 0xFF);
    hdr[5] = (unsigned char)((filesize >> 24) & 0xFF);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (unsigned char)(src->w & 0xFF);
    hdr[19] = (unsigned char)((src->w >> 8) & 0xFF);
    hdr[20] = (unsigned char)((src->w >> 16) & 0xFF);
    hdr[21] = (unsigned char)((src->w >> 24) & 0xFF);
    hdr[22] = (unsigned char)(src->h & 0xFF);
    hdr[23] = (unsigned char)((src->h >> 8) & 0xFF);
    hdr[24] = (unsigned char)((src->h >> 16) & 0xFF);
    hdr[25] = (unsigned char)((src->h >> 24) & 0xFF);
    hdr[26] = 1;
    hdr[28] = 24;
    fwrite(hdr, 1, 54, f);

    unsigned char *row = (unsigned char *)malloc((size_t)rowbytes);
    for (int y = src->h - 1; y >= 0; y--) {
        for (int x = 0; x < src->w; x++) {
            Uint8 r, g, b, a;
            SDL_ReadSurfacePixel(src, x, y, &r, &g, &b, &a);
            row[x * 3 + 0] = b;
            row[x * 3 + 1] = g;
            row[x * 3 + 2] = r;
        }
        if (rowbytes > src->w * 3)
            memset(row + src->w * 3, 0, (size_t)rowbytes - src->w * 3);
        fwrite(row, 1, (size_t)rowbytes, f);
    }
    free(row);
    fclose(f);
    return 0;
}

static int render_test(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s --render-test FILE.bmp\n", argv[0]);
        return 2;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    Gui gui;
    memset(&gui, 0, sizeof(gui));
    gui.focus = 0;
    gui.visible_rows = LIST_H / ROW_H;
    gui.entries = (Entry *)calloc((size_t)MAX_ENTRIES, sizeof(Entry));
    if (!gui.entries) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    snprintf(gui.address, sizeof(gui.address), "192.168.68.110");
    snprintf(gui.port, sizeof(gui.port), "%d", POLLINATOR_DEFAULT_PORT);
    gui.xfer.lock = SDL_CreateMutex();
    if (!gui.xfer.lock) {
        fprintf(stderr, "SDL_CreateMutex failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    if (platform_getcwd(gui.directory, sizeof(gui.directory)) != 0)
        snprintf(gui.directory, sizeof(gui.directory), ".");
    reload_entries(&gui);
    if (gui.entry_count > 1)
        gui.selected = 1;

    SDL_Surface *surface =
        SDL_CreateSurface(WIN_W, WIN_H, SDL_PIXELFORMAT_RGBA32);
    if (!surface) {
        fprintf(stderr, "SDL_CreateSurface failed: %s\n", SDL_GetError());
        free(gui.entries);
        SDL_DestroyMutex(gui.xfer.lock);
        SDL_Quit();
        return 1;
    }
    gui.renderer = SDL_CreateSoftwareRenderer(surface);
    if (!gui.renderer) {
        fprintf(stderr, "SDL_CreateSoftwareRenderer failed: %s\n", SDL_GetError());
        free(gui.entries);
        SDL_DestroySurface(surface);
        SDL_DestroyMutex(gui.xfer.lock);
        SDL_Quit();
        return 1;
    }
    render(&gui);
    int rc = save_bmp(surface, argv[2]);
    printf(rc == 0 ? "wrote %s\n" : "cannot write %s\n", argv[2]);
    SDL_DestroyRenderer(gui.renderer);
    SDL_DestroySurface(surface);
    free(gui.entries);
    SDL_DestroyMutex(gui.xfer.lock);
    SDL_Quit();
    return rc == 0 ? 0 : 1;
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--render-test") == 0)
        return render_test(argc, argv);
#ifdef _WIN32
    if (argc > 1 && strcmp(argv[1], "--send") == 0) {
        /* Give scripted runs a console even in a GUI-subsystem build. */
        AllocConsole();
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
#endif
    if (argc > 1 && strcmp(argv[1], "--send") == 0)
        return cli_send(argc, argv);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    Gui gui;
    memset(&gui, 0, sizeof(gui));
    gui.selected = -1;
    gui.focus = 0;
    gui.visible_rows = LIST_H / ROW_H;
    gui.entries = (Entry *)calloc((size_t)MAX_ENTRIES, sizeof(Entry));
    if (!gui.entries) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    snprintf(gui.address, sizeof(gui.address), "192.168.68.110");
    snprintf(gui.port, sizeof(gui.port), "%d", POLLINATOR_DEFAULT_PORT);
    gui.xfer.lock = SDL_CreateMutex();
    if (!gui.xfer.lock) {
        fprintf(stderr, "SDL_CreateMutex failed: %s\n", SDL_GetError());
        free(gui.entries);
        return 1;
    }

    gui.window = SDL_CreateWindow("Pollinator Sender", WIN_W, WIN_H, 0);
    if (!gui.window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        free(gui.entries);
        SDL_DestroyMutex(gui.xfer.lock);
        return 1;
    }
    gui.renderer = SDL_CreateRenderer(gui.window, NULL);
    if (!gui.renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        free(gui.entries);
        SDL_DestroyWindow(gui.window);
        SDL_DestroyMutex(gui.xfer.lock);
        return 1;
    }
    SDL_StartTextInput(gui.window);

    if (platform_getcwd(gui.directory, sizeof(gui.directory)) != 0)
        snprintf(gui.directory, sizeof(gui.directory), ".");
    reload_entries(&gui);

    Uint32 last_frame = SDL_GetTicks();
    while (g_running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                g_running = 0;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (event.button.button == SDL_BUTTON_LEFT)
                    handle_click(&gui, event.button.x, event.button.y);
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                scroll_list(&gui, event.wheel.y > 0 ? -3 : 3);
                break;
            case SDL_EVENT_KEY_DOWN:
                handle_key(&gui, event.key.scancode, event.key.repeat);
                break;
            case SDL_EVENT_TEXT_INPUT:
                if (gui.focus == 0) {
                    size_t len = strlen(gui.address);
                    if (len + strlen(event.text.text) < sizeof(gui.address))
                        snprintf(gui.address + len, sizeof(gui.address) - len,
                                 "%s", event.text.text);
                } else if (gui.focus == 1) {
                    size_t len = strlen(gui.port);
                    if (len + strlen(event.text.text) < sizeof(gui.port))
                        snprintf(gui.port + len, sizeof(gui.port) - len,
                                 "%s", event.text.text);
                }
                break;
            default:
                break;
            }
        }

        render(&gui);

        /* ~30 fps is plenty for this UI. */
        Uint32 now = SDL_GetTicks();
        if (now - last_frame < 33)
            SDL_Delay(last_frame + 33 - now);
        last_frame = SDL_GetTicks();
    }

    SDL_DestroyRenderer(gui.renderer);
    SDL_DestroyWindow(gui.window);
    free(gui.entries);
    SDL_DestroyMutex(gui.xfer.lock);
    SDL_Quit();
    return 0;
}