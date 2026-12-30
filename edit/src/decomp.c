/* ------------------- decomp.c (Wildbits F256K2 / embedded help) -------------------- */

#include "dflat.h"
#include "htree.h"

static int in8;
static int ct8 = 8;
struct htr *HelpTree;
static int root;

extern const unsigned char edit_help_data[];
extern const unsigned char edit_help_end[];

static unsigned long hlp_size;
static unsigned long hlp_pos;

static int hlp_getc(void)
{
    if (hlp_pos >= hlp_size)
        return EOF;
    return edit_help_data[hlp_pos++];
}

static uint16_t hlp_u16(unsigned long off)
{
    return (uint16_t)edit_help_data[off] | ((uint16_t)edit_help_data[off + 1] << 8);
}

unsigned long HelpCacheSize(void)
{
    return hlp_size;
}

void HelpCacheRead(unsigned long off, void *dst, size_t len)
{
    if (off + len > hlp_size) {
        memset(dst, 0, len);
        return;
    }
    memcpy(dst, edit_help_data + off, len);
}

/* The build verifies the compressed database before linking it into the PGZ. */
BOOL InitHelpData(void)
{
    unsigned long off = 6;
    int nodes = (int)hlp_u16(2) - 256;
    int i;

    hlp_size = (unsigned long)(edit_help_end - edit_help_data);
    root = (int)hlp_u16(4);
    HelpTree = calloc((size_t)nodes, sizeof(struct htr));
    if (HelpTree == NULL)
        return FALSE;

    for (i = 0; i < nodes; i++) {
        HelpTree[i].left  = (int)hlp_u16(off); off += 2;
        HelpTree[i].right = (int)hlp_u16(off); off += 2;
    }
    return TRUE;
}

/* ----- read a line of text from the help database ----- */
void *GetHelpLine(char *line)
{
    int h;
    *line = '\0';
    if (!HelpTree)
        return NULL;
    while (TRUE) {
        h = root;
        while (h > 255) {
            if (ct8 == 8) {
                if ((in8 = hlp_getc()) == EOF) {
                    *line = '\0';
                    return NULL;
                }
                ct8 = 0;
            }
            if (in8 & 0x80)
                h = HelpTree[h - 256].left;
            else
                h = HelpTree[h - 256].right;
            in8 <<= 1;
            ct8++;
        }
        if (h == '\r')
            continue;
        *line++ = (char)h;
        if (h == '\n')
            break;
    }
    *line = '\0';
    return line;
}

/* --- compute the database file byte and bit position --- */
void HelpFilePosition(long *offset, int *bit)
{
    *offset = (long)hlp_pos;
    if (ct8 < 8)
        --*offset;
    *bit = ct8;
}

/* -- position the database to the specified byte and bit -- */
void SeekHelpLine(long offset, int bit)
{
    if (offset < 0 || (unsigned long)offset > hlp_size)
        return;
    hlp_pos = (unsigned long)offset;
    ct8 = bit;
    if (ct8 < 8) {
        in8 = hlp_getc();
        in8 <<= bit;
    }
}
