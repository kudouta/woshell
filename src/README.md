English | [日本語](README.ja.md)

# src — the woshell program

Type a line that looks like a C expression at the prompt `-> `, and the shell evaluates it on the spot or calls a function in the program by name. The screen is drawn by the terminal in `vtermlib/`, so you can also use escape sequences for character attributes, double-width lines and so on. Build instructions are in woshell's `README.md`.

The name has no deep meaning: "wo" comes from "uo" (魚), a Japanese word for fish.

```
-> x = 3 + 4 * 2
new variable "x"
value = 11 = 0xb
-> printf "\e[1mbold\e[m \e[7mreverse\e[m x=%d", x
bold reverse x=11
value = 31 = 0x1f
-> d 0x80000, 16, 1
00080000:  00 7c 07 00 23 cf 00 08 f4 70 4f f9 00 0a 1e 50  *.|..#....pO....P*
value = 0 = 0x0
-> beep 880, 300
value = 0 = 0x0
```

(`bold` appears in bold and `reverse` in reverse video. The value of `printf` is the number of characters written, including those in escape sequences. What `d` shows here is the start of the program, which changes with every build.)

**Status**: experimental. Most features have been tested both in MAME and on real hardware (see "What has been tested").

## Files

| File | Contents |
|---|---|
| `main.c` | Startup |
| `shell.c` | Line editing, parsing and evaluating expressions |
| `cmds.c` | Built-in functions (`cmd_…`) |
| `help.c` | List and descriptions of the commands (`help`) |
| `complete.c`, `complete.h` | Name completion with Tab |
| `disk.c`, `disk.h` | Connects FatFs (`third_party/fatfs`) to the SCSI driver |
| `wav.c`, `wav.h` | Finds the format of a WAV file and where its sound data is |
| `console.c` | Output to the terminal and the serial port |
| `symtab.h` | Layout of the symbol table (the table itself is generated at build time) |

## Features

- C expressions (with C operator precedence), shell variables and strings.
- Calling the program's functions by name, and reading and writing its variables by name (using a symbol table made at link time).
- Displaying and changing memory, showing interrupt counts, reading and writing the real-time clock (RTC) and PRAM, and setting up the serial port.
- If a called function causes a bus error or similar, or you press the machine's interrupt button, the shell returns to the prompt.
- The screen is 85 columns × 28 rows (6 × 12 pixel characters). Some VT102 and xterm escape sequences are supported (`vtermlib/README.md`).
- Everything written to the screen, including escape sequences, is also sent to the serial port, so the shell can be used the same way from a terminal on a PC.
- The startup icon (the 32 × 32 picture that the ROM shows in the middle of the screen when it boots from a floppy) is read from the machine's ROM and drawn to the left of the first message. It appears only with the SE/30 ROM, and the picture is not included in this repository ("The ROM's startup icon" in `hal/README.md`). When the screen scrolls, it moves with the text and disappears.

## Syntax

Each line is one statement.

| Form | Meaning | Example |
|---|---|---|
| expression | Evaluates it and prints the result in decimal and hexadecimal, as in `value = 11 = 0xb`. If the value is a printable character, the character is shown too, as in `= 'A'` | `3 + 4 * 2`, `0x1000 >> 4`, `'A'` |
| name = expression | Writes to the shell variable if there is one, otherwise to the memory of the program's variable. If neither exists, creates a shell variable | `x = 5` |
| function argument, ... | Calls a function (parentheses are optional) | `d 0x80000, 64` |
| function(argument, ...) | Can also be used inside an expression | `x = ticks() + 60` |

- Numbers: decimal, hexadecimal if they start with `0x`, octal if they start with `0`. `'A'` is a character code
- The value of a string `"..."` is the address where it is stored (strings go into an 8KB area inside the shell. When it is full, the space of the oldest strings is reused first). `\n` `\t` `\a` (bell) `\e` (ESC) `\x41` and so on can be used.
- Names: looked up first among the shell variables, then in the program's symbol table. The name of a function is its address; the name of a variable is its contents (32 bits). `&name` gives the address, and `*expression` reads or writes the 32 bits at that address.
- Operators: `* / % + - << >> < <= > >= == != & ^ | && || =` with the same precedence as in C, and unary `- ~ ! * & +`
- A function takes up to 10 arguments, all passed as 32-bit integers.

