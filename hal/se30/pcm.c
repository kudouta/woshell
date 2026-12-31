/**
 * @file pcm.c
 * @brief ASC で録音した音 (PCM) を鳴らす (pcm.h)
 *
 * ASC は 8 ビットで約 22kHz なので、割り込みの中で直しながら FIFO に書く。
 *   ビット数: 上位の 8 ビットだけを使う。
 *   速さ: 元の速さが 11,025Hz の倍数なら ASC を 22,050Hz に、ほかは 22,254.5Hz にし、元の位置を一定の幅で進める。
 *         元のほうが 2 倍以上速いときは、続く 2 つの平均を出す (間を飛ばすだけだと、高い音が雑音になる)。
 */
#include "pcm.h"
#include "asc.h"
#include "machine.h"

#define TAIL (1024u)                    /* 終わりの後に書く無音。FIFO に残った音が鳴り終わるまで待つため */

static const uint8_t *volatile pos;     /* 次のサンプルの上位バイト */
static const uint8_t *end;
static uint32_t frame;                  /* 1 フレームのバイト数 */
static uint32_t right;                  /* 左から右のサンプルまでのバイト数 */
static uint32_t step_bytes, step_frac, phase;   /* 1 回に進むバイト数と、その端数 (2^32 = 1 フレーム) */
static uint8_t flip;                    /* 符号付きを符号なしに直す値 */
static volatile uint32_t tail;          /* 残りの無音の数。0 = 鳴らしていない */

/* n 個作る。st と avg は定数で渡し、4 通りの短いループにする */
static inline __attribute__((always_inline)) void run(volatile uint8_t *fa, volatile uint8_t *fb,
                                                      uint32_t n, int st, int avg)
{
    const uint8_t *p = pos;
    const uint8_t *const e = end;
    const uint32_t fr = frame, r = right, sb = step_bytes, sf = step_frac;
    const uint8_t x = flip;
    uint32_t ph = phase;
    while (n && p < e) {
        const uint8_t *const q = avg && (uint32_t)(e - p) > fr ? p + fr : p;
        uint32_t a = p[0] ^ x;
        if (avg)
            a = (a + (uint32_t)(q[0] ^ x)) >> 1;
        if (st) {
            uint32_t b = p[r] ^ x;
            if (avg)
                b = (b + (uint32_t)(q[r] ^ x)) >> 1;
            *fa = (uint8_t)b;           /* A が右、B が左 */
            *fb = (uint8_t)a;
        } else {
            *fa = (uint8_t)a;
        }
        const uint32_t old = ph;
        ph += sf;
        uint32_t d = sb;
        if (ph < old)
            d += fr;
        p = d < (uint32_t)(e - p) ? p + d : e;
        n--;
    }
    pos = p;
    phase = ph;
    if (!n)
        return;
    tail = tail > n ? tail - n : 0;
    while (n--) {
        *fa = 0x80;
        *fb = 0x80;
    }
}

/* 割り込みの中で呼ばれる */
static void render(volatile uint8_t *fa, volatile uint8_t *fb, uint32_t n)
{
    const int avg = step_bytes >= 2 * frame;
    if (right) {
        if (avg)
            run(fa, fb, n, 1, 1);
        else
            run(fa, fb, n, 1, 0);
    } else {
        if (avg)
            run(fa, fb, n, 0, 1);
        else
            run(fa, fb, n, 0, 0);
    }
}

int pcm_play(const struct pcm *s)
{
    if ((s->bits != 8 && s->bits != 16 && s->bits != 24) || s->channels < 1 || s->channels > 2 ||
        s->rate < PCM_RATE_MIN || s->rate > PCM_RATE_MAX || !s->frames)
        return 0;
    pcm_stop();                         /* 前の音の割り込みを止めてから、値を入れ替える */
    const uint32_t bytes = s->bits / 8u;
    frame = bytes * s->channels;
    right = s->channels == 2 ? bytes : 0;
    pos = s->data + bytes - 1;
    end = s->data + s->frames * frame;
    flip = s->bits == 8 ? 0 : 0x80;
    /* 速さは 2 倍の値で計算する (22,254.5Hz の端数のため) */
    const int clock = s->rate % 11025u ? ASC_CLOCK_22254 : ASC_CLOCK_22050;
    const uint32_t out2 = clock == ASC_CLOCK_22050 ? 44100u : 44509u;
    step_bytes = s->rate * 2 / out2 * frame;
    step_frac = asc_fraction(s->rate * 2 % out2, out2);
    phase = 0;
    tail = TAIL;
    asc_play(render, clock, s->channels == 2);
    return 1;
}

int pcm_playing(void)
{
    return tail != 0;
}

void pcm_stop(void)
{
    asc_stop();
    tail = 0;
}

void pcm_set_volume(int volume)
{
    asc_set_volume(volume < 0 ? 0 : volume > PCM_VOLUME_MAX ? PCM_VOLUME_MAX : volume);
}

int pcm_volume(void)
{
    return asc_volume();
}

uint32_t pcm_underruns(void)
{
    return asc_underruns;
}

uint32_t pcm_max_us(void)
{
    return (uint32_t)((uint64_t)asc_irq_max_ticks * 1000000u / TIMER_HZ);
}
