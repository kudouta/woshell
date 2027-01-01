/**
 * @file cmds.c
 * @brief シェルの組み込みの関数
 *
 * どれもふつうの C の関数で、シンボルテーブルから名前で呼ばれる (引数はすべて 32 ビットの整数)。
 * 名前が短いものが多いのは、シェルで打ちやすくするため。
 */
#include <stdint.h>
#include "console.h"
#include "fmt.h"
#include "shell.h"
#include "cmds.h"
#include "symtab.h"
#include "keyboard.h"
#include "video.h"
#include "timer.h"
#include "platform.h"
#include "rtc.h"
#include "beep.h"
#include "pcm.h"
#include "wav.h"
#include "cpu.h"
#include "serial.h"
#include "floppy.h"
#include "scsi.h"
#include "ff.h"
#include "disk.h"
#include "adb.h"
#include "mouse.h"
#include "version.h"                    /* build/version.h (Makefile が VERSION と git から作る) */

extern char _start[], __bss_end[], __stack_top[];     /* stage2.ld */

static const struct { const char *usage, *text; } help_items[] = {
    { "help",                     "this list" },
    { "d [addr[,n[,width]]]",     "display memory (n units, width 1/2/4)" },
    { "m addr[,width]",           "modify memory (Enter = next, '.' = quit)" },
    { "printf \"fmt\", ...",      "formatted print (%d %x %s %c ...)" },
    { "h",                        "command history" },
    { "vars",                     "shell variables" },
    { "mem",                      "memory map" },
    { "malloc n / free p",        "allocate memory (free does nothing)" },
    { "ticks",                    "vsync count since boot" },
    { "irqs",                     "interrupt counts per level" },
    { "delay n",                  "wait n vsyncs" },
    { "date",                     "show the clock (returns seconds since 1904)" },
    { "setdate y,mo,d[,h,mi,s]",  "set the clock" },
    { "pram [addr[,n]]",          "display parameter RAM (256 bytes)" },
    { "pramw addr,v",             "write one byte of parameter RAM" },
    { "serial",                   "serial port, speed and counts" },
    { "port 'a' / port 'b'",      "use the modem (a) or printer (b) port" },
    { "baud n",                   "set serial speed (300-57600, 115200, 230400)" },
    { "serout on",                "copy screen output to serial (1) or not (0)" },
    { "fd [drive]",               "floppy drive registers (0 = internal, 1 = external)" },
    { "fdcmd drive,reg[,us]",     "send a drive command (2 motor on, 6 off, 7 eject)" },
    { "fdtach [drive]",           "spin the disk and count tach pulses (rpm)" },
    { "fdseek drive,track[,us]",  "move the head to a track (0-79) via track 0 (us: extra wait per step)" },
    { "fdwatch drive,reg",        "show changes of one drive register (key = stop)" },
    { "fdeject [drive[,us]]",     "eject the disk and wait until it is out (max 2 s)" },
    { "scsi",                     "list SCSI devices (ID 0-6)" },
    { "scsipart id",              "list the Apple partitions of a SCSI disk" },
    { "scsiread id,blk[,n[,addr]]", "show n blocks of a SCSI disk, or read them to addr" },
    { "mount id",                 "use the FAT volume on a SCSI disk (read only)" },
    { "ls [\"folder\"]",          "list files" },
    { "cat \"file\"",             "show a text file (key = stop)" },
    { "load \"file\", addr",      "read a file into RAM (returns its size)" },
    { "wav \"file\"[, addr]",     "load a WAV file and play it (key = stop)" },
    { "vol [1-7]",                "show or set the sound volume" },
    { "wavmem addr",              "play a WAV file already in RAM (key = stop)" },
    { "adb",                      "ADB devices, their last R0 data and bus counts" },
    { "adbscan",                  "look for ADB devices again (Talk R3 to 1-15)" },
    { "adbtalk addr,reg",         "send Talk and show the reply" },
    { "adblisten addr,reg,n,b..", "send Listen with n bytes (0-7)" },
    { "adbwatch addr",            "show R0 data from one device as it arrives (key = stop)" },
    { "mouse",                    "show mouse movement and buttons (key = stop)" },
    { "kbd [1-2]",                "show or set the keyboard layout (1 = US, 2 = JIS)" },
    { "kbdtest",                  "show key codes and characters (Esc = stop)" },
    { "cls",                      "clear screen" },
    { "beep [hz[,ms]]",           "sound a tone (default 880 Hz, 120 ms)" },
    { "mmu [addr]",               "show MMU and cache state, or how addr is translated" },
    { "ramscan [start[,end]]",    "find physical RAM (1MB steps)" },
    { "mode32 [n[,start[,end]]]", "32-bit mode test: 0 info, 1 screen, 2 RAM, 3 RAM (split banks)" },
    { "scrbench [lines]",         "measure screen read/write/move and scrolling speed" },
    { "wo",                       "a fish swims across the line" },
    { "version",                  "show version" },
    { "reboot",                   "restart the machine (ROM)" },
};

int cmd_help(void)
{
    printf("Expressions are C-like:  x = 3 + 4    *0x80000    &x    'A'\n");
    printf("Call any function by name:  func a, b   or   func(a, b)\n");
    printf("Keys: arrows / ^A ^E ^K ^U edit, Up/Down history, ^C cancel,\n");
    printf("      ^L clear. Interrupt button aborts a running command.\n\n");
    for (unsigned i = 0; i < sizeof help_items / sizeof help_items[0]; i++)
        printf("  %-24s %s\n", help_items[i].usage, help_items[i].text);
    return 0;
}

int cmd_version(void)
{
    /* 例: woshell 0.1.0 (v0.1.0-2-g1a2b3c4-dirty) for SE/30 - built Nov 21 2026
       かっこの中は git describe の結果。タグのバージョンそのものなら出さない */
    printf("woshell " WOSHELL_VERSION);
    if (WOSHELL_GIT[0])
        printf(" (" WOSHELL_GIT ")");
    printf(" for " MACHINE_NAME " - built " __DATE__ "\n");
    return 0;
}

int cmd_cls(void)
{
    console_clear();
    return 0;
}

int cmd_beep(int hz, int ms)
{
    beep_play(hz > 0 ? hz : 880, ms > 0 ? ms : 120);
    return 0;
}

int cmd_ramscan(uint32_t start, uint32_t end)
{
    platform_ram_scan(start, end);
    return 0;
}

