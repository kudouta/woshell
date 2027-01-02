# hal — the machine layer (interface headers and the SE/30 implementation)

English | [日本語](README.ja.md)

Everything machine-dependent is kept here. The upper layers (the terminal in `vtermlib/` and the shell in `src/`) use only the interface headers in `include/` and never touch SE/30 registers or hardware addresses.

| Output | Contents |
|---|---|
| `build/libse30.a` | The SE/30 implementation (`se30/*.c`, `*.S`) and the CPU-specific part (`m68030/*.c`) |
| `build/crt0.o` | The program's entry point. It goes first when linking (it is not in the library) |
| `build/boot.bin` | Floppy boot blocks. They load the program to `LOAD_ADDR` (0x80000) using the ROM's driver |

In this folder, run `make` on Linux, or `wsl make` on Windows. The required packages are listed in "Getting started" in the [top-level README](../README.md).

```
make                # build the three files above (normally called from the make of woshell or vtermlib)
```

## Interface (`include/`)

These functions have a machine-independent form. To port to another machine, implement the same functions for it, and the upper layers can be used unchanged.

| Header | Contents |
|---|---|
| `platform.h` | Initialization, restart, RAM size, interrupt counts, the record of interrupt button presses, reading the ROM's startup icon, scanning physical RAM (for investigation), and checking the screen and RAM in 32-bit mode (for investigation) |
| `video.h` | Writing to the screen (1 bit per pixel, in 32-bit words), scrolling, waiting for vertical sync |
| `keyboard.h` | Keyboard (characters in ASCII, arrow keys and others as `KEYBOARD_` values, keypad keys as values with `KEYBOARD_KP`) |
| `mouse.h` | Mouse (position accumulated from its movement, and the button) |
| `adb.h` | The ADB bus (list of devices, and commands such as Talk / Listen). A function that receives R0 can be registered for each address. Devices other than the keyboard and mouse can also be used by giving their address |
| `timer.h` | A 32-bit counter that advances `TIMER_HZ` times a second |
| `beep.h` | Plays a short sound (the bell) |
| `pcm.h` | Plays recorded sound (PCM) from RAM |
| `trap.h` | Returns to the place where `trap_catch` was called after an exception (bus error and so on) or the interrupt button (the same idea as setjmp / longjmp) |
| `serial.h` | Serial ports |
| `rtc.h` | The battery-powered real-time clock (RTC) and PRAM |
| `floppy.h` | The floppy controller and Apple 3.5-inch drives (for investigation; only reading the state and sending commands) |
| `scsi.h` | SCSI disks (device type and name, capacity, reading blocks. No writing) |
| `cpu.h` | Examines the state of the CPU (for investigation): MMU and cache registers, the contents of each level of the translation table, and which physical address a given address translates to. It also has functions to turn off the data cache and to open a window onto physical addresses |

C library functions such as `memcpy` and `printf` do not depend on the machine, so they are in `../libc`.

Machine constants (screen size `VIDEO_W` / `VIDEO_H`, timer speed `TIMER_HZ`, name `MACHINE_NAME`) are in `se30/machine.h`.

## What the caller must do

- Add `hal/include` and `hal/se30` to the include path.
- Put `hal/build/crt0.o` first and link with `-nostdlib -static -no-pie -T hal/se30/stage2.ld`. Add `-L hal/build` and list the libraries in the order `-lse30 libc/build/libc.a -lgcc` (with the terminal, `-lvterm -lse30 libc/build/libc.a -lgcc`). `libc` is needed because hal itself uses `memcpy`.
- Pass `-Wl,--defsym=LOAD_ADDR=0x80000` when linking (`stage2.ld` uses it). This value is also built into the boot blocks, so if you change it, pass the same `LOAD_ADDR` to hal's `make`.
- Provide `trap_fatal` (declared in `trap.h`). It is called when an exception occurs and no return point has been set.
- Call order: `platform_init()` → `keyboard_init()` → `beep_init()` → (if using the serial port) `serial_init()`. If you use the mouse, also call `mouse_init()`, at any point after `platform_init()`.
- Use the same compiler settings as the `Makefile` (`-m68030 -m68881 -O2 -ffreestanding` and so on).
- There is a limit on the size of the program ("Maximum program size" below).

