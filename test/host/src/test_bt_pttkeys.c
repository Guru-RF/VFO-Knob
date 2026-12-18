/* A speaker-mic's PTT keys (components/bt_link/include/bt_pttkeys.h,
 * bt_pttkeys.c; GitHub #54): the companion's one press per FAST FORWARD
 * burst, one release per REWIND, its heartbeat, its letting go; and the
 * knob's -- off until chosen, one device only, a press begun by the
 * device's own key and never by a heartbeat, its end on the release, on
 * the companion's silence, after the longest over, on the device going and
 * on the page turning it off; and the choice as NVS gives it back. The
 * wire's sequences are the ones measured by others (bt_pttkeys.h), made up
 * here: nothing in this test is a capture of a real device. */
#include "tiny.h"
#include "bt_pttkeys.h"

#define S_ 1000000LL                /* a second, in us */

static const uint8_t A[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const uint8_t B[6] = { 0x02, 0x66, 0x77, 0x88, 0x99, 0xAA };
static const uint8_t ZERO[6];
static const uint8_t ONES[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

/* An EVT_PTT payload, as the companion sends it. */
static const uint8_t *ev(int down, int why, const uint8_t bda[6])
{
    static uint8_t p[BT_PK_EVT_LEN];
    p[0] = (uint8_t)down;
    p[1] = (uint8_t)why;
    memcpy(p + 2, bda, 6);
    return p;
}

static int feed(bt_pttkeys_t *k, int down, int why, const uint8_t bda[6], const uint8_t *conn, int64_t t)
{
    return bt_pttkeys_event(k, ev(down, why, bda), BT_PK_EVT_LEN, conn, t);
}

/* ---- the companion's side ---------------------------------------------- */

static void test_keys_burst(void)
{
    CASE("companion: FAST FORWARD's burst is one press, REWIND its release");
    btl_keys_t k = { 0 };
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, false, 0), BTL_KEYS_DOWN);
    CHECK(k.down);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, true, 100000), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, false, 200000), BTL_KEYS_NONE);   /* the burst's second */
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, true, 700000), BTL_KEYS_NONE);
    CHECK(k.down);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_REWIND, false, 5 * S_), BTL_KEYS_UP);
    CHECK(!k.down);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_REWIND, true, 5 * S_ + 100000), BTL_KEYS_NONE);
    CASE("companion: the next press is a press again");
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, false, 9 * S_), BTL_KEYS_DOWN);
}

static void test_keys_others(void)
{
    CASE("companion: a REWIND with no press, releases, other keys: nothing");
    btl_keys_t k = { 0 };
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_REWIND, false, 0), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, true, 0), BTL_KEYS_NONE);
    CHECK(!k.down);
    static const uint8_t others[] = { 0x41, 0x42, 0x44, 0x45, 0x46, 0x4B, 0x4C, 0x00, 0x7F };  /* volume, play ... */
    for (size_t i = 0; i < sizeof others; i++) {
        CHECK_EQ(btl_keys_key(&k, others[i], false, 0), BTL_KEYS_NONE);
        CHECK(!k.down);
    }
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, false, 0), BTL_KEYS_DOWN);
    CHECK_EQ(btl_keys_key(&k, 0x44, false, 0), BTL_KEYS_NONE);    /* PLAY while held: still held */
    CHECK(k.down);
}

static void test_keys_still(void)
{
    CASE("companion: a heartbeat every second while held, none after");
    btl_keys_t k = { 0 };
    CHECK_EQ(btl_keys_tick(&k, 10 * S_), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, false, 0), BTL_KEYS_DOWN);
    CHECK_EQ(btl_keys_tick(&k, 900000), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_tick(&k, 1000000), BTL_KEYS_STILL);
    CHECK_EQ(btl_keys_tick(&k, 1100000), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_tick(&k, 2000000), BTL_KEYS_STILL);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_REWIND, false, 2500000), BTL_KEYS_UP);
    CHECK_EQ(btl_keys_tick(&k, 9 * S_), BTL_KEYS_NONE);
}

