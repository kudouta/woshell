/**
 * @file scsi.h
 * @brief SCSI のディスク (読み出しだけ。機種に依存しないインターフェース)
 *
 * ディスクを書き換えるコマンドは持たない。送れるのは、読むだけのコマンドに限っている (scsi.c の表)。
 * ID は 0-6。論理ユニット (LUN) は 0 だけを使う。
 *
 * どの関数も終わるまで戻らない。割り込みの中からは呼ばないこと。
 */
#ifndef INCLUDE_SCSI_H
#define INCLUDE_SCSI_H

#include <stdint.h>

/** 機器の ID の数 (0-6。7 は本体) */
#define SCSI_IDS (7)

/** 結果 (0 が成功) */
enum {
    SCSI_OK          = 0,
    SCSI_ERR_SELECT  = -1,  /**< その ID の機器が応答しない */
    SCSI_ERR_BUS     = -2,  /**< バスが空かない */
    SCSI_ERR_TIMEOUT = -3,  /**< 途中で機器が動かなくなった */
    SCSI_ERR_PHASE   = -4,  /**< 予想しないフェーズになった */
    SCSI_ERR_STATUS  = -5,  /**< 機器がエラーを返した (内容は scsi_sense) */
    SCSI_ERR_SHORT   = -6,  /**< データが足りない */
    SCSI_ERR_ARG     = -7,  /**< 引数が正しくない */
};

/** 機器の種類など (INQUIRY の結果) */
struct scsi_inquiry_info {
    uint8_t type;           /**< 種類 (0 = ディスク、5 = CD-ROM など) */
    uint8_t removable;      /**< 1 = 取り外せる */
    char vendor[9];         /**< メーカー (後ろの空白は除く) */
    char product[17];       /**< 製品 */
    char revision[5];       /**< 版 */
};

/** 機器が返したエラーの内容 (REQUEST SENSE の結果) */
struct scsi_sense_info {
    uint8_t status;         /**< 最後のコマンドのステータス (0 = 正常、2 = CHECK CONDITION、8 = BUSY) */
    uint8_t key;            /**< センスキー (2 = 準備中、3 = 媒体、5 = 要求の誤り、6 = 状態が変わった) */
    uint8_t asc;            /**< くわしい番号 */
    uint8_t ascq;           /**< くわしい番号の補足 */
};

/**
 * @brief コントローラーを使えるようにする (ほかの scsi_ の関数より先に呼ぶ。何度呼んでもよい)
 */
void scsi_init(void);

/**
 * @brief バスをリセットする (機器がバスを放さなくなったときに使う)
 */
void scsi_reset(void);

/**
 * @brief 機器の種類と名前を読む
 * @param id        機器の ID (0-6)
 * @param[out] info 結果
 * @return SCSI_OK か SCSI_ERR_*
 */
int scsi_inquiry(int id, struct scsi_inquiry_info *info);

/**
 * @brief 容量を読む
 * @param id              機器の ID (0-6)
 * @param[out] blocks     ブロックの数
 * @param[out] block_size 1 ブロックのバイト数
 * @return SCSI_OK か SCSI_ERR_*
 */
int scsi_capacity(int id, uint32_t *blocks, uint32_t *block_size);

/**
 * @brief ブロックを読む
 * @param id         機器の ID (0-6)
 * @param block      最初のブロックの番号
 * @param count      ブロックの数
 * @param block_size 1 ブロックのバイト数 (scsi_capacity で調べた値)
 * @param[out] buf   読んだデータ (count × block_size バイト)
 * @return SCSI_OK か SCSI_ERR_*
 */
int scsi_read(int id, uint32_t block, uint32_t count, uint32_t block_size, void *buf);

/**
 * @brief 最後に SCSI_ERR_STATUS になったときの、エラーの内容
 * @return 内容
 */
const struct scsi_sense_info *scsi_sense(void);

/**
 * @brief 結果の説明
 * @param err SCSI_OK か SCSI_ERR_*
 * @return 説明 (英語)
 */
const char *scsi_error_name(int err);

#endif
