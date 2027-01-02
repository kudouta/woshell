English | [日本語](README.ja.md)

# woshell

A small shell for the Macintosh SE/30. It runs on bare metal, that is, it drives the hardware directly with no operating system, and was written to try out bare-metal programming on this machine. See [`src/README.md`](src/README.md) for how to use the shell.

The documentation is in English, with a Japanese version of each file next to it (`*.ja.md`). Comments in the source code are in Japanese.

## Requirements

Tested with WSL (Ubuntu 22.04 or later) on Windows 11. A native Linux machine will probably work the same way (run `make` instead of `wsl make`).

- Ubuntu on WSL
- MAME, in a version that runs `macse30`. Put it on your PATH so that the `mame` command starts it
- To run on an SE/30: a Macintosh SE/30, Python for Windows, and a USB 1.44MB floppy drive. Tested with the original ROM only, not with modified ROMs
- To read files and play WAV files: a SCSI disk or a SCSI disk emulator with a FAT volume. The shell itself runs from the floppy alone
- **The SE/30 ROM is not included in this repository.** Supply your own ROM for MAME

## Getting started

1. Install the required packages in Ubuntu on WSL.

   ```
   sudo apt install gcc-m68k-linux-gnu make python3 gcc
   ```

2. In a Windows Command Prompt or PowerShell, go to this folder and build with `wsl make`. This creates `build/woshell1440.img` (1,474,560 bytes).

   ```
   wsl make
   ```

3. Run it in MAME. If you see the prompt `-> `, it is working.

   ```
   mame macse30
   ```

4. To run it on an SE/30, write the image to a floppy from an administrator Command Prompt, then start the SE/30 with that floppy inserted.

   ```
   python hal/tools/se30/writefloppy.py build/woshell1440.img
   ```

Other targets:

```
wsl make test           # test the terminal library (vtermlib), WAV parsing and name completion on the PC
wsl make clean          # delete build/, and build/ in hal, vtermlib and libc
wsl make -C vtermlib    # build the terminal demo, vtermlib/build/vterm1440.img
```

Parameters you can pass to `make`:

| Variable | Default | Meaning |
|---|---|---|
| `CROSS` | `m68k-linux-gnu-` | Cross compiler prefix |
| `MACHINE` | `se30` | Target machine. Uses the implementation in `hal/<machine>`. Only `se30` exists for now |
| `FONT` | `assets/font/vt6x12.txt` | Font definition (a text file) used by the terminal, as a path relative to `vtermlib/`. A different font size also changes the number of columns and rows |
| `EXTRA_CFLAGS` | none | Extra compiler options |
| `HOSTCC` | `gcc` | Host compiler used by `make test` |

### Build output

