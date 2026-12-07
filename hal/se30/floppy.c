/**
 * @file floppy.c
 * @brief SE/30 の SWIM と Apple の 3.5 インチドライブ (floppy.h。調査用)
 *
 * 出典 (MAME のソースは使っていない):
 *   - SWIM: Apple の社内資料 "SWIM Chip User's Reference" Rev 1.5 (1988)。
 *     https://archive.org/details/SWIMDesignDocs にある。IWM モードの 16 本の線、状態のバイト、
 *     ISM モードのレジスターと、ISM から IWM への戻し方はこれによる。
 *     ソニーのドライブの機種では、SENSE の入力は RDDATA につないであり、ドライブの状態を読める。
 *   - アドレス: ローメモリ変数 IWM ($01E0)。NetBSD/mac68k (iwm_fd.c) は SE/30 の仲間 (Mac II の分類) を
 *     I/O の先頭 $50F00000 + $16000 としている。実機では、ローメモリ変数の値もこれと同じだった (2026-12-05)
 *   - ドライブのレジスターの番号と意味: NetBSD/mac68k (iwmreg.h。Inside Macintosh III-34〜44 による) と
 *     Linux (drivers/block/swim.c) の表が一致したもの。番号 5 と D は Linux だけ (SuperDrive 用)
 *
 * IWM モードの線 (先頭から $200 おき。そのアドレスを読むだけで切り替わる):
 *   PH0〜PH3 の L/H、ドライブの選択 (MotorOn) のオフ/オン、内蔵/外付け、Q6 (L6) の L/H、Q7 (L7) の L/H。
 *   L7 = 0, L6 = 1 で読むと状態のバイト。IWM モードでは、これらのアドレスに書き込まない
 *   (例外は floppy_init でモードを調べるときの書き込みだけ。先に L7 = 0 にするので、IWM のレジスターには入らない)。
 * SEL は SWIM の外で、VIA1 ポート A のビット 5。
 */
#include "floppy.h"
#include "via.h"
#include "irq.h"
#include "mac.h"
#include "timer.h"

/* NetBSD の値から出した SE/30 の先頭 (ローメモリ変数が 0 のときに使う) */
#define IWM_EXPECTED (0x50F16000u)

/* IWM モードの線 */
enum {
    IWM_PH0L = 0x0000, IWM_PH0H = 0x0200, IWM_PH1L = 0x0400, IWM_PH1H = 0x0600,
    IWM_PH2L = 0x0800, IWM_PH2H = 0x0A00, IWM_PH3L = 0x0C00, IWM_PH3H = 0x0E00,
    IWM_MTROFF = 0x1000, IWM_MTRON = 0x1200, IWM_INT = 0x1400, IWM_EXT = 0x1600,
    IWM_Q6L = 0x1800, IWM_Q6H = 0x1A00, IWM_Q7L = 0x1C00, IWM_Q7H = 0x1E00,
};

/* ISM モードのレジスター (番号 A3..A0 x $200。A3 = 0 が書き込み、1 が読み出し) */
enum {
    ISM_W_PHASE  = 0x0800,  /* 0100: PH の向き (ビット 4-7) と値 (ビット 0-3) */
    ISM_W_ZEROES = 0x0C00,  /* 0110: モードのレジスターの、1 にしたビットを 0 にする */
    ISM_R_PHASE  = 0x1800,  /* 1100 */
};

/* ISM のモードのレジスター */
#define ISM_MODE_ENBL1   (0x02)
#define ISM_MODE_ENBL2   (0x04)
#define ISM_MODE_ACTION  (0x08)
#define ISM_MODE_ISM     (0x40)     /* 0 にすると IWM モードに戻る */
#define ISM_MODE_MOTORON (0x80)

#define VIA_PA_SEL (0x20)           /* VIA1 ポート A ビット 5 = SEL (vHeadSel) */

static volatile uint8_t *iwm;

/* その線のアドレスを読む (読むだけで線が切り替わる) */
static inline uint8_t touch(uint32_t line)
{
    return iwm[line];
}

/* ISM モードかを調べる: ISM の PHASE に書いた値が読み戻せるか (IWM モードでは読み戻せない) */
static int is_ism(void)
{
    static const uint8_t pattern[] = { 0xF5, 0xF6, 0xF7 };
    (void)touch(IWM_Q7L);           /* L7 = 0 にしておく (ISM では状態の読み出しになるだけ) */
    for (unsigned i = 0; i < sizeof pattern; i++) {
        iwm[ISM_W_PHASE] = pattern[i];
        if (iwm[ISM_R_PHASE] != pattern[i])
            return 0;
    }
    return 1;
}

