/**
 * @file mouse.h
 * @brief マウス (機種に依存しないインターフェース)
 *
 * マウスが送ってくる動きを足し合わせた位置と、ボタンの状態を読む。
 * 位置は mouse_init からの動きの合計で、画面の大きさで止めたりはしない (使う側で決める)。
 * 右と下に動かすと増える。
 */
#ifndef INCLUDE_MOUSE_H
#define INCLUDE_MOUSE_H

#include <stdint.h>

/** ボタン: 1 つ目 (ふつうのマウスのボタン) */
#define MOUSE_BUTTON_1 (0x1)
/** ボタン: 2 つ目 (ボタンが 2 つあるマウスだけ) */
#define MOUSE_BUTTON_2 (0x2)

/** マウスの状態 */
struct mouse_state {
    int32_t x;                          /**< 横の位置 (右に動かすと増える) */
    int32_t y;                          /**< 縦の位置 (下に動かすと増える) */
    int buttons;                        /**< 押しているボタン (MOUSE_BUTTON_ の組み合わせ) */
    uint32_t reports;                   /**< マウスから受け取った報告の数 */
};

/**
 * @brief マウスを使えるようにする
 *
 * platform_init の後に呼ぶ。何度呼んでもよい。
 */
void mouse_init(void);

/**
 * @brief マウスがつながっているか
 * @return 1 = つながっている、0 = 見つからなかった
 */
int mouse_present(void);

/**
 * @brief 今の状態を読む
 * @param s 入れる場所
 */
void mouse_get(struct mouse_state *s);

#endif
