#include "tiny.h"
#include "vfo_tune.h"

#define LO 1000LL
#define HI 75000000LL

static void test_quantise(void)
{
    CASE("quantise");
    CHECK_EQ(tune_quantise(14074003, 10),   14074000);
    CHECK_EQ(tune_quantise(14074000, 1000), 14074000);
    CHECK_EQ(tune_quantise(14074999, 1000), 14074000);
    CHECK_EQ(tune_quantise(14074003, 1),    14074003);
}

static void test_anchor_invariant(void)
{
    /* Without the anchor you stop on 14074003 and the digits below your step
     * flicker forever. */
    CASE("anchor keeps the grid exact");
    tune_t t; tune_init(&t, 14074003, 10);
    CHECK_EQ(t.f_display, 14074000);

    for (int i = 0; i < 7; i++) tune_apply(&t, 1, 1, 100, LO, HI);
    CHECK_EQ(t.f_display, 14074070);
    CHECK_EQ(t.f_anchor + (int64_t)t.step_units * t.step_hz, t.f_display);

    /* Changing step re-latches the anchor onto the new grid. */
    tune_set_step(&t, 1000);
    CHECK_EQ(t.f_display, 14074000);
    CHECK_EQ(t.step_units, 0);

    tune_apply(&t, 3, 1, 100, LO, HI);
    CHECK_EQ(t.f_display, 14077000);
}

static void test_accel_rezero(void)
{
    /* The promise: after any spin, the very next slow click is exactly one
     * step. Without it you can never land on an exact frequency. */
    CASE("velocity re-zero");
    accel_t a; accel_init(&a);

    uint32_t now = 1000;
    uint8_t m = 1;
    for (int i = 0; i < 30; i++) { now += 15; m = accel_update(&a, 1, now); }
    CHECK(m > 1);                         /* a real spin accelerated */

    now += ACCEL_REZERO_MS + 10;          /* operator paused */
    m = accel_update(&a, 1, now);
    CHECK_EQ(m, 1);                       /* next click is exactly one step */
}

static void test_accel_hysteresis(void)
{
    CASE("acceleration hysteresis");
    accel_t a; accel_init(&a);
    uint32_t now = 1000;

    /* Slow and steady stays at x1. */
    uint8_t m = 1;
    for (int i = 0; i < 20; i++) { now += 150; m = accel_update(&a, 1, now); }
    CHECK_EQ(m, 1);

    /* ~100 det/s should reach the top rung. */
    accel_init(&a); now = 1000;
    for (int i = 0; i < 40; i++) { now += 10; m = accel_update(&a, 1, now); }
    CHECK_EQ(m, 50);

    /* Easing off must not chatter straight back down at the same threshold. */
    for (int i = 0; i < 3; i++) { now += 16; m = accel_update(&a, 1, now); }
    CHECK(m >= 25);
}

static void test_clamps(void)
{
    CASE("acceleration cap does not override the chosen step");
    tune_t t; tune_init(&t, 14000000, 100000);   /* operator tapped 100 kHz */
    /* x50 would be 5 MHz/detent. Acceleration is suppressed entirely, but the
     * step the operator asked for still gets through untouched. */
    tune_apply(&t, 1, 50, 100, LO, HI);
    CHECK_EQ(t.f_display, 14100000);

    CASE("acceleration is capped at a fine step");
    tune_init(&t, 14000000, 10);                 /* 10 Hz step */
    tune_apply(&t, 1, 50, 100, LO, HI);
    CHECK_EQ(t.f_display, 14000500);             /* 10 x 50 = 500 Hz, under cap */
    tune_init(&t, 14000000, 1000);               /* 1 kHz step */
    tune_apply(&t, 1, 50, 100, LO, HI);
    CHECK_EQ(t.f_display - 14000000, TUNE_MAX_STEP_EFF_HZ);  /* 50 k -> 25 k */

    CASE("range clamp");
    tune_init(&t, HI - 50, 100);
    tune_apply(&t, 100, 10, 500, LO, HI);
    CHECK_EQ(t.f_display, HI);
    CHECK_EQ(t.f_anchor + (int64_t)t.step_units * t.step_hz, t.f_display);

    tune_init(&t, LO + 50, 100);
    tune_apply(&t, -100, 10, 500, LO, HI);
    CHECK_EQ(t.f_display, LO);
}

