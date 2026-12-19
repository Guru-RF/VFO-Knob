/* Round 360x360 VFO display.
 *
 * Geometry: 21.5% of a square layout falls off this glass, concentrated exactly
 * where rectangular conventions put the important things. Every widget is kept
 * inside r=168 (12 px of slack for bezel and lens misalignment).
 *
 * The frequency readout is NINE SEPARATE LABELS on a fixed pitch, not one
 * label. A single label invalidates the whole 322x76 band -- about 49 kB and
 * 2.5 ms of QSPI -- on every detent; per-digit touches roughly 6 kB. That is
 * the single most important implementation decision on this screen.
 */
#ifndef VFO_UI_H
#define VFO_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "net_prov.h"

esp_err_t ui_init(void);

#define UI_SDR_MAX 4
#define UI_RADIOS_MAX 8
#define UI_GAIN_NAMES 6

typedef struct {
    int64_t  freq_hz;
    int32_t  step_hz;
    int32_t  chan_step_hz; /* the FM and AM channel step chosen, 0 off (GitHub #34) */
    uint8_t  accel_mult;
    const char *mode;
    int32_t  filt_lo, filt_hi;
    uint8_t  filter_no;  /* the radio's preset (FIL1-3) where it has them; 0 = none */
    /* Beside the S-unit readout: the AGC on the left, and on the right the
     * front end's gain -- P.AMP on an Icom, RF.G on AetherSDR. See radio.h. */
    char     agc[6];     /* "" = not known */
    bool     have_gain;
    int8_t   gain, gain_min, gain_max, gain_step;
    /* A gain whose steps have names -- the ubersdr firmware's noise filter,
     * OFF, NR2, RN2, NR4 -- and, in the AGC's place, the receiver's SNR. */
    uint8_t  n_gain_names;
    char     gain_names[UI_GAIN_NAMES][6];
    bool     have_snr;
    float    snr_db;
    /* The ubersdr firmware's slab, where PTT is on a transmitter: the spots
     * and voices on the band (ui_set_spots), where the receiver has either;
     * and its SSTV pictures, a swipe from the right (-1: no gallery -- every
     * firmware but ubersdr). */
    bool     has_spots;
    int16_t  n_sstv;
    /* ...and at the slab's left end a guest's time left, where the receiver
     * limits one (uber_time_left): the seconds -- `left_idle`, those of an
     * idle limit's last minute, which a touch gives back. */
    bool     have_left, left_idle;
    int32_t  left_s;
    /* The kiwi firmware's slab: the receiver's name (server) over its antenna
     * or address, and where it is or "connecting..."; read only while the
     * face is drawn. And its ADC overloaded. */
    const char *rx_line2, *rx_line3;
    bool     ovl;
    /* The openwebrx firmware's: its S-meter in the receiver's own dB (in
     * smeter_dbm), on the scale its page draws it on, meter_lo to meter_hi;
     * where the AGC is, everyone listening (-1 not said); where the gain is,
     * its squelch in that dB (-150 open). And the band it is on, by the
     * receiver's own name -- another chosen from its list (ui_set_bands), not
     * for band_wait_s yet, every other listener moved with it. SAM where the
     * receiver plays it (OpenWebRX+). The multiflex firmware's band_name is
     * the transverter the slice is on, "" for none (ui_set_xbands). */
    float    meter_lo, meter_hi;
    int16_t  users, sq_db;
    char     band_name[24];
    int8_t   band_sel;           /* in ui_set_bands' list; -1 none */
    uint8_t  band_wait_s;
    bool     has_sam;
    /* Memory mode (radio.h): the knob selects channels instead of tuning, and
     * the channel takes the frequency readout's place. mem_state is UI_MEM_*,
     * in the order of radio_mem_state_t. */
    bool     has_memories;
    uint8_t  mem_state, mem_group;
    uint16_t mem_ch;
    bool     mem_band;       /* the group is the band (the IC-9700): its name shown, no choice */
    bool     mem_all;        /* no groups (the FlexRadio): the band shown, no choice */
    char     mem_name[17];
    int8_t   mem_duplex;     /* 0 simplex, -1 DUP-, +1 DUP+ */
    int32_t  mem_offset_hz;
    uint16_t mem_tone_dhz;
    /* A second receiver and a choice of antennas (radio.h): the swipe down
     * chooses those instead of memory mode -- the receiver, then its antenna --
     * and a press held on the slab, the antenna straight away. */
    uint8_t  n_rx, rx;       /* 0 MAIN, 1 SUB */
    uint8_t  n_ant, ant;     /* 0 ANT1 */
    bool     has_rx_ant, ant_rx, have_ant;
    /* Antennas the radio names itself, comma-separated ("" = ANT1-n), and a
     * transmit antenna chosen apart from the receive one: after the receive
     * antenna, a tap on its panel goes on to it (radio.h). */
    char     ant_names[40];
    uint8_t  n_tx_ant, tx_ant;
    bool     have_tx_ant;
    char     tx_ant_names[32];
    /* A tune carrier and an antenna tuner to start (radio.h): with them the
     * swipe down opens a menu -- TUNE, ATU, and the tuner's memories. */
    bool     has_tune, has_atu, atu_mem;
    /* RF gain and power, and a tuner in the line (radio.h): a swipe from the
     * left opens RF GAIN, then POWER; a swipe from the right, TUNER. */
    bool     has_levels, have_levels;
    uint8_t  rf_gain_pct, rf_power_pct;
    uint16_t max_w;
    bool     has_tuner, have_tuner, tuner_on;
    /* A squelch (the IC-R8600's): a swipe from the right, without a tuner. */
    bool     has_squelch, have_squelch;
    uint8_t  squelch_pct;
    /* The receiver's DSP the dial switches (UI_DSP_*, radio.h's RADIO_DSP_*):
     * in the menu of the swipe from the right, lit while on. */
    uint8_t  dsp_has, dsp_on;
    /* The radio may be put in standby (the icom firmware's, over the
     * network): STANDBY beside LOCK on the address card. */
    bool     has_standby;
    /* Web SDRs as a second receiver (components/sdr_rx): a swipe down chooses
     * LOCAL or one of them; while one plays, the radio is heard left and the
     * SDR right, and BALANCE follows POWER on the swipe from the left. */
    uint8_t  n_sdr;
    char     sdr_name[UI_SDR_MAX][16];
    int8_t   rxsrc;          /* -1 LOCAL, else the SDR */
    bool     sdr_streaming;
    bool     sdr_trouble;    /* not reached, refused, busy ... */
    char     sdr_note[12];   /* ...in a word */
    float    sdr_dbm;        /* its S-meter */
    int8_t   balance;        /* -100 radio .. 0 split .. +100 SDR */
    /* The radios the knob knows: a swipe up chooses another, when there is
     * one, and the knob restarts into it (see ui_commit_t.have_radio). */
    uint8_t  n_radios;       /* 0 or 1: no chooser */
    char     radio_name[UI_RADIOS_MAX][16];
    int8_t   radio_sel;
    /* The first n_radios_direct are reached directly, on the LAN; the rest
     * through radio_via ("SmartLink"): the chooser says which. */
    uint8_t  n_radios_direct;
    char     radio_via[12];
    /* A reflector (radio.h): the talkgroup and its name in place of band and
     * frequency, the talker in place of the S-units, lock and mute either
     * side of it, and the audio level on the arc. */
    bool     reflector;
    bool     connecting;     /* the link is being made, not down for good */
    uint32_t tg;
    char     tg_name[32];
    char     talker[16], talker_info[32], last_talker[16];
    uint32_t talker_ms;
    bool     tg_locked, muted;
    bool     spk_muted;       /* TailChaser: its audio muted, for every repeater */
    float    rx_level_db;
    char     server[40];
    char     where[24];       /* TailChaser: "simplex 2/2" on the link's line */
    int32_t  rit_hz;
    float    smeter_dbm;
    float    tx_mic_dbm, tx_fwd_w, tx_peak_w, tx_swr, tx_alc;
    bool     tx;         /* the radio is transmitting, whoever keyed it */
    bool     tx_remote;  /* ...and it was not us, so we cannot stop it */
    bool     keyed;      /* our PTT is not idle: keying, on the air, unkeying */
    bool     link_ok;
    bool     slice_locked;
    bool     may_key;
    /* A Bluetooth headset (components/bt_link). While one is connected its
     * button is a PTT beside the glass: the slab keeps its caption, and
     * shows the headset's logo at its right end -- red while the headset has
     * its microphone muted. */
    bool     headset, headset_muted;
    bool     headset_raise;  /* the boom arm is the PTT, and down: "RAISE BOOM", in red */
    /* A Bluetooth speaker (components/bt_link): a speaker at the slab's right
     * end, where a headset's logo is -- never red; the knob's own microphone
     * keys. */
    bool     speaker;
    /* The headset's or speaker's battery, where it reports one: beside its
     * logo, green, yellow or red by its charge (0-100 %). */
    bool     have_batt;
    uint8_t  batt;
    /* The knob's own battery, while it runs on it (board_power_get): its
     * charge at the top of the arc, over the S-units, as a phone's status
     * bar has it -- a headset's battery's look and colours. None on USB
     * power, where it cannot be read, nor until the readings have settled;
     * none on a radio's face on the air, where the transmit scale is. */
    bool     knob_batt;
    uint8_t  knob_pct;
    bool     knob_charging;  /* on USB, a knob that has run on its battery: charging */
    /* A receiver (the IC-R8600): the slab says RECEIVER and keys nothing; a
     * headset on it just listens. */
    bool     rx_only;
    bool     no_rit;            /* no RIT strip: the IC-905 has none */
    /* Where the radio tunes, 0 = not known: the band editor offers only the
     * bands inside (the IC-9700's 2 m, 70 cm and 23 cm). */
    int64_t  f_min, f_max;
    /* A telephone (the phone firmware), on the reflector's face: the call,
     * as radio_status_t has it. */
    uint8_t  call;           /* RADIO_CALL_*: 0 idle, 1 out, 2 in, 3 up, 4 ended */
    char     call_why[16];
    uint32_t call_ms;
    bool     call_hd;        /* G.722: the face says HD */
    char     peer[32], peer_num[24], fav_num[24];
    uint8_t  n_fav;
    uint8_t  n_missed;       /* missed, not yet looked at in the history */
    /* Transient banner: AetherSDR's refusal reason, or ours. NULL for none. */
    const char *warn;
    /* ...and under it, the radio it is about, where the client names it: the
     * ubersdr firmware's, with more than one receiver in its list -- the one
     * in use, or the next it tries while that cannot be reached. "" for
     * none: the panel as ever. */
    char     warn_name[24];
} ui_state_t;

