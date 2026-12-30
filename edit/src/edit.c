/*  FreeDOS Editor

*/

/* I N C L U D E S /////////////////////////////////////////////////////// */

#include "dflat.h"

/* D E F I N E S ///////////////////////////////////////////////////////// */

#define CHARSLINE 80
#define LINESPAGE 66
/* define DELFILE to create a "delete file" menu item */

/* G L O B A L S ///////////////////////////////////////////////////////// */

extern DBOX PrintSetup;
char DFlatApplication[] = "Edit";
static char Untitled[] = "Untitled";
static int wndpos, /* LineStartsAt, StartLine, */ LineCtr, CharCtr;

/* P R O T O T Y P E S /////////////////////////////////////////////////// */

int classify_args(int, char *[], char *[], char *[]);
static int MemoPadProc(WINDOW, MESSAGE, PARAM, PARAM);
static void NewFile(WINDOW,char *);
static void SelectFile(WINDOW);
static void PadWindow(WINDOW, char *);
static void OpenPadWindow(WINDOW, char *,char *);
static BOOL LoadFile(WINDOW);
static void PrintPad(WINDOW);
static void SaveFile(WINDOW, int);
#ifdef DELFILE
static void DeleteFile(WINDOW);
#endif
static int EditDocProc(WINDOW, MESSAGE, PARAM, PARAM);
static char *NameComponent(char *);
static int PrintSetupProc(WINDOW, MESSAGE, PARAM, PARAM);
static void FixTabMenu(void);

/* F U N C T I O N S ///////////////////////////////////////////////////// */

int classify_args(int argc, char *rawargs[], char *fileargs[], char *optargs[])
{
    int index, jndex, kndex;
    char *argptr;

    /* skip index=0, aka argv[0]==edit.exe */
    for (index=1,jndex=0,kndex=0;index<argc;index++)
        {
        argptr = rawargs[index];
        if (*argptr == '/')
            {
            argptr++;
            optargs[kndex++] = argptr;
            } /* end if. */
        else
            {
            fileargs[jndex++] = argptr;
            } /* end else. */

        } /* end for. */

   return kndex;

} /* end classify_args. */

jmp_buf AllocError;

int main(void)
{
    WINDOW wnd;

    k2_edit_init();

    if (!LoadConfig()) {
        cfg.ScreenLines = SCREENHEIGHT;
    }
    cfg.ScreenLines = SCREENHEIGHT;

    if (!init_messages())
        return 1;

    /* Only legacy UI allocations jump here. Document operations handle
       allocation failures locally and keep the current event loop alive. */
    if (setjmp(AllocError))
        return 1;

    wnd = CreateWindow(APPLICATION, "Wildbits K2 Edit " VERSION, 0, 0, -1, -1,
        &MainMenu, NULL, MemoPadProc, MOVEABLE | SIZEABLE | HASBORDER | MINMAXBOX | HASSTATUSBAR);

    LoadHelpFile();
    SendMessage(wnd, SETFOCUS, TRUE, 0);

    if (setjmp(AllocError))
        SendMessage(ApplicationWindow, PAINT, 0, 0);
    while (dispatch_message())
        ;

    mouse_use_wheel(false);     /* other programs expect a plain mouse */
    k2_reset();
    return 0;
}

/* ------ open text files and put them into editboxes ----- */
static void PadWindow(WINDOW wnd, char *FileName)
{
    OpenPadWindow(wnd, FileName, NULL);
}

