/* Tuning model: step, acceleration and the anchor quantiser.
 *
 * Two ideas carry the feel of the knob:
 *
 *  1. Step is ABSOLUTE, acceleration is MOMENTARY. Tapping a digit chooses the
 *     decade you are working in and it stays chosen; velocity only multiplies
 *     it. The alternative (velocity picks the step) means the operator cannot
 *     choose a resolution and keep it -- the knob decides, and it feels like
 *     it is guessing.
 *
 *  2. f_display == f_anchor + step_units * step_hz, always. Without this you
 *     spin fast, stop, and land on 14074003 Hz, and the digits below your step
 *     flicker forever. Re-latching the anchor on every step change is what
 *     makes the inactive digits sit still.
 *
 *     From a MHz step up (TUNE_KEEP_FROM_HZ) the grid is the hertz instead:
 *     the digits under the step stay as they were, as a radio's MHz key
 *     leaves its kHz -- 145.500 at 10 MHz goes to 155.500, not to 150.000
 *     (GitHub #28). Those digits are a frequency to keep; under a kHz step
 *     they are the drift the grid is there to clear.
 */
#ifndef VFO_TUNE_H
#define VFO_TUNE_H

#include <stdbool.h>
#include <stdint.h>

/* Velocity below which the next detent is guaranteed to be exactly one step.
 * This is the promise that you can always land on an exact frequency. */
#define ACCEL_REZERO_MS 180u

#define TUNE_MAX_STEP_EFF_HZ   25000   /* per detent */
#define TUNE_MAX_RATE_HZ_PER_S 600000  /* a violent flick must not cross 3 bands */
#define TUNE_KEEP_FROM_HZ      1000000 /* from this step up, the digits under it stay */

typedef struct {
    float    v_detents;        /* EWMA, detents/second */
    uint32_t t_last_ms;
    uint8_t  band;             /* 0..5, retained for hysteresis */
} accel_t;

void    accel_init(accel_t *a);

/* Feed one detent batch; returns the acceleration multiplier (1,2,5,10,25,50).
 * Bands step up at 8/16/28/45/70 det/s and back down at 80% of each, so a
 * velocity hovering on a boundary does not chatter between multipliers. */
uint8_t accel_update(accel_t *a, int32_t detents, uint32_t now_ms);

/* Round f down onto the step grid. */
int64_t tune_quantise(int64_t f, int32_t step_hz);

typedef struct {
    int64_t f_display;
    int64_t f_anchor;
    int32_t step_units;
    int32_t step_hz;
} tune_t;

void tune_init(tune_t *t, int64_t f, int32_t step_hz);

/* Re-latch the anchor onto the new grid; from TUNE_KEEP_FROM_HZ up there is
 * none to latch onto, and the frequency stays exactly as it is. */
void tune_set_step(tune_t *t, int32_t new_step_hz);

/* Adopt an externally-authoritative frequency (greeting, or a remote change). */
void tune_assign(tune_t *t, int64_t f);

/* Apply detents. Returns the new f_display.
 *
 * TUNE_MAX_STEP_EFF_HZ caps the ACCELERATION multiplier, not the operator's
 * chosen step: with step_hz = 100 kHz one detent still moves 100 kHz, but
 * velocity cannot inflate it. TUNE_MAX_RATE_HZ_PER_S caps overall travel
 * (while always permitting at least one whole detent), and the result is
 * clamped to [lo_hz, hi_hz]. */
int64_t tune_apply(tune_t *t, int32_t detents, uint8_t accel_mult,
                   uint32_t dt_ms, int64_t lo_hz, int64_t hi_hz);

/* Channel steps (GitHub #34): in analog FM and AM -- not DV, not WFM -- from
 * 27 MHz up (CB, 10 m and every band above), a step that is no decade: 5,
 * 6.25, 12.5, 25 or 50 kHz. Off until chosen -- a
 * tap on the step's name on the Icom firmware's face, or its configuration
 * page. Entering FM or AM up there, or crossing 27 MHz in it, the knob takes
 * the channel step; leaving, the step comes back as it was. A tap on a digit
 * up there is that digit's step -- the one under 12.5 kHz's name too -- and
 * turns the setting Off, so the one used before is one choice in the list
 * away (the IC-9700 reporter's first way). Elsewhere a tap leaves it be. */
#define TUNE_CHAN_FROM_HZ 27000000

/* The steps it may be, in Hz: TUNE_CHAN_N of them, ascending. */
#define TUNE_CHAN_N 5
extern const int32_t TUNE_CHAN_STEPS[TUNE_CHAN_N];
bool    tune_chan_valid(int32_t hz);

/* The modes it applies in: am, sam and fm, any case. */
bool    tune_chan_mode(const char *mode);

/* The digit a step is shown under: its decade, 10 kHz for 12.5 kHz. */
int32_t tune_chan_decade(int32_t step_hz);

typedef struct {
    bool    in;                /* the channel step's zone: FM or AM, from 27 MHz */
    char    mode[8];           /* ...the mode it was entered in */
    int32_t chan_hz;           /* ...and the step it was entered with */
    int32_t digit_hz;          /* the step from before, to go back to */
} tune_chan_t;

/* Fed the radio's mode and frequency, the setting (0: off) and the step now,
 * each time they may have changed: the step to take, or 0 for none. Entering
 * the zone -- or in it, another mode, or another setting -- the channel step;
 * leaving it, the step from before, unless a tap chose another meanwhile. */
int32_t tune_chan_follow(tune_chan_t *c, const char *mode, int64_t f_hz,
                         int32_t setting_hz, int32_t step_now);

/* A step the face asks for, digit_hz (ui_take_step_request): tapped on a
 * digit, or the face's own as the digits move over across 1 GHz. The step to
 * take, or 0 for none. A tap's is that digit's decade, always; in the zone it
 * leaves it too (c->in false), nothing from before put back over it, and the
 * caller turns the setting Off. The face's own, in the zone: none -- the
 * channel step's digit is there either side of 1 GHz. */
int32_t tune_chan_tap(tune_chan_t *c, int32_t digit_hz, bool tapped);

#endif /* VFO_TUNE_H */