enum { UI_MEM_OFF = 0, UI_MEM_READING, UI_MEM_READY, UI_MEM_EMPTY };

/* The swipe menu's items: SmartSDR's TX panel -- a tune carrier, a tuner
 * cycle, and the tuner's memories on or off -- and the receiver's DSP, each
 * on or off: the noise blanker, the wideband one, noise reduction, the
 * automatic notch and the audio peak filter. */
enum { UI_ACT_NONE = 0, UI_ACT_TUNE, UI_ACT_ATU, UI_ACT_MEM,
       UI_ACT_NB, UI_ACT_WNB, UI_ACT_NR, UI_ACT_ANF, UI_ACT_APF,
       /* TailChaser's menu, held on the slab: the repeater's blocks */
       UI_ACT_BLOCK_RX, UI_ACT_BLOCK_TX, UI_ACT_SPK_MUTE,
       /* The address card's STANDBY (has_standby): the client asks first */
       UI_ACT_STANDBY };
enum { UI_DSP_NB = 1, UI_DSP_NR = 2, UI_DSP_ANF = 4, UI_DSP_APF = 8, UI_DSP_WNB = 16 };
/* An item's name, as the menu shows it ("NR"). */
const char *ui_act_name(uint8_t action);

void ui_update(const ui_state_t *st);

