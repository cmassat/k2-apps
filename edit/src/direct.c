/* ---------- direct.c (Wildbits F256K2 / k2flat SD card) --------- */

#include "dflat.h"

#define MAX_DIR_ENTRIES 512

static far_t dir_sram = 0;
static char path[MAXPATH];
static char drive[MAXDRIVE];
static char dir[MAXDIR];
static char name[MAXFILE];
static char ext[MAXEXT];

static bool match_wildcard(const char *pat, const char *str)
{
    if (!pat || !*pat || strcmp(pat, "*.*") == 0 || strcmp(pat, "*") == 0)
        return true;
    while (*pat && *str) {
        if (*pat == '*') {
            pat++;
            if (!*pat)
                return true;
            while (*str) {
                if (match_wildcard(pat, str))
                    return true;
                str++;
            }
            return false;
        } else if (*pat == '?' || tolower((unsigned char)*pat) == tolower((unsigned char)*str)) {
            pat++;
            str++;
        } else {
            return false;
        }
    }
    while (*pat == '*')
        pat++;
    if (*pat == '.' && pat[1] == '*' && !*str)
        return true;
    return (*pat == '\0' && *str == '\0');
}

/* ----- Create unambiguous path from file spec, optionally changing directory ------ */
void CreatePath(char *spath, char *fspec, int InclName, int Change)
{
    int cm = 0;
    char currdir[MAXPATH];
    char *cp;

    if (!Change)
        getcwd(currdir, sizeof(currdir));

    *drive = *dir = *name = *ext = '\0';
    fnsplit(fspec, drive, dir, name, ext);

    if (!InclName)
        *name = *ext = '\0';
    if (*ext)
        cm |= EXTENSION;
    if (InclName && *name)
        cm |= FILENAME;
    if (*dir)
        cm |= DIRECTORY;

    if (cm & DIRECTORY) {
        size_t l = strlen(dir);
        cp = dir + l - 1;
        if ((*cp == '/' || *cp == '\\') && l > 1)
            *cp = '\0';
        chdir(dir);
    }

    getcwd(dir, sizeof(dir));

    if (InclName) {
        if (!(cm & FILENAME))
            strcpy(name, "*");
        if (!(cm & EXTENSION) && strchr(fspec, '.') != NULL)
            strcpy(ext, ".*");
    } else {
        *name = *ext = '\0';
    }

    {
        size_t l = strlen(dir);
        if (l == 0 || dir[l - 1] != '/')
            strcat(dir, "/");
    }

    if (spath != NULL)
        fnmerge(spath, "", dir, name, ext);

    if (!Change)
        chdir(currdir);
}

static int dircmp(const void *c1, const void *c2)
{
    return stricmp(*(char * const *)c1, *(char * const *)c2);
}

static BOOL BuildList(WINDOW wnd, char *fspec, BOOL dirs)
{
    CTLWINDOW *ct = FindCommand(wnd->extension,
                                dirs ? ID_DIRECTORY : ID_FILES, LISTBOX);
    WINDOW lwnd;
    /* Sort pointers into the stable SRAM listing instead of allocating
       another heap copy of every name while a save dialog is open. */
    static char *dirlist[MAX_DIR_ENTRIES];
    unsigned bytes = 0;
    int i = 0;
    unsigned count, k;
    K2DirEntry *entry;

    if (ct == NULL)
        return TRUE;

    lwnd = ct->wnd;
    SendMessage(lwnd, CLEARTEXT, 0, 0);

    if (!k2_sd_ok()) {
        SendMessage(lwnd, SHOW_WINDOW, 0, 0);
        return FALSE;
    }

    if (!dir_sram) {
        dir_sram = sram_alloc((unsigned long)MAX_DIR_ENTRIES * (unsigned long)sizeof(K2DirEntry));
        if (!dir_sram)
            return FALSE;
    }

    count = load_dir(dir_sram, (unsigned long)MAX_DIR_ENTRIES * (unsigned long)sizeof(K2DirEntry));

    for (k = 0; k < count; k++) {
        bool is_dir;
        entry = (K2DirEntry *)dir_sram + k;
        is_dir = (entry->attr & K2_DIR_FOLDER) != 0;
        if (dirs) {
            if (!is_dir || strcmp(entry->name, ".") == 0)
                continue;
        } else {
            if (is_dir)
                continue;
            if (!match_wildcard(fspec, entry->name))
                continue;
        }
        dirlist[i++] = entry->name;
        bytes += strlen(entry->name) + 1;
    }

    if (i) {
        int j;
        qsort(dirlist, (size_t)i, sizeof(char *), dircmp);
        lwnd->text = calloc(1, bytes + 2);
        if (!lwnd->text) {
            MemoryWarning();
            SendMessage(lwnd, SHOW_WINDOW, 0, 0);
            return FALSE;
        }
        lwnd->textlen = bytes;
        for (j = 0; j < i; j++)
            SendMessage(lwnd, ADDTEXT, (PARAM)dirlist[j], 0);
    }

    SendMessage(lwnd, SHOW_WINDOW, 0, 0);
    return TRUE;
}

BOOL BuildFileList(WINDOW wnd, char *fspec)
{
    return BuildList(wnd, fspec, FALSE);
}

void BuildDirectoryList(WINDOW wnd)
{
    BuildList(wnd, "*.*", TRUE);
}

void BuildDriveList(WINDOW wnd)
{
    CTLWINDOW *ct = FindCommand(wnd->extension, ID_DRIVE, LISTBOX);
    if (ct != NULL) {
        WINDOW lwnd = ct->wnd;
        SendMessage(lwnd, CLEARTEXT, 0, 0);
        if (k2_sd_ok())
            SendMessage(lwnd, ADDTEXT, (PARAM)"[-SD-]", 0);
        else
            SendMessage(lwnd, ADDTEXT, (PARAM)"(no SD)", 0);
        SendMessage(lwnd, SHOW_WINDOW, 0, 0);
    }
}

void BuildPathDisplay(WINDOW wnd)
{
    CTLWINDOW *ct = FindCommand(wnd->extension, ID_PATH, TEXT);
    if (ct != NULL) {
        WINDOW lwnd = ct->wnd;
        getcwd(path, sizeof(path));
        SendMessage(lwnd, SETTEXT, (PARAM)path, 0);
        SendMessage(lwnd, PAINT, 0, 0);
    }
}
