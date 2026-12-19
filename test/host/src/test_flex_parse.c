/* The FlexRadio API's parsing (components/flex_client/flex_parse.c): the
 * discovery broadcast, the memory statuses, the slice's antenna lists; and
 * the configuration page's MIC profile name and form. The lines are what a
 * FLEX-6600 on SmartSDR 4.2.20 sent the knob's probes (the slice), and what
 * FlexLib and AetherSDR read (memories, discovery). */
#include "tiny.h"
#include "flex_parse.h"

/* A discovery packet as a radio sends it: VITA-49 extension data with a
 * stream id and a class id -- OUI 0x001C2D, packet class 0xFFFF -- both
 * timestamps, then the text, NUL-padded to whole words. */
static size_t vita(uint8_t *b, const char *text, uint32_t oui, uint16_t pcc, int trailer)
{
    size_t n = strlen(text), pad = (4 - n % 4) % 4;
    const size_t words = 7 + (n + pad) / 4 + (trailer ? 1 : 0);
    const uint32_t w0 = 0x38000000u | (trailer ? 0x04000000u : 0) | 0x00D00000u | (uint32_t)words;
    const uint32_t w[5] = { w0, 0x00000800u, oui, 0x534C0000u | pcc, 0 };
    for (int i = 0; i < 5; i++) {
        b[i * 4] = (uint8_t)(w[i] >> 24); b[i * 4 + 1] = (uint8_t)(w[i] >> 16);
        b[i * 4 + 2] = (uint8_t)(w[i] >> 8); b[i * 4 + 3] = (uint8_t)w[i];
    }
    memset(b + 20, 0, 8);
    memcpy(b + 28, text, n);
    memset(b + 28 + n, 0, pad);
    size_t len = 28 + n + pad;
    if (trailer) { memset(b + len, 0xAB, 4); len += 4; }
    return len;
}

static void test_discovery(void)
{
    CASE("discovery, VITA-49");
    uint8_t b[1500];
    flex_disc_t r;
    const char *t = "discovery_protocol_version=3.0.0.2 model=FLEX-6600 serial=1919-1212-6600-0001 "
                    "version=4.2.20.41343 nickname=Lombards\x7fijde callsign=ON6URE ip=172.16.32.179 "
                    "port=4992 status=In_Use inuse_ip=172.16.31.9 inuse_host=thinkstation "
                    "max_licensed_version=v4 gui_client_stations=thinkstation,Maestro "
                    "gui_client_hosts=thinkstation,maestro gui_client_handles=0x31CE0037,0x1234";
    size_t n = vita(b, t, 0x001C2D, 0xFFFF, 0);
    CHECK(flex_disc_parse(b, n, &r));
    CHECK_STR(r.model, "FLEX-6600");
    CHECK_STR(r.serial, "1919-1212-6600-0001");
    CHECK_STR(r.nickname, "Lombards ijde");
    CHECK_STR(r.callsign, "ON6URE");
    CHECK_STR(r.ip, "172.16.32.179");
    CHECK_EQ(r.port, 4992);
    CHECK_STR(r.version, "4.2.20.41343");
    CHECK_STR(r.status, "In_Use");
    CHECK_STR(r.who, "thinkstation,Maestro");      /* the stations, before the host */

    CASE("discovery, with a trailer");
    n = vita(b, "model=FLEX-8600 serial=8600-1 ip=10.0.0.5 port=4993 inuse_host=shack", 0x001C2D, 0xFFFF, 1);
    CHECK(flex_disc_parse(b, n, &r));
    CHECK_STR(r.model, "FLEX-8600");
    CHECK_EQ(r.port, 4993);
    CHECK_STR(r.who, "shack");
    CHECK_STR(r.ip, "10.0.0.5");

    CASE("discovery, no address: the sender's, then");
    n = vita(b, "model=FLEX-6400 serial=6400-9", 0x001C2D, 0xFFFF, 0);
    CHECK(flex_disc_parse(b, n, &r));
    CHECK_STR(r.ip, "");
    CHECK_EQ(r.port, 4992);

    CASE("discovery, a bad address is none");
    n = vita(b, "serial=1 ip=172.16.300.1", 0x001C2D, 0xFFFF, 0);
    CHECK(flex_disc_parse(b, n, &r));
    CHECK_STR(r.ip, "");
    n = vita(b, "serial=1 ip=1.2.3", 0x001C2D, 0xFFFF, 0);
    CHECK(flex_disc_parse(b, n, &r) && !r.ip[0]);
    n = vita(b, "serial=1 ip=1.2.3.4.5", 0x001C2D, 0xFFFF, 0);
    CHECK(flex_disc_parse(b, n, &r) && !r.ip[0]);

    CASE("discovery, not a radio's");
    n = vita(b, "model=FLEX-6600 serial=1 ip=1.2.3.4", 0x00ABCD, 0xFFFF, 0);
    CHECK(!flex_disc_parse(b, n, &r));             /* another OUI */
    n = vita(b, "model=FLEX-6600 serial=1 ip=1.2.3.4", 0x001C2D, 0x8005, 0);
    CHECK(!flex_disc_parse(b, n, &r));             /* the radio's Opus, not its discovery */
    n = vita(b, "model=FLEX-6600 ip=1.2.3.4", 0x001C2D, 0xFFFF, 0);
    CHECK(!flex_disc_parse(b, n, &r));             /* no serial */
    CHECK(!flex_disc_parse(b, 10, &r));            /* cut short */

    CASE("discovery, bare text (a gateway's)");
    const char *bare = "name=GeekJeep model=FLEX-6700 serial=1234-5678 version=4.2.18 "
                       "ip=192.0.2.10 port=4992 status=Available nickname=Geek\x7fJeep\0\0\r";
    CHECK(flex_disc_parse((const uint8_t *)bare, strlen(bare) + 3, &r));
    CHECK_STR(r.nickname, "Geek Jeep");
    CHECK_STR(r.ip, "192.0.2.10");
    CHECK_STR(r.status, "Available");

    CASE("discovery, long values cut, never overrun");
    char big[600];
    snprintf(big, sizeof big, "serial=%s model=%s nickname=%s ip=1.2.3.4",
             "SSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSS", "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM",
             "NNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNN");
    n = vita(b, big, 0x001C2D, 0xFFFF, 0);
    CHECK(flex_disc_parse(b, n, &r));
    CHECK_EQ(strlen(r.serial), sizeof r.serial - 1);
    CHECK_EQ(strlen(r.model), sizeof r.model - 1);
    CHECK_EQ(strlen(r.nickname), sizeof r.nickname - 1);
}