/* Step chosen by tapping a frequency digit. Returns 0 if nothing changed. */
int32_t ui_take_step_request(void);

/* Whether the request ui_take_step_request() last returned was a tap on a
 * digit -- not the face's own, as the digits move over across 1 GHz. */
bool ui_step_request_tapped(void);

/* A tap landed on the PTT pill. Consumed by the caller. */
bool ui_take_ptt_tap(void);

/* With the PTT held to transmit (net_prov_ptt_hold): +1, the slab pressed
 * and held -- key; -1, the finger lifted -- unkey; 0, nothing. Consumed. */
int8_t ui_take_ptt_hold(void);

/* A press held half a second on the slab, where the radio has a choice of
 * antennas (n_ant), opens their editor instead of keying -- receive antenna
 * first, then the transmit antenna where there is one -- and the motor says
 * so, under the finger. Once per press; consumed here. On the air no press
 * opens anything: any touch unkeys, as ever. */
bool ui_take_slab_hold(void);

/* --- a receiver's slab (the ubersdr firmware) ------------------------------
 * The spots and voices on the dial's band, in frequency order: the slab
 * shows the one nearest the dial, and a tap on it opens them all on the knob
 * -- turn to one, tap its panel, and the receiver goes there, in its mode. */
#define UI_SPOTS_MAX 24
typedef struct {
    char     call[12];      /* "" for a voice nobody has named */
    uint32_t hz;
    char     mode[5];
    char     what[24];      /* "DX  4m", "voice 12 dB", "CW 22 wpm 14 dB  1m" */
    bool     heard;         /* talking now: the receiver hears a voice there */
} ui_spot_t;
void ui_set_spots(const ui_spot_t *spots, uint8_t n);