`serial.c` is not linked into programs that do not use the serial port. In that case, serial interrupts go to a `serial_irq` in `irq.c` that does nothing. It is a weak definition, so when `serial.c` is linked, the `serial_irq` in `serial.c` takes precedence.

## The SE/30 implementation (`se30/`)

The hardware facts about the SE/30 (addresses, bits, clocks, procedures) and their sources (Apple documents, schematics, PALs, real hardware) are collected in [`se30/HARDWARE.md`](se30/HARDWARE.md).

| File | Contents |
|---|---|
| `boot.S` | Boot blocks. They load the program with the ROM's floppy driver (.Sony), eject the floppy, and jump to the program |
| `crt0.S`, `stage2.ld` | `crt0.S` is the program's entry point. It masks interrupts, switches the stack to the program's area, clears .bss (the area for uninitialized variables) to 0, and calls `main`. `stage2.ld` is the linker script |
| `platform.c` | Initialization, restart, RAM size |
| `via.c`, `via.h` | VIA initialization and the timer (accumulates timer 2 of VIA1 into a 32-bit counter) |
| `irq.c`, `irq.h`, `vectors.S` | Interrupt handlers, the vector table, and interrupt counts |
| `trap.c`, `trapent.S` | Exception handlers, and saving and restoring registers. Also treats the NMIs that keep arriving while the interrupt button is held as one press |
| `video.c` | The built-in display (512 × 342, 1 bit per pixel) |
| `adb.c`, `adb_hw.h` | The ADB bus. Finds the devices, polls them in turn, and passes each R0 received to the function registered for that address. Commands from `adb_command` are sent between polls (the reason is in "ADB" in `se30/HARDWARE.md`) |
| `keyboard.c` | Converts key codes from the ADB keyboard (address 2) to characters (US and JIS layouts, key repeat) |
| `mouse.c` | Movement and button of the ADB mouse (address 3) |
| `asc.c`, `asc.h`, `beep.c`, `pcm.c` | Use the ASC (Apple Sound Chip) in FIFO mode, refilling the FIFO in the vertical sync interrupt, to play the bell (`beep.c`) and recorded sound (`pcm.c`) |
| `serial.c` | Serial ports of the SCC (Z85C30). Both receiving and sending use buffers and interrupts |
| `rtc.c` | The battery-powered real-time clock (RTC, a counter of seconds) and PRAM (256 bytes) |
| `floppy.c` | Puts the SWIM in IWM mode, reads the drive registers, and sends commands (sources are in "SWIM" in `se30/HARDWARE.md` and in the comment at the top of the file) |
| `scsi.c` | SCSI (NCR 53C80). Reads one byte at a time by handling REQ and ACK. No interrupts are used (details are in "SCSI" in `se30/HARDWARE.md`) |
| `romicon.c` | Reads the startup icon from the ROM |
| `ramscan.c`, `ramscan.h` | Looks for physical RAM in 1MB steps. It also reads and writes outside the 8MB window ("MMU and caches" below). Changed values are restored by the end of the scan (if it is stopped midway, test values may remain in RAM) |
| `addr32.c`, `addr32.h` | At startup, switches to 32-bit addresses and finds the ranges of usable RAM ("Switching to 32-bit mode" below) |
| `mode32.c` | Checks the screen and RAM in 32-bit mode (the `mode32` command). It uses the RAM scan in `ramscan.c` |
| `mac.h`, `machine.h` | Low-memory variables and machine constants |
| `HARDWARE.md` | Hardware facts about the SE/30 and their sources |
| `ASC.md` | How to use the ASC (steps and sample code for playing sound with the FIFO and with wavetables) |

