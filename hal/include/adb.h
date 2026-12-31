/**
 * @file adb.h
 * @brief ADB (Apple Desktop Bus) のバス (機器に依存しない部分)
 *
 * ADB には、アドレス 1-15 の機器を 16 台までつなげる。どの機器にも 4 つのレジスター (R0-R3) がある。
 * ホストが送るコマンドは 1 バイトで、上位 4 ビットがアドレス、続く 2 ビットが種類、下位 2 ビットがレジスター。
 * - Talk: 機器にレジスターの中身 (2-8 バイト) を送らせる。R0 は機器が伝えたいデータ (キー、動き)
 * - Listen: 機器のレジスターに書く
 * - Flush: 機器がためているデータを捨てさせる
 * - SendReset: バスのすべての機器を初期状態に戻す
 * R3 は、どの機器も同じ形: 1 バイト目の下位 4 ビットがアドレス、2 バイト目が機器の種類 (handler ID)。
 *
 * 起動すると、アドレス 1-15 に Talk R3 を送り、答えた機器を一覧にする (adb_scan)。
 * その後は、一覧の機器のどれか 1 つに Talk R0 を送る (問い合わせ)。データがなければ、または
 * ほかの機器がデータを持っていてサービス要求が来たら、問い合わせる機器を一覧の次の機器に替える。
 * 受け取った R0 のデータは、アドレスごとに登録した関数 (adb_set_handler) に渡す。
 * キーボード (keyboard.c) とマウス (mouse.c) は、この仕組みの上で動く。
 * それ以外の機器も、アドレスを指定して同じように扱える (raw の機器)。
 *
 * 出典: Guide to the Macintosh Family Hardware 2nd ed. の 8 章 (G)。
 */
#ifndef INCLUDE_ADB_H
#define INCLUDE_ADB_H

#include <stdint.h>

/** 初めから決まっているアドレス: キーボード */
#define ADB_ADDR_KEYBOARD (2)
/** 初めから決まっているアドレス: マウスなど、相対的に動く機器 */
#define ADB_ADDR_MOUSE    (3)
/** 初めから決まっているアドレス: タブレットなど、絶対的な位置を伝える機器 */
#define ADB_ADDR_TABLET   (4)
/** アドレスの数 (0 はホスト。機器は 1-15) */
#define ADB_ADDRS         (16)
/** 1 つのレジスターの最大のバイト数 */
#define ADB_REG_MAX       (8)

/** コマンド: Talk (機器にレジスターを送らせる) */
#define ADB_TALK(addr, reg)   ((uint8_t)(((addr) << 4) | 0x0C | ((reg) & 3)))
/** コマンド: Listen (機器のレジスターに書く) */
#define ADB_LISTEN(addr, reg) ((uint8_t)(((addr) << 4) | 0x08 | ((reg) & 3)))
/** コマンド: Flush (機器がためているデータを捨てさせる) */
#define ADB_FLUSH(addr)       ((uint8_t)(((addr) << 4) | 0x01))
/** コマンド: SendReset (すべての機器を初期状態に戻す) */
#define ADB_RESET             ((uint8_t)0x00)

/** adb_command の結果: 機器が答えなかった */
#define ADB_NO_REPLY (-1)
/** adb_command の結果: 時間内に終わらなかった (バスが止まっているなど) */
#define ADB_TIMEOUT  (-2)

/** アドレスごとの機器の状態 */
struct adb_device {
    uint8_t present;                    /**< 1 = adb_scan で Talk R3 に答えた */
    uint8_t handler;                    /**< 機器の種類 (R3 の 2 バイト目) */
    uint8_t r3[2];                      /**< adb_scan で読んだ R3 */
    uint8_t r0[ADB_REG_MAX];            /**< 問い合わせで最後に受け取った R0 */
    uint8_t r0_len;                     /**< r0 のバイト数 */
    uint32_t r0_count;                  /**< 問い合わせで R0 を受け取った回数 */
};

/** バスの回数 (調査用) */
struct adb_stats {
    uint32_t commands;                  /**< 送ったコマンドの数 */
    uint32_t no_reply;                  /**< 応答のなかった Talk の数 (データのない問い合わせも数える) */
    uint32_t srq;                       /**< サービス要求の数 (データを受け取った応答の途中で来たもの) */
    uint32_t autopoll;                  /**< 送受信回路が自分で問い合わせて受けたデータの数 */
    uint32_t restarts;                  /**< 割り込みが止まって送り直した回数 */
};

/**
 * @brief R0 のデータを受け取る関数
 *
 * 割り込みの中で呼ばれるので、短く済ませる。
 * @param addr アドレス
 * @param data R0 のデータ
 * @param len バイト数
 */
typedef void (*adb_handler)(int addr, const uint8_t *data, int len);

/**
 * @brief バスを使い始める (機器を探して、問い合わせを始める)
 *
 * platform_init の後に呼ぶ。2 回目からは何もしない。keyboard_init と mouse_init が呼ぶ。
 */
void adb_start(void);

/**
 * @brief 機器を探し直す (アドレス 1-15 に Talk R3 を送る)
 * @return 見つかった機器の数
 */
int adb_scan(void);

/**
 * @brief 指定したアドレスの機器の状態を返す
 * @param addr アドレス (0-15)
 * @return 状態。アドレスが範囲外なら 0
 */
const struct adb_device *adb_device(int addr);

/**
 * @brief R0 のデータを受け取る関数を登録する
 * @param addr アドレス (1-15)
 * @param fn 関数。0 なら登録を外す
 */
void adb_set_handler(int addr, adb_handler fn);

/**
 * @brief コマンドを 1 つ送り、終わるまで待つ
 *
 * 問い合わせの合間に送る。割り込みを受け付けている状態で呼ぶ。
 * @param cmd コマンド (ADB_TALK など)
 * @param out Listen で送るデータ (ほかのコマンドでは 0 でよい)
 * @param out_len out のバイト数 (0-8)
 * @param in Talk で受け取るデータを入れる場所 (ADB_REG_MAX バイト)
 * @return Talk なら受け取ったバイト数、ほかは 0。ADB_NO_REPLY、ADB_TIMEOUT のときもある
 */
int adb_command(uint8_t cmd, const uint8_t *out, int out_len, uint8_t *in);

/**
 * @brief 今問い合わせている機器のアドレス
 * @return アドレス。機器が 1 つもなければ 0
 */
int adb_poll_addr(void);

/**
 * @brief バスの回数を読む
 * @param s 入れる場所
 */
void adb_get_stats(struct adb_stats *s);

#endif
