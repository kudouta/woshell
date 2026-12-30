/**
 * @file platform.h
 * @brief 機種の機能のインターフェース (機種に依存しない部分は hal/include のインターフェースだけを使う)
 *
 * 機種ごとの実装は hal/<機種>/ にある。機種の定数 (画面の大きさ, タイマーの速さ, 名前) は
 * 同じフォルダーの machine.h にあり、Makefile の MACHINE で選ぶ。
 */
#ifndef INCLUDE_PLATFORM_H
#define INCLUDE_PLATFORM_H

#include <stdint.h>
#include "machine.h"

/** 割り込みのレベルの数 (0 = スプリアス ... 7 = 割り込みボタン) */
#define PLATFORM_IRQ_LEVELS (8)

/**
 * @brief 機種を初期化する (例外, 割り込み, タイマー, 画面, キーボードの受け取り)
 *
 * main の最初に 1 回呼ぶ。戻ったときには割り込みを受け付けている。
 */
void platform_init(void);

/**
 * @brief 使える RAM の大きさ (platform_ram_region の範囲の合計)
 * @return RAM の大きさ (バイト)
 */
uint32_t platform_ram_size(void);

/**
 * @brief 使える RAM の範囲
 *
 * RAM は、離れたいくつかの範囲に分かれていることがある。0 番の範囲はアドレス 0 から始まり、プログラム自身が入っている。
 * @param n         範囲の番号 (0 から)
 * @param[out] base 先頭のアドレス
 * @param[out] size 大きさ (バイト)
 * @return その番号の範囲があれば 1。なければ 0
 */
int platform_ram_region(int n, uint32_t *base, uint32_t *size);

/**
 * @brief 本体を最初から起動し直す (ROM から)。戻らない
 */
void platform_reboot(void) __attribute__((noreturn));

/**
 * @brief 割り込みのレベルの名前 (何の割り込みか)
 * @param level 0 (スプリアス) から 7 (割り込みボタン)
 * @return 名前。範囲の外なら空の文字列
 */
const char *platform_irq_name(int level);

/**
 * @brief 割り込みが入った回数
 * @param level 0 から 7
 * @return 回数。範囲の外なら 0
 */
uint32_t platform_irq_count(int level);

/**
 * @brief 入った割り込みのうち、処理する関数がなかった回数
 * @param level 0 から 7
 * @return 回数。範囲の外なら 0
 */
uint32_t platform_irq_unhandled(int level);

/**
 * @brief 最後に処理する関数がなかったときの、要因のビット (VIA の IFR, SCC の RR3 など)
 * @param level 0 から 7
 * @return 要因のビット。範囲の外なら 0
 */
uint32_t platform_irq_detail(int level);

/**
 * @brief 割り込みボタン (NMI) の記録
 * @param[out] presses 押した回数
 * @param[out] last_n  最後の押下で入った NMI の回数
 * @param[out] last_us 最後の押下で NMI が続いた時間 (マイクロ秒)
 */
void platform_nmi_stats(uint32_t *presses, uint32_t *last_n, uint32_t *last_us);

/**
 * @brief 本体の ROM が起動のときに出すアイコンを読む
 *
 * 絵はプログラムに入れず、動いている本体の ROM から読む。
 * @param[out] bits 32 x 32 の絵 (1 行 1 語、最上位ビットが左端、1 = 黒)
 * @return 読めたら 1。この機種や ROM のバージョンで場所がわからないときは 0
 */
int platform_startup_icon(uint32_t bits[32]);

/**
 * @brief 物理 RAM がどこにあるかを調べて表示する (調査用)
 *
 * 1MB ごとに、RAM があるか、別のアドレスのミラーかを調べる。書いた値は、調べ終えるまでに元に戻す。
 * @param start 調べ始める物理アドレス (0 なら、24 ビットのモードでは ROM が見つけた RAM (MemTop) の次から、
 *              32 ビットのモードでは先頭から)
 * @param end   調べ終える物理アドレスの次 (0 なら、RAM のバンクが見える範囲の終わりまで。SE/30 では 128MB)
 */
void platform_ram_scan(uint32_t start, uint32_t end);

/** platform_mode32_test で調べるもの */
enum {
    PLATFORM_MODE32_INFO   = 0,     /**< 今の状態を出すだけ (切り替えない) */
    PLATFORM_MODE32_SCREEN = 1,     /**< 画面 (1 秒だけ白黒を反転し、読み戻して比べる) */
    PLATFORM_MODE32_RAM    = 2,     /**< RAM (1MB ごと) */
    PLATFORM_MODE32_BANKS  = 3,     /**< RAM のバンクの境目をいちばん大きくしてから、RAM (1MB ごと) */
};

/**
 * @brief 32 ビットのアドレスに切り替えて画面か RAM を調べ、元のモードに戻してから結果を出す (調査用)
 *
 * 切り替えている間は割り込みをマスクする。途中で例外が起きたときも、元のモードに戻す。
 * @param test  PLATFORM_MODE32_* のどれか
 * @param start 調べ始める物理アドレス (RAM のときだけ使う)
 * @param end   調べ終える物理アドレスの次 (0 なら、RAM は 16MB、BANKS は 128MB まで)
 * @return 調べられたら 0。切り替えられないとき、画面が正しく読み書きできないとき、引数が正しくないときは -1
 */
int platform_mode32_test(int test, uint32_t start, uint32_t end);

#endif