static void test_keys_drop(void)
{
    CASE("companion: links gone with a press held: it ends, once");
    btl_keys_t k = { 0 };
    CHECK_EQ(btl_keys_drop(&k), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_FAST_FORWARD, false, 0), BTL_KEYS_DOWN);
    CHECK_EQ(btl_keys_drop(&k), BTL_KEYS_GONE);
    CHECK(!k.down);
    CHECK_EQ(btl_keys_drop(&k), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_tick(&k, 5 * S_), BTL_KEYS_NONE);
    CHECK_EQ(btl_keys_key(&k, BTL_AVRC_REWIND, false, 6 * S_), BTL_KEYS_NONE);
}

/* ---- the knob's side ------------------------------------------------------ */

static void test_off_by_default(void)
{
    CASE("knob: off until chosen -- a fresh start, and nothing kept");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    CHECK(!k.on);
    CHECK(!bt_pttkeys_for(&k, A));
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 0), BT_PK_OFF);
    CHECK(!bt_pttkeys_held(&k, 0, NULL));
    CHECK(!bt_pttkeys_load(&k, NULL, 0));
    CHECK(!k.on);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 0), BT_PK_OFF);
    CHECK(!bt_pttkeys_held(&k, 0, NULL));
}

static void test_load(void)
{
    CASE("knob: the choice as NVS gives it back; anything else is off");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    CHECK(bt_pttkeys_load(&k, A, 6));
    CHECK(k.on);
    CHECK(bt_pttkeys_for(&k, A));
    CHECK(!bt_pttkeys_for(&k, B));
    CHECK(!bt_pttkeys_load(&k, ZERO, 6));
    CHECK(!k.on);
    CHECK(!bt_pttkeys_for(&k, ZERO));
    CHECK(!bt_pttkeys_load(&k, ONES, 6));
    CHECK(!k.on);
    CHECK(!bt_pttkeys_load(&k, A, 5));
    CHECK(!k.on);
    uint8_t seven[7];
    memcpy(seven, A, 6);
    seven[6] = 1;
    CHECK(!bt_pttkeys_load(&k, seven, 7));
    CHECK(!k.on);
    CHECK(!bt_pttkeys_load(&k, A, 0));
    CHECK(!k.on);
}

static void test_press_release(void)
{
    CASE("knob: the device's press keys, its release lets go");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    uint32_t seq = 99;
    CHECK(!bt_pttkeys_held(&k, 0, &seq));
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 1 * S_), BT_PK_PRESS);
    CHECK(bt_pttkeys_held(&k, 1 * S_, &seq));
    CHECK_EQ(seq, 1);
    CHECK_EQ(feed(&k, 1, BTL_PTT_STILL, A, A, 2 * S_), BT_PK_STILL);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 2 * S_ + 500000), BT_PK_REPEAT);
    CHECK(bt_pttkeys_held(&k, 3 * S_, &seq));
    CHECK_EQ(seq, 1);
    CHECK_EQ(feed(&k, 0, BTL_PTT_KEY, A, A, 4 * S_), BT_PK_RELEASE);
    CHECK(!bt_pttkeys_held(&k, 4 * S_, &seq));
    CHECK_EQ(k.ended, BT_PK_END_RELEASE);
    CHECK_EQ(feed(&k, 0, BTL_PTT_KEY, A, A, 4 * S_), BT_PK_IDLE);
    CASE("knob: and the next press is the next");
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 6 * S_), BT_PK_PRESS);
    CHECK(bt_pttkeys_held(&k, 6 * S_, &seq));
    CHECK_EQ(seq, 2);
    CASE("knob: the companion's GONE ends it, as GONE");
    CHECK_EQ(feed(&k, 0, BTL_PTT_GONE, A, A, 7 * S_), BT_PK_RELEASE);
    CHECK(!bt_pttkeys_held(&k, 7 * S_, NULL));
    CHECK_EQ(k.ended, BT_PK_END_GONE);
}

