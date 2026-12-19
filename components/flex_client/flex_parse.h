/* The FlexRadio API's text, parsed: what the radio says about its memories
 * and its antennas, and what it broadcasts on the LAN to be found. Pure C --
 * no ESP-IDF -- so test/host takes it exactly as the knob does.
 *
 * The API's values carry no spaces: a space in a name is sent as 0x7F, and
 * comes back here as a space. */
#ifndef FLEX_PARSE_H
#define FLEX_PARSE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "flex_bands.h"

/* The value of `key` in a space-separated key=value list, NUL-terminated in
 * `out`. The key must start a word: "tx" is not "rit_tx". */
bool flex_kv(const char *line, const char *key, char *out, size_t cap);

/* "14.100000" MHz to Hz, without float: 24 bits of mantissa would round a
 * 54 MHz frequency to several Hz. */
bool flex_kv_mhz(const char *line, const char *key, int64_t *hz);

/* --- a radio's discovery broadcast ------------------------------------------
 * Once a second every radio on the LAN broadcasts, to UDP 4992, a VITA-49
 * packet -- extension data, FlexRadio's OUI, packet class 0xFFFF -- whose
 * payload is key=value text: model=FLEX-6600 serial=... nickname=... ip=...
 * port=4992 status=Available, and who is on it. Bare text, as some
 * gateways send it, is taken too. */
typedef struct {
    char     serial[24];
    char     model[16];
    char     nickname[24];
    char     callsign[16];
    char     ip[16];             /* "" where it said none: its sender's, then */
    char     version[24];
    char     status[16];         /* "Available", "In_Use" ... */
    char     who[32];            /* the stations on it, or whoever uses it */
    uint16_t port;               /* 4992 where it said none */
} flex_disc_t;

/* False for anything not a radio's: another kind of VITA-49 packet, or no
 * serial number. */
bool flex_disc_parse(const uint8_t *b, size_t n, flex_disc_t *out);

/* --- the memory channels ------------------------------------------------------
 * `sub memories all` brings one status per memory -- "memory 3 owner=ON6URE
 * group= freq=145.600000 name=ON0ORA mode=FM repeater=DOWN
 * repeater_offset=0.600000 tone_mode=CTCSS_TX tone_value=79.7
 * rx_filter_low=-8000 rx_filter_high=8000 ..." -- then another as one
 * changes, with what changed, and "memory 3 removed" when one goes. */
typedef struct {
    uint16_t idx;                /* the radio's number for it */
    int64_t  hz;
    int32_t  offset_hz;          /* the repeater's shift, Hz */
    int32_t  lo, hi;             /* its receive filter; both 0: the mode's own */
    uint16_t tone_dhz;           /* the CTCSS tone, 0.1 Hz */
    bool     tone_on;            /* ...sent */
    int8_t   duplex;             /* -1 DOWN, 0 SIMPLEX, +1 UP */
    char     mode[8];            /* lower case, as the editors name them */
    char     name[17];
} flex_mem_t;

/* "memory <n> ...": n, or -1 for a status that is not a memory's. */
int  flex_mem_index(const char *body);

/* What the status says, into `m` -- the memory as it was, or zeroes for a
 * new one: a key it does not carry leaves that field alone. *removed when
 * the radio says the memory is gone. */
void flex_mem_parse(const char *body, flex_mem_t *m, bool *removed);

/* The memories kept in order of frequency, then of their numbers: where the
 * one numbered idx is (-1 none); one put in -- in place of the one with its
 * number -- returning where it went (-1: no room); one taken out; the one
 * nearest a frequency; one on it, within tol Hz (-1 none). */
int  flex_mem_find(const flex_mem_t *list, int n, uint16_t idx);
int  flex_mem_put(flex_mem_t *list, int *n, int cap, const flex_mem_t *m);
bool flex_mem_drop(flex_mem_t *list, int *n, uint16_t idx);
int  flex_mem_nearest(const flex_mem_t *list, int n, int64_t hz);
int  flex_mem_on(const flex_mem_t *list, int n, int64_t hz, int32_t tol);

/* --- lists of names, as a slice gives its antennas: "ANT1,ANT2,RX_A" ---------
 * How many, and the place of one (-1 if it is not there). */
int  flex_list_count(const char *list);
int  flex_list_find(const char *list, const char *name);

/* --- the MIC profile name the configuration page keeps ------------------------
 * For the knob's own station (GitHub #31): kept on the knob and shown on its
 * page, and never sent to the radio -- the knob loads no profile. */
#define FLEX_PROF_NAME_MAX 40           /* characters, without the NUL */

/* A name a FlexRadio profile can have, as SmartSDR's clients quote it: 1 to
 * FLEX_PROF_NAME_MAX printable ASCII characters, neither starting nor ending
 * with a space, and none of " \ | ^ * = -- the quotes around a name, the
 * API's separators, the caret between names in a list, the star of unsaved
 * changes, the equals sign that FlexLib splits a profile status at. */
bool flex_prof_name_ok(const char *name);

/* --- the configuration page's form -------------------------------------------
 * One field of an application/x-www-form-urlencoded body, decoded: '+' a
 * space, %XX its byte. 1 when it is there, whole in out; 0 when the key is
 * absent; -1 when it is there but unusable -- a %-escape broken, a byte that
 * decodes to NUL, a value that does not fit whole: never cut short. Out is
 * "" but for 1. */
int  flex_form_field(const char *body, const char *key, char *out, size_t cap);
/* Whether body is that one field and nothing else: "key=..." with no other
 * field beside it, not even an empty one, and no second key=. */