int cmd_mode32(int test, uint32_t start, uint32_t end)
{
    return platform_mode32_test(test, start, end);
}

int cmd_mmu(uint32_t addr)
{
    if (addr)
        cpu_mmu_report_addr(addr);
    else
        cpu_mmu_report();
    return 0;
}

int cmd_wo(void)
{
    static const char fish[] = "<o))))><";
    const int len = (int)sizeof fish - 1;
    const int cols = console_cols();

    /* 魚の頭の桁 x を右端から左へ 1 桁ずつ動かし、左端の外へ出たら終わる。
       毎回、行を消してから桁を指定して描くので、シリアルに送るのも数バイトで済む */
    for (int x = cols - 1; x > -len; x--) {
        const int skip = x < 0 ? -x : 0;                /* 左端の外に出た部分 */
        printf("\033[2K\033[%dG", (x < 0 ? 0 : x) + 1);
        for (int i = skip; i < len && x + i < cols; i++)
            console_putc(fish[i]);
        console_flush();
        video_wait_vsync();                             /* 2 垂直同期で 1 桁 (約 30 桁/秒) */
        video_wait_vsync();
    }
    console_puts("\033[2K\r");
    return 0;
}

int cmd_h(void)
{
    shell_history();
    return 0;
}

int cmd_vars(void)
{
    shell_vars();
    return 0;
}

uint32_t cmd_ticks(void)
{
    return video_vsync_count();
}

int cmd_irqs(void)
{
    printf("level  count       unhandled   last cause  source\n");
    for (int l = 0; l < PLATFORM_IRQ_LEVELS; l++) {
        const uint32_t u = platform_irq_unhandled(l);
        printf("  %d    %-10u  %-10u  ", l, (unsigned)platform_irq_count(l), (unsigned)u);
        if (u)
            printf("0x%02x        ", (unsigned)platform_irq_detail(l));
        else
            printf("-           ");
        printf("%s\n", platform_irq_name(l));
    }
    uint32_t presses, last_n, last_us;
    platform_nmi_stats(&presses, &last_n, &last_us);
    printf("interrupt button: %u presses; last press: %u NMIs over %u us\n",
           (unsigned)presses, (unsigned)last_n, (unsigned)last_us);
    return 0;
}

int cmd_delay(int n)
{
    while (n-- > 0)
        video_wait_vsync();
    return 0;
}

int cmd_reboot(void)
{
    console_puts("rebooting...\n");
    console_flush();
    platform_reboot();
}

/* ---- 時計 ----
 * 時計は 1904 年 1 月 1 日 (金曜) 0 時からの秒数を数えている。1904 年はうるう年 */

static int is_leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static int month_days(int y, int m)
{
    static const uint8_t days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return days[m - 1] + (m == 2 && is_leap(y));
}

uint32_t cmd_date(void)
{
    const uint32_t secs = rtc_get();
    uint32_t days = secs / 86400u, rest = secs % 86400u;
    static const char wday[7][4] = { "Fri", "Sat", "Sun", "Mon", "Tue", "Wed", "Thu" };
    const char *wd = wday[days % 7];
    int y = 1904, m = 1;
    while (days >= (uint32_t)(is_leap(y) ? 366 : 365))
        days -= is_leap(y) ? 366 : 365, y++;
    while (days >= (uint32_t)month_days(y, m))
        days -= (uint32_t)month_days(y, m), m++;
    printf("%04d-%02d-%02d %s %02u:%02u:%02u\n", y, m, (int)days + 1, wd,
           (unsigned)(rest / 3600), (unsigned)(rest / 60 % 60), (unsigned)(rest % 60));
    return secs;
}

int cmd_setdate(int y, int mo, int d, int h, int mi, int s)
{
    if (y < 1904 || y > 2039 || mo < 1 || mo > 12 || d < 1 || d > month_days(y, mo) ||
        h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) {
        printf("usage: setdate year, month, day, hour, minute, second  (1904-2039)\n");
        return -1;
    }
    uint32_t days = 0;
    for (int i = 1904; i < y; i++)
        days += is_leap(i) ? 366 : 365;
    for (int i = 1; i < mo; i++)
        days += (uint32_t)month_days(y, i);
    days += (uint32_t)(d - 1);
    if (rtc_set(days * 86400u + (uint32_t)(h * 3600 + mi * 60 + s)) < 0) {
        printf("the clock did not keep the new time\n");
        return -1;
    }
    cmd_date();
    return 0;
}

int cmd_pram(int addr, int n)
{
    if (addr < 0 || addr > 255)
        addr = 0;
    if (n <= 0 || addr + n > 256)
        n = 256 - addr;
    for (int line = addr & ~15; line < addr + n; line += 16) {
        printf("%02x: ", line);
        for (int i = line; i < line + 16; i++) {
            if (i >= addr && i < addr + n)
                printf(" %02x", rtc_pram_read(i));
            else
                printf("   ");
        }
        printf("\n");
    }
    return 0;
}

int cmd_pramw(int addr, int v)
{
    if (addr < 0 || addr > 255 || v < 0 || v > 255) {
        printf("usage: pramw addr (0-255), value (0-255)\n");
        return -1;
    }
    rtc_pram_write(addr, (uint8_t)v);
    return rtc_pram_read(addr);
}

/* ---- シリアル ---- */

static const char *port_name(int port)
{
    return port == SERIAL_MODEM ? "modem port (SCC channel A)" :
           port == SERIAL_PRINTER ? "printer port (SCC channel B)" : "none";
}

int cmd_serial(void)
{
    struct serial_stats st;
    serial_get_stats(&st);
    printf("%s: %u bps 8N1\n", port_name(serial_port()), (unsigned)serial_baud());
    printf("received %u bytes, sent %u bytes\n", (unsigned)st.rx, (unsigned)st.tx);
    printf("errors: buffer full %u, SCC overrun %u, framing %u\n",
           (unsigned)st.rx_overflow, (unsigned)st.rx_overrun, (unsigned)st.framing);
    return (int)serial_baud();
}

