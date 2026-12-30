#include <k2.h>
#include <string.h>

#include "fat_ops.h"
#include "pgz.h"

#define ENTRY_LIMIT 8192
#define PATH_CAP 256
#define NAME_CAP 53
#define FIRST_ROW 7
#define ROWS 44

// k2flat text mode uses two 80-column planes with 16-bit cells.
#define TEXT_PLANE 0x100000ul
#define COLOR_PLANE 0x105000ul
#define TEXT_ROW_BYTES 160

enum Color { BLACK = 0, BLUE = 7, WHITE = 3, CYAN = 1, YELLOW = 6, GRAY = 8 };
enum Action { NONE, OPEN, PARENT, MKDIR, COPY, MOVE, RENAME, DELETE, REFRESH, QUIT };

static const struct Button {
    char x;
    const char *label;
    enum Action action;
} buttons[] = {
    {2, " Open ", OPEN}, {9, " Parent ", PARENT}, {18, " New folder ", MKDIR},
    {31, " Copy ", COPY}, {38, " Move ", MOVE}, {45, " Rename ", RENAME},
    {54, " Delete ", DELETE}, {63, " Refresh ", REFRESH}, {73, " Quit ", QUIT}
};

static far_t listing, order;
static unsigned count, selected, top;
static bool mounted;
static bool running = true;
static enum Action dialog;
static K2DirEntry target;
static char path[PATH_CAP] = "/";
static char field[PATH_CAP];
static unsigned length;
static char status[79];

static void bar(char row, char fg, char bg, const char *label)
{
    text_color(fg, bg);
    text_goto(0, row);
    static const char spaces[] =
        "                                        "
        "                                        ";
    text_print(spaces);
    text_goto(1, row);
    for (char i = 0; i < 78 && label[i]; i++)
        text_char(label[i]);
}

static void message(const char *label)
{
    strcpy(status, label);
}

static void disk_error(const char *action)
{
    char error = file_error();
    if (error == FM_DEST_EXISTS)
        message("That name is already in use in the destination folder.");
    else
        sprintf(status, "%s failed (SD error %u).", action, (unsigned)error);
}

static void entry_at(unsigned index, K2DirEntry *entry)
{
    unsigned slot;
    far_read(&slot, order + index * 2ul, sizeof(slot));
    far_read(entry, listing + slot * (unsigned long)sizeof(*entry), sizeof(*entry));
}

static bool is_dot(const K2DirEntry *entry)
{
    return entry->name[0] == '.' && (entry->length == 1 ||
           (entry->length == 2 && entry->name[1] == '.'));
}

static void refresh(void)
{
    count = selected = top = 0;
    if (!mounted)
    {
        mounted = init_sd();
        if (!mounted)
        {
            disk_error("Mount");
            return;
        }
        strcpy(path, "/");
    }

    unsigned slots = load_dir(listing, ENTRY_LIMIT * 64ul);
    if (!slots && file_error())
    {
        disk_error("List directory");
        return;
    }
    K2DirEntry entry;
    for (char pass = 0; pass < 2; pass++)
        for (unsigned i = 0; i < slots; i++)
        {
            far_read(&entry, listing + i * 64ul, sizeof(entry));
            if (!is_dot(&entry) && ((entry.attr & K2_DIR_FOLDER) != 0) == (pass == 0))
            {
                far_write(order + count * 2ul, &i, sizeof(i));
                count++;
            }
        }
}

static void draw_row(unsigned row)
{
    unsigned index = top + row;
    if (index >= count)
    {
        bar(FIRST_ROW + row, WHITE, BLACK,
            !count && row == 0 && !status[0] ? "This folder is empty." : "");
        return;
    }
    K2DirEntry entry;
    entry_at(index, &entry);
    for (unsigned i = 0; entry.name[i]; i++)
        if (entry.name[i] < ' ' || entry.name[i] >= 127)
            entry.name[i] = '?';
    bool folder = (entry.attr & K2_DIR_FOLDER) != 0;
    text_color(folder ? CYAN : WHITE, index == selected ? BLUE : BLACK);
    text_goto(0, FIRST_ROW + row);
    printf("  %c %-54s ", index == selected ? '>' : ' ', entry.name);
    if (folder)
        printf("%15s", "<DIR>");
    else
        printf("%15lu", entry.size);
    text_print("      ");
}

