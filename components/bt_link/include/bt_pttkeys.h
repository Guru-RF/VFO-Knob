/* A speaker-mic's PTT keys (GitHub #54).
 *
 * The Abbree speaker-mic (it calls itself KST_vHMIC010) is a hands-free
 * headset to the knob, but its big PTT button says nothing on the
 * hands-free link while the call's audio is open. It sends that button as a
 * music remote's two keys, over AVRCP: FAST FORWARD pressed as it goes down
 * (twice, as a rule: a tap, then the same key held half a second) and REWIND
 * pressed as it comes up. It opens its AVRCP only once an A2DP link to it is
 * up, and keeps that link only if the companion opened it: one it opens
 * itself it closes again about 4 s later, its AVRCP with it. Measured by
 * others: with btmon (pyopower/ptt-bridge) and on an ESP32 with this one's
 * Bluetooth stack (pyopower/pttLoRa). SVXConnect for Android acts on the
 * same two keys. This knob had not heard them itself when this was written:
 * docs/headset.md says what to check on the bench.
 *
 * Off unless the configuration page turns it on, and then for one device:
 * its address. The knob tells the companion which (BTL_CMD_PTT_KEYS), after
 * each hello and every 5 s; the companion keeps it in RAM only, holds an
 * A2DP link -- never a stream -- to that device alone, and passes on its
 * keys only. The knob keys on that device's press only, refused the ways
 * every other PTT is, and lets go on its release, on its going, on the
 * companion's silence, and after the longest over.
 *
 * Pure C: both chips build it, and test/host tests it. */
#ifndef BT_PTTKEYS_H
#define BT_PTTKEYS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* AVRCP's operation ids for the two keys (the PASS THROUGH command's), as
 * esp_avrc_api.h has them: ESP_AVRC_PT_CMD_REWIND and _FAST_FORWARD. */
#define BTL_AVRC_REWIND       0x48
#define BTL_AVRC_FAST_FORWARD 0x49

/* EVT_PTT's why. */
enum {
    BTL_PTT_KEY   = 0,         /* the device's key: down, the press begins; up, it ends */
    BTL_PTT_STILL = 1,         /* down, every second while a press is held: the knob's deadman */
    BTL_PTT_GONE  = 2,         /* up: the press ended without its key -- the device's links went,
                                  the knob turned it off, or the companion let go of the device */
};

/* ---- the companion's side --------------------------------------------- */

/* Its heartbeat while a press is held (BTL_PTT_STILL). */
#define BTL_KEYS_STILL_US 1000000

/* One press, however many FAST FORWARDs it brings; one release. */
typedef struct {
    bool    down;
    int64_t sent_us;           /* the last EVT_PTT down sent */
} btl_keys_t;

/* What to send the knob: nothing, or EVT_PTT down (KEY or STILL) or up
 * (KEY or GONE). */
enum { BTL_KEYS_NONE = 0, BTL_KEYS_DOWN, BTL_KEYS_STILL, BTL_KEYS_UP, BTL_KEYS_GONE };

/* A key from the chosen device's remote control: its operation id, and
 * whether this is its press or its release. Only presses count -- each key
 * is pressed once a press -- and only these two keys. */
static inline int btl_keys_key(btl_keys_t *k, uint8_t op, bool released, int64_t now)
{
    if (released) return BTL_KEYS_NONE;
    if (op == BTL_AVRC_FAST_FORWARD) {
        if (k->down) return BTL_KEYS_NONE;   /* the press's second, or a repeat */
        k->down    = true;
        k->sent_us = now;
        return BTL_KEYS_DOWN;
    }
    if (op == BTL_AVRC_REWIND && k->down) {
        k->down = false;
        return BTL_KEYS_UP;
    }
    return BTL_KEYS_NONE;
}

/* Each pass of the companion's loop. */
static inline int btl_keys_tick(btl_keys_t *k, int64_t now)
{
    if (!k->down || now - k->sent_us < BTL_KEYS_STILL_US) return BTL_KEYS_NONE;
    k->sent_us = now;
    return BTL_KEYS_STILL;
}

