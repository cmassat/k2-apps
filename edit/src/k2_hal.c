/* k2_hal.c -- Wildbits F256K2 (k2flat) hardware, CP437 font, palette, and SD FILE wrapper */
#include "k2_hal.h"

static bool sd_ready = false;
static unsigned last_input_frame = 0xffffu;
static unsigned long frame_total = 0;
static unsigned last_fc = 0;
static char cwd_path[MAXPATH] = "/";

/* Standard 16-color DOS CGA/EGA palette in VICKY B, G, R, 0 format */
static const unsigned char dos_palette[16 * 4] = {
    0x00, 0x00, 0x00, 0, /* 0  BLACK        */
    0xaa, 0x00, 0x00, 0, /* 1  BLUE         */
    0x00, 0xaa, 0x00, 0, /* 2  GREEN        */
    0xaa, 0xaa, 0x00, 0, /* 3  CYAN         */
    0x00, 0x00, 0xaa, 0, /* 4  RED          */
    0xaa, 0x00, 0xaa, 0, /* 5  MAGENTA      */
    0x00, 0x55, 0xaa, 0, /* 6  BROWN        */
    0xaa, 0xaa, 0xaa, 0, /* 7  LIGHTGRAY    */
    0x55, 0x55, 0x55, 0, /* 8  DARKGRAY     */
    0xff, 0x55, 0x55, 0, /* 9  LIGHTBLUE    */
    0x55, 0xff, 0x55, 0, /* 10 LIGHTGREEN   */
    0xff, 0xff, 0x55, 0, /* 11 LIGHTCYAN    */
    0x55, 0x55, 0xff, 0, /* 12 LIGHTRED     */
    0xff, 0x55, 0xff, 0, /* 13 LIGHTMAGENTA */
    0x55, 0xff, 0xff, 0, /* 14 YELLOW       */
    0xff, 0xff, 0xff, 0  /* 15 WHITE        */
};

/* CP437 8x8 UI glyphs used by D-Flat (borders, scrollbars, arrows, controls, checkmarks) */
typedef struct {
    unsigned char ch;
    unsigned char rows[8];
} GlyphPatch;