/* ------- window processing module for the Edit application window ----- */
static int MemoPadProc(WINDOW wnd,MESSAGE msg,PARAM p1,PARAM p2)
{
    int rtn;

    switch (msg)
        {
        case CREATE_WINDOW:
            rtn = DefaultWndProc(wnd, msg, p1, p2);
            if (cfg.InsertMode)
                SetCommandToggle(&MainMenu, ID_INSERT);

            if (cfg.WordWrap)
                SetCommandToggle(&MainMenu, ID_WRAP);

            FixTabMenu();
            return rtn;
        case COMMAND:
	    switch ((int)p1)
                {
		case ID_NEW:
		    NewFile(wnd,NULL);
		    return TRUE;
		case ID_OPEN:
		    SelectFile(wnd);
		    return TRUE;
		case ID_SAVE:
		    SaveFile(inFocus, FALSE);
		    return TRUE;
		case ID_SAVEAS:
		    SaveFile(inFocus, TRUE);
		    return TRUE;
                case ID_CLOSE:
                    if (inFocus != NULL && inFocus != wnd) {
                        SendMessage(inFocus, CLOSE_WINDOW, 0, 0);
                        SkipApplicationControls();
                    }
                    return TRUE;
#ifdef DELFILE
                case ID_DELETEFILE:
		    DeleteFile(inFocus);
		    return TRUE;
#endif
                case ID_PRINTSETUP:
                    DialogBox(wnd, &PrintSetup, TRUE, PrintSetupProc);
                    return TRUE;
		case ID_PRINT:
		    PrintPad(inFocus);
		    return TRUE;
                case ID_EXIT: 
                    break;
                case ID_WRAP:
                    cfg.WordWrap = GetCommandToggle(&MainMenu, ID_WRAP);
                    {
                        WINDOW cw = FirstWindow(wnd);
                        while (cw != NULL) {
                            if (GetClass(cw) == EDITBOX)
                                cw->WordWrapMode = cfg.WordWrap;
                            cw = NextWindow(cw);
                        }
                    }
                    return TRUE;
                case ID_INSERT:
                    cfg.InsertMode = GetCommandToggle(&MainMenu, ID_INSERT);
                    return TRUE;
		case ID_TAB0:
		    cfg.Tabs = 1; /* type-through TAB char mode -ea */
                    FixTabMenu(); /* show current value in tab menu */
		    return TRUE;
                case ID_TAB2:
                    cfg.Tabs = 2;
                    FixTabMenu(); /* show current value in tab menu */
		    return TRUE;
                case ID_TAB4:
                    cfg.Tabs = 4;
                    FixTabMenu();
		    return TRUE;
                case ID_TAB6:
                    cfg.Tabs = 6; 
                    FixTabMenu();
		    return TRUE;
                case ID_TAB8:
                    cfg.Tabs = 8;
                    FixTabMenu();
		    return TRUE;
#ifndef NOCALENDAR
                case ID_CALENDAR:
                    Calendar(wnd); 
                    return TRUE;
#endif
#if WITH_ASCIITAB			/* new 0.7c */
                case ID_ASCIITAB:
                    Asciitable(wnd); 
                    return TRUE;
#endif
		case ID_ABOUT:
		    {
		    char aboutMsg [] =
		               "          FreeDOS Edit           \n"
                               "          Version @              \n"
                               "                                 \n"
                               "   FreeDOS Edit is based on the  \n"
                               "   D-Flat application published  \n"
                               "   in Dr. Dobb's Journal.        \n"
                               "                                 \n"
                               "    \xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc4    \n"
                               "                                 \n"
                               "FreeDOS Edit is a clone of MS-DOS\n"
                               "editor for the FreeDOS Project   \n"
                               "Released under the GNU GPL License";
                    if (strchr(aboutMsg,'@') != NULL)
                        strncpy(strchr(aboutMsg,'@'), VERSION,
                            strlen(VERSION));
                        /* intentionally not terminating after VERSION! */
                    MessageBox("About FreeDOS Edit", aboutMsg);
                    }
		    return TRUE;
		default:
		    break;

                }
	    break;
	default:
	    break;
        }

    return DefaultWndProc(wnd, msg, p1, p2);

}

/* The New command. Open an empty editor window */
static void NewFile(WINDOW wnd, char *FileName)
{
    OpenPadWindow(wnd, Untitled,FileName);
}

/* Dialogs return absolute paths. FAT names are case insensitive. */
static WINDOW OpenDocument(WINDOW parent, const char *path, WINDOW except)
{
    WINDOW child;
    for (child = FirstWindow(parent); child; child = NextWindow(child)) {
        if (child != except && GetClass(child) == EDITBOX && child->extension &&
            stricmp(path, child->extension) == 0)
            return child;
    }
    return NULL;
}

static void SelectFile(WINDOW wnd)
{
    char path[MAXPATH];
    WINDOW existing;
    if (!OpenFileDialogBox("*.*", path))
        return;
    existing = OpenDocument(wnd, path, NULL);
    if (existing) {
        SendMessage(existing, SETFOCUS, TRUE, 0);
        SendMessage(existing, RESTORE, 0, 0);
    } else {
        OpenPadWindow(wnd, path, NULL);
    }
}

