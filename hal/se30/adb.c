/**
 * @file adb.c
 * @brief ADB のバス (adb.h、adb_hw.h)。VIA1 のシフトレジスタ経由
 *
 * Mac II の系統 (SE/30 を含む) では、ADB の送受信回路と VIA1 が次のようにつながっている
 * (Guide to the Macintosh Family Hardware 2nd ed. の表 4-14 と 8 章, Linux の drivers/macintosh/via-macii.c
 *  を参考にし、実機で確かめた):
 *   VIA1 ポート B ビット 4-5: 送受信回路への状態 (00 = コマンド, 01 = 偶数バイト, 10 = 奇数バイト, 11 = 待機)
 *   VIA1 ポート B ビット 3  : 送受信回路からの合図 (0 = 有効)。意味は状態によって変わる
 *   VIA1 シフトレジスタ     : 1 バイトずつ送受信する (クロックは送受信回路が CB1 に出す)
 *
 * 1 バイトごとにシフトレジスタ割り込みが入る。Talk の 1 回の通信:
 *   1. シフトレジスタを送信にして、コマンドを書き、状態を「コマンド」
 *   2. 送り終わったら受信にして、状態を「偶数」にする
 *   3. 1 バイト受け取るごとに「偶数」と「奇数」を入れ替える。ビット 3 が 0 になったら終わり。
 *      ただし 1 バイト目 (偶数) で 0 なのは「応答なし」、2 バイト目 (奇数) で 0 なのは
 *      別の機器からのサービス要求で、どちらももう 1 バイト進めてから終わる (Linux と同じ)
 *   4. 終わったら、割り込みの中ですぐ次のコマンドを送る (1 に戻る)
 * Listen は、コマンドの後も送信のまま、データを 1 バイトずつ「偶数」「奇数」を入れ替えながら送り、
 * 最後に受信に戻して「待機」にする (Linux と同じ。実機で、マウスのアドレスを Listen R3 で変えられた)。
 *
 * 待機中の送受信回路は、最後の Talk を自分で繰り返して (自動問い合わせ)、データがあると
 * 割り込みで知らせてくる。ところが、その間にホストが新しいコマンドを送ると、回路が抱えていた
 * データは捨てられる (機器の側では取り出し済みなので、押したキーが消える)。
 * そこで Linux と同じく、通信の終わりにすぐ次の問い合わせを送り、待機の時間を作らない。
 * それでも待機中に割り込みが来たら、自動問い合わせのデータとして 3 から受け取る
 * (1 バイト目は回路が繰り返したコマンド。どのアドレスのデータかは、ここからわかる)。
 *
 * 問い合わせる機器: 起動のときに見つけた機器をアドレスの順に並べ、1 つに Talk R0 を送る。
 * データが返ってくる間は同じ機器に送り続け、データがないか、応答の途中でサービス要求が来たら
 * (ほかの機器がデータを持っている)、次の機器に替える。
 * adb_command のコマンドは、問い合わせの合間に 1 つずつ割り込ませる。
 */
#include "adb_hw.h"
#include "via.h"
#include "irq.h"

#define PB_STATE_MASK   (0x30)
#define PB_ST_CMD       (0x00)
#define PB_ST_EVEN      (0x10)
#define PB_ST_ODD       (0x20)
#define PB_ST_IDLE      (0x30)
#define PB_ADB_INT      (0x08)      /* 0 = データなし / サービス要求 */

#define ACR_SR_MASK     (0x1C)
#define ACR_SR_IN_EXT   (0x0C)      /* 外部クロック (CB1) で受信 */
#define ACR_SR_OUT_EXT  (0x1C)      /* 外部クロック (CB1) で送信 */

#define CMD_KIND_MASK   (0x0C)      /* コマンドの種類のビット */
#define CMD_KIND_TALK   (0x0C)
#define CMD_KIND_LISTEN (0x08)

#define COMMAND_TIMEOUT (VIA_HZ / 10u)  /* adb_command で待つ時間 (0.1 秒) */