static void test_scope(void)
{
    CASE("knob: another device's keys, or the device not the headset connected: nothing");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, B, B, 0), BT_PK_PEER);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, B, A, 0), BT_PK_PEER);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, B, 0), BT_PK_AWAY);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, NULL, 0), BT_PK_AWAY);
    CHECK(!bt_pttkeys_held(&k, 0, NULL));
    CASE("knob: held, the other device's release ends nothing");
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 0), BT_PK_PRESS);
    CHECK_EQ(feed(&k, 0, BTL_PTT_KEY, B, A, 0), BT_PK_PEER);
    CHECK(bt_pttkeys_held(&k, 0, NULL));
}

static void test_short_and_unknown(void)
{
    CASE("knob: a payload too short, or a why it does not know, keys nothing");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    CHECK_EQ(bt_pttkeys_event(&k, ev(1, BTL_PTT_KEY, A), BT_PK_EVT_LEN - 1, A, 0), BT_PK_SHORT);
    CHECK_EQ(bt_pttkeys_event(&k, ev(1, BTL_PTT_KEY, A), 0, A, 0), BT_PK_SHORT);
    CHECK_EQ(feed(&k, 1, 7, A, A, 0), BT_PK_UNKNOWN);
    CHECK(!bt_pttkeys_held(&k, 0, NULL));
    CASE("knob: a longer payload -- a later protocol's -- reads as its first eight bytes");
    uint8_t p[12];
    memcpy(p, ev(1, BTL_PTT_KEY, A), BT_PK_EVT_LEN);
    memset(p + BT_PK_EVT_LEN, 0xEE, sizeof p - BT_PK_EVT_LEN);
    CHECK_EQ(bt_pttkeys_event(&k, p, sizeof p, A, 0), BT_PK_PRESS);
    CASE("knob: a release with a why it does not know still lets go");
    CHECK_EQ(feed(&k, 0, 7, A, A, 1 * S_), BT_PK_RELEASE);
    CHECK(!bt_pttkeys_held(&k, 1 * S_, NULL));
    CHECK_EQ(k.ended, BT_PK_END_GONE);
}

static void test_heartbeat_never_keys(void)
{
    CASE("knob: a heartbeat with no press held keys nothing");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    CHECK_EQ(feed(&k, 1, BTL_PTT_STILL, A, A, 0), BT_PK_IDLE);
    CHECK(!bt_pttkeys_held(&k, 0, NULL));
    CHECK_EQ(k.seq, 0);
}

static void test_deadman(void)
{
    CASE("knob: heartbeats keep a press; their silence ends it");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 0), BT_PK_PRESS);
    for (int s = 1; s <= 20; s++) {
        CHECK_EQ(feed(&k, 1, BTL_PTT_STILL, A, A, s * S_), BT_PK_STILL);
        CHECK(bt_pttkeys_held(&k, s * S_ + 900000, NULL));
    }
    /* The last word at 20 s. */
    CHECK(bt_pttkeys_held(&k, 20 * S_ + BT_PK_DEAD_US, NULL));
    CHECK(!bt_pttkeys_held(&k, 20 * S_ + BT_PK_DEAD_US + 1, NULL));
    CHECK_EQ(k.ended, BT_PK_END_SILENT);
    CASE("knob: a late heartbeat, or the late release, keys nothing again");
    CHECK_EQ(feed(&k, 1, BTL_PTT_STILL, A, A, 25 * S_), BT_PK_IDLE);
    CHECK(!bt_pttkeys_held(&k, 25 * S_, NULL));
    CHECK_EQ(feed(&k, 0, BTL_PTT_KEY, A, A, 26 * S_), BT_PK_IDLE);
    CHECK_EQ(k.ended, BT_PK_END_SILENT);
    CASE("knob: the next press keys");
    uint32_t seq = 0;
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 30 * S_), BT_PK_PRESS);
    CHECK(bt_pttkeys_held(&k, 30 * S_, &seq));
    CHECK_EQ(seq, 2);
}

