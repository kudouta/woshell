English | [日本語](README.ja.md)

# VTermLib — a VT102-class terminal emulator library

A static library (`.a`) that lets a program control the screen just by writing text that contains escape sequences. It supports cursor movement, erasing, character attributes, scrolling regions, double-width and double-height lines, and more. It behaves like a DEC VT102, with a few commonly used xterm features added.

Unlike a terminal on a serial line, the "host" that this terminal talks to is the program that uses the library. Replies from the terminal (such as the cursor position) are therefore also read by the program, with `vt_getc` ("Functions to call" below).

The library is machine-independent. It uses the screen, keyboard, timer and bell through the interface headers of the machine layer (`../hal`): `video.h`, `keyboard.h`, `timer.h` and `beep.h`.

What it offers:

- Characters are 6 × 12 pixels (about 12 points, since the screen is about 72dpi), and the screen is **85 columns × 28 rows**. The font is a text file that you can edit or replace (a different size also changes the number of columns and rows).
- Bold, underline, reverse, blinking and invisible character attributes, and the DEC line-drawing characters
- Double-width and double-height lines (DECDWL / DECDHL)
- A choice of jump scrolling (a whole line at a time) and smooth scrolling (a few pixels at a time, DECSCLM)
- On receiving a bell (BEL), it plays a short sound (880Hz, 120ms) with the machine layer's bell (`beep.h`). Another BEL during the sound restarts it, so bells sent in a row merge into one sound
- The xterm alternate screen (switching to a second screen, with `CSI ? 1049 h` and so on) and cursor shapes (DECSCUSR)

| Output | Contents |
|---|---|
| `build/libvterm.a` | The terminal library (`vt.o`, `vtcore.o`, `vtdraw.o`). Includes the font |
| `build/vterm1440.img` | Floppy image of the demo: `demo/main.c` linked with `libvterm.a`, the machine layer's `libse30.a` and `libc.a` |

## Building

In this folder, run `make` on Linux, or `wsl make` on Windows.

```
make                # library and demo (build/vterm1440.img, a 1.44MB floppy. Also builds the machine layer and libc)
make lib            # library only
make test           # test the terminal core on the PC
```

- **Real hardware**: in a Windows administrator Command Prompt, go to this folder and run `python ../hal/tools/se30/writefloppy.py build/vterm1440.img` to write the floppy
- **MAME**: in the woshell folder, run `mame macse30 -flop1 vtermlib/build/vterm1440.img`. Supply your own SE/30 ROM

To use another font, run `make FONT=assets/font/other-file.txt`. The font is built into `libvterm.a` at compile time, and the number of columns and rows is set from its size at the same time. Rebuild the library after changing the font.

## Demo

A menu appears at startup. Choose with the number keys.