static void test_memories(void)
{
    CASE("memory, all of it");
    flex_mem_t m;
    memset(&m, 0, sizeof m);
    bool gone = true;
    const char *s = "memory 3 owner=ON6URE group=Repeaters freq=29.620000 name=ON0TEN\x7f" "10m "
                    "mode=FM step=100 repeater=DOWN repeater_offset=0.100000 tone_mode=CTCSS_TX "
                    "tone_value=79.7 power=100 rx_filter_low=-8000 rx_filter_high=8000 "
                    "highlight=0 highlight_color=0x00000000 squelch=1 squelch_level=20";
    CHECK_EQ(flex_mem_index(s), 3);
    flex_mem_parse(s, &m, &gone);
    CHECK(!gone);
    CHECK_EQ(m.idx, 3);
    CHECK_EQ(m.hz, 29620000);
    CHECK_STR(m.name, "ON0TEN 10m");
    CHECK_STR(m.mode, "fm");
    CHECK_EQ(m.duplex, -1);
    CHECK_EQ(m.offset_hz, 100000);
    CHECK(m.tone_on);
    CHECK_EQ(m.tone_dhz, 797);
    CHECK_EQ(m.lo, -8000);
    CHECK_EQ(m.hi, 8000);

    CASE("memory, what changed only");
    flex_mem_parse("memory 3 name=Renamed tone_mode=OFF", &m, &gone);
    CHECK(!gone);
    CHECK_STR(m.name, "Renamed");
    CHECK(!m.tone_on);
    CHECK_EQ(m.hz, 29620000);                      /* untouched */
    CHECK_EQ(m.duplex, -1);
    flex_mem_parse("memory 3 repeater=UP repeater_offset=1.000000", &m, &gone);
    CHECK_EQ(m.duplex, 1);
    CHECK_EQ(m.offset_hz, 1000000);
    flex_mem_parse("memory 3 repeater=SIMPLEX", &m, &gone);
    CHECK_EQ(m.duplex, 0);

    CASE("memory, removed");
    flex_mem_parse("memory 3 removed", &m, &gone);
    CHECK(gone);
    flex_mem_parse("memory 3 in_use=0", &m, &gone);
    CHECK(gone);
    flex_mem_parse("memory 3 name=removed", &m, &gone);
    CHECK(!gone);                                  /* a name, not the word */

    CASE("memory, not one");
    CHECK_EQ(flex_mem_index("memoryx 3 freq=1"), -1);
    CHECK_EQ(flex_mem_index("memory x"), -1);
    CHECK_EQ(flex_mem_index("memory 70000 freq=1"), -1);
    CHECK_EQ(flex_mem_index("memory 12"), 12);
    CHECK_EQ(flex_mem_index("slice 0 freq=1"), -1);

    CASE("memory, name cut at 16");
    memset(&m, 0, sizeof m);
    flex_mem_parse("memory 1 name=ABCDEFGHIJKLMNOPQRSTUVWXYZ", &m, &gone);
    CHECK_STR(m.name, "ABCDEFGHIJKLMNOP");
}

static void test_memory_list(void)
{
    CASE("memories in order of frequency");
    flex_mem_t list[4], m;
    int n = 0;
    const struct { uint16_t idx; int64_t hz; } in[] = {
        { 0, 14074000 }, { 1, 7090000 }, { 2, 29620000 }, { 4, 3700000 },
    };
    for (int i = 0; i < 4; i++) {
        memset(&m, 0, sizeof m);
        m.idx = in[i].idx;
        m.hz = in[i].hz;
        CHECK(flex_mem_put(list, &n, 4, &m) >= 0);
    }
    CHECK_EQ(n, 4);
    CHECK_EQ(list[0].idx, 4);
    CHECK_EQ(list[1].idx, 1);
    CHECK_EQ(list[2].idx, 0);
    CHECK_EQ(list[3].idx, 2);

    CASE("memories, full");
    memset(&m, 0, sizeof m);
    m.idx = 9;
    m.hz = 21074000;
    CHECK_EQ(flex_mem_put(list, &n, 4, &m), -1);
    CHECK_EQ(n, 4);

    CASE("memories, one moved");
    m = list[1];                                   /* 1: 7.090 to 28.000 */
    m.hz = 28000000;
    CHECK_EQ(flex_mem_put(list, &n, 4, &m), 2);
    CHECK_EQ(n, 4);
    CHECK_EQ(list[1].idx, 0);
    CHECK_EQ(list[2].idx, 1);
    CHECK_EQ(flex_mem_put(list, &n, 4, &list[0]), 0);   /* itself: no harm */
    CHECK_EQ(list[0].idx, 4);

    CASE("memories, found and dropped");
    CHECK_EQ(flex_mem_find(list, n, 2), 3);
    CHECK_EQ(flex_mem_find(list, n, 7), -1);
    CHECK(flex_mem_drop(list, &n, 0));
    CHECK(!flex_mem_drop(list, &n, 0));
    CHECK_EQ(n, 3);
    CHECK_EQ(list[0].idx, 4);
    CHECK_EQ(list[1].idx, 1);
    CHECK_EQ(list[2].idx, 2);

    CASE("memories, nearest and on");
    CHECK_EQ(flex_mem_nearest(list, n, 14000000), 0);     /* 3.7 is 10.3 away, 28 is 14 */
    CHECK_EQ(flex_mem_nearest(list, n, 28500000), 1);
    CHECK_EQ(flex_mem_on(list, n, 28000040, 50), 1);
    CHECK_EQ(flex_mem_on(list, n, 28000060, 50), -1);
    CHECK_EQ(flex_mem_nearest(list, 0, 1), -1);

    CASE("memories, same frequency: by number");
    n = 0;
    for (int i = 3; i >= 1; i--) {
        memset(&m, 0, sizeof m);
        m.idx = (uint16_t)i;
        m.hz = 14200000;
        flex_mem_put(list, &n, 4, &m);
    }
    CHECK_EQ(list[0].idx, 1);
    CHECK_EQ(list[1].idx, 2);
    CHECK_EQ(list[2].idx, 3);
}

