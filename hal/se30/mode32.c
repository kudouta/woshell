/**
 * @file mode32.c
 * @brief 32 ビットのアドレスに切り替えて、画面と RAM を調べる (platform_mode32_test, platform.h。調査用)
 *
 * 切り替えのしくみは addr32.c にある。woshell はふつう、起動のときから 32 ビットのまま動いているので、そのときは切り替えずに
 * 今のモードで調べる。24 ビットのまま動いているときは、切り替えて調べ、24 ビットに戻す。
 *
 * どのテストも enter で切り替え、leave で元に戻してから表示する。端末は今のモードの ScrnBase に描くので、
 * 切り替えている間は printf を使わない。例外が起きたときや割り込みボタンが押されたときは、trap_set_cleanup で
 * 登録した on_exception が元に戻す。
 *
 * RAM の調べ方と、画面の下に描く進み具合の帯は ramscan.c と同じ。
 */
#include "addr32.h"
#include "platform.h"
#include "cpu.h"
#include "fmt.h"
#include "irq.h"
#include "mac.h"
#include "ramscan.h"
#include "timer.h"
#include "trap.h"
#include "via.h"

#define MB             (RAMSCAN_BLOCK)
#define KNOWN_END      (16u * MB)       /* 24 ビットのまま動いていて PA7-6 が 01 のとき、これより上は 0-16MB のミラー (実機) */

#define ROW_WORDS      (VIDEO_W / 32)

#define PAT1           (0x5A5AA5A5u)
#define PAT2           (0xA5A55A5Au)

static struct addr32_state st;
static uint32_t old_cacr;
static uint16_t old_sr;

static uint32_t screen;                 /* 画面の先頭の物理アドレス */
static int inverted;                    /* 画面を反転している */

/* ---- 画面 ---- */

static volatile uint32_t *screen_row(int y)
{
    return (volatile uint32_t *)(screen + (uint32_t)y * ScreenRow);
}

/* 画面の白黒を反転し、読み戻した値が違った語の数を返す */
static uint32_t invert_screen(void)
{
    uint32_t bad = 0;
    for (int y = 0; y < VIDEO_H; y++) {
        volatile uint32_t *p = screen_row(y);
        for (int w = 0; w < ROW_WORDS; w++) {
            const uint32_t v = ~p[w];
            p[w] = v;
            if (p[w] != v)
                bad++;
        }
    }
    inverted = !inverted;
    return bad;
}

/* ---- 切り替え ---- */

/* 元に戻す (割り込みはマスクしたまま) */
static void go_back(void)
{
    addr32_leave(&st);
    cpu_cache_restore(old_cacr);
}

static void on_exception(void)
{
    go_back();
    screen = ScrnBase;                  /* ここからは元のモードのアドレスで描く */
    if (inverted)
        invert_screen();
    ramscan_bar_close(screen);
}

static void enter(void)
{
    old_sr = irq_disable();
    old_cacr = cpu_data_cache_off();
    st.old_mode = ADDR32_IS_ON;
    st.banks_changed = 0;
    trap_set_cleanup(on_exception);
    addr32_enter(&st);
}

static void leave(void)
{
    trap_set_cleanup(0);
    go_back();
    irq_restore(old_sr);
}

static int test_screen(void)
{
    enter();
    uint32_t bad = invert_screen();
    const uint32_t t0 = timer_now();
    while (timer_now() - t0 < TIMER_HZ)
        ;
    bad += invert_screen();
    const uint32_t tc_mode = ADDR32_IS_ON;
    leave();
    printf("32-bit mode was %s. screen at %08x: %s (%u bad words)\n", tc_mode ? "on" : "NOT on",
           (unsigned)screen, bad ? "FAILED" : "OK", (unsigned)bad);

    const uint32_t raw = ScrnBase;
    if (raw != screen) {                /* ScrnBase の値のままでも、同じ画面が見えるか */
        printf("checking ScrnBase %08x as is (a bus error here means it is not usable)...\n", (unsigned)raw);
        enter();
        volatile uint32_t *p = (volatile uint32_t *)screen;
        volatile uint32_t *r = (volatile uint32_t *)raw;
        const uint32_t save = *p;
        *p = PAT1;
        const uint32_t v1 = *r;
        *p = PAT2;
        const uint32_t v2 = *r;
        *p = save;
        leave();
        printf("ScrnBase %08x %s in 32-bit mode\n", (unsigned)raw,
               v1 == PAT1 && v2 == PAT2 ? "shows the same screen" : "does NOT show the screen");
    }
    return bad || !tc_mode ? -1 : 0;
}