/* --- a receiver's bands (the openwebrx firmware) ---------------------------
 * The receiver's own bands -- its profiles -- in its order: the swipe down,
 * or a tap on the band, opens them on the knob, and a tap on the panel asks
 * for that one (ui_commit_t.band): every listener goes with it. */
#define UI_BANDS_MAX 24
typedef struct {
    char name[24];          /* "40m" */
    char sdr[16];           /* under it its SDR, "RSPdx" ("" for none)... */
    char range[24];         /* ...and where it is in MHz, "7.000-7.200" ("" not known) */
} ui_band_t;
/* False when the face was busy drawing: offer the list again. */
bool ui_set_bands(const ui_band_t *bands, uint8_t n);

/* The multiflex firmware's: the radio's own bands beyond HF and 6 m -- a
 * FLEX-6700's 2 m, the transverters SmartSDR has -- after the chooser's own,
 * by name, each landing on its frequency (GitHub #52). Listen only, all of
 * them; SHARED: one frequency with another, where the radio picks. A no-op
 * on every other firmware. */
#define UI_XBANDS_MAX 17
#define UI_XBAND_SHARED 1
#define UI_XBAND_OWN    2
typedef struct {
    char    name[8];
    int64_t hz;
    uint8_t flags;
} ui_xband_t;
/* False when the face was busy drawing: offer the list again. */
bool ui_set_xbands(const ui_xband_t *bands, uint8_t n);

/* The telephone's calls, newest first, for the history the swipe from the
 * left brings: the knob turns through them, a tap on the panel calls back. */
#define UI_CALLS_MAX 20
enum { UI_CALL_OUT, UI_CALL_IN, UI_CALL_MISSED, UI_CALL_DECLINED };
typedef struct {
    char     number[24];
    char     name[24];      /* a favourite's or the caller's own; "" for none */
    uint32_t when;          /* seconds since 1970; 0: the clock was not set */
    uint16_t secs;          /* how long it was up; 0: never answered */
    uint8_t  kind;          /* UI_CALL_* */
} ui_call_t;
/* False when the face was busy drawing: offer the list again. */
bool ui_set_calls(const ui_call_t *calls, uint8_t n);

/* When the knob was last used or woken (lv ticks): the dimming's clock. It
 * also moves for an update question, a setup screen, a page save, a call. */
uint32_t ui_last_use(void);

/* Real use, and only that: a finger on the glass, a detent of the knob.
 * ui_note_user() counts one -- from any task, no lock taken -- and
 * ui_user_seq() is the count: a web receiver's idle timer hears of nothing
 * else (radio_user_activity), as its own page tells it of nothing else. */
void     ui_note_user(void);
uint32_t ui_user_seq(void);

/* The SSTV viewer, opened from the swipe from the right: the knob steps
 * through the receiver's pictures, newest first, and any tap closes it.
 * ui_sstv_wanted() is the picture it wants (-1 closed: the glass shows none),
 * and in *gen its request, which moves on each time it says "fetching...":
 * each one waits for an answer. ui_sstv_show() puts one up -- RGB565, w x h
 * -- or, failed, says why in the caption: 1 when it took it, 0 when it let
 * it go (the viewer closed, or on another picture, or no screen), -1 when the
 * face was too busy drawing to take it: offer the same one again. A picture
 * taken is drawn from the caller's pixels until the face takes another or
 * the viewer closes, however many it lets go meanwhile; one let go need not
 * be kept. */
int  ui_sstv_wanted(uint32_t *gen);
int  ui_sstv_show(const uint16_t *px, int w, int h, int idx, const char *title,
                  const char *caption, bool failed);

/* Memory mode on, or off again: V/M, last on the swipe down, on a radio with
 * memories. Consumed by the caller. (The swipe down chooses what is heard --
 * LOCAL or a web SDR, then a second receiver and the antenna, then V/M; the
 * swipe up, the radio; what they choose comes as a commit.)
 *
 * Everything but PTT and the update question acts when the finger lifts,
 * not when it lands, so that a swipe is not first taken for a tap on
 * whatever it started on. */