/* ポートを変える (速さはそのまま)。0 / 'a' / 'm' = モデムポート, 1 / 'b' / 'p' = プリンターポート */
int cmd_port(int p)
{
    int n;
    if (p == 0 || p == 'a' || p == 'A' || p == 'm' || p == 'M')
        n = SERIAL_MODEM;
    else if (p == 1 || p == 'b' || p == 'B' || p == 'p' || p == 'P')
        n = SERIAL_PRINTER;
    else {
        printf("usage: port 'a'  (modem port)  or  port 'b'  (printer port)\n");
        return -1;
    }
    serial_drain();                     /* 送りかけのものを今のポートで送り終える */
    serial_init(n, serial_baud() ? serial_baud() : 115200);
    printf("serial: %s, %u bps\n", port_name(serial_port()), (unsigned)serial_baud());
    return n;
}

int cmd_baud(int n)
{
    serial_drain();                     /* 送りかけのものを今の速さで送り終える */
    const int p = serial_port() < 0 ? SERIAL_MODEM : serial_port();
    if (serial_init(p, (uint32_t)n) < 0) {
        printf("usage: baud n  (300, 600, ... 57600 (n divides 115200), 115200, 230400)\n");
        return -1;
    }
    printf("serial: %s, %u bps\n", port_name(serial_port()), (unsigned)serial_baud());
    return n;
}

int cmd_serout(int on)
{
    console_serial(on);
    return on;
}

/* ---- フロッピードライブ (調査用) ---- */

static uint32_t to_ms(uint32_t ticks)
{
    return (uint32_t)((uint64_t)ticks * 1000u / TIMER_HZ);
}

int cmd_fd(int drive)
{
    const int switched = floppy_init();
    printf("controller at 0x%08x (ROM says 0x%08x)%s\n", (unsigned)floppy_base(0), (unsigned)floppy_base(1),
           switched ? ", switched to IWM mode" : "");
    floppy_select(drive);
    floppy_delay_us(100);
    printf("drive %d (%s), status byte 0x%02x\n", drive, drive ? "external" : "internal",
           (unsigned)floppy_status());
    for (int reg = 0; reg < 16; reg++)
        printf("  %x  %c  %s\n", reg, floppy_sense(reg) ? 'H' : 'L', floppy_reg_name(reg));
    floppy_deselect();
    return 0;
}

int cmd_fdcmd(int drive, int reg, int us)
{
    floppy_init();
    floppy_select(drive);
    floppy_delay_us(100);
    floppy_command(reg & 15, us > 0 ? (uint32_t)us : 0);
    printf("drive %d: command %x (%s)\n", drive, reg & 15, floppy_cmd_name(reg));
    return 0;
}

int cmd_fdtach(int drive)
{
    floppy_init();
    floppy_select(drive);
    floppy_delay_us(100);
    if (floppy_sense(FLOPPY_REG_DISK_IN))
        printf("no disk (the motor may not turn)\n");
    floppy_command(FLOPPY_CMD_MOTOR_ON, 0);
    floppy_delay_us(1000000);                       /* 回り始めるのを待つ */
    printf("motor: %s\n", floppy_sense(FLOPPY_REG_MOTOR) ? "off" : "on");

    (void)floppy_sense(FLOPPY_REG_TACH);
    int last = floppy_sense_now(), pulses = 0;
    const uint32_t t0 = timer_now();
    while (timer_now() - t0 < TIMER_HZ) {
        const int v = floppy_sense_now();
        if (last && !v)
            pulses++;                               /* H から L に変わった回数 */
        last = v;
    }
    floppy_command(FLOPPY_CMD_MOTOR_OFF, 0);
    floppy_deselect();
    printf("tach: %d pulses/s = %d rpm (60 pulses/rev)\n", pulses, pulses);
    return pulses;
}

/* ステップの時間の記録 (実機で、ステップ中の表示が出るまでの時間を調べるため) */
struct fd_step_stats {
    int steps;          /* 送ったステップの数 */
    int no_busy;        /* 「ステップ中」(レジスター 1 が L) が一度も見えなかった回数 */
    uint32_t busy_max;  /* コマンドから L が見えるまでの最長 (タイマーの刻み) */
    uint32_t done_max;  /* コマンドから H に戻るまでの最長 (タイマーの刻み) */
};

static uint32_t to_us(uint32_t ticks)
{
    return (uint32_t)((uint64_t)ticks * 1000000u / TIMER_HZ);
}

#define FD_STEP_BUSY_US (2000)      /* 「ステップ中」が出るのを待つ時間 */
#define FD_STEP_DONE_MS (30)        /* ステップが終わるのを待つ時間 */
#define FD_STEP_EXTRA_US (12000)    /* 「ステップ中」が見えないとき追加で待つ時間の既定値 (実機の SuperDrive で足りた値。5000 では足りないことがあった) */

/*
 * ヘッドを 1 トラック動かし、ステップが終わるのを待つ。終わらなければ -1。
 * レジスター 1 が L (ステップ中) になるのを最大 2ms 待ち、それから H に戻るのを待つ。
 * L が見えないときは 2ms 待ち、さらに step_us マイクロ秒待ってから終わったとみなす。
 */
static int fd_step(struct fd_step_stats *st, uint32_t step_us)
{
    floppy_command(FLOPPY_CMD_STEP, 0);
    (void)floppy_sense(FLOPPY_REG_STEPPING);
    const uint32_t t0 = timer_now();
    int busy = 0;
    uint32_t t;
    st->steps++;
    for (;;) {
        t = timer_now() - t0;
        if (!floppy_sense_now()) {
            busy = 1;
            break;
        }
        if (t >= (uint32_t)((uint64_t)FD_STEP_BUSY_US * TIMER_HZ / 1000000u))
            break;
    }
    if (!busy) {
        st->no_busy++;
        if (step_us)
            floppy_delay_us(step_us);
        return 0;
    }
    if (t > st->busy_max)
        st->busy_max = t;
    while (!floppy_sense_now()) {                   /* L = まだステップ中 */
        t = timer_now() - t0;
        if (t >= TIMER_HZ / 1000u * FD_STEP_DONE_MS)
            return -1;
    }
    t = timer_now() - t0;
    if (t > st->done_max)
        st->done_max = t;
    return 0;
}

static void fd_print_step_stats(const struct fd_step_stats *st)
{
    printf("  %d steps: busy seen after max %u us, done after max %u us, no busy %d times\n",
           st->steps, (unsigned)to_us(st->busy_max), (unsigned)to_us(st->done_max), st->no_busy);
}