static void draw_position(void)
{
    text_color(WHITE, BLACK);
    text_goto(55, 52);
    printf("%u of %u          ", count ? selected + 1 : 0, count);
}

static void draw_list(void)
{
    if (selected < top)
        top = selected;
    if (selected >= top + ROWS)
        top = selected - ROWS + 1;
    for (unsigned row = 0; row < ROWS; row++)
        draw_row(row);
}

static void scroll_one_row(bool down)
{
    far_t text = TEXT_PLANE + FIRST_ROW * TEXT_ROW_BYTES;
    far_t color = COLOR_PLANE + FIRST_ROW * TEXT_ROW_BYTES;
    unsigned bytes = (ROWS - 1) * TEXT_ROW_BYTES;

    if (down)
    {
        far_copy(text, text + TEXT_ROW_BYTES, bytes);
        far_copy(color, color + TEXT_ROW_BYTES, bytes);
    }
    else
    {
        // far_copy moves forward. Copy bottom to top when shifting rows down.
        for (unsigned offset = bytes; offset; offset -= TEXT_ROW_BYTES)
        {
            far_copy(text + offset, text + offset - TEXT_ROW_BYTES, TEXT_ROW_BYTES);
            far_copy(color + offset, color + offset - TEXT_ROW_BYTES, TEXT_ROW_BYTES);
        }
    }
}

static void highlight(unsigned row, bool active)
{
    unsigned offset = (FIRST_ROW + row) * TEXT_ROW_BYTES;
    far_t color = COLOR_PLANE + offset;
    static char cells[TEXT_ROW_BYTES];
    char fg = far_peek(color + 1);
    char bg = active ? BLUE : BLACK;

    for (unsigned i = 0; i < TEXT_ROW_BYTES; i += 2)
    {
        cells[i] = bg;
        cells[i + 1] = fg;
    }
    far_write(color, cells, sizeof(cells));
    far_poke(TEXT_PLANE + offset + 4, active ? '>' : ' ');
}

static void draw_selection(unsigned previous)
{
    if (previous == selected)
        return;
    if (selected + 1 == top || selected == top + ROWS)
    {
        bool down = selected > previous;
        scroll_one_row(down);
        top = down ? top + 1 : top - 1;
        draw_row(selected - top);
    }
    else if (selected < top || selected >= top + ROWS)
    {
        draw_list();
        draw_position();
        return;
    }
    else
        highlight(selected - top, true);
    if (previous >= top && previous < top + ROWS)
        highlight(previous - top, false);
    draw_position();
}