static const GlyphPatch cp437_ui[] = {
    { 0x04, {0x00, 0x10, 0x38, 0x7c, 0x38, 0x10, 0x00, 0x00} }, /* diamond (size/select) */
    { 0x07, {0x00, 0x00, 0x18, 0x3c, 0x3c, 0x18, 0x00, 0x00} }, /* bullet */
    { 0x10, {0x00, 0x30, 0x3c, 0x3f, 0x3c, 0x30, 0x00, 0x00} }, /* right pointer */
    { 0x11, {0x00, 0x0c, 0x3c, 0xfc, 0x3c, 0x0c, 0x00, 0x00} }, /* left pointer */
    { 0x12, {0x18, 0x3c, 0x7e, 0x18, 0x18, 0x7e, 0x3c, 0x18} }, /* up-down arrow (restore) */
    { 0x18, {0x18, 0x3c, 0x7e, 0x18, 0x18, 0x18, 0x18, 0x00} }, /* up arrow (maximize) */
    { 0x19, {0x00, 0x18, 0x18, 0x18, 0x18, 0x7e, 0x3c, 0x18} }, /* down arrow (minimize) */
    { 0x1e, {0x00, 0x18, 0x3c, 0x7e, 0xff, 0x00, 0x00, 0x00} }, /* up triangle */
    { 0x1f, {0x00, 0x00, 0xff, 0x7e, 0x3c, 0x18, 0x00, 0x00} }, /* down triangle */
    { 0xb0, {0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88} }, /* light shade (desktop/scroll) */
    { 0xb1, {0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa} }, /* medium shade */
    { 0xb2, {0xdd, 0x77, 0xdd, 0x77, 0xdd, 0x77, 0xdd, 0x77} }, /* dark shade (scroll thumb) */
    { 0xb3, {0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18} }, /* vertical line */
    { 0xb4, {0x18, 0x18, 0x18, 0xf8, 0x18, 0x18, 0x18, 0x18} }, /* right tee */
    { 0xbf, {0x00, 0x00, 0x00, 0xf8, 0x18, 0x18, 0x18, 0x18} }, /* top-right corner */
    { 0xc0, {0x18, 0x18, 0x18, 0x1f, 0x00, 0x00, 0x00, 0x00} }, /* bottom-left corner */
    { 0xc1, {0x18, 0x18, 0x18, 0xff, 0x00, 0x00, 0x00, 0x00} }, /* bottom tee */
    { 0xc2, {0x00, 0x00, 0x00, 0xff, 0x18, 0x18, 0x18, 0x18} }, /* top tee */
    { 0xc3, {0x18, 0x18, 0x18, 0x1f, 0x18, 0x18, 0x18, 0x18} }, /* left tee */
    { 0xc4, {0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00} }, /* horizontal line */
    { 0xc5, {0x18, 0x18, 0x18, 0xff, 0x18, 0x18, 0x18, 0x18} }, /* cross */
    { 0xd9, {0x18, 0x18, 0x18, 0xf8, 0x00, 0x00, 0x00, 0x00} }, /* bottom-right corner */
    { 0xda, {0x00, 0x00, 0x00, 0x1f, 0x18, 0x18, 0x18, 0x18} }, /* top-left corner */
    { 0xdb, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff} }, /* full block */
    { 0xdc, {0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff} }, /* lower half block */
    { 0xdd, {0xf0, 0xf0, 0xf0, 0xf0, 0xf0, 0xf0, 0xf0, 0xf0} }, /* left half block */
    { 0xde, {0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f} }, /* right half block */
    { 0xdf, {0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00} }, /* upper half block */
    { 0xf0, {0x00, 0x7e, 0x00, 0x7e, 0x00, 0x7e, 0x00, 0x00} }, /* control box (3 bars) */
    { 0xfb, {0x00, 0x02, 0x06, 0x0c, 0xd8, 0x70, 0x20, 0x00} }  /* checkmark */
};

static void load_dos_palette(void)
{
    unsigned i;
    for (i = 0; i < sizeof(dos_palette); i++) {
        far_poke(K2_FG_LUT0 + i, dos_palette[i]);
        far_poke(K2_BG_LUT0 + i, dos_palette[i]);
    }
}

static void patch_cp437_font(void)
{
    unsigned i, r;
    unsigned count = sizeof(cp437_ui) / sizeof(cp437_ui[0]);
    for (i = 0; i < count; i++) {
        far_t base = K2_FONT_ADDR + (unsigned long)cp437_ui[i].ch * 8ul;
        for (r = 0; r < 8; r++)
            far_poke(base + r, cp437_ui[i].rows[r]);
    }
}

void k2_edit_init(void)
{
    init_text();
    load_dos_palette();
    patch_cp437_font();
    init_input();
    mouse_use_wheel(true);
    init_psg();
    sd_ready = init_sd();
    mouse_show(true);
    last_fc = frame_count();
    last_input_frame = last_fc;
    frame_total = 0;
}

bool k2_sd_ok(void)
{
    return sd_ready;
}

static void update_frames(void)
{
    unsigned now = frame_count();
    unsigned delta = now - last_fc;
    if (delta) {
        frame_total += delta;
        last_fc = now;
    }
}

unsigned long k2_ticks_18hz(void)
{
    update_frames();
    /* Convert 60 Hz frames to ~18.2 Hz DOS timer ticks */
    return (frame_total * 182ul) / 600ul;
}

/* Called whenever EDIT polls input or timers; updates input at most once per frame */
extern void k2_console_pump_input(void);

static int wheel_turned;