/* --- open a document window and load a file --- */
static void OpenPadWindow(WINDOW wnd, char *FileName,char *NewFileName)
{
    static WINDOW wnd1 = NULL;
    WINDOW wwnd;
    struct stat sb;
    char *Fname = FileName, *ermsg;
/*	char *Fnewname = NewFileName; */ /* ??? why is this here, not used */

    if (strcmp(FileName, Untitled))
        {
	if (stat(FileName, &sb))
            {
	    ermsg = DFmalloc(strlen(FileName)+20);
	    strcpy(ermsg, "No such file:\n");
	    strcat(ermsg, FileName);
	    ErrorMessage(ermsg);
	    free(ermsg);
	    return;
            }

	Fname = NameComponent(FileName);

        /* CRLF can double the disk size. LoadFile checks decoded bytes. */
        if (sb.st_size > 2UL * MAXTEXTLEN)
            {
            ermsg = DFmalloc(strlen(FileName)+100); /* alloc fixed 0.7a */
	    strcpy(ermsg, "File too large for this version of Edit:\n");
	    strcat(ermsg, FileName);
	    ErrorMessage(ermsg);
	    free(ermsg);
	    return;
            }

        } /* actual filename given */

    if (!k2_can_open_document()) {
        MemoryWarning();
        return;
    }
    wwnd = WatchIcon();
    wndpos += 2;
    if (NewFileName != NULL)
        Fname = NameComponent(NewFileName);

    if (wndpos == 20)
        wndpos = 2;

    wnd1 = CreateWindow(EDITBOX,
		Fname,
		(wndpos-1)*2, wndpos, 10, 40,
		NULL, wnd, EditDocProc,
		SHADOW     |
		MINMAXBOX  |
		CONTROLBOX |
		VSCROLLBAR |
		HSCROLLBAR |
		MOVEABLE   |
		HASBORDER  |
		SIZEABLE   |
                MULTILINE);

    if (cfg.ReadOnlyMode)		/* new feature in 0.7b */
        AddAttribute(wnd1, READONLY);
        /* needed because ReadOnlyMode must not make ALL text */
        /* entry fields read only, only EDITBOXes become r/o! */

    if (NewFileName != NULL)
        {
	/* Either a command line new file or one that's on the 
	disk to load - Either way, must set the extension
	to the given filename */

	wnd1->extension = DFmalloc(strlen(NewFileName) + 1);
	strcpy(wnd1->extension,NewFileName);
        }
    else
        {
        if (strcmp(FileName, Untitled))
            {
            wnd1->extension = DFmalloc(strlen(FileName) + 1);
            strcpy(wnd1->extension, FileName);
            if (!LoadFile(wnd1)) {
                SendMessage(wwnd, CLOSE_WINDOW, 0, 0);
                SendMessage(wnd1, CLOSE_WINDOW, 0, 0);
                return;
            }
            }
        else
            {
            SendMessage(wnd1, SETTEXT, (PARAM) "", 0);
            }
        }

    SendMessage(wwnd, CLOSE_WINDOW, 0, 0);
    SendMessage(wnd1, SETFOCUS, TRUE, 0);
    SendMessage(wnd1, MAXIMIZE, 0, 0); 

}

/* --- Load the notepad file into the editor text buffer --- */
static BOOL LoadFile(WINDOW wnd)
{
    static unsigned char chunk[512];
    unsigned pos = 0, size = 0;
    FILE *fp = fopen(wnd->extension, "rb");
    char *buf = NULL;
    const char *error = NULL;
    unsigned used = 0, capacity = 0, col = 0, lines = 0;
    int expand = -1, c;

    if (!fp) {
        ErrorMessage("Could not open file.");
        return FALSE;
    }
    for (;;) {
        unsigned count = 1;
        if (pos == size) {
            size = fread(chunk, 1, sizeof(chunk), fp);
            if (!size)
                break;
            pos = 0;
            handshake();
        }
        c = chunk[pos++];
        if (c == '\r')  /* Match the HAL's text-mode translation. */
            continue;
        if (!c) {
            error = "Cannot edit a file containing NUL bytes.";
            break;
        }
        if (c == '\t' && cfg.Tabs > 1) {
            if (expand < 0) {
                char prompt[80];
                sprintf(prompt, "Expand tabs at tab width %d?", cfg.Tabs);
                expand = YesNoBox(prompt);
            }
            if (expand) {
                count = cfg.Tabs - (col % cfg.Tabs);
                c = ' ';
            }
        }
        /* Line and column indices are signed 16-bit values. */
        if (!col)
            lines++;
        if (count > MAXTEXTLEN - used || lines > 32767U ||
                (c != '\n' && count > 32767U - col)) {
            error = "Text exceeds the editor's size or line limits.";
            break;
        }
        col = c == '\n' ? 0 : col + count;
        if (used + count + 3 > capacity) {
            char *next;
            capacity = min(used + count + 1024UL, MAXTEXTLEN + 3UL);
            next = k2_document_realloc(buf, capacity);
            if (!next) {
                error = "Not enough memory to load file.";
                break;
            }
            buf = next;
        }
        if (count == 1)
            buf[used] = c;
        else
            memset(buf + used, c, count);
        used += count;
    }
    if (ferror(fp))
        error = "Could not read the complete file.";
    fclose(fp);
    if (!error && buf) {
        if (!ReserveLines(wnd, lines))
            error = "Not enough memory for the line index.";
        else {
            /* Transfer ownership instead of copying the whole file via SETTEXT. */
            memset(buf + used, 0, 3);
            free(wnd->text);
            wnd->text = (unsigned char *)buf;
            wnd->textlen = (unsigned)used + 1;
            buf = NULL;
            BuildTextPointers(wnd);
            wnd->TextChanged = FALSE;
        }
    }
    free(buf);
    if (error)
        ErrorMessage((char *)error);
    return !error;
}

