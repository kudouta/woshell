English | [日本語](HARDWARE.ja.md)

# SE/30 hardware facts and their sources

This document collects the facts about the SE/30 hardware that the code in `hal/se30` relies on (addresses, bits, clocks, procedures), together with their sources. Comments in the code are short versions of what is written here.

## Sources

| Mark | Source |
|---|---|
| **G** | Apple, *Guide to the Macintosh Family Hardware*, 2nd ed. (1990). Cited by figure, table, chapter and page number |
| **IM** | Apple, *Inside Macintosh* (addresses of low-memory variables, boot blocks, drivers) |
| **S** | SE/30 schematics ("Macintosh SE_30 Schematic Redrawn with Matrix" in [CayMac-Team/Schematics](https://github.com/CayMac-Team/Schematics)). Page numbers are those of the PDF. Names such as UI8 and UE10 are the part numbers in the schematics |
| **P** | The JEDEC files of the SE/30's PALs, converted back to logic equations. PALs are programmable logic chips that generate video and clock signals, and JEDEC files are what is programmed into them (`PALs/` in [TheRealBolle/SE30](https://github.com/TheRealBolle/SE30)) |
| **H** | Confirmed on real hardware (an SE/30). The date is when it was confirmed |
| **D** | Other documents, named where they are used (Apple's *SWIM Chip User's Reference*, Motorola's *MC68030 User's Manual*, NetBSD/mac68k and Linux drivers, and so on) |

MAME's source code is not used as a source (the last section lists where MAME behaves differently from real hardware).

Signals whose names end in `*`, such as `SND*`, are active at 0 V (active low).

## Addresses

### I/O space (G figure 3-6, p.133)

| Address | Device | How woshell uses it |
|---|---|---|
| $5000 0000 | VIA1 | Taken from the low-memory variable VIA |
| $5000 2000 | VIA2 | VIA1 + $2000 |
| $5000 4000 | SCC | Taken from the low-memory variable SCCRd |
| $5000 6000 | SCSI (handshake) | Not used |
| $5001 0000 | SCSI | VIA1 + $10000 |
| $5001 2000 | SCSI (pseudo-DMA) | Not used |
| $5001 4000 | Sound (ASC) | VIA1 + $14000 |
| $5001 6000 | SWIM | Taken from the low-memory variable IWM ($50F1 6000 if it is 0) |
| $5002 0000-$50FF FFFF | Reserved for the future. At present, the devices of $5000 0000-$5001 FFFF appear repeatedly in this range | Not used |

The addresses that the ROM stores in the low-memory variables are in the range starting at $50F0 0000 (VIA = $50F0 0000 on real hardware). $50F0 0000 is inside the last range of the table ($5002 0000-$50FF FFFF), where the same devices appear repeatedly. woshell takes the address of VIA1 from the low-memory variable and adds an offset to it to get the address of the ASC, so it reaches the same devices whichever range is used.

Which device is selected is decided from the address by a chip called the GLUE (UI8 on S p.3). The GLUE outputs a chip select for each device (the signal that selects it: VIA1CS*, VIA2CS*, SND* and so on).

### Other addresses

| Address | Contents | Source |
|---|---|---|
| ROMBase ($4080 0000) | Start of the ROM. The address executed first after a reset is stored at start + 4 (`platform_reboot`) | G table 3-10, IM, H (2026-11-13 `reboot`) |
| ScrnBase | Screen frame buffer. Video RAM is at $FE00 0000-$FEFF FFFF (slot $E, the slot number assigned to the built-in video) | G figure 3-6 and chapter 12, IM |
| $1948 / $19C8 in the ROM | Picture and mask of the startup icon (only in the ROM with checksum $9722 1136. `romicon.c`) | Found by comparing the ROM contents with the startup screen (2026-11-19) |

### Low-memory variables

These are values that the ROM places near the start of RAM (low memory). Table B-1 in appendix B of G gives only the names, so the addresses come from IM.

| Address | Name | Contents | Used in |
|---|---|---|---|
| $106 | ScreenRow | Bytes per screen row (16 bits) | `video.c` |
| $108 | MemTop | End of the physical RAM found by the ROM | `platform.c` |
| $10C | BufPtr | End of usable RAM (limited to the 8MB window. "Amount of RAM" in hal/README) | |
| $1D4 | VIA | Address of VIA1 | `via.c` |
| $1D8 | SCCRd | Address of the SCC (on the SE/30, the same address is used for writing) | `serial.c` |
| $1E0 | IWM | Address of the SWIM | `floppy.c` |
| $210 | BootDrive | Number of the boot drive (16 bits) | `boot.S` |
| $2AE | ROMBase | Start of the ROM | `romicon.c` |
| $824 | ScrnBase | Start of the screen frame buffer | `video.c`, `boot.S` |
| $CB2 | MMU32bit | Current addressing mode (8 bits. 0 = 24-bit) | `addr32.c` |
| $DBC | - | Address of the routine that switches between 24-bit and 32-bit mode (in the ROM) | `addr32.c` |

## 24-bit and 32-bit modes

These facts come from studying what the ROM does (2026-12-26, the ROM with checksum $9722 1136). Switching to 32-bit mode was confirmed with `mode32` in MAME (2026-12-27) and on real hardware (2026-12-31).

| | 24-bit | 32-bit |
|---|---|---|
| Translation table (CRP) | $4080 0050 | $4083 F5A0 |
| TC | $80F8 4500 | $80F0 4D00 |
| Logical address | The top 8 bits are ignored | Same as the physical address |

- To switch, put 1 (32-bit) or 0 (24-bit) in d0 and call the routine whose address is stored at $DBC. The previous mode is returned in d0, and d1 and a0 are destroyed.
- `ScrnBase` for the screen is $FEE0 8040, which becomes physical $FE00 8040 in 24-bit mode. In 32-bit mode, $FEE0 8040 is used as it is. Both in MAME and on real hardware, the same screen was visible at either address.
- The address where RAM bank B begins is set by PA7-6 of VIA2 (00 = 1MB, 01 = 4MB, 10 = 16MB, 11 = 64MB). At startup, the ROM sets it according to the size of bank A. On the test machine with 20MB of RAM, the value after startup was 01. With 11, 4MB of RAM from $0000 0000 and 16MB from $0400 0000 were visible.

## VIA (6522)

The VIA is a general-purpose I/O chip with ports, timers, a shift register, and interrupt flags and enables. The SE/30 has two, VIA1 and VIA2.

- The registers are $200 apart, because the register select lines RS0-RS3 are connected to address lines A9-A12 (S p.4)
- The data lines are D24-D31 (the top 8 of the 32 bits)
- G table 4-1 gives only the names of the registers
- The clock is 783.36kHz (about 1.277µs per count). This is the E clock generated by the GLUE, 15.6672MHz ÷ 20 (G chapters 3 and 4, PH0 = E on S p.4)

### Registers

| Offset | Name | Contents |
|---|---|---|
| +$0000 | ORB | Port B |
| +$0200 | ORA | Port A (with handshake) |
| +$0400 | DDRB | Direction of port B (1 = output) |
| +$0600 | DDRA | Direction of port A (1 = output) |
| +$0800 | T1C-L | Timer 1 counter, low |
| +$0A00 | T1C-H | Timer 1 counter, high |
| +$0C00 | T1L-L | Timer 1 latch, low |
| +$0E00 | T1L-H | Timer 1 latch, high |
| +$1000 | T2C-L | Timer 2 counter, low |
| +$1200 | T2C-H | Timer 2 counter, high |
| +$1400 | SR | Shift register |
| +$1600 | ACR | Operation of the timers and the shift register |
| +$1800 | PCR | Interrupt edge (falling / rising) and operation of CA1, CA2, CB1 and CB2 |
| +$1A00 | IFR | Interrupt flags |
| +$1C00 | IER | Interrupt enables |
| +$1E00 | ORA | Port A (without handshake) |

- Offsets are from the start of VIA1 ($5000 0000) or VIA2 ($5000 2000). The names are those of G table 4-1 (`via.h`)
- It is not a mistake that ORA appears twice. On the 6522, the same port A can be read and written at two places, with handshake (+$0200) and without (+$1E00)

### VIA1 ports

| Bit | Port A | Port B |
|---|---|---|
| 7 | vSCCWrReq (input. Wait/Request of the SCC) | vSndEnb (sound enable, "for software compatibility" according to G) |
| 6 | vPage2: switches the screen buffer | vSyncEnA: 1 clears the interrupt request of the built-in video (VSYNCEN* in the schematics) |
| 5 | vHeadSel: SEL for the floppy | vFDesk2: ADB state ST1 |
| 4 | vOverlay: used only at startup and reset. When 1, the GLUE uses the address map with the ROM overlay, and RAM cannot be used | vFDesk1: ADB state ST0 |
| 3 | vSync: when 0, 3.672MHz is fed to RTxC (a clock input of the SCC) of both SCC channels | vFDBInt: ADB interrupt (0 = there is communication to handle. Input) |
| 2 | (reserved in G) | RTC select (set to 0 to start a transaction) |
| 1 | (reserved in G) | RTC clock |
| 0 | (reserved in G) | RTC data |

Sources: G table 4-5 (port A), table 4-14 (port B), S p.4.

### VIA2 port A

| Bit | Contents |
|---|---|
| 7-6 | RAMSIZ (bits that indicate the RAM size) |
| 5-0 | Interrupt lines of slots 6 to 1 (IRQ*(6)-IRQ*(1)) |

Source: S p.4.

### Interrupt flags and enables (IFR, IER)

| Bit | Contents | VIA1 (level 1) | VIA2 (level 2) |
|---|---|---|---|
| 7 | IFR: one of the others is set. IER: see the note below | (common) | (common) |
| 6 | Timer 1 | (not used by woshell) | (not used by woshell) |
| 5 | Timer 2 | (not used by woshell) | (not used by woshell) |
| 4 | CB1 | ADB clock | ASC (SNDINT*) |
| 3 | CB2 | ADB data | SCSI IRQ |
| 2 | SR | ADB shift register | |
| 1 | CA1 | 60.15Hz VBL (vertical blanking signal, VBLK* in the schematics. Not synchronized with the screen, however) | Slot interrupt (the built-in video is slot $E. SLOTIRQ*) |
| 0 | CA2 | RTC 1-second signal | SCSI DRQ |

- Writing 1 to a bit of IFR clears it
- If bit 7 of a value written to IER is 1, the bits that are 1 in that value are enabled. If bit 7 is 0, the bits that are 1 in that value are disabled
- woshell uses SR of VIA1 (ADB) and CA1 of VIA2 (vertical sync of the built-in video). The ASC interrupt (CB1 of VIA2) is not enabled; sound is refilled at each vertical sync interrupt instead. The timer is only read, without interrupts

Sources: S p.4, G table 4-25 (IFR of VIA1), tables 4-20 and 4-27 (PCR and IFR of VIA2), G chapter 12 p.400 (VBL).

## Interrupt levels

| Level | Device |
|---|---|
| 7 | Interrupt button (NMI, an interrupt that cannot be masked) |
| 6, 5 | None |
| 4 | SCC |
| 3 | None |
| 2 | VIA2 |
| 1 | VIA1 |

Source: G table 3-5. NMIs keep arriving while the interrupt button is held (about one every 13µs. H 2026-11).

## Vertical sync

The SE/30 has two "vertical sync" interrupts.

| | VIA1 CA1 | VIA2 CA1 (slot $E) |
|---|---|---|
| Generated by | The 60.15Hz clock | The built-in video (PAL UI6 makes it from VSYNC*) |
| Synchronized with the screen | No (G chapter 12 p.400) | Yes |
| Frequency | 60.15Hz | 59.83Hz |
| woshell | Not used | Used (`irq.c`) |

- The interrupt of the built-in video goes from IRQ*(6) of PAL UI6 through the GLUE to VIA2 CA1 (S, P)
- When VSYNC* falls, UI6 raises an interrupt request and holds it. When software sets VIA1 PB6 to 1, UI6 clears the request (P, G table 4-14)
- VIA2 CA1 interrupts only when its input falls. If you forget to clear the request, the input stays low and the interrupt never arrives again. A request from when the ROM was running is still pending, so it is cleared once before the interrupt is enabled (H)
- One line is 704 dots (512 displayed + 192 of horizontal blanking, during which nothing is displayed), and the dot clock is 15.6672MHz (G chapter 12 p.400). One frame is 372 lines (UI6 and UG6 in P), so 15.6672MHz ÷ (704 × 372) = 59.83Hz (H)

## SCC (Z85C30, `serial.c`)

The SCC is a serial chip with two channels.

| Offset | Contents | Name in G table 10-2 |
|---|---|---|
| +0 | Channel B control | bCtl |
| +2 | Channel A control | aCtl |
| +4 | Channel B data | bData |
| +6 | Channel A data | aData |

- Offsets are from the value of the low-memory variable SCCRd (IM. G table 10-2 gives only the names)
- Channel A is the modem port and channel B the printer port (G chapter 10 p.358)
- The RTxC pin receives a 3.672MHz clock when VIA1 PA3 is 0 (G table 4-5 and chapter 10)
- Consecutive accesses are spaced about 2.2µs apart (G chapter 10)
- Sending and receiving at 9600, 115200 and 230400bps was confirmed on both ports (H 2026-11-29)
- 57600bps and below use the baud rate generator in the SCC (a circuit that divides the clock to produce the communication speed). 115200bps and 230400bps use RTxC directly instead: RTxC ÷ 32 for 115200bps (114,750bps, about 0.4% off 115200) and RTxC ÷ 16 for 230400bps

## ASC (Apple Sound Chip, `asc.c`)

This section describes the registers and the behavior found by experiment. Steps and sample code for playing sound are in [ASC.md](ASC.md).

### What the documentation says

G goes no further than this:

- The address is VIA1 + $14000 (Sound in G figure 3-6. $50F1 4000 on real hardware. "I/O space" above)
- There is 2KB (2,048 bytes) of RAM. G describes it as "1KB × 2, or 512 bytes × 4". In FIFO mode it serves as FIFOs A and B of 1KB each, and in wavetable mode as four waveform tables of 512 bytes each ("Terms" below)
- The sample rate is 22.255kHz or 44.1kHz according to G
- The volume is 0-7 (`$806`)
- Its interrupt goes to VIA2 (G chapter 13, table 4-20)
- The SE/30's internal speaker plays a mix of left and right (G chapter 13)

In the schematics (S p.7), the ASC (part number UE10) is connected as follows. This tells us its address range and how many clock inputs it has.

- The signal that selects the ASC (chip select) is SND* from the GLUE
- Address lines A0-A11 are connected, so the ASC can distinguish addresses in a range of 4KB (4,096 bytes)
- There are only two clock inputs: 15.6672MHz on the C16M pin, and 16.9344MHz from crystal Y3 on the XTAL pin. The other pins (ATEST, ANALOGA, ANALOGB, REFA, REFB) are not connected to anything. This is the basis for what is said about `$807` = 1 below
- The sound signals and the volume signals SV0-SV2 (ASC pins that output bits 7-5 of `$806`) go to the sound output chips (part numbers UB10 and UB11, SONY SND), which drive the speaker and the line output

### Terms

- **Sample**: an 8-bit unsigned value. The center value is $80, and when the output is $80 there is no swing. "Amplitude ±100" means how far the sample value swings above and below $80
- **FIFO mode** (`$801` = 1): the ASC queues the samples written by the CPU (in FIFOs A and B) and outputs them one at a time at a fixed rate. Mono uses only FIFO A; stereo uses A for the right and B for the left
- **Wavetable mode** (`$801` = 2): four voices (each one of the sounds that can play at the same time) repeatedly read and output their own waveform tables (512 bytes) in RAM. Each voice has a phase that points into the table and advances by an increment at every sample. The increment is the value added to the phase; the larger it is, the higher the pitch
- **EASC**: an improved version of the ASC used in later machines. Documentation of its registers survives, but it differs from the SE/30's ASC in places

### Registers

G does not explain how to use the registers; everything here was found on real hardware (H 2026-12-07 to 2026-12-20), with a program for testing the ASC (ascprobe) and a program that plays four voices with wavetables (ascwave). The evidence consists of serial logs, recordings of the line output (the sound output jack on the back) made on a PC, listening through headphones, and photos of the screen.

The marks in the "R/W" column of the bit tables mean:

| Mark | Meaning |
|---|---|
| R/W | The value written can be read back as it is |
| R | Read-only. Writing does not change it |
| R0 | Reading this address resets all its bits to 0 |
| C | The ASC changes the value even without a write (the "Contents" column says how) |
| × | Must not be written (it breaks the CPU's memory access) |
| — | Unused. A written value is not kept |

Bit ranges are written from the high end in tables (7-5) and from the low end in the text (bits 0-3).

| Address | Name | After startup | Contents |
|---|---|---|---|
| $000-$3FF | FIFO A / RAM | | Writing appends to FIFO A. In wavetable mode, the tables of voices 0 and 1 |
| $400-$7FF | FIFO B / RAM | | Writing appends to FIFO B. In wavetable mode, the tables of voices 2 and 3 |
| $800 | Version | $00 | Reads $00 ($B0 on the EASC) |
| $801 | Mode | $00 | 0 = paused, 1 = FIFO, 2 = wavetable |
| $802 | Output | $80 | Mono / stereo, mute. The function of bits 7 and 4-2 is unknown |
| $803 | FIFO clear | | Empties the FIFOs |
| $804 | Status | | A FIFO fell below 512 or became full. Reading resets it to 0 |
| $805 | Voice flags | $00 | A flag for each voice's wraparound, output stop and interrupt |
| $806 | Volume | $60 (volume 3) | Volume of the speaker and line output |
| $807 | Sample rate | | 0, 2 and 3 give 22,254.5Hz, 22,050Hz and 44,100Hz. 1 stops the clock |
| $809 | Internal value | | Shows a value the ASC is working on, just for an instant |
| $80F | Test | | Bits 5-4 change with the activity of the ASC. Bit 6 must not be written. Bit 7 has no effect |
| $810-$82F | Voice phases and increments | | 8 bytes per voice |
| $840-$FFF | (unused) | | No registers |

"After startup" is the value that the ROM leaves after startup (H 2026-12-07). Blank entries were not recorded. `$808`, `$80A`-`$80E` and `$830`-`$83F`, which are not listed, are unused addresses ("Other observations" below).

#### $000-$7FF (FIFOs and RAM)

- FIFOs A and B hold 1024 samples each. Samples written while a FIFO is full are discarded
- Writing anywhere in `$000`-`$3FF` appends to FIFO A. `$400`-`$7FF` is FIFO B
- In FIFO mode, reading `$000` returns the value of the FIFO A sample being played. Reading does not remove it
- FIFO A and `$000`-`$3FF` in wavetable mode appear to be the same RAM: reading `$000` after FIFO A had finished playing returned a value written earlier to the wavetable of voice 0
- With `$801` = 0 and 2, all of `$000`-`$7FF` can be read back, including the wavetables
- When a FIFO becomes empty, the output returns to $80 (the center value of a sample)
- In wavetable mode, the RAM is divided into 512-byte blocks, and voice n uses the one at n × $200

#### $801 (mode)

| Bit | R/W | Contents |
|---|---|---|
| 7-2 | — | |
| 1-0 | R/W | 0 = paused, 1 = FIFO, 2 = wavetable |

- Setting it to 0 while the FIFO is playing pauses the sound. The FIFO keeps its contents, and no bit of `$804` is set. Setting it back to 1 continues from where it stopped
- While paused, the last sample is output continuously (it does not return to $80). This differs from when the FIFO has played to the end and is empty

#### $802 (output)

| Bit | R/W | Contents |
|---|---|---|
| 7 | R/W, C | Becomes 1 when wavetable mode is selected. Stays until 0 is written. Its function is unknown |
| 6-5 | — | |
| 4-2 | R/W | Can be written and read back. Their function is unknown |
| 1 | R/W | 0 = mono, 1 = stereo |
| 0 | R/W | 1 = mute (no sound, but the FIFOs keep advancing) |

- With bit 1 = 0 (mono), FIFO A goes to both left and right, and FIFO B is not read. With bit 1 = 1 (stereo), FIFO A goes to the right and FIFO B to the left. In wavetable mode, the sum of voices 0 and 1 is the right and the sum of voices 2 and 3 is the left
- With bit 0 = 1 (mute), there is no sound, but the FIFOs continue to be read. There is no sound in wavetable mode either
- Bit 7 becomes 1 about 20µs after `$801` is set to 2, and stays 1 when `$801` is set back to 0. In FIFO mode it does not change, even when a FIFO becomes empty or overflows. It has nothing to do with left and right either
- The value after startup is $80 probably because the ROM played the startup sound in wavetable mode, as bit 7 is set when that mode is selected

#### $803 (FIFO clear)

| Bit | R/W | Contents |
|---|---|---|
| 7 | R/W | Setting it to 1 and then back to 0 empties FIFOs A and B |
| 6-0 | — | |

- Writing `$80` and then `$00` empties the FIFOs. Bit 7 reads back as written

#### $804 (status)

| Bit | R/W | Contents |
|---|---|---|
| 7-4 | — | |
| 3 | R0 | FIFO B became full |
| 2 | R0 | The number of samples left in FIFO B fell below 512 |
| 1 | R0 | FIFO A became full |
| 0 | R0 | The number of samples left in FIFO A fell below 512 (see the note below for other cases) |

- Reading `$804` resets all bits to 0
- Bits 0 and 1 are set in both mono and stereo. Bit 2 is set while FIFO B is playing in stereo (bit 1 of `$802` = 1). Bit 3 is set when FIFO B is written until full, even in mono
- Bit 0 is also set in two other cases: when the FIFOs are emptied with `$803`, and when samples are written slowly one at a time and the count rises through 512. When a whole refill was written at once, it was not set on the way up. The speed at which this changes has not been investigated. In every case, the CB1 flag of VIA2 is set
- When the FIFO has played to the end and is empty, no bit is set
- When any bit is set, the ASC raises an interrupt ("Interrupts" below). While a bit remains set, the CPU does not get the next interrupt

#### $805 (voice flags)

| Bit | R/W | Contents |
|---|---|---|
| 7 | R/W | 1 = stop the output, and raise an interrupt each time a flag clears |
| 6-4 | — | |
| 3-0 | R/W, C | Flags of voices 3-0. The ASC sets a flag to 0 when the phase of that voice wraps around |

- If you write 1 to bits 0-3, the ASC sets each one to 0 when the phase of that voice wraps around (has gone through the whole table). Reading back gives the written value for voices that have not wrapped yet, and 0 for those that have
- Setting bit 7 stops the output. Voices whose flag is 1 keep advancing their phase but make no sound. Voices whose flag is 0 stop advancing too
- While bit 7 is set, the ASC raises an interrupt each time a flag clears. The interrupt request and how to clear it are in "Wavetable interrupts" below
- Without bit 7, voices keep playing when their flags clear, and the sound does not change

#### $806 (volume)

| Bit | R/W | Contents |
|---|---|---|
| 7-5 | R/W | Volume 0-7 (7 is the loudest). If the value is v, the amplitude is proportional to 2v + 1 |
| 4-0 | — | |

- It changes the level of the line output as well as the speaker. 0 is not silent
- This was measured by playing a sine wave of amplitude ±100 and recording the line output. The amplitudes from 0 to 7 are 1:3:5:7:9:11:13:15 (within 1% of the measured values). The waveform stays a clean sine wave at every setting (H 2026-12-31)
- In the recordings of 2026-12-20, the peaks of the wave looked bent at 3 and above. This was probably caused by overload in the input circuit of the recorder

#### $807 (sample rate)

| Bit | R/W | Contents |
|---|---|---|
| 7-2 | — | |
| 1-0 | R/W | Sample rate (table below) |

| Value | Sample rate |
|---|---|
| 0 | 22,254.5Hz (15.6672MHz ÷ 704) |
| 1 | The clock stops (see below) |
| 2 | 22,050Hz (16.9344MHz ÷ 768) |
| 3 | 44,100Hz (16.9344MHz ÷ 384) |

The rates measured on real hardware were 22,254.5Hz for 0, 22,048.2Hz for 2 and 44,098Hz for 3, in agreement with the calculation (H 2026-12-07).

- With 1, the sample clock stops. Instead, the FIFO position advances irregularly each time the CPU accesses memory. Repeating one kind of access 40 times advances it by 40 or 64 samples for ASC accesses (1.00 or 1.60 per access). Which of the two depends on the kind of access (the address, and whether it is a read or a write). For example, `$000` gives 1.60 when read and 1.00 when written. No rule for which kind gives which has been found. Reading the VIA or RAM also advances it, by about 24 samples (about 0.6 per access). Without any access, it does not advance however much time passes
- With 1, the wavetable phase does not advance
- This is a guess, but since the schematics show no third clock input, an input connected to nothing (a floating input) is probably picking up signal noise from CPU accesses. It cannot be used for sound

#### $809 (internal value)

| Bit | R/W | Contents |
|---|---|---|
| 7-0 | R, C | Usually reads 0. Sometimes shows a value that the ASC is working on |

- What can be seen is the FIFO A value being played in FIFO mono mode, and in wavetable mode a table value, a partial sum while the four voices are being added, or a byte of a phase (bits 16-23). No value was seen in FIFO stereo mode
- In wavetable mode, values are visible only while bits 5-4 of `$80F` are both 1 (`$80F` = $30). In FIFO mode, they are also visible while it is `$00`

#### $80F (test)

| Bit | R/W | Contents |
|---|---|---|
| 7 | R/W | Setting it to 1 changes nothing in CPU accesses, phase advance or sound |
| 6 | × | Setting it to 1 breaks the CPU's memory accesses (RAM too) |
| 5-4 | C | The two alternate between 0 and 1 together ($00 and $30 for the whole of `$80F`) |
| 3-0 | — | |

- Bits 4-5 change with the activity of the ASC. The length of one cycle (from one change to $30 to the next) was different in each measurement (61, 84 and 116-122µs with `$807` = 0). That is about the same as the interval between reads, so the true value has not been measured. With `$807` = 1, they stay at 1 and do not move
- Setting bit 6 to 1 immediately causes a bus error (the exception for a failed CPU memory access), or a hang without any exception. Neither woshell nor the test programs write this bit
- Bit 7 was checked by playing a chord with wavetables. The recordings with 0 and 1 show no difference in pitch, loudness or harmonics (H 2026-12-31)

#### $810-$82F (voice phases and increments)

| Address | R/W | Contents |
|---|---|---|
| $810 + 8n (4 bytes) | R/W, C | Phase of voice n. Advanced by the ASC while playing |
| $814 + 8n (4 bytes) | R/W | Increment of voice n |

In both, the lowest address holds the most significant byte. How to use them is in "Wavetable mode" below.

#### $840-$FFF

- There are no registers. They read $00, and still read $00 after a write. No exception occurs
- `$800`-`$83F` is not mirrored here either. `$F00`-`$F3F`, where the EASC has its read and write positions, rate, and left and right volume, does not exist on the SE/30's ASC
- Sometimes only bit 0 reads as 1 ("Other observations" below)

### Interrupts

- When FIFO A falls below 512, the ASC raises an interrupt. The CB1 input of VIA2 goes low (falling edge), and the CPU gets a level 2 interrupt. Refilling 256 samples at each interrupt gives about 87 interrupts per second at 22,254.5Hz (one for each time 256 samples are played)
- While a bit remains set in `$804`, the interrupt request stays active and the CB1 line stays low (L). In the interrupt, therefore, finish refilling before you read `$804`
- In stereo, the CPU also gets an interrupt when FIFO B falls below 512 (bit 2 of `$804`)
- No interrupt occurs when the FIFO has played to the end and is empty
- At 44,100Hz (`$807` = 3), bit 0 of `$804` (and bit 2 in stereo) may be set again during a refill. If `$804` is read before the refill, the CPU gets an interrupt for that second bit about 0.5ms later. Reading it after the refill should prevent this too

### Wavetable interrupts

- When bit 7 of `$805` is 1 and the flag of a voice (bits 0-3 of `$805`) clears (the phase of that voice wraps around), the ASC raises an interrupt and the CPU gets it (VIA2 CB1. No bit of `$804` is set)
- The request stays active until `$805` or `$804` is read. Writing `$805` does not clear it. Nor does reading `$000`, `$800`-`$803`, `$806`, `$807`, `$809`, `$80F` or `$810` (H 2026-12-31)
- If it is not read, no interrupt occurs when the second and later flags clear
- Reading `$805` in the interrupt tells you which voices have gone through their tables, and also clears the request
- If bit 7 is 0, no interrupt occurs when a flag clears. Just playing with wavetables causes none either

### Wavetable mode ($801 = 2)

- There are four voices. RAM `$000`-`$7FF` is divided into waveform tables of 512 bytes, and voice n uses the one at n × $200 (the table of voice 0 is in the same RAM as FIFO A)
- Phase (`$810` + 8n, 4 bytes): the phase is the low 3 bytes (24 bits). It advances by the increment (`$814` + 8n, 4 bytes) at every sample and wraps around at 2^24. The position in the table is bits 15-23 of these 24 bits (9 bits = 512)
- The first byte of the phase (the lowest address) is not part of the phase; it shows the current sample (table value) of that voice
- Frequency = increment × sample rate ÷ 2^24. With `$807` = 0, this is increment × 22,254.5 ÷ 2^24 (440Hz with an increment of $00050FBB). The phase advances at 22,050Hz with `$807` = 2 and at 44,100Hz with 3, and stops with 1 (it does not advance even when the CPU accesses memory)
- There is no interpolation between neighboring table values: the fraction of the position is dropped, and the value there is output. So if the low bits of the increment (bits 0-14) are not 0, the error from dropping the fraction is heard as noise (it sounds like a hiss). The steeper the waveform, the louder the noise, and lowering the amplitude does not reduce it. Waveforms with limited harmonics (smooth, without sudden jumps) reduce it. Using 44,100Hz did not reduce it audibly
- The table values of the voices (unsigned) are simply added, and the low 8 bits of the sum are output. The sum does not stop at the limits; it wraps around
- The center value of the tables must therefore be lowered to suit the number of voices added. In mono, where four voices are added, $20 makes the center of the sum $80. In stereo (bit 1 of `$802` = 1), where two voices are added on each side, use $40
- If four voices are played with the center value left at $80, the center of the sum is $200, whose low 8 bits are $00. The slightest swing downwards jumps to the $FF side, and the sound distorts
- In stereo, the sum of voices 0 and 1 goes to the right, and the sum of voices 2 and 3 to the left
- No volume register for individual voices has been found. Rewrite the table with a different amplitude instead

### Other observations

- Unused addresses (`$808`, `$80A`-`$80E`, `$830`-`$83F`, `$840`-`$FFF`) usually read $00, but sometimes only bit 0 reads as 1. This was seen at `$80A`, `$80D`, `$80E`, `$830`-`$83E`, `$F22`, `$F24` and `$F27`. It has nothing to do with the value written. It is probably a bit that is connected to nothing and has no definite value, so it carries no meaning
- In recordings of the line output, a loud sound sometimes dropped by 20dB after about 1.6 seconds (2026-12-07, 2026-12-20). It did not happen with another recording device, so it was probably automatic gain control on the recording side (the PC's input), not something the ASC does

### Still unknown

- Which pin is the input selected by `$807` = 1
- The function of bit 7 and bits 2-4 of `$802`
- The function of bits 4-5 of `$80F`. In wavetable mode, they probably indicate when voices are being read and added
- What happens when bit 6 of `$80F` is set to 1

## RTC and PRAM (Apple 343-0042-B, `rtc.c`)

The RTC is a battery-powered clock chip. It also has a 256-byte area for settings that survives power-off (PRAM).

- It is connected to bits 0-2 of VIA1 port B (G table 4-14, S p.4). For the communication procedure, G refers to IM
- Commands are 1 or 2 bytes. z, a and b in a command are bits that take a value: z is read or write (1 to read, 0 to write), and a and b are address bits

| Command | Contents |
|---|---|
| z00aa001 | Seconds (a 4-byte counter). aa = 0 is the least significant byte, 3 the most significant |
| 00110101 | Write protection. If bit 7 of the data byte sent next is 1, writing is disabled; if 0, enabled |
| z0111aaa 0bbbbb00 | 256-byte PRAM (2-byte command). The PRAM address is aaabbbbb, made by joining aaa of the first byte and bbbbb of the second |

- The 2-byte PRAM commands are not in the documents at hand; reading and writing were confirmed on real hardware (H 2026-11-13)
- If the machine's battery is dead, the clock restarts from 0 at power-on, and the ROM reinitializes PRAM with fixed values (H 2026-11-13)

## ADB (`adb.c`, `keyboard.c`, `mouse.c`)

ADB is Apple's bus for connecting keyboards and mice. There is an ADB transceiver between VIA1 and the ADB devices.

| Line | Contents |
|---|---|
| VIA1 PB3 | vFDBInt: ADB interrupt (0 = there is communication to handle) |
| VIA1 PB5-PB4 | vFDesk2, vFDesk1: transceiver state ST1, ST0 (table below) |
| VIA1 SR | Data. Sent and received one byte at a time through the shift register SR, clocked by CB1 |

| ST1, ST0 | State |
|---|---|
| 0, 0 | Send a command |
| 0, 1 | Even-numbered byte |
| 1, 0 | Odd-numbered byte |
| 1, 1 | Idle |

Sources: G table 4-14 and chapter 8, S p.4, `adb.c`.

- The communication procedure (transferring bytes while alternating the state between even and odd, no reply, service request) is based on Linux's `drivers/macintosh/via-macii.c` and was confirmed on real hardware (H)
- The key codes are a US layout table confirmed on real hardware (H)
- The format of commands follows G chapter 8. The top 4 bits are the address, and the rest select Talk / Listen / Flush / SendReset and the register R0 to R3
- The format of R3 also follows G chapter 8. The low 4 bits of the first byte are the address, and the second byte is the handler ID (a number for the type of device and how it behaves)
- The default addresses (2 = keyboard, 3 = mouse, 4 = tablet) and the format of the mouse's R0 (the button and 7-bit movement) also follow G chapter 8
- On real hardware (2026-12-20), R0 was received from both the keyboard and the mouse. For mouse movement, right and down are positive
- Listen also worked on real hardware. The first byte of R3 is the new address, and $FE in the second byte means "change only the address". Writing `05 FE` to the mouse at address 3 moved it to address 5, and writing `03 FE` at address 5 moved it back to 3
- A Listen that sets the handler to 1 (`03 01`) was not accepted, and the handler stayed at $02. Sending Listen did not increase the restarts shown by the `adb` command
- On real hardware, Talk R3 gave `4c 02` for the keyboard and `48 02` or `4a 02` for the mouse (handler $02 for both). Both were USB devices connected through a USB-to-ADB converter, so these are the answers of the converter; Apple ADB devices have not been tested. The low 4 bits of the first byte were not the address, and on the mouse they changed with every read. As G chapter 8 says, devices answer Talk R3 with a random value in place of the address (to detect address collisions). Bit 5 (service requests allowed) was 0 on both
- When Talk R3 was sent right after startup, with the transceiver idle, the value returned on real hardware was corrupted (`fd 2c` for the keyboard). Now, polling of the keyboard starts first, and the command is sent in between. With this, R3 as found at startup is also `4c 02` and `4a 02`
- Once at startup, the interrupts stop for 0.1 seconds and a restart occurs (restarts in the `adb` command becomes 1, both on real hardware and in MAME). They do not stop after that. The cause has not been investigated yet
- In MAME, the keyboard and mouse answered Talk R3 with `02 01` and `03 01` (handler $01)
- In MAME, the ADB interrupt (vFDBInt) stays 0 even at the second byte right after "no reply", so in that case a service request cannot be told apart. For this reason, whenever a poll returns no data, polling always moves on to the next device in the list

## SWIM (`floppy.c`)

The SWIM is the chip that runs the floppy drives.

- The address is taken from the low-memory variable IWM (VIA1 + $16000 in G figure 3-6). NetBSD/mac68k (`iwm_fd.c`) also uses $50F0 0000 + $16000 for machines of the same family as the SE/30. The value of the low-memory variable on real hardware was the same (H 2026-12-05)
- The registers are $200 apart (D: *SWIM Chip User's Reference*, NetBSD)
- The 16 lines of IWM mode, the status byte, the registers of ISM mode, and how to return from ISM to IWM follow Apple's internal document *SWIM Chip User's Reference* Rev 1.5 (1988, [SWIMDesignDocs on archive.org](https://archive.org/details/SWIMDesignDocs)) (D)
- The numbers and meanings of the drive registers are those on which the tables in NetBSD/mac68k (`iwmreg.h`, based on *Inside Macintosh* III-34 to 44) and Linux (`drivers/block/swim.c`) agree. Numbers 5 and D are only in Linux (for the SuperDrive. D)
- SEL is bit 5 of VIA1 port A (G table 4-5, S p.4)

## SCSI (NCR 53C80, `scsi.c`)

The SCSI chip is an NCR 53C80 (UI12 in the schematics, the CMOS version of the NCR 5380). It is used only for reading.

- The address is VIA1 + $10000 (SCSI in G figure 3-6)
- The registers are $10 apart, because A0-A2 of the chip are connected to address lines A4-A6 of the machine. The data lines are D24-D31 (S p.6)
- The register bits and the transfer procedure follow NCR's *5380-53C80 SCSI Interface Chip Design Manual* (SP-1051, March 1986. `components/ncr_symbios/scsi/5380/` on [bitsavers](https://bitsavers.org/)). They also agree with the definitions in NetBSD (`ncr5380reg.h`) (D)

| Offset | read | write |
|---|---|---|
| +$00 | Current data on the bus | Data to output |
| +$10 | Initiator signals (including the arbitration state) | Initiator signals (data output, ATN, SEL, BSY, ACK, RST) |
| +$20 | Mode | Mode (bit 0 = start arbitration) |
| +$30 | Expected phase | Expected phase |
| +$40 | Current bus signals (REQ, BSY, phase and so on) | ID that raises an interrupt when selected |
| +$50 | Status (DRQ, interrupt, phase match and so on) | Start DMA send |
| +$60 | Data received by DMA | Start DMA receive (target) |
| +$70 | Reading clears the interrupt and the parity error | Start DMA receive (initiator) |

- There are three ways to transfer data (G chapter 11). woshell uses the simplest one, in which the CPU watches REQ and drives ACK. Pseudo-DMA ($5000 6000 and $5001 2000) is faster, but causes a bus error if the data does not arrive in time, so it is not used yet
- The machine's own ID is 7. Devices are selected without ATN, so a device never releases the bus in the middle of a command
- DRQ is connected to CA2 of VIA2, and IRQ to CB2 of VIA2 (S p.4, p.6). The interrupts are not enabled
- On real hardware, data could be read from a 540MB SCSI disk emulator. Loading 1MB into RAM runs at 198KB/s (H 2027-01-01)

## Screen

| Item | Value |
|---|---|
| Size | 512 × 342 pixels |
| Display | Black and white. 1 bit per pixel, 1 = black |
| One row | 64 bytes (low-memory variable ScreenRow) |
| Frame buffer | Taken from the low-memory variable ScrnBase |

Sources: G chapters 2 and 12, IM.

## Differences between MAME and real hardware

MAME's SE/30 differs from real hardware in the following ways. Use this as a reference when something behaves differently in MAME.

- In MAME, the slot $E interrupt arrives only once every 2 frames (about 30Hz). The next interrupt also arrives even if the request is not cleared with VIA1 PB6
- In MAME, SCC channel A is named `printer` and B is named `modem` (the opposite of Apple's documentation)
- MAME does not emulate using the SCC's RTxC directly as the clock (115200 and 230400bps), so those speeds cannot be tried
- In MAME, the ASC's sample rate is about 22,257Hz, and the volume (`$806`) is not emulated. Setting `$807` = 2 (22,050Hz) does not change the rate, so refills fall short and noise gets into the sound
- In MAME, ASC wavetables produce the same sound on the left and right even in stereo (bit 1 of `$802` = 1). The first byte of the phase (the current sample) and `$809` are not emulated either
- In MAME, the flags in the ASC's `$805` do not clear when a phase wraps around
