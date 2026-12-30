/**
 * @file addr32.h
 * @brief 32 ビットのアドレスへの切り替えと、使える RAM の範囲 (SE/30 の中だけで使う)
 *
 * しくみは addr32.c の先頭にある。
 */
#ifndef SE30_ADDR32_H
#define SE30_ADDR32_H

#include <stdint.h>

/** 今、32 ビットのモードなら 1 (ローメモリ変数 MMU32bit) */
#define ADDR32_IS_ON (*(volatile uint8_t *)0x0CB2 != 0)
/** 切り替えるルーチンのアドレス (ローメモリ変数 $DBC) */
#define ADDR32_ROUTINE (*(volatile uint32_t *)0x0DBC)

/** 切り替える前の状態 */
struct addr32_state {
    uint8_t old_mode;           /**< 前のモード (1 = 32 ビット) */
    uint8_t banks_changed;      /**< バンクの境目を変えた */
    uint8_t old_ora, old_ddra;  /**< 変える前の VIA2 のポート A */
};

/**
 * @brief 切り替えるルーチンが ROM の中にあるか
 * @return あれば 1
 */
int addr32_available(void);

/**
 * @brief 今のモードを覚えて、32 ビットにする。割り込みをマスクして呼ぶこと
 * @param[out] st 前の状態
 */
void addr32_enter(struct addr32_state *st);

/**
 * @brief RAM のバンク B が $04000000 から見えるようにする。addr32_enter の後に呼ぶこと
 * @param[in,out] st addr32_enter に渡したもの
 */
void addr32_split_banks(struct addr32_state *st);

/**
 * @brief addr32_enter の前の状態に戻す (バンクの境目も)。割り込みをマスクして呼ぶこと
 * @param[in,out] st addr32_enter に渡したもの
 */
void addr32_leave(struct addr32_state *st);

/**
 * @brief 起動のときに 32 ビットに切り替え、使える RAM の範囲を調べる
 *
 * 切り替えられないときや、切り替えた後に画面や RAM が正しく読み書きできないときは、24 ビットのままにする。
 * 例外のベクタと VIA の用意ができた後、割り込みを許可する前に 1 回だけ呼ぶこと。
 */
void addr32_start(void);

/**
 * @brief addr32_start の前の状態に戻す (ROM から起動し直す前に使う)。割り込みをマスクして呼ぶこと
 */
void addr32_stop(void);

#endif
