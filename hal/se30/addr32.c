/**
 * @file addr32.c
 * @brief 32 ビットのアドレスへの切り替えと、使える RAM の範囲 (addr32.h, platform.h)
 *
 * ROM は、24 ビット用と 32 ビット用の 2 つの MMU の設定を持っている。切り替えるルーチンのアドレスはローメモリ変数
 * $DBC に、今のモード (0 = 24 ビット) は $CB2 に入っている。ルーチンは d0 = 1 で 32 ビット、0 で 24 ビットにし、
 * d1 と a0 を壊す。32 ビットでは、RAM、ROM、I/O、スロットのどれも、論理アドレス = 物理アドレスになる
 * (ROM の動きを調べた結果。HARDWARE.ja.md の「24 ビットと 32 ビットのモード」)。
 *
 * バンクの境目: RAM のバンク B が見え始めるアドレスは、VIA2 のポート A のビット 7-6 (RAMSIZ) で決まる
 * (00 = 1MB, 01 = 4MB, 10 = 16MB, 11 = 64MB)。11 にすると、A が $00000000 から、B が $04000000 からになる。
 * このとき、それまで B が見えていたアドレスの中身は変わるので、プログラムとスタックはバンク A になければならない
 * (stage2.ld の配置では 1MB より下なので、A がどの大きさでも収まる)。
 *
 * woshell は、起動のときに切り替えたら (addr32_start)、ずっと 32 ビットのまま動く。ROM のドライバーは、
 * ブートブロックがプログラムを読み込んだ後は使わない。SE30_ADDR24 を定義してビルドすると、24 ビットのまま動く。
 */
#include "addr32.h"
#include "platform.h"
#include "cpu.h"
#include "mac.h"
#include "ramscan.h"
#include "trap.h"
#include "via.h"

#define RAMSIZ      (0xC0u)             /* VIA2 のポート A のビット 7-6 */
#define WINDOW24    (0x800000u)         /* 24 ビットのモードで見える RAM (8MB) */
#define MAX_REGIONS (4)

static struct addr32_state boot_state;
static uint32_t boot_cacr;
static int started;                     /* addr32_start で切り替えた */
static struct { uint32_t base, size; } region[MAX_REGIONS];
static int regions;

/* ---- 切り替え ---- */

int addr32_available(void)
{
    /* ルーチンが ROM ($40800000 から 1MB) の中になければ、呼ばない */
    return (ADDR32_ROUTINE & 0xFFF00001u) == 0x40800000u;
}

static void swap_mode(uint32_t mode)
{
    register uint32_t d0 __asm__("d0") = mode;
    register uint32_t a0 __asm__("a0") = ADDR32_ROUTINE;
    __asm__ volatile("jsr (%1)" : "+d"(d0), "+a"(a0) :: "d1", "cc", "memory");
}

void addr32_enter(struct addr32_state *st)
{
    st->old_mode = ADDR32_IS_ON;
    st->banks_changed = 0;
    swap_mode(1);
}

void addr32_split_banks(struct addr32_state *st)
{
    st->old_ddra = via_r(via_2, VIA_DDRA);
    st->old_ora = via_r(via_2, VIA_ORA);
    st->banks_changed = 1;
    via_w(via_2, VIA_ORA, st->old_ora | RAMSIZ);
    via_w(via_2, VIA_DDRA, st->old_ddra | RAMSIZ);
}

void addr32_leave(struct addr32_state *st)
{
    if (st->banks_changed) {
        via_w(via_2, VIA_ORA, st->old_ora);
        via_w(via_2, VIA_DDRA, st->old_ddra);
        st->banks_changed = 0;
    }
    swap_mode(st->old_mode);
}

/* ---- 起動のとき ---- */

#ifndef SE30_ADDR24
/* 切り替えた後も、ScrnBase のアドレスで同じ画面 (物理アドレス screen) が見えるか */
static int screen_ok(uint32_t screen)
{
    volatile uint32_t *p = (volatile uint32_t *)screen, *r = (volatile uint32_t *)ScrnBase;
    const uint32_t save = *p;
    *p = 0x5A5AA5A5u;
    const uint32_t v1 = *r;
    *p = 0xA5A55A5Au;
    const uint32_t v2 = *r;
    *p = save;
    return v1 == 0x5A5AA5A5u && v2 == 0xA5A55A5Au;
}
#endif

static void go_back(void)
{
    addr32_leave(&boot_state);
    cpu_cache_restore(boot_cacr);
}

void addr32_start(void)
{
    /* 24 ビットのままのときの範囲 */
    region[0].base = 0;
    region[0].size = MemTop < WINDOW24 ? MemTop : WINDOW24;
    regions = 1;

#ifndef SE30_ADDR24
    uint32_t screen;
    if (!addr32_available() || !cpu_translate(ScrnBase, &screen) || (screen >> 28) != 0xF || !ramscan_fits())
        return;

    struct trap_info ti;
    if (trap_catch(&ti) != 0)           /* 途中で例外が起きた: go_back が呼ばれて、24 ビットに戻っている */
        return;
    boot_cacr = cpu_data_cache_off();
    trap_set_cleanup(go_back);
    addr32_enter(&boot_state);
    int ok = ADDR32_IS_ON && screen_ok(screen);
    if (ok) {
        const uint32_t blocks = RAMSCAN_BANKS_END / RAMSCAN_BLOCK;
        addr32_split_banks(&boot_state);
        ramscan_run(0, blocks, 0, 0);
        ok = ramscan_is_ram(0);
        if (ok) {
            regions = 0;
            for (uint32_t b = 0; b < blocks; b++) {
                if (!ramscan_is_ram(b))
                    continue;
                if (b > 0 && ramscan_is_ram(b - 1)) {
                    region[regions - 1].size += RAMSCAN_BLOCK;
                } else {
                    if (regions == MAX_REGIONS)
                        break;
                    region[regions].base = b * RAMSCAN_BLOCK;
                    region[regions++].size = RAMSCAN_BLOCK;
                }
            }
        }
    }
    trap_set_cleanup(0);
    trap_release();
    if (ok) {
        cpu_cache_restore(boot_cacr);
        started = 1;
    } else {
        go_back();
    }
#endif
}

void addr32_stop(void)
{
    if (!started)
        return;
    started = 0;
    cpu_data_cache_off();
    go_back();
}

/* ---- RAM の範囲 ---- */

int platform_ram_region(int n, uint32_t *base, uint32_t *size)
{
    if (n < 0 || n >= regions)
        return 0;
    *base = region[n].base;
    *size = region[n].size;
    return 1;
}

uint32_t platform_ram_size(void)
{
    uint32_t total = 0;
    for (int i = 0; i < regions; i++)
        total += region[i].size;
    return total;
}