int cmd_fdseek(int drive, int track, int step_us)
{
    if (track < 0 || track > 79 || step_us < 0) {
        printf("usage: fdseek drive,track[,us] (track 0-79)\n");
        return -1;
    }
    if (step_us == 0)
        step_us = FD_STEP_EXTRA_US;
    struct fd_step_stats st = { 0, 0, 0, 0 };
    floppy_init();
    floppy_select(drive);
    floppy_delay_us(100);
    /* トラック 0 まで外へ動く */
    floppy_command(FLOPPY_CMD_DIR_OUT, 0);
    int n = 0;
    while (floppy_sense(FLOPPY_REG_TRACK0)) {       /* H = トラック 0 ではない */
        if (n++ >= 90 || fd_step(&st, (uint32_t)step_us) < 0) {
            /* ステップの実行が遅れているかもしれないので、レジスター A を最大 3 秒見る */
            (void)floppy_sense(FLOPPY_REG_TRACK0);
            const uint32_t t0 = timer_now();
            int l = 0;
            while (to_ms(timer_now() - t0) < 3000) {
                if (!floppy_sense_now()) {
                    l = 1;
                    break;
                }
            }
            if (l)
                printf("track 0 not found (%d steps); track 0 went L %u ms later\n", n,
                       (unsigned)to_ms(timer_now() - t0));
            else
                printf("track 0 not found (%d steps); still H after 3 s\n", n);
            fd_print_step_stats(&st);
            floppy_deselect();
            return -1;
        }
    }
    /* 内へ track 回動く */
    floppy_command(FLOPPY_CMD_DIR_IN, 0);
    for (int i = 0; i < track; i++) {
        if (fd_step(&st, (uint32_t)step_us) < 0) {
            printf("step %d did not finish\n", i + 1);
            fd_print_step_stats(&st);
            floppy_deselect();
            return -1;
        }
    }
    printf("drive %d: track %d (%d steps out to track 0 first)\n", drive, track, n);
    fd_print_step_stats(&st);
    floppy_deselect();
    return track;
}

int cmd_fdwatch(int drive, int reg)
{
    floppy_init();
    floppy_select(drive);
    floppy_delay_us(100);
    int last = floppy_sense(reg & 15), changes = 0;
    const uint32_t t0 = timer_now();
    printf("drive %d reg %x (%s): %c. press a key to stop\n", drive, reg & 15, floppy_reg_name(reg),
           last ? 'H' : 'L');
    console_flush();
    while (keyboard_getc() < 0) {
        const int v = floppy_sense_now();
        if (v != last) {
            changes++;
            printf("%8u ms: %c\n", (unsigned)(to_ms(timer_now() - t0)), v ? 'H' : 'L');
            console_flush();
            last = v;
        }
    }
    floppy_deselect();
    return changes;
}

#define FDEJECT_WAIT_MS (2000)      /* 出るのを待つ時間 (Linux の drivers/block/swim.c の swim_eject の待ち時間に合わせた) */

int cmd_fdeject(int drive, int us)
{
    floppy_init();
    floppy_select(drive);
    floppy_delay_us(100);
    if (floppy_sense(FLOPPY_REG_DISK_IN)) {         /* H = ディスクなし */
        printf("drive %d: no disk\n", drive);
        floppy_deselect();
        return 1;
    }
    floppy_command(FLOPPY_CMD_EJECT, us > 0 ? (uint32_t)us : 0);
    const uint32_t t0 = timer_now();
    int out = 0;
    while (to_ms(timer_now() - t0) < FDEJECT_WAIT_MS) {
        if (floppy_sense(FLOPPY_REG_DISK_IN)) {
            out = 1;
            break;
        }
        floppy_delay_us(1000);
    }
    const unsigned ms = (unsigned)to_ms(timer_now() - t0);
    floppy_deselect();
    if (!out) {
        printf("drive %d: disk still in after %u ms (try a longer pulse: fdeject %d,500000)\n", drive, ms,
               drive);
        return -1;
    }
    printf("drive %d: ejected (%u ms)\n", drive, ms);
    return 0;
}

/* ---- SCSI (読み出しだけ) ---- */

static uint8_t scsi_buf[4096] __attribute__((aligned(16)));

/* 失敗の内容を出して、err をそのまま返す */
static int scsi_report(int id, int err)
{
    printf("SCSI %d: %s", id, scsi_error_name(err));
    if (err == SCSI_ERR_STATUS) {
        const struct scsi_sense_info *s = scsi_sense();
        printf(" (status %02x, sense %x/%02x/%02x)", s->status, s->key, s->asc, s->ascq);
    }
    printf("\n");
    return err;
}

static const char *scsi_type_name(int type)
{
    switch (type) {
    case 0:  return "disk";
    case 1:  return "tape";
    case 3:  return "processor";
    case 5:  return "CD-ROM";
    case 7:  return "optical";
    default: return "other";
    }
}

int cmd_scsi(void)
{
    int found = 0;
    scsi_init();
    for (int id = 0; id < SCSI_IDS; id++) {
        struct scsi_inquiry_info info;
        int err = scsi_inquiry(id, &info);
        if (err == SCSI_ERR_SELECT)
            continue;
        if (err) {
            scsi_report(id, err);
            continue;
        }
        found++;
        printf("%d  %-9s  %-8s %-16s %-4s", id, scsi_type_name(info.type), info.vendor, info.product, info.revision);
        uint32_t blocks, size;
        if (info.type == 0 || info.type == 5 || info.type == 7) {
            err = scsi_capacity(id, &blocks, &size);
            if (err)
                printf("  (%s)", err == SCSI_ERR_STATUS && scsi_sense()->key == 2 ? "no disc" : scsi_error_name(err));
            else
                printf("  %u x %u bytes (%u MB)", (unsigned)blocks, (unsigned)size,
                       (unsigned)((uint64_t)blocks * size >> 20));
        }
        printf("\n");
        console_flush();
    }
    if (!found)
        printf("no SCSI devices\n");
    return found;
}

static uint32_t heap_next;              /* malloc が次に渡すアドレス */

static void heap_start(void)
{
    if (!heap_next)
        heap_next = ((uint32_t)__stack_top + 15) & ~15u;
}

/* addr からその RAM の範囲の終わりまでのバイト数。プログラムやローメモリ、RAM でない所なら 0 */
static uint32_t ram_room(uint32_t addr)
{
    uint32_t base, size;
    if (addr < (uint32_t)__stack_top)
        return 0;
    for (int i = 0; platform_ram_region(i, &base, &size); i++)
        if (addr >= base && addr - base < size)
            return size - (addr - base);
    return 0;
}

