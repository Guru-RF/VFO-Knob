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

    /* A tap in the zone: its decade, and the 10 kHz digit the channel step. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 145500000, 12500, 100), 12500);
    CHECK_EQ(tune_chan_tap(&c, 1000), 1000);
    CHECK_EQ(tune_chan_tap(&c, 100000), 100000);
    CHECK_EQ(tune_chan_tap(&c, 10000), 12500);
    /* ...a tapped step stays while the zone does, and after it. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 145501000, 12500, 1000), 0);
    CHECK_EQ(tune_chan_follow(&c, "usb", 145501000, 12500, 1000), 0);
    CHECK_EQ(tune_chan_tap(&c, 10000), 10000);         /* out of it: a decade */

    /* Another mode in the zone, or another setting: the channel step again. */
    CHECK_EQ(tune_chan_follow(&c, "fm", 145500000, 12500, 1000), 12500);
    CHECK_EQ(tune_chan_follow(&c, "fm", 145500000, 12500, 1000), 0);   /* a tap's 1 kHz */
    CHECK_EQ(tune_chan_follow(&c, "am", 145500000, 12500, 1000), 12500);
    CHECK_EQ(tune_chan_follow(&c, "am", 145500000, 25000, 12500), 25000);
    /* Turned off on the page while in it: back as it was before the zone. */
    CHECK_EQ(tune_chan_follow(&c, "am", 145500000, 0, 25000), 1000);

    /* DV on 2 m, set to 12.5 kHz: no channel step -- and from FM into DV,
     * the step from before, as out of any other non-channel mode. */
    tune_chan_t d = {0};
    CHECK_EQ(tune_chan_follow(&d, "dv", 145375000, 12500, 1000), 0);
    CHECK(!d.in);
    CHECK_EQ(tune_chan_tap(&d, 10000), 10000);         /* a decade, as in SSB */
    CHECK_EQ(tune_chan_follow(&d, "fm", 145375000, 12500, 1000), 12500);
    CHECK_EQ(tune_chan_follow(&d, "dv", 145375000, 12500, 12500), 1000);
    CHECK(!d.in);
    CHECK_EQ(tune_chan_follow(&d, "wfm", 145375000, 12500, 1000), 0);

    /* 23 cm, 10 Hz before: there is no 10 Hz digit up there. */
    tune_chan_t g = {0};
    CHECK_EQ(tune_chan_follow(&g, "fm", 1296500000, 25000, 10), 25000);
    CHECK_EQ(tune_chan_follow(&g, "usb", 1296500000, 25000, 25000), 100);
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
})