### Built-in functions (`help` lists them)

In C, these are functions whose names start with `cmd_` (`cmd_help`, `cmd_d`). The symbol table also holds their names without `cmd_`, so you can type `help` or `d` (typing `cmd_help` does the same).

| Function | Description |
|---|---|
| `help [name]` | Lists the built-in functions by group. With a name, as in `help beep`, shows how to use that function |
| `d [addr[,n[,width]]]` | Displays memory (n items of 1/2/4 bytes. Without addr, continues from the last time) |
| `m addr[,width]` | Changes memory (enter values in hexadecimal. Enter moves to the next address, `.` ends) |
| `printf "fmt", ...` | Formatted output (`%d %x %s %c %u %o %p`. Width, `-` for left alignment and `0` for zero padding also work) |
| `h` / `vars` | Shows the input history / the shell variables |
| `mem` | Shows the memory layout (ranges of usable RAM and the location of the program) |
| `malloc n` / `free p` | Allocates memory from the RAM range that holds the program (the first line of `mem`). There is no mechanism to release memory, so `free` does nothing |
| `ticks` / `delay n` | Returns the number of vertical syncs / waits for n vertical syncs |
| `irqs` | Shows the number of interrupts at each level, and the number and cause of unhandled ones |
| `date` | Shows the date and time of the real-time clock (RTC) |
| `setdate year,month,day[,hour,min,sec]` | Sets the real-time clock (RTC) (years 1904 to 2039) |
| `pram [addr[,n]]` / `pramw addr, v` | Displays PRAM (256 bytes) / changes one byte |
| `cls` / `version` / `reboot` | Clears the screen / shows the version ("Versions" in woshell's `README.md`) / restarts from the ROM |
| `serial` | Shows the serial port in use, its speed, the bytes sent and received, and the error counts |
| `port 'a'` / `port 'b'` | Switches to the modem port / printer port |
| `baud n` | Changes the serial speed (speeds from 300 to 57600 that divide 115200 evenly, such as 9600, 19200, 38400 and 57600, plus 115200 and 230400) |
| `serout 0` / `serout 1` | Stops / resumes copying screen output to the serial port |
| `scrbench [lines]` | Measures screen read and write times and scrolling speed |
| `beep [hz[,ms]]` | Plays a sound (880Hz for 120ms by default) |
| `wo` | The fish `<o))))><` swims from right to left along the current line (one column every 2 vertical syncs, about 3 seconds on real hardware) |
| `mmu [addr]` | Shows the state of the MMU and caches and an outline of the translation table. Given an address, also shows which physical address it translates to ("MMU and caches" in `hal/README.md`) |
| `ramscan [start[,end]]` | Looks for physical RAM in 1MB steps (by default, from the start up to 128MB; in 24-bit mode, from the end of the RAM found by the ROM. Changed values are restored by the end of the scan. "Amount of RAM" in `hal/README.md`) |
| `mode32 [n[,start[,end]]]` | Runs checks in 32-bit mode (for investigation. Switches temporarily if running in 24-bit mode). `n` is 0 = only show the current state, 1 = the screen (inverts black and white for 1 second), 2 = RAM (up to 16MB by default), 3 = RAM with bank B starting at `$0400 0000` (up to 128MB by default). "Switching to 32-bit mode" in `hal/README.md` |
| `fd [drive]` | Shows the state of the 16 registers of a floppy drive (drive is 0 = internal, 1 = external. For investigation) |
| `fdcmd drive,reg[,us]` | Sends a command to the drive (2 = motor on, 6 = motor off, 7 = eject, and others. For investigation) |
| `fdseek drive,track[,us]` | Returns the head to track 0, then moves it to the given track (0 to 79). us is an extra wait per step, for drives that do not signal "stepping" in register 1 (12000µs by default. For investigation) |
| `fdtach [drive]` | Runs the motor and counts tachometer pulses for 1 second (there are 60 pulses per revolution, so the count per second equals the speed in rpm. For investigation) |
| `fdwatch drive,reg` | Keeps reading one register and prints the time and value whenever it changes (any key ends it. Register 8 shows disk insertion and removal. For investigation) |
| `scsi` | Lists the SCSI devices (ID, type, name, capacity) |
| `scsipart id` | Lists the partitions of a SCSI disk (Apple partition map) |
| `scsiread id,block[,n[,addr]]` | Reads n blocks (1 by default) from a SCSI disk and displays them. Given `addr`, loads them into RAM at that address instead of displaying them, and prints the time taken (it refuses to overwrite the program) |
| `mount id` | Makes the FAT volume of a SCSI disk available (FAT12 / FAT16 / FAT32) |
| `ls ["folder"]` | Lists files (date and time, size, name). The top folder by default |
| `cat "file"` | Shows a text file on the screen (any key stops it) |
| `load "file", addr` | Loads a whole file into RAM at `addr` and returns its size (it refuses to overwrite the program) |
| `wav "file"[, addr]` | Loads a WAV file into RAM and plays it (`+` and `-` change the volume. Any other key stops it). Without `addr`, it is loaded at the start of the largest range of free RAM |
| `wavbg "file"[, addr]` | Loads a WAV file and starts playing it, then returns to the prompt so you can use other commands |
| `wavstop` | Stops the sound, and shows the number of breaks (`underruns`) and the longest refill of the last WAV played |
| `wavmem addr` | Plays a WAV file already loaded in RAM |
| `vol [1-7]` | Changes the volume of WAV files and the bell (without an argument, only shows the current volume. It is 5 at startup) |
| `adb` | Lists the ADB devices (address, type, R3, number of R0 values received and the last one) and bus statistics (commands sent, no replies, service requests, data received by polling, number of restarts) (for investigation) |
| `adbscan` | Searches for ADB devices again (sends Talk R3 to addresses 1 to 15. For investigation) |
| `adbtalk addr,reg` | Sends Talk and shows the reply (for investigation) |
| `adblisten addr,reg,n,b0,...` | Writes n bytes (0 to 7) to a device register with Listen (for investigation. Example: `adblisten 3,3,2,0x05,0xFE` moves the mouse to address 5) |
| `adbwatch addr` | Prints the time and value each time R0 is received from one device (any key ends it. For investigation) |
| `mouse` | Keeps showing the mouse movement (total since the command started) and the button (any key ends it) |
| `kbd [1-2]` | Switches the keyboard layout. 1 = US, 2 = JIS (without an argument, only shows the current layout) |
| `kbdtest` | Keeps showing the key code and character of each key pressed and released (Esc ends it) |
| `fdeject [drive[,us]]` | Ejects the disk and waits until it is out (up to 2 seconds, until register 8 goes H. `us` is how long PH3, one of the signal lines to the drive, is held H. 10µs by default) |

The SCSI and file commands only read. Nothing can write to a disk.

### Adding a command

1. In `cmds.h`, write the declaration of `cmd_name` with a Doxygen comment.
2. In `cmds.c`, write the function.
3. In `help.c`, add an entry to the right group of `help_items`, with the usage and a short description in English. Add details (up to 4 lines) if numbers have special meanings, if the defaults are not obvious, or if there is something to be careful about.
4. Add a row to the table above, in both `README.md` and `README.ja.md`. Detailed descriptions go there.

If you forget step 3 or 4, or a description in `help` does not fit the width of the screen (85 columns), `make` stops with an error (`tools/common/checkhelp.py`).

### Files on FAT disks

**A SCSI disk is required.** Files on a floppy cannot be read yet. Choose a disk with `mount`, then read its files with `ls`, `cat` and `load`.

```
-> mount 2
SCSI 2: FAT32, 600 MB, "WOSHELL"
value = 0 = 0x0
-> ls "Sound files"
-> load "Sound files/beep.wav", 0x4000000
```

- Folders are separated with `/`. Names are not case-sensitive. Long file names work.
- Only ASCII characters can be shown, in names and by `cat`. Other characters in names, such as Japanese, appear as `?`, and such files cannot be opened.
- On a partitioned disk, the first FAT partition found is used. exFAT and the Mac OS HFS cannot be read.
- After changing the disk, run `mount` again.
- Loading speed depends on the cluster size of the disk. One SCSI command is sent per cluster, so smaller clusters are slower (on real hardware, 85KB/s with 512 bytes and 184KB/s with 8KB). When making a FAT disk, clusters of 8KB or more are recommended.

### Playing WAV files

`wav` plays a WAV file from the mounted disk, so a SCSI disk (or a SCSI disk emulator) is required for now. See "Making a disk image with WAV files" below for how to make such a disk.

```
-> wav "st16.wav"
211724 bytes to 0x000ad440 in 989 ms (209 KB/s)
44100 Hz, 16 bit, stereo, 1.2 s. +/- = volume, other key = stop
underruns 0, refill max 6990 us
```

- It plays uncompressed PCM files with 8, 16 or 24 bits, mono or stereo.
- The sound is converted to 8 bits at about 22kHz during playback to suit the ASC (the sound chip), so you do not hear the full quality of the original file.
- The whole file is loaded into RAM before playing, so it must fit in RAM.
- `underruns` is the number of times the sound broke up because a refill came too late. `refill max` is the longest time one refill took.

Functions inside the program (`beep`, `vt_puts`, `memset` and so on) can be called by name in the same way.

`setdate` and `pramw` change the machine's real-time clock (RTC) and settings. Changing PRAM on a real machine changes Mac OS settings, so try `pramw` only on a PRAM address that you know is unused.

`wavbg` starts a WAV and returns to the prompt, so you can use the shell while it plays. `vol` changes the volume and `wavstop` stops it.

- If `load`, `scsiread`, `wav`, `wavbg` or `malloc` uses the RAM holding the WAV, the sound stops and `sound stopped (its RAM is reused)` is printed. Writing there directly, for example with `*addr = x`, is not checked
- An exception or the interrupt button also stops the sound
- The bell and `beep` are silent while a WAV plays

### Making a disk image with WAV files

This makes a 64MB FAT16 image with 8KB clusters and puts a WAV file on it.

1. Install the tools in Ubuntu on WSL (only once).

   ```
   wsl sudo apt install dosfstools mtools
   ```

2. Make an empty image. The last number is the size in KB. If `sound.hda` already exists, the command stops without changing it.

   ```
   wsl mkfs.fat -C -F 16 -s 16 -n SOUND sound.hda 65536
   ```

3. Copy files to the image. Use `-s` for a whole folder. To add files later, run only this step.

   ```
   wsl mcopy -i sound.hda song.wav ::
   wsl mcopy -s -i sound.hda "Sound files" ::
   ```

4. Connect the image.
   - **MAME**: in the woshell folder, run `mame macse30 -hard sound.hda`. The SCSI ID is 6.
   - **Real hardware**: put the image on the SD card of a SCSI disk emulator, at a SCSI ID that no other device uses. See the manual of the emulator for how to name the file and set the ID.

5. Find the ID with `scsi`, then mount the disk and play the file.

   ```
   -> scsi
   -> mount 6
   -> wav "song.wav"
   ```

### Keys

| Key | Action |
|---|---|
| ← → / Control-B, Control-F | Move the cursor |
| Home, End / Control-A, Control-E | Go to the start / end of the line |
| Delete (Backspace on a PC) | Delete the character before the cursor |
| Del on the extended keyboard (Delete on a PC), Control-D | Delete the character at the cursor |
| Control-U / Control-K | Delete the line / everything after the cursor |
| ↑ ↓ / Control-P, Control-N | Go through the history (16 lines) |
| Tab | Complete the name before the cursor. If there is more than one match, insert the part they share, or list them |
| Control-C | Cancel the input |
| Control-L | Clear the screen |

Tab completes commands and shell variables. If none match, it looks through the program's functions and variables. It does nothing inside a string `"..."` (file names are not completed).

Holding a key down repeats it 20 times a second after 0.5 seconds (an ADB keyboard does not repeat by itself, so this is done in software).

There are two character layouts: US (ANSI physical layout) and JIS. The shell starts with US, and `kbd 2` switches to JIS. The layout does not affect characters typed on a serial terminal.

- To start with JIS, build with `make KEYBOARD=jis`
- Combinations with the Option key and non-ASCII characters are not supported. There is no layout for ISO keyboards
- To use a Japanese keyboard in MAME, see "Notes on running" in the top-level README

## How it works

```
keyboard -> VTermLib -> shell.c     keys arrive as byte sequences such as ESC [ A
serial   -------------> shell.c     bytes from the serial port are passed on as they are
                        shell.c     line editing, parsing and evaluating expressions
shell.c  -> console.c -> VTermLib   interprets escape sequences and draws the screen
                      -> serial     the same bytes are also sent to the serial port
```

Interrupts, the interrupt button, the serial port and the real-time clock (RTC) are explained in `hal/README.md`.

## Serial port

The settings at startup are the modem port, 115200bps, 8 bits, no parity, 1 stop bit.

- Everything written to the screen is also sent to the serial port. Line breaks are sent as CR LF. Escape sequences are sent as they are, so a terminal on a PC shows the same character attributes.
- Characters typed on the terminal are treated like those from the keyboard. Enter (CR, CR LF or LF), Backspace (0x7F / 0x08), and the arrow keys, Home, End and Delete (escape sequences) work.
- Change the speed with `baud` (the table above lists the available speeds. 115200 and 230400 worked on both ports on real hardware).
- MAME does not emulate 115200bps and 230400bps, so nothing comes out of the serial port at the startup speed. To use the serial port in MAME, first run `baud 9600` on the screen. If sending makes no progress, the shell waits about 0.25 seconds and discards the unsent data, so it does not hang.
- The cable wiring (mini-DIN8 and DB9) and how the port works are in "Serial ports" and "Cable wiring" in `hal/README.md`. How to connect in MAME is in "Notes on running" in woshell's `README.md`.

## What has been tested

- PC: tests of the terminal core (VTermLib) (`make test`. The items are in "What has been tested" in `vtermlib/README.md`), of name completion (`tests/test_complete.c`, 16 checks) and of WAV parsing (`tests/test_wav.c`, 13 checks, including files that are too short or contain wrong lengths)
- MAME: startup, the ROM's startup icon, `help`, expressions and variables, escape sequences with `printf` (bold, reverse, underline, double-width lines, line-drawing characters), calling `beep`, `serial` (the count of bytes sent increases), `date`, `d`, `mmu`, `ramscan` (2MB, 8MB and 32MB of RAM), returning to the prompt after a bus error, `wo`, and the terminal demo (the vtermlib demo)
- Real hardware (2026-11-20): startup, the ROM's startup icon, `help`, expressions and variables, error messages, escape sequences with `printf` (bold, reverse, underline, double-width lines), `wo`, `beep`, `d`, `irqs`, `mmu`, `date`, `setdate`, `pram`, `pramw`, `serial`, `port` (2026-11-29, sending and receiving at 9600 / 115200 / 230400bps on both ports), `scrbench`, returning to the prompt after an address error, the keyboard (editing, history, repeat, Shift, Caps Lock), the interrupt button, and `reboot`. Detailed results are in "Tested on real hardware" in woshell's `README.md`
- Real hardware (2026-12-05 and 06, internal SuperDrive with 2HD and 2DD disks): the floppy commands (H and L are high and low signal levels. For the drive registers, L means "yes")
  - `fd`: the SWIM address $50F1 6000 matched the value the ROM leaves in the low-memory variable IWM. Switching to IWM mode works, and the SWIM status byte is `0x37`. On the internal drive, register 5 was H (SuperDrive), 6 was H (double-sided) and 7 was L (drive present). With a 2HD disk inserted, 8 (disk in place) and F become L. With `fd 1` (no external drive), all 16 registers were H
  - 2DD: register F was H. Register 9 was L when the disk's write-protect tab was set to protected. The rotation speed is the same as with 2HD
  - `fdcmd`: command 9 (switch to MFM) changes register D from L to H, and command D (switch to GCR) changes it back to L. L in register D means GCR. Even in MFM, the speed at track 64 stays at 589rpm; the reason is not known yet
  - `fdwatch 0,8`: changes from H to L when a disk is inserted
  - `fdeject`: a 10µs pulse on PH3 is enough, and the disk comes out in 214 to 217ms
  - `fdtach`: 394, 429, 472, 525 and 588rpm at tracks 0, 16, 32, 48 and 64. Even with a 2HD disk, the drive turns at the speed of each GCR zone
  - `fdseek`: the default extra wait per step is 12ms, because 5ms was sometimes not enough. Whether it can be shorter has not been investigated
    - This SuperDrive does not pull register 1 to L while stepping (it was not seen within 2ms). Steps sent one after another are carried out late, so if they are sent without waiting, the head reaches track 0 after the loop has ended (it went L after 224ms)
    - With an extra wait of 5ms per step, the head could move back 40 tracks, but after `fdtach` had run the motor, 5ms was sometimes not enough
    - With an extra 12ms, even after running the motor, the head moved out 64 tracks and returned exactly to track 0
- MAME (2026-12-20): `adb` finds the keyboard (address 2) and mouse (address 3) (R3 shows handler $01 for both), `adbtalk` (an address that does not answer shows no reply), `adbwatch 2`, and starting and ending `mouse` (moving the mouse has not been tried in MAME yet)
- Real hardware (2026-12-20, a USB keyboard and a USB mouse connected through a USB-to-ADB converter):
  - `adb` finds the keyboard (address 2) and mouse (address 3) (R3 shows handler $02 for both). `adbtalk`, `adbwatch 3` and `mouse` (x and y increase when moving right and down, and the button is shown) also work. The keyboard still works as before while the mouse is used
  - `adblisten 3,3,2,0x05,0xFE` moved the mouse to address 5. After that, `adbtalk 3,3` gave no reply and `adbtalk 5,3` was answered. `adbscan` showed it at address 5 as other (a device of unknown type). `adbwatch 5` could read its movement
  - `adblisten 5,3,2,0x03,0xFE` moved it back to address 3
  - A Listen that sets the handler to 1 did not change the handler of the mouse (that is, of the converter)
- Real hardware (2026-12-31): `ramscan` (scans up to 128MB), `mode32` (all of 0 to 3. With `3`, 20MB of RAM is visible), starting and staying in 32-bit mode, and `reboot` (20MB of RAM). The results are in "Amount of RAM" in `hal/README.md`
- MAME (2026-12-31): `scsi`, `scsipart`, `scsiread`. Reading 1,024 blocks from a test disk with known contents gives the right first and last values. In 32-bit mode, loading above 8MB (`$0180 0000`) also works. After pressing the interrupt button in the middle of loading, the next command works. The speed is about 213KB/s (a MAME figure, different from real hardware)
- Real hardware (2027-01-01, 540MB SCSI disk emulator, ID 1):
  - `scsi`: shows the name and capacity (512 bytes × 1,105,920 blocks). `scsipart` and `scsiread` with an ID that has no device print `no device` and stop
  - `scsipart 1`: shows three partitions (`Apple_partition_map`, `Apple_Driver43`, `Apple_HFS`). The end of the last partition matches the capacity of the disk
  - `scsiread`: block 0 starts with `45 52` (`ER`, the signature of an Apple disk), and the number of blocks written there also matches the capacity. The last block can be read too
  - `scsiread 1,0,2048,0x4000000`: loaded 1MB in 5,169ms (198KB/s). The first 32 bytes are the same as block 0 shown on the screen. The rest of the contents has not been compared
- MAME (2027-01-01): `mount`, `ls`, `cat`, `load`. A 999,999-byte file with a long name, read from a partitioned FAT32 disk (64MB) and an unpartitioned FAT16 disk (32MB), has the right values at the start and end. After pressing the interrupt button in the middle of loading, the next command works. An HFS disk, an ID with no device, a missing file, or an address inside the program gives an error message and stops
- Real hardware (2027-01-01, FAT32 (64MB) test disk, ID 3):
  - `mount 3`, `ls`, `ls "Sound files"` and `cat "readme.txt"` give the same results as in MAME. `mount` on an HFS disk (ID 1) prints `no FAT volume` and stops
  - `load`: loading a 999,999-byte file to `$0400 0000` gives the right values at the end. It took 11,428ms (85KB/s). This disk has 512-byte clusters, so about 2,000 SCSI commands are sent
  - On a FAT16 disk with 8KB clusters (64MB, ID 4), the same file loaded in 5,286ms (184KB/s). The values at the end are right here too
- MAME (2027-01-01): `wav`, `wavmem`. WAV files at 8,000Hz, 22,050Hz, 44,100Hz and 48,000Hz (8, 16 and 24 bits, mono and stereo) were played and the output recorded; the pitch and length are right. A key or the interrupt button stops playback, and `beep` still works afterwards. A file that is not a WAV gives an error message and stops
- Real hardware (2027-01-01):
  - `wav`: with WAV files at 22,050Hz (8-bit mono, 16-bit stereo) and 44,100Hz (16-bit stereo), `underruns` is 0. The longest refill took 1,376µs, 2,456µs and 4,341µs respectively (refills happen about every 16.7ms). A 60-second WAV plays without gaps. Pressing a key during playback stops it
  - WAV files at 8,000Hz (16-bit mono) and 48,000Hz (24-bit mono) also play
  - `wavmem`: plays a WAV loaded into RAM with `load`
  - `vol`, and `+` and `-` during playback: the loudness changes
- MAME (2027-01-02): `wavbg`, `wavstop`. Typing, `scrbench`, `ls` and `load` to other RAM work during a 44,100Hz 16-bit stereo WAV, with no breaks in the sound. It stops when its RAM is reused and after an exception
- Real hardware (2027-01-02): `wavbg`, `wavstop`. During a 44,100Hz 16-bit stereo WAV, `scrbench 40` runs (22 lines/s, against 29 without sound) and `underruns` stays 0 (longest refill 4,905µs). `ls`, `vol` and `load` to other RAM work during a 60-second WAV, and it stops when its RAM is reused. Text typed on the keyboard connected to the SE/30 during playback arrives correctly
- MAME (2027-01-02): a disk image made by the steps in "Making a disk image with WAV files" mounts, and `wav` plays a file at the top level and one in a folder
- MAME (2027-01-01): `kbd` switches between US and JIS, and all JIS symbols come out correctly (also typed by hand on a PC with a Japanese keyboard, with `-ctrlr jis`). `kbdtest`, and a build with `make KEYBOARD=jis`. The list from `help` fits on one screen, and `help fdcmd` and others show their descriptions. Tab completes the names of commands, variables and functions
- Real hardware (2027-01-02, a US-layout USB keyboard connected through a USB-to-ADB converter): the list from `help` and descriptions such as `help fdcmd`, the candidates listed by Tab, `kbd` switching (Shift + 2 gives `"` in JIS), and `kbdtest`. The screenshot key to the right of F12 shows `7f down` twice and no `up`: with this converter it arrives as `7F 7F`, and nothing is shown when it is released
- Not tested yet: Apple ADB keyboards (including JIS) and mice, the left and right channels of a stereo WAV on real hardware, FAT disks written by Windows or Linux, recovery from SCSI errors on real hardware, speeds other than 9600 / 115200 / 230400bps, recovery from a bus error on real hardware, serial communication in MAME (with a terminal connected), and why the rotation speed stays the same as in GCR even in MFM
