/**
 * @file scsi.c
 * @brief SE/30 の SCSI (NCR 53C80。scsi.h)。読み出しだけ
 *
 * 出典:
 *   - レジスターのビットと転送の手順: NCR "5380-53C80 SCSI Interface Chip Design Manual" (SP-1051、1986 年 3 月)。
 *     https://bitsavers.org/ の components/ncr_symbios/scsi/5380/ にある。NetBSD (ncr5380reg.h) の定義とも一致する
 *   - アドレス: Guide 図 3-6 の SCSI ($50010000 = VIA1 + $10000)
 *   - レジスターの間隔: 回路図 p.6。チップの A0-A2 が本体の A4-A6 につながるので $10 おき。データは D24-D31
 *
 * 転送はすべて、REQ と ACK を 1 バイトずつプログラムで動かす方法 (マニュアルの 10.1 Programmed I/O) で行う。
 * 疑似 DMA より遅いが、データが間に合わないときのバスエラーが起きない。割り込みも使わない。
 *
 * ATN を出さずに機器を選ぶので、機器は途中でバスを放さず (切断しない)、コマンドは 1 つずつ終わる。
 */
#include "scsi.h"
#include "via.h"
#include "timer.h"

/* レジスター (オフセット)。同じ番号でも、read と write で別のものがある */
enum {
    R_DATA  = 0x00,     /* read: 今のバスのデータ、write: 出力するデータ */
    R_ICR   = 0x10,     /* 本体 (イニシエーター) の信号 */
    R_MODE  = 0x20,
    R_TCR   = 0x30,     /* 予想するフェーズ */
    R_BUS   = 0x40,     /* read: 今のバスの信号 */
    R_SELEN = 0x40,     /* write: 選ばれたときに割り込みを出す ID */
    R_CLRINT = 0x70,    /* read: 割り込みとパリティーエラーを消す */
};

#define ICR_DATA (0x01u)    /* データバスに出力する */
#define ICR_SEL  (0x04u)
#define ICR_BSY  (0x08u)
#define ICR_ACK  (0x10u)
#define ICR_LA   (0x20u)    /* read: 調停に負けた */
#define ICR_AIP  (0x40u)    /* read: 調停の途中 */
#define ICR_RST  (0x80u)

#define MODE_ARB (0x01u)    /* 調停を始める */

#define BUS_SEL  (0x02u)
#define BUS_REQ  (0x20u)
#define BUS_BSY  (0x40u)

/* フェーズ (MSG、C/D、I/O)。R_BUS のビット 4-2 で、R_TCR のビット 2-0 と同じ並び */
#define BUS_PHASE(bus) (((bus) >> 2) & 7u)
enum { PHASE_DATA_OUT = 0, PHASE_DATA_IN = 1, PHASE_COMMAND = 2, PHASE_STATUS = 3, PHASE_MSG_OUT = 6, PHASE_MSG_IN = 7 };

#define HOST_ID (0x80u)     /* 本体は ID 7 */

#define STATUS_CHECK (0x02u)
#define STATUS_BUSY  (0x08u)

#define KEY_NOT_READY (2)
#define KEY_ATTENTION (6)   /* 電源を入れた後やリセットの後に、1 回だけ返る */
#define ASC_NO_MEDIUM (0x3A)  /* ディスクが入っていない。待っても直らない */

#define MS(ms) ((uint32_t)(ms) * (TIMER_HZ / 1000u))
#define SELECT_TIMEOUT MS(250)      /* マニュアルのサンプルと同じ */
#define FREE_TIMEOUT   MS(500)
#define REQ_TIMEOUT    MS(10000)    /* 機器が次の REQ を出すまで */

#define READ_MAX_BLOCKS (128u)      /* 1 回のコマンドで読む数 */
#define RETRIES (5)

/* コマンド */
enum { CMD_TEST_READY = 0x00, CMD_REQUEST_SENSE = 0x03, CMD_INQUIRY = 0x12, CMD_CAPACITY = 0x25, CMD_READ10 = 0x28 };

static volatile uint8_t *ncr;
static struct scsi_sense_info sense;