bool flex_form_only(const char *body, const char *key);

/* --- the radio's own bands beyond HF and 6 m (GitHub #52) ----------------------
 * Where every FlexRadio the knob works receives, the only place it keys: 30
 * kHz to 54 MHz, its HF and 6 m. Above that a FLEX-6700's receiver has its
 * own 2 m, 135 to 165 MHz (FlexRadio's FLEX-6700 brochure; FlexLib's
 * ModelInfo gives "FLEX-6700" alone Has2Meters, not the 6700R) -- a band of
 * its own, no transverter (SmartSDR's guide, 31.2) -- and the transverters
 * SmartSDR has go wherever their RF is: the face shows to 99999.999 MHz. */
#define FLEX_NATIVE_LO     30000LL
#define FLEX_NATIVE_HI     54000000LL
#define FLEX_FACE_MAX      99999999999LL
#define FLEX_6700_2M_LO    135000000LL
#define FLEX_6700_2M_HI    165000000LL
/* Where a FLEX-6700's own 2 m opens: SmartSDR's guide's own "144.2" (31.2). */
#define FLEX_6700_2M_AT    144200000LL

/* A frequency in MHz as the radio writes it -- "144", "1296.000000",
 * "10368.1" -- to Hz, exactly: up to 6 digits, then a point and digits, any
 * past the sixth zeros. False for anything else ("nan", "-1", "1e3", "144.",
 * "1296.1234567"), *hz as it was. */
bool flex_mhz(const char *v, int64_t *hz);
/* ...and back, as `slice tune` sends it: "10368.100000". */
void flex_mhz_text(int64_t hz, char *out, size_t cap);

/* --- transverters ----------------------------------------------------------------
 * `sub xvtr all` brings one status per transverter SmartSDR's Radio Setup has
 * (its Xvtr tab) -- "xvtr 0 name=2m rf_freq=144 if_freq=28 lo_error=0
 * max_power=0 rx_gain=0 order=0 rx_only=1 is_valid=1 preferred=1
 * two_meter_int=1", as FlexLib's Xvtr.cs reads it -- then one as one
 * changes, with what changed, and "xvtr 0 in_use=0" when one goes. Its RF
 * and IF are one frequency each: the radio says no edges for its band. */
#define FLEX_XVTR_MAX 16              /* kept; any more are left out, and the log says so */

typedef struct {
    int16_t  idx;                     /* the radio's number for it */
    bool     have_rf;                 /* rf_freq said, and read */
    bool     valid;                   /* is_valid: SmartSDR has what it needs to use it */
    bool     rx_only;
    uint8_t  order;
    int64_t  rf_hz, if_hz;
    char     name[FLEX_BAND_NAME];
} flex_xvtr_t;

/* "xvtr <n> ...": n (0 to 255), or -1 for a status that is not a transverter's. */
int  flex_xvtr_index(const char *body);

/* What the status says, into x -- the transverter as it was, or zeroes for a
 * new one: a key it does not carry, or carries unreadable, leaves that field
 * alone. *removed when the radio says it is gone (in_use=0). */
void flex_xvtr_parse(const char *body, flex_xvtr_t *x, bool *removed);

/* One status into the list of them (n of them, cap at most): the one it
 * names changed, made -- from zeroes -- or taken out. 1 when what
 * flex_bands_build() makes of the list may have changed, 0 when not, -1 for
 * a status that is not a transverter's, or one more than there is room for. */
int  flex_xvtr_status(flex_xvtr_t *list, int *n, int cap, const char *body);

/* The bands the chooser offers after 6 m: a FLEX-6700's own 2 m (its model
 * exactly), opening at FLEX_6700_2M_AT; and every transverter SmartSDR calls
 * valid with its RF above 54 MHz and on the face, opening there -- where
 * SmartSDR's band button puts it the first time (31.1) -- by its name, or
 * its RF's whole MHz where it has none. In order of frequency; transverters
 * on one frequency once, the first by order and number; those and the
 * 6700's 2 m beside a transverter inside it marked shared: a frequency
 * asked for goes to the band the radio picks (31.2). How many, at most cap. */
int  flex_bands_build(const char *model, const flex_xvtr_t *x, int nx, flex_band_t *out, int cap);

/* A panadapter's status: whether it says which transverter it is on --
 * "xvtr=1296", or "xvtr=" for none (FlexLib's Panadapter.cs) -- and its
 * name, spaces back, cut to fit. */
bool flex_pan_xvtr(const char *line, char *name, size_t cap);

/* Where the dial may take the slice from f, into [*lo, *hi]: on HF and 6 m,
 * 30 kHz to 54 MHz, as ever; on a FLEX-6700's own 2 m, its receiver's 135
 * to 165 MHz; above 54 MHz on anything else -- a transverter's band, whose
 * edges the radio keeps to itself -- from 54 MHz up to the face's last
 * digit, the radio refusing what it has no band for. False, *lo and *hi
 * untouched, where f is none of these (the client keeps HF's then). */
bool flex_dial_bounds(const char *model, const char *xvtr, int64_t f, int64_t *lo, int64_t *hi);

/* Whether the knob may key here: on HF and 6 m alone, with no transverter in
 * the way (xvtr, the panadapter's name for one, NULL or ""). Above 54 MHz --
 * a FLEX-6700's 2 m, every transverter band -- it only listens. */
bool flex_tx_here(int64_t f, const char *xvtr);

#endif /* FLEX_PARSE_H */
