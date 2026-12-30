# K2 Paint

Draw with the mouse in the Commodore 64's 16 colours on a Wildbits / Foenix F256K2, and print
the drawing on a network printer. The start of a paint program, built with
[k2flat](../../k2flat/README.md).

It needs a PS/2 mouse. Printing needs a WizFi360 module and a printer that knows IPP with PWG
raster, as most made since about 2015 do.

| | |
| --- | --- |
| Left, right mouse button | draw with the colour marked L, or R |
| Click a colour with either button | gives that button the colour |
| F1 | hides and shows the menu and the palette. The drawing goes on below them |
| BRUSH | 1, 2, 4 or 8 pixels wide |
| CLEAR | a white page, after a question |
| WI-FI | shows the network and the K2's address, joins a network, resets the module |
| PRINTER | FIND lists the printers on the network that it can print on: click one, or press its number. Or type an address, `192.168.1.100` or with `:port` |
| PRINT | prints the drawing, 6.4 inches wide, without the menu |
| QUIT | restarts the K2, after a question |

In dialogs, RETURN is the first button and STOP (Esc) the last. The printer's address is kept
in `PAINT.CFG` on the SD card. The module itself remembers the network. Everything waits while
the module joins a network or sends a page.

## The code

| File | What |
| --- | --- |
| `paint.c` | the brush, the menu, the main loop |
| `ui.c` | the overlay: text, buttons and dialogs on tile map 0, in front of the bitmap |
| `net.c` | the Wi-Fi and printer dialogs |

Palette numbers 1 to 16 are the C64's colours 0 to 15, because 0 is see-through on tiles; 17 to
20 are the overlay's. Drawings cannot be saved yet, and there is no undo.
