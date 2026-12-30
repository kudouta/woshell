/**
 * @file ramscan.h
 * @brief RAM を 1MB ごとに調べる処理 (SE/30 の中だけで使う)
 *
 * ramscan.c (トランスペアレント変換の範囲から見る) と、mode32.c と addr32.c (32 ビットに切り替えて見る) が使う。
 * 調べ方と、画面に描く帯の見方は ramscan.c の先頭にある。
 */
#ifndef SE30_RAMSCAN_H
#define SE30_RAMSCAN_H

#include <stdint.h>

/** 調べる単位 (1MB) */
#define RAMSCAN_BLOCK (0x100000u)
/** RAM のバンク A と B が見える範囲の終わり (128MB) */
#define RAMSCAN_BANKS_END (0x08000000u)

/**
 * @brief 触る位置が woshell の使う RAM と重ならないかを調べる。重なるなら、そのことを表示する
 * @return 調べてよければ 1
 */
int ramscan_ready(void);

/**
 * @brief 触る位置が woshell の使う RAM と重ならないかを調べる (表示はしない)
 * @return 重ならなければ 1
 */
int ramscan_fits(void);

/**
 * @brief 進み具合の帯を描く場所 (画面の下の 8 行) を覚えて消し、ramscan_run が帯を描くようにする
 * @param screen 画面の先頭のアドレス (調べている間のモードで使えるもの)
 */
void ramscan_bar_open(uint32_t screen);

/**
 * @brief 帯を描いた場所を元に戻す。描いていなければ何もしない
 * @param screen 画面の先頭のアドレス (今のモードで使えるもの)
 */
void ramscan_bar_close(uint32_t screen);

/**
 * @brief ブロック b0 から b1 の手前までを調べ、結果を覚える (表示はしない)
 *
 * 割り込みをマスクし、データのキャッシュを止めて呼ぶこと。書いた値は、戻るまでに元に戻す。
 * @param b0   始めのブロックの番号 (物理アドレス / 1MB)
 * @param b1   終わりのブロックの番号の次
 * @param used b0 より下で、RAM があるとわかっているブロックの数 (ミラーかどうかを比べるため、目印を書く)
 * @param open 物理アドレスを読み書きできるようにする関数 (0 なら、いつでも見える)
 */
void ramscan_run(uint32_t b0, uint32_t b1, uint32_t used, void (*open)(uint32_t paddr));

/**
 * @brief ramscan_run の結果を、同じ種類が続く範囲ごとに 1 行で出す
 * @param b0 ramscan_run に渡した値
 * @param b1 ramscan_run に渡した値
 * @return ミラーを除いた RAM の量 (MB)
 */
uint32_t ramscan_print(uint32_t b0, uint32_t b1);

/**
 * @brief ramscan_run で調べたブロックが、ミラーではない RAM か
 * @param b ブロックの番号
 * @return RAM なら 1。RAM がないかミラーなら 0
 */
int ramscan_is_ram(uint32_t b);

#endif
