/**
 * @file ramscan.c
 * @brief 物理 RAM がどこにあるかを調べる (platform_ram_scan, platform.h。調査用)
 *
 * 24 ビットのモードでは、ROM の変換テーブルが RAM を 8MB の窓 (論理アドレス $000000-$7FFFFF) にしか割り当てないので、
 * それより先の物理 RAM は見えない。そこで CPU のトランスペアレント変換の範囲 (cpu_phys_window) を一時的に使い、
 * 物理アドレスを直接読み書きして調べる。32 ビットのモードでも、同じ方法で調べられる。
 *
 * 調べ方 (1MB のブロックごと。各ブロックの先頭から PROBE_OFFSET の 2 語だけを使う。
 * ブロック 0 とそのミラーでも、ローメモリ変数や woshell と重ならない位置にしてある):
 *   1. あるか: 元の値を覚えて、決まった模様を書いて読み戻す (間に隣の語へ別の値を書き、読み戻しが
 *      バスに残った値でないようにする)。2 つの模様とも読み戻せたら RAM がある。元の値に戻す
 *   2. ミラー: RAM が、ブロックの数より小さい間隔で繰り返して見えていることがある (同じ RAM が別のアドレスにも見える)。
 *      RAM のあるブロックに番号入りの目印を上のアドレスから順に書き、読み戻す。読み戻したブロックにほかのブロックの目印が見えたら、
 *      読み戻したブロックは、その目印を書いたブロックのミラー。ROM が見つけた RAM (MemTop まで) のブロックにも目印を書いて比べる。
 *      最後に、書いたのと逆の順で元の値に戻す (ミラーで同じ場所に何度も書いても、元の値に戻る)
 * 調べている間は割り込みをマスクする。RAM のないアドレスでバスエラーになったときや割り込みボタンが押されたときは、
 * 窓を閉じて画面を元に戻してから (close_all)、woshell のプロンプトに戻る。
 *
 * 画面の帯: 触る直前のブロックを、画面の下に描く (1MB = 4 ドット、128MB で画面の幅。それより上は描かない)。
 * 途中で止まっても、帯の先を見れば、どこで止まったかがわかる。帯は上から順に、RAM があるか (左から右へ)、
 * 目印を書く (右から左へ)、目印を読む、元に戻す (どちらも左から右へ)。
 */
#include "ramscan.h"
#include "addr32.h"
#include "platform.h"
#include "cpu.h"
#include "irq.h"
#include "mac.h"
#include "trap.h"
#include "fmt.h"

#define BLOCK          (RAMSCAN_BLOCK)
#define PROBE_OFFSET   (0xF0000u)
#define RAM_SPACE_END  (0x40000000u)    /* SE/30 の RAM の空間 (物理 $00000000-$3FFFFFFF) */
#define MAX_BLOCKS     (RAM_SPACE_END / BLOCK)
#define PAT1           (0x5A5AA5A5u)
#define PAT2           (0xA5A55A5Au)
#define TAG            (0xC0DE0000u)

#define ROW_WORDS      (VIDEO_W / 32)
#define BAR_ROWS       (2)              /* 帯 1 本の高さ (ドット) */
#define BAR_LINES      (4 * BAR_ROWS)
#define BAR_TOP        (VIDEO_H - BAR_LINES)

/* 調べている段階 (帯の番号) */
enum { PHASE_PROBE, PHASE_TAG, PHASE_READ, PHASE_RESTORE };

extern char __stack_top[];              /* stage2.ld: woshell が使う RAM の終わり */

static uint8_t present[MAX_BLOCKS];
static int16_t alias_of[MAX_BLOCKS];    /* ミラーの元のブロック (-1 = なし) */
static uint32_t saved[MAX_BLOCKS];
static void (*open_paddr)(uint32_t paddr);
static uint32_t window_top;
static uint32_t bar_screen;             /* 帯を描く画面の先頭 (0 = 描いていない) */
static uint32_t bar_saved[BAR_LINES][ROW_WORDS];

int ramscan_fits(void)
{
    return (uint32_t)__stack_top <= PROBE_OFFSET;
}

