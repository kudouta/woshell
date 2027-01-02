/**
 * @file cmds.h
 * @brief シェルの組み込みのコマンド (cmds.c)
 *
 * コマンドの関数は cmd_ で始まる。シンボルテーブルには cmd_ を外した名前でも入るので (tools/common/mksymtab.py)、
 * シェルでは help、d 0x80000 のように短い名前で呼べる。
 * 引数はシェルから 32 ビットの整数で渡り、省略した引数は 0 になる。
 */
#ifndef CMDS_H
#define CMDS_H

#include <stdint.h>

/**
 * @brief コマンドの一覧とキーの説明、または 1 つのコマンドの説明を出す (help.c)
 * @param func コマンドの関数のアドレス (シェルで help beep と打つと、beep のアドレスが渡る)。0 なら一覧
 * @return 0。説明がなければ -1
 */
int cmd_help(uint32_t func);

/**
 * @brief バージョン (名前とビルドの日時) を出す
 * @return 0
 */
int cmd_version(void);

/**
 * @brief 画面を消す
 * @return 0
 */
int cmd_cls(void);

/**
 * @brief 音を鳴らす
 * @param hz 高さ (Hz)。0 なら 880
 * @param ms 長さ (ミリ秒)。0 なら 120
 * @return 0
 */
int cmd_beep(int hz, int ms);

/**
 * @brief MMU とキャッシュの状態を出す (調査用。何も書き換えない)
 * @param addr 0 ならレジスタと変換テーブルのあらまし。0 以外なら、その論理アドレスの変換
 * @return 0
 */
int cmd_mmu(uint32_t addr);

/**
 * @brief 物理 RAM がどこにあるかを調べて出す (調査用。書いた値はすぐ元に戻す)
 * @param start 調べ始める物理アドレス (0 なら、24 ビットのモードでは ROM が見つけた RAM (MemTop) の次から、
 *              32 ビットのモードでは先頭から)
 * @param end   調べ終える物理アドレスの次 (0 なら、RAM のバンクが見える範囲の終わりまで。SE/30 では 128MB)
 * @return 0
 */
int cmd_ramscan(uint32_t start, uint32_t end);

/**
 * @brief 32 ビットのアドレスに切り替えて画面か RAM を調べ、元に戻してから結果を出す (調査用)
 * @param test  0 = 今の状態を出すだけ, 1 = 画面, 2 = RAM, 3 = バンクの境目をいちばん大きくしてから RAM
 * @param start 調べ始める物理アドレス (test が 2 か 3 のとき)
 * @param end   調べ終える物理アドレスの次 (0 なら、test が 2 で 16MB、3 で 128MB まで)
 * @return 調べられたら 0。失敗なら -1
 */
int cmd_mode32(int test, uint32_t start, uint32_t end);

/**
 * @brief 魚 <o))))>< が今の行を右から左へ泳いでいく (約 3 秒。割り込みボタンで止められる)
 * @return 0
 */
int cmd_wo(void);

/**
 * @brief 入力の履歴を出す
 * @return 0
 */
int cmd_h(void);

/**
 * @brief シェルの変数を出す
 * @return 0
 */
int cmd_vars(void);

/**
 * @brief 垂直同期の回数
 * @return 起動してからの回数
 */
uint32_t cmd_ticks(void);

/**
 * @brief 割り込みのレベルごとの回数、処理する関数がなかった回数と要因、割り込みボタンの記録を出す
 * @return 0
 */
int cmd_irqs(void);

/**
 * @brief 垂直同期を n 回待つ (割り込みボタンで途中で止められる)
 * @param n 回数
 * @return 0
 */
int cmd_delay(int n);

/**
 * @brief 本体を ROM から起動し直す (戻らない)
 * @return 戻らない
 */
int cmd_reboot(void);

/**
 * @brief 時計の日時を出す
 * @return 1904 年 1 月 1 日 0 時からの秒数
 */
uint32_t cmd_date(void);

/**
 * @brief 時計を合わせる (1904-2039 年)
 * @param y, mo, d 年, 月, 日
 * @param h, mi, s 時, 分, 秒
 * @return 0。日時が範囲の外か、書いた値を読み直して違えば -1
 */
int cmd_setdate(int y, int mo, int d, int h, int mi, int s);

/**
 * @brief PRAM を表示する
 * @param addr 最初のアドレス (0-255。範囲の外なら 0)
 * @param n    バイト数 (0 か、最後を越えるなら最後まで)
 * @return 0
 */
int cmd_pram(int addr, int n);

/**
 * @brief PRAM を 1 バイト書き換える
 * @param addr アドレス (0-255)
 * @param v    値 (0-255)
 * @return 書いた後に読み直した値。アドレスか値が範囲の外なら -1
 */
int cmd_pramw(int addr, int v);

/**
 * @brief 使っているシリアルポートと速さ、送受信の記録を出す
 * @return 今の速さ (bps)
 */
int cmd_serial(void);

