# Print Happens

Signs, greeting cards, letterheads and banners on a Wildbits / Foenix F256K2, in the manner of
the Print Shop of 1985: pick a border, a graphic and a font, type a few lines, and print it on
a network printer. Built with [k2flat](../../k2flat/README.md).

**`PRINTHAP.LIB` has to be on the SD card**: it is the artwork, 548 pictures, borders, patterns
and fonts in 1.2 MB. The program reads all of it when it starts, in about seven seconds. It can be
in any folder. A program is not told where it was started from, so this one looks in the root, then
in `PRINTHAP`, then in all folders up to four deep. That takes about 0.06 seconds a folder, and it
gives up after 400.

Printing needs a WizFi360 module and a printer that knows IPP with PWG raster, as most made since
about 2015 do.

## Using it

| | |
| --- | --- |
| Arrows, RETURN | choose. What is marked is shown at once; the next key does not wait for it |
| A letter | goes to the next name that starts with it |
| STOP (Esc) | goes back |
| Mouse | click what you want, and once more to take it. The right button goes back |
| Joystick | works too, but for typing |

SIGN, GREETING CARD, LETTERHEAD and BANNER each offer ready-made designs to change, or DESIGN
YOUR OWN, which asks for one part after the other. Then all parts are in one list, to change
in any order, with PRINT and SAVE. Cards have a front and an inside, letterheads a top and a
bottom.

While typing the message: F1 changes the size of a line, F3 its style (solid, outline, shadow,
3-D, reversed), F5 its place, and F7 is done. After the front of a card or the top of a
letterhead the program asks whether to go on with the other half or to finish. FILL makes a line as large as fits.

- **Cards** come out on one sheet. Fold it in half twice, with the print outside.
- **Banners** run along the paper over several pages. Trim their ends and tape them together.
- **Colors**: art in one ink can have any of eight. Color graphics have their own. A design in
  black only is sent as grey, which is quicker.
- A page takes one to two minutes, because the Wi-Fi module is on a serial line. STOP ends it.

Designs are saved as `NAME.PHD` and the printer's address as `PRINTHAP.CFG`, both in the folder of
`PRINTHAP.LIB`. To move the program, move these along.
There is no editor for graphics yet.

## The code

| File | What |
| --- | --- |
| `src/printhap.c` | menus, the steps of a design, the message editor |
| `src/design.c` | what is in a design and where it goes on its panel |
| `src/ready.c` | the ready-made designs, as small scripts |
| `src/text.c` | lines of text in a font and a style |
| `src/render.c`, `fast.s` | rows of dots from a list of pictures, at any size and turned |
| `src/preview.c` | those rows on the screen, 3 x 3 dots to a pixel |
| `src/page.c`, `print.c` | those rows on paper, at 300 dots per inch |
| `src/lib.c`, `files.c`, `net.c`, `ui.c` | the artwork, saved designs, Wi-Fi and printers, the screen |

`fast.c` is `fast.s` in C, for the PC and for checking. The artwork goes to three places in
memory, one of them behind the variables. The fonts `crook`, `drolboy`, `f0`,
`karateka`, `s0` and `thief` are not in the library because their files are incomplete, and of
`BLOCK`, `PARTY` and `RSVP` only the small size is.