int ramscan_ready(void)
{
    if (ramscan_fits())
        return 1;
    printf("woshell is too big for this test (ends at %08x)\n", (unsigned)(uint32_t)__stack_top);
    return 0;
}

/* ---- 帯 ---- */

static volatile uint32_t *bar_line(uint32_t screen, int line)
{
    return (volatile uint32_t *)(screen + (uint32_t)(BAR_TOP + line) * ScreenRow);
}

void ramscan_bar_open(uint32_t screen)
{
    for (int y = 0; y < BAR_LINES; y++)
        for (int w = 0; w < ROW_WORDS; w++) {
            bar_saved[y][w] = bar_line(screen, y)[w];
            bar_line(screen, y)[w] = 0;
        }
    bar_screen = screen;
}

void ramscan_bar_close(uint32_t screen)
{
    if (!bar_screen)
        return;
    for (int y = 0; y < BAR_LINES; y++)
        for (int w = 0; w < ROW_WORDS; w++)
            bar_line(screen, y)[w] = bar_saved[y][w];
    bar_screen = 0;
}

static void bar_draw(int phase, uint32_t blk)
{
    if (!bar_screen || blk >= VIDEO_W / 4)
        return;
    for (int r = 0; r < BAR_ROWS; r++)
        bar_line(bar_screen, phase * BAR_ROWS + r)[blk / 8] |= 0xF0000000u >> (4 * (blk % 8));
}

/* ---- 調べる ---- */

/* 物理アドレスが見えるようにする (上位 8 ビットが変わったときだけ設定し直す) */
static void open_window(uint32_t paddr)
{
    if ((paddr >> 24) != window_top) {
        cpu_phys_window(paddr);
        window_top = paddr >> 24;
    }
}

static volatile uint32_t *open_block(int phase, uint32_t blk)
{
    const uint32_t paddr = blk * BLOCK + PROBE_OFFSET;
    bar_draw(phase, blk);
    if (open_paddr)
        open_paddr(paddr);
    return (volatile uint32_t *)paddr;
}

/* ブロックに RAM があるか */
static int probe(uint32_t blk)
{
    volatile uint32_t *p = open_block(PHASE_PROBE, blk);
    const uint32_t s0 = p[0], s1 = p[1];
    p[0] = PAT1;
    p[1] = 0;
    const uint32_t v1 = p[0];
    p[0] = PAT2;
    p[1] = 0xFFFFFFFFu;
    const uint32_t v2 = p[0];
    p[0] = s0;
    p[1] = s1;
    return v1 == PAT1 && v2 == PAT2;
}

/* 範囲 [b, e) を 1 行で出す。ミラーなら、元になっているブロックの範囲 [src_lo, src_hi] も出す */
static void print_run(uint32_t b, uint32_t e, int kind, int src_lo, int src_hi)
{
    printf("  %08x-%08x %5u MB  ", (unsigned)(b * BLOCK), (unsigned)(e * BLOCK - 1), (unsigned)(e - b));
    if (kind == 0)
        printf("no RAM\n");
    else if (kind == 1)
        printf("RAM\n");
    else
        printf("mirror of %08x-%08x\n", (unsigned)(src_lo * BLOCK), (unsigned)((src_hi + 1) * BLOCK - 1));
}

void ramscan_run(uint32_t b0, uint32_t b1, uint32_t used, void (*open)(uint32_t paddr))
{
    open_paddr = open;
    /* 1. あるか */
    for (uint32_t b = b0; b < b1; b++) {
        present[b] = (uint8_t)probe(b);
        alias_of[b] = -1;
    }
    /* 2. ミラー: 目印を上のアドレスから順に書く (いちばん低いアドレスの目印が残る) */
    for (uint32_t b = b1; b-- > 0; ) {
        if (b >= b0 ? !present[b] : b >= used)
            continue;
        volatile uint32_t *p = open_block(PHASE_TAG, b);
        saved[b] = *p;
        *p = TAG | b;
    }
    for (uint32_t b = b0; b < b1; b++) {
        if (!present[b])
            continue;
        const uint32_t v = *open_block(PHASE_READ, b);
        if (v != (TAG | b) && (v & 0xFFFF0000u) == TAG && (v & 0xFFFFu) < b)
            alias_of[b] = (int16_t)(v & 0xFFFFu);
    }
    /* 書いたのと逆の順 (下のアドレスから) で元に戻す */
    for (uint32_t b = 0; b < b1; b++) {
        if (b >= b0 ? !present[b] : b >= used)
            continue;
        *open_block(PHASE_RESTORE, b) = saved[b];
    }
}