/* --- print the current notepad via IPP --- */
static void PrintPad(WINDOW wnd)
{
    static char errbuf[96];
    WINDOW mwnd;

    if (!*cfg.PrinterPort) {
        int found;
        mwnd = MomentaryMessage("Searching for IPP printers...");
        found = k2_discover_printers(errbuf, sizeof(errbuf));
        SendMessage(mwnd, CLOSE_WINDOW, 0, 0);
        if (found > 0) {
            strncpy(cfg.PrinterPort, k2_printers[0].address, sizeof(cfg.PrinterPort) - 1);
            cfg.PrinterPort[sizeof(cfg.PrinterPort) - 1] = '\0';
        } else if (found == 0) {
            ErrorMessage("No IPP printers found.\nUse File -> Print Setup to enter an IP.");
            return;
        } else {
            ErrorMessage(errbuf[0] ? errbuf : "Wi-Fi / printer discovery failed");
            return;
        }
    }

    mwnd = MomentaryMessage("Printing via IPP...");
    if (k2_ipp_print_text(cfg.PrinterPort, GetText(wnd),
                          cfg.LeftMargin, cfg.RightMargin,
                          cfg.TopMargin, cfg.BottomMargin,
                          errbuf, sizeof(errbuf))) {
        SendMessage(mwnd, CLOSE_WINDOW, 0, 0);
        MessageBox("Print", "Document sent to IPP printer.");
    } else {
        SendMessage(mwnd, CLOSE_WINDOW, 0, 0);
        ErrorMessage(errbuf[0] ? errbuf : "IPP print failed");
    }
}

static BOOL ConfirmDestination(const char *path)
{
    bool exists;
    static char prompt[MAXPATH + 48];
    unsigned i, out = 0;

    if (!k2_file_exists(path, &exists)) {
        ErrorMessage("Cannot check the destination. File not saved.");
        return FALSE;
    }
    if (!exists)
        return TRUE;

    /* Display the whole path within the 80-column screen. Put No first
       so an extra Enter after the filename cannot confirm replacement. */
    for (i = 0; path[i]; i++) {
        if (i && i % 60 == 0)
            prompt[out++] = '\n';
        prompt[out++] = path[i];
    }
    strcpy(prompt + out, "\nalready exists. Overwrite it?");
    return GenericMessage(NULL, "Confirm overwrite", prompt, 2, YesNoBoxProc,
                          No, Yes, ID_CANCEL, ID_OK, TRUE);
}