static void draw(void)
{
    bar(0, WHITE, BLUE, "WILDBITS K2  /  FILE MANAGER");
    bar(2, CYAN, BLACK, path);
    bar(4, WHITE, BLACK, "");
    for (unsigned i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
    {
        text_goto(buttons[i].x, 4);
        text_color(WHITE, BLUE);
        text_print(buttons[i].label);
    }
    bar(6, CYAN, BLACK, "    NAME                                                     TYPE / BYTES");

    draw_list();
    bar(52, WHITE, BLACK, " [ Page up ] [ Page down ]");
    draw_position();
    bar(55, YELLOW, BLACK, status);
    bar(58, GRAY, BLACK, "Enter Open  Backspace Parent  N New  C Copy  M Move  F2 Rename  D Delete");
}

static void draw_field(void)
{
    unsigned offset = length > 73 ? length - 73 : 0;
    bar(53, WHITE, BLUE, "");
    text_goto(2, 53);
    text_print(field + offset);
    text_char('_');
}

static void draw_dialog(void)
{
    const char *title = dialog == MKDIR ? "New folder name" :
                        dialog == COPY ? "Copy to a filename or path" :
                        dialog == MOVE ? "Move to a filename or path" :
                        dialog == RENAME ? "Rename in this folder" : "Delete this file?";
    bar(52, WHITE, BLUE, title);
    if (dialog == DELETE)
        bar(53, YELLOW, BLACK, target.name);
    else
        draw_field();
    bar(55, YELLOW, BLACK, status);
    bar(58, WHITE, BLACK, " [ OK ]  [ Cancel ]                        Enter confirms    Escape cancels");
}

static void navigate(const char *name)
{
    if (name[0] == '.' && name[1] == '.' && !name[2])
    {
        unsigned end = strlen(path);
        if (end == 1)
            return;
        if (!change_dir(".."))
        {
            disk_error("Open parent");
            return;
        }
        while (path[--end] != '/')
            ;
        path[end ? end : 1] = 0;
    }
    else
    {
        unsigned end = strlen(path);
        if (end + strlen(name) + 1 >= sizeof(path))
        {
            message("This path is too long.");
            return;
        }
        if (!change_dir(name))
        {
            disk_error("Open folder");
            return;
        }
        if (end > 1)
            path[end++] = '/';
        strcpy(path + end, name);
    }
    refresh();
}

static void submit(void)
{
    enum Action action = dialog;
    dialog = NONE;
    message("");
    if (action == DELETE)
    {
        if (fm_check_entry(&target) && delete_file(target.name))
            message("File deleted.");
        else
            disk_error("Delete");
    }
    else if (action == MKDIR)
    {
        if (fm_mkdir(field))
            message("Folder created.");
        else
            disk_error("Create folder");
    }
    else if (action == RENAME)
    {
        if (fm_rename(&target, field))
            message(target.attr & K2_DIR_FOLDER ? "Folder renamed." : "File renamed.");
        else
            disk_error("Rename");
    }
    else
    {
        char *name = strrchr(field, '/');
        const char *folder = ".";
        if (name)
        {
            *name++ = 0;
            folder = field[0] ? field : "/";
        }
        else
            name = field;

        bar(55, YELLOW, BLACK, action == MOVE ? "Moving file..." : "Copying file...");
        if (!fm_copy(&target, folder, name))
            disk_error(action == MOVE ? "Move copy" : "Copy");
        else if (action == COPY)
            message("File copied.");
        else if (fm_check_entry(&target) && delete_file(target.name))
            message("File moved.");
        else
            disk_error("Destination saved. Removing the source");
    }
    refresh();
}

static bool is_pgz(const char *name)
{
    unsigned length = strlen(name);
    if (length < 5)
        return false;
    const char *ext = name + length - 4;
    return ext[0] == '.' && (ext[1] | 0x20) == 'p' &&
           (ext[2] | 0x20) == 'g' && (ext[3] | 0x20) == 'z';
}

static void act(enum Action action)
{
    message("");
    if (action == QUIT)
        running = false;
    else if (action == REFRESH)
        refresh();
    else if (!mounted)
        message("Use Refresh to mount the SD card.");
    else if (action == PARENT)
        navigate("..");
    else if (action == MKDIR)
    {
        field[0] = 0;
        length = 0;
        dialog = action;
    }
    else if (count)
    {
        entry_at(selected, &target);
        if (target.reserved)
            message("This entry exceeds k2flat's 52-character name limit.");
        else if (action == OPEN)
        {
            if (target.attr & K2_DIR_FOLDER)
            {
                if (fm_check_entry(&target))
                    navigate(target.name);
                else
                    disk_error("Open folder");
            }
            else if (!is_pgz(target.name))
                message("Choose a folder or a PGZ program to open.");
            else if (!fm_check_entry(&target))
                disk_error("Open PGZ");
            else
            {
                bar(55, YELLOW, BLACK, "Loading PGZ...");
                const char *error = pgz_launch(target.name, listing);
                refresh();
                message(error);
            }
        }
        else if (action != RENAME && (target.attr & K2_DIR_FOLDER))
            message("Choose a file for this action.");
        else if (action != COPY && (target.attr & K2_DIR_READ_ONLY))
            message("The selected entry is read-only.");
        else
        {
            field[0] = 0;
            length = 0;
            dialog = action;
            if (action == COPY || action == MOVE)
                message("Use a new name, or a path such as /WORK/NEW.TXT.");
            else if (action == RENAME)
                message(target.name);
        }
    }
}

static void shift_selection(int delta)
{
    long next = (long)selected + delta;
    if (next < 0)
        next = 0;
    if (count && (unsigned long)next >= count)
        next = count - 1;
    selected = count ? (unsigned)next : 0;
}

static void click(char x, char y)
{
    if (y == 4)
    {
        for (unsigned i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
            if (x >= buttons[i].x && x < buttons[i].x + strlen(buttons[i].label))
            {
                act(buttons[i].action);
                break;
            }
    }
    else if (y >= FIRST_ROW && y < FIRST_ROW + ROWS && top + y - FIRST_ROW < count)
    {
        static unsigned last_frame, last_entry;
        static bool clicked_entry;
        unsigned index = top + y - FIRST_ROW;
        unsigned now = frame_count();
        selected = index;
        if (clicked_entry && last_entry == index && (unsigned)(now - last_frame) < 22)
        {
            clicked_entry = false;
            act(OPEN);
        }
        else
        {
            clicked_entry = true;
            last_entry = index;
            last_frame = now;
        }
    }
    else if (y == 52 && x < 27)
        shift_selection(x < 13 ? -ROWS : ROWS);
}

static void key_action(char key)
{
    switch (key)
    {
    case K2_CH_UP: shift_selection(-1); break;
    case K2_CH_DOWN: shift_selection(1); break;
    case K2_CH_LEFT: shift_selection(-ROWS); break;
    case K2_CH_RIGHT: shift_selection(ROWS); break;
    case K2_CH_HOME: selected = 0; break;
    case K2_CH_RETURN: act(OPEN); break;
    case K2_CH_BACKSPACE: act(PARENT); break;
    case 'n': case 'N': act(MKDIR); break;
    case 'c': case 'C': act(COPY); break;
    case 'm': case 'M': act(MOVE); break;
    case K2_CH_F2: act(RENAME); break;
    case 'd': case 'D': case K2_CH_DELETE: act(DELETE); break;
    case 'r': case 'R': act(REFRESH); break;
    case 'q': case 'Q': case K2_CH_STOP: act(QUIT); break;
    }
}

static char repeat_arrow(char key)
{
    static char held, delay;
    bool up = key_down(K2_KEY_UP);
    bool down = key_down(K2_KEY_DOWN);
    char arrow = (dialog || up == down) ? 0 : up ? K2_CH_UP : K2_CH_DOWN;

    if (arrow != held)
    {
        held = arrow;
        delay = 18;
    }
    else if (held && --delay == 0)
    {
        delay = 4;
        if (!key)
            return held;
    }
    return key;
}

int main(void)
{
    init_text();
    init_input();
    mouse_show(true);
    mouse_use_wheel(true);
    listing = sram_alloc(ENTRY_LIMIT * 64ul);
    // The listing uses the SRAM pool. Keep its index in graphics RAM.
    order = gfx_alloc(ENTRY_LIMIT * 2ul);
    if (!listing || !order)
    {
        bar(55, YELLOW, BLACK, "Unable to allocate the directory list.");
        while (true)
            wait_frame();
    }
    refresh();
    draw();

    while (running)
    {
        wait_frame();
        input_update();
        char key = repeat_arrow(key_get());
        bool pressed = mouse_clicked(K2_MOUSE_LEFT);
        char x = mouse_x() / 4;
        char y = mouse_y() / 4;
        int wheel = mouse_wheel();
        if (!dialog && !pressed &&
            ((!key && wheel) || key == K2_CH_UP || key == K2_CH_DOWN ||
             key == K2_CH_LEFT || key == K2_CH_RIGHT || key == K2_CH_HOME))
        {
            unsigned previous = selected;
            if (key)
                key_action(key);
            else
                shift_selection(wheel);
            draw_selection(previous);
            continue;
        }
        if (dialog)
        {
            if (key == K2_CH_RETURN || (pressed && y == 58 && x >= 2 && x < 8))
                submit();
            else if (key == K2_CH_STOP || (pressed && y == 58 && x >= 10 && x < 20))
            {
                dialog = NONE;
                message("");
            }
            else if (dialog != DELETE && key == K2_CH_BACKSPACE && length)
            {
                field[--length] = 0;
                draw_field();
                continue;
            }
            else if (dialog != DELETE && key >= ' ' && key < 127 &&
                     length < ((dialog == MKDIR || dialog == RENAME) ? NAME_CAP : PATH_CAP) - 1)
            {
                field[length++] = key;
                field[length] = 0;
                draw_field();
                continue;
            }
            else
                continue;
        }
        else if (pressed)
            click(x, y);
        else if (key)
            key_action(key);
        else
            continue;

        if (dialog)
            draw_dialog();
        else if (running)
        {
            bar(53, WHITE, BLACK, "");
            draw();
        }
    }
    mouse_show(false);
    mouse_use_wheel(false);
    k2_reset();
    return 0;
}