static void test_slice(void)
{
    CASE("a slice's antennas");
    const char *s = "slice 0 in_use=1 RF_frequency=14.094000 client_handle=0x31CE0037 rxant=ANT1 "
                    "mode=USB filter_lo=100 filter_hi=2800 txant=ANT2 tx=1 active=1 "
                    "ant_list=ANT1,ANT2,RX_A,RX_B,XVTA,XVTB tx_ant_list=ANT1,ANT2,XVTA,XVTB rfgain=8";
    char v[64];
    CHECK(flex_kv(s, "rxant", v, sizeof v));
    CHECK_STR(v, "ANT1");
    CHECK(flex_kv(s, "txant", v, sizeof v));
    CHECK_STR(v, "ANT2");
    CHECK(flex_kv(s, "ant_list", v, sizeof v));
    CHECK_STR(v, "ANT1,ANT2,RX_A,RX_B,XVTA,XVTB");     /* not tx_ant_list's */
    CHECK(flex_kv(s, "tx_ant_list", v, sizeof v));
    CHECK_STR(v, "ANT1,ANT2,XVTA,XVTB");
    CHECK(!flex_kv(s, "ant", v, sizeof v));
    CHECK(flex_kv(s, "tx", v, sizeof v) && !strcmp(v, "1"));
    int64_t hz;
    CHECK(flex_kv_mhz(s, "RF_frequency", &hz));
    CHECK_EQ(hz, 14094000);
    CHECK(flex_kv_mhz("x=0.6", "x", &hz) && hz == 600000);
    CHECK(flex_kv_mhz("x=-0.6", "x", &hz) && hz == -600000);
    CHECK(flex_kv_mhz("x=54.0000009", "x", &hz) && hz == 54000000);

    CASE("lists of names");
    CHECK_EQ(flex_list_count("ANT1,ANT2,RX_A,RX_B,XVTA,XVTB"), 6);
    CHECK_EQ(flex_list_count(""), 0);
    CHECK_EQ(flex_list_count("ANT1"), 1);
    CHECK_EQ(flex_list_count("ANT1,,ANT2,"), 2);
    CHECK_EQ(flex_list_find("ANT1,ANT2,RX_A", "RX_A"), 2);
    CHECK_EQ(flex_list_find("ANT1,ANT2,RX_A", "RX"), -1);
    CHECK_EQ(flex_list_find("ANT1,,ANT2", "ANT2"), 1);
    CHECK_EQ(flex_list_find("ANT1,ANT2", ""), -1);
    CHECK_EQ(flex_list_find("", "ANT1"), -1);
}

/* The MIC profile name the configuration page keeps: one a FlexRadio profile
 * can have, as SmartSDR's clients quote it -- the knob keeps it, and sends it
 * nowhere. */
static void test_profile_names(void)
{
    CASE("profile names");
    CHECK(flex_prof_name_ok("VFO-Knob"));
    CHECK(flex_prof_name_ok("Default FHM-1"));
    CHECK(flex_prof_name_ok("A"));
    CHECK(flex_prof_name_ok("Knob (remote) 2.0"));
    CHECK(flex_prof_name_ok("Desk #1, mic+EQ: 'warm' & low ~100%"));
    char forty[FLEX_PROF_NAME_MAX + 2];
    memset(forty, 'x', sizeof forty);
    forty[FLEX_PROF_NAME_MAX] = 0;
    CHECK(flex_prof_name_ok(forty));
    forty[FLEX_PROF_NAME_MAX] = 'x';
    forty[FLEX_PROF_NAME_MAX + 1] = 0;
    CHECK(!flex_prof_name_ok(forty));                   /* one too many */
    CHECK(!flex_prof_name_ok(NULL));
    CHECK(!flex_prof_name_ok(""));
    CHECK(!flex_prof_name_ok(" Knob"));
    CHECK(!flex_prof_name_ok("Knob "));
    CHECK(!flex_prof_name_ok(" "));
    CHECK(!flex_prof_name_ok("Kn\"ob"));                /* would end the quotes */
    CHECK(!flex_prof_name_ok("Kn\\ob"));
    CHECK(!flex_prof_name_ok("Kn|ob"));                 /* the API's separator */
    CHECK(!flex_prof_name_ok("Kn^ob"));                 /* a list's */
    CHECK(!flex_prof_name_ok("Knob*"));                 /* unsaved changes */
    CHECK(!flex_prof_name_ok("a=b"));                   /* FlexLib splits at it */
    CHECK(!flex_prof_name_ok("Kn\tob"));
    CHECK(!flex_prof_name_ok("Kn\nob"));
    CHECK(!flex_prof_name_ok("Kn\rob"));
    CHECK(!flex_prof_name_ok("Kn\x7fob"));              /* the API's space */
    CHECK(!flex_prof_name_ok("Caf\xc3\xa9"));           /* not ASCII */
}