/* A reflector's lock or mute symbol was tapped. Consumed by the caller. */
bool ui_take_lock_tap(void);
bool ui_take_mute_tap(void);

/* --- knob-driven field editors -------------------------------------------
 * Tapping band, mode, filter, AGC, gain, RIT or volume opens a large editor
 * and the knob chooses a value. Filter, AGC, gain and RIT (and volume and mic
 * gain) take effect as the knob turns, and a tap anywhere closes them; the
 * others -- band, mode, VFO, antenna, the swipe's menu -- act on a tap on
 * their panel, and a tap anywhere else closes them untouched. While an
 * editor is open the knob must NOT tune, so the caller checks
 * ui_edit_active() first.
 *
 * Selection happens on the precise rotary and commitment on the imprecise
 * touch, which is what makes the whole thing usable on 45 mm of round glass. */
bool ui_edit_active(void);

/* The lock (the address card's LOCK): turns, taps, swipes and keying are
 * refused while it is on -- unkeying never is. The caller asks before tuning
 * or keying, and calls ui_lock_nudge() for what it refused: the padlock goes
 * red a moment. False on the setup firmware, which has none. */
bool ui_locked(void);
void ui_lock_nudge(void);
void ui_edit_rotate(int32_t detents);
/* The dial as the volume (the telephone's, in a call): VOLUME's panel comes
 * up as it turns and goes by itself 2 s after the last detent. */
void ui_volume_turn(int32_t detents);
/* The telephone's call meters drawn or not (a test switch, phone_meters()). */
void ui_set_meters(bool on);

typedef struct {
    bool     have_mode;    char    mode[8];
    bool     have_filter;  int32_t filt_lo, filt_hi;
    bool     have_filter_no; uint8_t filter_no;
    bool     have_agc;     char    agc[6];
    bool     have_gain;    int8_t  gain;
    bool     have_mem_group; uint8_t mem_group;
    bool     have_rx;      uint8_t rx;
    bool     have_ant;     uint8_t ant;  bool ant_rx;
    bool     have_tx_ant;  uint8_t tx_ant;          /* by its place in tx_ant_names */
    uint8_t  action;       /* UI_ACT_*: chosen from the swipe's menu */
    bool     on;           /* with a switch (MEM, a DSP's): on */
    uint8_t  dsp;          /* with a DSP's: its UI_DSP_* */
    bool     live;         /* sent as the knob turns, not on a tap */
    bool     have_rit;     int32_t rit_hz;
    bool     have_freq;    int64_t freq_hz;
    bool     have_rf_gain;  uint8_t rf_gain_pct;
    bool     have_rf_power; uint8_t rf_power_pct;
    bool     have_tuner;    bool    tuner_on;
    bool     have_squelch;  uint8_t squelch_pct;
    bool     have_rxsrc;    int8_t  rxsrc;
    bool     have_balance;  int8_t  balance;
    bool     have_radio;    int8_t  radio;      /* another radio: restart into it */
    bool     have_vm;       bool    vm_mem;     /* V/M: memory mode, or the VFO */
    bool     have_spot;     uint32_t spot_hz;  char spot_mode[5];  /* a spot: tune there */
    bool     have_band;     uint8_t band;       /* a receiver's band, by its place (ui_set_bands) */
    bool     have_chan_step; int32_t chan_step_hz; /* FM and AM's channel step, 0 off (GitHub #34) */
} ui_commit_t;

/* Non-zero if the operator accepted an edit, or a live editor moved (live
 * set): only the newest is kept. Consumed by the caller. */
bool ui_take_commit(ui_commit_t *out);

/* The telephone's keypad (the swipe down): each key pressed in a call, for
 * its DTMF, 0 when there is none left; a number typed and dialled with the
 * slab; and how many keys were pressed out of a call, each a click. */
char    ui_take_dtmf(void);
bool    ui_take_dial(char *out, size_t cap);
uint8_t ui_take_key_clicks(void);
/* The history was opened: its missed calls looked at. */
bool    ui_take_calls_seen(void);
/* A line the LVGL task's callbacks left to log (they never log themselves). */
bool    ui_take_note(char *out, size_t cap);
/* The slab, a call ringing in: 1 answer, 2 decline (0 none). Without a
 * headset its left half declines and its right answers; with one, the slab
 * declines and the headset's button answers. */
uint8_t ui_take_call_req(void);

