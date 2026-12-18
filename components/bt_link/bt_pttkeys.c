/* A speaker-mic's PTT keys, the knob's side (bt_pttkeys.h). Plain C: no
 * IDF, no clock of its own, no I/O -- bt_link.c holds it under its lock and
 * says what time it is. */
#include <string.h>
#include "bt_pttkeys.h"

/* An address of all zeros, or all ones, is nobody's. */
static bool real(const uint8_t *bda)
{
    static const uint8_t zero[6], ones[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    return bda && memcmp(bda, zero, 6) && memcmp(bda, ones, 6);
}

static void end(bt_pttkeys_t *k, uint8_t why)
{
    if (!k->down) return;
    k->down  = false;
    k->ended = why;
}

void bt_pttkeys_init(bt_pttkeys_t *k)
{
    memset(k, 0, sizeof *k);
}

void bt_pttkeys_choose(bt_pttkeys_t *k, const uint8_t bda[6], bool on)
{
    on = on && real(bda);
    if (on && k->on && !memcmp(k->bda, bda, 6)) return;    /* the same again */
    end(k, BT_PK_END_OFF);
    k->on = on;
    if (on) memcpy(k->bda, bda, 6);
    else    memset(k->bda, 0, sizeof k->bda);
}

bool bt_pttkeys_for(const bt_pttkeys_t *k, const uint8_t bda[6])
{
    return k->on && bda && !memcmp(k->bda, bda, 6);
}

int bt_pttkeys_event(bt_pttkeys_t *k, const uint8_t *p, size_t n, const uint8_t *conn, int64_t now)
{
    if (!p || n < BT_PK_EVT_LEN) return BT_PK_SHORT;
    if (!k->on) return BT_PK_OFF;
    const bool    down = p[0] != 0;
    const uint8_t why  = p[1];
    if (memcmp(p + 2, k->bda, 6)) return BT_PK_PEER;
    /* Its keys count only while it is the headset connected: the
     * companion's word of it, and the state the knob has, agree. */
    if (!conn || memcmp(conn, k->bda, 6)) return BT_PK_AWAY;
    if (!down) {
        /* Any release lets go -- one of a kind this knob does not know
         * too: letting go is never wrong. */
        if (!k->down) return BT_PK_IDLE;
        end(k, why == BTL_PTT_KEY ? BT_PK_END_RELEASE : BT_PK_END_GONE);
        return BT_PK_RELEASE;
    }
    if (why == BTL_PTT_KEY) {
        if (k->down) {
            k->heard_us = now;
            return BT_PK_REPEAT;
        }
        k->down     = true;
        k->seq++;
        k->down_us  = now;
        k->heard_us = now;
        k->ended    = BT_PK_END_NONE;
        return BT_PK_PRESS;
    }
    if (why == BTL_PTT_STILL) {
        /* A heartbeat keeps a press held; it never begins one -- nor one
         * ended here, which only the device's own key begins again. */
        if (!k->down) return BT_PK_IDLE;
        k->heard_us = now;
        return BT_PK_STILL;
    }
    return BT_PK_UNKNOWN;
}

void bt_pttkeys_lost(bt_pttkeys_t *k)
{
    end(k, BT_PK_END_LOST);
}

bool bt_pttkeys_held(bt_pttkeys_t *k, int64_t now, uint32_t *seq)
{
    if (k->down && now - k->heard_us > BT_PK_DEAD_US) end(k, BT_PK_END_SILENT);
    if (k->down && now - k->down_us > BT_PK_MAX_US) end(k, BT_PK_END_LONG);
    if (seq) *seq = k->seq;
    return k->down;
}

bool bt_pttkeys_load(bt_pttkeys_t *k, const void *blob, size_t n)
{
    bt_pttkeys_init(k);
    if (n == 6 && real(blob)) {
        k->on = true;
        memcpy(k->bda, blob, 6);
    }
    return k->on;
}

const char *bt_pttkeys_end_name(uint8_t e)
{
    static const char *const names[] = {
        [BT_PK_END_NONE]    = "none",
        [BT_PK_END_RELEASE] = "released",
        [BT_PK_END_GONE]    = "ended by the second chip",
        [BT_PK_END_SILENT]  = "no word of it for 3.5 s",
        [BT_PK_END_LONG]    = "held 3 minutes",
        [BT_PK_END_LOST]    = "the speaker-mic or the second chip went",
        [BT_PK_END_OFF]     = "turned off on the page",
    };
    return e < sizeof names / sizeof names[0] && names[e] ? names[e] : "?";
}
