/* What WaveX's extracted TEXT code needs around it. */
#undef A
#undef B
#undef MSG_MAX
#define R32(x) wx_port
static volatile uint32_t wx_port;
#define GPIOC 0
#define BSRR 0
#define BRR 0
#define LAMP 0
#define MIC_AUTO 0
#define T_CHARS 25u
#define T_MAX 50u
#define T_LOG 5u
enum { TS_NONE, TS_GOT, TS_SENDING, TS_OK, TS_FAIL };
enum { SCR_HOME, SCR_TEXT };
static struct { uint8_t st, len; char t[T_MAX]; } tlog[T_LOG];
static uint8_t t_out[T_MAX], t_rx[32], t_join[T_MAX];
static uint32_t t_now, t_me, t_nextid, t_outlen, t_outid, t_pending, t_tries, t_retry_at, t_lastbusy, t_reply_due,
    t_reply_at, t_reply_to, t_reply_id, t_rxact, t_rxi, t_join_act, t_join_from, t_join_id, t_join_total, t_join_have,
    t_join_at, t_has_last, t_last_from, t_last_id, t_outslot, t_can_tx, t_note_left, t_self, t_ntx, t_ndone, t_nsync,
    t_nok, t_nbad, t_say_due, t_say_slot, t_tapleft, t_tapkey, t_heard0, t_mdc, t_neg;
static uint32_t in_menu = SCR_TEXT, cid, tail_on, tx_plain, txing, text_hush, is_open, tone_lost, dt_sig, dw_phase, no_speak = 1, freq;
static const char *t_note;
static void rf_write(uint32_t r, uint32_t v) { chip_write(WAVEX, r, (uint16_t)v); }
static uint32_t rf_read(uint32_t r) { return chip_read(WAVEX, r); }
static void delay_ms(uint32_t ms) { sleep_ms(WAVEX, ms); }
static uint32_t udiv(uint32_t n, uint32_t d, uint32_t *r) { *r = n % d; return n / d; }
static void tx_start(void) { sleep_ms(WAVEX, 20); chip[WAVEX].keyed = true; }
static void tx_stop(void) { unkey(WAVEX); }
static uint32_t sq_look(uint32_t f) { (void)f; return 100; }
static void bt_line(char c, const char *s, uint32_t n) { (void)c; (void)s; (void)n; }
static void t_draw_msgs(void) {}
static void t_draw_note(void) {}
static void bl_wake(void) {}
static void msg_chime(void) {}
static void nb_show(uint32_t i) { (void)i; }
static void speak(const char *s, uint32_t n) { (void)s; (void)n; }
static void squelch(uint32_t n) { (void)n; }
static uint32_t rx_tone(void) { return 0; }
static uint32_t rx_dcs(void) { return 0; }
static void dtmf_got(uint32_t c) { (void)c; }
static void mdc_take(void) {}
static uint32_t t_store(const uint8_t *s, uint32_t n, uint32_t st)
{
    for (uint32_t i = 0; i + 1 < T_LOG; i++) tlog[i] = tlog[i + 1];     /* the newest is always the last */
    memset(&tlog[T_LOG - 1], 0, sizeof tlog[0]);
    tlog[T_LOG - 1].st = (uint8_t)st; tlog[T_LOG - 1].len = (uint8_t)n; memcpy(tlog[T_LOG - 1].t, s, n);
    return T_LOG - 1;
}
#include "wavex_part.h"
static const char *wx_send;
static void wavex_start(void) { t_me = 0x77; t_can_tx = 1; t_modem_rx(); }
static void wavex_step(void)
{
    if (wx_send) { const char *s = wx_send; wx_send = 0; t_start_send((const uint8_t *)s, strlen(s) > T_MAX ? T_MAX : strlen(s)); }
    t_poll();
}
static void wavex_send(const char *s) { wx_send = s; }
static bool wavex_got(const char *s)
{
    return tlog[T_LOG - 1].st == TS_GOT && tlog[T_LOG - 1].len == strlen(s) && !memcmp(tlog[T_LOG - 1].t, s, strlen(s));
}
static uint32_t wavex_status(void)
{
    for (int i = T_LOG - 1; i >= 0; i--) if (tlog[i].st > TS_GOT) return tlog[i].st;
    return TS_NONE;
}