static void test_assign(void)
{
    CASE("remote assign keeps exact value");
    tune_t t; tune_init(&t, 14074000, 100);
    tune_assign(&t, 14074003);            /* off-grid remote value */
    CHECK_EQ(t.f_display, 14074003);      /* rendered exactly as the rig says */
    tune_set_step(&t, 100);
    CHECK_EQ(t.f_display, 14074000);      /* re-latches on the next step change */
}

static void test_big_steps(void)
{
    /* GitHub #28: the 1, 10 and 100 MHz and 1 GHz digits step their own size
     * and leave the digits under them as they were. */
    CASE("MHz steps keep the digits under them");
    tune_t t; tune_init(&t, 145500000, 10000000);
    CHECK_EQ(t.f_display, 145500000);
    tune_apply(&t, 1, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 155500000);
    tune_apply(&t, -2, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 135500000);

    tune_set_step(&t, 1000000);                        /* 1 MHz: the kHz stay too */
    CHECK_EQ(t.f_display, 135500000);
    tune_apply(&t, 3, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 138500000);

    tune_assign(&t, 145523470);                         /* the radio's, off any grid */
    tune_set_step(&t, 100000000);
    tune_apply(&t, 1, 50, 10, LO, 3000000000LL);       /* a spin: still one step */
    CHECK_EQ(t.f_display, 245523470);
    tune_set_step(&t, 1000000000);
    tune_apply(&t, 1, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 1245523470);
    tune_apply(&t, 2, 1, 100, LO, 3000000000LL);       /* past the top: clamped */
    CHECK_EQ(t.f_display, 3000000000LL);

    /* ...and under a MHz the grid is still kept. */
    tune_assign(&t, 145523470);
    tune_set_step(&t, 100000);
    CHECK_EQ(t.f_display, 145500000);
}

static void test_chan_grid(void)
{
    /* GitHub #34: a channel step keeps the grid as a decade does. */
    CASE("a channel step's grid");
    tune_t t; tune_init(&t, 145537200, 1000);
    tune_set_step(&t, 12500);
    CHECK_EQ(t.f_display, 145525000);
    tune_apply(&t, 1, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 145537500);
    tune_apply(&t, 4, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 145587500);

    tune_set_step(&t, 6250);
    CHECK_EQ(t.f_display, 145587500);
    tune_apply(&t, -3, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 145568750);

    /* The radio's, off the grid: the next detent lands on it. */
    tune_assign(&t, 433512300);
    tune_set_step(&t, 25000);
    CHECK_EQ(t.f_display, 433500000);
    tune_apply(&t, 1, 1, 100, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 433525000);
    /* A spin: the acceleration caps at 25 kHz a detent, the step stays one. */
    tune_set_step(&t, 50000);
    tune_apply(&t, 1, 50, 10, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 433550000);
}

static void test_chan_each(void)
{
    /* Every channel step: up and down from on the grid, the radio's
     * off-grid frequency onto it, and a round trip home. */
    CASE("each channel step: up, down, off the grid, and back");
    for (int i = 0; i < TUNE_CHAN_N; i++) {
        const int32_t s = TUNE_CHAN_STEPS[i];
        tune_t t; tune_init(&t, 145500000, 1000);
        tune_set_step(&t, s);
        CHECK_EQ(t.f_display, 145500000);              /* 145.500 is on every grid */
        tune_apply(&t, 1, 1, 200, LO, 3000000000LL);
        CHECK_EQ(t.f_display, 145500000 + s);
        tune_apply(&t, -2, 1, 200, LO, 3000000000LL);
        CHECK_EQ(t.f_display, 145500000 - s);
        /* Off the grid (the radio's own dial, 145.5013): the next detent up
         * is the next channel; down, the one under the channel below it --
         * as a decade step does (the anchor is the floor). */
        tune_assign(&t, 145501300);
        tune_set_step(&t, s);                          /* re-latched: the floor */
        CHECK_EQ(t.f_display, 145500000);
        tune_assign(&t, 145501300);
        tune_apply(&t, 1, 1, 200, LO, 3000000000LL);
        CHECK_EQ(t.f_display, 145500000 + s);
        tune_assign(&t, 145501300);
        tune_apply(&t, -1, 1, 200, LO, 3000000000LL);
        CHECK_EQ(t.f_display, 145500000 - s);
        /* Twenty out and twenty back, slowly: home, on the grid all the way. */
        tune_set_step(&t, s);
        const int64_t home = t.f_display;
        for (int k = 0; k < 20; k++) {
            tune_apply(&t, 1, 1, 200, LO, 3000000000LL);
            CHECK_EQ(t.f_display % s, home % s);
        }
        CHECK_EQ(t.f_display, home + 20LL * s);
        for (int k = 0; k < 20; k++) tune_apply(&t, -1, 1, 200, LO, 3000000000LL);
        CHECK_EQ(t.f_display, home);
    }
    /* 27 MHz itself: CB channel 1 at 26.965 is under it; 10 m FM at 29.600
     * on 5 kHz and 10 kHz-spaced channels alike. */
    tune_t t; tune_init(&t, 29601000, 1000);
    tune_set_step(&t, 5000);
    CHECK_EQ(t.f_display, 29600000);
    tune_apply(&t, 2, 1, 200, LO, 3000000000LL);
    CHECK_EQ(t.f_display, 29610000);
}