enum { A_IDLE, A_CMD, A_SEND, A_READ };
static volatile int state = A_IDLE;
static uint8_t cur_cmd;             /* 今の通信のコマンド */
static int cur_is_req;              /* 今の通信は adb_command のもの */
static uint8_t reply[1 + ADB_REG_MAX];  /* [0] = コマンド, [1] 以降 = データ */
static int reply_len;
static int no_reply;                /* 1 バイト目で「応答なし」だった */
static int srq_seen;                /* 応答の途中でサービス要求が来た */
static int send_index;              /* Listen で次に送るデータ */
volatile uint32_t adb_activity;     /* 割り込みのたびに増える (止まっていないかの確認用) */

static struct adb_device devices[ADB_ADDRS];
static adb_handler handlers[ADB_ADDRS];
static volatile struct adb_stats stats;
static volatile int poll_addr;      /* 問い合わせるアドレス (0 = 問い合わせない) */
static uint16_t poll_mask;          /* 問い合わせるアドレスの一覧 (ビット = アドレス) */
static int started;

/* adb_command の受け渡し。呼んだ側が時間切れであきらめても、割り込みは自分の場所にだけ書く */
static volatile int req_pending;    /* 送るのを待っているコマンドがある */
static uint32_t req_seq, cur_seq;   /* 何番目のコマンドか */
static volatile uint32_t done_seq;  /* 終わったコマンドの番号 */
static uint8_t req_cmd, req_out[ADB_REG_MAX], req_in[ADB_REG_MAX];
static int req_out_len;
static volatile int req_result;

static void set_bus_state(uint8_t st)
{
    via_w(via_1, VIA_ORB, (via_r(via_1, VIA_ORB) & ~PB_STATE_MASK) | st);
}

static void set_shift_mode(uint8_t mode)
{
    via_w(via_1, VIA_ACR, (via_r(via_1, VIA_ACR) & ~ACR_SR_MASK) | mode);
}

/* 受信にして、シフトレジスタに残っている値を捨てる */
static void shift_in(void)
{
    set_shift_mode(ACR_SR_IN_EXT);
    (void)via_r(via_1, VIA_SR);
}

void adb_init(void)
{
    via_w(via_1, VIA_IER, VIA_IRQ_SR);       /* いったんマスクする (ビット 7 = 0 でマスク) */
    set_shift_mode(ACR_SR_IN_EXT);
    set_bus_state(PB_ST_IDLE);
    (void)via_r(via_1, VIA_SR);
    via_w(via_1, VIA_IFR, VIA_IRQ_SR);
    state = A_IDLE;
    via_w(via_1, VIA_IER, VIA_IRQ_SET | VIA_IRQ_SR);
}

/* コマンドを送り始める (割り込みをマスクした状態で呼ぶ) */
static void send_cmd(uint8_t cmd, int is_req)
{
    cur_cmd = cmd;
    cur_is_req = is_req;
    set_shift_mode(ACR_SR_OUT_EXT);
    via_w(via_1, VIA_SR, cmd);
    set_bus_state(PB_ST_CMD);
    state = A_CMD;
    stats.commands++;
}

/* 次の通信を始める: 待っているコマンドがあればそれ、なければ問い合わせ (割り込みをマスクして呼ぶ) */
static void begin_next(void)
{
    if (req_pending) {
        req_pending = 0;
        cur_seq = req_seq;
        send_cmd(req_cmd, 1);
    } else if (poll_addr) {
        send_cmd(ADB_TALK(poll_addr, 0), 0);
    } else {
        set_bus_state(PB_ST_IDLE);
        state = A_IDLE;
    }
}

/* adb_command のコマンドが終わった */
static void finish_request(int result)
{
    req_result = result;
    done_seq = cur_seq;
}

/* 問い合わせるアドレスを、一覧の次の機器に替える */
static void next_poll_addr(void)
{
    if (!poll_mask)
        return;
    int a = poll_addr;
    for (int i = 0; i < ADB_ADDRS; i++) {
        a = (a + 1) % ADB_ADDRS;
        if (poll_mask & (1u << a)) {
            poll_addr = a;
            return;
        }
    }
}

static void start_reading(uint8_t first)
{
    reply[0] = first;
    reply_len = 1;
    no_reply = 0;
    srq_seen = 0;
    set_bus_state(PB_ST_EVEN);
    state = A_READ;
}

