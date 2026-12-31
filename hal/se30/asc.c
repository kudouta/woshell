/**
 * @file asc.c
 * @brief SE/30 の ASC (Apple Sound Chip) で PCM を鳴らす (汎用)
 *
 * ASC: VIA1 + $14000。$000-$3FF に書くと FIFO A, $400-$7FF は FIFO B の
 * 末尾に追加される。FIFO は 1024 サンプル。$804 (状態) を読むと割り込みが下がる。
 * アドレスは Apple の資料 (Guide to the Macintosh Family Hardware 2nd ed.) の図 3-6 (p.133) による
 * (Sound = $5001 4000、VIA1 = $5000 0000)。同じ資料の 13 章と表 4-20 に載っているのは、RAM が 1KB x 2
 * (または 512 バイト x 4) であること、22.255kHz と 44.1kHz、音量が 0-7、割り込みが VIA2 に入ることまでで、
 * レジスタ ($801, $803, $804, $806, $807) の使い方は載っていない。レジスタは実機で鳴らして確かめた。
 *
 * 実機で調べたこと (ascprobe, 2026-12-07、2026-12-12、2026-12-13。シリアルの記録、ライン出力の録音、画面の写真による):
 *   FIFO A は 1024 サンプル。満杯のときに書いた分は捨てられる (回り込まない)。
 *   空になると出力は $80 (中心) に戻る。最後の値のまま止まることも、くり返すこともない。
 *   FIFO のモードで $000-$3FF を読むと、FIFO A の今鳴らしている所の値が返る (取り出されない)。
 *   $801: 鳴らしている途中で 0 にすると一時停止する (FIFO の中身は残る)。1 に戻すと続きから鳴る。
 *   $802: ビット 1 = 0 でモノラル (A を左右の両方に出す。B は読み出さず、書いても鳴らない)。
 *         ビット 1 = 1 でステレオ (A が右、B が左)。ビット 0 = 1 で音が出ない (FIFO は読み出され続ける)。
 *         ビット 7 は書いた値が読めるだけで、FIFO が空になっても、あふれても変わらない (働きはわからない)。
 *         ROM が残す値は $80 で、モノラル。ここでは $802 に書かない
 *   $804 (読むと 0 に戻る。ビットが残っている間は割り込みの要求が出たまま (線は L のまま)):
 *         ビット 0 = FIFO A の量が 512 を下回った ($803 で FIFO を空にしたときも立つ)。
 *         ビット 1 = FIFO A が満杯。ビット 2 = FIFO B の量が 512 を下回った (ステレオのとき)。
 *         ビット 3 = FIFO B が満杯 (モノラルでは B は減らないので、1024 個目を書いたときに立つ)。
 *         鳴らし終えて空になったときは、どのビットも立たない
 *   割り込み: FIFO A が 512 を下回ると、VIA2 CB1 の立ち下がりでレベル 2 に入る (約 87 回/秒)。
 *         割り込みの中では、補充を終えてから $804 を読む。先に読むと、補充の間に立ったビットで割り込みの
 *         要求が出たままになり、次の割り込みが来ない。ステレオでは、B が 512 を下回ったときにも入る。
 *         鳴らし終えて FIFO が空になっても、割り込みは来ない。44.1kHz ($807 = 3) では、補充している間に
 *         ビット 0 (ステレオではビット 2 も) がもう一度立つことがあるので、ここでも補充を終えてから読む
 *   $806: 書けるのはビット 5-7 だけ (2-4 と 0-1 は書いても 0)。ビット 5-7 はライン出力の大きさも変える
 *         (0 でも無音にはならない)
 *   $807: 0 = 22,254.5Hz (15.6672MHz / 704), 2 = 約 22,050Hz, 3 = 約 44,100Hz (16.9344MHz / 768, / 384)。
 *         1 には決まったクロックがない (FIFO の位置は CPU がバスを動かすと不規則に進み、ウェーブテーブルの
 *         位相は進まない。2026-12-19)。ここでは 0 だけを使う
 *   $809: ASC がそのとき扱っている値が一瞬だけ見える (ほとんどの間は 0)。
 *   $80F: ビット 4-5 が ASC の動きに合わせて 00 と 30 を繰り返す (周期は測るたびに違い、決まらない。働きはわからない)。
 *         ビット 6 を立てると CPU の読み書き (RAM も) が壊れる (バスエラーか固まる)。ここでは $80F に書かない
 *
 * ウェーブテーブルのモード ($801 = 2。ここでは使わない。実機で調べたこと、2026-12-13):
 *   ボイスは 4 つ。ボイス n の表は RAM の n x $200 から 512 バイト。位相 $810 + 8n、増分 $814 + 8n (4 バイト、上位から)。
 *   位相の下 3 バイトは 1 サンプルごとに増分だけ進み、表の位置は位相のビット 15-23。
 *   周波数 = 増分 x 22,254.5 / 2^24 ($807 = 0)。表の値の間は補わない (端数は切り捨て)。
 *   4 ボイスは表の値 (符号なし) をそのまま足し、和の下の 8 ビットを出す。ボイスごとの中心は $20 にする ($80 だと割れる)。
 *   $802 のビット 1 でステレオ: ボイス 0、1 が右、2、3 が左 (ボイスごとの中心は $40)。$805 のビット 7 で無音。
 *   $805 のビット 0-3 はボイスごとのフラグで、そのボイスの位相が一周すると ASC が 0 にする (2026-12-20)
 *
 * FIFO の補充: FIFO にどれだけ残っているかを時間から計算し、目標 (ASC_TARGET) に足りない分だけ書く。
 * ASC は 15.6672MHz / 704 (約 22,254Hz) で 1 サンプルずつ消費し、VIA のタイマーは 15.6672MHz / 20 なので、
 * タイマー 35.2 カウント (176/5) で 1 サンプル。状態レジスタのビットだけを頼りに 512 サンプルずつ書くと、
 * 実機では FIFO があふれてサンプルが捨てられ、音が短くなったり乱れたりした。
 * ASC の割り込み (FIFO が半分になった合図) が来たら、残りを 512 とみなして計算を合わせ直す
 * (MAME は 22,257Hz で、実機とわずかにずれるため)。
 * ただし $804 のビット 0 は、ゆっくり書いて 512 を超えたときにも立つ (実機)。合わせ直すのは、
 * 割り込み (減って 512 を下回ったとき) から呼ばれたときだけにする。
 */
