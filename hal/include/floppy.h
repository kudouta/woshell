/**
 * @file floppy.h
 * @brief フロッピーのコントローラーと Apple の 3.5 インチドライブ (調査用)
 *
 * ドライブの中には 16 個のレジスターがあり、番号 (0-15) で選ぶ。
 * 番号は PH0 + 2 x PH1 + 4 x PH2 + 8 x SEL。
 * 選んだレジスターの状態は 1 ビットで読める (L のときが「はい」)。PH3 のパルスで、選んだ番号のコマンドを送る。
 * 番号ごとの意味は floppy_reg_name、floppy_cmd_name で引ける。
 *
 * 今は調査用で、状態の読み出しとコマンドの送信だけを持つ (データの読み書きはない)。
 */
#ifndef INCLUDE_FLOPPY_H
#define INCLUDE_FLOPPY_H

#include <stdint.h>

/** 状態: ステップ中 (L = はい) */
#define FLOPPY_REG_STEPPING  (0x1)
/** 状態: モーターが回っている (L = はい) */
#define FLOPPY_REG_MOTOR     (0x2)
/** 状態: ディスクが入っている (L = はい) */
#define FLOPPY_REG_DISK_IN   (0x8)
/** 状態: トラック 0 にいる (L = はい) */
#define FLOPPY_REG_TRACK0    (0xA)
/** 状態: タコメーター (1 回転に 60 パルス。L と H をくり返す) */
#define FLOPPY_REG_TACH      (0xB)

/** コマンド: ヘッドを動かす向きを内 (トラック番号が増える向き) にする */
#define FLOPPY_CMD_DIR_IN    (0x0)
/** コマンド: ヘッドを 1 トラック動かす */
#define FLOPPY_CMD_STEP      (0x1)
/** コマンド: ヘッドを動かす向きを外 (トラック番号が減る向き) にする */
#define FLOPPY_CMD_DIR_OUT   (0x4)
/** コマンド: モーターを回す */
#define FLOPPY_CMD_MOTOR_ON  (0x2)
/** コマンド: モーターを止める */
#define FLOPPY_CMD_MOTOR_OFF (0x6)
/** コマンド: ディスクを取り出す */
#define FLOPPY_CMD_EJECT     (0x7)

/**
 * @brief コントローラーを使えるようにする
 *
 * 状態を読めるモード (SE/30 では SWIM の IWM モード) にする。
 * ほかの floppy_ の関数より先に呼ぶ。何度呼んでもよい。
 * @return 0 = もとから使えるモードだった、1 = モードを切り替えた
 */
int floppy_init(void);

/**
 * @brief コントローラーの先頭アドレス
 * @param from_rom 0 なら実際に使っているアドレス。1 なら ROM が残した値 (SE/30 ではローメモリ変数 IWM)
 * @return アドレス
 */
uint32_t floppy_base(int from_rom);

/**
 * @brief ドライブを選ぶ (ドライブの選択の線を有効にする)
 * @param drive 0 = 内蔵、1 = 外付け
 */
void floppy_select(int drive);

/**
 * @brief ドライブの選択をやめる
 */
void floppy_deselect(void);

/**
 * @brief ドライブのレジスターを選んで、状態を読む
 * @param reg 番号 (0-15)
 * @return 0 = L、1 = H
 */
int floppy_sense(int reg);

/**
 * @brief 今選んでいるレジスターの状態をすぐに読む (速く何度も読むとき用)
 * @return 0 = L、1 = H
 */
int floppy_sense_now(void);

/**
 * @brief コントローラーの状態のバイトを読む
 * @return SE/30 (IWM モード) では、ビット 7 = SENSE、ビット 5 = ドライブの選択が有効、ビット 0-4 = モードのレジスター
 */
uint8_t floppy_status(void);

/**
 * @brief ドライブにコマンドを送る (番号を選び、PH3 を H にして、us マイクロ秒後に L に戻す)
 * @param reg 番号 (0-15)
 * @param us  PH3 を H にしておく時間 (マイクロ秒)。0 なら 10
 */
void floppy_command(int reg, uint32_t us);

/**
 * @brief 状態のレジスターの名前
 * @param reg 番号 (0-15)
 * @return 名前 (英語。L のときの意味を含む)
 */
const char *floppy_reg_name(int reg);

/**
 * @brief コマンドの名前
 * @param reg 番号 (0-15)
 * @return 名前 (英語)。コマンドのない番号なら "-"
 */
const char *floppy_cmd_name(int reg);

/**
 * @brief 決めたマイクロ秒だけ待つ
 * @param us マイクロ秒 (5000000 まで)
 */
void floppy_delay_us(uint32_t us);

#endif