static void test_form(void)
{
    CASE("form fields");
    char o[16];
    CHECK_EQ(flex_form_field("mic=VFO-Knob&tx=", "mic", o, sizeof o), 1);
    CHECK_STR(o, "VFO-Knob");
    CHECK_EQ(flex_form_field("mic=VFO-Knob&tx=", "tx", o, sizeof o), 1);
    CHECK_STR(o, "");                                   /* there, and empty */
    CHECK_EQ(flex_form_field("mic=Default+FHM-1", "mic", o, sizeof o), 1);
    CHECK_STR(o, "Default FHM-1");
    CHECK_EQ(flex_form_field("mic=Default%20FHM%2d1", "mic", o, sizeof o), 1);
    CHECK_STR(o, "Default FHM-1");
    CHECK_EQ(flex_form_field("a=1&mic=a%2Bb&z=2", "mic", o, sizeof o), 1);
    CHECK_STR(o, "a+b");
    CHECK_EQ(flex_form_field("mic=Caf%C3%A9", "mic", o, sizeof o), 1);
    CHECK_STR(o, "Caf\xc3\xa9");                        /* decoded; the name check refuses it */
    CHECK_EQ(flex_form_field("mic=A&mic=B", "mic", o, sizeof o), 1);
    CHECK_STR(o, "A");                                  /* the first */
    CHECK_EQ(flex_form_field("mic&tx=B", "tx", o, sizeof o), 1);
    CHECK_STR(o, "B");
    /* Absent: 0, and nothing in out. */
    strcpy(o, "was");
    CHECK_EQ(flex_form_field("mic&tx=B", "mic", o, sizeof o), 0);
    CHECK_STR(o, "");
    CHECK_EQ(flex_form_field("micro=1", "mic", o, sizeof o), 0);
    CHECK_EQ(flex_form_field("xmic=1", "mic", o, sizeof o), 0);
    CHECK_EQ(flex_form_field("", "mic", o, sizeof o), 0);
    CHECK_EQ(flex_form_field(NULL, "mic", o, sizeof o), 0);
    CHECK_EQ(flex_form_field("mic=1", "", o, sizeof o), 0);
    /* There, but broken: -1, and nothing in out. */
    strcpy(o, "was");
    CHECK_EQ(flex_form_field("mic=%2", "mic", o, sizeof o), -1);
    CHECK_STR(o, "");
    CHECK_EQ(flex_form_field("mic=%", "mic", o, sizeof o), -1);
    CHECK_EQ(flex_form_field("mic=%G1", "mic", o, sizeof o), -1);
    CHECK_EQ(flex_form_field("mic=%2&tx=1", "mic", o, sizeof o), -1);   /* not past its own end */
    strcpy(o, "was");
    CHECK_EQ(flex_form_field("mic=a%00b", "mic", o, sizeof o), -1);
    CHECK_STR(o, "");
    /* Whole, or not at all: 15 characters fit 16 bytes, 16 do not. */
    CHECK_EQ(flex_form_field("mic=123456789012345", "mic", o, sizeof o), 1);
    CHECK_STR(o, "123456789012345");
    CHECK_EQ(flex_form_field("mic=1234567890123456", "mic", o, sizeof o), -1);
    CHECK_STR(o, "");
    CHECK_EQ(flex_form_field("mic=12345678901234%41", "mic", o, sizeof o), 1);
    CHECK_STR(o, "12345678901234A");
    CHECK_EQ(flex_form_field("mic=A", "mic", o, 1), -1);
    CHECK_EQ(flex_form_field("mic=A", "mic", NULL, 0), -1);
    CHECK_EQ(flex_form_field("tx=A", "mic", NULL, 0), 0);
}

/* The page's POST is one field and nothing beside it: mic=, the MIC profile
 * preferred -- never a transmit or a global profile, nor a second mic=. */
static void test_form_only(void)
{
    CASE("form: mic= alone");
    CHECK(flex_form_only("mic=VFO-Knob", "mic"));
    CHECK(flex_form_only("mic=", "mic"));                 /* the radio's default */
    CHECK(flex_form_only("mic=Default+FHM-1", "mic"));
    CHECK(flex_form_only("mic=a%26tx%3Db", "mic"));       /* an escaped & is the name's */
    CHECK(!flex_form_only("mic=a&tx=b", "mic"));
    CHECK(!flex_form_only("tx=b&mic=a", "mic"));
    CHECK(!flex_form_only("tx=VFO-Knob", "mic"));
    CHECK(!flex_form_only("global=Contest", "mic"));
    CHECK(!flex_form_only("mic=a&mic=b", "mic"));
    CHECK(!flex_form_only("mic=a&", "mic"));
    CHECK(!flex_form_only("&mic=a", "mic"));
    CHECK(!flex_form_only("mic", "mic"));
    CHECK(!flex_form_only("micro=1", "mic"));
    CHECK(!flex_form_only("Mic=a", "mic"));
    CHECK(!flex_form_only("", "mic"));
    CHECK(!flex_form_only(NULL, "mic"));
    CHECK(!flex_form_only("mic=a", ""));
    CHECK(!flex_form_only("mic=a", NULL));
}

/* Anything at all off the network: no read or write out of bounds (the
 * sanitizers watch), no value unterminated. */