/**
 * @brief シリアルポートを切り替える (速さはそのまま)
 * @param p 'a' / 'm' / 0 = モデムポート、'b' / 'p' / 1 = プリンタポート
 * @return 切り替えた先 (SERIAL_MODEM か SERIAL_PRINTER)。p が違えば -1
 */
int cmd_port(int p);

/**
 * @brief シリアルの速さを変える
 * @param n 速さ (bps)
 * @return n。使えない速さなら -1
 */
int cmd_baud(int n);

/**
 * @brief 画面に出すものをシリアルにも出すかどうか
 * @param on 1 = 出す、0 = 出さない
 * @return on
 */
int cmd_serout(int on);

/**
 * @brief フロッピードライブのレジスター 16 個の状態を出す (調査用)
 * @param drive 0 = 内蔵、1 = 外付け
 * @return 0
 */
int cmd_fd(int drive);

/**
 * @brief フロッピードライブにコマンドを送る (調査用。2 = モーターを回す、6 = 止める、7 = 取り出す など)
 * @param drive 0 = 内蔵、1 = 外付け
 * @param reg   コマンドの番号 (0-15)
 * @param us    PH3 を H にしておく時間 (マイクロ秒)。0 なら 10
 * @return 0
 */
int cmd_fdcmd(int drive, int reg, int us);

/**
 * @brief モーターを回してタコメーターのパルスを 1 秒数え、回転数を出す (調査用)
 * @param drive 0 = 内蔵、1 = 外付け
 * @return 1 秒のパルスの数 (1 回転に 60 パルスなので、そのまま毎分の回転数)
 */
int cmd_fdtach(int drive);

/**
 * @brief ヘッドをトラック 0 まで戻してから、指定のトラックへ動かす (調査用。fdtach でゾーンごとの回転数を測るため)
 * @param drive 0 = 内蔵、1 = 外付け
 * @param track トラック (0-79)
 * @param step_us ドライブが「ステップ中」を出さないとき、1 ステップごとに追加で待つ時間 (マイクロ秒。0 で既定の 12000)
 * @return トラック。失敗したら -1
 */
int cmd_fdseek(int drive, int track, int step_us);

/**
 * @brief フロッピードライブのレジスター 1 つを読み続け、変わるたびに時刻と値を出す (キーを押すと終わる。調査用)
 * @param drive 0 = 内蔵、1 = 外付け
 * @param reg   番号 (0-15)。8 ならディスクの出し入れがわかる
 * @return 変わった回数
 */
int cmd_fdwatch(int drive, int reg);

/**
 * @brief ディスクを取り出し、出るまで待つ (レジスター 8 が H になるまで、最大 2 秒)
 * @param drive 0 = 内蔵、1 = 外付け
 * @param us    PH3 を H にしておく時間 (マイクロ秒)。0 なら 10
 * @return 0 = 出た、1 = もともとディスクがない、-1 = 2 秒たっても出ない
 */
int cmd_fdeject(int drive, int us);

/**
 * @brief SCSI の機器の一覧 (ID 0-6 の種類、名前、容量) を出す
 * @return 見つけた機器の数
 */
int cmd_scsi(void);

/**
 * @brief SCSI のディスクのブロックを読む (ディスクには書かない)
 * @param id    機器の ID (0-6)
 * @param block 最初のブロックの番号
 * @param n     ブロックの数 (0 なら 1)
 * @param addr  読み込む先のアドレス。0 なら、読んだ内容を画面に出すだけ
 * @return 読んだバイト数。失敗したら SCSI_ERR_* (負の数)
 */
int cmd_scsiread(int id, uint32_t block, uint32_t n, uint32_t addr);

/**
 * @brief SCSI のディスクのパーティションの一覧 (Apple のパーティションマップ) を出す
 * @param id 機器の ID (0-6)
 * @return パーティションの数。失敗したら SCSI_ERR_* (負の数)
 */
int cmd_scsipart(int id);

/**
 * @brief SCSI のディスクの FAT を、ls、cat、load で使えるようにする (ディスクには書かない)
 *
 * パーティションがあれば、最初に見つけた FAT のパーティションを使う。
 * @param id 機器の ID (0-6)
 * @return 0。失敗したら負の数 (FatFs の FRESULT の符号を変えたものか、SCSI_ERR_*)
 */
int cmd_mount(int id);

/**
 * @brief ファイルの一覧 (日時、大きさ、名前) を出す
 * @param path フォルダー。0 なら最上位
 * @return ファイルとフォルダーの数。失敗したら負の数
 */
int cmd_ls(const char *path);

/**
 * @brief テキストのファイルを画面に出す (キーを押すと止まる)。制御文字と ASCII でない文字は '.' にする
 * @param path ファイル
 * @return 出したバイト数。失敗したら負の数
 */
int cmd_cat(const char *path);

/**
 * @brief ファイル全体を RAM に読み込む (プログラムのある所には読み込まない)
 * @param path ファイル
 * @param addr 読み込む先のアドレス
 * @return 読んだバイト数。失敗したら負の数
 */
