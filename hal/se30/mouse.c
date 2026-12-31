/**
 * @file mouse.c
 * @brief ADB のマウス (mouse.h)
 *
 * ADB のマウスはアドレス 3 にいて、動いたときやボタンが変わったときに R0 (2 バイト) を送ってくる (G 8 章):
 *   1 バイト目: ビット 7 = ボタン (0 = 押している)、ビット 6-0 = 縦の動き (7 ビットの符号付き)
 *   2 バイト目: ビット 7 = 2 つ目のボタン (ボタンが 1 つのマウスでは常に 1)、ビット 6-0 = 横の動き
 * 動きは、前の報告からの量。adb.c が問い合わせて受け取った R0 を、割り込みの中で on_r0 に渡してくる。
 * 動きの向きは、右と下が正 (実機で確かめた。2026-12-20)。
 */
#include "mouse.h"
#include "adb_hw.h"
#include "irq.h"

static volatile struct mouse_state cur;

/* 7 ビットの符号付きの値を広げる */
static int32_t delta7(uint8_t v)
{
    return (v & 0x40) ? (int32_t)(v & 0x7F) - 0x80 : (int32_t)(v & 0x7F);
}

/* R0 を受け取った (割り込みの中) */
static void on_r0(int addr, const uint8_t *data, int len)
{
    (void)addr;
    if (len < 2)
        return;
    cur.y += delta7(data[0]);
    cur.x += delta7(data[1]);
    cur.buttons = (data[0] & 0x80 ? 0 : MOUSE_BUTTON_1) | (data[1] & 0x80 ? 0 : MOUSE_BUTTON_2);
    cur.reports++;
}

void mouse_init(void)
{
    adb_set_handler(ADB_ADDR_MOUSE, on_r0);
    adb_start();
}

int mouse_present(void)
{
    return adb_device(ADB_ADDR_MOUSE)->present;
}

void mouse_get(struct mouse_state *s)
{
    uint16_t sr = irq_disable();
    s->x = cur.x;
    s->y = cur.y;
    s->buttons = cur.buttons;
    s->reports = cur.reports;
    irq_restore(sr);
}
