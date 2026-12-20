/**
 * @file adb_hw.h
 * @brief ADB の送受信回路 (VIA1 のシフトレジスタ経由。SE/30 の中だけで使う)
 *
 * 機器に依存しない部分 (機器の一覧、コマンド、R0 を受け取る関数) は hal/include/adb.h にある。
 * ここにあるのは、platform.c、irq.c、keyboard.c など SE/30 の部品から呼ぶものだけ。
 */
#ifndef SE30_ADB_HW_H
#define SE30_ADB_HW_H

#include <stdint.h>
#include "adb.h"

/**
 * @brief VIA1 のシフトレジスタ割り込みを有効にする
 *
 * via_init の後、割り込みを受け付け始める前に呼ぶ。
 */
void adb_init(void);

/**
 * @brief 問い合わせが止まっていたら (0.1 秒割り込みが来ない) 送り直す
 *
 * 待ちのループなどで、こまめに呼ぶ。
 */
void adb_watchdog(void);

/** ADB の割り込みの回数 (調査用) */
extern volatile uint32_t adb_activity;

/**
 * @brief VIA1 のシフトレジスタ割り込みの処理 (irq.c から呼ばれる)
 */
void adb_irq(void);

#endif