int k2_take_wheel(void)
{
    int n = wheel_turned;
    wheel_turned = 0;
    return n;
}

void k2_poll_input(void)
{
    unsigned now = frame_count();
    update_frames();
    if (now != last_input_frame) {
        last_input_frame = now;
        input_update();
        wheel_turned += mouse_wheel();
        psg_update();
        k2_console_pump_input();
        k2_cursor_tick();
    }
}

void k2_idle_frame(void)
{
    wait_frame();
    k2_poll_input();
}

/* ---------------- String & Path helpers ---------------- */

int k2_stricmp(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb)
            return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int k2_strnicmp(const char *a, const char *b, size_t n)
{
    while (n && *a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb)
            return ca - cb;
        a++;
        b++;
        n--;
    }
    if (!n)
        return 0;
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

char *k2_strupr(char *s)
{
    char *p = s;
    while (*p) {
        *p = (char)toupper((unsigned char)*p);
        p++;
    }
    return s;
}

char *k2_strlwr(char *s)
{
    char *p = s;
    while (*p) {
        *p = (char)tolower((unsigned char)*p);
        p++;
    }
    return s;
}

int k2_fnsplit(const char *path, char *drive, char *dir, char *name, char *ext)
{
    int flags = 0;
    const char *p = path;
    const char *last_sep = NULL;
    const char *dot = NULL;
    const char *s;

    if (drive) *drive = '\0';
    if (dir)   *dir = '\0';
    if (name)  *name = '\0';
    if (ext)   *ext = '\0';
    if (!path || !*path)
        return 0;

    if (p[0] && p[1] == ':') {
        if (drive) {
            drive[0] = p[0];
            drive[1] = ':';
            drive[2] = '\0';
        }
        flags |= DRIVE;
        p += 2;
    }

    for (s = p; *s; s++) {
        if (*s == '/' || *s == '\\')
            last_sep = s;
    }

    if (last_sep) {
        size_t dlen = (size_t)(last_sep - p + 1);
        if (dir) {
            if (dlen >= MAXDIR) dlen = MAXDIR - 1;
            memcpy(dir, p, dlen);
            dir[dlen] = '\0';
        }
        flags |= DIRECTORY;
        p = last_sep + 1;
    }

    for (s = p; *s; s++) {
        if (*s == '.')
            dot = s;
    }

    if (dot && dot != p) {
        size_t nlen = (size_t)(dot - p);
        size_t elen = strlen(dot);
        if (name) {
            if (nlen >= MAXFILE) nlen = MAXFILE - 1;
            memcpy(name, p, nlen);
            name[nlen] = '\0';
        }
        if (ext) {
            if (elen >= MAXEXT) elen = MAXEXT - 1;
            memcpy(ext, dot, elen);
            ext[elen] = '\0';
        }
        if (nlen) flags |= FILENAME;
        if (elen) flags |= EXTENSION;
    } else if (*p) {
        size_t nlen = strlen(p);
        if (name) {
            if (nlen >= MAXFILE) nlen = MAXFILE - 1;
            memcpy(name, p, nlen);
            name[nlen] = '\0';
        }
        flags |= FILENAME;
    }

    return flags;
}

void k2_fnmerge(char *path, const char *drive, const char *dir, const char *name, const char *ext)
{
    path[0] = '\0';
    if (drive && *drive)
        strncat(path, drive, MAXPATH - strlen(path) - 1);
    if (dir && *dir) {
        strncat(path, dir, MAXPATH - strlen(path) - 1);
        size_t l = strlen(path);
        if (l > 0 && path[l - 1] != '/' && path[l - 1] != '\\' && l < MAXPATH - 1) {
            path[l] = '/';
            path[l + 1] = '\0';
        }
    }
    if (name && *name)
        strncat(path, name, MAXPATH - strlen(path) - 1);
    if (ext && *ext) {
        if (*ext != '.' && strlen(path) < MAXPATH - 1)
            strcat(path, ".");
        strncat(path, ext, MAXPATH - strlen(path) - 1);
    }
}