static void test_chan_rule(void)
{
    CASE("where a channel step applies");
    /* Analog FM and AM, as the Icom client names them (icom_client.c
     * MODES): fm, am, and the IC-R8600's sam. Any case. */
    CHECK(tune_chan_mode("fm"));
    CHECK(tune_chan_mode("FM"));
    CHECK(tune_chan_mode("am"));
    CHECK(tune_chan_mode("sam"));
    /* "Only for FM/AM" (GitHub #34): not DV, nor any digital voice, nor
     * WFM's broadcast FM, nor other clients' names for their modes. */
    CHECK(!tune_chan_mode("dv"));
    CHECK(!tune_chan_mode("DV"));
    static const char *const NOT[] = { "dstar", "dmr", "ysf", "nxdn", "p25", "m17", "dfm",
                                       "wfm", "nfm", "nbfm", "nnfm", "amn", "amw", "amp",
                                       "sal", "sau", "dd", "atv", "digl", "lsb", "cwr", "rtty" };
    for (size_t i = 0; i < sizeof NOT / sizeof *NOT; i++) CHECK(!tune_chan_mode(NOT[i]));
    CHECK(!tune_chan_mode("digu"));
    CHECK(!tune_chan_mode("usb"));
    CHECK(!tune_chan_mode("cw"));
    CHECK(!tune_chan_mode(""));
    CHECK(!tune_chan_mode(NULL));
    /* The issue's five, and no others: 10 kHz is a digit's own. */
    CHECK_EQ(TUNE_CHAN_N, 5);
    CHECK(tune_chan_valid(5000));
    CHECK(tune_chan_valid(6250));
    CHECK(tune_chan_valid(12500));
    CHECK(tune_chan_valid(25000));
    CHECK(tune_chan_valid(50000));
    CHECK(!tune_chan_valid(0));
    CHECK(!tune_chan_valid(8333));
    CHECK(!tune_chan_valid(10000));
    CHECK(!tune_chan_valid(15000));
    CHECK(!tune_chan_valid(20000));
    CHECK_EQ(tune_chan_decade(5000),  1000);
    CHECK_EQ(tune_chan_decade(6250),  1000);
    CHECK_EQ(tune_chan_decade(12500), 10000);
    CHECK_EQ(tune_chan_decade(50000), 10000);
    CHECK_EQ(tune_chan_decade(10000), 10000);

    tune_chan_t c = {0};
    /* Off: nothing, anywhere. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 145500000, 0, 1000), 0);
    /* Under 27 MHz, or in SSB: nothing. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 26965000, 12500, 1000), 0);
    CHECK_EQ(tune_chan_follow(&c, "usb", 145500000, 12500, 1000), 0);
    /* 27 MHz itself is in: CB, 10 m and up. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 27000000, 12500, 1000), 12500);
    CHECK_EQ(tune_chan_follow(&c, "fm", 29600000, 12500, 12500), 0);  /* staying */
    /* Down out of it: the step from before. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 26990000, 12500, 12500), 1000);
    CHECK_EQ(tune_chan_follow(&c, "fm", 26990000, 12500, 1000), 0);

    /* Into FM on 2 m from USB, a 100 Hz step: back to 100 Hz in USB. */
    CHECK_EQ(tune_chan_follow(&c, "usb", 144300000, 12500, 100), 0);
    CHECK_EQ(tune_chan_follow(&c, "fm", 144300000, 12500, 100), 12500);
    CHECK_EQ(tune_chan_follow(&c, "usb", 144300000, 12500, 12500), 100);

    /* A tap in the zone: its decade, every digit's -- the 10 kHz one under
     * 12.5 kHz's name too -- and the zone left, for the caller to turn the
     * setting Off (GitHub #34, the IC-9700 reporter's first way). */
    CHECK_EQ(tune_chan_follow(&c, "fm", 145500000, 12500, 100), 12500);
    CHECK_EQ(tune_chan_tap(&c, 10000, true), 10000);
    CHECK(!c.in);
    CHECK_EQ(tune_chan_tap(&c, 1000, true), 1000);           /* out of it: a decade */
    CHECK_EQ(tune_chan_tap(&c, 100000, true), 100000);
    /* The face's own request (across 1 GHz): none in the zone, nothing left;
     * out of it, its step. */
    tune_chan_t a = {0};
    CHECK_EQ(tune_chan_follow(&a, "fm", 1296500000, 25000, 10), 25000);
    CHECK_EQ(tune_chan_tap(&a, 100, false), 0);
    CHECK(a.in);
    CHECK_EQ(tune_chan_follow(&a, "fm", 1296500000, 25000, 25000), 0);
    CHECK_EQ(tune_chan_follow(&a, "usb", 1296500000, 25000, 25000), 100);
    CHECK_EQ(tune_chan_tap(&a, 100000000, false), 100000000);
    /* ...Off, as the caller made it: the tapped step stays, in the zone
     * and after it -- nothing from before put back over it. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 145501000, 0, 100000), 0);
    CHECK_EQ(tune_chan_follow(&c, "usb", 145501000, 0, 100000), 0);
    CHECK_EQ(tune_chan_follow(&c, "fm", 145501000, 0, 100000), 0);

    /* Another mode in the zone, or another setting: the channel step again. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 145500000, 12500, 1000), 12500);
    CHECK_EQ(tune_chan_follow(&c, "fm", 145500000, 12500, 1000), 0);   /* as it was */
    CHECK_EQ(tune_chan_follow(&c, "am", 145500000, 12500, 1000), 12500);
    CHECK_EQ(tune_chan_follow(&c, "am", 145500000, 25000, 12500), 25000);
    /* Turned off on the page while in it: back as it was before the zone. */
    CHECK_EQ(tune_chan_follow(&c, "am", 145500000, 0, 25000), 1000);

    /* DV on 2 m, set to 12.5 kHz: no channel step -- and from FM into DV,
     * the step from before, as out of any other non-channel mode. */
    tune_chan_t d = {0};
    CHECK_EQ(tune_chan_follow(&d, "dv", 145375000, 12500, 1000), 0);
    CHECK(!d.in);
    CHECK_EQ(tune_chan_tap(&d, 10000, true), 10000);         /* a decade, as in SSB */
    CHECK_EQ(tune_chan_follow(&d, "fm", 145375000, 12500, 1000), 12500);
    CHECK_EQ(tune_chan_follow(&d, "dv", 145375000, 12500, 12500), 1000);
    CHECK(!d.in);
    CHECK_EQ(tune_chan_follow(&d, "wfm", 145375000, 12500, 1000), 0);

    /* 23 cm, 10 Hz before: there is no 10 Hz digit up there. */
    tune_chan_t g = {0};
    CHECK_EQ(tune_chan_follow(&g, "fm", 1296500000, 25000, 10), 25000);
    CHECK_EQ(tune_chan_follow(&g, "usb", 1296500000, 25000, 25000), 100);
}