static void test_fuzz(void)
{
    CASE("fuzz");
    uint32_t x = 2463534242u;
    uint8_t b[1500];
    char s[700];
    static const char *const WORDS[] = {
        "serial=", "model=", "ip=", "port=", "nickname=", "memory ", "freq=", "name=",
        "repeater=", "tone_value=", "removed", "in_use=0", "=", " ", "\x7f", ",", "1.2.3.4",
        "VFO-Knob", "mic=", "tx=", "%", "%4", "&", "+",
        "xvtr ", "xvtr 3 ", "rf_freq=", "if_freq=", "is_valid=1", "order=", "10368.1", "nan", ".",
    };
    static flex_xvtr_t xl[FLEX_XVTR_MAX];
    int xn = 0;
    for (int round = 0; round < 20000; round++) {
        size_t n = 0;
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        const size_t want = x % sizeof b;
        if (round & 1) {
            for (; n < want; n++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; b[n] = (uint8_t)x; }
        } else {
            while (n + 16 < want) {
                x ^= x << 13; x ^= x >> 17; x ^= x << 5;
                const char *w = WORDS[x % (sizeof WORDS / sizeof WORDS[0])];
                const size_t l = strlen(w);
                memcpy(b + n, w, l);
                n += l;
            }
        }
        if (round % 3 == 0 && n >= 28) vita(b, "", 0x001C2D, 0xFFFF, 0);   /* a real header on it */
        flex_disc_t r;
        if (flex_disc_parse(b, n, &r))
            CHECK(memchr(r.serial, 0, sizeof r.serial) && memchr(r.who, 0, sizeof r.who) &&
                  memchr(r.ip, 0, sizeof r.ip) && r.serial[0]);
        const size_t sl = n < sizeof s - 1 ? n : sizeof s - 1;
        memcpy(s, b, sl);
        s[sl] = 0;
        flex_mem_t m;
        memset(&m, 0, sizeof m);
        bool gone;
        flex_mem_parse(s, &m, &gone);
        CHECK(memchr(m.name, 0, sizeof m.name) && memchr(m.mode, 0, sizeof m.mode));
        (void)flex_list_count(s);
        (void)flex_list_find(s, "ANT1");
        char f[24];
        if (flex_form_field(s, "mic", f, sizeof f) == 1) CHECK(memchr(f, 0, sizeof f) != NULL);
        else CHECK(f[0] == 0);
        if (flex_form_only(s, "mic")) CHECK(strncmp(s, "mic=", 4) == 0 && !strchr(s, '&'));
        if (flex_prof_name_ok(s)) CHECK(strlen(s) <= FLEX_PROF_NAME_MAX);
        /* Transverters: whatever the line, the list stays whole and the
         * bands from it stay above 54 MHz, on the face, by frequency. */
        int64_t hz;
        if (flex_mhz(s, &hz)) CHECK(hz >= 0 && hz <= 999999999999LL);
        const int xr = flex_xvtr_status(xl, &xn, FLEX_XVTR_MAX, s);
        CHECK(xr >= -1 && xr <= 1 && xn >= 0 && xn <= FLEX_XVTR_MAX);
        if (round % 97 == 0) xn = 0;
        flex_band_t bb[FLEX_BANDS_MAX];
        const int nb = flex_bands_build(round & 2 ? "FLEX-6700" : "FLEX-6600", xl, xn, bb, FLEX_BANDS_MAX);
        CHECK(nb >= 0 && nb <= FLEX_BANDS_MAX);
        for (int i = 0; i < nb; i++) {
            CHECK(bb[i].hz > FLEX_NATIVE_HI && bb[i].hz <= FLEX_FACE_MAX && bb[i].name[0] &&
                  memchr(bb[i].name, 0, sizeof bb[i].name));
            if (i) CHECK(bb[i].hz > bb[i - 1].hz);
        }
    }
}

/* --- the radio's own bands beyond HF and 6 m (GitHub #52) -------------------
 * Transverters as `sub xvtr all` brings them, in the form FlexLib's Xvtr.cs
 * reads -- the first line as a radio sent it in solid-sdr's capture
 * (packages/flexlib/messages.txt) -- and the rest synthetic, in that form. */

static void test_mhz(void)
{
    CASE("MHz, exactly: the radio's way of writing it");
    int64_t hz = -1;
    CHECK(flex_mhz("144", &hz) && hz == 144000000);
    CHECK(flex_mhz("1296.000000", &hz) && hz == 1296000000);
    CHECK(flex_mhz("10368.1", &hz) && hz == 10368100000LL);
    CHECK(flex_mhz("10368.100000", &hz) && hz == 10368100000LL);
    CHECK(flex_mhz("2400.000001", &hz) && hz == 2400000001LL);
    CHECK(flex_mhz("0.137", &hz) && hz == 137000);
    CHECK(flex_mhz("99999.999999", &hz) && hz == 99999999999LL);
    CHECK(flex_mhz("144.2000000", &hz) && hz == 144200000);     /* a 0 past the Hz: exact still */
    CASE("MHz: nothing else, and nothing half read");
    static const char *const BAD[] = {
        "", "nan", "NaN", "inf", "-144", "+144", "1e3", "0x90", "144.", ".5", "144,2", "144.2.1",
        "144 ", " 144", "1296.1234567", "1000000", "12345678.1", "99999999999999999999", "144MHz",
    };
    for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
        hz = 7;
        const bool ok = flex_mhz(BAD[i], &hz);
        if (ok) fprintf(stderr, "  taken: \"%s\"\n", BAD[i]);
        CHECK(!ok && hz == 7);
    }
    CASE("MHz to text, as `slice tune` sends it");
    char t[24];
    flex_mhz_text(10368100000LL, t, sizeof t);
    CHECK_STR(t, "10368.100000");
    flex_mhz_text(144200000, t, sizeof t);
    CHECK_STR(t, "144.200000");
    flex_mhz_text(14100000, t, sizeof t);
    CHECK_STR(t, "14.100000");
    flex_mhz_text(99999999999LL, t, sizeof t);
    CHECK_STR(t, "99999.999999");
    CASE("a slice's frequency read back in GHz, to the Hz");
    CHECK(flex_kv_mhz("slice 0 RF_frequency=10368.100000 mode=USB", "RF_frequency", &hz) && hz == 10368100000LL);
    CHECK(flex_kv_mhz("slice 0 RF_frequency=2400.000001", "RF_frequency", &hz) && hz == 2400000001LL);
}