| Key | Contents |
|---|---|
| 1 | Combinations of character attributes (SGR), ASCII, the DEC line-drawing characters, switching character sets with SO / SI, the UK character set |
| 2 | A box and a table drawn with line-drawing characters |
| 3 | Double-width and double-height lines (with attributes and blinking) |
| 4 | Scrolling regions, jump and smooth scrolling, reverse index (RI), scrolling a region (SU / SD) |
| 5 | Inserting and deleting characters and lines (ICH, DCH, IL, DL, ECH, insert mode IRM), erasing lines (EL) |
| 6 | Bell |
| 7 | Shows in hexadecimal the bytes that keys send. 1 toggles DECCKM (what the arrow keys send), 2 toggles DECKPAM (what the keypad sends), and 3 asks the terminal for DA (terminal type), the cursor position and the size. Control-C returns |
| 8 | Sends what you type straight to the terminal (so you can try ESC [ 7 m and so on by hand). Control-C returns |
| 9 | Measures the speed (the time to print 300 lines, and where it goes) |
| 0 | DECALN (fills the screen with E), reversing the whole screen, the 6 cursor shapes, the alternate screen |

## Linking from another project

With no operating system there is no way to load a library at run time (dynamic linking), so this is a static library (`.a`) rather than a `.so`. Only the functions you use are linked in.

```make
VT  := vtermlib
HAL := hal
CFLAGS += -I$(VT)/src -I$(VT)/build -I$(HAL)/include -I$(HAL)/se30 -Ilibc/src
stage2.elf: main.o
	$(CC) $(LDFLAGS) -T $(HAL)/se30/stage2.ld -o $@ $(HAL)/build/crt0.o $^ \
	    -L$(VT)/build -L$(HAL)/build -lvterm -lse30 libc/build/libc.a -lgcc
```

- `LDFLAGS` needs `-nostdlib -static -no-pie -Wl,--defsym=LOAD_ADDR=0x80000` (`stage2.ld` uses `LOAD_ADDR`).
- **Link order**: `-lvterm -lse30 libc/build/libc.a -lgcc` (libvterm uses functions of the machine layer, and both use `memcpy` and others). `../libc/README.md` explains why `libc.a` is given as a path.
- **Call order**: `platform_init()` → `keyboard_init()` → `beep_init()` → `vt_init()`
- To send `printf` (`../libc`) to the terminal, provide `fmt_putc` (`fmt.h`) and call `vt_putc` in it (see `demo/main.c`).
- How to use the machine layer (providing `trap_fatal` and so on) is in `../hal/README.md`.

## Functions to call

```c
#include "vt.h"
#include "fmt.h"

vt_init();                              /* after platform_init, keyboard_init, beep_init */
printf("\033[1mBold\033[m and \033[7mreverse\033[m\n");
printf("\033#6Double width\n");
int c = vt_getc_wait();                 /* a key. Arrow keys arrive as bytes such as ESC [ A */
```

| Function | Description |
|---|---|
| `vt_putc` / `vt_write` / `vt_puts` | Write 1 character / n bytes / a string to the terminal. `printf` also goes through `vt_putc` |
| `vt_set_onlcr(on)` | If 1, converts `'\n'` to `"\r\n"` (like onlcr on a Unix terminal. Initially 1) |
| `vt_flush` | Updates the screen. Even without calling it, the screen is updated automatically about every 1/20 second during output |
| `vt_idle` | Call this while the program has nothing to do (updates the screen, handles blinking, reads the keyboard) |
| `vt_getc` / `vt_getc_wait` | Return 1 byte of input (keys and terminal replies). `vt_getc` returns -1 if there is none. `vt_getc_wait` waits for input |
| `vt_cols` / `vt_rows` | Return the number of columns / rows of the screen |
| `vt_cursor_col` | Returns the cursor column (from 0) |
| `vt_redraw` | Redraws the whole screen (call it after changing VRAM directly) |
| `vt_draw_bitmap(x, y, w, h, bits)` | Overlays a 1-bit picture. The picture scrolls with the text. Writing text on a row that has the picture erases it, so to put text beside a picture, write the text first |

Replies from the terminal (the terminal type for DA, the cursor position for DSR and so on) are read with `vt_getc`, just like key input. As with the host of a real terminal, the program sends the query and then reads the reply with `vt_getc`.

## Supported sequences

**Control characters**: the following are supported. DEL and codes of 0x80 and above are ignored (this is a 7-bit terminal).

| Character | Action |
|---|---|
| BEL | Ring the bell |
| BS | Move back one column |
| HT | Move to the next tab stop |
| LF / VT / FF | Move down one line (also to the start of the line if LNM is set) |
| CR | Move to the start of the line |
| SO / SI | Switch the character set to G1 / G0 |
| CAN / SUB | Discard the sequence in progress |
| ESC | Start a sequence |

**ESC**

| Sequence | Name | Description |
|---|---|---|
| ESC 7 / ESC 8 | DECSC / DECRC | Save / restore the cursor, attributes, character sets and DECOM |
| ESC D / E / M | IND / NEL / RI | Move down one line / to the start of the next line / up one line (scrolls at the edge of the scrolling region) |
| ESC H | HTS | Set a tab stop at the current column |
| ESC c | RIS | Reset everything to the initial state |
| ESC Z | DECID | Reply with ESC [ ? 6 c |
| ESC = / ESC > | DECKPAM / DECKPNM | Put the keypad in application / numeric mode |
| ESC ( c / ESC ) c | SCS | G0 / G1 character set. B = ASCII, 0 = line drawing, A = UK (# becomes the pound sign) |
| ESC # 3 / 4 | DECDHL | Top / bottom half of a double-height line (write the same text on both lines) |
| ESC # 5 / 6 | DECSWL / DECDWL | Normal-width / double-width line (on a double-width line, the characters in the right half of the line are not visible) |
| ESC # 8 | DECALN | Fill the screen with E |
| ESC ] … BEL or ESC \ | OSC | Read and discarded (window titles and so on). Same for DCS, SOS, PM and APC |

**CSI (ESC [)**

| Sequence | Name | Description |
|---|---|---|
| CSI n @ / P / X | ICH / DCH / ECH | Insert / delete / erase characters |
| CSI n A / B / C / D | CUU / CUD / CUF / CUB | Move the cursor (up and down stop at the scrolling region) |
| CSI n E / F | CNL / CPL | Move to the start of the line n lines down / up |
| CSI n G / \` / a | CHA / HPA / HPR | Move to column n / to column n / right n columns |
| CSI r ; c H / f | CUP / HVP | Move to row r, column c (with DECOM, counted from the top of the scrolling region) |
| CSI n d / e | VPA / VPR | Move to row n / down n rows |
| CSI n I / Z | CHT / CBT | Move to the next / previous tab stop |
| CSI n J / K | ED / EL | Erase the screen / line. n is 0 = from the cursor to the end, 1 = from the start to the cursor, 2 = all. `CSI ? J/K` does the same |
| CSI n L / M | IL / DL | Insert / delete lines |
| CSI n S / T | SU / SD | Scroll the scrolling region up / down n lines |
| CSI n b | REP | Repeat the last character n times |
| CSI n g | TBC | Clear tab stops (n is 0 = the current column, 3 = all) |
| CSI … m | SGR | 0 reset, 1 bold, 4 underline, 5 / 6 blink, 7 reverse, 8 invisible, 22 / 24 / 25 / 27 / 28 turn them off. Colors (30-49, 90-107, 38 / 48) are skipped |
| CSI t ; b r | DECSTBM | Set the scrolling region to rows t to b (the cursor moves to the top left) |
| CSI 4 h / l | IRM | Insert mode |
| CSI 20 h / l | LNM | LF also returns to the start of the line. Return sends CR LF |
| CSI ? n h / l | DECSET | 1 DECCKM, 4 DECSCLM (smooth scrolling), 5 DECSCNM (reverse screen), 6 DECOM, 7 DECAWM, 12 blinking cursor, 25 DECTCEM, 47 / 1047 / 1049 alternate screen, 1048 save cursor |
| CSI c / CSI > c | DA / DA2 | ESC [ ? 6 c (VT102) / ESC [ > 1 ; 10 ; 0 c |
| CSI 5 n / 6 n | DSR | ESC [ 0 n / cursor position ESC [ row ; column R. `CSI ? 6 n` gives ESC [ ? row ; column R |
| CSI 18 t | | Reply with the size as ESC [ 8 ; 28 ; 85 t (the numbers of rows and columns are fixed at build time) |
| CSI s / u | SCOSC / SCORC | Same as ESC 7 / ESC 8 |
| CSI n SP q | DECSCUSR | Cursor shape (0 / 1 blinking block, 2 block, 3 / 4 underline, 5 / 6 bar) |
| CSI ! p | DECSTR | Reset the modes to the initial state (the screen stays as it is) |
| CSI x | DECREQTPARM | ESC [ 2 ; 1 ; 1 ; 128 ; 128 ; 1 ; 0 x (for `CSI 1 x`, the first number is 3). 128 stands for 38400bps. Like xterm, it gives this value whatever the real speed is |

**Not supported**

- 132 columns (DECCOLM is ignored)
- Colors
- 8-bit characters, C1 control characters and UTF-8
- Character protection (DECSCA)
- Output to a printer
- VT52 mode
- Scrollback (lines that leave the screen are not kept)

## What the keys send

| Key | Sends |
|---|---|
| Character keys | ASCII |
| Control + letter | 1-26 |
| Control + [ | ESC |
| Delete (Backspace on a PC) | DEL (0x7F) |
| Return | CR (CR LF with LNM) |
| Arrow keys | ESC [ A-D (ESC O A-D with DECCKM) |
| Home / End | ESC [ H / F (ESC O H / F with DECCKM) |
| Help (where Insert is on a PC keyboard) | ESC [ 2 ~ |
| Del (Delete on a PC) | ESC [ 3 ~ |
| Page Up | ESC [ 5 ~ |
| Page Down | ESC [ 6 ~ |
| F1-F4 | ESC O P-S |
| Clear on the keypad | ESC O P (PF1) |
| F5-F12 | ESC [ 15 ~, 17 ~, 18 ~, 19 ~, 20 ~, 21 ~, 23 ~, 24 ~ |
| = / / / \* on the keypad | PF2 / PF3 / PF4 (ESC O Q / R / S. The VT100 keypad has no =, / or *, so they stand in for the PF keys) |
| Digits, -, +, . and Enter on the keypad | Normally the character itself. With DECKPAM, ESC O p-y, m, l (+ is where the comma is on a VT100), n, M |

## Font

The font is `assets/font/vt6x12.txt` (newly drawn on 2026-11-18). The format is explained at the top of the file.

```
size 6 12          ; cell of one character (width 1-8, height). Columns = 512 / width, rows = 342 / height
underline 11       ; row where the underline is drawn
[A]                ; the next 12 lines are 'A'
.###..
...
{q}                ; line-drawing character (q after ESC ( 0 = horizontal line)
```

- Letters and digits are drawn in columns 1 to 5, and column 6 is the gap between characters (bold thickens lines by one pixel to the right, so it uses column 6 too). Capital letters occupy rows 3 to 10, and the descenders of g, y and so on rows 11 to 12.
- Line-drawing characters reach the edges of the cell. Vertical lines run through column 3 and horizontal lines through row 7 (so that they join up with the next character).
- `tools/common/vtfont.py` converts this file to `build/font.h`. Characters missing from the file become blank, and missing line-drawing characters take the ASCII shape.

## How it works

```
program  -- vt_putc -->  vtcore.c  -->  vtdraw.c  -->  shadow (RAM)  -->  VRAM
program  <-- vt_getc --  vtcore.c
keyboard -- keyboard_getc -->  vtcore_key

vtcore.c      interprets the input bytes; holds the character table and marks changed rows
vtdraw.c      composes the changed rows in the shadow
VRAM          the cursor and whole-screen reverse are added when the shadow is copied
vtcore_key    turns keys into bytes (ESC [ A and so on)
```

| File | Contents |
|---|---|
| `src/vtcore.c` | The terminal core: a state machine that interprets the input one byte at a time, and the character table. It does not touch the screen (and also runs on a PC) |
| `src/vtdraw.c` | Draws the character table on the screen |
| `src/vt.c` | The interface (`vt.h`). Connects the core (`vtcore.c`), drawing (`vtdraw.c`), the keyboard and the bell |
| `demo/main.c` | The demo |
| `tests/test_vt.c` | Tests the core on the PC (`make test`) |
| `tools/common/vtfont.py` | Converts the text font to `build/font.h` |

- **The character table** holds two screens (the normal and the alternate screen). Rows are looked up through a table of row numbers (map), so scrolling only shifts that table.
- **Composing the screen**: a picture with the same layout as the screen (the shadow) is kept in RAM. Only changed rows are composed, and only changed rows are copied to VRAM. Reading VRAM is slow, so scrolling is also done in the shadow and then copied.
- **Normal-width lines** are built one pixel row at a time, packing 16 characters into three 32-bit words with constant shifts (at a width of 6 pixels). The shift amounts are constants derived from the font width, so the compiler unrolls them into code without branches (about 5 instructions per character per row). Double-width and double-height lines are placed one character at a time.
- **Jump scrolling** counts the lines to scroll and moves them all at once at the next update. However many lines are scrolled, VRAM is copied only once per update.
- **Smooth scrolling** moves the picture 2 pixels at each vertical sync and copies it (6 times per line for a 12-pixel line). On real hardware, shifting the shadow and copying the scrolling region to VRAM takes longer than one frame (16.7ms). Each move therefore takes two vertical syncs, which gives about 4.6 lines/s (measured with `scrbench` on 2026-11-21). `vt_putc` does not return until the scroll has finished, so output also slows down (as on a real VT100).
- Writing printable ASCII characters in the middle of a line takes a fast path (the first part of `vtcore_putc`).

## Source conventions

Naming and comments follow "Source conventions" in woshell's `README.md`.

## Speed (MAME, 2026-11-18)

Results of item 9 in the demo.

| Item | Speed |
|---|---|
| From `printf` to the screen (80-character lines, jump scrolling) | 120 lines/s (9700 characters/s) |
| The core (`vtcore.c`) alone (per character) | 22µs |
| Composing one line | 4.9ms |
| Copying the whole screen to VRAM | 3.5ms |

The first implementation ran at 53 lines/s (10.9ms to compose a line, 17.9ms to copy the whole screen to VRAM). Three changes brought it to the current speed.

- Lines are composed by packing with constant shifts
- VRAM is written with 16 move.l per row
- `vtcore_putc` has a fast path for printable characters

Item 9 of the demo has not been measured on real hardware yet (the results of woshell's `scrbench` on real hardware are in "Tested on real hardware" in woshell's `README.md`).

## What has been tested

- `make test`: all 78 checks pass (wrapping, DECAWM, cursor movement, erasing, inserting and deleting, scrolling regions, DECOM, tabs, attributes, character sets, double width, DECALN, the alternate screen, DECSC, discarding strings, CAN, REP, the bell, keys, replies, RIS).
- MAME: every item of the demo was checked with screenshots (the key screen up to the keys typed and the replies for DA, the cursor position and the size).
- Real hardware (inside woshell, 2026-11-20 and 21): character attributes set with escape sequences, double-width lines, jump scrolling, smooth scrolling (moves smoothly, about 4.6 lines/s) and the bell (rings on the BEL character). The results are in "Tested on real hardware" in woshell's `README.md`. The demo has not been run on real hardware yet.

## Possible next steps

- Run the demo on real hardware and measure the speed with item 9
- Make smooth scrolling faster (by moving more pixels at a time, copying a smaller area and so on)
- Connect it to a serial line and use it as a real terminal
- Make composing faster still (at present, each packed line is shifted once more at the end to add the 1-pixel left margin that centers the text; this could be done while packing, for example)