/* addr から len バイトが、プログラムやローメモリに重ならず、1 つの RAM の範囲に入っているか */
static int ram_dest_ok(uint32_t addr, uint32_t len)
{
    const uint32_t room = ram_room(addr);
    return room && len <= room;
}

int cmd_scsiread(int id, uint32_t block, uint32_t n, uint32_t addr)
{
    uint32_t blocks, size;
    if (!n)
        n = 1;
    scsi_init();
    int err = scsi_capacity(id, &blocks, &size);
    if (err)
        return scsi_report(id, err);
    if (block >= blocks || n > blocks - block) {
        printf("SCSI %d has blocks 0-%u\n", id, (unsigned)(blocks - 1));
        return SCSI_ERR_ARG;
    }
    if (size > sizeof scsi_buf || (uint64_t)n * size > 0x40000000u) {
        printf("too large\n");
        return SCSI_ERR_ARG;
    }
    const uint32_t len = n * size;
    if (addr) {
        if (!ram_dest_ok(addr, len)) {
            printf("0x%08x + %u bytes is not free RAM (see mem)\n", (unsigned)addr, (unsigned)len);
            return SCSI_ERR_ARG;
        }
        const uint32_t t0 = timer_now();
        err = scsi_read(id, block, n, size, (void *)addr);
        const uint32_t ms = to_ms(timer_now() - t0);
        if (err)
            return scsi_report(id, err);
        printf("%u bytes to 0x%08x in %u ms (%u KB/s)\n", (unsigned)len, (unsigned)addr, (unsigned)ms,
               ms ? (unsigned)((uint64_t)len * 1000u / 1024u / ms) : 0u);
        return (int)len;
    }
    for (uint32_t i = 0; i < n; i++) {
        err = scsi_read(id, block + i, 1, size, scsi_buf);
        if (err)
            return scsi_report(id, err);
        printf("block %u\n", (unsigned)(block + i));
        for (uint32_t off = 0; off < size; off += 16) {
            printf("%03x ", (unsigned)off);
            for (int j = 0; j < 16; j++)
                printf(" %02x", scsi_buf[off + j]);
            printf("  ");
            for (int j = 0; j < 16; j++) {
                const uint8_t c = scsi_buf[off + j];
                printf("%c", c >= 0x20 && c < 0x7F ? c : '.');
            }
            printf("\n");
        }
        console_flush();
    }
    return (int)len;
}

/* Apple のパーティションマップ (Inside Macintosh の Partition Map)。ブロックは 512 バイト */
struct apple_partition {
    uint16_t sig;               /* 'PM' */
    uint16_t pad;
    uint32_t map_blocks;        /* マップの項目の数 */
    uint32_t start, count;      /* 最初のブロックと、ブロックの数 */
    char name[32], type[32];    /* 名前と種類 (32 文字に足りなければ 0 で終わる) */
};
#define APPLE_PM_SIG (0x504D)

int cmd_scsipart(int id)
{
    uint32_t blocks, size;
    scsi_init();
    int err = scsi_capacity(id, &blocks, &size);
    if (err)
        return scsi_report(id, err);
    if (size > sizeof scsi_buf) {
        printf("too large\n");
        return SCSI_ERR_ARG;
    }
    uint32_t total = 1;
    for (uint32_t i = 1; i <= total && i < blocks; i++) {
        /* CD-ROM などでブロックが 512 バイトより大きくても、マップは 512 バイトごとに並ぶ */
        const uint32_t pos = i * 512;
        err = scsi_read(id, pos / size, 1, size, scsi_buf);
        if (err)
            return scsi_report(id, err);
        const struct apple_partition *const e = (const struct apple_partition *)(scsi_buf + pos % size);
        if (e->sig != APPLE_PM_SIG) {
            if (i == 1) {
                printf("SCSI %d: no Apple partition map\n", id);
                return 0;
            }
            printf("entry %u is broken\n", (unsigned)i);
            return (int)(i - 1);
        }
        if (i == 1) {
            total = e->map_blocks < 64 ? e->map_blocks : 64;
            printf("    start      blocks     KB         type                  name\n");
        }
        char name[33], type[33];
        for (int j = 0; j < 32; j++) {
            name[j] = e->name[j];
            type[j] = e->type[j];
        }
        name[32] = type[32] = 0;
        printf("%2u  %-10u %-10u %-10u %-21s %s\n", (unsigned)i, (unsigned)e->start, (unsigned)e->count,
               (unsigned)(e->count / 2), type, name);
    }
    return (int)total;
}

/* ---- FAT のファイル (読み出しだけ。FatFs を使う) ---- */

static FATFS fat_fs;
static FIL fat_file;
static DIR fat_dir;
static FILINFO fat_info;
static int fat_mounted;
static volatile int fat_busy;   /* 途中で割り込みボタンや例外でプロンプトに戻ると、1 のまま残る */

static const char *fat_error_name(FRESULT r)
{
    switch (r) {
    case FR_DISK_ERR:       return "disk read error";
    case FR_NOT_READY:      return "disk not ready";
    case FR_NO_FILE:        return "file not found";
    case FR_NO_PATH:        return "folder not found";
    case FR_INVALID_NAME:   return "bad name";
    case FR_DENIED:         return "not a file";
    case FR_NO_FILESYSTEM:  return "no FAT volume";
    default:                return "FAT error";
    }
}

/* 失敗の内容を出して、負の数にして返す */
static int fat_report(FRESULT r)
{
    fat_busy = 0;
    if ((r == FR_DISK_ERR || r == FR_NOT_READY) && disk_error() != SCSI_OK)
        scsi_report(disk_scsi_id(), disk_error());
    else
        printf("%s (%d)\n", fat_error_name(r), r);
    return -(int)r;
}

/* ファイルのコマンドの始め。前のコマンドが途中で終わっていたら、読みかけの内容を捨てるためにマウントし直す */
static int fat_begin(void)
{
    if (!fat_mounted) {
        printf("no disk (use mount id)\n");
        return -(int)FR_NOT_ENABLED;
    }
    if (fat_busy) {
        const FRESULT r = f_mount(&fat_fs, "0:", 1);
        if (r)
            return fat_report(r);
    }
    fat_busy = 1;
    return 0;
}