#include "asc.h"
#include "via.h"

/* ASC のレジスタ */
#define ASC_FIFO_A      (0x000)
#define ASC_FIFO_B      (0x400)
#define ASC_MODE        (0x801)
#define ASC_FIFO_MODE   (0x803)
#define ASC_FIFO_STAT   (0x804)
#define ASC_VOLUME      (0x806)     /* ビット 5-7 = 音量 (0-7)。ほかのビットは書いても残らない (実機) */
#define ASC_CLOCK       (0x807)

#define FIFO_HALF       (0x200)
#define ASC_TARGET      (768)       /* FIFO に残しておくサンプル数 (FIFO は 1024) */

static volatile uint8_t *asc;
static asc_render_fn render;
static uint8_t volume;

/* FIFO の残りを計算するための、書いたサンプル数と再生されたサンプル数 */
static uint32_t written, played, frac, last_clock;

volatile uint16_t asc_irq_max_ticks;
volatile uint32_t asc_irq_total_ticks;

void asc_set_volume(int v)
{
    volume = (uint8_t)(v & 7);
    asc[ASC_VOLUME] = (uint8_t)(volume << 5 | 7 << 2);
}

int asc_volume(void)
{
    return volume;
}

void asc_init(asc_render_fn fn, int v)
{
    asc = via_1 + 0x14000;
    render = fn;

    /* 音量。ふだんは Mac OS のサウンドの処理が設定するので、ROM が起動音のあとに残した値のままだと
       鳴らないことがある (実機で確認した。MAME は音量を再現していない) */
    asc_set_volume(v);

    asc[ASC_MODE] = 1;                  /* FIFO モード */
    asc[ASC_CLOCK] = 0;                 /* 15.6672MHz / 704 = 約 22,254Hz (資料では 22.255kHz) */
    asc[ASC_FIFO_MODE] = 0x80;          /* FIFO を空にする */
    asc[ASC_FIFO_MODE] = 0x00;

    /* 無音で満たしておく。以後、FIFO の残りを時間から計算して補充する */
    for (int i = 0; i < 0x3FF; i++) {
        asc[ASC_FIFO_A] = 0x80;
        asc[ASC_FIFO_B] = 0x80;
    }
    written = 0x3FF;
    played = 0;
    frac = 0;
    last_clock = via_clock();

    /* 状態レジスタを読んで割り込み信号を戻しておく。
       ASC の割り込み (VIA2 CB1) は使わず、垂直同期の割り込み (約 16.7ms ごと) から asc_poll で補充する
       (beep.c)。FIFO は約 46ms 分あるので間に合う */
    (void)asc[ASC_FIFO_STAT];
}

static void fill(int resync)
{
    uint16_t t0 = via_timer();
    uint8_t stat = asc[ASC_FIFO_STAT];  /* 読むと割り込みが下がる */
    uint32_t now = via_clock();
    frac += (now - last_clock) * 5;
    last_clock = now;
    played += frac / 176;
    frac %= 176;
    if (resync && (stat & 0x01))
        written = played + FIFO_HALF;
    int32_t level = (int32_t)(written - played);
    if (level < 0) {                    /* 補充が間に合わず空になっていた */
        written = played;
        level = 0;
    }
    int32_t want = ASC_TARGET - level;
    if (want < 128)
        return;                         /* まだ足りている (少しずつ書くと呼び出しの手間が増える) */
    render(asc + ASC_FIFO_A, asc + ASC_FIFO_B, (uint32_t)want);
    written += (uint32_t)want;
    uint16_t t = via_timer_since(t0);
    if (t > asc_irq_max_ticks)
        asc_irq_max_ticks = t;
    asc_irq_total_ticks += t;
}

void asc_irq(void)
{
    fill(1);
}

void asc_poll(void)
{
    fill(0);
}
