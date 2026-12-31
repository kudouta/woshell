/**
 * @file wav.h
 * @brief RAM に読み込んだ WAV ファイルの内容を調べる
 */
#ifndef WAV_H
#define WAV_H

#include <stdint.h>
#include "pcm.h"

#define WAV_OK              (0)
#define WAV_ERR_FORMAT      (-1)    /**< WAV でない、または壊れている */
#define WAV_ERR_UNSUPPORTED (-2)    /**< 鳴らせない形式 (圧縮、3 チャンネル以上、32 ビットなど) */

/**
 * @brief WAV の形式と、音のデータの場所を調べる
 *
 * 音のデータがファイルの終わりまでに足りなければ、ある分だけにする。
 * @param p         ファイルの先頭
 * @param size      ファイルのバイト数 (この先は読まない)
 * @param[out] out  見つけた音
 * @return WAV_OK か WAV_ERR_...
 */
int wav_parse(const uint8_t *p, uint32_t size, struct pcm *out);

#endif