static void delay_us(uint32_t us)
{
    const uint32_t ticks = us * (TIMER_HZ / 1000u) / 1000u + 2u;
    const uint32_t t0 = timer_now();
    while (timer_now() - t0 < ticks)
        ;
}

/* R_BUS の mask のビットが want になるまで待つ。すぐに変わることが多いので、しばらくはタイマーを読まずに調べる */
static int wait_bus(uint8_t mask, uint8_t want, uint32_t timeout)
{
    for (int i = 0; i < 100; i++)
        if ((ncr[R_BUS] & mask) == want)
            return 1;
    const uint32_t t0 = timer_now();
    while ((ncr[R_BUS] & mask) != want)
        if (timer_now() - t0 > timeout)
            return 0;
    return 1;
}

/* 信号をすべて放す */
static void release_bus(void)
{
    ncr[R_ICR] = 0;
    ncr[R_MODE] = 0;
    ncr[R_TCR] = 0;
    ncr[R_SELEN] = 0;
    (void)ncr[R_CLRINT];
}

void scsi_init(void)
{
    ncr = via_1 + 0x10000;
    release_bus();
}

void scsi_reset(void)
{
    scsi_init();
    ncr[R_ICR] = ICR_RST;
    delay_us(50);               /* SCSI の決まりでは 25us 以上 */
    ncr[R_ICR] = 0;
    (void)ncr[R_CLRINT];        /* リセットで立った割り込みを消す */
    delay_us(500000);           /* 機器が立ち直るのを待つ */
}

/* 調停をしてバスを取り、機器を選ぶ */
static int select_target(int id)
{
    if (!wait_bus(BUS_BSY | BUS_SEL, 0, FREE_TIMEOUT)) {
        /* 前のコマンドが割り込みボタンなどで途中で終わると、機器がバスを持ったままになる */
        scsi_reset();
        if (!wait_bus(BUS_BSY | BUS_SEL, 0, FREE_TIMEOUT))
            return SCSI_ERR_BUS;
    }

    ncr[R_TCR] = 0;
    ncr[R_DATA] = HOST_ID;
    ncr[R_MODE] = MODE_ARB;
    const uint32_t t0 = timer_now();
    while (!(ncr[R_ICR] & ICR_AIP)) {
        if (timer_now() - t0 > FREE_TIMEOUT) {
            release_bus();
            return SCSI_ERR_BUS;
        }
    }
    delay_us(3);                /* 調停の待ち時間は 2.2us */
    /* 本体の ID は 7 でいちばん強いので、負けるのはほかの機器が先に SEL を出したときだけ */
    if (ncr[R_ICR] & ICR_LA) {
        release_bus();
        return SCSI_ERR_BUS;
    }
    ncr[R_ICR] = ICR_SEL | ICR_BSY;
    delay_us(2);

    ncr[R_DATA] = (uint8_t)(HOST_ID | (1u << id));
    ncr[R_ICR] = ICR_DATA | ICR_SEL | ICR_BSY;
    ncr[R_MODE] = 0;
    ncr[R_SELEN] = 0;
    ncr[R_ICR] = ICR_DATA | ICR_SEL;        /* BSY を放し、機器が BSY を出すのを待つ */
    delay_us(1);
    if (!wait_bus(BUS_BSY, BUS_BSY, SELECT_TIMEOUT)) {
        release_bus();
        return SCSI_ERR_SELECT;
    }
    ncr[R_ICR] = ICR_DATA;
    ncr[R_ICR] = 0;
    return SCSI_OK;
}

/* 1 バイト送る。REQ が出ていて、R_TCR に今のフェーズが入っていること */
static int put_byte(uint8_t v)
{
    ncr[R_DATA] = v;
    ncr[R_ICR] = ICR_DATA;
    ncr[R_ICR] = ICR_DATA | ICR_ACK;
    const int ok = wait_bus(BUS_REQ, 0, REQ_TIMEOUT);
    ncr[R_ICR] = 0;
    return ok;
}

/* 1 バイト受け取る。REQ が出ていること */
static int get_byte(uint8_t *v)
{
    *v = ncr[R_DATA];
    ncr[R_ICR] = ICR_ACK;
    const int ok = wait_bus(BUS_REQ, 0, REQ_TIMEOUT);
    ncr[R_ICR] = 0;
    return ok;
}