/* A question from the radio's client that needs an answer before it can go
 * on (the multiflex firmware at boot: a station of its own, or the dial for
 * one already on the radio). Shown like an editor -- the knob chooses, a tap
 * on its panel answers -- but a tap anywhere else leaves it up. Each option
 * is a title over a name ("DIAL FOR" / "SHACK-PC"). n = 0 takes it down.
 * The setup firmware's list is one too: every radio's firmware published,
 * and WIFI. At 10, the tenth radio's, the Telephone, fell off its end; 100
 * is room for 99 firmwares to come, and WIFI (the texts are in PSRAM). */
#define UI_CHOICES 100
void ui_ask_choice(const char titles[][12], const char names[][24], uint8_t n, uint8_t def);
/* ...with a BETA stamp on the options beta[] marks (a firmware published as a
 * beta, on the setup firmware's list); beta may be NULL. */
void ui_ask_choice_beta(const char titles[][12], const char names[][24], const bool beta[], uint8_t n, uint8_t def);
bool ui_choice_active(void);
/* The answer, once: the option's index, or -1 while there is none. */
int  ui_take_choice(void);

/* Placeholder until v2 streams RX audio to the onboard DAC. The control and
 * its icon exist now so the interaction is settled before the audio path
 * arrives. */
uint8_t ui_volume(void);
uint8_t ui_mic_gain(void);

/* Restore persisted levels at boot, before ui_init() draws anything. */
void ui_set_levels(uint8_t volume, uint8_t mic_gain);

/* Text shown after a long press on the meter arc: where the knob is on the
 * network. A tap on the card puts it away. Kept as formatted text so the UI
 * needs no networking headers. */
void ui_set_netinfo(const char *text);

/* Firmware-update screen. Takes over the display for the duration of an
 * upload: it frees the device for the transfer, tells the operator not to
 * unplug, and -- being a separate screen -- puts PTT out of reach. */
/* The screen while nobody uses the knob (net_screen_t): the screensaver,
 * then dimmed, then dark. Any knob movement, touch or transmit is "use" and
 * brings the dial back. */
void ui_note_activity(void);
void ui_screen_set(const net_screen_t *s);
void ui_dim_tick(bool transmitting);
/* From the knob's task, before it acts on a turn: true when the screensaver
 * showed or the screen was dark. The dial is then brought back and the turn
 * is spent on that alone, as the first touch is (touch_read). */
bool ui_wake(void);
/* The time zone, the 12/24 hours or the clock's face changed (the page's):
 * the clocks drawn again. From any task. */
void ui_clock_changed(void);
/* The backlight while lit, percent of full (GitHub #14): lit at once at it.
 * Dimmed stays at its own level, or at this if this is lower. */
void ui_set_brightness(uint8_t percent);
/* The knob mounted with its USB cable at the bottom (GitHub #15): the face,
 * and its touch with it, the other way up from the way it comes. Before
 * ui_init, kept for it; after, turned at once. */
void ui_set_turned(bool turned);

/* The EpiBeam firmware's compass (VFO_RADIO=epibeam; components/vfo_core
 * beam.h). The array's directions, 4 or 8, and the one the beam is on:
 * before ui_init, kept for it; after, drawn at once -- nothing counted out,
 * nothing taken. */
void ui_beam_set(uint8_t n_dirs, uint8_t dir);
/* From the knob's task: detents, a direction each, applied in the LVGL
 * task. */
void ui_beam_turn(int32_t detents);
/* The direction the beam settled on, once -- the knob rested, or one
 * tapped -- for the motor to count out and EpiCenter to take: -1, none. */
int  ui_take_beam(void);
/* Moved since last asked: a count under way is out of date. */
bool ui_take_beam_moved(void);

/* The Clock firmware's face (VFO_RADIO=clock; components/ui clockface.h):
 * from the knob's task, detents, a face each, applied in the LVGL task; and
 * the face the knob rested on, once, to keep: -1, none. */
void ui_clock_turn(int32_t detents);
int  ui_take_clock_face(void);
/* Its alarms (components/vfo_core alarm.h): the page's, before ui_init kept
 * for it, after shown at once; the knob's own, set with the dial or one rung
 * once and so off, to keep -- once, false while none changed; and whether
 * one rings, for the motor and the beeps. From any task. */
#if VFO_RADIO_CLOCK
void ui_alarms_set(const net_alarms_t *a);
bool ui_take_alarms(net_alarms_t *out);
bool ui_alarm_ringing(void);
#endif