`ramscan.c` temporarily uses transparent translation (TT1) in the CPU, and turns off the data cache during that time. Addresses in the TT1 range bypass the MMU's translation, so physical addresses can be read and written directly.

## CPU-specific part (`m68030/`)

Selected with `CPU` in the `Makefile`. It can be used unchanged on any machine with a 68030.

| File | Contents |
|---|---|
| `m68030/mmu.c` | Reads the MMU (PMMU) and cache registers with `pmove` / `movec`, and walks the translation table to display it (`cpu.h`. The display functions only read and change nothing). It also has functions to turn off the data cache and to open a window onto physical addresses (`cpu_phys_window`, which temporarily uses TT1 with the data cache turned off) |

## Tools (`tools/se30/`)

| File | Contents |
|---|---|
| `mkfloppy.py` | Makes a floppy image from the boot blocks and the program |
| `writefloppy.py` | Writes the image to a real 1.44MB floppy. Everything on the disk is erased, and Windows can no longer read it. Run it from a Windows administrator Command Prompt |
| `play.lua` | For investigation in MAME. Sends keys at given frames and saves the screen |
| `jis.cfg` | Key map that makes the "¥" and "ろ" keys of a Japanese keyboard work in MAME (`mame macse30 -ctrlr jis`) |

## Interrupts

All the 68030 interrupt and exception vectors (interrupt autovectors 24 to 31, and exceptions 2 to 63) point to code in hal.

| Level | Connected to | Handling |
|---|---|---|
| Spurious | (when the request disappears while being acknowledged) | Only counted |
| 1 | VIA1: ADB shift register, RTC 1-second signal, 60.15Hz VBL, timers | Only ADB is used. Other causes are cleared and counted |
| 2 | VIA2: slots (vertical sync of the built-in video, cards in the PDS (expansion slot)), SCSI, ASC, timers | Only vertical sync is used (this includes refilling the bell sound). 59.83Hz on real hardware, once every 2 frames in MAME |
| 3 | Not connected | Only counted |
| 4 | SCC (serial) | Passed to `serial_irq`. If it is not handled, the cause is recorded and SCC interrupts are masked |
| 5, 6 | Not connected | Only counted |
| 7 | Interrupt button (NMI) | NMIs that arrive in a row are merged into one press, and each press enters the same path as an exception once |

- **Interrupt button**: on a real SE/30, NMIs keep arriving for as long as the button is held (about one every 13µs with a handler that returns immediately; more than 10,000 for a 0.2-second press).
  - The handler, `trap_nmi_entry`, treats an NMI less than 50ms after the previous one as part of the same press; it just counts it and returns.
  - Time is measured with the high byte of timer 2 of VIA1 (the low byte is not used). The high byte wraps around in about 84ms, so if 3 or more vertical syncs have passed, the handler assumes that 50ms or more have gone by.
  - The low byte used to be read too. But the two bytes are read separately, and if the low byte wrapped from 0 to 255 in between, taking 1 off the high byte, the value read was off by 256 counts. As a result, a single press was counted as dozens.
