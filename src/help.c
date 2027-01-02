/**
 * @file help.c
 * @brief コマンドの一覧と説明 (cmd_help)
 *
 * コマンドを足したら、ここの help_items にも足す (決まりは src/README.ja.md の「コマンドを足すとき」)。
 * 足し忘れは、make のときに tools/common/checkhelp.py が見つける。
 */
#include "cmds.h"
#include "console.h"
#include "fmt.h"
#include "shell.h"

/* usage = 使い方 (先頭の語がコマンドの名前)。0 なら分類の見出しで、text が分類の名前。
   more = 補足 (1 行ごとに '\n' で終える。なければ 0) */
static const struct { const char *usage, *text, *more; } help_items[] = {
    { 0, "shell", 0 },
    { "help [name]",              "list the commands, or explain one", 0 },
    { "h",                        "command history", 0 },
    { "vars",                     "shell variables", 0 },
    { "printf \"fmt\", ...",      "formatted print (%d %x %s %c ...)", 0 },
    { "cls",                      "clear screen", 0 },
    { "version",                  "show version", 0 },
    { "reboot",                   "restart the machine (ROM)", 0 },
    { 0, "memory", 0 },
    { "d [addr[,n[,width]]]",     "display memory",
      "addr   default: continue from the last address\n"
      "n      number of units\n"
      "width  1, 2 or 4 bytes\n" },
    { "m addr[,width]",           "modify memory (hex input)",
      "Enter = next address, '.' = quit\n" },
    { "mem",                      "memory map", 0 },
    { "malloc n",                 "allocate memory", 0 },
    { "free p",                   "does nothing (malloc cannot give memory back)", 0 },
    { "ramscan [start[,end]]",    "find physical RAM (1MB steps)", 0 },
    { "mmu [addr]",               "show MMU and cache state, or how addr is translated", 0 },
    { "mode32 [n[,start[,end]]]", "32-bit mode test",
      "n  0 = info only, 1 = screen (inverted for 1 s), 2 = RAM,\n"
      "   3 = RAM with bank B moved to 0x04000000\n" },
    { 0, "system", 0 },
    { "irqs",                     "interrupt counts per level", 0 },
    { "ticks",                    "vsync count since boot", 0 },
    { "delay n",                  "wait n vsyncs", 0 },
    { "date",                     "show the clock (returns seconds since 1904)", 0 },
    { "setdate y,mo,d[,h,mi,s]",  "set the clock", 0 },
    { "pram [addr[,n]]",          "display parameter RAM (256 bytes)", 0 },
    { "pramw addr,v",             "write one byte of parameter RAM",
      "CAUTION: this changes the settings that Mac OS uses\n" },
    { "scrbench [lines]",         "measure screen read/write/move and scrolling speed", 0 },
    { 0, "serial", 0 },
    { "serial",                   "serial port, speed and counts", 0 },
    { "port 'a' / port 'b'",      "use the modem (a) or printer (b) port", 0 },
    { "baud n",                   "set serial speed (300-57600, 115200, 230400)", 0 },
    { "serout on",                "copy screen output to serial (1) or not (0)", 0 },
    { 0, "input", 0 },
    { "kbd [1-2]",                "show or set the keyboard layout (1 = US, 2 = JIS)", 0 },
    { "kbdtest",                  "show key codes and characters (Esc = stop)", 0 },
    { "mouse",                    "show mouse movement and buttons (key = stop)", 0 },
    { "adb",                      "ADB devices, their last R0 data and bus counts", 0 },
    { "adbscan",                  "look for ADB devices again (Talk R3 to 1-15)", 0 },
    { "adbtalk addr,reg",         "send Talk and show the reply", 0 },
    { "adblisten addr,reg,n,b..", "send Listen with n bytes (0-7)",
      "example: adblisten 3,3,2,0x05,0xFE   move the mouse to address 5\n" },
    { "adbwatch addr",            "show R0 data from one device (key = stop)", 0 },
    { 0, "floppy", 0 },
    { "fd [drive]",               "drive registers (0 = internal, 1 = external)", 0 },
    { "fdcmd drive,reg[,us]",     "send a drive command",
      "drive  0 = internal, 1 = external\n"
      "reg    2 = motor on, 6 = motor off, 7 = eject\n" },
    { "fdseek drive,track[,us]",  "move the head to a track (0-79) via track 0",
      "us  extra wait per step if the drive does not report stepping\n" },
    { "fdtach [drive]",           "spin the disk and count tach pulses (rpm)", 0 },
    { "fdwatch drive,reg",        "show changes of one drive register (key = stop)",
      "reg  8 = disk in or out\n" },
    { "fdeject [drive[,us]]",     "eject the disk and wait until it is out (max 2 s)", 0 },
    { 0, "disk", 0 },
    { "scsi",                     "list SCSI devices (ID 0-6)", 0 },
    { "scsipart id",              "list the Apple partitions of a SCSI disk", 0 },
    { "scsiread id,blk[,n[,addr]]", "read blocks of a SCSI disk",
      "n     number of 512-byte blocks (default 1)\n"
      "addr  read into RAM here instead of showing the blocks\n" },
    { "mount id",                 "use the FAT volume on a SCSI disk (read only)", 0 },
    { "ls [\"folder\"]",          "list files", 0 },
    { "cat \"file\"",             "show a text file (key = stop)", 0 },
    { "load \"file\", addr",      "read a file into RAM (returns its size)",
      "example: load \"sound/a.wav\", 0x4000000\n" },
    { 0, "sound", 0 },
    { "beep [hz[,ms]]",           "sound a tone (default 880 Hz, 120 ms)", 0 },
    { "wav \"file\"[, addr]",     "load a WAV file and play it",
      "addr  where to load it (default: the largest free RAM)\n"
      "while playing: + and - change the volume, other keys stop\n" },
    { "wavbg \"file\"[, addr]",   "load a WAV file and play it while you use the shell",
      "stops if other data is loaded over it. the bell is silent while it plays\n" },
    { "wavstop",                  "stop the sound and show the refill statistics", 0 },
    { "wavmem addr",              "play a WAV file already in RAM (keys: see wav)", 0 },
    { "vol [1-7]",                "show or set the sound volume", 0 },
    { 0, "fun", 0 },
    { "wo",                       "a fish swims across the line", 0 },
};