/* ---------- save a file to disk ------------ */
static void SaveFile(WINDOW wnd, int Saveas)
{
    char path[MAXPATH];
    const char *dest = wnd->extension;

    for (;;) {
        WINDOW progress;
        FILE *fp;
        BOOL saved = FALSE;
        if (!dest || Saveas) {
            if (!SaveAsDialogBox("*.*", NULL, path))
                return;
            dest = path;
        }
        if (OpenDocument(GetParent(wnd), dest, wnd)) {
            ErrorMessage("File is open in another window.\nChoose a different name.");
            return;
        }
        if (dest == path && !ConfirmDestination(path))
            return;
        progress = MomentaryMessage("Saving...");
        fp = fopen(dest, "wt");
        if (fp) {
            size_t len = strlen((char *)GetText(wnd));
            size_t written = fwrite(GetText(wnd), 1, len, fp);
            /* The SD wrapper flushes and commits the directory entry on close. */
            int result = fclose(fp);
            saved = written == len && result == 0;
        }
        SendMessage(progress, CLOSE_WINDOW, 0, 0);
        if (saved) {
            if (dest == path) {
                wnd->extension = DFrealloc(wnd->extension, strlen(path) + 1);
                strcpy(wnd->extension, path);
                AddTitle(wnd, NameComponent(path));
            }
            wnd->TextChanged = FALSE;
            return;
        }
        if (!YesNoBox("Could not save file. Try another location?"))
            return;
        Saveas = TRUE;
    }
}

/* -------- delete a file ------------ */
#ifdef DELFILE
static void DeleteFile(WINDOW wnd)
{
    if (wnd->extension != NULL)    {
	if (strcmp(wnd->extension, Untitled))    {
	    char *fn = NameComponent(wnd->extension);
	    if (fn != NULL)    {
		char msg[150];
		sprintf(msg, "Delete %s?", (strlen(fn)>100) ? "file" : fn);
		if (YesNoBox(msg)) {
		    unlink(wnd->extension);
		    SendMessage(wnd, CLOSE_WINDOW, 0, 0);
		}
	    }
	}
    }
}
#endif

/* ------ display the row and column in the statusbar ------ */
static void ShowPosition(WINDOW wnd)
{
    /* This is where we place the "INS" display */
    char status[40], *InsModeText;
    if (WheelScrolling)
        return;
    if (wnd->InsertMode)
        {
        InsModeText = "INS ";           /* Not on */
        }
    else
        {
        InsModeText = "OVER";           /* "Insert" (Overtype!?) is on */
        }

    if (WindowWidth(wnd) < 50) /* auto-condense new in EDIT 0.7 */
        {
        sprintf(status, "%c %c Li:%d Co:%d", 
            (cfg.ReadOnlyMode) ? 'R' : (wnd->TextChanged ? '*' : ' '),
            InsModeText[0], (wnd->CurrLine)+1, (wnd->CurrCol)+1);
            /* 1-based column / row are nicer for humans (EDIT 0.7b) */
            /* new flag char R for readonly added 0.7b */
        }
    else
        sprintf(status, "%c %4s  Line: %4d  Col: %3d ",
            (cfg.ReadOnlyMode) ? 'R' : (wnd->TextChanged ? '*' : ' '),
            InsModeText, (wnd->CurrLine)+1, (wnd->CurrCol)+1);
            /* 1-based column / row are nicer for humans (EDIT 0.7b) */
            /* new flag char R for readonly added 0.7b */
    SendMessage(GetParent(wnd), ADDSTATUS, (PARAM) status, 0);

}