static void test_xvtr_parse(void)
{
    CASE("xvtr: a status, whole");
    CHECK_EQ(flex_xvtr_index("xvtr 0 name=2m rf_freq=144"), 0);
    CHECK_EQ(flex_xvtr_index("xvtr 15 in_use=0"), 15);
    CHECK_EQ(flex_xvtr_index("xvtr 255"), 255);
    flex_xvtr_t x;
    memset(&x, 0, sizeof x);
    bool gone = true;
    flex_xvtr_parse("xvtr 0 name=2m rf_freq=144 if_freq=28 lo_error=0 max_power=0 rx_gain=0 order=0 "
                    "rx_only=1 is_valid=1 preferred=1 two_meter_int=1 ", &x, &gone);
    CHECK(!gone);
    CHECK_STR(x.name, "2m");
    CHECK_EQ(x.rf_hz, 144000000);
    CHECK_EQ(x.if_hz, 28000000);
    CHECK(x.have_rf && x.valid && x.rx_only);
    CHECK_EQ(x.order, 0);

    CASE("xvtr: what a status carries, and nothing else changed");
    flex_xvtr_parse("xvtr 0 rx_only=0 order=3", &x, &gone);
    CHECK(!gone && !x.rx_only && x.order == 3 && x.valid && x.rf_hz == 144000000);
    CHECK_STR(x.name, "2m");
    flex_xvtr_parse("xvtr 0 is_valid=0", &x, &gone);
    CHECK(!x.valid && x.rf_hz == 144000000);

    CASE("xvtr: unreadable values leave the field as it was");
    flex_xvtr_parse("xvtr 0 rf_freq=nan if_freq=-28 is_valid=2 order=x rx_only=yes", &x, &gone);
    CHECK(x.rf_hz == 144000000 && x.if_hz == 28000000 && !x.valid && x.order == 3 && !x.rx_only);
    flex_xvtr_parse("xvtr 0 is_valid=T rx_only=on", &x, &gone);  /* the API's other words for on */
    CHECK(x.valid && x.rx_only);

    CASE("xvtr: a name, its spaces back, cut to fit, control characters out");
    flex_xvtr_parse("xvtr 0 name=10\x7fG", &x, &gone);
    CHECK_STR(x.name, "10 G");
    flex_xvtr_parse("xvtr 0 name=ABCDEFGHIJKL", &x, &gone);
    CHECK_STR(x.name, "ABCDEFG");
    flex_xvtr_parse("xvtr 0 name=a\x01" "b", &x, &gone);
    CHECK_STR(x.name, "ab");
    flex_xvtr_parse("xvtr 0 name=", &x, &gone);
    CHECK_STR(x.name, "");

    CASE("xvtr: gone");
    flex_xvtr_parse("xvtr 0 in_use=0", &x, &gone);
    CHECK(gone);
    flex_xvtr_parse("xvtr 0 in_use=1 name=2m", &x, &gone);
    CHECK(!gone);

    CASE("xvtr: not a transverter's status");
    static const char *const NOT[] = {
        "xvtr", "xvtr ", "xvtr abc name=x", "xvtr -1 name=x", "xvtr 256 name=x", "xvtr 1x name=x",
        "xvtrs 1 name=x", "slice 0 xvtr 1", "memory 1 name=x", "", "xvtr 99999999999 name=x",
    };
    for (size_t i = 0; i < sizeof NOT / sizeof NOT[0]; i++) CHECK_EQ(flex_xvtr_index(NOT[i]), -1);
}

/* A list of transverters, one status at a time. */
static int xv(flex_xvtr_t *l, int *n, const char *body) { return flex_xvtr_status(l, n, FLEX_XVTR_MAX, body); }

static void test_xvtr_list(void)
{
    flex_xvtr_t l[FLEX_XVTR_MAX];
    int n = 0;
    memset(l, 0, sizeof l);

    CASE("xvtr list: two, whole");
    CHECK_EQ(xv(l, &n, "xvtr 0 name=1296 rf_freq=1296.000000 if_freq=28.000000 lo_error=0.000000 "
                       "rx_gain=0.0 max_power=5.0 rx_only=0 order=0 is_valid=1"), 1);
    CHECK_EQ(xv(l, &n, "xvtr 1 name=10G rf_freq=10368.000000 if_freq=144.000000 order=1 is_valid=1"), 1);
    CHECK_EQ(n, 2);

    CASE("xvtr list: one in parts, as statuses may come");
    CHECK_EQ(xv(l, &n, "xvtr 2 name=70cm"), 1);
    CHECK_EQ(n, 3);
    CHECK_EQ(xv(l, &n, "xvtr 2 rf_freq=432 if_freq=28"), 1);
    CHECK_EQ(xv(l, &n, "xvtr 2 is_valid=1"), 1);
    CHECK_EQ(xv(l, &n, "xvtr 2 lo_error=0.001200 max_power=8.0"), 0);  /* nothing the chooser shows */
    CHECK_EQ(xv(l, &n, "xvtr 2 is_valid=1"), 0);                        /* the same again */

    CASE("xvtr list: one gone, one never there");
    CHECK_EQ(xv(l, &n, "xvtr 1 in_use=0"), 1);
    CHECK_EQ(n, 2);
    CHECK_EQ(xv(l, &n, "xvtr 7 in_use=0"), 0);
    CHECK_EQ(n, 2);

    CASE("xvtr list: a number used again starts afresh");
    CHECK_EQ(xv(l, &n, "xvtr 1 name=23cm"), 1);
    int at = -1;
    for (int i = 0; i < n; i++) if (l[i].idx == 1) at = i;
    CHECK(at >= 0 && !l[at].valid && !l[at].have_rf);

    CASE("xvtr list: statuses that are not a transverter's change nothing");
    CHECK_EQ(xv(l, &n, "xvtr"), -1);
    CHECK_EQ(xv(l, &n, "xvtr abc name=x is_valid=1"), -1);
    CHECK_EQ(xv(l, &n, "xvtr 4"), 0);                                   /* nothing said */
    CHECK_EQ(xv(l, &n, "xvtr 5 bogus=1"), 0);
    CHECK_EQ(n, 3);

    CASE("xvtr list: no more than it has room for");
    char b[64];
    for (int i = 10; i < 40; i++) {
        snprintf(b, sizeof b, "xvtr %d name=X%d rf_freq=%d is_valid=1", i, i, 200 + i);
        (void)xv(l, &n, b);
    }
    CHECK_EQ(n, FLEX_XVTR_MAX);
    CHECK_EQ(xv(l, &n, "xvtr 99 name=over rf_freq=999 is_valid=1"), -1);
    CHECK_EQ(n, FLEX_XVTR_MAX);
    CHECK_EQ(xv(l, &n, "xvtr 10 in_use=0"), 1);                         /* room again */
    CHECK_EQ(xv(l, &n, "xvtr 99 name=over rf_freq=999 is_valid=1"), 1);
}