#define ITEMS (sizeof help_items / sizeof help_items[0])
#define INDENT (10)                     /* 一覧で、分類の名前の幅 */

/* 使い方の先頭の語 (コマンドの名前) を name に写し、長さを返す */
static int item_name(const char *usage, char *name, int max)
{
    int n = 0;
    for (; n < max && usage[n] && usage[n] != ' '; n++)
        name[n] = usage[n];
    name[n] = 0;
    return n;
}

/* 1 つのコマンドの説明 */
static void show_item(unsigned i)
{
    printf("%s   %s\n", help_items[i].usage, help_items[i].text);
    int bol = 1;
    for (const char *p = help_items[i].more; p && *p; p++) {
        printf(bol ? "  %c" : "%c", *p);
        bol = *p == '\n';
    }
}

int cmd_help(uint32_t func)
{
    char name[32];
    if (func) {
        for (unsigned i = 0; i < ITEMS; i++) {
            if (!help_items[i].usage)
                continue;
            item_name(help_items[i].usage, name, sizeof name - 1);
            const struct symtab_entry *s = shell_sym_find(name);
            if (s && s->addr == func) {
                show_item(i);
                return 0;
            }
        }
        printf("no help. usage: help name   (example: help beep)\n");
        return -1;
    }
    printf("Expressions are C-like:  x = 3 + 4    *0x80000    &x    'A'\n");
    printf("Call any function by name:  func a, b   or   func(a, b)\n");
    printf("Keys: arrows / ^A ^E ^K ^U edit, Up/Down history, Tab completes a name,\n");
    printf("      ^C cancel, ^L clear. Interrupt button aborts a running command.\n");
    int col = 0;
    for (unsigned i = 0; i < ITEMS; i++) {
        if (!help_items[i].usage) {
            printf("\n%-*s", INDENT, help_items[i].text);
            col = INDENT;
            continue;
        }
        const int n = item_name(help_items[i].usage, name, sizeof name - 1);
        if (col + n >= CONSOLE_COLS) {
            printf("\n%-*s", INDENT, "");
            col = INDENT;
        }
        printf("%s ", name);
        col += n + 1;
    }
    printf("\n\nhelp name = how to use one command   (example: help beep)\n");
    return 0;
}