/* Talk の応答を受け取り終えた: 渡す先に渡し、次の通信を始める */
static void finish_reply(void)
{
    const int len = no_reply ? 0 : reply_len - 1;
    if (cur_is_req && reply[0] == cur_cmd) {
        for (int i = 0; i < len; i++)
            req_in[i] = reply[1 + i];
        finish_request(len > 0 ? len : ADB_NO_REPLY);
    } else if (len > 0 && (reply[0] & 0x0F) == (CMD_KIND_TALK | 0)) {
        const int addr = reply[0] >> 4;     /* 問い合わせ (Talk R0) のデータ */
        struct adb_device *d = &devices[addr];
        for (int i = 0; i < len; i++)
            d->r0[i] = reply[1 + i];
        d->r0_len = (uint8_t)len;
        d->r0_count++;
        if (handlers[addr])
            handlers[addr](addr, reply + 1, len);
    }
    if (no_reply)
        stats.no_reply++;
    else if (srq_seen)
        stats.srq++;
    /* 問い合わせた機器にデータがなかったか、ほかの機器がサービス要求を出した: 次の機器へ。
       「応答なし」のときは、続く 2 バイト目でも合図が出たままになるので、サービス要求かどうか
       見分けられない。そこで、データがなければいつも次へ進む (一覧を順に回る) */
    if (!cur_is_req && (no_reply || srq_seen))
        next_poll_addr();
    shift_in();
    begin_next();
}

void adb_watchdog(void)
{
    static uint32_t last, since;
    uint32_t now = via_clock();
    uint16_t sr = irq_disable();
    if (adb_activity != last || state == A_IDLE) {
        last = adb_activity;
        since = now;
    } else if (now - since > VIA_HZ / 10u) {    /* 0.1 秒割り込みが来ない: やり直す */
        stats.restarts++;
        if (cur_is_req)
            finish_request(ADB_TIMEOUT);
        shift_in();
        begin_next();
        since = now;
    }
    irq_restore(sr);
}

void adb_irq(void)
{
    uint8_t pb = via_r(via_1, VIA_ORB);
    int line = !(pb & PB_ADB_INT);          /* 回路からの合図 */
    uint8_t v;

    adb_activity++;
    switch (state) {
    case A_CMD:                             /* コマンドを送り終えた */
        if ((cur_cmd & CMD_KIND_MASK) == CMD_KIND_TALK) {
            /* 受信にして応答を受け取る。ここで合図が出ていれば、続くのは回路が先に自動問い合わせで
               受けたデータ (1 バイト目のコマンドで見分ける) */
            shift_in();
            start_reading(cur_cmd);
        } else if ((cur_cmd & CMD_KIND_MASK) == CMD_KIND_LISTEN && cur_is_req && req_out_len > 0) {
            via_w(via_1, VIA_SR, req_out[0]);   /* 送信のまま、データの 1 バイト目 */
            send_index = 1;
            set_bus_state(PB_ST_EVEN);
            state = A_SEND;
        } else {                            /* Flush、SendReset、データのない Listen */
            if (cur_is_req)
                finish_request(0);
            shift_in();
            set_bus_state(PB_ST_IDLE);
            begin_next();
        }
        break;
    case A_SEND:                            /* Listen のデータを 1 バイト送り終えた */
        if (send_index < req_out_len) {
            via_w(via_1, VIA_SR, req_out[send_index++]);
            set_bus_state((pb & PB_STATE_MASK) ^ PB_STATE_MASK);   /* 偶数 <-> 奇数 */
        } else {
            finish_request(0);
            shift_in();
            set_bus_state(PB_ST_IDLE);
            begin_next();
        }
        break;
    case A_READ:
        v = via_r(via_1, VIA_SR);
        if (line) {
            if (reply_len == 1 && (pb & PB_STATE_MASK) == PB_ST_EVEN) {
                no_reply = 1;               /* 応答なし */
            } else if (reply_len == 2 && (pb & PB_STATE_MASK) == PB_ST_ODD) {
                srq_seen = 1;               /* 別の機器からのサービス要求 */
            } else {
                finish_reply();
                break;
            }
        }
        if (reply_len < (int)sizeof reply)
            reply[reply_len++] = v;
        set_bus_state((pb & PB_STATE_MASK) ^ PB_STATE_MASK);   /* 偶数 <-> 奇数 */
        break;
    default:                                /* 待機中: 自動問い合わせのデータが来た */
        v = via_r(via_1, VIA_SR);
        stats.autopoll++;
        cur_is_req = 0;
        start_reading(v);
        break;
    }
}