static void normalize_slashes(char *dst, const char *src, size_t max)
{
    size_t i = 0;
    if (src[0] && src[1] == ':')
        src += 2;
    while (*src && i + 1 < max) {
        char c = *src++;
        if (c == '\\') c = '/';
        dst[i++] = c;
    }
    dst[i] = '\0';
}

char *k2_getcwd(char *buf, int maxlen)
{
    if (!buf || maxlen <= 0)
        return NULL;
    strncpy(buf, cwd_path, (size_t)(maxlen - 1));
    buf[maxlen - 1] = '\0';
    return buf;
}

int k2_chdir(const char *path)
{
    char norm[MAXPATH];
    char next[MAXPATH];
    char *part, *end;
    if (!sd_ready || !path || !*path || strlen(path) >= MAXPATH)
        return -1;
    normalize_slashes(norm, path, sizeof(norm));
    strcpy(next, norm[0] == '/' ? "/" : cwd_path);
    for (part = norm; *part; part = end) {
        size_t len;
        end = strchr(part, '/');
        if (end)
            *end++ = 0;
        else
            end = part + strlen(part);
        if (!*part || !strcmp(part, "."))
            continue;
        if (!strcmp(part, "..")) {
            char *slash = strrchr(next, '/');
            slash[slash == next ? 1 : 0] = 0;
            continue;
        }
        len = strlen(next);
        if (len + (len > 1) + strlen(part) >= sizeof(next))
            return -1;
        if (len > 1)
            strcat(next, "/");
        strcat(next, part);
    }
    if (!change_dir(next))
        return -1;
    strcpy(cwd_path, next);
    return 0;
}

int k2_getdisk(void)
{
    return 2; /* C: (SD card) */
}

void k2_setdisk(int d)
{
    (void)d;
}

int k2_unlink(const char *path)
{
    char norm[MAXPATH];
    if (!sd_ready || !path || !*path)
        return -1;
    normalize_slashes(norm, path, sizeof(norm));
    /* Strip leading path if in current directory, otherwise use basename */
    const char *base = strrchr(norm, '/');
    return delete_file(base ? base + 1 : norm) ? 0 : -1;
}

/* ---------------- SD card FILE wrapper ---------------- */

#define K2F_BUF 512

struct K2FILE {
    bool in_use;
    bool writing;
    bool text_mode;
    bool eof_flag;
    bool err_flag;
    char saved_cwd[MAXPATH];
    bool changed_dir;
    char fname[MAXFILE];
    unsigned long pos;
    unsigned long fsize;
    unsigned buf_pos;
    unsigned buf_len;
    unsigned char buf[K2F_BUF];
};

static K2FILE k2_file_slot;

static bool split_dir_and_file(const char *path, char *dir_out, char *file_out)
{
    char norm[MAXPATH];
    normalize_slashes(norm, path, sizeof(norm));
    char *sep = strrchr(norm, '/');
    if (sep) {
        if (sep == norm) {
            dir_out[0] = '/';
            dir_out[1] = '\0';
        } else {
            size_t l = (size_t)(sep - norm);
            if (l >= MAXPATH) l = MAXPATH - 1;
            memcpy(dir_out, norm, l);
            dir_out[l] = '\0';
        }
        strncpy(file_out, sep + 1, MAXFILE - 1);
        file_out[MAXFILE - 1] = '\0';
        return true;
    }
    dir_out[0] = '\0';
    strncpy(file_out, norm, MAXFILE - 1);
    file_out[MAXFILE - 1] = '\0';
    return false;
}

extern bool k2_lookup_destination(const char *name, bool *exists);