/* データを続けて受け取る。いちばん回数の多い所なので、R_BUS を読む回数を減らしてある。
   REQ がすぐに出ないときや、フェーズが変わったときは戻る (続きは transfer のループが見る)。
   p に、受け取った分だけ進めたアドレスが入る。機器が動かなくなったら 0 を返す */
static int get_data(uint8_t **p, const uint8_t *end)
{
    volatile uint8_t *const bus = ncr + R_BUS, *const icr = ncr + R_ICR, *const data = ncr + R_DATA;
    const uint8_t want = BUS_REQ | (PHASE_DATA_IN << 2), mask = BUS_REQ | (7u << 2);
    uint8_t *q = *p;
    int ok = 1;

    while (q < end && (*bus & mask) == want) {
        *q++ = *data;
        *icr = ICR_ACK;
        if (*bus & BUS_REQ)
            ok = wait_bus(BUS_REQ, 0, REQ_TIMEOUT);
        *icr = 0;
        if (!ok)
            break;
    }
    *p = q;
    return ok;
}

/* ディスクを書き換えないコマンドだけを通す */
static int cdb_length(uint8_t op)
{
    switch (op) {
    case CMD_TEST_READY:
    case CMD_REQUEST_SENSE:
    case CMD_INQUIRY:
        return 6;
    case CMD_CAPACITY:
    case CMD_READ10:
        return 10;
    default:
        return 0;
    }
}

/* コマンドを 1 つ送り、終わるまで待つ。got に受け取ったバイト数、status にステータスが入る */
static int transfer(int id, const uint8_t *cdb, uint8_t *buf, uint32_t len, uint32_t *got, uint8_t *status)
{
    const int cdb_len = cdb_length(cdb[0]);
    int sent = 0;
    int have_status = 0;
    uint8_t v;

    *got = 0;
    if (id < 0 || id >= SCSI_IDS || !cdb_len)
        return SCSI_ERR_ARG;
    if (!ncr)
        scsi_init();
    int err = select_target(id);
    if (err)
        return err;

    /* 次に何をするか (フェーズ) は機器が決める。REQ が出るたびにフェーズを見て、それに従う */
    for (;;) {
        if (!wait_bus(BUS_REQ, BUS_REQ, REQ_TIMEOUT)) {
            err = SCSI_ERR_TIMEOUT;
            break;
        }
        const uint8_t phase = BUS_PHASE(ncr[R_BUS]);
        ncr[R_TCR] = phase;
        err = SCSI_ERR_TIMEOUT;
        if (phase == PHASE_DATA_IN) {
            uint8_t *p = buf + *got;
            if (*got < len ? !get_data(&p, buf + len) : !get_byte(&v))    /* 余分なデータは捨てる */
                break;
            *got = (uint32_t)(p - buf);
        } else if (phase == PHASE_COMMAND && sent < cdb_len) {
            if (!put_byte(cdb[sent++]))
                break;
        } else if (phase == PHASE_STATUS) {
            if (!get_byte(status))
                break;
            have_status = 1;
        } else if (phase == PHASE_MSG_IN) {
            if (!get_byte(&v))
                break;
            if (v == 0 && have_status) {        /* COMMAND COMPLETE。機器がバスを放す */
                err = wait_bus(BUS_BSY, 0, FREE_TIMEOUT) ? SCSI_OK : SCSI_ERR_BUS;
                break;
            }
        } else {
            /* 書き込みはしないので、データを送るフェーズにはならないはず */
            err = SCSI_ERR_PHASE;
            break;
        }
    }
    release_bus();
    if (err)
        scsi_reset();       /* 機器がコマンドの途中で止まっているので、最初の状態に戻す */
    return err;
}

