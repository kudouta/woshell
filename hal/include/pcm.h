/**
 * @file pcm.h
 * @brief RAM にある録音した音 (PCM) を鳴らす (機種に依存しないインターフェース)
 *
 * 補充は垂直同期の割り込みで行うので、pcm_play はすぐに戻る。鳴り終わるまで、データを書き換えないこと。
 */
#ifndef INCLUDE_PCM_H
#define INCLUDE_PCM_H

#include <stdint.h>

/** 鳴らす音。サンプルの並びは WAV と同じ (リトルエンディアン。8 ビットは符号なし、ほかは符号付き。ステレオは左、右の順) */
struct pcm {
    const uint8_t *data;    /**< 先頭のサンプル */
    uint32_t frames;        /**< 長さ (左右を合わせて 1 と数える) */
    uint32_t rate;          /**< 1 秒のサンプル数 (PCM_RATE_MIN から PCM_RATE_MAX) */
    uint8_t channels;       /**< 1 = モノラル、2 = ステレオ */
    uint8_t bits;           /**< 1 サンプルのビット数 (8、16、24) */
};

#define PCM_RATE_MIN (1000u)
#define PCM_RATE_MAX (192000u)

/**
 * @brief 鳴らし始める (待たずに戻る)。鳴っている途中なら、新しい音に切り替える
 *
 * 音源に合わせて 8 ビット、約 22kHz に直しながら鳴らす。beep_init の後に呼ぶ。
 * @param s 鳴らす音 (内容は写し取る。データは写さない)
 * @return 始めたら 1。鳴らせない形式なら 0
 */
int pcm_play(const struct pcm *s);

/**
 * @brief 鳴っている途中か
 * @return 鳴っていれば 1。鳴り終わったか、鳴らしていなければ 0
 */
int pcm_playing(void);

/**
 * @brief 止める。鳴らしていなければ何もしない
 */
void pcm_stop(void);

#define PCM_VOLUME_MAX (7)

/**
 * @brief 音量を変える (ベルの音量も変わる)。鳴らしている途中でも変えられる
 * @param volume 0 から PCM_VOLUME_MAX (範囲の外なら、近いほうの端の値)
 */
void pcm_set_volume(int volume);

/**
 * @brief 今の音量
 * @return 0 から PCM_VOLUME_MAX
 */
int pcm_volume(void);

/**
 * @brief 最後の pcm_play のあとで、補充が間に合わずに音が途切れた回数
 * @return 回数
 */
uint32_t pcm_underruns(void);

/**
 * @brief 調査用: 最後の pcm_play のあとで、割り込み 1 回の補充にかかった最大の時間
 * @return マイクロ秒
 */
uint32_t pcm_max_us(void);

#endif