/* Only a successful lookup can authorize a save without confirmation. */
bool k2_file_exists(const char *path, bool *exists)
{
    char dir[MAXPATH], name[MAXFILE];
    bool change, ok;
    if (!sd_ready || k2_file_slot.in_use || !path || strlen(path) >= MAXPATH)
        return false;
    change = split_dir_and_file(path, dir, name);
    if (change && !change_dir(dir))
        return false;
    ok = k2_lookup_destination(name, exists);
    if (change && !change_dir(cwd_path))
        return false;
    return ok;
}

K2FILE *k2_fopen(const char *path, const char *mode)
{
    char dir_part[MAXPATH];
    char file_part[MAXFILE];
    bool writing;
    bool text_mode;

    if (!sd_ready || !path || !*path || !mode)
        return NULL;
    if (k2_file_slot.in_use)
        return NULL;

    writing = (mode[0] == 'w' || mode[0] == 'a');
    text_mode = (strchr(mode, 'b') == NULL);

    memset(&k2_file_slot, 0, sizeof(k2_file_slot));
    strncpy(k2_file_slot.saved_cwd, cwd_path, sizeof(k2_file_slot.saved_cwd) - 1);

    if (split_dir_and_file(path, dir_part, file_part) && dir_part[0]) {
        if (change_dir(dir_part)) {
            k2_file_slot.changed_dir = true;
        } else {
            return NULL;
        }
    }

    if (!file_part[0]) {
        if (k2_file_slot.changed_dir)
            change_dir(k2_file_slot.saved_cwd);
        return NULL;
    }

    if (writing) {
        if (!create_file(file_part)) {
            if (k2_file_slot.changed_dir)
                change_dir(k2_file_slot.saved_cwd);
            return NULL;
        }
    } else {
        if (!open_file(file_part)) {
            if (k2_file_slot.changed_dir)
                change_dir(k2_file_slot.saved_cwd);
            return NULL;
        }
        k2_file_slot.fsize = file_size();
    }

    k2_file_slot.in_use = true;
    k2_file_slot.writing = writing;
    k2_file_slot.text_mode = text_mode;
    strncpy(k2_file_slot.fname, file_part, sizeof(k2_file_slot.fname) - 1);
    return &k2_file_slot;
}

static bool flush_write(K2FILE *fp)
{
    if (fp->buf_pos > 0) {
        if (!write_file(fp->buf, fp->buf_pos)) {
            fp->err_flag = true;
            fp->buf_pos = 0;
            return false;
        }
        fp->buf_pos = 0;
    }
    return true;
}

int k2_fclose(K2FILE *fp)
{
    int rc = 0;
    if (!fp || !fp->in_use)
        return -1;
    if (fp->writing) {
        if (!flush_write(fp))
            rc = -1;
        if (!finish_file())
            rc = -1;
    } else {
        close_file();
    }
    if (fp->changed_dir)
        change_dir(fp->saved_cwd);
    fp->in_use = false;
    return rc;
}

static int read_raw_byte(K2FILE *fp)
{
    if (fp->buf_pos >= fp->buf_len) {
        fp->buf_len = read_file(fp->buf, K2F_BUF);
        fp->buf_pos = 0;
        if (fp->buf_len == 0) {
            if (fp->pos < fp->fsize)
                fp->err_flag = true;
            fp->eof_flag = true;
            return EOF;
        }
    }
    fp->pos++;
    return fp->buf[fp->buf_pos++];
}

int k2_fgetc(K2FILE *fp)
{
    int c;
    if (!fp || !fp->in_use || fp->writing)
        return EOF;
    for (;;) {
        c = read_raw_byte(fp);
        if (c == EOF)
            return EOF;
        if (fp->text_mode && c == '\r')
            continue;
        return c;
    }
}

char *k2_fgets(char *s, int n, K2FILE *fp)
{
    int i = 0;
    if (!s || n <= 0 || !fp || !fp->in_use || fp->writing)
        return NULL;
    while (i < n - 1) {
        int c = k2_fgetc(fp);
        if (c == EOF) {
            if (i == 0)
                return NULL;
            break;
        }
        s[i++] = (char)c;
        if (c == '\n')
            break;
    }
    s[i] = '\0';
    return s;
}

