/**
 * @file platform.c
 * @brief SE/30 の初期化と起動し直し (platform.h)
 *
 * 割り込みは irq.c、VIA とタイマーは via.c、32 ビットのモードと RAM の範囲は addr32.c、ROM の起動のアイコンは romicon.c にある。
 */
#include "platform.h"
#include "addr32.h"
#include "via.h"
#include "irq.h"
#include "adb_hw.h"

void platform_init(void)
{
    via_init();
    irq_init();                         /* 例外と割り込みのベクタ */
    addr32_start();                     /* 32 ビットのアドレスにする */
    adb_init();                         /* ADB (VIA1 のシフトレジスタ割り込み) */
    irq_enable();                       /* 垂直同期の割り込みを許可し、割り込みを受け付け始める */
}

/* ROM の先頭 ($40800000) から 4 バイト目の位置の 4 バイトに、リセットしたときに実行を始めるアドレスが入っている。
   アドレスのモードを ROM が起動したときのものに戻し、reset 命令で周りの回路を初期化してから、そこへ飛ぶ */
void platform_reboot(void)
{
    irq_disable();
    addr32_stop();
    __asm__ volatile(
        "ori.w   #0x0700, %%sr\n\t"
        "movea.l 0x40800004, %%a0\n\t"
        "reset\n\t"
        "jmp     (%%a0)" ::: "a0", "memory");
    __builtin_unreachable();
}