static void test_longest_over(void)
{
    CASE("knob: a press held the longest over ends, heartbeats or not");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 0), BT_PK_PRESS);
    int64_t t = 0;
    for (t = S_; t < BT_PK_MAX_US; t += S_) {
        feed(&k, 1, BTL_PTT_STILL, A, A, t);
        if (!bt_pttkeys_held(&k, t, NULL)) break;
    }
    CHECK_EQ(t, BT_PK_MAX_US);
    CHECK(bt_pttkeys_held(&k, BT_PK_MAX_US, NULL));
    CHECK(!bt_pttkeys_held(&k, BT_PK_MAX_US + 1, NULL));
    CHECK_EQ(k.ended, BT_PK_END_LONG);
    CASE("knob: the companion goes on saying it is held: nothing");
    CHECK_EQ(feed(&k, 1, BTL_PTT_STILL, A, A, BT_PK_MAX_US + S_), BT_PK_IDLE);
    CHECK(!bt_pttkeys_held(&k, BT_PK_MAX_US + S_, NULL));
    CASE("knob: released and pressed again: a new over");
    CHECK_EQ(feed(&k, 0, BTL_PTT_KEY, A, A, BT_PK_MAX_US + 2 * S_), BT_PK_IDLE);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, BT_PK_MAX_US + 3 * S_), BT_PK_PRESS);
    CHECK(bt_pttkeys_held(&k, BT_PK_MAX_US + 3 * S_, NULL));
}

static void test_lost(void)
{
    CASE("knob: the device or the companion gone with a press held: it ends");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    bt_pttkeys_lost(&k);
    CHECK_EQ(k.ended, BT_PK_END_NONE);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 0), BT_PK_PRESS);
    bt_pttkeys_lost(&k);
    CHECK(!bt_pttkeys_held(&k, 0, NULL));
    CHECK_EQ(k.ended, BT_PK_END_LOST);
    CHECK_EQ(feed(&k, 1, BTL_PTT_STILL, A, A, S_), BT_PK_IDLE);
    CHECK(!bt_pttkeys_held(&k, S_, NULL));
    CHECK(k.on);                    /* the choice stays: it is the device's */
}

static void test_choose(void)
{
    CASE("knob: turned off with a press held: it ends, and nothing more is taken");
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 0), BT_PK_PRESS);
    bt_pttkeys_choose(&k, A, true);                 /* the same again: held still */
    CHECK(bt_pttkeys_held(&k, 0, NULL));
    bt_pttkeys_choose(&k, NULL, false);
    CHECK(!bt_pttkeys_held(&k, 0, NULL));
    CHECK_EQ(k.ended, BT_PK_END_OFF);
    CHECK(!bt_pttkeys_for(&k, A));
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, S_), BT_PK_OFF);
    CASE("knob: another device chosen with a press held: it ends");
    bt_pttkeys_choose(&k, A, true);
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 2 * S_), BT_PK_PRESS);
    bt_pttkeys_choose(&k, B, true);
    CHECK(!bt_pttkeys_held(&k, 2 * S_, NULL));
    CHECK_EQ(k.ended, BT_PK_END_OFF);
    CHECK(bt_pttkeys_for(&k, B));
    CHECK(!bt_pttkeys_for(&k, A));
    CHECK_EQ(feed(&k, 1, BTL_PTT_KEY, A, A, 3 * S_), BT_PK_PEER);
    CASE("knob: an address of zeros or ones is no device: off");
    bt_pttkeys_choose(&k, ZERO, true);
    CHECK(!k.on);
    bt_pttkeys_choose(&k, ONES, true);
    CHECK(!k.on);
}

/* The two together, on the sequence measured by others: FAST FORWARD
 * pressed and released, again half a second later, the button held five
 * seconds, REWIND pressed and released. */