size_t k2_fread(void *ptr, size_t size, size_t nmemb, K2FILE *fp)
{
    unsigned char *out = (unsigned char *)ptr;
    unsigned long total = (unsigned long)size * (unsigned long)nmemb;
    unsigned long done = 0;
    if (!fp || !fp->in_use || fp->writing || !size || !nmemb)
        return 0;
    /* Binary byte reads can go straight to the caller's buffer. */
    if (!fp->text_mode && size == 1 && fp->buf_pos == fp->buf_len) {
        unsigned got = read_file(out, nmemb);
        fp->pos += got;
        if (got < nmemb) {
            fp->eof_flag = true;
            if (fp->pos < fp->fsize)
                fp->err_flag = true;
        }
        return got;
    }
    while (done < total) {
        int c = fp->text_mode ? k2_fgetc(fp) : read_raw_byte(fp);
        if (c == EOF)
            break;
        out[done++] = (unsigned char)c;
    }
    return (size_t)(done / size);
}

static int write_raw_byte(K2FILE *fp, unsigned char c)
{
    fp->buf[fp->buf_pos++] = c;
    fp->pos++;
    if (fp->buf_pos >= K2F_BUF) {
        if (!flush_write(fp))
            return EOF;
    }
    return c;
}

int k2_fputc(int c, K2FILE *fp)
{
    if (!fp || !fp->in_use || !fp->writing)
        return EOF;
    if (fp->text_mode && c == '\n') {
        if (write_raw_byte(fp, '\r') == EOF)
            return EOF;
    }
    return write_raw_byte(fp, (unsigned char)c);
}

int k2_fputs(const char *s, K2FILE *fp)
{
    if (!s || !fp)
        return EOF;
    while (*s) {
        if (k2_fputc((unsigned char)*s++, fp) == EOF)
            return EOF;
    }
    return 0;
}

size_t k2_fwrite(const void *ptr, size_t size, size_t nmemb, K2FILE *fp)
{
    const unsigned char *in = (const unsigned char *)ptr;
    unsigned long total = (unsigned long)size * (unsigned long)nmemb;
    unsigned long done = 0;
    if (!fp || !fp->in_use || !fp->writing || !size || !nmemb)
        return 0;
    while (done < total) {
        int r = fp->text_mode ? k2_fputc(in[done], fp) : write_raw_byte(fp, in[done]);
        if (r == EOF)
            break;
        done++;
    }
    return (size_t)(done / size);
}

int k2_fprintf(K2FILE *fp, const char *fmt, ...)
{
    static char line[512];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n > 0) {
        if (k2_fputs(line, fp) == EOF)
            return -1;
    }
    return n;
}

int k2_fseek(K2FILE *fp, long offset, int whence)
{
    unsigned long target;
    if (!fp || !fp->in_use || fp->writing)
        return -1;
    if (whence == SEEK_SET)
        target = (unsigned long)offset;
    else if (whence == SEEK_CUR)
        target = (unsigned long)((long)fp->pos + offset);
    else if (whence == SEEK_END)
        target = (unsigned long)((long)fp->fsize + offset);
    else
        return -1;

    if (target < fp->pos) {
        close_file();
        if (!open_file(fp->fname)) {
            fp->err_flag = true;
            return -1;
        }
        fp->pos = 0;
        fp->buf_pos = 0;
        fp->buf_len = 0;
        fp->eof_flag = false;
    }
    while (fp->pos < target) {
        if (read_raw_byte(fp) == EOF)
            return -1;
    }
    return 0;
}

long k2_ftell(K2FILE *fp)
{
    if (!fp || !fp->in_use)
        return -1L;
    return (long)fp->pos;
}