/* The device's links went, or the knob turned the keys off: a press held
 * ends. */
static inline int btl_keys_drop(btl_keys_t *k)
{
    if (!k->down) return BTL_KEYS_NONE;
    k->down = false;
    return BTL_KEYS_GONE;
}

/* ---- the knob's side --------------------------------------------------- */

/* No word of a press held for this long -- the companion says STILL every
 * second -- and it ends: a release lost on the wire, a companion gone. */
#define BT_PK_DEAD_US 3500000
/* The longest over a press keys: then it ends, and the next press keys
 * again. A safety net, for a release that never comes. */
#define BT_PK_MAX_US  (180LL * 1000000)

/* EVT_PTT's payload: u8 down, u8 BTL_PTT_*, bda[6]. */
#define BT_PK_EVT_LEN 8

/* Why a press ended (bt_pttkeys_t's ended). */
enum {
    BT_PK_END_NONE = 0,
    BT_PK_END_RELEASE,         /* its key came up */
    BT_PK_END_GONE,            /* the companion said it ended without its key */
    BT_PK_END_SILENT,          /* no word of it for BT_PK_DEAD_US */
    BT_PK_END_LONG,            /* held BT_PK_MAX_US */
    BT_PK_END_LOST,            /* the device, or the companion, went */
    BT_PK_END_OFF,             /* the page turned the keys off, or chose another device */
};

/* What bt_pttkeys_event() made of an EVT_PTT. */
enum {
    BT_PK_PRESS = 0,           /* a press begins */
    BT_PK_REPEAT,              /* down again while held: kept */
    BT_PK_STILL,               /* the heartbeat of the press held */
    BT_PK_RELEASE,             /* the press held ends */
    BT_PK_IDLE,                /* up, or a heartbeat, with no press held: nothing */
    BT_PK_SHORT,               /* too short to read: ignored */
    BT_PK_OFF,                 /* the keys are off: ignored */
    BT_PK_PEER,                /* another device's: ignored */
    BT_PK_AWAY,                /* the device is not the headset connected: ignored */
    BT_PK_UNKNOWN,             /* a why this knob does not know: ignored */
};

typedef struct {
    bool     on;               /* the page turned the keys on, for bda */
    uint8_t  bda[6];
    bool     down;             /* a press held */
    uint32_t seq;              /* presses begun since the knob started */
    int64_t  heard_us;         /* the last word of the press held */
    int64_t  down_us;          /* when it began */
    uint8_t  ended;            /* why the last press ended: BT_PK_END_* */
} bt_pttkeys_t;

/* Off, nothing held. */
void bt_pttkeys_init(bt_pttkeys_t *k);
/* The page's choice: on for bda, or off (bda then unused). A press held
 * ends -- unless it is the same choice again. */
void bt_pttkeys_choose(bt_pttkeys_t *k, const uint8_t bda[6], bool on);
/* On for this device. */
bool bt_pttkeys_for(const bt_pttkeys_t *k, const uint8_t bda[6]);
/* An EVT_PTT, its payload p[n]; conn the headset connected now (NULL none:
 * no link, or a speaker). BT_PK_*. A press begins only on the device's own
 * key, never on a heartbeat. */
int  bt_pttkeys_event(bt_pttkeys_t *k, const uint8_t *p, size_t n, const uint8_t *conn, int64_t now);
/* The device, or the companion, went: a press held ends. */
void bt_pttkeys_lost(bt_pttkeys_t *k);
/* A press held now -- false once it has ended, here too: no word of it for
 * BT_PK_DEAD_US, or held BT_PK_MAX_US. seq: the press's number (may be
 * NULL). */
bool bt_pttkeys_held(bt_pttkeys_t *k, int64_t now, uint32_t *seq);
/* The choice as kept (NVS): the device's address, six bytes; none, off.
 * Anything else read back is off. */
bool bt_pttkeys_load(bt_pttkeys_t *k, const void *blob, size_t n);
/* A name for BT_PK_END_*, for the log. */
const char *bt_pttkeys_end_name(uint8_t end);

#endif /* BT_PTTKEYS_H */
