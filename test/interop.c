/* Two radios on a simulated channel: this app, and WaveX's own TEXT code,
 * which interop.sh extracts from a WaveX source tree (GPL-3.0, not in this
 * repository) into wavex_part.h. Each side drives a model of the radio chip's
 * FSK modem; a frame is received only if the modem set-ups match. Each radio
 * and the test script are threads that run one at a time, in simulated time. */
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- simulated time ---- */
enum { APP, WAVEX, SCRIPT, THREADS };
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv[THREADS] = { PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER };
static uint32_t now_ms, wake[THREADS];
static int running = SCRIPT;
static void chips_step(void);
static void sleep_ms(int me, uint32_t ms)
{
    wake[me] = now_ms + ms;
    int next = 0;
    for (int i = 1; i < THREADS; i++) if (wake[i] < wake[next]) next = i;
    while (now_ms < wake[next]) { now_ms++; chips_step(); }
    if (next == me) return;
    running = next;
    pthread_cond_signal(&cv[next]);
    while (running != me) pthread_cond_wait(&cv[me], &mu);
}

/* ---- the chip's modem ---- */
#define BYTE_US 17778u          /* 8 bits at 450 baud */
typedef struct {
    uint16_t reg[128], pend, latched, tx[64], fifo[64];
    int txn, fn;
    bool keyed, sending, synced;
    uint32_t t0; int word, frames; bool drop, invert;
} chip_t;
static chip_t chip[2];
static uint32_t drop_mask[2]; static bool invert[2], noise;

static bool match(const chip_t *t, const chip_t *r)
{
    return t->reg[0x72] == r->reg[0x72] && t->reg[0x5A] == r->reg[0x5A] && t->reg[0x5B] == r->reg[0x5B] &&
           t->reg[0x58] == r->reg[0x58] && (t->reg[0x70] & 0x80) && (r->reg[0x70] & 0x80) &&
           (t->reg[0x5D] >> 8) == 32 && (t->reg[0x40] & 0xFFF) == 1300 && t->reg[0x2B] == 5 && !t->reg[0x51];
}
static void chips_step(void)
{
    for (int i = 0; i < 2; i++) {
        chip_t *t = &chip[i], *r = &chip[!i];
        if (!t->sending) continue;
        const uint32_t us = (now_ms - t->t0) * 1000u, head = 20u * BYTE_US;
        const bool rx = (r->reg[0x59] & 0x1000) && !r->keyed && match(t, r) && !t->drop;
        if (t->word < 0 && us >= head) {
            t->word = 0;
            if (rx) { r->synced = true; r->pend |= 2; }
        }
        while (t->word >= 0 && t->word < 16 && us >= head + (t->word + 1) * 2u * BYTE_US) {
            if (rx && r->synced) {
                r->fifo[r->fn++] = t->tx[t->word] ^ (t->invert ? 0xFFFF : 0);
                if (r->fn > 8) { puts("RX FIFO overrun"); exit(1); }
                r->pend |= 0x1000;
            }
            t->word++;
        }
        if (us >= head + 32u * BYTE_US) { t->sending = false; t->pend |= 0x8000; }
    }
}
static void chip_write(int i, uint32_t reg, uint16_t v)
{
    chip_t *c = &chip[i];
    if (reg == 0x02) { c->latched = c->pend & c->reg[0x3F]; c->pend = 0; return; }
    if (reg == 0x5F) { if (c->txn < 64) c->tx[c->txn++] = v; return; }
    if (reg == 0x59) {
        if (v & 0x8000) c->txn = 0;
        if (v & 0x4000) { c->fn = 0; c->synced = false; }
        if (!(v & 0x1000)) c->synced = false;
        if ((v & 0x0800) && !(c->reg[0x59] & 0x0800)) {
            if (!c->keyed || c->txn != 16) { printf("bad TX start: keyed %d, %d words\n", c->keyed, c->txn); exit(1); }
            c->sending = true; c->t0 = now_ms; c->word = -1;
            c->drop = (drop_mask[i] >> c->frames) & 1; c->invert = invert[i]; c->frames++;
        }
    }
    c->reg[reg] = v;
}
static uint16_t chip_read(int i, uint32_t reg)
{
    chip_t *c = &chip[i];
    if (reg == 0x0C) return (c->pend & c->reg[0x3F]) ? 1 : 0;
    if (reg == 0x02) return c->latched;
    if (reg == 0x67) return noise || chip[!i].keyed ? 200 : 40;
    if (reg == 0x5F) {
        uint16_t w = c->fn ? c->fifo[0] : 0xDEAD;
        if (c->fn) memmove(c->fifo, c->fifo + 1, sizeof(uint16_t) * --c->fn);
        if (c->fn) c->pend |= 0x1000;
        return w;
    }
    return c->reg[reg];
}
static void unkey(int i) { chip[i].keyed = false; chip[i].reg[0x3F] = 0; chip[i].reg[0x70] = 0; }