/* コマンドを送り、エラーが返ったら内容を調べる。待てば直るものはやり直す */
static int command(int id, const uint8_t *cdb, void *buf, uint32_t len, uint32_t *got)
{
    static const uint8_t sense_cdb[6] = { CMD_REQUEST_SENSE, 0, 0, 0, 18, 0 };

    for (int i = 0; ; i++) {
        uint8_t status = 0;
        const int err = transfer(id, cdb, buf, len, got, &status);
        if (err)
            return err;
        sense = (struct scsi_sense_info){ .status = status };
        if (status == 0)
            return SCSI_OK;
        if (status == STATUS_CHECK) {
            uint8_t s[18] = { 0 }, st = 0;
            uint32_t n;
            const int e = transfer(id, sense_cdb, s, sizeof s, &n, &st);
            if (e)
                return e;
            sense.key = s[2] & 15;
            sense.asc = s[12];
            sense.ascq = s[13];
            if ((sense.key != KEY_ATTENTION && sense.key != KEY_NOT_READY) || sense.asc == ASC_NO_MEDIUM)
                return SCSI_ERR_STATUS;
        } else if (status != STATUS_BUSY) {
            return SCSI_ERR_STATUS;
        }
        if (i >= RETRIES)
            return SCSI_ERR_STATUS;
        if (sense.key != KEY_ATTENTION)
            delay_us(200000);
    }
}

/* 空白で埋めた文字の列を写す。後ろの空白は除き、表示できない文字は '.' にする */
static void copy_text(char *dst, const uint8_t *src, int n)
{
    int end = 0;
    for (int i = 0; i < n; i++) {
        dst[i] = (src[i] >= 0x20 && src[i] < 0x7F) ? (char)src[i] : '.';
        if (src[i] != ' ' && src[i] != 0)
            end = i + 1;
    }
    dst[end] = 0;
}

int scsi_inquiry(int id, struct scsi_inquiry_info *info)
{
    static const uint8_t cdb[6] = { CMD_INQUIRY, 0, 0, 0, 36, 0 };
    uint8_t d[36] = { 0 };
    uint32_t got;
    const int err = command(id, cdb, d, sizeof d, &got);
    if (err)
        return err;
    if (got < 5)
        return SCSI_ERR_SHORT;
    info->type = d[0] & 0x1F;
    info->removable = d[1] >> 7;
    copy_text(info->vendor, d + 8, 8);
    copy_text(info->product, d + 16, 16);
    copy_text(info->revision, d + 32, 4);
    return SCSI_OK;
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

int scsi_capacity(int id, uint32_t *blocks, uint32_t *block_size)
{
    static const uint8_t cdb[10] = { CMD_CAPACITY };
    uint8_t d[8];
    uint32_t got;
    const int err = command(id, cdb, d, sizeof d, &got);
    if (err)
        return err;
    if (got < sizeof d)
        return SCSI_ERR_SHORT;
    *blocks = be32(d) + 1;          /* 返るのは最後のブロックの番号 */
    *block_size = be32(d + 4);
    return SCSI_OK;
}

int scsi_read(int id, uint32_t block, uint32_t count, uint32_t block_size, void *buf)
{
    uint8_t *p = buf;
    if (!block_size || block_size > 4096)
        return SCSI_ERR_ARG;
    while (count) {
        const uint32_t n = count < READ_MAX_BLOCKS ? count : READ_MAX_BLOCKS;
        const uint8_t cdb[10] = {
            CMD_READ10, 0, (uint8_t)(block >> 24), (uint8_t)(block >> 16), (uint8_t)(block >> 8), (uint8_t)block,
            0, (uint8_t)(n >> 8), (uint8_t)n, 0
        };
        uint32_t got;
        const int err = command(id, cdb, p, n * block_size, &got);
        if (err)
            return err;
        if (got != n * block_size)
            return SCSI_ERR_SHORT;
        p += got;
        block += n;
        count -= n;
    }
    return SCSI_OK;
}

const struct scsi_sense_info *scsi_sense(void)
{
    return &sense;
}

const char *scsi_error_name(int err)
{
    switch (err) {
    case SCSI_OK:          return "ok";
    case SCSI_ERR_SELECT:  return "no device";
    case SCSI_ERR_BUS:     return "bus busy";
    case SCSI_ERR_TIMEOUT: return "device stopped responding";
    case SCSI_ERR_PHASE:   return "unexpected bus phase";
    case SCSI_ERR_STATUS:  return "device returned an error";
    case SCSI_ERR_SHORT:   return "not enough data";
    case SCSI_ERR_ARG:     return "bad argument";
    default:               return "?";
    }
}
