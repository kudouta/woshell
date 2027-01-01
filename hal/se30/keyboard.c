/**
 * @file keyboard.c
 * @brief ADB のキーコードを文字にする (keyboard.h)。US 配列 (物理配列は ANSI) と JIS 配列
 *
 * ADB のキーボード (アドレス 2) は、押したときと離したときにキーコード (7 ビット。ビット 7 = 1 なら離した) を
 * R0 に入れて送ってくる。1 回の R0 は 2 バイトで、キー 2 つ分 (使わない方は $FF)。
 * adb.c が問い合わせて受け取った R0 を、割り込みの中で on_r0 に渡してくる。それを待ち行列に積む。
 * Caps Lock は機械的に固定されるキーで、固定したときに「押した」、外したときに「離した」が来る。
 * キーの繰り返しは ADB のキーボードにはないので、ここでタイマーを見て作る。
 *
 * 配列は、US の表を keymap に写し、違うキーだけを書き換えて作る。
 * JIS のキーボードだけにあるキー ($5D ¥、$5E ろ、$5F テンキーのコンマ) のコードは、
 * Apple の macOS の Events.h (kVK_JIS_...) による。実物のキーボードでは確かめていない。
 */
#include "keyboard.h"
#include "timer.h"
#include "adb_hw.h"

/* ADB のキーコード -> 文字 (Shift なし / あり)。0 = 文字にならないキー */
static const char us_plain[0x80] = {
    [0x00] = 'a', [0x01] = 's', [0x02] = 'd', [0x03] = 'f', [0x04] = 'h', [0x05] = 'g',
    [0x06] = 'z', [0x07] = 'x', [0x08] = 'c', [0x09] = 'v', [0x0B] = 'b', [0x0C] = 'q',
    [0x0D] = 'w', [0x0E] = 'e', [0x0F] = 'r', [0x10] = 'y', [0x11] = 't', [0x12] = '1',
    [0x13] = '2', [0x14] = '3', [0x15] = '4', [0x16] = '6', [0x17] = '5', [0x18] = '=',
    [0x19] = '9', [0x1A] = '7', [0x1B] = '-', [0x1C] = '8', [0x1D] = '0', [0x1E] = ']',
    [0x1F] = 'o', [0x20] = 'u', [0x21] = '[', [0x22] = 'i', [0x23] = 'p', [0x24] = '\r',
    [0x25] = 'l', [0x26] = 'j', [0x27] = '\'', [0x28] = 'k', [0x29] = ';', [0x2A] = '\\',
    [0x2B] = ',', [0x2C] = '/', [0x2D] = 'n', [0x2E] = 'm', [0x2F] = '.', [0x30] = '\t',
    [0x31] = ' ', [0x32] = '`', [0x33] = 0x7F, [0x35] = 0x1B,
    /* テンキー */
    [0x41] = '.', [0x43] = '*', [0x45] = '+', [0x4B] = '/', [0x4C] = '\r', [0x4E] = '-',
    [0x51] = '=', [0x52] = '0', [0x53] = '1', [0x54] = '2', [0x55] = '3', [0x56] = '4',
    [0x57] = '5', [0x58] = '6', [0x59] = '7', [0x5B] = '8', [0x5C] = '9',
};