int cmd_mount(int id)
{
    if (id < 0 || id >= SCSI_IDS) {
        printf("SCSI ID is 0-%d\n", SCSI_IDS - 1);
        return SCSI_ERR_ARG;
    }
    fat_mounted = 0;
    disk_set_scsi(id);
    const FRESULT r = f_mount(&fat_fs, "0:", 1);
    if (r)
        return fat_report(r);
    char label[34];
    if (f_getlabel("0:", label, 0))
        label[0] = 0;
    fat_mounted = 1;
    fat_busy = 0;
    printf("SCSI %d: %s, %u MB", id, fat_fs.fs_type == FS_FAT32 ? "FAT32" : fat_fs.fs_type == FS_FAT16 ? "FAT16" : "FAT12",
           (unsigned)((uint64_t)(fat_fs.n_fatent - 2) * fat_fs.csize / 2048));
    if (label[0])
        printf(", \"%s\"", label);
    printf("\n");
    return 0;
}

/* 名前を出す。端末にない文字は ? にする */
static void fat_print_name(const char *s)
{
    for (; *s; s++)
        printf("%c", *s >= 0x20 && *s < 0x7F ? *s : '?');
}

int cmd_ls(const char *path)
{
    int n = 0;
    int err = fat_begin();
    if (err)
        return err;
    FRESULT r = f_opendir(&fat_dir, path ? path : "/");
    if (r)
        return fat_report(r);
    while ((r = f_readdir(&fat_dir, &fat_info)) == FR_OK && fat_info.fname[0]) {
        const unsigned d = fat_info.fdate, t = fat_info.ftime;
        printf("%04u-%02u-%02u %02u:%02u ", (d >> 9) + 1980, (d >> 5) & 15, d & 31, t >> 11, (t >> 5) & 63);
        if (fat_info.fattrib & AM_DIR)
            printf("%10s  ", "<DIR>");
        else
            printf("%10u  ", (unsigned)fat_info.fsize);
        fat_print_name(fat_info.fname);
        printf("\n");
        console_flush();
        n++;
    }
    if (r)
        return fat_report(r);
    fat_busy = 0;
    return n;
}

int cmd_cat(const char *path)
{
    UINT n;
    int total = 0, last = 0;
    if (!path) {
        printf("cat \"file\"\n");
        return -(int)FR_INVALID_NAME;
    }
    int err = fat_begin();
    if (err)
        return err;
    FRESULT r = f_open(&fat_file, path, FA_READ);
    while (r == FR_OK && (r = f_read(&fat_file, scsi_buf, 512, &n)) == FR_OK && n) {
        for (UINT i = 0; i < n; i++) {
            /* 改行は CR LF、LF、CR のどれでもよい。ESC などの制御文字は端末に渡さない */
            const int c = scsi_buf[i];
            if (c == '\r' || (c == '\n' && last != '\r'))
                printf("\n");
            else if (c != '\n')
                printf("%c", c == '\t' || (c >= 0x20 && c < 0x7F) ? c : '.');
            last = c;
        }
        total += (int)n;
        console_flush();
        if (keyboard_getc() >= 0) {
            printf("\nstopped\n");
            break;
        }
    }
    if (r)
        return fat_report(r);
    if (last != '\n' && last != '\r')
        printf("\n");
    fat_busy = 0;
    return total;
}

int cmd_load(const char *path, uint32_t addr)
{
    UINT n;
    if (!path) {
        printf("load \"file\", addr\n");
        return -(int)FR_INVALID_NAME;
    }
    pcm_stop();                         /* 鳴らしている音を書き換えないように */
    int err = fat_begin();
    if (err)
        return err;
    FRESULT r = f_open(&fat_file, path, FA_READ);
    if (r)
        return fat_report(r);
    const uint32_t len = f_size(&fat_file);
    if (!ram_dest_ok(addr, len)) {
        printf("0x%08x + %u bytes is not free RAM (see mem)\n", (unsigned)addr, (unsigned)len);
        fat_busy = 0;
        return SCSI_ERR_ARG;
    }
    const uint32_t t0 = timer_now();
    r = f_read(&fat_file, (void *)addr, len, &n);
    const uint32_t ms = to_ms(timer_now() - t0);
    if (r)
        return fat_report(r);
    fat_busy = 0;
    if (n != len)
        printf("file is shorter than its size\n");
    printf("%u bytes to 0x%08x in %u ms (%u KB/s)\n", n, (unsigned)addr, (unsigned)ms,
           ms ? (unsigned)((uint64_t)n * 1000u / 1024u / ms) : 0u);
    return (int)n;
}

/* ---- 録音した音 ---- */

/* 空いている RAM の範囲のうち、いちばん大きいものの先頭 */
static uint32_t ram_largest(void)
{
    uint32_t base, size, best = 0, best_size = 0;
    heap_start();
    for (int i = 0; platform_ram_region(i, &base, &size); i++) {
        if (heap_next > base && heap_next - base < size) {      /* プログラムと malloc で取った所を除く */
            size -= heap_next - base;
            base = heap_next;
        }
        if (size > best_size) {
            best = base;
            best_size = size;
        }
    }
    return best;
}

/* addr から size バイトの WAV を、終わるかキーが押されるまで鳴らす */
static int wav_play(uint32_t addr, uint32_t size)
{
    struct pcm w;
    const int err = wav_parse((const uint8_t *)addr, size, &w);
    if (err) {
        printf(err == WAV_ERR_UNSUPPORTED ? "unsupported WAV (PCM 8/16/24 bit, 1-2 channels only)\n"
                                          : "not a WAV file\n");
        return err;
    }
    const uint32_t tenths = (uint32_t)((uint64_t)w.frames * 10u / w.rate);
    printf("%u Hz, %d bit, %s, %u.%u s. +/- = volume, other key = stop\n", (unsigned)w.rate, w.bits,
           w.channels == 2 ? "stereo" : "mono", (unsigned)(tenths / 10), (unsigned)(tenths % 10));
    console_flush();
    pcm_play(&w);
    int stopped = 0;
    while (pcm_playing() && !stopped) {
        const int c = keyboard_getc();
        if (c == '+' || c == '=' || c == '-') {
            pcm_set_volume(pcm_volume() + (c == '-' ? -1 : 1));
            printf("volume %d\n", pcm_volume());
            console_flush();
        } else if (c >= 0) {
            stopped = 1;
        }
    }
    pcm_stop();
    printf("%sunderruns %u, refill max %u us\n", stopped ? "stopped. " : "", (unsigned)pcm_underruns(),
           (unsigned)pcm_max_us());
    return 0;
}