/* ----- window processing module for the editboxes ----- */
static int EditDocProc(WINDOW wnd,MESSAGE msg,PARAM p1,PARAM p2)
{
    int rtn;
    switch (msg)    {
	case SETFOCUS:
			if ((int)p1)    {
				wnd->InsertMode = GetCommandToggle(&MainMenu, ID_INSERT);
				wnd->WordWrapMode = GetCommandToggle(&MainMenu, ID_WRAP);
			}
	    rtn = DefaultWndProc(wnd, msg, p1, p2);
	    if ((int)p1 == FALSE)
		SendMessage(GetParent(wnd), ADDSTATUS, 0, 0);
	    else 
		ShowPosition(wnd);
	    return rtn;
	case KEYBOARD_CURSOR:
	    rtn = DefaultWndProc(wnd, msg, p1, p2);
	    ShowPosition(wnd);
	    return rtn;
	case COMMAND:
	    if (cfg.ReadOnlyMode && TestAttribute(wnd, READONLY)) {
    	    	/* read only mode added 0.7b */
	        switch ((int)p1) {
	            case ID_REPLACE:
	            case ID_CUT:
	            case ID_PASTE:
	            case ID_DELETETEXT:
	            case ID_CLEAR:
	            case ID_PARAGRAPH:
	                beep();
	                return TRUE;	/* consume event */
	        }
	    }
		switch ((int) p1)       {
			case ID_SEARCH:
				SearchText(wnd);
				return TRUE;
			case ID_REPLACE:
				ReplaceText(wnd);
				return TRUE;
			case ID_SEARCHNEXT:
				SearchNext(wnd);
				return TRUE;
			case ID_CUT:
				if (!CopyToClipboard(wnd))
					return TRUE;
				SendMessage(wnd, COMMAND, ID_DELETETEXT, 0);
				SendMessage(wnd, PAINT, 0, 0);
				return TRUE;
			case ID_COPY:
				if (!CopyToClipboard(wnd))
					return TRUE;
				ClearTextBlock(wnd);
				SendMessage(wnd, PAINT, 0, 0);
				return TRUE;
			case ID_PASTE:
				PasteFromClipboard(wnd);
				SendMessage(wnd, PAINT, 0, 0);
				SendMessage(wnd, KEYBOARD_CURSOR, WndCol, wnd->WndRow);
				return TRUE;
			case ID_DELETETEXT:
			case ID_CLEAR:
				rtn = DefaultWndProc(wnd, msg, p1, p2);
				SendMessage(wnd, PAINT, 0, 0);
				return rtn;
			case ID_HELP:
				DisplayHelp(wnd, "MEMOPADDOC");
				return TRUE;
			case ID_WRAP:
				SendMessage(GetParent(wnd), COMMAND, ID_WRAP, 0);
				wnd->WordWrapMode = cfg.WordWrap;
				return TRUE;
			case ID_INSERT:
				SendMessage(GetParent(wnd), COMMAND, ID_INSERT, 0);
				wnd->InsertMode = cfg.InsertMode;
				SendMessage(NULL, SHOW_CURSOR, wnd->InsertMode, 0);
				return TRUE;
			default:
				break;
	    	} 	/* end of switch int p1 */
	    break;	/* end of case COMMAND  */
	case CLOSE_WINDOW:
	    if (wnd->TextChanged)
            {
            char *cp;
            BOOL saveAsFlag = 0;
            cp = DFmalloc(75+strlen(GetTitle(wnd)));
            strcpy(cp, "             The file\n            '");
            strcat(cp, GetTitle(wnd));
            strcat(cp, "'\nhas not been saved yet.  Save it now?");

            saveAsOnClose:
            SendMessage(wnd, SETFOCUS, TRUE, 0);
            if (YesNoBox(cp)) {            
                SendMessage(GetParent(wnd), COMMAND,
                    (saveAsFlag ? ID_SAVEAS : ID_SAVE), 0);
                if (wnd->TextChanged) { /* still unsaved changes? */
                  ErrorMessage("File could not be saved! Try to save elsewhere.");
                  saveAsFlag = 1;
                  goto saveAsOnClose; /* do not let user leave yet */
                } /* still unsaved */
            } /* user selected "yes", save before closing window */
            free(cp);
            } /* modified file - suggested to save */

        wndpos = 0;
	    if (wnd->extension != NULL)
            {
            free(wnd->extension);
            wnd->extension = NULL;
            }
	    break;
	default:
	    break;
    }
    return DefaultWndProc(wnd, msg, p1, p2);
}

/* -- point to the name component of a file specification -- */
static char *NameComponent(char *FileName)
{
    char *Fname = strrchr(FileName, '/');
    char *bs = strrchr(FileName, '\\');
    if (bs && (!Fname || bs > Fname))
        Fname = bs;
    if (Fname == NULL)
        if ((Fname = strrchr(FileName, ':')) == NULL)
            Fname = FileName - 1;
    return Fname + 1;
}

static void PopulatePrinterList(WINDOW wnd)
{
    int i;
    static char item[80];
    WINDOW cwnd = ControlWindow(&PrintSetup, ID_PRINTERPORT);
    if (cwnd != NULL && cwnd->extension != NULL)
        SendMessage((WINDOW)cwnd->extension, CLEARTEXT, 0, 0);
    for (i = 0; i < k2_printer_count; i++) {
        snprintf(item, sizeof(item), "%.20s [%s]",
                 k2_printers[i].name, k2_printers[i].address);
        PutComboListText(wnd, ID_PRINTERPORT, item);
    }
    if (k2_printer_count > 0 && !*cfg.PrinterPort) {
        strncpy(cfg.PrinterPort, k2_printers[0].address, sizeof(cfg.PrinterPort) - 1);
        cfg.PrinterPort[sizeof(cfg.PrinterPort) - 1] = '\0';
    }
    PutItemText(wnd, ID_PRINTERPORT, cfg.PrinterPort);
}