| File | Contents |
|---|---|
| `build/woshell1440.img` | 1.44MB floppy image (boot blocks + program) |
| `build/stage2.elf` | The linked program, built with `-g` (for gdb, addr2line and `objdump -S`) |
| `build/stage2.bin` | The program that goes on the floppy (only the parts of `stage2.elf` needed at run time, extracted with objcopy) |
| `build/stage2.lst` | Disassembly interleaved with the source |
| `build/syms.txt` | List of symbols (output of `nm`) |
| `build/version.h` | The version and the output of `git describe` (see "Versions") |
| `hal/build/libse30.a` | The SE/30-dependent layer |
| `hal/build/crt0.o` | Startup code (the program's entry point) |
| `hal/build/boot.bin` | Floppy boot blocks |
| `vtermlib/build/libvterm.a` | Terminal library (includes the font) |
| `libc/build/libc.a` | A small C library of our own |

## Notes on running

- **MAME**: `mame macse30` reads `macse30.ini` in this folder and starts with `build/woshell1440.img` in the floppy drive. Run the terminal demo with `mame macse30 -flop1 vtermlib/build/vterm1440.img`.
- **Real hardware**: Windows cannot read the floppy once it has been written. Writing may fail on a disk that has never been formatted, so format it in Windows first.

MAME marks the sound chip (ASC) of its SE/30 as "imperfect" and shows a warning screen before starting. The `ui.ini` in this repository is set to skip the warning if you have seen it within the last 14 days.

To use MAME on a PC with a Japanese keyboard, start it with `mame macse30 -ctrlr jis` and run `kbd 2` in woshell. The symbols then match the key caps. `-ctrlr jis` maps the "¥" and "ろ" keys, which MAME's SE/30 does not have.

To use the serial ports in MAME, start it as shown below. Both ports then listen on TCP (the modem port on 2333, the printer port on 2334). woshell uses the modem port at startup. MAME does not emulate the startup speed (115200bps), so first run `baud 9600` on the MAME screen, then connect to port 2333 with `python tools/common/serterm.py` or a telnet client. Note that in MAME's SE/30, channel A (the modem port) is named `printer` and channel B (the printer port) is named `modem`, the opposite of Apple's documentation.

```
mame macse30 -printer null_modem -bitb1 socket.127.0.0.1:2333 -modem null_modem -bitb2 socket.127.0.0.1:2334
```

## Tested on real hardware

Tested on 2026-11-20 with a floppy built from commit `d88655a`. The machine is a Macintosh SE/30 (original ROM, 20MB of RAM, dead internal battery). No serial cable was connected.

| Item | Result |
|---|---|
| Startup | Boots from the floppy and shows the ROM's startup icon and a three-line message. `RAM 8192 KB` (20MB is installed, but the ROM found only 8MB. Current versions show `RAM 20480 KB`. See "Amount of RAM" in `hal/README.md`) |
| Expressions, variables, error messages | OK.<br>1. Assigning to a name that does not exist yet, as in `x = 5`, creates a shell variable (up to 64).<br>2. Functions and variables built into woshell go into the symbol table at build time, so you can call, read and write them by name from the shell (example: `beep`).<br>3. A name found in neither place prints `undefined symbol` and returns to the prompt |
| Escape sequences | `printf` produces bold, reverse, underline and double-width lines |
| `wo` | The fish `<o))))><` swims from the right edge to the left in about 3 seconds |
| `beep` | Makes a sound |
| Bell | Rings with `printf "\x07"` (the BEL character) and with `\a`, as in `printf "a\ab"`. `\a\a\a` sent in a row merges into one sound (`\a` was tested on 2026-11-21) |
| `d`, `irqs`, `mmu` | OK. The MMU settings and translation table are the same as in MAME (24-bit mode) |
| `date`, `setdate` | OK. Because the battery is dead, the clock starts counting from 1904-01-01 at power-on |
| `pram`, `pramw` | OK. Values survive `reboot`. Because the battery is dead, they return to the ROM's defaults after power-off |
| `serial` | Even with no cable connected, interrupt-driven transmission keeps going and the count of bytes sent increases (0 bytes received, 0 errors) |
| Serial communication | Tested on 2026-11-29 with `v0.1.0`. Connected to a terminal on a PC with a mini-DIN8 to RS-232 cable ("Cable wiring" in `hal/README.md`), both `port 'a'` (modem port) and `port 'b'` (printer port) send and receive at 9600bps, 115200bps and 230400bps (switched with `baud`), using 8N1 (8 bits, no parity, 1 stop bit) without flow control. Pasting several hundred characters at 230400bps does not increase SCC receive overruns, buffer overflows or framing errors (15 framing errors were counted between switching the speed and matching it on the PC) |
| `scrbench` | Reading the whole screen takes 17.4ms, writing it 12.0ms, and moving its contents to scroll 22.0ms (342 rows). Scrolling by printing lines with `printf` runs at 13 lines/s when also sent to the serial port (limited by 9600bps), and 61 lines/s with `serout 0`<br>(The test lines were 87 characters long at the time and wrapped onto a second line. They are now 80 characters) |
| Smooth scrolling | After `printf "\e[?4h"`, `scrbench 60` scrolls smoothly, at about 4.6 lines/s (2026-11-21, commit `f8994c1`) |
| Recovery from exceptions | The expression `(1)()`, which calls an odd address as a function, causes an address error and returns to the prompt |
| Keyboard | Arrow keys, Control key (A / E / B / F / D / K / U / P / N / C / L), history, key repeat, Shift, Caps Lock |
| Interrupt button | Pressing it during `delay` or `wo` returns to the prompt. One press generates about 12,000 NMIs (one about every 13µs), which are counted as one |
| `reboot` | Restarts from the ROM |
| Floppy (`fd`, `fdcmd`, `fdseek`, `fdtach`, `fdwatch`, `fdeject`) | Tested on 2026-12-05 and 06 with a build of the commit just before `v0.2.0`, using 2HD and 2DD disks in the internal SuperDrive. Reading the drive registers, ejecting the disk, the rotation speed of each zone and head movement all work. See "What has been tested" in `src/README.md` for details |
| ADB and mouse (`adb`, `adbscan`, `adbtalk`, `adblisten`, `adbwatch`, `mouse`) | Tested on 2026-12-20 with a build of the commit just before `v0.3.0`, with a USB keyboard and a USB mouse connected through a USB-to-ADB converter. The keyboard (address 2) and mouse (address 3) are found (both with handler $02). Mouse movement (right and down are positive), the button, Talk, and Listen (moving the mouse between addresses 3 and 5) all work. See "What has been tested" in `src/README.md` and "ADB" in `hal/se30/HARDWARE.md` for details |
| `ramscan`, `mode32` | Tested on 2026-12-31 with a build made before `v0.3.1`. `ramscan` scans up to 128MB without hanging. 12MB of RAM is visible in 24-bit mode. With `mode32 3`, all 20MB is visible in 32-bit mode (4MB from physical `$0000 0000` and 16MB from `$0400 0000`). See "Amount of RAM" in `hal/README.md` for details |
| Serial speed at startup | On 2026-12-31, with the same build, communication with a terminal on a PC works at the startup speed of 115200bps |
| Starting in 32-bit mode | Tested on 2026-12-31 with a build made just before `v0.3.1`. The startup message shows `RAM 20480 KB`. `mem`, `mode32`, `ramscan`, `scrbench`, `irqs`, `date`, `fd`, `mouse`, `reboot` (twice), and reading and writing `$0400 0000` all work. `scrbench` takes 17.7ms to read the whole screen, 12.2ms to write it and 22.3ms to move it (334 rows), about the same as in 24-bit mode. Scrolling with `printf` runs at 29 lines/s while also sending to the serial port at 115200bps |
| SCSI (`scsi`, `scsipart`, `scsiread`) | Tested on 2027-01-01 with a build made after `v0.3.1`, with a 540MB SCSI disk emulator (ID 1) connected. The device name and capacity, the partition list, and the first and last blocks can be read. Reading 1MB into `$0400 0000` runs at 198KB/s |
| Files on FAT (`mount`, `ls`, `cat`, `load`) | Tested on 2027-01-01 with a build made after `v0.3.1`, using FAT32 and FAT16 test disks (64MB each). Listing files and showing text work, and a 999,999-byte file loads correctly to the end at `$0400 0000`. The speed is 184KB/s on a disk with 8KB clusters and 85KB/s on one with 512-byte clusters. `mount` on an HFS disk prints `no FAT volume` and stops |
| WAV playback (`wav`, `wavmem`, `vol`) | Tested on 2027-01-01 with a build made after `v0.3.1`. WAV files at 22,050Hz (8-bit mono, 16-bit stereo) and 44,100Hz (16-bit stereo) play with no late refills. Mono WAV files at 8,000Hz (16-bit) and 48,000Hz (24-bit) also play. A 60-second WAV plays without gaps. The volume can be changed |
| `help`, Tab completion, keyboard layout (`kbd`, `kbdtest`) | Tested on 2027-01-02 with a build made after `v0.4.0` (commit `89e78d2`). `help` lists the commands by group, `help fdcmd` and others show their descriptions, and Tab lists the matching names. `kbd` switches between US and JIS. `kbdtest` shows the code and character of each key pressed, and Esc stops it |

**Not tested yet, or not working**

- Serial speeds other than 9600 / 115200 / 230400bps have not been tried (that is, every speed other than 9600 in the 300 to 57600bps range that uses the baud rate generator)
- Recovery from a bus error has not been tried, because reading an empty slot space (`*0xF9000000`) does not cause a bus error
- PRAM address `$10` holds a marker (`$A8`) that the ROM uses to check whether the PRAM contents are valid. If you change it, the ROM initializes the PRAM at the next restart, so be careful when experimenting

## Build notes

1. `stage2.bin` is made from `stage2.elf`. `hal/tools/se30/mkfloppy.py` combines it with the boot blocks into a floppy image.
2. The link order is `crt0.o`, the shell, the symbol table, then `-lvterm -lse30 libc/build/libc.a -lgcc`. `libvterm` uses `libse30`, and both use `libc`. `libc/README.md` explains why `libc.a` is given as a path rather than `-lc`.

**Symbol table**: so that the shell can use the program's functions and variables by name, the symbols (types T / D / B / R in `nm`: T is a function, D an initialized variable, B an uninitialized variable, R read-only data) are built into a table inside the program. Adding the table changes the program's size and shifts addresses, so the program is linked three times.

1. Link with an empty table and collect the symbol names (this fixes the names in the table).
2. Build a table from the names of step 1 and link (this fixes the size of the table, so the addresses are now final. The addresses stored in the table are still those of the first link).
3. Build a table from the addresses of step 2 and link (this fixes the addresses stored in the table). The build checks that the addresses of steps 2 and 3 are the same and stops if they differ.

The table is generated by `tools/common/mksymtab.py`. Functions whose names start with `cmd_` are also entered under the name without `cmd_`.

## Versions

The version number has the form `MAJOR.MINOR.PATCH` and is written only in the `VERSION` file at the top of the repository. The project is still experimental, so it is 0.x. New features raise MINOR; releases with only fixes raise PATCH. To release a new version, change `VERSION`, commit, and add a tag such as `v0.1.0`.

When you build, the Makefile writes `VERSION` and the output of `git describe --tags --always --dirty` to `build/version.h`. The startup message and the `version` command show them like this:

```
woshell 0.1.0 (v0.1.0-2-g1a2b3c4-dirty) for SE/30 - built Nov 21 2026
```

The part in parentheses shows how many commits after the tag this is (2), which commit it is (1a2b3c4), and whether there are uncommitted changes (dirty). It is omitted when you build exactly the tagged commit, or build without git.

## Folders

Each layer uses only the headers of the layers below it.

```
src/       -> build/woshell1440.img         shell
  |
vtermlib/  -> libvterm.a                    VT102-class terminal (machine-independent)
  |
hal/       -> libse30.a, crt0.o, boot.bin   machine layer (interface headers and the SE/30 implementation)

libc/      -> libc.a                        a small C library of our own (used by every layer)
```

| Folder | Contents |
|---|---|
| `src/` | The shell. See [`src/README.md`](src/README.md) |
| `vtermlib/` | Terminal library, font, demo and PC tests. See [`vtermlib/README.md`](vtermlib/README.md) |
| `hal/` | Interface headers (`hal/include`), the SE/30 implementation (`hal/se30`), the 68030 part (`hal/m68030`), and tools that make and write floppy images (`hal/tools/se30`). See [`hal/README.md`](hal/README.md) |
| `libc/` | `memcpy` / `memset` (needed because GCC generates calls to them), `memcmp` / `strchr`, and `printf` / `sprintf`. See [`libc/README.md`](libc/README.md) |
| `third_party/fatfs/` | FatFs, a FAT file system library by ChaN, configured as read-only. See [`third_party/fatfs/README.md`](third_party/fatfs/README.md) |
| `tests/` | Tests that run on the PC (`make test`). The terminal tests are in `vtermlib/tests/` |
| `tools/common/` | `mksymtab.py` (builds the symbol table), `checkhelp.py` (checks that every command is registered), `serterm.py` (a terminal that connects to MAME's serial port) |
| `macse30.ini`, `ui.ini` | MAME settings. They stay in this folder, and the paths in them are relative to it |

## Source conventions

The same conventions apply to the whole repository (`src/`, `vtermlib/`, `hal/`, `libc/`).

**Where things go**
- Everything machine-dependent goes in `hal/`. `src/` and `vtermlib/` use only the interface in `hal/include` and never touch registers or hardware addresses.
- Functions that exist in the C standard library (`memcpy`, `printf` and so on) go in `libc/`.

**Names**
- Names visible to other files (functions and variables that are not `static`) get the prefix `module_`. The module name matches the file name (`vtdraw_` for `vtdraw.c`).
- Functions in the machine-independent interface (`hal/include/*.h`) get the prefix of their interface (`video_`, `keyboard_`, `timer_`, `beep_`, `platform_`, `serial_`, `rtc_`), whichever file implements them (`timer_now` is in `via.c`, `platform_irq_count` in `irq.c`).
- Names used only inside the SE/30 code get the prefix of the part they belong to (`via_`, `irq_`, `adb_`, `asc_`, `trap_`).
- Macros and constants are in upper case with the same prefix (`VTCORE_COLS`, `VTCORE_ATTR_BOLD`, `KEYBOARD_UP`).
- Type names are in lower case with the same prefix (`struct vtcore_cell`).
- Assembler entry points are named `module_…_entry` (`trap_exc_entry`, `irq_level1_entry`).
- The value of a `#define` is always parenthesized, even a single number (`#define VIA_IRQ_SR (0x04)`, `#define VTCORE_COLS (VIDEO_W / FONT_W)`). The same applies to definitions in assembler (`.S`). The exceptions are:
  - Strings (they are concatenated, and parentheses would break that: `#define MACHINE_NAME "SE/30"`)
  - Macros that produce attributes or names (they would not work with parentheses)
  - Macros without a value (only tested with `#ifdef`)
  - Macros that are statements (they are not expressions, so they cannot be parenthesized)
- `static` functions and variables have no prefix. Their names use lower case and underscores.
- Exceptions to the prefix rule: names from standard C (`printf`, `memcpy`, `malloc`, `main` and so on) and Mac low-memory variables (`MemTop`, `ROMBase` and so on, named as in Inside Macintosh)
- Functions that the caller must provide get the prefix of the interface they belong to (`trap_fatal`, `fmt_putc`, `serial_irq`).

**Shell commands**
- Their C functions get the prefix `cmd_` (`cmd_help`, `cmd_d`).
- The steps for adding a command are in "Adding a command" in `src/README.md`. If you forget to register it in `help` or the README, `make` stops with an error.

**Comments**
- Comments are written in Japanese.
- Functions used from other files are documented in Doxygen form (`@brief`, `@param`, `@return`) at their declaration in the header. The definition in the `.c` file has no such comment (two copies tend to drift apart).
- `static` functions have one or two lines before the definition saying what they do.
- Each file starts with `@file` and `@brief`, followed by the role of the file and how it works.

**Documents**
- The English version is `name.md` and the Japanese version is `name.ja.md`. When you change one, change the other as well.

## Language in the source

**Comments in the source code are in Japanese**, including the Doxygen comments in the headers. This is the author's deliberate choice, to keep the code easy for the author to maintain, and there are no plans to translate them. (FatFs in `third_party/fatfs/` keeps its original English comments.)

Everything you interact with is in English: the commands, `help`, messages and errors of the shell on the SE/30, the messages of the PC tools and the build, and the names of functions, variables and macros. `make` checks that the text of `help` contains no Japanese.

## License

MIT License (`LICENSE`). FatFs in `third_party/fatfs/` is covered by its own license (`third_party/fatfs/LICENSE.txt`).

Apple, Macintosh and SE/30 are trademarks of Apple Inc. This project is not affiliated with Apple.
