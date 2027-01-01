/**
 * @file keyboard.h
 * @brief キーボード (機種に依存しないインターフェース)
 *
 * 文字のキーは ASCII で返す (Shift, Caps Lock, Control を反映。Control + 英字は 1-26)。
 * Return は '\\r'、Delete (PC の Backspace に当たる) は 0x7F、Tab は '\\t'、Esc は 0x1B。
 * テンキーは KEYBOARD_KP | 文字 ('0'-'9', '.', '+', '-', '*', '/', '=', '\\r') で返す
 * (端末がアプリケーションキーパッドのときに、ほかのキーと見分けるため)。
 * 矢印などの文字でないキーは KEYBOARD_ の値 (0x100 以上) で返す。
 * 押し続けると、少し待ってから繰り返す (ADB のキーボードは自分では繰り返さないので、ソフトで作る)。
 */
#ifndef INCLUDE_KEYBOARD_H
#define INCLUDE_KEYBOARD_H

/** 文字でないキーの値 */
enum {
    KEYBOARD_UP = 0x100, KEYBOARD_DOWN, KEYBOARD_LEFT, KEYBOARD_RIGHT,
    KEYBOARD_HOME, KEYBOARD_END, KEYBOARD_PGUP, KEYBOARD_PGDN,
    KEYBOARD_DEL,                       /**< Del キー (カーソルの後ろの文字を消す。PC の Backspace に当たる Delete キーは 0x7F) */
    KEYBOARD_HELP,                      /**< 拡張キーボードの Help (Insert の位置) */
    KEYBOARD_CLEAR,                     /**< テンキーの Clear */
    KEYBOARD_F1, KEYBOARD_F2, KEYBOARD_F3, KEYBOARD_F4, KEYBOARD_F5, KEYBOARD_F6,
    KEYBOARD_F7, KEYBOARD_F8, KEYBOARD_F9, KEYBOARD_F10, KEYBOARD_F11, KEYBOARD_F12,
};

/** テンキーの印。テンキーは KEYBOARD_KP | 文字 で返す */
#define KEYBOARD_KP (0x200)

/**
 * @brief キーボードを使えるようにする
 *
 * platform_init の後に呼ぶ。
 */
void keyboard_init(void);

/**
 * @brief 押されたキーを 1 つ取り出す (待たない)
 * @return 文字 (ASCII)、KEYBOARD_ の値、KEYBOARD_KP | 文字 のどれか。なければ -1
 */
int keyboard_getc(void);

/** 文字の配列 */
enum {
    KEYBOARD_LAYOUT_US = 1,             /**< US 配列 (起動したときの配列) */
    KEYBOARD_LAYOUT_JIS,                /**< JIS 配列 */
};

/**
 * @brief 文字の配列を切り替える
 * @param id KEYBOARD_LAYOUT_ の値
 * @return 0。知らない値なら何も変えずに -1
 */
int keyboard_set_layout(int id);

/** @brief 今の配列 (KEYBOARD_LAYOUT_ の値) */
int keyboard_layout(void);

/** キーを押した、または離したこと */
struct keyboard_event {
    int code;                           /**< 機種のキーコード */
    int up;                             /**< 1 = 離した、0 = 押した */
    int c;                              /**< 押したときの文字 (keyboard_getc と同じ値)。文字にならなければ -1 */
};

/**
 * @brief キーを押した、または離したことを 1 つ取り出す (待たない。調査用)
 *
 * keyboard_getc と同じ待ち行列から取り出すので、ここで取り出したキーは keyboard_getc では返らない。
 * 繰り返しは作らない。
 * @param e 結果
 * @return 1。なければ 0
 */
int keyboard_get_event(struct keyboard_event *e);

#endif