/* A transverter, whole: its number, name, RF and whether SmartSDR has what it needs. */
static flex_xvtr_t xvtr(int idx, const char *name, int64_t rf_hz, bool valid, int order)
{
    flex_xvtr_t x;
    memset(&x, 0, sizeof x);
    x.idx = (int16_t)idx;
    snprintf(x.name, sizeof x.name, "%s", name);
    x.rf_hz = rf_hz;
    x.have_rf = rf_hz > 0;
    x.valid = valid;
    x.order = (uint8_t)order;
    return x;
}

static void test_bands(void)
{
    flex_band_t b[FLEX_BANDS_MAX];

    CASE("bands: a FLEX-6600, no transverter -- none beyond its own HF and 6 m");
    CHECK_EQ(flex_bands_build("FLEX-6600", NULL, 0, b, FLEX_BANDS_MAX), 0);
    CHECK_EQ(flex_bands_build("", NULL, 0, b, FLEX_BANDS_MAX), 0);
    CHECK_EQ(flex_bands_build(NULL, NULL, 0, b, FLEX_BANDS_MAX), 0);

    CASE("bands: a FLEX-6700's own 2 m, no transverter about it");
    CHECK_EQ(flex_bands_build("FLEX-6700", NULL, 0, b, FLEX_BANDS_MAX), 1);
    CHECK_STR(b[0].name, "2m");
    CHECK_EQ(b[0].hz, 144200000);
    CHECK(b[0].own && !b[0].shared);

    CASE("bands: no 2 m for a FLEX-6700R, nor any model only like a 6700");
    static const char *const NOT6700[] = { "FLEX-6700R", "flex-6700", "FLEX-670", "FLEX-67000",
                                           " FLEX-6700", "FLEX-6700 ", "FLEX-8600", "FLEX-6500" };
    for (size_t i = 0; i < sizeof NOT6700 / sizeof NOT6700[0]; i++)
        CHECK_EQ(flex_bands_build(NOT6700[i], NULL, 0, b, FLEX_BANDS_MAX), 0);

    CASE("bands: the transverters SmartSDR calls valid, by frequency, each by its name");
    {
        const flex_xvtr_t x[] = {
            xvtr(0, "10G", 10368000000LL, true, 0),
            xvtr(1, "1296", 1296000000LL, true, 1),
            xvtr(2, "432", 432000000LL, false, 2),          /* not valid: not offered */
            xvtr(3, "2400", 2400000000LL, true, 3),
            xvtr(4, "nRF", 0, true, 4),                     /* no RF said: not offered */
        };
        const int n = flex_bands_build("FLEX-6600", x, 5, b, FLEX_BANDS_MAX);
        CHECK_EQ(n, 3);
        CHECK(!strcmp(b[0].name, "1296") && b[0].hz == 1296000000LL && !b[0].own && !b[0].shared);
        CHECK(!strcmp(b[1].name, "2400") && b[1].hz == 2400000000LL);
        CHECK(!strcmp(b[2].name, "10G") && b[2].hz == 10368000000LL);
    }

    CASE("bands: two transverters on one frequency -- once, the first, the radio picking");
    {
        const flex_xvtr_t x[] = {
            xvtr(5, "144B", 144000000, true, 2),
            xvtr(3, "144", 144000000, true, 1),
            xvtr(4, "222", 222100000, true, 0),
        };
        const int n = flex_bands_build("FLEX-6600", x, 3, b, FLEX_BANDS_MAX);
        CHECK_EQ(n, 2);
        CHECK(!strcmp(b[0].name, "144") && b[0].hz == 144000000 && b[0].shared);
        CHECK(!strcmp(b[1].name, "222") && b[1].hz == 222100000 && !b[1].shared);
    }

    CASE("bands: one name on two frequencies -- both");
    {
        const flex_xvtr_t x[] = { xvtr(0, "2m", 144000000, true, 0), xvtr(1, "2m", 145000000, true, 1) };
        CHECK_EQ(flex_bands_build("FLEX-6600", x, 2, b, FLEX_BANDS_MAX), 2);
        CHECK(b[0].hz == 144000000 && b[1].hz == 145000000 && !b[0].shared && !b[1].shared);
    }

    CASE("bands: a FLEX-6700 with a 2 m transverter too -- both, each the radio's to pick (31.2)");
    {
        const flex_xvtr_t x[] = { xvtr(0, "144", 144000000, true, 0), xvtr(1, "1296", 1296000000, true, 1) };
        const int n = flex_bands_build("FLEX-6700", x, 2, b, FLEX_BANDS_MAX);
        CHECK_EQ(n, 3);
        CHECK(!strcmp(b[0].name, "144") && b[0].hz == 144000000 && !b[0].own && b[0].shared);
        CHECK(!strcmp(b[1].name, "2m") && b[1].hz == 144200000 && b[1].own && b[1].shared);
        CHECK(!strcmp(b[2].name, "1296") && !b[2].shared);
    }

    CASE("bands: none inside the radio's own 30 kHz to 54 MHz, none past the face's last digit");
    {
        const flex_xvtr_t x[] = {
            xvtr(0, "6m", 50000000, true, 0),               /* SmartSDR's guide's own example */
            xvtr(1, "54", 54000000, true, 1),
            xvtr(2, "54+", 54000001, true, 2),
            xvtr(3, "122G", 122250000000LL, true, 3),
            xvtr(4, "max", 99999999999LL, true, 4),
            xvtr(5, "LF", 137000, true, 5),
        };
        const int n = flex_bands_build("FLEX-6600", x, 6, b, FLEX_BANDS_MAX);
        CHECK_EQ(n, 2);
        CHECK(b[0].hz == 54000001 && b[1].hz == 99999999999LL);
    }

    CASE("bands: a transverter with no name, by its RF in MHz");
    {
        const flex_xvtr_t x[] = { xvtr(0, "", 2304000000LL, true, 0), xvtr(1, "", 10368100000LL, true, 1),
                                  xvtr(2, "", 222100000, true, 2) };
        CHECK_EQ(flex_bands_build("FLEX-6600", x, 3, b, FLEX_BANDS_MAX), 3);
        CHECK_STR(b[0].name, "222");
        CHECK_STR(b[1].name, "2304");
        CHECK_STR(b[2].name, "10368");
    }

    CASE("bands: no more than room for, the lowest first");
    {
        const flex_xvtr_t x[] = { xvtr(0, "10G", 10368000000LL, true, 0), xvtr(1, "1296", 1296000000, true, 1) };
        CHECK_EQ(flex_bands_build("FLEX-6700", x, 2, b, 2), 2);
        CHECK(b[0].hz == 144200000 && b[1].hz == 1296000000);
        CHECK_EQ(flex_bands_build("FLEX-6700", x, 2, b, 0), 0);
    }
}