int floppy_init(void)
{
    uint32_t base = floppy_base(1);
    iwm = (volatile uint8_t *)(base ? base : IWM_EXPECTED);

    uint16_t sr = irq_disable();
    int switched = 0;
    if (is_ism()) {
        /* 資料の手順: 動作とドライブの選択を止めてから、ISM のビットを 0 にする。
           戻ったら、まず L7 (と L6) を 0 にして書き込みの状態から抜ける */
        iwm[ISM_W_ZEROES] = ISM_MODE_ACTION;
        iwm[ISM_W_ZEROES] = ISM_MODE_MOTORON | ISM_MODE_ENBL1 | ISM_MODE_ENBL2;
        iwm[ISM_W_ZEROES] = ISM_MODE_ISM;
        switched = 1;
    }
    (void)touch(IWM_Q7L);
    (void)touch(IWM_Q6L);
    (void)touch(IWM_PH3L);
    irq_restore(sr);
    return switched;
}

uint32_t floppy_base(int from_rom)
{
    if (from_rom)
        return MAC_LOWMEM_L(0x01E0);    /* ローメモリ変数 IWM */
    return (uint32_t)iwm;
}

void floppy_select(int drive)
{
    (void)touch(drive ? IWM_EXT : IWM_INT);
    (void)touch(IWM_MTRON);
}

void floppy_deselect(void)
{
    (void)touch(IWM_MTROFF);
}

/* レジスターの番号を出す。PH3 は L のまま。SEL を変える前に PH0 = PH1 = 1、PH2 = 0 (番号 3 か B) にして、
   途中で別のコマンドの番号を通らないようにする (Linux のドライバーと同じ順) */
static void select_reg(int reg)
{
    (void)touch(IWM_PH3L);
    (void)touch(IWM_PH0H);
    (void)touch(IWM_PH1H);
    (void)touch(IWM_PH2L);

    uint16_t sr = irq_disable();
    uint8_t a = via_r(via_1, VIA_ORA);
    via_w(via_1, VIA_ORA, (reg & 8) ? (a | VIA_PA_SEL) : (a & ~VIA_PA_SEL));
    irq_restore(sr);

    (void)touch((reg & 1) ? IWM_PH0H : IWM_PH0L);
    (void)touch((reg & 2) ? IWM_PH1H : IWM_PH1L);
    (void)touch((reg & 4) ? IWM_PH2H : IWM_PH2L);
}

uint8_t floppy_status(void)
{
    (void)touch(IWM_Q6H);           /* L6 = 1 */
    uint8_t s = touch(IWM_Q7L);     /* L7 = 0 で読むと状態 */
    (void)touch(IWM_Q6L);
    return s;
}

int floppy_sense_now(void)
{
    return floppy_status() >> 7;
}

int floppy_sense(int reg)
{
    select_reg(reg);
    floppy_delay_us(20);            /* Linux のドライバーは 10us 待って読む */
    return floppy_sense_now();
}

void floppy_command(int reg, uint32_t us)
{
    select_reg(reg);
    floppy_delay_us(2);
    (void)touch(IWM_PH3H);
    floppy_delay_us(us ? us : 10);
    (void)touch(IWM_PH3L);
}

const char *floppy_reg_name(int reg)
{
    static const char *const names[16] = {
        "step direction (L = in)",
        "stepping (L = yes)",
        "motor on (L = yes)",
        "-",
        "read data, head 0",
        "800K drive (L = yes, H = SuperDrive)",
        "single-sided (L = yes)",
        "drive present (L = yes)",
        "disk in (L = yes)",
        "write protected (L = yes)",
        "track 0 (L = yes)",
        "tach (60 pulses/rev)",
        "read data, head 1",
        "GCR/MFM mode (SuperDrive)",
        "ready (L = yes)",
        "HD disk (L = yes)",
    };
    return names[reg & 15];
}

const char *floppy_cmd_name(int reg)
{
    static const char *const names[16] = {
        "direction in", "step", "motor on", "-",
        "direction out", "-", "motor off", "eject",
        "-", "MFM mode (SuperDrive)", "-", "-",
        "-", "GCR mode (SuperDrive)", "-", "-",
    };
    return names[reg & 15];
}

void floppy_delay_us(uint32_t us)
{
    if (us > 5000000u)
        us = 5000000u;
    const uint32_t ticks = (us * (TIMER_HZ / 1000u) + 999u) / 1000u + 1u;
    const uint32_t t0 = timer_now();
    while (timer_now() - t0 < ticks)
        ;
}
