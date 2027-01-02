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
 *         ROM が残す値は $80 で、モノラル。ここではステレオのときだけ $02 を書き、後で戻す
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
 *         位相は進まない。2026-12-19)。ここでは 0 と 2 を使う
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
 * FIFO の補充: 垂直同期の割り込み (約 16.7ms ごと) から asc_poll を呼び、FIFO の残りを時間から計算して、
 * 目標 (ASC_TARGET) に足りない分だけ書く。タイマーは 15.6672MHz / 20 なので、1 サンプルは $807 = 0 で
 * 176/5 = 35.2 カウント、2 で 26112/735 = 約 35.5 カウント。状態レジスタのビットだけを頼りに 512 サンプルずつ書くと、
 * 実機では FIFO があふれてサンプルが捨てられ、音が短くなったり乱れたりした。
 * $807 = 2 のクロック (16.9344MHz) はタイマーのクロックと別なので、長く鳴らすと計算が少しずつずれる。
 * そこで、次の垂直同期のときに残りがちょうど 512 くらいになる目標にし、$804 のビット 0 (512 を下回った) と
 * 計算を比べて合わせ直す。ビット 0 は、書いて 512 を超えたときにも立つので、書いた後で $804 を読んで消しておく。
 *
 * 補充は 44.1kHz のステレオで約 4ms かかる。その間レベル 1 の割り込みを待たせると、ADB の受信が乱れて
 * 打った文字が化ける (MAME で確認)。そこで、補充の間はほかの割り込みを受け付ける (実機でも、再生中に正しく打てる)。
 */
#include "asc.h"
#include "irq.h"
#include "via.h"

/* ASC のレジスタ */
#define ASC_FIFO_A      (0x000)
#define ASC_FIFO_B      (0x400)
#define ASC_MODE        (0x801)
#define ASC_CONTROL     (0x802)     /* ビット 1 = 1 でステレオ */
#define ASC_FIFO_MODE   (0x803)
#define ASC_FIFO_STAT   (0x804)
#define ASC_VOLUME      (0x806)     /* ビット 5-7 = 音量 (0-7)。ほかのビットは書いても残らない (実機) */
#define ASC_CLOCK       (0x807)

#define FIFO_HALF       (512)
#define FIFO_TRUST      (64)        /* 計算のずれとみなす大きさ (サンプル)。これより大きい差は、計算のほうを信じる */
#define ASC_TARGET      (882)       /* 補充した後のサンプル数。垂直同期 1 回で約 370 減り、次には約 512 になる */
#define CLOCK_MAX       (100000)    /* 1 回に数える時間の上限 (VIA のカウント)。FIFO はとっくに空になっている */

static volatile uint8_t *asc;
static asc_render_fn idle_render;   /* asc_init で渡された関数 */
static asc_render_fn render;        /* 今の関数 */
static uint8_t volume;
static uint8_t mono;                /* ROM が残した $802 の値 (モノラル) */
static uint8_t stereo;

/* 1 サンプルの時間 = tick_num / tick_den (VIA のカウント) */
static uint32_t tick_num, tick_den;
/* FIFO の残りを計算するための値 */
static int32_t level;
static uint32_t frac, last_clock;
static volatile uint8_t busy;      /* 補充の途中 (次の垂直同期が重なって入ったら、何もせずに戻る) */

volatile uint16_t asc_irq_max_ticks;
volatile uint32_t asc_irq_total_ticks;
volatile uint32_t asc_underruns;

void asc_set_volume(int v)
{
    volume = (uint8_t)(v & 7);
    asc[ASC_VOLUME] = (uint8_t)(volume << 5 | 7 << 2);
}

int asc_volume(void)
{
    return volume;
}

/* FIFO を空にし、無音で満たして鳴らし始める。割り込みをマスクして呼ぶ */
static void start(asc_render_fn fn, int clock, int st)
{
    render = fn;
    asc[ASC_MODE] = 1;                  /* FIFO モード */
    asc[ASC_CLOCK] = (uint8_t)clock;
    if (clock == ASC_CLOCK_22050) {
        tick_num = 26112;
        tick_den = 735;
    } else {
        tick_num = 176;
        tick_den = 5;
    }
    if (st != stereo) {
        asc[ASC_CONTROL] = st ? 0x02 : mono;
        stereo = (uint8_t)st;
    }
    asc[ASC_FIFO_MODE] = 0x80;          /* FIFO を空にする */
    asc[ASC_FIFO_MODE] = 0x00;
    for (int i = 0; i < 0x3FF; i++) {
        asc[ASC_FIFO_A] = 0x80;
        asc[ASC_FIFO_B] = 0x80;
    }
    level = 0x3FF;
    frac = 0;
    last_clock = via_clock();
    (void)asc[ASC_FIFO_STAT];           /* 読んで状態のビットと割り込みの要求を消す */
}

void asc_init(asc_render_fn fn, int v)
{
    asc = via_1 + 0x14000;
    idle_render = fn;
    mono = asc[ASC_CONTROL];

    /* 音量。ふだんは Mac OS のサウンドの処理が設定するので、ROM が起動音のあとに残した値のままだと
       鳴らないことがある (実機で確認した。MAME は音量を再現していない) */
    asc_set_volume(v);
    const uint16_t sr = irq_disable();
    start(fn, ASC_CLOCK_22254, 0);
    irq_restore(sr);
}

void asc_play(asc_render_fn fn, int clock, int st)
{
    const uint16_t sr = irq_disable();
    asc_underruns = 0;
    asc_irq_max_ticks = 0;
    start(fn, clock, st);
    irq_restore(sr);
}

void asc_stop(void)
{
    const uint16_t sr = irq_disable();
    busy = 0;                           /* 補充の途中で例外が起きて、戻ってこなかったときのため */
    if (render != idle_render)
        start(idle_render, ASC_CLOCK_22254, 0);
    irq_restore(sr);
}

void asc_poll(void)
{
    if (busy)
        return;
    const uint16_t t0 = via_timer();
    const uint32_t now = via_clock();
    const uint8_t stat = asc[ASC_FIFO_STAT];
    uint32_t dt = now - last_clock;
    if (dt > CLOCK_MAX)
        dt = CLOCK_MAX;
    last_clock = now;
    frac += dt * tick_den;
    level -= (int32_t)(frac / tick_num);
    frac %= tick_num;
    if (level < 0) {                    /* 補充が間に合わず空になっていた */
        level = 0;
        asc_underruns++;
    }
    if ((stat & 0x01) && level >= FIFO_HALF)
        level = FIFO_HALF - 1;          /* 計算より早く減っていた */
    else if (!(stat & 0x01) && level < FIFO_HALF && level >= FIFO_HALF - FIFO_TRUST)
        level = FIFO_HALF;              /* 計算より遅く減っていた */
    const int32_t want = ASC_TARGET - level;
    if (want < 128)
        return;                         /* まだ足りている (少しずつ書くと呼び出しの手間が増える) */
    busy = 1;
    const uint16_t sr = irq_allow();
    render(asc + ASC_FIFO_A, asc + ASC_FIFO_B, (uint32_t)want);
    irq_restore(sr);
    busy = 0;
    level += want;
    (void)asc[ASC_FIFO_STAT];           /* 書いて 512 を超えたときに立ったビットを消す */
    const uint16_t t = via_timer_since(t0);
    if (t > asc_irq_max_ticks)
        asc_irq_max_ticks = t;
    asc_irq_total_ticks += t;
}