static void test_end_to_end(void)
{
    CASE("both: the measured sequence is one over, five seconds long");
    btl_keys_t c = { 0 };
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    struct { int64_t t; uint8_t op; bool rel; } wire[] = {
        { 0,       BTL_AVRC_FAST_FORWARD, false }, { 80000,   BTL_AVRC_FAST_FORWARD, true },
        { 300000,  BTL_AVRC_FAST_FORWARD, false }, { 800000,  BTL_AVRC_FAST_FORWARD, true },
        { 5300000, BTL_AVRC_REWIND, false },       { 5380000, BTL_AVRC_REWIND, true },
    };
    int presses = 0, releases = 0, stills = 0, keyed_ms = -1, unkeyed_ms = -1;
    size_t w = 0;
    for (int64_t t = 0; t <= 8 * S_; t += 100000) {     /* the companion's loop: 100 ms */
        int out[4], no = 0;
        for (; w < sizeof wire / sizeof wire[0] && wire[w].t <= t; w++)
            out[no++] = btl_keys_key(&c, wire[w].op, wire[w].rel, t);
        out[no++] = btl_keys_tick(&c, t);
        for (int i = 0; i < no; i++) {
            if (out[i] == BTL_KEYS_NONE) continue;
            const int down = out[i] == BTL_KEYS_DOWN || out[i] == BTL_KEYS_STILL;
            const int why  = out[i] == BTL_KEYS_STILL ? BTL_PTT_STILL : out[i] == BTL_KEYS_GONE ? BTL_PTT_GONE
                                                                                                : BTL_PTT_KEY;
            const int r = feed(&k, down, why, A, A, t);
            presses  += r == BT_PK_PRESS;
            releases += r == BT_PK_RELEASE;
            stills   += r == BT_PK_STILL;
        }
        const bool held = bt_pttkeys_held(&k, t, NULL);
        if (held && keyed_ms < 0) keyed_ms = (int)(t / 1000);
        if (!held && keyed_ms >= 0 && unkeyed_ms < 0) unkeyed_ms = (int)(t / 1000);
    }
    CHECK_EQ(presses, 1);
    CHECK_EQ(releases, 1);
    CHECK_EQ(stills, 5);
    CHECK_EQ(keyed_ms, 0);
    CHECK_EQ(unkeyed_ms, 5300);
}

/* What would happen were a device to send FAST FORWARD over and over while
 * held and nothing at its release -- told of in an old note, never seen in
 * code or capture: the over is held to the longest one, no further. The
 * bench says which it is before this ships (docs/headset.md). */
static void test_stream_bounded(void)
{
    CASE("both: FAST FORWARD repeated with no REWIND is one over, ended at the longest");
    btl_keys_t c = { 0 };
    bt_pttkeys_t k;
    bt_pttkeys_init(&k);
    bt_pttkeys_choose(&k, A, true);
    int presses = 0;
    int64_t t, unkeyed = -1;
    for (t = 0; t <= BT_PK_MAX_US + 10 * S_; t += 100000) {
        if (t <= 20 * S_ && t % 600000 == 0) {
            const int r = btl_keys_key(&c, BTL_AVRC_FAST_FORWARD, false, t);
            if (r == BTL_KEYS_DOWN) presses += feed(&k, 1, BTL_PTT_KEY, A, A, t) == BT_PK_PRESS;
        }
        if (btl_keys_tick(&c, t) == BTL_KEYS_STILL) feed(&k, 1, BTL_PTT_STILL, A, A, t);
        if (!bt_pttkeys_held(&k, t, NULL) && unkeyed < 0 && presses) unkeyed = t;
    }
    CHECK_EQ(presses, 1);
    CHECK(unkeyed > 0);
    CHECK(unkeyed <= BT_PK_MAX_US + 100000);
    CHECK_EQ(k.ended, BT_PK_END_LONG);
}

static void test_names(void)
{
    CASE("knob: every end has a name for the log");
    for (uint8_t e = BT_PK_END_NONE; e <= BT_PK_END_OFF; e++) CHECK(bt_pttkeys_end_name(e)[0] != '?');
    CHECK_STR(bt_pttkeys_end_name(200), "?");
}

T_MAIN({
    test_keys_burst();
    test_keys_others();
    test_keys_still();
    test_keys_drop();
    test_off_by_default();
    test_load();
    test_press_release();
    test_scope();
    test_short_and_unknown();
    test_heartbeat_never_keys();
    test_deadman();
    test_longest_over();
    test_lost();
    test_choose();
    test_end_to_end();
    test_stream_bounded();
    test_names();
})