/* ---- this app ---- */
#define SMS_HOST_TEST
/* The ABI layout checks are for the 32-bit target, and its build makes them. */
#define _Static_assert(...) extern int layout_checked_on_target
#include "../sms_app.c"
#undef _Static_assert
static uint8_t key = APP_KEY_INVALID, fb[7][128], status[128], assets[4096];
static size_t asset_len; static uint32_t txf = 43350000; static bool app_done;
static rec_t logged[64]; static int nlogged; static const app_log_queue_t *lq;
static void a_v(void) {}
static uint8_t a_key(void) { return key; }
static void a_delay(uint32_t ms) { sleep_ms(APP, ms); }
static void a_tone(uint16_t f, uint16_t ms) { (void)f; chip[APP].reg[0x70] = 0; chip[APP].reg[0x3F] = 0; sleep_ms(APP, ms); }
static void a_wr(uint8_t r, uint16_t v) { chip_write(APP, r, v); }
static uint16_t a_rd(uint8_t r) { return chip_read(APP, r); }
static void a_key_up(void) { sleep_ms(APP, 25); chip[APP].keyed = true; chip[APP].reg[0x51] = 0x9000; chip[APP].reg[0x40] = 0x34EA; }
static void a_key_down(void) { unkey(APP); chip[APP].reg[0x78] = 100 << 8; }
static uint8_t a_zero(void) { return 0; }
static uint32_t a_rx(void) { return 43350000; }
static uint32_t a_tx(void) { return txf; }
static uint32_t a_ticks(void) { return now_ms / 10 * 10; }
static uint32_t a_rand(void) { return (uint32_t)rand(); }
static uint64_t a_div(uint32_t n, uint32_t d) { return (uint64_t)(n % d) << 32 | n / d; }
static char *a_u32(char *d, uint32_t u) { return d + snprintf(d, 11, "%u", u); }
static uint16_t a_asset(uint16_t o, void *b, uint16_t n) { if (o + n > asset_len) { puts("asset range"); exit(1); } memcpy(b, assets + o, n); return n; }
static void a_line(app_fb_t f, int16_t a, int16_t b, int16_t c, int16_t d, bool e) { (void)f;(void)a;(void)b;(void)c;(void)d;(void)e; }
static void a_tiny(const char *s, uint8_t x, uint8_t y, bool st, bool f) { (void)y;(void)st;(void)f; if (x + 4 * strlen(s) > 129) { printf("tiny text too wide: %s\n", s); exit(1); } }
static void a_inv(const char *s, uint8_t x, uint8_t l, bool st, bool f, uint8_t e) { (void)s;(void)x;(void)l;(void)st;(void)f;(void)e; }
static void a_print(const char *s, uint8_t a, uint8_t b, uint8_t l) { (void)b; if (a + 7 * strlen(s) > 128 || l > 6) { printf("text off screen: %s line %d\n", s, l); exit(1); } }
static void a_bool(bool b) { (void)b; }
static int32_t a_log(uint8_t op, uint32_t arg, void *rec)
{
    const int q = lq ? *lq->count : 0;
    if (op == APP_LOG_OPEN) { lq = rec; nlogged = 0; }
    if (op == APP_LOG_READ) {
        memcpy(rec, (int)arg < q ? lq->rec[arg] : &logged[nlogged - 1 - ((int)arg - q)], sizeof(rec_t));
        return sizeof(rec_t);
    }
    if (op == APP_LOG_FLUSH && q) { logged[nlogged++] = *(rec_t *)lq->rec[0]; *lq->count = 0; }
    return nlogged + *lq->count;
}
static app_api_t api;
static void *app_thread(void *x)
{
    (void)x; pthread_mutex_lock(&mu);
    while (running != APP) pthread_cond_wait(&cv[APP], &mu);
    app_main(&api); app_done = true;
    for (;;) sleep_ms(APP, 1000);
}

