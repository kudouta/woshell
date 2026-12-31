/**
 * @file asc.h
 * @brief SE/30 の ASC (Apple Sound Chip) で PCM を鳴らす (SE/30 の中だけで使う)
 *
 * ASC を FIFO モードにし、FIFO に残っている量を時間から計算して、足りない分だけ
 * 登録された関数 (asc_render_fn) にサンプルを作ってもらう。何を鳴らすかには関係しない。
 *
 * サンプルは符号なし 8 ビット ($80 が無音)。モノラルでは FIFO A だけが左右の両方に鳴る (B は読み出されず、
 * 満杯になると、書いた分は捨てられる)。ステレオでは A が右、B が左 (実機で確かめた)。
 */
#ifndef SE30_ASC_H
#define SE30_ASC_H

#include <stdint.h>

/**
 * @brief サンプルを作る関数の形。割り込みの中で呼ばれる
 * @param fa FIFO A (書くと末尾に足される)。モノラルの音、またはステレオの右
 * @param fb FIFO B。ステレオの左 (モノラルでは書かなくてよい)
 * @param n  作るサンプルの数
 */
typedef void (*asc_render_fn)(volatile uint8_t *fa, volatile uint8_t *fb, uint32_t n);

#define ASC_CLOCK_22254 (0)     /**< 22,254.5Hz (15.6672MHz / 704) */
#define ASC_CLOCK_22050 (2)     /**< 22,050Hz (16.9344MHz / 768) */

/**
 * @brief ASC を FIFO モードにし、無音で満たす
 *
 * via_init の後で呼ぶ。補充は asc_poll (垂直同期の割り込みなどから) で行う。
 * @param render ふだんのサンプルを作る関数 (22,254.5Hz、モノラル)
 * @param volume 音量 (0-7。スピーカーとライン出力の両方。ライン出力は 0 でも無音にならない)
 */
void asc_init(asc_render_fn render, int volume);

/**
 * @brief スピーカーへの音量を変える
 * @param volume 0-7
 */
void asc_set_volume(int volume);

/**
 * @brief スピーカーへの音量
 * @return 0-7
 */
int asc_volume(void);

/**
 * @brief サンプルを作る関数と速さを切り替えて、鳴らし始める
 *
 * FIFO にあった音は捨て、無音 (約 46ms) に続けて鳴らす。
 * @param render サンプルを作る関数
 * @param clock  サンプルの速さ (ASC_CLOCK_22254 か ASC_CLOCK_22050)
 * @param stereo 1 = ステレオ、0 = モノラル
 */
void asc_play(asc_render_fn render, int clock, int stereo);

/**
 * @brief asc_play をやめて、asc_init で渡した関数に戻す。asc_play をしていなければ何もしない
 */
void asc_stop(void);

/**
 * @brief FIFO の補充を確認する。足りない分が 128 以上なら書く
 *
 * ほかの割り込みの中などから、割り込みをマスクした状態で呼ぶ。
 */
void asc_poll(void);

/**
 * @brief num / den を、2^32 を 1 とする小数で返す (1 サンプルで進む位相の計算用)
 *
 * C で (uint64_t)num << 32 と書くと、GCC (m68k、-fomit-frame-pointer) がスタックにある num を
 * 間違った位置から読むことがあるので、64 ビット / 32 ビットの割り算の命令を直接使う。
 * @param num 分子 (den より小さいこと)
 * @param den 分母
 * @return num * 2^32 / den (端数は切り捨て)
 */
static inline uint32_t asc_fraction(uint32_t num, uint32_t den)
{
    uint32_t q = 0;
    __asm__("divu.l %2, %0:%1" : "+d"(num), "+d"(q) : "d"(den) : "cc");
    return q;
}

/** 補充が間に合わず、FIFO が空になった回数 (asc_play で 0 に戻る) */
extern volatile uint32_t asc_underruns;
/** 調査用: 補充 1 回の最大処理時間 (VIA のカウント) */
extern volatile uint16_t asc_irq_max_ticks;
/** 調査用: 補充の処理時間の合計 (VIA のカウント) */
extern volatile uint32_t asc_irq_total_ticks;

#endif