static void test_pan_xvtr(void)
{
    CASE("a panadapter on HF: no transverter (as AetherSDR's corpus has a radio say it)");
    char n[FLEX_BAND_NAME] = "x";
    CHECK(flex_pan_xvtr("display pan 0x40000000 client_handle=0x00000071 center=14.100000 band=20 "
                        "daxiq_channel=0 xvtr= pre= ant_list=ANT1,ANT2", n, sizeof n));
    CHECK_STR(n, "");
    CASE("...on a transverter, by its name");
    CHECK(flex_pan_xvtr("display pan 0x40000000 center=1296.000000 band=x0 xvtr=1296", n, sizeof n));
    CHECK_STR(n, "1296");
    CHECK(flex_pan_xvtr("display pan 0x40000000 xvtr=10\x7fG band=x1", n, sizeof n));
    CHECK_STR(n, "10 G");
    CHECK(flex_pan_xvtr("display pan 0x40000000 xvtr=ABCDEFGHIJ", n, sizeof n));
    CHECK_STR(n, "ABCDEFG");
    CASE("...or not said: the name as it was");
    snprintf(n, sizeof n, "kept");
    CHECK(!flex_pan_xvtr("display pan 0x40000000 center=14.2 rfgain=8", n, sizeof n));
    CHECK(!flex_pan_xvtr("display pan 0x40000000 band_xvtr=1", n, sizeof n));
    CHECK_STR(n, "kept");
}

static void test_dial(void)
{
    int64_t lo = 0, hi = 0;
    CASE("the dial on HF and 6 m: 30 kHz to 54 MHz, as ever, on any model");
    CHECK(flex_dial_bounds("FLEX-6600", "", 14200000, &lo, &hi) && lo == FLEX_NATIVE_LO && hi == FLEX_NATIVE_HI);
    CHECK(flex_dial_bounds("FLEX-6700", "", 54000000, &lo, &hi) && lo == 30000 && hi == 54000000);
    CHECK(flex_dial_bounds("", "", 30000, &lo, &hi) && lo == 30000 && hi == 54000000);
    CHECK(flex_dial_bounds("FLEX-6600", "6m", 50100000, &lo, &hi) && lo == 30000 && hi == 54000000);

    CASE("the dial on a FLEX-6700's 2 m: its receiver's 135 to 165 MHz");
    CHECK(flex_dial_bounds("FLEX-6700", "", 144300000, &lo, &hi) && lo == 135000000 && hi == 165000000);
    CHECK(flex_dial_bounds("FLEX-6700", "", 135000000, &lo, &hi) && lo == 135000000 && hi == 165000000);
    CHECK(flex_dial_bounds("FLEX-6700", "", 165000000, &lo, &hi) && lo == 135000000 && hi == 165000000);

    CASE("the dial on a transverter's band: its edges the radio's, which refuses past them");
    CHECK(flex_dial_bounds("FLEX-6700", "144", 144300000, &lo, &hi) && lo == FLEX_NATIVE_HI + 1 && hi == FLEX_FACE_MAX);
    CHECK(flex_dial_bounds("FLEX-6600", "", 144300000, &lo, &hi) && lo == 54000001 && hi == 99999999999LL);
    CHECK(flex_dial_bounds("FLEX-6600", "1296", 1296100000, &lo, &hi) && lo == 54000001 && hi == 99999999999LL);
    CHECK(flex_dial_bounds("FLEX-6700", "", 134999999, &lo, &hi) && lo == 54000001);
    CHECK(flex_dial_bounds("", "10G", 10368100000LL, &lo, &hi) && lo == 54000001 && hi == 99999999999LL);

    CASE("the dial where nothing could be: still");
    CHECK(!flex_dial_bounds("FLEX-6600", "", 0, &lo, &hi));
    CHECK(!flex_dial_bounds("FLEX-6600", "", 29999, &lo, &hi));
    CHECK(!flex_dial_bounds("FLEX-6600", "", -14200000, &lo, &hi));
    CHECK(!flex_dial_bounds("FLEX-6600", "", 100000000000LL, &lo, &hi));
    CHECK(!flex_dial_bounds(NULL, NULL, 0, &lo, &hi));
    CASE("...and leaves the edges it was given: the client's HF ones then");
    lo = 1;
    hi = 2;
    CHECK(!flex_dial_bounds("FLEX-6700", "", 29999, &lo, &hi) && lo == 1 && hi == 2);
    CHECK(!flex_dial_bounds("FLEX-6700", "10G", 100000000000LL, &lo, &hi) && lo == 1 && hi == 2);

    CASE("the knob keys only on HF and 6 m, with no transverter in the way");
    CHECK(flex_tx_here(14200000, ""));
    CHECK(flex_tx_here(54000000, ""));
    CHECK(flex_tx_here(30000, NULL));
    CHECK(!flex_tx_here(50100000, "6m"));
    CHECK(!flex_tx_here(54000001, ""));
    CHECK(!flex_tx_here(144200000, ""));
    CHECK(!flex_tx_here(1296000000, "1296"));
    CHECK(!flex_tx_here(10368100000LL, "10G"));
    CHECK(!flex_tx_here(0, ""));
    CHECK(!flex_tx_here(29999, ""));
}

T_MAIN({
    test_mhz();
    test_xvtr_parse();
    test_xvtr_list();
    test_bands();
    test_pan_xvtr();
    test_dial();
    test_discovery();
    test_memories();
    test_memory_list();
    test_slice();
    test_profile_names();
    test_form();
    test_form_only();
    test_fuzz();
})