/* ---- RAM ---- */

static int test_ram(uint32_t start, uint32_t end, int split)
{
    if (end == 0)
        end = split ? RAMSCAN_BANKS_END : KNOWN_END;
    if (end > RAMSCAN_BANKS_END)
        end = RAMSCAN_BANKS_END;
    const uint32_t b0 = start / MB, b1 = (end + MB - 1) / MB;
    const uint32_t found = MemTop / MB, used = b0 < found ? b0 : found;     /* 調べ始めより下で、RAM のある分 */
    if (b0 >= b1) {
        printf("nothing to test\n");
        return -1;
    }
    if (!ramscan_ready())
        return -1;
    printf("testing physical %08x-%08x in 32-bit mode%s...\n", (unsigned)(b0 * MB), (unsigned)(b1 * MB - 1),
           split ? ", bank B at 04000000" : "");

    enter();
    ramscan_bar_open(screen);
    uint8_t ora = via_r(via_2, VIA_ORA);
    if (split) {
        addr32_split_banks(&st);
        ora = via_r(via_2, VIA_ORA);
    }
    ramscan_run(b0, b1, used, 0);
    ramscan_bar_close(screen);
    leave();

    const uint32_t total = ramscan_print(b0, b1);
    printf("%u MB of RAM (mirrors not counted), VIA2 PA7-6 = %u%u during the test\n", (unsigned)total,
           (unsigned)(ora >> 7), (unsigned)(ora >> 6) & 1);
    return 0;
}

/* ---- 入り口 ---- */

int platform_mode32_test(int test, uint32_t start, uint32_t end)
{
    const int mapped = cpu_translate(ScrnBase, &screen);
    if (test == PLATFORM_MODE32_INFO) {
        const uint8_t ora = via_r(via_2, VIA_ORA), ddra = via_r(via_2, VIA_DDRA);
        static const uint8_t split_mb[4] = { 1, 4, 16, 64 };
        printf("mode now: %s-bit, ROM switch routine at %08x\n", ADDR32_IS_ON ? "32" : "24", (unsigned)ADDR32_ROUTINE);
        printf("screen: ScrnBase %08x -> physical %08x%s\n", (unsigned)ScrnBase, (unsigned)screen,
               mapped ? "" : " (not mapped)");
        printf("VIA2 port A %02x (direction %02x): PA7-6 = %u%u, bank B starts at %u MB\n", ora, ddra,
               ora >> 7, (ora >> 6) & 1u, split_mb[ora >> 6]);
        return 0;
    }
    if (!addr32_available()) {
        printf("no switch routine in this ROM (%08x)\n", (unsigned)ADDR32_ROUTINE);
        return -1;
    }
    if (!mapped || (screen >> 28) != 0xF) {     /* 画面はスロットの空間 ($F1000000-$FFFFFFFF) にあるはず */
        printf("unexpected screen address %08x\n", (unsigned)screen);
        return -1;
    }
    switch (test) {
    case PLATFORM_MODE32_SCREEN: return test_screen();
    case PLATFORM_MODE32_RAM:    return test_ram(start, end, 0);
    case PLATFORM_MODE32_BANKS:  return test_ram(start, end, 1);
    default:
        printf("usage: mode32 0-3\n");
        return -1;
    }
}