int k2_feof(K2FILE *fp)
{
    return (!fp || fp->eof_flag) ? 1 : 0;
}

int k2_ferror(K2FILE *fp)
{
    return (!fp || fp->err_flag) ? 1 : 0;
}

int stat(const char *path, struct stat *sb)
{
    K2FILE *fp = k2_fopen(path, "rb");
    if (!fp)
        return -1;
    if (sb)
        sb->st_size = fp->fsize;
    k2_fclose(fp);
    return 0;
}

/* ---------------- 32-bit flat-RAM heap allocator (320 KB in sram_alloc) ---------------- */

#define K2_HEAP_POOL_BYTES 327680ul
#define K2_BLK_USED 0xA110C0DEul
#define K2_BLK_FREE 0xF4EEB10Cul

typedef struct K2Blk {
    uint32_t size;   /* payload bytes (not including header), 4-byte aligned */
    uint32_t state;  /* K2_BLK_USED or K2_BLK_FREE */
    struct K2Blk *next;
    struct K2Blk *prev;
} K2Blk;

static K2Blk *k2_heap_head = NULL;
static unsigned char *k2_heap_base = NULL;
static unsigned char *k2_heap_end = NULL;

static void k2_heap_init(void)
{
    far_t blk;
    if (k2_heap_head != NULL)
        return;
    blk = sram_alloc(K2_HEAP_POOL_BYTES);
    if (!blk)
        return;
    k2_heap_base = (unsigned char *)blk;
    k2_heap_end  = k2_heap_base + K2_HEAP_POOL_BYTES;
    k2_heap_head = (K2Blk *)k2_heap_base;
    k2_heap_head->size  = K2_HEAP_POOL_BYTES - (uint32_t)sizeof(K2Blk);
    k2_heap_head->state = K2_BLK_FREE;
    k2_heap_head->next  = NULL;
    k2_heap_head->prev  = NULL;
}

/* Leave room for file dialogs and saving. A directory listing alone
   can contain 512 names of up to 52 characters each. */
#define UI_RESERVE 65536ul

static bool workspace_available(K2Blk *exclude, uint32_t needed)
{
    K2Blk *b;
    for (b = k2_heap_head; b; b = b->next)
        if (b != exclude && b->state == K2_BLK_FREE && b->size >= needed)
            return true;
    return false;
}

bool k2_can_open_document(void)
{
    K2Blk *b;
    /* Closing a document can leave a usable hole away from the UI reserve. */
    for (b = k2_heap_head; b; b = b->next)
        if (b->state == K2_BLK_FREE && b->size >= UI_RESERVE)
            return b->size >= UI_RESERVE + 4096ul || workspace_available(b, 4096ul);
    return false;
}

static void *allocate_block(size_t size, bool document)
{
    uint32_t want;
    K2Blk *b;

    if (!k2_heap_head)
        k2_heap_init();
    if (!k2_heap_head)
        return NULL;

    want = ((uint32_t)size + 3ul) & ~3ul;
    if (want == 0)
        want = 4;

    for (b = k2_heap_head; b != NULL; b = b->next) {
        if (b->state == K2_BLK_FREE && b->size >= want) {
            /* Use a smaller hole before splitting the last large UI block. */
            if (!document && b->size >= UI_RESERVE &&
                b->size < want + sizeof(K2Blk) + UI_RESERVE) {
                K2Blk *small;
                for (small = b->next; small; small = small->next)
                    if (small->state == K2_BLK_FREE && small->size >= want &&
                        small->size < UI_RESERVE)
                        break;
                if (small)
                    b = small;
            }
            if (document && b->size < want + sizeof(K2Blk) + UI_RESERVE &&
                !workspace_available(b, UI_RESERVE))
                continue;
            if (b->size >= want + (uint32_t)sizeof(K2Blk) + 16ul) {
                K2Blk *rem = (K2Blk *)((unsigned char *)(b + 1) + want);
                rem->size  = b->size - want - (uint32_t)sizeof(K2Blk);
                rem->state = K2_BLK_FREE;
                rem->next  = b->next;
                rem->prev  = b;
                if (b->next)
                    b->next->prev = rem;
                b->next = rem;
                b->size = want;
            }
            b->state = K2_BLK_USED;
            return (void *)(b + 1);
        }
    }
    return NULL;
}