/* ---- WaveX ---- */
#include "wavex_side.h"
static void *wavex_thread(void *x)
{
    (void)x; pthread_mutex_lock(&mu);
    while (running != WAVEX) pthread_cond_wait(&cv[WAVEX], &mu);
    wavex_start();
    for (;;) { sleep_ms(WAVEX, 2); wavex_step(); }
}

/* ---- the script ---- */
static void wait_ms(uint32_t ms) { sleep_ms(SCRIPT, ms); }
static void press(uint8_t k) { key = k; wait_ms(60); key = APP_KEY_INVALID; wait_ms(60); }
static void type(const char *s)
{
    for (; *s; s++)
        for (uint8_t k = 0; k < 10; k++) {
            const char *t = (const char *)assets + T_TAPS + k * T_TAPS_STRIDE, *p = strchr(t, *s);
            if (!p) continue;
            for (int n = (int)(p - t) + 1; n; n--) press(k);
            wait_ms(1050);
        }
}
static void check(bool ok, const char *what) { printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) exit(1); }
static bool rec_is(int back, uint8_t kind, const char *s)
{
    rec_t r; if (back >= a_log(APP_LOG_COUNT, 0, 0)) return false;
    a_log(APP_LOG_READ, back, &r);
    return r.kind == kind && r.len == strlen(s) && !memcmp(r.t, s, r.len);
}
#define FIFTY "MEET AT THE BRIDGE, 18-30. BRING WATER AND A MAP 1"