static int PrintSetupProc(WINDOW wnd, MESSAGE msg, PARAM p1, PARAM p2)
{
	int rtn, mar;
	char marg[10];
	static char entry[64];
	static char errbuf[96];
	WINDOW cwnd;
    switch (msg)    {
		case CREATE_WINDOW:
		    rtn = DefaultWndProc(wnd, msg, p1, p2);
			PopulatePrinterList(wnd);
			for (mar = CHARSLINE; mar >= 0; --mar)  {
				sprintf(marg, "%3d", mar);
				PutItemText(wnd, ID_LEFTMARGIN, marg);
				PutItemText(wnd, ID_RIGHTMARGIN, marg);
			}
			for (mar = LINESPAGE; mar >= 0; --mar)  {
				sprintf(marg, "%3d", mar);
				PutItemText(wnd, ID_TOPMARGIN, marg);
				PutItemText(wnd, ID_BOTTOMMARGIN, marg);
			}
			cwnd = ControlWindow(&PrintSetup, ID_LEFTMARGIN);
			SendMessage(cwnd, LB_SETSELECTION,
				CHARSLINE-cfg.LeftMargin, 0);
			cwnd = ControlWindow(&PrintSetup, ID_RIGHTMARGIN);
			SendMessage(cwnd, LB_SETSELECTION,
				CHARSLINE-cfg.RightMargin, 0);
			cwnd = ControlWindow(&PrintSetup, ID_TOPMARGIN);
			SendMessage(cwnd, LB_SETSELECTION,
				LINESPAGE-cfg.TopMargin, 0);
			cwnd = ControlWindow(&PrintSetup, ID_BOTTOMMARGIN);
			SendMessage(cwnd, LB_SETSELECTION,
				LINESPAGE-cfg.BottomMargin, 0);
			return rtn;
		case COMMAND:
			if ((int) p1 == ID_DISCOVER && (int) p2 == 0) {
				int found;
				WINDOW mwnd = MomentaryMessage("Searching for IPP printers...");
				found = k2_discover_printers(errbuf, sizeof(errbuf));
				SendMessage(mwnd, CLOSE_WINDOW, 0, 0);
				if (found > 0) {
					strncpy(cfg.PrinterPort, k2_printers[0].address,
					        sizeof(cfg.PrinterPort) - 1);
					cfg.PrinterPort[sizeof(cfg.PrinterPort) - 1] = '\0';
					PopulatePrinterList(wnd);
					snprintf(entry, sizeof(entry), "Found %d IPP printer%s.",
					         found, found == 1 ? "" : "s");
					MessageBox("IPP Discovery", entry);
				} else if (found == 0) {
					ErrorMessage("No IPP printers answered on the network.");
				} else {
					ErrorMessage(errbuf[0] ? errbuf : "Discovery failed");
				}
				return TRUE;
			}
			if ((int) p1 == ID_WIFISETUP && (int) p2 == 0) {
				WifiSetupDialog(wnd);
				return TRUE;
			}
			if ((int) p1 == ID_OK && (int) p2 == 0) {
				GetItemText(wnd, ID_PRINTERPORT, entry, sizeof(entry) - 1);
				k2_extract_printer_addr(entry, cfg.PrinterPort, sizeof(cfg.PrinterPort));
				cwnd = ControlWindow(&PrintSetup, ID_LEFTMARGIN);
				cfg.LeftMargin = CHARSLINE -
					SendMessage(cwnd, LB_CURRENTSELECTION, 0, 0);
				cwnd = ControlWindow(&PrintSetup, ID_RIGHTMARGIN);
				cfg.RightMargin = CHARSLINE -
					SendMessage(cwnd, LB_CURRENTSELECTION, 0, 0);
				cwnd = ControlWindow(&PrintSetup, ID_TOPMARGIN);
				cfg.TopMargin = LINESPAGE -
					SendMessage(cwnd, LB_CURRENTSELECTION, 0, 0);
				cwnd = ControlWindow(&PrintSetup, ID_BOTTOMMARGIN);
				cfg.BottomMargin = LINESPAGE -
					SendMessage(cwnd, LB_CURRENTSELECTION, 0, 0);
			}
			break;
	default:
	    break;
	}
    return DefaultWndProc(wnd, msg, p1, p2);
}

static void FixTabMenu(void)
{
	char *cp = GetCommandText(&MainMenu, ID_TABS);
	if (cp != NULL) {
		cp = strchr(cp, '(');
		if (cp != NULL) {
			*(cp+1) = (cfg.Tabs>1) ? (cfg.Tabs + '0') : '-';
			if (GetClass(inFocus) == POPDOWNMENU)
				SendMessage(inFocus, PAINT, 0, 0);
		}
	}
}