static const char us_shifted[0x80] = {
    [0x00] = 'A', [0x01] = 'S', [0x02] = 'D', [0x03] = 'F', [0x04] = 'H', [0x05] = 'G',
    [0x06] = 'Z', [0x07] = 'X', [0x08] = 'C', [0x09] = 'V', [0x0B] = 'B', [0x0C] = 'Q',
    [0x0D] = 'W', [0x0E] = 'E', [0x0F] = 'R', [0x10] = 'Y', [0x11] = 'T', [0x12] = '!',
    [0x13] = '@', [0x14] = '#', [0x15] = '$', [0x16] = '^', [0x17] = '%', [0x18] = '+',
    [0x19] = '(', [0x1A] = '&', [0x1B] = '_', [0x1C] = '*', [0x1D] = ')', [0x1E] = '}',
    [0x1F] = 'O', [0x20] = 'U', [0x21] = '{', [0x22] = 'I', [0x23] = 'P', [0x24] = '\r',
    [0x25] = 'L', [0x26] = 'J', [0x27] = '"', [0x28] = 'K', [0x29] = ':', [0x2A] = '|',
    [0x2B] = '<', [0x2C] = '?', [0x2D] = 'N', [0x2E] = 'M', [0x2F] = '>', [0x30] = '\t',
    [0x31] = ' ', [0x32] = '~', [0x33] = 0x7F, [0x35] = 0x1B,
    [0x41] = '.', [0x43] = '*', [0x45] = '+', [0x4B] = '/', [0x4C] = '\r', [0x4E] = '-',
    [0x51] = '=', [0x52] = '0', [0x53] = '1', [0x54] = '2', [0x55] = '3', [0x56] = '4',
    [0x57] = '5', [0x58] = '6', [0x59] = '7', [0x5B] = '8', [0x5C] = '9',
};

/* JIS 配列で、US と違うキー */
static const struct { uint8_t code; char plain, shifted; } jis_keys[] = {
    { 0x13, '2', '"' },  { 0x16, '6', '&' },  { 0x1A, '7', '\'' }, { 0x1C, '8', '(' },
    { 0x19, '9', ')' },  { 0x1D, '0', '0' },  { 0x1B, '-', '=' },  { 0x18, '^', '~' },
    { 0x21, '@', '`' },  { 0x1E, '[', '{' },  { 0x29, ';', '+' },  { 0x27, ':', '*' },
    { 0x2A, ']', '}' },
    { 0x5D, '\\', '|' }, { 0x5E, '_', '_' },  { 0x5F, ',', ',' },
    /* MAME には $5D と $5E のキーがないので、F13 と F14 で代わりをする (hal/tools/se30/jis.cfg) */
    { 0x69, '\\', '|' }, { 0x6B, '\\', '_' },
};

static char keymap[2][0x80];            /* 今の配列 ([0] = Shift なし、[1] = あり) */
static int layout;

int keyboard_set_layout(int id)
{
    if (id != KEYBOARD_LAYOUT_US && id != KEYBOARD_LAYOUT_JIS)
        return -1;
    for (int i = 0; i < 0x80; i++) {
        keymap[0][i] = us_plain[i];
        keymap[1][i] = us_shifted[i];
    }
    if (id == KEYBOARD_LAYOUT_JIS) {
        for (unsigned i = 0; i < sizeof jis_keys / sizeof jis_keys[0]; i++) {
            keymap[0][jis_keys[i].code] = jis_keys[i].plain;
            keymap[1][jis_keys[i].code] = jis_keys[i].shifted;
        }
    }
    layout = id;
    return 0;
}

int keyboard_layout(void)
{
    return layout;
}

/* 修飾キー */
#define K_CONTROL (0x36)
#define K_SHIFT   (0x38)
#define K_CAPS    (0x39)
#define K_OPTION  (0x3A)
#define K_COMMAND (0x37)
#define K_RSHIFT  (0x7B)            /* 右の Shift (左右を分けて送る設定のとき) */
#define K_RCTRL   (0x7D)

/* 文字でないキー */
static int special(int code)
{
    switch (code) {
    case 0x3B: return KEYBOARD_LEFT;
    case 0x3C: return KEYBOARD_RIGHT;
    case 0x3D: return KEYBOARD_DOWN;
    case 0x3E: return KEYBOARD_UP;
    case 0x73: return KEYBOARD_HOME;
    case 0x77: return KEYBOARD_END;
    case 0x74: return KEYBOARD_PGUP;
    case 0x79: return KEYBOARD_PGDN;
    case 0x75: return KEYBOARD_DEL;
    case 0x72: return KEYBOARD_HELP;
    case 0x47: return KEYBOARD_CLEAR;
    case 0x7A: return KEYBOARD_F1;
    case 0x78: return KEYBOARD_F2;
    case 0x63: return KEYBOARD_F3;
    case 0x76: return KEYBOARD_F4;
    case 0x60: return KEYBOARD_F5;
    case 0x61: return KEYBOARD_F6;
    case 0x62: return KEYBOARD_F7;
    case 0x64: return KEYBOARD_F8;
    case 0x65: return KEYBOARD_F9;
    case 0x6D: return KEYBOARD_F10;
    case 0x67: return KEYBOARD_F11;
    case 0x6F: return KEYBOARD_F12;
    default:   return -1;
    }
}