int adb_command(uint8_t cmd, const uint8_t *out, int out_len, uint8_t *in)
{
    if (out_len < 0 || out_len > ADB_REG_MAX)
        return ADB_TIMEOUT;
    uint16_t sr = irq_disable();
    const uint32_t seq = ++req_seq;
    req_cmd = cmd;
    for (int i = 0; i < out_len; i++)
        req_out[i] = out[i];
    req_out_len = out_len;
    req_pending = 1;
    if (state == A_IDLE)
        begin_next();
    irq_restore(sr);

    const uint32_t t0 = via_clock();
    while (done_seq != seq) {
        adb_watchdog();
        if (via_clock() - t0 > COMMAND_TIMEOUT) {
            sr = irq_disable();
            const int done = done_seq == seq;
            if (!done && req_seq == seq)
                req_pending = 0;            /* まだ送っていなければ取り消す */
            irq_restore(sr);
            if (!done)
                return ADB_TIMEOUT;
        }
    }
    const int r = req_result;
    if (in)
        for (int i = 0; i < r; i++)
            in[i] = req_in[i];
    return r;
}

/* 問い合わせるアドレスの一覧を作り直す。キーボードのアドレスは、見つからなくても入れておく
   (探すのに失敗してもキーボードが使えるように) */
static void set_poll_list(void)
{
    uint16_t mask = 1u << ADB_ADDR_KEYBOARD;
    for (int a = 1; a < ADB_ADDRS; a++)
        if (devices[a].present)
            mask |= (uint16_t)(1u << a);
    uint16_t sr = irq_disable();
    poll_mask = mask;
    if (!(poll_mask & (1u << poll_addr)))
        poll_addr = ADB_ADDR_KEYBOARD;
    if (state == A_IDLE)
        begin_next();
    irq_restore(sr);
}

int adb_scan(void)
{
    int found = 0;
    for (int a = 1; a < ADB_ADDRS; a++) {
        uint8_t r3[ADB_REG_MAX];
        int n = adb_command(ADB_TALK(a, 3), 0, 0, r3);
        if (n == ADB_TIMEOUT)               /* バスが止まっていた: もう一度だけ試す */
            n = adb_command(ADB_TALK(a, 3), 0, 0, r3);
        struct adb_device *d = &devices[a];
        d->present = n >= 2;
        if (d->present) {
            d->r3[0] = r3[0];
            d->r3[1] = r3[1];
            d->handler = r3[1];
            found++;
        }
    }
    set_poll_list();
    return found;
}

void adb_start(void)
{
    if (started)
        return;
    started = 1;
    /* 先にキーボードへの問い合わせを始め、探すコマンドはその合間に送る。
       起動したばかりの送受信回路は ROM の自動問い合わせを続けていて、待機のまま直接コマンドを送ると、
       実機では R3 が化けた (キーボードで fd 2c。問い合わせの合間に送ると 4c 02 が返った。2026-12-20) */
    set_poll_list();
    adb_scan();
}

const struct adb_device *adb_device(int addr)
{
    return addr >= 0 && addr < ADB_ADDRS ? &devices[addr] : 0;
}

void adb_set_handler(int addr, adb_handler fn)
{
    if (addr <= 0 || addr >= ADB_ADDRS)
        return;
    uint16_t sr = irq_disable();
    handlers[addr] = fn;
    irq_restore(sr);
}

int adb_poll_addr(void)
{
    return poll_addr;
}

void adb_get_stats(struct adb_stats *s)
{
    uint16_t sr = irq_disable();
    s->commands = stats.commands;
    s->no_reply = stats.no_reply;
    s->srq = stats.srq;
    s->autopoll = stats.autopoll;
    s->restarts = stats.restarts;
    irq_restore(sr);
}
