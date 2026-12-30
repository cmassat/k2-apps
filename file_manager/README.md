# WildBits K2 File Manager

Browse and manage a FAT32 SD card from an 80-column, mouse-enabled screen.

## Controls

| Action | Mouse | Keyboard |
| --- | --- | --- |
| Select an entry | Click its row | Up / Down, or hold to repeat |
| Open a folder or launch a PGZ | Double-click its row or click **Open** | Enter |
| Go to the parent folder | **Parent** | Backspace |
| Scroll | Wheel or **Page up** / **Page down** | Left / Right to page, Home to start |
| Create a directory | **New folder** | N |
| Copy or move a file | **Copy** or **Move** | C or M |
| Rename a file or directory | **Rename** | F2 |
| Delete a file | **Delete**, then **OK** | D, then Enter |
| Refresh the list or retry the SD mount | **Refresh** | R |
| Exit | **Quit** | Q or Esc |

For **Copy** and **Move**, type a filename to use the current directory, or
enter a destination such as `/WORK/NEW.TXT`. Relative paths like
`WORK/NEW.TXT` also work. The destination directory must exist. Enter or **OK**
commits a prompt, and Escape or **Cancel** dismisses it. Existing destination
names are protected from overwrite.

**Rename** takes a new name in the current directory. It updates the FAT32
directory entries and keeps the existing contents and metadata.
**Move** writes a new copy of a file and removes its source after the
destination write succeeds. It needs enough free space for the copy. Names follow
k2flat's 52-character limit, and the browser supports up to 8,192 entries per
directory.

## Launching PGZ programs

Select a `.PGZ` on the SD card and press Enter, click **Open**, or double-click
it. The launched program takes over the K2. Reopen File Manager from the SD
launcher to return.

The loader reads both PGZ header formats and validates every segment before
starting the program. It runs with flat memory and flat I/O already enabled,
enters bank-zero programs in emulation mode, and enters far addresses in
65816 native mode. Programs that need firmware services or the original
banked I/O setup should still be launched through pexec. The staging limit is
just under 512 KiB. A PGZ whose segments overlap the staging area, handoff
code, or reserved low-memory areas is rejected.

PGZ format reference: [pexec](https://github.com/wildbitscomputing/pexec).