int cmd_load(const char *path, uint32_t addr);

/**
 * @brief 音量 (WAV とベル) を出す、または変える
 * @param volume 1 から 7 (0 なら変えない)
 * @return 今の音量
 */
int cmd_vol(int volume);

/**
 * @brief WAV のファイルを RAM に読み込んで鳴らす。終わるか、キーが押されるまで戻らない
 * @param path ファイル (PCM の 8、16、24 ビット。モノラルかステレオ)
 * @param addr 読み込む先のアドレス (0 なら、空いている RAM のうち、いちばん大きい範囲の先頭)
 * @return 0。失敗したら負の数
 */
int cmd_wav(const char *path, uint32_t addr);

/**
 * @brief WAV のファイルを RAM に読み込んで鳴らし始め、待たずに戻る
 *
 * 鳴っている間に、load や malloc などがその RAM を使うと、音を止める。
 * @param path ファイルの名前
 * @param addr 読み込む先 (0 = 空いている RAM のうち、いちばん大きい範囲の先頭)
 * @return 0 (負の数 = エラー)
 */
int cmd_wavbg(const char *path, uint32_t addr);

/**
 * @brief 鳴っている音を止め、最後に鳴らした WAV の途切れた回数と、補充にかかった最大の時間を出す
 * @return 0
 */
int cmd_wavstop(void);

/**
 * @brief RAM に読み込んである WAV を鳴らす。終わるか、キーが押されるまで戻らない
 * @param addr WAV の先頭のアドレス
 * @return 0。失敗したら負の数
 */
int cmd_wavmem(uint32_t addr);

/**
 * @brief ADB の機器の一覧 (アドレス、種類、R3、受け取った R0 の数と最後の値) と、バスの回数を出す
 * @return 見つかった機器の数
 */
int cmd_adb(void);

/**
 * @brief ADB の機器を探し直し (アドレス 1-15 に Talk R3)、一覧を出す
 * @return 見つかった機器の数
 */
int cmd_adbscan(void);

/**
 * @brief ADB の Talk を送り、応答を出す
 * @param addr アドレス (1-15)
 * @param reg  レジスター (0-3)
 * @return 受け取ったバイト数。応答なしは -1、時間切れは -2
 */
int cmd_adbtalk(int addr, int reg);

/**
 * @brief ADB の Listen を送る (機器のレジスターに書く)
 * @param addr アドレス (1-15)
 * @param reg  レジスター (0-3)
 * @param n    送るバイト数 (0-7)
 * @param b0   1 バイト目 (b1-b6 も同じ)
 * @return 0。時間切れは -2、n が範囲外なら -1
 */
int cmd_adblisten(int addr, int reg, int n, int b0, int b1, int b2, int b3, int b4, int b5, int b6);

/**
 * @brief 1 つの機器から R0 を受け取るたびに出す (キーで終わり)
 * @param addr アドレス (1-15)
 * @return 受け取った回数
 */
int cmd_adbwatch(int addr);

/**
 * @brief マウスの動き (コマンドを始めてからの合計) とボタンを出し続ける (キーで終わり)
 * @return マウスから受け取った報告の数
 */
int cmd_mouse(void);

/**
 * @brief キーボードの配列を出す、または切り替える
 * @param layout 1 = US、2 = JIS (0 なら変えない)
 * @return 今の配列。知らない値なら -1
 */
int cmd_kbd(int layout);

/**
 * @brief 押したキーと離したキーの、キーコードと文字を出し続ける (Esc で終わり)
 * @return 押したキーの数
 */
int cmd_kbdtest(void);

/**
 * @brief 画面の読み出し・書き込み・ずらしの時間と、文字を流す速さを測る
 * @param lines 流す行数 (0 なら 200)
 * @return 0
 */
int cmd_scrbench(int lines);

/**
 * @brief メモリを表示する
 * @param addr  最初のアドレス (0 なら前の続き。最初は 0x80000)
 * @param n     表示する数 (0 なら 128 バイト分)
 * @param width 1 つの大きさ (1, 2, 4。ほかの値なら前と同じ。最初は 2)
 * @return 0
 */
int cmd_d(uint32_t addr, int n, int width);

/**
 * @brief メモリを書き換える (16 進で入力。Enter で次、'.' で終わり)
 * @param addr  最初のアドレス
 * @param width 1 つの大きさ (1, 2, 4。ほかの値なら 2)
 * @return 0
 */
int cmd_m(uint32_t addr, int width);

/**
 * @brief メモリの配置を出す
 * @return 0
 */
int cmd_mem(void);

/**
 * @brief メモリを取る (プログラムの後ろから順に切り出すだけ。返さない)
 * @param n バイト数 (16 バイト単位に切り上げる)
 * @return アドレス (16 バイト境界)。足りなければ 0
 */
void *malloc(uint32_t n);

/**
 * @brief 何もしない (malloc は返す仕組みを持たない)
 * @param p malloc が返したアドレス
 */
void free(void *p);

#endif