/* app_main.c's ui_task, as far as the channel step goes: a digit's tap
 * (ui_take_step_request) through tune_chan_tap, Off to the card where it left
 * the zone (net_prov_save_chan_step(0)); the radio's status through
 * tune_chan_follow with the card's setting. */
typedef struct { tune_chan_t c; int32_t set, step; } knob_t;

static void k_tap(knob_t *k, int32_t digit_hz)
{
    const bool was = k->c.in;
    k->step = tune_chan_tap(&k->c, digit_hz, true);
    if (was && !k->c.in) k->set = 0;
}

static void k_status(knob_t *k, const char *mode, int64_t f_hz)
{
    const int32_t to = tune_chan_follow(&k->c, mode, f_hz, k->set, k->step);
    if (to) k->step = to;
}

static void test_chan_digit(void)
{
    /* GitHub #34, the IC-9700 reporter (2 m, 70 cm, 23 cm): a digit tapped
     * in FM or AM from 27 MHz is that digit's step, and the channel step
     * Off -- so the one used before is one choice away in the list. */
    CASE("a digit tapped in the zone: its own decade, the channel step Off");
    knob_t k = { .set = 12500, .step = 1000 };
    k_status(&k, "fm", 145537500);
    CHECK_EQ(k.step, 12500);
    /* The digit under 12.5 kHz's name, 10 kHz: 10 kHz, not 12.5. */
    k_tap(&k, 10000);
    CHECK_EQ(k.step, 10000);
    CHECK_EQ(k.set, 0);
    k_status(&k, "fm", 145537500);
    CHECK_EQ(k.step, 10000);                           /* not put back */
    k_status(&k, "usb", 145537500);
    CHECK_EQ(k.step, 10000);                           /* nor leaving */
    k_status(&k, "fm", 145537500);
    CHECK_EQ(k.step, 10000);                           /* nor coming back */
    CHECK_EQ(k.set, 0);
    /* The same one chosen again, from Off: taken at once. */
    k.set = 12500;
    k_status(&k, "fm", 145537500);
    CHECK_EQ(k.step, 12500);
    /* Another digit: 1 kHz. Tapped again: the same, still Off. */
    k_tap(&k, 1000);
    CHECK_EQ(k.step, 1000);
    CHECK_EQ(k.set, 0);
    k_tap(&k, 1000);
    CHECK_EQ(k.step, 1000);
    CHECK_EQ(k.set, 0);
    /* 6.25 kHz, named under the 1 kHz digit: that digit gives 1 kHz. */
    k.set = 6250;
    k_status(&k, "fm", 145506250);
    CHECK_EQ(k.step, 6250);
    k_tap(&k, 1000);
    CHECK_EQ(k.step, 1000);
    CHECK_EQ(k.set, 0);
    /* AM on 70 cm, 25 kHz: the 100 kHz digit gives 100 kHz. */
    k.set = 25000;
    k_status(&k, "am", 433025000);
    CHECK_EQ(k.step, 25000);
    k_tap(&k, 100000);
    CHECK_EQ(k.step, 100000);
    CHECK_EQ(k.set, 0);

    CASE("a digit tapped out of the zone: its decade, the setting kept");
    knob_t o = { .set = 12500, .step = 1000 };
    k_status(&o, "usb", 144300000);
    k_tap(&o, 100);                                    /* SSB: 100 Hz */
    CHECK_EQ(o.step, 100);
    CHECK_EQ(o.set, 12500);
    k_status(&o, "fm", 145500000);                     /* FM: the channel step */
    CHECK_EQ(o.step, 12500);
    k_status(&o, "usb", 144300000);                    /* SSB: 100 Hz again */
    CHECK_EQ(o.step, 100);
    k_status(&o, "fm", 26965000);                      /* FM under 27 MHz */
    k_tap(&o, 1000);
    CHECK_EQ(o.step, 1000);
    CHECK_EQ(o.set, 12500);
    k_status(&o, "dv", 145375000);                     /* DV on 2 m */
    k_tap(&o, 10000);
    CHECK_EQ(o.step, 10000);
    CHECK_EQ(o.set, 12500);
    k_status(&o, "wfm", 145375000);
    k_tap(&o, 1000);
    CHECK_EQ(o.set, 12500);
    k_status(&o, "fm", 145375000);                     /* back: the channel step */
    CHECK_EQ(o.step, 12500);

    CASE("23 cm: a digit's decade, its 100 Hz the least");
    knob_t g = { .set = 25000, .step = 1000 };
    k_status(&g, "fm", 1296525000);
    CHECK_EQ(g.step, 25000);
    k_tap(&g, 10000);
    CHECK_EQ(g.step, 10000);
    CHECK_EQ(g.set, 0);
    k_tap(&g, 100);
    CHECK_EQ(g.step, 100);
    k_status(&g, "usb", 1296525000);
    CHECK_EQ(g.step, 100);
    k_status(&g, "fm", 1296525000);
    CHECK_EQ(g.step, 100);

    CASE("the card's setting, through a restart");
    knob_t r0 = { .set = k.set, .step = 1000 };        /* Off, as a tap left it */
    k_status(&r0, "fm", 145500000);
    CHECK_EQ(r0.step, 1000);
    knob_t r1 = { .set = o.set, .step = 1000 };        /* 12.5, kept out of the zone */
    k_status(&r1, "fm", 145500000);
    CHECK_EQ(r1.step, 12500);
}

T_MAIN({
    test_quantise();
    test_anchor_invariant();
    test_accel_rezero();
    test_accel_hysteresis();
    test_clamps();
    test_assign();
    test_big_steps();
    test_chan_grid();
    test_chan_each();
    test_chan_rule();
    test_chan_digit();
})