int cmd_vol(int volume)
{
    if (volume)                         /* 引数を省略すると 0 になる */
        pcm_set_volume(volume);
    printf("volume %d (1-%d)\n", pcm_volume(), PCM_VOLUME_MAX);
    return pcm_volume();
}

int cmd_wav(const char *path, uint32_t addr)
{
    if (!path) {
        printf("wav \"file\"[, addr]\n");
        return -(int)FR_INVALID_NAME;
    }
    if (!addr)
        addr = ram_largest();
    const int n = cmd_load(path, addr);
    return n < 0 ? n : wav_play(addr, (uint32_t)n);
}

int cmd_wavmem(uint32_t addr)
{
    const uint32_t room = ram_room(addr);
    if (!room) {
        printf("0x%08x is not free RAM (see mem)\n", (unsigned)addr);
        return WAV_ERR_FORMAT;
    }
    return wav_play(addr, room);
}

/* ---- ADB (調査用) ---- */

/* 初めから決まっているアドレスの、機器の種類の名前 */
static const char *adb_kind(int addr)
{
    switch (addr) {
    case ADB_ADDR_KEYBOARD: return "keyboard";
    case ADB_ADDR_MOUSE:    return "mouse";
    case ADB_ADDR_TABLET:   return "tablet";
    default:                return "other";
    }
}

static void adb_print_bytes(const uint8_t *p, int n)
{
    for (int i = 0; i < n; i++)
        printf(" %02x", p[i]);
}

int cmd_adb(void)
{
    adb_start();
    int found = 0;
    printf("addr  kind      R3     handler  R0 count  last R0\n");
    for (int a = 1; a < ADB_ADDRS; a++) {
        const struct adb_device *d = adb_device(a);
        if (!d->present && !d->r0_count)
            continue;
        found += d->present;
        printf("%3d   %-8s  ", a, adb_kind(a));
        if (d->present)
            printf("%02x %02x  $%02x    ", d->r3[0], d->r3[1], d->handler);
        else
            printf("(none)            ");
        printf("%8u ", (unsigned)d->r0_count);
        adb_print_bytes(d->r0, d->r0_len);
        printf("\n");
    }
    struct adb_stats st;
    adb_get_stats(&st);
    printf("polling address %d. commands %u, no reply %u, service requests %u,\n",
           adb_poll_addr(), (unsigned)st.commands, (unsigned)st.no_reply, (unsigned)st.srq);
    printf("autopoll data %u, restarts %u\n", (unsigned)st.autopoll, (unsigned)st.restarts);
    return found;
}

int cmd_adbscan(void)
{
    adb_start();
    const int n = adb_scan();
    cmd_adb();
    return n;
}

/* adb_command の結果を出す */
static int adb_print_result(int r, const uint8_t *in)
{
    if (r == ADB_NO_REPLY)
        printf("no reply\n");
    else if (r == ADB_TIMEOUT)
        printf("timeout\n");
    else {
        printf("%d bytes:", r);
        adb_print_bytes(in, r);
        printf("\n");
    }
    return r;
}

int cmd_adbtalk(int addr, int reg)
{
    adb_start();
    uint8_t in[ADB_REG_MAX];
    return adb_print_result(adb_command(ADB_TALK(addr & 15, reg), 0, 0, in), in);
}

int cmd_adblisten(int addr, int reg, int n, int b0, int b1, int b2, int b3, int b4, int b5, int b6)
{
    adb_start();
    const uint8_t out[7] = { (uint8_t)b0, (uint8_t)b1, (uint8_t)b2, (uint8_t)b3, (uint8_t)b4, (uint8_t)b5,
                             (uint8_t)b6 };
    if (n < 0 || n > 7) {
        printf("usage: adblisten addr, reg, n, byte, ...  (n = 0-7)\n");
        return -1;
    }
    const int r = adb_command(ADB_LISTEN(addr & 15, reg), out, n, 0);
    if (r == ADB_TIMEOUT)
        printf("timeout\n");
    return r;
}

int cmd_adbwatch(int addr)
{
    adb_start();
    const struct adb_device *d = adb_device(addr & 15);
    uint32_t last = d->r0_count, n = 0;
    const uint32_t t0 = timer_now();
    printf("address %d (%s): R0 as it arrives. press a key to stop\n", addr & 15, adb_kind(addr & 15));
    console_flush();
    while (keyboard_getc() < 0) {
        if (d->r0_count != last) {
            last = d->r0_count;
            n++;
            printf("%8u ms:", (unsigned)to_ms(timer_now() - t0));
            adb_print_bytes(d->r0, d->r0_len);
            printf("\n");
            console_flush();
        }
    }
    return (int)n;
}

/* ---- キーボード ---- */

static const char *const layout_names[] = { [KEYBOARD_LAYOUT_US] = "US (ANSI)", [KEYBOARD_LAYOUT_JIS] = "JIS" };

int cmd_kbd(int layout)
{
    if (layout && keyboard_set_layout(layout)) {    /* 引数を省略すると 0 になる */
        printf("kbd [1-2]   1 = US (ANSI), 2 = JIS\n");
        return -1;
    }
    printf("keyboard layout %d: %s\n", keyboard_layout(), layout_names[keyboard_layout()]);
    return keyboard_layout();
}

int cmd_kbdtest(void)
{
    struct keyboard_event e;
    int n = 0;
    printf("press keys to see their codes. Esc = stop\n");
    console_flush();
    do {
        while (!keyboard_get_event(&e))
            ;
        printf("%02x %s", e.code, e.up ? "up" : "down");
        if (e.c >= 0) {
            const int ch = e.c & 0xFF;
            if (e.c >= 0x100 && !(e.c & KEYBOARD_KP))
                printf("  special key");
            else if (ch > 0x20 && ch < 0x7F)
                printf("  '%c'%s", ch, e.c & KEYBOARD_KP ? " (keypad)" : "");
            else
                printf("  0x%02x%s", ch, e.c & KEYBOARD_KP ? " (keypad)" : "");
        }
        printf("\n");
        console_flush();
        n += !e.up;
    } while (e.c != 0x1B);
    return n;
}