/* The Weather firmware's faces (VFO_RADIO=weather; components/vfo_core
 * weather.h, components/weather_client). From any task: copied, and drawn
 * on the LVGL task. */
#if VFO_RADIO_WEATHER
#include "weather.h"
/* The place, the units and the face the dial was left on: before ui_init,
 * kept for it; after, drawn again at once. */
void ui_weather_set(const net_weather_t *w);
/* A forecast, each time one comes. */
void ui_weather_data(const wx_t *wx);
/* What went wrong asking for it, "" while it answers. */
void ui_weather_state(const char *state);
/* From the knob's task: detents, a face each, applied in the LVGL task; and
 * the face the knob rested on, once, to keep: -1, none. */
void ui_weather_turn(int32_t detents);
int  ui_take_weather_face(void);
#endif

/* The WiFi Test firmware's pages (VFO_RADIO=wifitest; components/vfo_core
 * wifitest.h, components/wifitest_client). From any task: what was measured,
 * copied, and drawn on the LVGL task; detents, a page each. */
#if VFO_RADIO_WIFITEST
#include "wifitest.h"
void ui_wifitest_data(const wt_t *w);
void ui_wifitest_turn(int32_t detents);
#endif

/* The TailChaser Tag firmware's face (VFO_RADIO=tctag; components/vfo_core
 * tag_view.h, components/tctag_client). From any task: who was heard and how
 * the listening goes; the dial's turns, back through the list and on. */
#if VFO_RADIO_TCTAG
#include "tag_view.h"
void ui_tctag_data(const tag_view_t *v);
void ui_tctag_turn(int32_t detents);
#endif

/* The ADS-B Radar firmware's radar (VFO_RADIO=adsb; components/vfo_core
 * adsb.h, components/adsb_client). */
#if VFO_RADIO_ADSB
#include "adsb.h"
#include "net_prov.h"
#define ADSB_UI_MAX 300            /* aircraft the face holds: adsb_client's ADSB_KEEP */
/* The map's tables (adsb_client_tables), before ui_init. */
void ui_adsb_tables(const uint8_t *map, size_t mn, const uint8_t *apt, size_t an);
/* The radar's settings: its middle, the units, the range, what it shows.
 * Before ui_init, kept for it; after, drawn again at once. */
void ui_adsb_set(const net_adsb_t *a);
/* The feed's newest aircraft, nearest first. */
void ui_adsb_aircraft(const adsb_ac_t *ac, int n);
/* The feed's state for the radar's foot (adsb_client_feed). */
void ui_adsb_feed(const char *what, bool ok);
/* The card's aircraft's callsign, while a card is up and it has one: its
 * route to look up. */
bool ui_adsb_card_callsign(char *cs, size_t n);
/* That route, once known, or pending: "Dublin > Brussels" on the card. */
void ui_adsb_route(const char *cs, const char *from, const char *to, bool pending);
/* From the knob's task: detents, a range each, applied in the LVGL task. */
void ui_adsb_turn(int32_t detents);
/* The range the dial settled on, once, to keep and to ask the feed at: -1,
 * none. */
int  ui_take_adsb_range(void);
/* Ranges stepped since last asked: a click for them. */
int  ui_take_adsb_steps(void);
/* An alert new since last asked, its ADSB_AL_*: an emergency, or a type on
 * the page's list -- the motor's buzz. */
int  ui_take_adsb_alert(void);
/* The longest map, scene and sweep step the face drew since last asked, in
 * ms: for the log. */
void ui_take_adsb_draw_ms(int *map, int *scene, int *sweep);
#endif

/* The AIS Radar firmware's radar (VFO_RADIO=ais; components/vfo_core ais.h,
 * components/ais_client): ADS-B Radar's, for ships. */
#if VFO_RADIO_AIS
#include "adsb.h"                  /* the units, the map's arithmetic */
#include "ais.h"
#include "net_prov.h"
#define AIS_UI_MAX 400             /* ships the face holds: ais_client's AIS_KEEP */
/* The map's tables (ais_client_tables), before ui_init. */
void ui_ais_tables(const uint8_t *map, size_t mn, const uint8_t *ports, size_t pn);
/* The radar's settings: its middle, the units, the range, what it shows.
 * Before ui_init, kept for it; after, drawn again at once. */