#define REPEAT_DELAY (TIMER_HZ / 2)      /* 押してから繰り返し始めるまで (0.5 秒) */
#define REPEAT_RATE  (TIMER_HZ / 20)     /* 繰り返しの間隔 (1 秒に 20 回) */

static int shift, control, caps;
static int held = -1;                   /* 押し続けているキー (繰り返す) */
static uint32_t held_next;              /* 次に繰り返す時刻 */

/* キーのイベントの待ち行列 (積むのは割り込み, 取り出すのはメインの処理) */
#define KEY_UP_FLAG (0x80)              /* ビット 7: 1 = 離した, 0 = 押した */
#define EVQ_SIZE    (32u)
static volatile uint8_t evq[EVQ_SIZE];
static volatile uint32_t evq_head, evq_tail;

/* R0 を受け取った (割り込みの中) */
static void on_r0(int addr, const uint8_t *data, int len)
{
    (void)addr;
    for (int i = 0; i < len && i < 2; i++) {
        if (data[i] == 0xFF)                /* キーなし */
            continue;
        const uint32_t next = (evq_head + 1) % EVQ_SIZE;
        if (next == evq_tail)
            return;
        evq[evq_head] = data[i];
        evq_head = next;
    }
}

static int get_event(void)
{
    if (evq_tail == evq_head)
        return -1;
    const int v = evq[evq_tail];
    evq_tail = (evq_tail + 1) % EVQ_SIZE;
    return v;
}

void keyboard_init(void)
{
    keyboard_set_layout(KEYBOARD_LAYOUT_US);
    adb_set_handler(ADB_ADDR_KEYBOARD, on_r0);
    adb_start();
}

/* キーコードを文字にする (-1 = 文字にならない) */
static int translate(int code)
{
    int s = special(code);
    if (s >= 0)
        return s;
    int c = keymap[shift != 0][code];
    if (!c)
        return -1;
    if (code >= 0x41 && code <= 0x5C)   /* テンキー */
        return KEYBOARD_KP | c;
    if (caps && c >= 'a' && c <= 'z')
        c -= 'a' - 'A';
    else if (caps && shift && c >= 'A' && c <= 'Z')
        c += 'a' - 'A';
    if (control) {
        if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z')
            c = (c | 0x20) - 'a' + 1;   /* Control + 英字 = 1-26 */
        else if (c == '[')
            c = 0x1B;
    }
    return c;
}

int keyboard_get_event(struct keyboard_event *e)
{
    adb_watchdog();
    const int ev = get_event();
    if (ev < 0)
        return 0;
    e->code = ev & 0x7F;
    e->up = (ev & KEY_UP_FLAG) != 0;
    e->c = -1;
    switch (e->code) {
    case K_SHIFT: case K_RSHIFT:
        shift = !e->up;
        return 1;
    case K_CONTROL: case K_RCTRL:
        control = !e->up;
        return 1;
    case K_CAPS:
        caps = !e->up;
        return 1;
    case K_OPTION: case K_COMMAND:
        return 1;
    }
    if (!e->up)
        e->c = translate(e->code);
    else if (e->code == held)
        held = -1;
    return 1;
}

int keyboard_getc(void)
{
    struct keyboard_event e;
    while (keyboard_get_event(&e)) {
        if (e.c < 0)
            continue;
        held = e.code;
        held_next = timer_now() + REPEAT_DELAY;
        return e.c;
    }
    /* 押し続けているキーの繰り返し */
    if (held >= 0 && (int32_t)(timer_now() - held_next) >= 0) {
        held_next = timer_now() + REPEAT_RATE;   /* 長く呼ばれなかったときに、まとめて繰り返さない */
        return translate(held);
    }
    return -1;
}