int cmd_mouse(void)
{
    mouse_init();
    if (!mouse_present())
        printf("no mouse answered at address %d (watching anyway)\n", ADB_ADDR_MOUSE);
    printf("move the mouse and press its button. press a key to stop\n");
    struct mouse_state m;
    mouse_get(&m);
    const int32_t x0 = m.x, y0 = m.y;
    uint32_t last = m.reports - 1;      /* 最初の 1 回は必ず出す */
    while (keyboard_getc() < 0) {
        mouse_get(&m);
        if (m.reports != last) {
            last = m.reports;
            printf("\rx %6d  y %6d  button %c%c  reports %u\033[K", (int)(m.x - x0), (int)(m.y - y0),
                   m.buttons & MOUSE_BUTTON_1 ? '1' : '-', m.buttons & MOUSE_BUTTON_2 ? '2' : '-',
                   (unsigned)m.reports);
            console_flush();
        }
    }
    printf("\n");
    return (int)m.reports;
}

/* ---- 画面の速さ ---- */

/* 画面全体の読み出し・書き込み・上へずらす時間と、文字を流す速さを測る */
int cmd_scrbench(int lines)
{
    if (lines <= 0)
        lines = 200;
    console_flush();
    uint32_t t0 = timer_now();
    volatile uint32_t sum = video_read_rows(0, VIDEO_H);
    uint32_t t_read = timer_now() - t0;
    (void)sum;
    t0 = timer_now();
    video_move_rows(0, 8, VIDEO_H - 8);
    uint32_t t_move = timer_now() - t0;
    t0 = timer_now();
    video_fill(0, VIDEO_H, 0);
    uint32_t t_fill = timer_now() - t0;
    console_redraw();

    t0 = timer_now();
    for (int i = 0; i < lines; i++)
        printf("scroll %4d     0123456789 abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ\n", i);  /* 80 文字 */
    console_flush();
    uint32_t t_scroll = timer_now() - t0;

    printf("screen read  (%d rows)   %6u us\n", VIDEO_H, (unsigned)to_us(t_read));
    printf("screen write (%d rows)   %6u us\n", VIDEO_H, (unsigned)to_us(t_fill));
    printf("screen move  (%d rows)   %6u us\n", VIDEO_H - 8, (unsigned)to_us(t_move));
    printf("print %d lines          %6u us (%u lines/s)\n", lines, (unsigned)to_us(t_scroll),
           (unsigned)((uint64_t)lines * TIMER_HZ / (t_scroll ? t_scroll : 1)));
    return 0;
}

/* ---- メモリの表示と書き換え ---- */

static uint32_t d_next = (uint32_t)0x80000;
static int d_width = 2;

int cmd_d(uint32_t addr, int n, int width)
{
    if (addr)
        d_next = addr;
    if (width == 1 || width == 2 || width == 4)
        d_width = width;
    if (n <= 0)
        n = 128 / d_width;
    const uint32_t start = d_next;
    uint32_t end = start + (uint32_t)n * (uint32_t)d_width;
    /* 行は 16 バイトごと。start が幅の倍数でないときは、行の先頭もその分ずらして、start の値が表示の列に合うようにする */
    const uint32_t off = start & (uint32_t)(d_width - 1);
    for (uint32_t line = ((start - off) & ~15u) + off; line < end; line += 16) {
        printf("%08x:  ", (unsigned)line);
        char ascii[17];
        for (int i = 0; i < 16; i += d_width) {
            const uint32_t a = line + (uint32_t)i;
            const int show = a >= start && a < end;
            uint32_t v = 0;
            if (show) {
                if (d_width == 1) v = *(volatile uint8_t *)a;
                else if (d_width == 2) v = *(volatile uint16_t *)a;
                else v = *(volatile uint32_t *)a;
            }
            for (int k = 0; k < d_width; k++) {
                const int b = (int)(v >> (8 * (d_width - 1 - k))) & 0xFF;
                ascii[i + k] = show ? (b >= 0x20 && b <= 0x7E ? (char)b : '.') : ' ';
            }
            if (show)
                printf("%0*x ", d_width * 2, (unsigned)v);
            else
                printf("%*s ", d_width * 2, "");
        }
        ascii[16] = 0;
        printf(" *%s*\n", ascii);
    }
    d_next = end;
    return 0;
}

static int parse_hex(const char *s, uint32_t *v)
{
    uint32_t x = 0;
    int n = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        s += 2;
    for (; *s; s++, n++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        else return 0;
        x = x << 4 | (uint32_t)d;
    }
    *v = x;
    return n > 0;
}

int cmd_m(uint32_t addr, int width)
{
    if (width != 1 && width != 2 && width != 4)
        width = 2;
    for (;;) {
        uint32_t v;
        if (width == 1) v = *(volatile uint8_t *)addr;
        else if (width == 2) v = *(volatile uint16_t *)addr;
        else v = *(volatile uint32_t *)addr;
        char prompt[32], buf[16];
        sprintf(prompt, "%08x:  %0*x-", (unsigned)addr, width * 2, (unsigned)v);
        if (shell_readline(prompt, buf, 10, 0) < 0 || buf[0] == '.')
            break;
        if (buf[0]) {
            if (!parse_hex(buf, &v)) {
                printf("not a hex number\n");
                continue;
            }
            if (width == 1) *(volatile uint8_t *)addr = (uint8_t)v;
            else if (width == 2) *(volatile uint16_t *)addr = (uint16_t)v;
            else *(volatile uint32_t *)addr = v;
        }
        addr += (uint32_t)width;
    }
    return 0;
}

/* ---- メモリ ---- */


void *malloc(uint32_t n)
{
    heap_start();
    const uint32_t p = heap_next;
    uint32_t base, size;
    if (!platform_ram_region(0, &base, &size))
        return 0;
    const uint32_t limit = base + size - 0x10000;   /* プログラムのある範囲だけを使う。終わりの近くは使わない */
    n = (n + 15) & ~15u;
    if (p + n > limit || p + n < p)
        return 0;
    heap_next = p + n;
    return (void *)p;
}

void free(void *p)
{
    (void)p;                            /* 確保したメモリは返さない (malloc は取り出すだけ) */
}

int cmd_mem(void)
{
    heap_start();
    uint32_t base, size;
    for (int i = 0; platform_ram_region(i, &base, &size); i++)
        printf("RAM          0x%08x - 0x%08x (%u KB)\n", (unsigned)base, (unsigned)(base + size),
               (unsigned)(size >> 10));
    printf("program      0x%08x - 0x%08x\n", (unsigned)_start, (unsigned)__bss_end);
    printf("stack top    0x%08x\n", (unsigned)__stack_top);
    printf("heap next    0x%08x\n", (unsigned)heap_next);
    printf("symbols      %d\n", symtab_count);
    return 0;
}