void ui_ais_set(const net_ais_t *a);
/* The newest ships, nearest first. */
void ui_ais_ships(const ais_ship_t *s, int n);
/* The source's state for the radar's foot (ais_client_feed). */
void ui_ais_feed(const char *what, bool ok);
/* From the knob's task: detents, a range each, applied in the LVGL task. */
void ui_ais_turn(int32_t detents);
/* The range the dial settled on, once: -1, none. */
int  ui_take_ais_range(void);
/* Ranges stepped since last asked: a click for them. */
int  ui_take_ais_steps(void);
/* An alert new since last asked, its AIS_AL_*: an emergency, or a ship on
 * the page's list. */
int  ui_take_ais_alert(void);
/* The longest map, scene and sweep step the face drew since last asked, ms. */
void ui_take_ais_draw_ms(int *map, int *scene, int *sweep);
#endif

void ui_updating_show(void);
/* The same screen for the moment before a restart that installs at boot:
 * REBOOTING, into update mode -- no percentage yet, which read as a download
 * stuck at 0%. The install after the restart shows its progress as usual. */
void ui_updating_reboot(void);
/* ...and for a restart into another radio: SWITCHING TO, and its name. Being
 * that screen, it puts PTT out of reach until the restart. */
void ui_switching(const char *radio);
void ui_updating_progress(int percent);
void ui_updating_result(bool ok, const char *message);
void ui_updating_hide(void);

/* Ask on the dial whether to install a newer release. A tap on the question
 * says yes. Turning the knob, a tap anywhere else, the radio going into
 * transmit, or ten seconds of nothing all say no -- with no countdown: it
 * simply goes away and the dial carries on. While it is up it takes the tap,
 * so nothing behind it -- PTT least of all -- is touched by answering it; a
 * tap on it in its first 0.8 s is ignored, being aimed at what was there
 * before; and a yes puts the update screen up at once, taking PTT away. */
/* `restart_first`: a yes restarts the knob, which installs at boot, so the
 * screen it puts up says so rather than showing a percentage. */
bool ui_ask_update(const char *version, const char *running,
                   bool restart_first);                        /* false: not shown */
/* 1 = install, -1 = no, 0 = still asking or nothing asked. Each answer is
 * returned once. */
int  ui_take_update_answer(void);
/* The same question panel, for a yes that must not come from a stray tap:
 * `title` on it, `hint` under it, and a turn of the knob is the yes -- not in
 * its first 0.8 s, and that turn, and the turns for two seconds after it,
 * tune nothing. A tap anywhere, the radio going into transmit or ten seconds
 * of nothing say no. Answered through ui_take_update_answer(). */
bool ui_ask_turn(const char *title, const char *hint);

/* The address card came up under a finger held on the S-meter: the motor
 * says it can let go. Once per press; consumed here. */
bool ui_take_card_shown(void);

/* The operator asks for the firmware picker (the setup firmware): with the
 * addresses on screen, a finger held three seconds on the S-meter or on them.
 * With no link's warning in the card's place, only on the warning itself:
 * the S-meter round it asks for nothing then. Once per press; consumed here. */
bool ui_take_picker_request(void);

/* The setup firmware's screen: a title and a few lines over the whole face,
 * under the dial's questions and editors. */
void ui_setup_show(const char *title, const char *text);
/* Gone again, the face under it: a radio's firmware sets up its WiFi this way
 * too, when none of its networks is in reach, and goes back to its radio. */
void ui_setup_hide(void);
/* From the knob task: the knob turned, so an open question is answered --
 * no, or yes to ui_ask_turn(). True when the turn is spent on that yes and
 * must not tune. */
bool ui_ask_knob_moved(void);

/* Step through 0/90/180/270. Orientation is a physical property of how the
 * panel is mounted, and guessing it costs a flash cycle each time -- so make
 * it switchable from the console instead. */
void    ui_cycle_rotation(void);
uint8_t ui_rotation(void);

/* Print the face as it is drawn -- upright, as the operator sees it -- to
 * stdout, framed for tools/snap.py: a "VFO-SNAP-BEGIN <w> <h> RGB565" line,
 * the pixels as base64 lines prefixed "SNAP:", and "VFO-SNAP-END". Read-only;
 * safe to ask for at any time. */
esp_err_t ui_screenshot(void);

/* The same picture as pixels: w*h RGB565, row-major, upright, in PSRAM. The
 * caller frees it with heap_caps_free(). NULL if it could not be taken. For
 * the configuration page's /api/screenshot, which works in the USB build,
 * where there is no console to print to. */
uint16_t *ui_snapshot(uint32_t *w, uint32_t *h);

#endif /* VFO_UI_H */