- **Vertical sync interrupt**: an interrupt request from when the ROM was running is still pending, so it is cleared once before interrupts are enabled. Otherwise the interrupt never arrives (confirmed on real hardware).
  - How it works: the interrupt of the built-in video goes from `IRQ*(6)` of a PAL (UI6) through the GLUE to VIA2 CA1. When `VSYNC*` falls, UI6 raises an interrupt request and holds it. Setting VIA1 PB6 (`VSYNCEN*`) to 1 makes UI6 clear the request.
  - One frame is 704 dots × 372 lines, which works out to 15.6672MHz ÷ (704 × 372) = about 59.82Hz. The value measured on real hardware was 59.83Hz (this differs from MAME, which uses 370 lines = 60.15Hz). The 60.15Hz in the documentation is a different interrupt (VIA1 CA1) that is not synchronized with the screen ("Vertical sync" in [`se30/HARDWARE.md`](se30/HARDWARE.md)).
  - Sources: the connections were checked in the SE/30 schematics ([CayMac-Team/Schematics](https://github.com/CayMac-Team/Schematics)). How the interrupt is raised and the number of lines per frame were checked by converting the PAL JEDEC files in [TheRealBolle/SE30](https://github.com/TheRealBolle/SE30) (`UI6_16v8.JED`, `UG6_16v8.JED`) back to logic equations, and measured on real hardware.

## Serial ports (`serial.c`)

- The SE/30 has two ports, connected to the two channels of the SCC (in Apple's documentation, modem port = channel A, printer port = channel B). One port is used at a time.
- The format is 8 bits, no parity, 1 stop bit. Receiving uses one interrupt per character and a 1KB buffer; sending goes through a 4KB buffer and interrupts. Only when the send buffer is full does the caller wait for space.
- The RTxC pin receives 3.672MHz when bit 3 of VIA1 port A is 0 (table 4-5 and chapter 10 of Apple's *Guide to the Macintosh Family Hardware*, 2nd ed.).
- Time constants are calculated as if the clock were 3.6864MHz (115200 × 32). The real clock is 3.672MHz, so every speed is about 0.4% slower than calculated. An error of this size does not matter for asynchronous communication (on real hardware, both ports could exchange data with a PC).
- 300 to 57600bps use the baud rate generator in the SCC (time constant = 115200 ÷ speed − 2). Only speeds that divide 115200 evenly can be used. In this range, only 9600bps has been tested on real hardware.
- 115200bps and 230400bps use RTxC directly as the clock instead of the baud rate generator: RTxC ÷ 32 for 115200bps and RTxC ÷ 16 for 230400bps. MAME does not emulate this, so it can only be tested on real hardware (it worked on both ports on 2026-11-29).
- The Mac's serial ports are RS-422 on mini-DIN8 connectors. The wiring for an RS-232 PC is in "Cable wiring" below.
- In MAME's SE/30, channel A is named `printer` and B is named `modem` (the opposite of Apple's documentation).

### Cable wiring

The cable has a male mini-DIN8 at one end and a female DB9 at the other. Plug the DB9 end into the RS-232 port of a PC or a USB serial adapter (male DB9). This cable worked up to 230400bps on both ports on 2026-11-29.

RS-422 uses differential signals, but only one side of each pair (the − side) is fed to the RS-232 receiver. This is not the proper way to connect them, but it works over a short cable.

This is the port on the SE/30 (female) seen from the front. Looking at the tips of the pins on the cable's male plug, left and right are reversed.

```
      8     7     6
   5        4        3
        2   ^   1
         (notch)
```

| mini-DIN8 | Signal | DB9 female (PC) | Signal | Connection |
|---|---|---|---|---|
| 3 | TxD− | 2 | RxD | Required |
| 5 | RxD− | 3 | TxD | Required |
| 4 | GND | 5 | GND | Required |
| 8 | RxD+ | 5 | GND | Required (to DB9 pin 5, together with mini-DIN8 pin 4) |
| 1 | HSKo | 8 | CTS | Optional (flow control; woshell does not use it at present) |
| 2 | HSKi | 7 | RTS | Optional (flow control; woshell does not use it at present) |
| 6 | TxD+ | — | — | Leave unconnected (insulate the end of the wire) |
| 7 | GPi | — | — | Leave unconnected (insulate the end of the wire) |

- If you cut a ready-made mini-DIN8 cable, check each wire with a multimeter: which color goes to which pin differs between products.
- Before plugging in the finished cable, use a multimeter to check that it is wired as in the table and that no neighboring pins are shorted.

## RTC and PRAM (`rtc.c`)

- Three lines of VIA1 port B (bit 0 = data, bit 1 = clock, bit 2 = select) transfer one bit at a time, most significant bit first. Interrupts are masked during each transaction (about 100µs).
- The time is the number of seconds since 0:00 on January 1, 1904, with no time zone. The 32-bit counter wraps back to 0 in February 2040.
- The seconds are read one byte at a time, so a carry can happen in between. The value is therefore read until it is the same twice in a row.
- For writing, write protection is removed first and set again afterwards.
- If the machine's battery is dead, the real-time clock (RTC) starts counting from 0 at each power-on, and the ROM reinitializes PRAM to its default values.

## The ROM's startup icon (`romicon.c`)

- This works only with the SE/30 ROM (the one whose first 4 bytes, the checksum, are `$9722 1136`). With any other checksum, nothing is read.
- A 32 × 32 picture (128 bytes) is `$1948` bytes from the start of the ROM, followed by its mask at `$19C8` bytes.
- They were found by comparing the icon on MAME's startup screen with the patterns in the ROM. Drawn with this picture and mask, the result matches the screen drawn by the ROM pixel for pixel.
- The location of the ROM comes from the low-memory variable `ROMBase` (`$2AE`).
- The picture itself is not included in this repository.

## MMU and caches (as set up by the ROM)

This is the state when the ROM runs the boot blocks (woshell then switches to 32-bit mode; see "Switching to 32-bit mode" below). It was read with the `mmu` command of a woshell version that stayed in 24-bit mode. The values were read in MAME (2026-11-19), and TC, CRP and the translation table were the same on real hardware (2026-11-20). The ROM has already turned on the MMU, and the program runs on top of that translation.

| Register | Value | Meaning |
|---|---|---|
| TC | `$80F8 4500` | Translation enabled. 32KB pages. **IS 8** (the top 8 bits of a logical address are ignored, that is, 24-bit addresses). The first level of the table is indexed by 4 bits (TIA), the second by 5 bits (TIB) |
| CRP | `$7FFF 0002 $4080 0050` | Address and format of the first-level table (short format, 4 bytes per entry). **The table is in the ROM** (`$4080 0050`) |
| TT0 / TT1 | `0` | Transparent translation is not used at startup (`ramscan` and `cpu_phys_window` use TT1 temporarily) |
| CACR | `$0000 2901` | The data cache and the instruction cache are **both enabled** |

The low 24 bits of a logical address are translated to physical addresses as follows. The first level of the table decides the destination for each 1MB.

| Logical address (24-bit) | Physical address | Contents |
|---|---|---|
| `$000000-$7FFFFF` | `$0000 0000-$007F FFFF` (the same) | RAM (the 8MB window) |
| `$800000-$8FFFFF` | `$4080 0000-$408F FFFF` | ROM |
| `$900000-$EFFFFF` | 1MB per slot, from `$F900 0000`, `$FA00 0000`, …, `$FE00 0000` (not cached) | The spaces of NuBus slots 9 to E. The built-in video is slot E (`ScrnBase` is `$FEE0 8040` both in MAME and on real hardware. In 24-bit mode, this becomes physical `$FE00 8040`) |
| `$F00000-$FFFFFF` | `$50F0 0000-$50FF FFFF` (not cached) | I/O (VIA `$50F0 0000`, SCC `$50F0 4000` and so on) |

- Because the top 8 bits are ignored, addresses in 32-bit form such as `$4080 0000` (ROM) and `$50F0 0000` (VIA) also point to the right circuits. This is why the program can already use addresses in 32-bit form.
- Only the first 8MB of RAM can be seen through the window. To use more, you have to switch to 32-bit addresses ("Switching to 32-bit mode" below).
- I/O and video are marked as not cacheable, so registers and VRAM (video RAM) can be accessed directly even with the data cache on.
- The translation table is in the ROM and cannot be changed. To use a translation of your own, build a new table in RAM and replace CRP and TC. Every address in use (RAM, ROM, VIA, SCC, ASC, VRAM and whatever the low-memory variables point to) must still point to the same place afterwards. If you only want to switch to 32-bit mode, you can use the translation table that the ROM already has (confirmed on real hardware too).
- The 24-bit / 32-bit addressing mode and turning the MMU on or off are separate things. The mode is a Mac OS convention about how many bits of an address are used. The SE/30 ROM implements 24-bit mode through an MMU setting (IS 8 ignores the top 8 bits), so on the SE/30 the MMU is always on in 24-bit mode.
- The ROM of the SE/30 (and the IIx and IIcx) is known for not supporting 32-bit addresses. However, the SE/30 ROM does contain MMU settings for 32-bit mode and a routine to switch to it ("Switching to 32-bit mode" below). In Mac OS, an extension loaded by the System (such as MODE32) switches to 32-bit mode later. woshell starts from the boot blocks, before the System, so it does the switch itself at startup.

## Amount of RAM (MemTop and BufPtr)

These values were read in MAME with different amounts of RAM (2026-11-19, using `ramscan` and by reading the low-memory variables directly).

| | 8MB | 32MB |
|---|---|---|
| `MemTop` ($108) | `$0080 0000` | **`$0200 0000`** |
| `BufPtr` ($10C) | `$007F FD00` | **`$007F FD00`** |
| Stack at startup | `$003F FBFC` | `$003F FBFC` |
| MMU | 24-bit (8MB window) | Still 24-bit (8MB window) |

- **`MemTop` is the total amount of physical RAM found by the ROM**. It is not capped at 8MB even in 24-bit mode. The adjustment to fit the 8MB window is made in `BufPtr` (the end of the usable range) and in the position of the stack at startup.
- `ramscan 0x800000, 0x4000000` confirmed that physical RAM outside the window (physical 8 to 32MB with 32MB) can actually be read and written.
- MAME's SE/30 places RAM contiguously from physical address 0. Above it, the same RAM appears repeatedly (mirrors). The amounts of RAM you can choose in MAME are 2MB, 8MB, 32MB, 64MB, 96MB and 128MB (pass `2M` and so on to `-ramsize`).

### RAM on real hardware

On the test machine (20MB installed), the ROM finds only 8MB: `MemTop` was `$0080 0000` (8MB) when it was read earlier. The ROM is the same as the one used in MAME.

These are the results of `ramscan` (in 24-bit mode) on real hardware up to physical 128MB, on 2026-12-31. 0 to 8MB is the range found by the ROM.

| Physical address | Contents |
|---|---|
| 0 to 8MB | RAM found by the ROM |
| 8 to 12MB | Mirror of 0 to 4MB |
| 12 to 16MB | Other RAM |
| 16 to 128MB | Mirrors of 0 to 16MB (repeating every 16MB) |

- Up to v0.3.0, `ramscan` hung on real hardware when scanning above 16MB. On 2026-12-27, two likely causes were fixed, and it can now scan to the end. Which of them was the cause is not known, because they were not tried separately.
  - Writes inside the window (TT1) do not go into the data cache. When the window moved in 16MB steps, old values of the stack or variables left in the cache might have been read. The data cache is now turned off while the window is open (`cpu_phys_window`).
  - It used to read and write `$100` in each block, so in block 0 and its mirrors it temporarily overwrote low-memory variables (`ScreenRow` and others). The location was moved to `$000F 0000` in each block (above woshell).
- Without the mirrors, 12MB of RAM is visible in 24-bit mode. The remaining 8MB can also be seen with the method in the next section, "Switching to 32-bit mode".

### Switching to 32-bit mode

The SE/30 ROM also has MMU settings for 32-bit mode and a routine to switch to it (found by studying what the ROM does; see "24-bit and 32-bit modes" in `se30/HARDWARE.md`), so there is no need to build your own translation table. woshell uses this routine at startup to switch to 32-bit mode, and stays there (`addr32.c`).

RAM in the SE/30 is divided into two banks, A and B. Bits 7-6 of VIA2 port A (PA7-6) set the physical address where bank B begins (the bank boundary).

At startup, `platform_init` switches in this order:

1. Switch to 32-bit mode with the ROM routine, and check that the screen can be read and written at the address in `ScrnBase`
2. Set PA7-6 to `11` to move the start of bank B to `$0400 0000`
3. Scan physical 0 to 128MB in 1MB steps and make a list of the usable RAM ranges (`platform_ram_region`. The `mem` command shows it)

- If the ROM has no switching routine, if an exception occurs along the way, or if the screen or RAM cannot be read and written correctly, everything is put back and woshell runs in 24-bit mode. In that case, at most 8MB of RAM can be used.
- In 32-bit mode, logical and physical addresses are the same. Addresses from `$5000 0000` up (I/O and the screen) are not cached.
- `reboot` returns to 24-bit mode and the original bank boundary before jumping to the ROM.
- To run without switching, run `wsl make clean` and then build with `wsl make EXTRA_CFLAGS=-DSE30_ADDR24`.
- The switch at startup was tested in MAME (2MB, 8MB and 32MB of RAM) and on real hardware (20MB of RAM) (2026-12-31). On real hardware, 20MB can be used in total: 4MB from `$0000 0000` and 16MB from `$0400 0000`. It switches the same way after a restart with `reboot`.

The `mode32` command is for examining 32-bit mode.

| Command | What it checks |
|---|---|
| `mode32` | The current mode, the physical address of the screen, and the bank boundary (does not switch) |
| `mode32 1` | The screen. Inverts black and white for 1 second. When running in 24-bit mode, it also checks whether the screen can be seen with the value of `ScrnBase` as it is |
| `mode32 2` | RAM. Scans physical 0 to 16MB in 1MB steps |
| `mode32 3` | Sets PA7-6 of VIA2 to `11` to move the start of bank B to `$0400 0000`, then scans physical 0 to 128MB |

- When running in 24-bit mode, it switches to 32-bit mode temporarily and returns to 24-bit mode when done. It also returns after a bus error or a press of the interrupt button.
- `2` and `3` (and `ramscan`) show the place being checked with a bar at the bottom of the screen (1MB = 4 pixels). If it hangs, the end of the bar shows where. The bar has 4 rows, which stand, from the top, for "check whether there is RAM", "write markers", "read markers" and "restore". Only the row for writing markers moves from right to left.
- Tested in MAME (8MB and 32MB of RAM) on 2026-12-27 and on real hardware (20MB of RAM) on 2026-12-31. MAME does not emulate the bank boundary, so the results of `3` can only be seen on real hardware.

These are the results on real hardware with a version that stayed in 24-bit mode.

- `mode32`: PA7-6 is `01` at startup, and bank B starts at 4MB.
- `mode32 1`: every value written to the screen in 32-bit mode was read back correctly. The same screen can be seen at physical `$FE00 8040` and with the value of `ScrnBase` (`$FEE0 8040`) as it is.
- `mode32 2`: 12MB of RAM, as with `ramscan` in 24-bit mode.
- `mode32 3`: all 20MB was visible.

| Physical address (PA7-6 = `11`) | Contents |
|---|---|
| 4MB from `$0000 0000` | RAM (bank A) |
| 4 to 64MB | Mirrors of bank A (repeating every 4MB) |
| 16MB from `$0400 0000` (64MB) | RAM (bank B) |
| 80 to 128MB | Mirrors of bank B (repeating every 16MB) |

With the setting at startup, bank B (16MB) begins at 4MB. The `ramscan` results above make sense if what appears at physical 4 to 8MB is the 4 to 8MB part of B, and what appears at 12 to 16MB is the 12 to 16MB part of B.

## Maximum program size

- The boot blocks load the program to 0x80000 using the ROM's driver.
- The ROM's stack is in use during loading, so the program must be small enough not to overwrite it.
- At startup, the ROM puts the stack just below the middle of RAM (MemTop ÷ 2 − 0x404). Even with more than 8MB of RAM, the position is `$003F FBFC`, the same as with 8MB (confirmed with 32MB in MAME). The low-memory variable ApplLimit (the lowest address the stack may grow to) is 0x6040 bytes below that.
- The program must fit between 0x80000 and ApplLimit. That allows about 487KB with 2MB of RAM and about 3.5MB with 8MB or more (with 8MB or more, the capacity of the floppy becomes the limit first).