void *k2_malloc(size_t size)
{
    return allocate_block(size, false);
}

void *k2_calloc(size_t n, size_t size)
{
    unsigned long total = (unsigned long)n * (unsigned long)size;
    void *p;
    if (total > 65535ul)
        return NULL;
    p = k2_malloc((size_t)total);
    if (p)
        memset(p, 0, (size_t)total);
    return p;
}

void k2_free(void *ptr)
{
    K2Blk *b;
    if (!ptr || !k2_heap_base)
        return;
    if ((unsigned char *)ptr < k2_heap_base + sizeof(K2Blk) ||
        (unsigned char *)ptr >= k2_heap_end)
        return;
    b = ((K2Blk *)ptr) - 1;
    if (b->state != K2_BLK_USED)
        return;
    b->state = K2_BLK_FREE;

    if (b->next && b->next->state == K2_BLK_FREE) {
        K2Blk *n = b->next;
        b->size += (uint32_t)sizeof(K2Blk) + n->size;
        b->next = n->next;
        if (n->next)
            n->next->prev = b;
    }
    if (b->prev && b->prev->state == K2_BLK_FREE) {
        K2Blk *p = b->prev;
        p->size += (uint32_t)sizeof(K2Blk) + b->size;
        p->next = b->next;
        if (b->next)
            b->next->prev = p;
    }
}

static void *resize_block(void *ptr, size_t size, bool document)
{
    K2Blk *b;
    uint32_t want;
    void *np;
    size_t copy_len;

    if (!ptr)
        return allocate_block(size, document);
    if (size == 0) {
        k2_free(ptr);
        return NULL;
    }
    if (!k2_heap_base ||
        (unsigned char *)ptr < k2_heap_base + sizeof(K2Blk) ||
        (unsigned char *)ptr >= k2_heap_end)
        return NULL;

    b = ((K2Blk *)ptr) - 1;
    if (b->state != K2_BLK_USED)
        return NULL;

    want = ((uint32_t)size + 3ul) & ~3ul;
    if (b->size >= want)
        return ptr;

    if (b->next && b->next->state == K2_BLK_FREE &&
        b->size + (uint32_t)sizeof(K2Blk) + b->next->size >= want &&
        (!document || b->size + b->next->size >= want + UI_RESERVE ||
         workspace_available(b->next, UI_RESERVE))) {
        K2Blk *n = b->next;
        b->size += (uint32_t)sizeof(K2Blk) + n->size;
        b->next = n->next;
        if (n->next)
            n->next->prev = b;
        if (b->size >= want + (uint32_t)sizeof(K2Blk) + 16ul) {
            K2Blk *rem = (K2Blk *)((unsigned char *)(b + 1) + want);
            rem->size  = b->size - want - (uint32_t)sizeof(K2Blk);
            rem->state = K2_BLK_FREE;
            rem->next  = b->next;
            rem->prev  = b;
            if (b->next)
                b->next->prev = rem;
            b->next = rem;
            b->size = want;
        }
        return ptr;
    }

    np = allocate_block(size, document);
    if (!np)
        return NULL;
    copy_len = (b->size < (uint32_t)size) ? (size_t)b->size : size;
    memcpy(np, ptr, copy_len);
    k2_free(ptr);
    return np;
}

void *k2_realloc(void *ptr, size_t size)
{
    return resize_block(ptr, size, false);
}

void *k2_document_realloc(void *ptr, size_t size)
{
    return resize_block(ptr, size, true);
}