int main(int argc, char **argv)
{
    (void)argc;
    FILE *f = fopen(argv[1], "rb"); asset_len = fread(assets, 1, sizeof assets, f); fclose(f);
    srand(argc > 2 ? atoi(argv[2]) : 1);
    void **slot = (void **)((char *)&api + offsetof(app_api_t, display_clear));
    for (; (char *)slot < (char *)(&api + 1); slot++) *slot = (void *)a_v;
    api.fb = fb; api.status_line = status; api.get_key = a_key; api.delay_ms = a_delay; api.play_tone = a_tone;
    api.bk_write = a_wr; api.bk_read = a_rd; api.tx_set_params = a_key_up; api.tx_end = a_key_down;
    api.tx_state = a_zero; api.rx_freq = a_rx; api.tx_freq = a_tx; api.ticks_ms = a_ticks; api.rand32 = a_rand;
    api.uidivmod = a_div; api.append_u32 = a_u32; api.asset_read = a_asset; api.draw_line = a_line;
    api.print_tiny = a_tiny; api.print_inverse = a_inv; api.print_normal = a_print; api.audio_path = a_bool;
    api.rec_log = a_log;
    for (int i = 0; i < 2; i++) { chip[i].reg[0x5A] = 0x1234; chip[i].reg[0x5B] = 0x5678; chip[i].reg[0x78] = 100 << 8; chip[i].reg[0x40] = 0x34EA; }

    pthread_t th; pthread_mutex_lock(&mu);
    pthread_create(&th, 0, app_thread, 0); pthread_create(&th, 0, wavex_thread, 0);
    wait_ms(500);

    puts("K6 to UV-32");
    type("HELLO"); press(APP_KEY_MENU); wait_ms(6000);
    check(wavex_got("HELLO"), "short message received");
    check(rec_is(0, REC_OUT, "HELLO") && !g.len && !g.tries, "delivered, logged");
    type(FIFTY); check(g.len == 50, "50 characters typed");
    press(APP_KEY_MENU); wait_ms(8000);
    check(wavex_got(FIFTY) && rec_is(0, REC_OUT, FIFTY), "50 characters (two packets) delivered");
    press(APP_KEY_STAR); wait_ms(5000);
    check(wavex_got("PING") && rec_is(0, REC_OUT, "PING"), "ping");

    puts("UV-32 to K6");
    wavex_send("HI K6"); wait_ms(6000);
    check(rec_is(0, REC_IN, "HI K6") && wavex_status() == TS_OK, "short message, UV-32 shows Delivered");
    wavex_send(FIFTY); wait_ms(8000);
    check(rec_is(0, REC_IN, FIFTY) && wavex_status() == TS_OK, "50 characters, Delivered");
    wavex_send("@+040.71280,-074.00600"); wait_ms(6000);
    check(rec_is(0, REC_IN, "@+040.71280,-074.00600"), "position message");

    puts("Lost packets");
    int n = a_log(APP_LOG_COUNT, 0, 0);
    chip[APP].frames = 0; drop_mask[APP] = 3;               /* the first two receipts */
    wavex_send("AGAIN"); wait_ms(15000);
    check(rec_is(0, REC_IN, "AGAIN") && a_log(APP_LOG_COUNT, 0, 0) == n + 1 && wavex_status() == TS_OK, "receipts lost: repeated, stored once");
    chip[APP].frames = 0; drop_mask[APP] = 2;               /* the second part, once */
    type(FIFTY); press(APP_KEY_MENU); wait_ms(15000);
    check(wavex_got(FIFTY) && rec_is(0, REC_OUT, FIFTY), "K6: second part lost: delivered by the repeat");
    chip[WAVEX].frames = 0; drop_mask[WAVEX] = 1;           /* its first part, once */
    drop_mask[APP] = 0;
    wavex_send(FIFTY); wait_ms(15000);
    check(wavex_status() == TS_OK && rec_is(0, REC_IN, FIFTY), "UV-32: first part lost: delivered by the repeat");
    drop_mask[WAVEX] = 0;

    puts("Channel");
    invert[WAVEX] = true;
    wavex_send("UPSIDE DOWN"); wait_ms(7000);
    check(rec_is(0, REC_IN, "UPSIDE DOWN") && wavex_status() == TS_OK, "inverted FSK read");
    type("OK"); press(APP_KEY_MENU); wait_ms(7000);
    check(rec_is(0, REC_OUT, "OK"), "inverted receipt read");
    invert[WAVEX] = false; noise = true;
    wavex_send("NOISY"); wait_ms(8000);
    check(rec_is(0, REC_IN, "NOISY") && wavex_status() == TS_OK, "always-busy channel: still confirmed");
    noise = false;

    puts("Nobody there");
    n = a_log(APP_LOG_COUNT, 0, 0);
    chip[APP].frames = 0; drop_mask[APP] = ~0u;
    type("HEY"); press(APP_KEY_MENU); wait_ms(40000);
    check(chip[APP].frames == 8 && !g.tries && g.len == 3 && a_log(APP_LOG_COUNT, 0, 0) == n, "8 tries, then the text is kept");
    press(APP_KEY_MENU); wait_ms(1500); press(APP_KEY_EXIT); wait_ms(3000); press(APP_KEY_EXIT); wait_ms(300);
    check(!g.tries && !app_done, "EXIT cancels, the app stays open");
    press(APP_KEY_EXIT); wait_ms(200); check(!g.len, "EXIT clears the text");
    chip[APP].frames = 0; txf += 60000; type("A"); press(APP_KEY_MENU); wait_ms(3000);
    check(!chip[APP].frames, "repeater offset: nothing sent");
    press(APP_KEY_EXIT); wait_ms(200); press(APP_KEY_EXIT); wait_ms(500);
    check(app_done && chip[APP].reg[0x5A] == 0x1234 && chip[APP].reg[0x5B] == 0x5678 && !chip[APP].keyed, "leaves; the modem's sync word is restored");
    puts("ALL PASSED");
    exit(0);
}