/* Prep....Menu are called to activate drop-downs in the main menu bar */
void PrepFileMenu(void *w, struct Menu *mnu)
{
    WINDOW wnd = w;

    if (mnu != NULL) {}; /* unused parameter! */

    DeactivateCommand(&MainMenu, ID_SAVE);
    DeactivateCommand(&MainMenu, ID_SAVEAS);
    DeactivateCommand(&MainMenu, ID_CLOSE);
/*  DeactivateCommand(&MainMenu, ID_DELETEFILE); */
    DeactivateCommand(&MainMenu, ID_PRINT);

    if (cfg.ReadOnlyMode) {		/* new in 0.7b */
        DeactivateCommand(&MainMenu, ID_NEW);
        DeactivateCommand(&MainMenu, ID_DOS); /* make viewer mode "safe" */
    }

    if (wnd != NULL && GetClass(wnd) == EDITBOX)
        {
        if (isMultiLine(wnd))
            {
            if (!cfg.ReadOnlyMode) {	/* new in 0.7b */
                ActivateCommand(&MainMenu, ID_SAVE);
                ActivateCommand(&MainMenu, ID_SAVEAS);
            }
            ActivateCommand(&MainMenu, ID_CLOSE);
/*          ActivateCommand(&MainMenu, ID_DELETEFILE);  */
            ActivateCommand(&MainMenu, ID_PRINT);
            }

	}

}

void PrepSearchMenu(void *w, struct Menu *mnu)
{
    WINDOW wnd = w;

    if (mnu != NULL) {}; /* unused parameter! */

    DeactivateCommand(&MainMenu, ID_SEARCH);
    DeactivateCommand(&MainMenu, ID_REPLACE);
    DeactivateCommand(&MainMenu, ID_SEARCHNEXT);

    if (wnd != NULL && GetClass(wnd) == EDITBOX) {
	if (isMultiLine(wnd))   {
	    ActivateCommand(&MainMenu, ID_SEARCH);
            if (!cfg.ReadOnlyMode) {	/* new in 0.7b */
	        ActivateCommand(&MainMenu, ID_REPLACE);
	    }
	    ActivateCommand(&MainMenu, ID_SEARCHNEXT);
	}
    }
}

void PrepEditMenu(void *w, struct Menu *mnu)
{
    WINDOW wnd = w;

    if (mnu != NULL) {}; /* unused parameter! */

    DeactivateCommand(&MainMenu, ID_CUT);
    DeactivateCommand(&MainMenu, ID_COPY);
    DeactivateCommand(&MainMenu, ID_CLEAR);
    DeactivateCommand(&MainMenu, ID_DELETETEXT);
    DeactivateCommand(&MainMenu, ID_PARAGRAPH);
    DeactivateCommand(&MainMenu, ID_PASTE);
    DeactivateCommand(&MainMenu, ID_UNDO);
    DeactivateCommand(&MainMenu, ID_UPCASE);	/* new in 0.7d */
    DeactivateCommand(&MainMenu, ID_DOWNCASE);	/* new in 0.7d */
    ActivateCommand(&MainMenu, ID_WORDCOUNT);	/* new in 0.7d */
    if (wnd != NULL && GetClass(wnd) == EDITBOX) {
	if (isMultiLine(wnd) &&
	    (!cfg.ReadOnlyMode)) {	/* new mode in 0.7b */

	    if (TextBlockMarked(wnd))       {
		ActivateCommand(&MainMenu, ID_CUT);
		ActivateCommand(&MainMenu, ID_COPY);
		ActivateCommand(&MainMenu, ID_CLEAR);
		ActivateCommand(&MainMenu, ID_DELETETEXT);
                ActivateCommand(&MainMenu, ID_UPCASE); /* new in 0.7d */
                ActivateCommand(&MainMenu, ID_DOWNCASE); /* new in 0.7d */
	    }
	    ActivateCommand(&MainMenu, ID_PARAGRAPH);
	    if (!TestAttribute(wnd, READONLY) &&
		Clipboard != NULL)
		ActivateCommand(&MainMenu, ID_PASTE);
	    if (wnd->DeletedText != NULL)
		ActivateCommand(&MainMenu, ID_UNDO);
	} /* editable non-empty EDITBOX */
    }
}