int ramscan_is_ram(uint32_t b)
{
    return present[b] && alias_of[b] < 0;
}

uint32_t ramscan_print(uint32_t b0, uint32_t b1)
{
    /* 同じ種類が続く範囲を 1 行に。ミラーは元の範囲もまとめる */
    uint32_t total = 0;
    uint32_t run_b = b0;
    int run_kind = -1, src_lo = 0, src_hi = 0;
    for (uint32_t b = b0; b <= b1; b++) {
        int kind = 0;
        if (b < b1) {
            kind = !present[b] ? 0 : alias_of[b] < 0 ? 1 : 2;
            if (kind == 1)
                total++;
        }
        if (b == b1 || kind != run_kind) {
            if (run_kind >= 0)
                print_run(run_b, b, run_kind, src_lo, src_hi);
            run_b = b;
            run_kind = kind;
            src_lo = src_hi = (b < b1 && kind == 2) ? alias_of[b] : 0;
        } else if (kind == 2) {
            if (alias_of[b] < src_lo)
                src_lo = alias_of[b];
            if (alias_of[b] > src_hi)
                src_hi = alias_of[b];
        }
    }
    return total;
}

/* 窓を閉じて、画面を元に戻す (調べ終えたときと、例外が起きたとき) */
static void close_all(void)
{
    cpu_phys_window_off();
    ramscan_bar_close(ScrnBase);
}

void platform_ram_scan(uint32_t start, uint32_t end)
{
    /* 24 ビットのモードでは、ROM が見つけた RAM の次から調べる。32 ビットのモードでは RAM の範囲が ROM の見つけた形と違うので、
       先頭から調べる。start より下の RAM は、使える範囲の一覧 (addr32.c) の分があるとみなす */
    const int on32 = ADDR32_IS_ON;
    uint32_t in_use = MemTop, below = 0, base, size;
    if (on32)
        platform_ram_region(0, &base, &in_use);
    if (start == 0 && !on32)
        start = in_use;
    start = (start + BLOCK - 1) & ~(BLOCK - 1);
    if (end == 0)
        end = RAMSCAN_BANKS_END;
    if (end > RAM_SPACE_END)
        end = RAM_SPACE_END;
    if (start >= end) {
        printf("nothing to scan\n");
        return;
    }
    if (!ramscan_ready())
        return;
    const uint32_t b0 = start / BLOCK, b1 = end / BLOCK, used = (in_use + BLOCK - 1) / BLOCK;
    printf("RAM found by the ROM (MemTop): %08x (%u KB), usable up to BufPtr %08x\n",
           (unsigned)MemTop, (unsigned)(MemTop >> 10), (unsigned)BufPtr);
    printf("scanning physical %08x-%08x by 1MB...\n", (unsigned)start, (unsigned)(end - 1));

    const uint16_t sr = irq_disable();
    window_top = 0xFFFFFFFFu;

    trap_set_cleanup(close_all);
    ramscan_bar_open(ScrnBase);
    ramscan_run(b0, b1, used, open_window);
    trap_set_cleanup(0);
    close_all();
    irq_restore(sr);

    const uint32_t total = ramscan_print(b0, b1);
    if (on32) {
        for (int i = 0; platform_ram_region(i, &base, &size); i++)
            if (base < start)
                below += start - base < size ? start - base : size;
    } else {
        below = start < in_use ? start : in_use;
    }
    printf("RAM above %08x: %u MB (mirrors not counted), about %u MB in total\n",
           (unsigned)start, (unsigned)total, (unsigned)(total + (below >> 20)));
}
