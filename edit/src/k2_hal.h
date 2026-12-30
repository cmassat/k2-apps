/* k2_hal.h -- Wildbits F256K2 (k2flat) hardware & DOS compatibility layer for FreeDOS EDIT */
#ifndef K2_HAL_H
#define K2_HAL_H

#include <k2.h>
#include <ctype.h>
#include <stdarg.h>
#include <setjmp.h>

/* Neutralize 16-bit DOS segmented pointer keywords */
#define far
#define near
#define huge
#define _far
#define _near
#define interrupt

#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif

struct stat {
    unsigned long st_size;
};
int stat(const char *path, struct stat *sb);

/* Path / filename limits (support FAT32 long names up to 52 chars) */
#define MAXPATH   128
#define MAXDRIVE  4
#define MAXDIR    96
#define MAXFILE   56
#define MAXEXT    16

#define EXTENSION 2
#define FILENAME  4
#define DIRECTORY 8
#define DRIVE     16

#define FA_DIREC  0x10

/* Native 80x60 text screen */
#define K2_COLS   80
#define K2_ROWS   60

/* Hardware addresses from k2flat/src/k2drv.asm */
#define K2_TEXT_ADDR  0x100000ul
#define K2_COLOR_ADDR 0x105000ul
#define K2_FG_LUT0    0xf08000ul
#define K2_BG_LUT0    0xf08800ul
#define K2_FONT_ADDR  0xf0a000ul

/* HAL lifecycle & polling */
void k2_edit_init(void);
void k2_poll_input(void);
void k2_idle_frame(void);
int k2_take_wheel(void);    /* mouse wheel notches since the last call, down is positive */
bool k2_sd_ok(void);
unsigned long k2_ticks_18hz(void);

/* Software text cursor management (coordinated with video.c) */
void k2_cursor_suspend(void);
void k2_cursor_resume(void);
void k2_cursor_tick(void);

/* DOS string & path compatibility */
int k2_stricmp(const char *a, const char *b);
int k2_strnicmp(const char *a, const char *b, size_t n);
char *k2_strupr(char *s);
char *k2_strlwr(char *s);
int k2_fnsplit(const char *path, char *drive, char *dir, char *name, char *ext);
void k2_fnmerge(char *path, const char *drive, const char *dir, const char *name, const char *ext);
char *k2_getcwd(char *buf, int maxlen);
int k2_chdir(const char *path);
int k2_getdisk(void);
void k2_setdisk(int d);
int k2_unlink(const char *path);

#define stricmp   k2_stricmp
#define strnicmp  k2_strnicmp
#define strupr    k2_strupr
#define strlwr    k2_strlwr
#define fnsplit   k2_fnsplit
#define fnmerge   k2_fnmerge
#define getcwd    k2_getcwd
#define chdir     k2_chdir
#define getdisk   k2_getdisk
#define setdisk   k2_setdisk
#define unlink    k2_unlink

/* SD card FILE wrapper (one open file at a time, per k2flat) */
typedef struct K2FILE K2FILE;

K2FILE *k2_fopen(const char *path, const char *mode);
bool k2_file_exists(const char *path, bool *exists);
int k2_fclose(K2FILE *fp);
size_t k2_fread(void *ptr, size_t size, size_t nmemb, K2FILE *fp);
size_t k2_fwrite(const void *ptr, size_t size, size_t nmemb, K2FILE *fp);
int k2_fgetc(K2FILE *fp);
char *k2_fgets(char *s, int n, K2FILE *fp);
int k2_fputc(int c, K2FILE *fp);
int k2_fputs(const char *s, K2FILE *fp);
int k2_fprintf(K2FILE *fp, const char *fmt, ...);
int k2_fseek(K2FILE *fp, long offset, int whence);
long k2_ftell(K2FILE *fp);
int k2_feof(K2FILE *fp);
int k2_ferror(K2FILE *fp);

/* Redirect stdio FILE operations in FreeDOS EDIT to SD card wrapper */
#undef FILE
#define FILE    K2FILE
#define fopen   k2_fopen
#define fclose  k2_fclose
#define fread   k2_fread
#define fwrite  k2_fwrite
#define fgetc   k2_fgetc
#define getc    k2_fgetc
#define fgets   k2_fgets
#define fputc   k2_fputc
#define putc    k2_fputc
#define fputs   k2_fputs
#define fprintf k2_fprintf
#define fseek   k2_fseek
#define ftell   k2_ftell
#define feof    k2_feof
#define ferror  k2_ferror

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

/* 32-bit flat-RAM heap allocator (320 KB in sram_alloc, avoids Calypsi 16-bit heap overflow) */
void *k2_malloc(size_t size);
void *k2_calloc(size_t n, size_t size);
void *k2_realloc(void *ptr, size_t size);
void k2_free(void *ptr);
bool k2_can_open_document(void);
void *k2_document_realloc(void *ptr, size_t size);

#define malloc(s)     k2_malloc(s)
#define calloc(n, s)  k2_calloc((n), (s))
#define realloc(p, s) k2_realloc((p), (s))
#define free(p)       k2_free(p)

/* IPP printing with discovery (implemented in k2_print.c) */
#define K2_MAX_PRINTERS 8
extern K2Printer k2_printers[K2_MAX_PRINTERS];
extern int k2_printer_count;
extern int k2_printer_selected;
extern char k2_printer_addr[24];
extern char k2_printer_name[48];
extern bool k2_printer_color;

bool k2_ensure_wifi(char *errbuf, size_t errlen);
/* Wi-Fi network setup. ssid takes 33 bytes, ip 16. */
bool k2_wifi_open(char *errbuf, size_t errlen);
bool k2_wifi_status(char *ssid, char *ip);
bool k2_wifi_join(const char *ssid, const char *password, bool save,
                  char *errbuf, size_t errlen);
bool k2_wifi_leave(char *errbuf, size_t errlen);
int k2_discover_printers(char *errbuf, size_t errlen);
void k2_extract_printer_addr(const char *display, char *addr_out, size_t addr_len);
bool k2_ipp_print_text(const char *printer_spec, const unsigned char *text,
                       int left_margin, int right_margin,
                       int top_margin, int bottom_margin,
                       char *errbuf, size_t errlen);

#endif
